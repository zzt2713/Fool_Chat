#ifndef SHORTCUTSETTINGS_H
#define SHORTCUTSETTINGS_H

#include <QMap>
#include <QString>
#include <QVector>

/**
 * 一个可配置的快捷键动作
 */
struct ShortcutAction
{
    /** 配置键，形如 open_page.chat，用于持久化 */
    QString key;
    /** 设置页显示的动作名 */
    QString label;
    /** 传给 slot_window_op 的动作名 */
    QString action;
    /** 动作参数 */
    QString arg;
    /** 出厂默认按键 */
    QString defaultKeys;
};

/**
 * 快捷键配置
 *
 * 默认值内置，用户在设置页修改后写入 ui_settings.ini 的 [shortcuts] 段，
 * 下次启动优先读用户配置。
 */
class ShortcutSettings
{
public:
    /** 全部可配置动作，顺序即设置页展示顺序 */
    static const QVector<ShortcutAction>& actions();

    /** 读取某个动作当前生效的按键（用户配置优先，否则默认值） */
    static QString keysFor(const QString& configKey);

    /** 保存用户修改的按键；传空串表示取消绑定 */
    static void setKeys(const QString& configKey, const QString& keys);

    /** 恢复全部默认值 */
    static void resetToDefaults();
};

#endif // SHORTCUTSETTINGS_H