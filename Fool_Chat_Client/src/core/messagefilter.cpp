#include "messagefilter.h"
#include "Logger.h"
#include "pluginmgr.h"
#include <QFile>
#include <QHash>
#include <QTextStream>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include <chrono>
#include <cstring>

namespace {
/** 一次加载好的过滤器：独立 lua_State + 插件信息 */
struct LoadedFilter
{
    QString pluginId;
    lua_State* L = nullptr;
};

QVector<LoadedFilter>& filters()
{
    static QVector<LoadedFilter> list;
    return list;
}

/** 各 lua_State 的超时截止时间，与 luaplugin 同款做法 */
QHash<lua_State*, std::chrono::steady_clock::time_point> g_deadlines;

void timeoutHook(lua_State* L, lua_Debug*)
{
    const auto it = g_deadlines.constFind(L);
    if (it != g_deadlines.cend() && std::chrono::steady_clock::now() > it.value()) {
        luaL_error(L, "script timeout");
    }
}

/** 关闭并清空所有已加载的过滤器 */
void closeAll()
{
    for (LoadedFilter& f : filters()) {
        if (f.L != nullptr) {
            g_deadlines.remove(f.L);
            lua_close(f.L);
            f.L = nullptr;
        }
    }
    filters().clear();
}

/** 创建沙箱化的 lua_State，开放 base/string/table/math，屏蔽危险库 */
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
} // namespace

void MessageFilterMgr::reload()
{
    closeAll();

    auto mgr = PluginMgr::GetInstance();
    for (const PluginManifest& m : mgr->plugins()) {
        if (m.type != PluginType::MessageFilter || !m.enabled) {
            continue;
        }
        const QString scriptPath = m.dirPath + QLatin1Char('/') + m.entry;
        const QString script = readScript(scriptPath);
        if (script.isEmpty()) {
            LOG_WARN("消息过滤插件脚本为空：" + scriptPath.toStdString());
            continue;
        }

        lua_State* L = makeSandboxedState();
        if (L == nullptr) {
            LOG_ERROR("创建 Lua 状态失败：" + m.id.toStdString());
            continue;
        }

        g_deadlines.insert(L, std::chrono::steady_clock::now()
                                  + std::chrono::milliseconds(2000));
        lua_sethook(L, timeoutHook, LUA_MASKCOUNT, 1000);

        const QByteArray src = script.toUtf8();
        if (luaL_loadbufferx(L, src.constData(), static_cast<size_t>(src.size()),
                             scriptPath.toUtf8().constData(), "t") != LUA_OK
            || lua_pcall(L, 0, 0, 0) != LUA_OK) {
            LOG_WARN("消息过滤插件加载失败：" + std::string(lua_tostring(L, -1)));
            lua_pop(L, 1);
            g_deadlines.remove(L);
            lua_close(L);
            continue;
        }
        lua_sethook(L, nullptr, 0, 0);

        // 没有 on_message 的脚本视为无效插件
        lua_getglobal(L, "on_message");
        const bool hasHook = lua_isfunction(L, -1);
        lua_pop(L, 1);
        if (!hasHook) {
            LOG_WARN("消息过滤插件缺少 on_message：" + m.id.toStdString());
            g_deadlines.remove(L);
            lua_close(L);
            continue;
        }

        LoadedFilter f;
        f.pluginId = m.id;
        f.L = L;
        filters().append(f);
        LOG_INFO("消息过滤插件已加载：" + m.id.toStdString());
    }
}

FilterResult MessageFilterMgr::filter(int fromUid, const QString& fromName, const QString& content)
{
    FilterResult result;
    QString current = content;

    for (const LoadedFilter& f : filters()) {
        lua_State* L = f.L;
        if (L == nullptr) {
            continue;
        }

        lua_getglobal(L, "on_message");
        if (!lua_isfunction(L, -1)) {
            lua_pop(L, 1);
            continue;
        }
        lua_pushinteger(L, fromUid);
        lua_pushstring(L, fromName.toUtf8().constData());
        lua_pushstring(L, current.toUtf8().constData());

        g_deadlines.insert(L, std::chrono::steady_clock::now()
                                  + std::chrono::milliseconds(2000));
        lua_sethook(L, timeoutHook, LUA_MASKCOUNT, 1000);
        const int rc = lua_pcall(L, 3, 1, 0);
        lua_sethook(L, nullptr, 0, 0);
        g_deadlines.remove(L);

        if (rc != LUA_OK) {
            LOG_WARN("消息过滤插件执行出错：" + std::string(lua_tostring(L, -1)));
            lua_pop(L, 1);
            continue;
        }

        // false → 拦截；字符串 → 替换；nil → 放行
        if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
            result.blocked = true;
            lua_pop(L, 1);
            LOG_INFO("消息被插件拦截：" + f.pluginId.toStdString());
            break;
        }
        if (lua_isstring(L, -1)) {
            current = QString::fromUtf8(lua_tostring(L, -1));
            result.replacement = current;
        }
        lua_pop(L, 1);
    }

    return result;
}
