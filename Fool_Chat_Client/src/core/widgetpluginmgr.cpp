#include "widgetpluginmgr.h"
#include "Logger.h"
#include "pluginmgr.h"
#include "qmlbridge.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

WidgetPluginMgr* WidgetPluginMgr::instance()
{
    static WidgetPluginMgr mgr;
    return &mgr;
}

QQuickWidget* WidgetPluginMgr::createQuickWidget(const PluginManifest& manifest, QString& error)
{
    const QString qmlPath = manifest.dirPath + QLatin1Char('/') + manifest.entry;
    if (!QFile::exists(qmlPath)) {
        error = QStringLiteral("QML 文件不存在：%1").arg(qmlPath);
        return nullptr;
    }

    auto* quick = new QQuickWidget();
    // QQuickWidget 默认会画不透明底，壁纸透不上来。要真透明必须三件套：
    //   1) clearColor 透明  2) WA_TranslucentBackground  3) WA_AlwaysStackOnTop
    // 第 3 项是 Qt 文档指定的唯一绕法（「放在它下面的控件不会透出来」）。
    // 它会破坏堆叠顺序，但插件页是整页覆盖，没有控件需要叠在它上面。
    // 早期在 initNav() 构造期创建时加它崩过，原因是抢在主窗口 show() 前
    // 固化了 HWND；现在是点击时才懒加载，时机已不同。
    quick->setClearColor(Qt::transparent);
    quick->setAttribute(Qt::WA_TranslucentBackground);
    quick->setAttribute(Qt::WA_AlwaysStackOnTop);
    quick->setResizeMode(QQuickWidget::SizeRootObjectToView);

    // QQuickWidget 的引擎默认只认 Qt 内置导入路径，
    // 部署目录下的 qml/ 模块（QtQuick.Effects、QtQuick.Shapes 等）需要显式加入，
    // 否则插件里 import 这些模块会报 "module ... is not installed"
    const QString appQmlDir =
        QCoreApplication::applicationDirPath() + QStringLiteral("/qml");
    if (!quick->engine()->importPathList().contains(appQmlDir)) {
        quick->engine()->addImportPath(appQmlDir);
    }

    // 每个插件独立桥接对象，父对象设为 quick 随控件一起销毁
    auto* bridge = new QmlBridge(quick);
    // 注入插件身份、数据目录与权限：数据 API 与本地持久化都依赖这些
    bridge->setPluginContext(manifest.id, manifest.dirPath, manifest.permissions);
    quick->rootContext()->setContextProperty(QStringLiteral("bridge"), bridge);

    // QML 运行期警告（未定义属性、绑定失败）也写日志，便于排查插件问题
    QObject::connect(quick, &QQuickWidget::statusChanged, quick,
                     [qmlPath](QQuickWidget::Status status) {
        if (status == QQuickWidget::Error) {
            LOG_WARN("QML 运行期错误：" + qmlPath.toStdString());
        }
    });

    quick->setSource(QUrl::fromLocalFile(qmlPath));
    if (quick->status() == QQuickWidget::Error) {
        QStringList errors;
        for (const QQmlError& e : quick->errors()) {
            errors << e.toString();
        }
        error = errors.join(QStringLiteral("; "));
        delete quick;
        return nullptr;
    }
    return quick;
}

/** 挂载点是否受支持 */
static bool mountSupported(const QString& mount)
{
    return mount == WidgetMount::NavPage || mount == WidgetMount::ChatToolbar
           || mount == WidgetMount::Sidebar || mount == WidgetMount::ChatPanel;
}

void WidgetPluginMgr::reload(std::function<void(const QString&)> onRemove,
                             std::function<void(Entry&)> onAdd)
{
    // 先让调用方摘掉所有导航项（此时控件还活着，导航栏指针有效）
    if (onRemove) {
        for (const Entry& e : _entries) {
            if (!e.nodeKey.isEmpty()) {
                onRemove(e.nodeKey);
            }
        }
    }
    destroyAll();

    auto mgr = PluginMgr::GetInstance();
    for (const PluginManifest& m : mgr->plugins()) {
        if (m.type != PluginType::Widget) {
            continue;
        }
        mgr->setLoadError(m.id, QString());
        if (!m.enabled) {
            continue;
        }
        if (!mountSupported(m.mount)) {
            LOG_WARN("widget 插件挂载点无效，已跳过：" + m.id.toStdString()
                     + " mount=" + m.mount.toStdString());
            continue;
        }

        // 这里只登记清单，不创建 QQuickWidget：
        // QQuickWidget 会创建原生窗口，必须在主窗口 show() 之后才建，
        // 否则会抢在 ElaWindow 之前固化 HWND，使窗口效果（云母/亚克力）失效。
        Entry entry;
        entry.pluginId = m.id;
        entry.mount = m.mount;
        entry.title = m.navTitle.isEmpty() ? m.name : m.navTitle;
        entry.icon = m.navIcon;
        entry.group = m.navGroup.isEmpty() ? QStringLiteral("社交动态") : m.navGroup;
        _entries.append(entry);

        LOG_INFO("widget 插件已登记：" + m.id.toStdString() + " mount=" + m.mount.toStdString());
    }

    // 登记完再交给调用方，避免中途失败留下半截状态
    if (onAdd) {
        for (Entry& e : _entries) {
            onAdd(e);
        }
    }
}

QList<WidgetPluginMgr::Entry> WidgetPluginMgr::entriesFor(const QString& mount) const
{
    QList<Entry> out;
    for (const Entry& e : _entries) {
        if (e.mount == mount) {
            out.append(e);
        }
    }
    return out;
}

void WidgetPluginMgr::destroyAll()
{
    // 只清记录，不删控件。holder 由调用方创建并交给导航栏/布局，
    // 导航栏的 _routeMap 持有页面裸指针，本类擅自 delete 会让下次切页段错误。
    // 真正的销毁由调用方在 removeNavigationNode 之后负责。
    for (Entry& e : _entries) {
        e.holder = nullptr;
        e.quick = nullptr;
    }
    _entries.clear();
}
