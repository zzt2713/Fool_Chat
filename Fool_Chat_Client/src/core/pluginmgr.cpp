#include "pluginmgr.h"
#include "imagesource.h"
#include "apppaths.h"
#include "Logger.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSettings>

namespace {
/** 宿主程序版本，插件 manifest 里的 minAppVersion 与之比较 */
const char* kAppVersion = "1.0.0";

/** 把 1.2.3 形式的版本号转成可比较的整数序列 */
QList<int> parseVersion(const QString& v)
{
    QList<int> parts;
    const QStringList segs = v.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    for (const QString& s : segs) {
        bool ok = false;
        const int n = s.toInt(&ok);
        parts.append(ok ? n : 0);
    }
    return parts;
}

/** a >= b 时返回 true */
bool versionAtLeast(const QString& a, const QString& b)
{
    const QList<int> va = parseVersion(a);
    const QList<int> vb = parseVersion(b);
    const int n = qMax(va.size(), vb.size());
    for (int i = 0; i < n; ++i) {
        const int x = i < va.size() ? va.at(i) : 0;
        const int y = i < vb.size() ? vb.at(i) : 0;
        if (x != y) {
            return x > y;
        }
    }
    return true;
}

/** 读取并解析 JSON 文件，失败时返回空对象 */
QJsonObject readJsonObject(const QString& path, QString& error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法打开 %1").arg(path);
        return {};
    }
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    f.close();
    if (pe.error != QJsonParseError::NoError) {
        error = QStringLiteral("%1 解析失败：%2").arg(path, pe.errorString());
        return {};
    }
    if (!doc.isObject()) {
        error = QStringLiteral("%1 顶层不是 JSON 对象").arg(path);
        return {};
    }
    return doc.object();
}

/** settings 里记录启用状态的键 */
QString enabledKey(const QString& id)
{
    return QStringLiteral("plugins/enabled/%1").arg(id);
}
} // namespace

QString PluginMgr::pluginRoot()
{
    // 走 AppPaths：paths.ini 里可配自定义插件目录，默认仍是 <exe>/plugins
    return AppPaths::pluginsDir();
}

bool PluginMgr::readManifest(const QString& pluginDir, PluginManifest& out, QString& error)
{
    const QString manifestPath = pluginDir + QStringLiteral("/manifest.json");
    const QJsonObject obj = readJsonObject(manifestPath, error);
    if (obj.isEmpty()) {
        return false;
    }

    PluginManifest m;
    m.id = obj.value(QLatin1String("id")).toString();
    m.name = obj.value(QLatin1String("name")).toString();
    m.version = obj.value(QLatin1String("version")).toString();
    m.author = obj.value(QLatin1String("author")).toString();
    m.description = obj.value(QLatin1String("description")).toString();
    m.homepage = obj.value(QLatin1String("homepage")).toString();
    m.type = obj.value(QLatin1String("type")).toString();
    m.entry = obj.value(QLatin1String("entry")).toString();
    m.icon = obj.value(QLatin1String("icon")).toString();
    m.minAppVersion = obj.value(QLatin1String("minAppVersion")).toString();
    m.builtin = obj.value(QLatin1String("builtin")).toBool(false);
    m.defaultEnabled = obj.value(QLatin1String("defaultEnabled")).toBool(false);
    m.dirPath = pluginDir;
    m.mount = obj.value(QLatin1String("mount")).toString();
    m.navTitle = obj.value(QLatin1String("navTitle")).toString();
    m.navIcon = obj.value(QLatin1String("navIcon")).toString();
    m.navGroup = obj.value(QLatin1String("navGroup")).toString();

    // 权限声明：未知权限名只记日志，不影响插件加载（插件可信，靠插件中心展示提醒用户）
    const QJsonArray perms = obj.value(QLatin1String("permissions")).toArray();
    const QStringList known = {
        PluginPermission::Friends, PluginPermission::Chat, PluginPermission::Send,
        PluginPermission::Db, PluginPermission::Http, PluginPermission::Toast};
    for (const QJsonValue& v : perms) {
        const QString p = v.toString().trimmed();
        if (p.isEmpty()) {
            continue;
        }
        if (!known.contains(p)) {
            LOG_WARN("插件 " + m.id.toStdString() + " 声明了未知权限：" + p.toStdString());
            continue;
        }
        m.permissions << p;
    }

    if (m.id.isEmpty() || m.name.isEmpty() || m.type.isEmpty()) {
        error = QStringLiteral("%1 缺少必填字段 id/name/type").arg(manifestPath);
        return false;
    }
    if (m.type != PluginType::Theme && m.type != PluginType::LuaTool
        && m.type != PluginType::Wallpaper && m.type != PluginType::Page
        && m.type != PluginType::MessageFilter && m.type != PluginType::Shortcut
        && m.type != PluginType::NotifyRule && m.type != PluginType::Sticker
        && m.type != PluginType::PageData && m.type != PluginType::BubbleStyle
        && m.type != PluginType::EventHook && m.type != PluginType::Widget) {
        error = QStringLiteral("%1 的 type 不支持：%2").arg(manifestPath, m.type);
        return false;
    }
    if (!m.minAppVersion.isEmpty() && !versionAtLeast(kAppVersion, m.minAppVersion)) {
        error = QStringLiteral("%1 要求宿主版本 %2，当前 %3")
                    .arg(manifestPath, m.minAppVersion, QString::fromLatin1(kAppVersion));
        return false;
    }
    // 主题之外的插件必须声明入口文件
    if ((m.type == PluginType::LuaTool || m.type == PluginType::Wallpaper
         || m.type == PluginType::MessageFilter || m.type == PluginType::Shortcut
         || m.type == PluginType::NotifyRule || m.type == PluginType::PageData
         || m.type == PluginType::BubbleStyle || m.type == PluginType::EventHook
         || m.type == PluginType::Widget)
        && m.entry.isEmpty()) {
        error = QStringLiteral("%1 缺少 entry").arg(manifestPath);
        return false;
    }

    // widget 插件必须有挂载点，否则不知道往哪放
    if (m.type == PluginType::Widget && m.mount.isEmpty()) {
        error = QStringLiteral("%1 是 widget 插件但缺少 mount").arg(manifestPath);
        return false;
    }

    out = m;
    return true;
}

