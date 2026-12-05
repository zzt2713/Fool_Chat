#include "luaplugin.h"
#include "Logger.h"
#include "pluginapibridge.h"
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTextStream>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include <chrono>
#include <cstring>

namespace {
/**
 * 各 lua_State 的超时截止时间
 *
 * 不用 lua_getextraspace：它只有 sizeof(void*) 字节，
 * 存 time_point 会紧贴边界，且需要 memcpy 对齐，容易踩内存
 */
QHash<lua_State*, std::chrono::steady_clock::time_point> g_deadlines;

/** 取回 lua_State 绑定的插件对象（extraspace 存指针） */
LuaPlugin* pluginOf(lua_State* L)
{
    return *static_cast<LuaPlugin**>(lua_getextraspace(L));
}

/** 把字符串结果压栈并返回 1，供各 API 统一返回 JSON 串 */
int pushResult(lua_State* L, const QString& json)
{
    const QByteArray utf8 = json.toUtf8();
    lua_pushlstring(L, utf8.constData(), static_cast<size_t>(utf8.size()));
    return 1;
}

/** 权限不足的统一回包 */
int denyPermission(lua_State* L, const char* api, const char* perm)
{
    LOG_WARN(std::string("[lua] 插件调用 ") + api + " 缺少权限 " + perm
             + "（插件 id " + pluginOf(L)->pluginId().toStdString() + "）");
    return pushResult(L, QStringLiteral("{\"status\":\"error\",\"reason\":\"permission denied: %1\"}")
                             .arg(QString::fromLatin1(perm)));
}

/** 指令计数钩子：每 kHookCount 条指令触发一次，超时则抛 Lua 错误中断脚本 */
void timeoutHook(lua_State* L, lua_Debug*)
{
    const auto it = g_deadlines.constFind(L);
    if (it != g_deadlines.cend() && std::chrono::steady_clock::now() > it.value()) {
        luaL_error(L, "script timeout");
    }
}

/** 设置当前状态的超时截止时间 */
void setDeadline(lua_State* L)
{
    g_deadlines.insert(L, std::chrono::steady_clock::now()
                              + std::chrono::milliseconds(LuaPlugin::kTimeoutMs));
}

/** 清除超时记录 */
void clearDeadline(lua_State* L)
{
    g_deadlines.remove(L);
}

/**
 * 顺延当前状态的截止时间
 *
 * httpGet 这类阻塞型 API 会在 C 层停留数秒，期间指令钩子不触发；
 * 若不顺延，请求成功返回后下一次钩子会立刻判超时，把结果丢弃。
 */
void extendDeadline(lua_State* L, int extraMs)
{
    g_deadlines.insert(L, std::chrono::steady_clock::now()
                              + std::chrono::milliseconds(extraMs));
}

/**
 * 宿主 API：app.now()
 * 返回当前本地时间的格式化字符串，供脚本做时间类工具
 */
int lua_app_now(lua_State* L)
{
    const QString s = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    lua_pushstring(L, s.toUtf8().constData());
    return 1;
}

/**
 * 宿主 API：app.log(msg)
 * 脚本调试输出，写入宿主日志文件
 */
int lua_app_log(lua_State* L)
{
    const char* msg = luaL_checkstring(L, 1);
    LOG_INFO(std::string("[lua] ") + msg);
    return 0;
}

/**
 * 宿主 API：app.getFriends()
 * 返回 {"status":"ok","data":{"total":N,"friends":[...]}}，不含备注与签名
 */
int lua_app_get_friends(lua_State* L)
{
    LuaPlugin* self = pluginOf(L);
    if (!self->hasPermission(PluginPermission::Friends)) {
        return denyPermission(L, "getFriends", "friends");
    }
    return pushResult(L, PluginApiBridge::instance()->getFriends());
}

/**
 * 宿主 API：app.getCurrentChat()
 * 返回当前打开的会话 uid/name 与最近 50 条消息
 */
int lua_app_get_current_chat(lua_State* L)
{
    LuaPlugin* self = pluginOf(L);
    if (!self->hasPermission(PluginPermission::Chat)) {
        return denyPermission(L, "getCurrentChat", "chat");
    }
    return pushResult(L, PluginApiBridge::instance()->getCurrentChat());
}

/**
 * 宿主 API：app.sendMessage(uid, text)
 * 受每分钟条数限制，返回 {"status":"ok"} 或错误
 */
int lua_app_send_message(lua_State* L)
{
    LuaPlugin* self = pluginOf(L);
    if (!self->hasPermission(PluginPermission::Send)) {
        return denyPermission(L, "sendMessage", "send");
    }
    const int uid = static_cast<int>(luaL_checkinteger(L, 1));
    const char* text = luaL_checkstring(L, 2);
    return pushResult(L, PluginApiBridge::instance()->sendMessage(
                             self->pluginId(), uid, QString::fromUtf8(text)));
}

/**
 * 宿主 API：app.queryDb(sql)
 * 仅允许单条 SELECT，且只能查白名单表
 */
int lua_app_query_db(lua_State* L)
{
    LuaPlugin* self = pluginOf(L);
    if (!self->hasPermission(PluginPermission::Db)) {
        return denyPermission(L, "queryDb", "db");
    }
    const char* sql = luaL_checkstring(L, 1);
    return pushResult(L, PluginApiBridge::instance()->queryDb(QString::fromUtf8(sql)));
}

/**
 * 宿主 API：app.httpGet(url)
 * 域名白名单来自 config.ini 的 [plugin.http]，同步返回响应体
 */
int lua_app_http_get(lua_State* L)
{
    LuaPlugin* self = pluginOf(L);
    if (!self->hasPermission(PluginPermission::Http)) {
        return denyPermission(L, "httpGet", "http");
    }
    const char* url = luaL_checkstring(L, 1);
    const QString rsp = PluginApiBridge::instance()->httpGet(
        self->pluginId(), QString::fromUtf8(url));
    // 网络等待耗掉了脚本时间预算，返回后给脚本留出处理响应的时间
    extendDeadline(L, LuaPlugin::kTimeoutMs);
    return pushResult(L, rsp);
}

/**
 * 宿主 API：app.toast(msg)
 * 右上角提示条，返回 {"status":"ok"}
 */
int lua_app_toast(lua_State* L)
{
    LuaPlugin* self = pluginOf(L);
    if (!self->hasPermission(PluginPermission::Toast)) {
        return denyPermission(L, "toast", "toast");
    }
    const char* msg = luaL_checkstring(L, 1);
    return pushResult(L, PluginApiBridge::instance()->toast(QString::fromUtf8(msg)));
}

/** 读取脚本文件全部内容 */
bool readScript(const QString& path, QString& out, QString& error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法打开脚本 %1").arg(path);
        return false;
    }
    QTextStream ts(&f);
    ts.setEncoding(QStringConverter::Utf8);
    out = ts.readAll();
    f.close();
    return true;
}

