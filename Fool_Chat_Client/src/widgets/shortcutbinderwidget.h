#ifndef SHORTCUTBINDERWIDGET_H
#define SHORTCUTBINDERWIDGET_H

#include <QLabel>
#include <QString>

class KeyBinderCombo;

/**
 * 快捷键绑定控件
 *
 * 平时显示当前按键文本；点击后弹出对话框，在对话框里按键即可捕获组合键。
 * Ela 自带的 ElaKeyBinder 只记单键，因此本控件改用自绘 + 自定义捕获容器。
 */
class ShortcutBinderWidget : public QLabel
{
    Q_OBJECT
public:
    explicit ShortcutBinderWidget(const QString& keys, QWidget* parent = nullptr);

    /** 当前绑定的按键文本 */
    const QString& keys() const { return _keys; }
    void setKeys(const QString& keys);

signals:
    /** 用户确认了新的组合键；空串表示取消绑定 */
    void keysChanged(const QString& keys);

protected:
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void showCaptureDialog();
    /** 文字/描边跟随主题色（原来没设 color，亮色下会变成白字看不清） */
    void applyThemeStyle();

    QString _keys;
};

#endif // SHORTCUTBINDERWIDGET_H