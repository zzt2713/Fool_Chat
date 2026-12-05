#ifndef KEYCOMBO_FILTER_H
#define KEYCOMBO_FILTER_H

#include <QKeyEvent>
#include <QKeySequence>
#include <QObject>
#include <QString>

class ElaKeyBinder;

/**
 * 组合键捕获过滤器
 *
 * ElaKeyBinder 内部只用 QKeySequence(keyEvent->key())，会丢掉 Ctrl/Shift 等修饰键，
 * 导致用户无法绑定组合键。这里在它的父级提前拦截 KeyPress，
 * 拼出完整组合串写回 binder，并吞掉事件避免被 Ela 覆盖成单键。
 */
class KeyComboFilter : public QObject
{
    Q_OBJECT
public:
    explicit KeyComboFilter(ElaKeyBinder* binder, QObject* parent = nullptr);

    /** 最近一次捕获的完整组合键，如 Ctrl+Shift+D */
    const QString& comboText() const { return _combo; }

Q_SIGNALS:
    /** 用户捕获到新的组合键 */
    void comboCaptured(const QString& combo);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    ElaKeyBinder* _binder{nullptr};
    QString _combo;
    /** 累积按下的修饰键，用于单按修饰键时也给出反馈 */
    Qt::KeyboardModifiers _pendingMods;
};

#endif // KEYCOMBO_FILTER_H