void PluginMgr::scan()
{
    _plugins.clear();

    const QString root = pluginRoot();
    QDir rootDir(root);
    if (!rootDir.exists()) {
        LOG_INFO("插件目录不存在，跳过扫描：" + root.toStdString());
        emit sigPluginsChanged();
        return;
    }

    // 遍历 plugins/ 下所有含 manifest.json 的目录
    QDirIterator it(root, {QStringLiteral("manifest.json")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString pluginDir = it.fileInfo().absolutePath();

        PluginManifest m;
        QString error;
        if (!readManifest(pluginDir, m, error)) {
            LOG_WARN("插件加载失败：" + error.toStdString());
            continue;
        }

        // 同 id 重复时保留先发现的，避免目录里放了两个副本互相覆盖
        if (find(m.id) != nullptr) {
            LOG_WARN("插件 id 重复，已跳过：" + m.id.toStdString());
            continue;
        }

        _plugins.append(m);
    }

    loadEnabledState();
    ImageSources::invalidateCache();
    LOG_INFO("插件扫描完成，共 " + std::to_string(_plugins.size()) + " 个");
    emit sigPluginsChanged();
}

const PluginManifest* PluginMgr::find(const QString& id) const
{
    for (const PluginManifest& m : _plugins) {
        if (m.id == id) {
            return &m;
        }
    }
    return nullptr;
}

void PluginMgr::setEnabled(const QString& id, bool enabled)
{
    for (PluginManifest& m : _plugins) {
        if (m.id == id) {
            m.enabled = enabled;
            QSettings settings(AppPaths::uiSettingsFile(), QSettings::IniFormat);
            settings.setValue(enabledKey(id), enabled);
            settings.sync();
            // 壁纸源列表依赖启用状态，先让缓存失效再通知界面
            ImageSources::invalidateCache();
            // 延迟发信号：调用方（插件中心）会在信号回调里重建卡片并销毁发送者，
            // 同步 emit 会导致按钮在自己销毁栈上被销毁而崩溃
            QMetaObject::invokeMethod(this, [this, id]() {
                emit sigPluginEnabledChanged(id);
            }, Qt::QueuedConnection);
            return;
        }
    }
}

void PluginMgr::setLoadError(const QString& id, const QString& error)
{
    for (PluginManifest& m : _plugins) {
        if (m.id == id) {
            m.loadError = error;
            // 加载结果不是持久化状态，插件中心已建好卡片，这里只更新数据不做重建
            return;
        }
    }
}

QString PluginMgr::loadStateText(const PluginManifest& m) const
{
    if (!m.enabled) {
        return {};
    }
    if (!m.loadError.isEmpty()) {
        return QStringLiteral("加载失败：%1").arg(m.loadError);
    }
    if (m.pendingRestart) {
        return QStringLiteral("已启用，重启后生效");
    }
    return {};
}

void PluginMgr::setPendingRestart(const QString& id, bool pending)
{
    for (PluginManifest& m : _plugins) {
        if (m.id == id) {
            m.pendingRestart = pending;
            return;
        }
    }
}

QString PluginMgr::activeThemeId() const
{
    QSettings settings(AppPaths::uiSettingsFile(), QSettings::IniFormat);
    return settings.value(QStringLiteral("plugins/activeTheme")).toString();
}

void PluginMgr::setActiveThemeId(const QString& id)
{
    QSettings settings(AppPaths::uiSettingsFile(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("plugins/activeTheme"), id);
    settings.sync();
}

void PluginMgr::loadEnabledState()
{
    QSettings settings(AppPaths::uiSettingsFile(), QSettings::IniFormat);
    for (PluginManifest& m : _plugins) {
        // 无记录时采用插件声明的默认值，内置壁纸源因此首次启动即启用
        m.enabled = settings.value(enabledKey(m.id), m.defaultEnabled).toBool();
    }
}
