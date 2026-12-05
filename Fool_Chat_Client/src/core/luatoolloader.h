#ifndef LUA_TOOL_LOADER_H
#define LUA_TOOL_LOADER_H

#include "plugin_api.h"
#include <QStringList>
#include <vector>

class LuaPlugin;

/**
 * lua-tool 插件的加载与卸载
 *
 * 启动时加载一次；运行期插件启停时再调 reload()，
 * 让插件中心里开关的即时生效，而不是等下次启动。
 * 加载失败的原因写回 PluginMgr，供卡片展示。
 */
namespace LuaToolLoader
{
/** 重建全部工具：先卸载已注册的工具，再加载所有启用的 lua-tool 插件 */
void reload();

/** 本次运行中已成功加载的插件 id */
QStringList loadedIds();

/** 启动时调用：加载失败只记日志，卡片保持「未启用」以外的原状态 */
void loadOnStartup();
} // namespace LuaToolLoader

#endif // LUA_TOOL_LOADER_H
