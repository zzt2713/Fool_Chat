#include "eventhookmgr.h"
#include "Logger.h"
#include "pluginmgr.h"

#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTextStream>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include <chrono>

namespace {
/** 一个加载好的钩子插件：独立 lua_State + 插件信息 */
struct LoadedHook
{
    /** 插件 id，日志与自动禁用时用 */
    QString pluginId;
    /** 插件展示名，自动禁用时提示用 */
    QString pluginName;
    /** 独立沙箱状态 */
    lua_State* L = nullptr;
    /** 各钩子的连续超时次数，键为钩子名 */
    QHash<QString, int> timeouts;
    /** 已因超时被自动禁用，后续事件不再调用 */
    bool disabled = false;
};

QVector<LoadedHook>& hooks()
{
    static QVector<LoadedHook> list;
    return list;
}

/** 各 lua_State 的超时截止时间 */
QHash<lua_State*, std::chrono::steady_clock::time_point> g_deadlines;

/** 超时标记：本次调用是否因超时中断，供调用方统计 */
QSet<lua_State*> g_timedOut;

void timeoutHook(lua_State* L, lua_Debug*)
{
    const auto it = g_deadlines.constFind(L);
    if (it != g_deadlines.cend() && std::chrono::steady_clock::now() > it.value()) {
        g_timedOut.insert(L);
        luaL_error(L, "hook timeout");
    }
}

/** 关闭并清空所有已加载的钩子插件 */
void closeAll()
{
    for (LoadedHook& h : hooks()) {
        if (h.L != nullptr) {
            g_deadlines.remove(h.L);
            g_timedOut.remove(h.L);
            lua_close(h.L);
            h.L = nullptr;
        }
    }
    hooks().clear();
}

/** 宿主 API：app.log(msg)，写宿主日志文件 */
int lua_hook_log(lua_State* L)
{
    const char* msg = luaL_checkstring(L, 1);
    LOG_INFO(std::string("[hook] ") + msg);
    return 0;
}

/** 宿主 API：app.now()，返回本地时间字符串 */
int lua_hook_now(lua_State* L)
{
    const QDateTime now = QDateTime::currentDateTime();
    lua_pushstring(L, now.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")).toUtf8().constData());
    return 1;
}

/** 注入最小的 app 表：钩子插件只能打日志和取时间，拿不到好友/聊天数据 */
void registerHookApi(lua_State* L)
{
    lua_newtable(L);
    lua_pushcfunction(L, lua_hook_log);
    lua_setfield(L, -2, "log");
    lua_pushcfunction(L, lua_hook_now);
    lua_setfield(L, -2, "now");
    lua_setglobal(L, "app");
}

/** 创建沙箱化的 lua_State，与 lua-tool / message-filter 同一套规则 */
lua_State* makeSandboxedState()
{
    lua_State* L = luaL_newstate();
    if (L == nullptr) {
        return nullptr;
    }
    luaL_openlibs(L);
    const char* blocked[] = {
        "io", "os", "package", "debug",
        "dofile", "loadfile", "load", "collectgarbage", nullptr};
    for (int i = 0; blocked[i] != nullptr; ++i) {
        lua_pushnil(L);
        lua_setglobal(L, blocked[i]);
    }
    registerHookApi(L);
    return L;
}

/** 读取脚本全文，失败返回空串 */
QString readScript(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return QString();
    }
    QTextStream ts(&f);
    ts.setEncoding(QStringConverter::Utf8);
    return ts.readAll();
}

/** 脚本里是否存在指定全局函数 */
bool hasFunction(lua_State* L, const char* name)
{
    lua_getglobal(L, name);
    const bool ok = lua_isfunction(L, -1);
    lua_pop(L, 1);
    return ok;
}

/**
 * 钩子参数打包成一张 Lua table
 * 用 JSON 字符串解析成 table，避免在 C 层逐字段判断类型
 */
void pushArgsTable(lua_State* L, const QJsonObject& args)
{
    const QByteArray json = QJsonDocument(args).toJson(QJsonDocument::Compact);
    // 沙箱里没有 json 库，这里手工把顶层键值转成 table（值只支持标量，够用）
    lua_newtable(L);
    for (auto it = args.begin(); it != args.end(); ++it) {
        const QJsonValue v = it.value();
        if (v.isString()) {
            lua_pushstring(L, v.toString().toUtf8().constData());
        } else if (v.isBool()) {
            lua_pushboolean(L, v.toBool() ? 1 : 0);
        } else if (v.isDouble()) {
            // 整数用 integer，避免 Lua 侧 tostring 出现 .0
            const double d = v.toDouble();
            if (d == static_cast<double>(static_cast<qint64>(d))) {
                lua_pushinteger(L, static_cast<lua_Integer>(d));
            } else {
                lua_pushnumber(L, d);
            }
        } else {
            // 对象/数组/空值统一转成 JSON 字符串，脚本自行处理
            lua_pushstring(L, QJsonDocument::fromVariant(v.toVariant())
                                   .toJson(QJsonDocument::Compact).constData());
        }
        lua_setfield(L, -2, it.key().toUtf8().constData());
    }
    Q_UNUSED(json);
}
} // namespace

