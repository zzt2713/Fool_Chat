#ifndef SHORTCUTPLUGIN_H
#define SHORTCUTPLUGIN_H

#include <QObject>
#include <QString>
#include <QVector>

class QShortcut;
class QWidget;

/**
 * 快捷键插件
 *
 * 插件在 shortcuts.json 里声明「按键 → 已有动作」的映射，
 * 动作复用 AI 助手的 sig_window_op 通道，不引入新逻辑。
 */
class ShortcutPluginMgr : public QObject
{
    Q_OBJECT
public:
    explicit ShortcutPluginMgr(QObject* parent = nullptr);
    ~ShortcutPluginMgr() override;

    /** 读取所有已启用的 shortcut 插件并为宿主窗口安装快捷键 */
    void install(QWidget* host);

    /** 卸载全部快捷键（重新加载前调用） */
    void uninstall();

    /** 当前实例，供设置页改完按键后触发重载 */
    static ShortcutPluginMgr* instance();

    /** 当前安装快捷键的宿主窗口 */
    QWidget* hostWidget() const { return _host; }

Q_SIGNALS:
    /** 动作触发，交回 C_Window 执行，参数与 AI 工具一致 */
    void sigAction(const QString& action, const QString& arg);

private:
    void reload(QWidget* host);

    QVector<QShortcut*> _shortcuts;
    QWidget* _host{nullptr};
    static ShortcutPluginMgr* s_instance;
};

#endif // SHORTCUTPLUGIN_H