#include "shortcutsettings.h"
#include <QCoreApplication>
#include "apppaths.h"
#include <QSettings>

namespace {
/** 设置文件路径，与 ui_settings.ini 其他配置保持一致 */
QString settingsPath()
{
    return AppPaths::uiSettingsFile();
}
} // namespace

const QVector<ShortcutAction>& ShortcutSettings::actions()
{
    static const QVector<ShortcutAction> list = {
        {"open_page.chat",      "打开聊天",     "open_page",        "chat",        "Alt+1"},
        {"open_page.contacts",  "打开通讯录",   "open_page",        "contacts",    "Alt+2"},
        {"open_page.notice",    "打开通知",     "open_page",        "notice",      "Alt+3"},
        {"switch_theme.dark",   "切换到深色",   "switch_theme",     "dark",        "Ctrl+Alt+D"},
        {"switch_theme.light",  "切换到浅色",   "switch_theme",     "light",       "Ctrl+Alt+L"},
        {"window_center",       "窗口居中",     "window_center",    "",            "Ctrl+Alt+W"},
        {"window_minimize",     "最小化窗口",   "window_minimize",  "",            "Ctrl+Alt+M"},
    };
    return list;
}

QString ShortcutSettings::keysFor(const QString& configKey)
{
    QSettings settings(settingsPath(), QSettings::IniFormat);
    const QString stored = settings.value(QStringLiteral("shortcuts/") + configKey).toString();
    if (!stored.isEmpty()) {
        return stored;
    }
    // 没有用户配置时回落出厂默认
    for (const ShortcutAction& a : actions()) {
        if (a.key == configKey) {
            return a.defaultKeys;
        }
    }
    return QString();
}

void ShortcutSettings::setKeys(const QString& configKey, const QString& keys)
{
    QSettings settings(settingsPath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("shortcuts/") + configKey, keys);
    settings.sync();
}

void ShortcutSettings::resetToDefaults()
{
    QSettings settings(settingsPath(), QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("shortcuts"));
    settings.remove(QString());
    settings.endGroup();
    settings.sync();
}