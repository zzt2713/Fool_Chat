#ifndef KEYBINDERCOMBO_H
#define KEYBINDERCOMBO_H

#include <QString>
#include <QWidget>

/**
 * 支持组合键的按键捕获控件
 *
 * Ela 的 ElaKeyBinderContainer 未导出符号且只记单键，这里独立实现：
 * 获得焦点后拦截 KeyPress，把修饰键与主键拼成完整组合串，
 * 并在控件中央显示当前绑定。
 */
class KeyBinderCombo : public QWidget
{
    Q_OBJECT
public:
    explicit KeyBinderCombo(QWidget* parent = nullptr);

    /** 当前捕获的组合键文本，如 Ctrl+Alt+D */
    const QString& comboText() const { return _combo; }

    /** 外部设置初始按键文本 */
    void setInitialKeys(const QString& keys);

    QSize sizeHint() const override;

signals:
    /** 捕获到新的组合键；空串表示清空绑定 */
    void comboCaptured(const QString& combo);

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    QString _combo;
    Qt::KeyboardModifiers _pendingMods{Qt::NoModifier};
};

#endif // KEYBINDERCOMBO_H
