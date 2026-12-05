#include "keybindercombo.h"
#include "ElaTheme.h"
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QPainter>

KeyBinderCombo::KeyBinderCombo(QWidget* parent)
    : QWidget(parent)
{
    // 必须能拿焦点，否则收不到 KeyPress
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setMinimumHeight(56);
}

QSize KeyBinderCombo::sizeHint() const
{
    return QSize(260, 56);
}

void KeyBinderCombo::setInitialKeys(const QString& keys)
{
    _combo = keys;
    _pendingMods = Qt::NoModifier;
    update();
}

bool KeyBinderCombo::event(QEvent* event)
{
    if (event->type() != QEvent::KeyPress) {
        return QWidget::event(event);
    }

    auto* ke = static_cast<QKeyEvent*>(event);
    if (ke->isAutoRepeat()) {
        return true;
    }

    const int key = ke->key();
    const Qt::KeyboardModifiers mods = ke->modifiers();

    // 单独按下修饰键：累积，等真正的按键
    if (key == Qt::Key_Control || key == Qt::Key_Shift
        || key == Qt::Key_Alt || key == Qt::Key_Meta) {
        _pendingMods = mods;
        return true;
    }

    // 退格/删除：清空绑定
    if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
        _combo.clear();
        _pendingMods = Qt::NoModifier;
        update();
        emit comboCaptured(QString());
        return true;
    }

    // Esc：放弃本次输入
    if (key == Qt::Key_Escape) {
        _pendingMods = Qt::NoModifier;
        return true;
    }

    const Qt::KeyboardModifiers effective = (mods != Qt::NoModifier) ? mods : _pendingMods;
    const QKeySequence seq(effective | key);
    _combo = seq.toString(QKeySequence::NativeText);
    _pendingMods = Qt::NoModifier;

    update();
    emit comboCaptured(_combo);
    return true;
}

void KeyBinderCombo::mousePressEvent(QMouseEvent* event)
{
    // 点击即获得焦点，便于继续按键
    setFocus(Qt::MouseFocusReason);
    QWidget::mousePressEvent(event);
}

void KeyBinderCombo::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const bool hasFocus = this->hasFocus();
    const QColor border = hasFocus
        ? ElaThemeColor(eTheme->getThemeMode(), PrimaryNormal)
        : ElaThemeColor(eTheme->getThemeMode(), BasicBorder);
    const QColor bg = ElaThemeColor(eTheme->getThemeMode(), BasicBase);
    const QColor textColor = ElaThemeColor(eTheme->getThemeMode(), BasicText);

    p.setPen(QPen(border, hasFocus ? 2 : 1));
    p.setBrush(bg);
    p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 6, 6);

    const QString display = _combo.isEmpty()
        ? QStringLiteral("按下组合键…")
        : _combo;

    QFont f = font();
    f.setPixelSize(16);
    p.setFont(f);
    p.setPen(_combo.isEmpty()
                 ? ElaThemeColor(eTheme->getThemeMode(), BasicDetailsText)
                 : textColor);
    p.drawText(rect(), Qt::AlignCenter, display);
}