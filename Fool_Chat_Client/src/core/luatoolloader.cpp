#include "luatoolloader.h"
#include "aimgr.h"
#include "Logger.h"
#include "luaplugin.h"
#include "pluginmgr.h"

#include <memory>

namespace {
/**
 * 已加载的插件实例
 *
 * 生命周期跟随进程：AI 工具表里存的是裸指针，实例销毁后必须先从工具表摘掉，
 * 否则下一次工具调用会访问已释放对象。
 */
std::vector<std::unique_ptr<LuaPlugin>>& instances()
{
    static std::vector<std::unique_ptr<LuaPlugin>> list;
    return list;
}

/** 当前实例对应的工具名，卸载时逐个注销 */
QStringList& registeredTools()
{
    static QStringList names;
    return names;
}

/** 卸载全部：先摘工具表，再销毁实例（顺序不能反） */
void unloadAll()
{
    for (const QString& name : registeredTools()) {
        AiMgr::GetInstance()->unregisterTool(name);
    }
    registeredTools().clear();
    instances().clear();
}

/** 加载单个插件，成功时注册为 AI 工具 */
bool loadOne(const PluginManifest& manifest, QString& error)
{
    auto plugin = std::make_unique<LuaPlugin>(manifest);
    if (!plugin->load(error)) {
        return false;
    }

    AiTool tool;
    tool.name = plugin->toolName();
    tool.description = plugin->toolDescription();
    tool.parameters = plugin->toolParameters();
    LuaPlugin* raw = plugin.get();
    tool.handler = [raw](const QJsonObject& args) { return raw->invoke(args); };

    // 注册失败即工具名与内置工具或其他插件重名，直接拒绝整个插件，
    // 避免插件静默顶替内置实现导致 AI 行为变化而用户无感知
    if (!AiMgr::GetInstance()->registerTool(tool)) {
        error = QStringLiteral("工具名 %1 已被占用（与内置工具或其他插件重名）")
                    .arg(tool.name);
        return false;
    }
    registeredTools() << tool.name;
    instances().push_back(std::move(plugin));
    return true;
}
} // namespace

void LuaToolLoader::reload()
{
    unloadAll();

    auto mgr = PluginMgr::GetInstance();
    for (const PluginManifest& m : mgr->plugins()) {
        if (m.type != PluginType::LuaTool) {
            continue;
        }
        // 先清掉上一次的运行期状态，避免停用后卡片还挂着旧错误
        mgr->setLoadError(m.id, QString());
        mgr->setPendingRestart(m.id, false);
        if (!m.enabled) {
            continue;
        }

        QString error;
        if (!loadOne(m, error)) {
            LOG_WARN("Lua 插件加载失败：" + m.id.toStdString() + " → " + error.toStdString());
            mgr->setLoadError(m.id, error);
        }
    }
}

QStringList LuaToolLoader::loadedIds()
{
    QStringList ids;
    for (const auto& plugin : instances()) {
        if (plugin != nullptr) {
            ids << plugin->pluginId();
        }
    }
    return ids;
}

void LuaToolLoader::loadOnStartup()
{
    reload();
}
