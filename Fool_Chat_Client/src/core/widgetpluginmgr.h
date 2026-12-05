#ifndef WIDGETPLUGINMGR_H
#define WIDGETPLUGINMGR_H

#include "plugin_api.h"
#include <QList>
#include <QString>
#include <functional>

class QQuickWidget;
class QWidget;

/**
 * widget 插件管理器
 *
 * 插件用 QML 写界面，宿主用 QQuickWidget 承载，按 manifest 的 mount 挂到不同位置：
 *   - nav-page     左侧导航栏新增一项，点开是完整页面
 *   - chat-toolbar 聊天输入框工具条右侧的快捷按钮
 *   - sidebar      左侧导航栏底部的小部件
 *   - chat-panel   聊天区右侧抽屉
 *
 * nav-page 的生命周期与导航栏强绑定：Ela 的导航栏在 _routeMap 里存页面裸指针，
 * 所以「先 removeNavigationNode 再销毁控件」的顺序不能反，否则切页段错误。
 * 为保证这个顺序，本类自己不碰导航栏，只通过回调把增删动作交给 C_Window。
 */
class WidgetPluginMgr
{
public:
    /** 一个已实例化的 widget 插件 */
    struct Entry
    {
        /** 插件 id */
        QString pluginId;
        /** 挂载点，见 WidgetMount */
        QString mount;
        /** 导航项标题（nav-page 用） */
        QString title;
        /** 导航项图标名（nav-page 用） */
        QString icon;
        /** 归属分组（nav-page 用） */
        QString group;
        /** 承载 QML 的控件 */
        QQuickWidget* quick = nullptr;
        /** 外层容器：nav-page 时交给导航栏，其他挂载点由宿主布局接管 */
        QWidget* holder = nullptr;
        /** nav-page 的导航节点 key，删除时用 */
        QString nodeKey;
    };

    static WidgetPluginMgr* instance();

    /**
     * 重新扫描并构建所有启用的 widget 插件
     *
     * onRemove 会在销毁任何控件之前调用，参数是该插件当前占用的 nodeKey，
     * 调用方据此先 removeNavigationNode 再从导航栏切走。
     * onAdd 在控件就绪后调用，参数是条目引用（可写入 nodeKey）。
     *
     * 只有 nav-page 需要这两个回调；其他挂载点的控件由调用方自己取用。
     */
    void reload(std::function<void(const QString& nodeKey)> onRemove,
                std::function<void(Entry&)> onAdd);

    /** 指定挂载点的条目（按扫描顺序） */
    QList<Entry> entriesFor(const QString& mount) const;

    /** 全部条目，供调用方逐个写入 nodeKey */
    QList<Entry>& entries() { return _entries; }

    /**
     * 创建单个插件的 QML 控件
     * 失败时 error 填入原因，返回 nullptr
     *
     * 注意：QQuickWidget 会创建原生窗口，必须在主窗口 show() 之后创建，
     * 否则会抢在 ElaWindow 之前固化 HWND，导致窗口效果（云母/亚克力）失效。
     */
    static QQuickWidget* createQuickWidget(const PluginManifest& manifest, QString& error);

    /**
     * 销毁全部控件
     *
     * 调用前必须先 removeNavigationNode（见类注释）。
     */
    void destroyAll();

private:
    WidgetPluginMgr() = default;

    QList<Entry> _entries;
};

#endif // WIDGETPLUGINMGR_H