/** 从栈顶取 table 的字符串字段，缺失时返回空串 */
QString getStringField(lua_State* L, const char* key)
{
    // -1 是相对索引，取字段前先固定表的位置
    const int table = lua_absindex(L, -1);
    lua_getfield(L, table, key);
    const char* v = lua_isstring(L, -1) ? lua_tostring(L, -1) : nullptr;
    const QString s = v != nullptr ? QString::fromUtf8(v) : QString();
    lua_pop(L, 1);
    return s;
}

/**
 * 把栈上 index 处的 Lua table 转成 QJsonValue
 * 连续整数键视为数组，其余视为对象；嵌套深度不做限制，脚本规模可控
 */
QJsonValue luaTableToJson(lua_State* L, int index)
{
    // 转成绝对索引：后续会往栈上 push，相对索引会失效导致读到错误位置
    index = lua_absindex(L, index);
    if (!lua_istable(L, index)) {
        if (lua_isboolean(L, index)) {
            return QJsonValue(static_cast<bool>(lua_toboolean(L, index)));
        }
        if (lua_isnumber(L, index)) {
            return QJsonValue(lua_tonumber(L, index));
        }
        if (lua_isstring(L, index)) {
            return QJsonValue(QString::fromUtf8(lua_tostring(L, index)));
        }
        return QJsonValue();
    }

    // 判断是否为数组：键从 1 连续递增
    bool isArray = true;
    int count = 0;
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        lua_pop(L, 1);
        if (!lua_isinteger(L, -1)) {
            isArray = false;
        }
        ++count;
    }

    if (isArray && count > 0) {
        QJsonArray arr;
        for (int i = 1; i <= count; ++i) {
            lua_rawgeti(L, index, i);
            arr.append(luaTableToJson(L, -1));
            lua_pop(L, 1);
        }
        return arr;
    }

    QJsonObject obj;
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        if (lua_isstring(L, -2)) {
            const QString key = QString::fromUtf8(lua_tostring(L, -2));
            obj.insert(key, luaTableToJson(L, -1));
        }
        lua_pop(L, 1);
    }
    return obj;
}
} // namespace

