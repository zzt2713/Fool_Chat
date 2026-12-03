#ifndef PLUGINMGR_H
#define PLUGINMGR_H

#include "F_singleton.h"
#include "plugin_api.h"
#include <QList>
#include <QObject>

/**
 * 插件管理器：扫描插件目录、解析 manifest、维护启用状态
 * 只负责发现与状态管理，具体加载动作由各类型的 Loader 完成
 */
class PluginMgr : public QObject, public F_Singleton<PluginMgr>
{
    Q_OBJECT
    friend class F_Singleton<PluginMgr>;

public:
    /** 插件根目录，即 applicationDirPath()/plugins */
    static QString pluginRoot();

    /** 重新扫描插件目录，替换内存中的插件列表 */
    void scan();

    /** 当前已发现的全部插件 */
    const QList<PluginManifest>& plugins() const { return _plugins; }

    /** 按 id 查找插件，找不到返回 nullptr */
    const PluginManifest* find(const QString& id) const;

    /** 设置启用状态并持久化 */
    void setEnabled(const QString& id, bool enabled);

    /** 当前启用的主题插件 id，空串表示使用内置配色 */
    QString activeThemeId() const;
    void setActiveThemeId(const QString& id);

    /** 读取某个插件的 manifest 与附加配置文件，失败时 error 填入原因 */
    static bool readManifest(const QString& pluginDir, PluginManifest& out, QString& error);

Q_SIGNALS:
    /** 插件列表发生变化（重新扫描后触发，插件中心据此重建卡片） */
    void sigPluginsChanged();
    /** 某个插件的启用状态变化（壁纸来源等依赖方据此刷新，不重建卡片列表） */
    void sigPluginEnabledChanged(const QString& id);

private:
    PluginMgr() = default;

    /** 读取持久化的启用状态 */
    void loadEnabledState();

    QList<PluginManifest> _plugins;
};

#endif // PLUGINMGR_H