QStringList EventHookMgr::supportedHooks()
{
    return {QStringLiteral("onAppStart"),
            QStringLiteral("onMessageReceived"),
            QStringLiteral("onMessageSent"),
            QStringLiteral("onFriendOnline"),
            QStringLiteral("onFriendOffline"),
            QStringLiteral("onFriendAdded"),
            QStringLiteral("onPageChanged"),
            QStringLiteral("onThemeChanged")};
}

void EventHookMgr::reload()
{
    closeAll();

    auto mgr = PluginMgr::GetInstance();
    for (const PluginManifest& m : mgr->plugins()) {
        if (m.type != PluginType::EventHook) {
            continue;
        }
        mgr->setLoadError(m.id, QString());
        if (!m.enabled) {
            continue;
        }

        const QString scriptPath = m.dirPath + QLatin1Char('/') + m.entry;
        const QString script = readScript(scriptPath);
        if (script.isEmpty()) {
            const QString err = QStringLiteral("无法打开脚本 %1").arg(scriptPath);
            LOG_WARN("事件钩子插件加载失败：" + m.id.toStdString() + " → " + err.toStdString());
            mgr->setLoadError(m.id, err);
            continue;
        }

        lua_State* L = makeSandboxedState();
        if (L == nullptr) {
            mgr->setLoadError(m.id, QStringLiteral("创建 Lua 状态失败"));
            continue;
        }

        // 加载期给足时间：脚本可能有初始化代码
        g_deadlines.insert(L, std::chrono::steady_clock::now()
                                  + std::chrono::milliseconds(2000));
        lua_sethook(L, timeoutHook, LUA_MASKCOUNT, 1000);

        const QByteArray src = script.toUtf8();
        const char* err = nullptr;
        if (luaL_loadbufferx(L, src.constData(), static_cast<size_t>(src.size()),
                             scriptPath.toUtf8().constData(), "t") != LUA_OK) {
            err = lua_tostring(L, -1);
        } else if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
            err = lua_tostring(L, -1);
        }
        lua_sethook(L, nullptr, 0, 0);
        g_deadlines.remove(L);
        g_timedOut.remove(L);

        if (err != nullptr) {
            const QString message = QString::fromUtf8(err);
            lua_pop(L, 1);
            lua_close(L);
            LOG_WARN("事件钩子插件加载失败：" + m.id.toStdString() + " → " + message.toStdString());
            mgr->setLoadError(m.id, message);
            continue;
        }

        // 至少实现一个钩子才算有效插件
        bool anyHook = false;
        for (const QString& name : supportedHooks()) {
            if (hasFunction(L, name.toUtf8().constData())) {
                anyHook = true;
                break;
            }
        }
        if (!anyHook) {
            lua_close(L);
            const QString message = QStringLiteral("未实现任何事件钩子函数");
            LOG_WARN("事件钩子插件加载失败：" + m.id.toStdString() + " → " + message.toStdString());
            mgr->setLoadError(m.id, message);
            continue;
        }

        LoadedHook h;
        h.pluginId = m.id;
        h.pluginName = m.name;
        h.L = L;
        hooks().append(h);
        LOG_INFO("事件钩子插件已加载：" + m.id.toStdString());
    }
}

void EventHookMgr::dispatch(const QString& hook, const QJsonObject& args)
{
    if (hooks().isEmpty()) {
        return;
    }
    const QByteArray hookName = hook.toUtf8();

    for (LoadedHook& h : hooks()) {
        lua_State* L = h.L;
        if (L == nullptr || h.disabled) {
            continue;
        }
        lua_getglobal(L, hookName.constData());
        if (!lua_isfunction(L, -1)) {
            lua_pop(L, 1);
            continue;
        }

        pushArgsTable(L, args);

        g_deadlines.insert(L, std::chrono::steady_clock::now()
                                  + std::chrono::milliseconds(kTimeoutMs));
        g_timedOut.remove(L);
        lua_sethook(L, timeoutHook, LUA_MASKCOUNT, kHookCount);
        const int rc = lua_pcall(L, 1, 0, 0);
        lua_sethook(L, nullptr, 0, 0);
        g_deadlines.remove(L);

        const bool timedOut = g_timedOut.remove(L) > 0;
        if (rc != LUA_OK) {
            const QString message = QString::fromUtf8(lua_tostring(L, -1));
            lua_pop(L, 1);
            LOG_WARN("事件钩子执行出错：" + h.pluginId.toStdString() + " / "
                     + hook.toStdString() + " → " + message.toStdString());
            if (timedOut) {
                const int count = h.timeouts.value(hook) + 1;
                h.timeouts.insert(hook, count);
                if (count >= kMaxTimeouts) {
                    h.disabled = true;
                    LOG_ERROR("事件钩子插件连续超时 " + std::to_string(count)
                              + " 次，已自动禁用：" + h.pluginId.toStdString());
                    PluginMgr::GetInstance()->setLoadError(
                        h.pluginId,
                        QStringLiteral("钩子 %1 连续超时 %2 次，已自动禁用").arg(hook, count));
                }
            }
            continue;
        }
        // 执行成功清零该钩子的超时计数
        h.timeouts.remove(hook);
    }
}

QStringList EventHookMgr::loadedIds()
{
    QStringList ids;
    for (const LoadedHook& h : hooks()) {
        ids << h.pluginId;
    }
    return ids;
}