LuaPlugin::LuaPlugin(const PluginManifest& manifest)
    : _manifest(manifest)
    , _permissions(manifest.permissions)
{
}

LuaPlugin::~LuaPlugin()
{
    if (_L != nullptr) {
        clearDeadline(_L);
        lua_close(_L);
        _L = nullptr;
    }
}

void LuaPlugin::registerHostApi()
{
    lua_newtable(_L);
    lua_pushcfunction(_L, lua_app_now);
    lua_setfield(_L, -2, "now");
    lua_pushcfunction(_L, lua_app_log);
    lua_setfield(_L, -2, "log");
    // 数据类 API 无论是否授权都注册，未声明权限时调用返回 permission denied，
    // 便于脚本侧看到明确原因而不是「attempt to call a nil value」
    lua_pushcfunction(_L, lua_app_get_friends);
    lua_setfield(_L, -2, "getFriends");
    lua_pushcfunction(_L, lua_app_get_current_chat);
    lua_setfield(_L, -2, "getCurrentChat");
    lua_pushcfunction(_L, lua_app_send_message);
    lua_setfield(_L, -2, "sendMessage");
    lua_pushcfunction(_L, lua_app_query_db);
    lua_setfield(_L, -2, "queryDb");
    lua_pushcfunction(_L, lua_app_http_get);
    lua_setfield(_L, -2, "httpGet");
    lua_pushcfunction(_L, lua_app_toast);
    lua_setfield(_L, -2, "toast");
    lua_setglobal(_L, "app");
}

bool LuaPlugin::hasPermission(const QString& name) const
{
    return _permissions.contains(name, Qt::CaseInsensitive);
}

bool LuaPlugin::load(QString& error)
{
    _L = luaL_newstate();
    if (_L == nullptr) {
        error = QStringLiteral("创建 Lua 状态失败");
        return false;
    }
    // 把 this 存进 extraspace，C 函数里据此取插件 id 与权限
    *static_cast<LuaPlugin**>(lua_getextraspace(_L)) = this;

    // 先打开全部标准库，再从全局表移除危险项
    // 不用 luaL_requiref 逐个注册：它依赖 package.loaded，而 package 库此时可能未就绪
    luaL_openlibs(_L);
    const char* blockedGlobals[] = {
        "io", "os", "package", "debug",   // 文件/系统/模块加载/调试钩子
        "dofile", "loadfile", "load",     // 动态加载代码
        "collectgarbage",                 // 防止脚本干扰宿主 GC
        nullptr};
    for (int i = 0; blockedGlobals[i] != nullptr; ++i) {
        lua_pushnil(_L);
        lua_setglobal(_L, blockedGlobals[i]);
    }


    registerHostApi();

    const QString scriptPath = _manifest.dirPath + QLatin1Char('/') + _manifest.entry;
    QString script;
    if (!readScript(scriptPath, script, error)) {
        return false;
    }

    // 用带超时保护的 pcall 执行脚本，防止加载阶段就死循环
    setDeadline(_L);
    lua_sethook(_L, timeoutHook, LUA_MASKCOUNT, kHookCount);
    const int rc = luaL_loadbufferx(_L, script.toUtf8().constData(),
                                    static_cast<size_t>(script.toUtf8().size()),
                                    scriptPath.toUtf8().constData(), "t");
    if (rc != LUA_OK) {
        error = QStringLiteral("脚本语法错误：%1").arg(QString::fromUtf8(lua_tostring(_L, -1)));
        lua_pop(_L, 1);
        lua_sethook(_L, nullptr, 0, 0);
        return false;
    }
    if (lua_pcall(_L, 0, 0, 0) != LUA_OK) {
        error = QStringLiteral("脚本执行失败：%1").arg(QString::fromUtf8(lua_tostring(_L, -1)));
        lua_pop(_L, 1);
        lua_sethook(_L, nullptr, 0, 0);
        return false;
    }
    lua_sethook(_L, nullptr, 0, 0);

    // 脚本必须定义全局表 plugin，含 name / description / parameters
    lua_getglobal(_L, "plugin");
    if (!lua_istable(_L, -1)) {
        error = QStringLiteral("脚本缺少全局表 plugin");
        lua_pop(_L, 1);
        return false;
    }
    const int pluginTable = lua_absindex(_L, -1);

    _toolName = getStringField(_L, "name");
    _toolDescription = getStringField(_L, "description");

    lua_getfield(_L, pluginTable, "parameters");
    if (lua_istable(_L, -1)) {
        _toolParameters = luaTableToJson(_L, -1).toObject();
    }
    lua_pop(_L, 1);

    // 兼容旧写法 args_schema
    if (_toolParameters.isEmpty()) {
        lua_getfield(_L, pluginTable, "args_schema");
        if (lua_istable(_L, -1)) {
            _toolParameters = luaTableToJson(_L, -1).toObject();
        }
        lua_pop(_L, 1);
    }
    lua_pop(_L, 1);

    if (_toolName.isEmpty()) {
        error = QStringLiteral("plugin.name 为空");
        return false;
    }
    LOG_INFO("Lua 插件加载成功：" + _manifest.id.toStdString() + " 工具：" + _toolName.toStdString()
             + " 参数schema长度：" + std::to_string(QJsonDocument(_toolParameters).toJson(QJsonDocument::Compact).size()));
    return true;
}

QString LuaPlugin::invoke(const QJsonObject& args)
{
    if (_L == nullptr) {
        return QStringLiteral("{\"status\":\"error\",\"reason\":\"plugin not loaded\"}");
    }

    lua_getglobal(_L, "invoke");
    if (!lua_isfunction(_L, -1)) {
        lua_pop(_L, 1);
        return QStringLiteral("{\"status\":\"error\",\"reason\":\"invoke() not defined\"}");
    }

    // 参数以 JSON 字符串传入，脚本自行解析，避免在 C 层做深层转换
    const QByteArray argsJson = QJsonDocument(args).toJson(QJsonDocument::Compact);
    lua_pushlstring(_L, argsJson.constData(), static_cast<size_t>(argsJson.size()));

    setDeadline(_L);
    lua_sethook(_L, timeoutHook, LUA_MASKCOUNT, kHookCount);
    const int rc = lua_pcall(_L, 1, 1, 0);
    lua_sethook(_L, nullptr, 0, 0);
    clearDeadline(_L);

    if (rc != LUA_OK) {
        const QString err = QString::fromUtf8(lua_tostring(_L, -1));
        lua_pop(_L, 1);
        LOG_WARN("Lua 插件执行出错：" + err.toStdString());
        return QStringLiteral("{\"status\":\"error\",\"reason\":\"%1\"}")
            .arg(QString(err).replace(QLatin1Char('"'), QLatin1Char('\'')));
    }

    QString result;
    if (lua_isstring(_L, -1)) {
        result = QString::fromUtf8(lua_tostring(_L, -1));
    }
    lua_pop(_L, 1);
    return result;
}
