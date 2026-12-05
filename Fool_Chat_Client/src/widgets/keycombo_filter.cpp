#include "keycombo_filter.h"
#include "ElaKeyBinder.h"
#include <QApplication>

KeyComboFilter::KeyComboFilter(ElaKeyBinder* binder, QObject* parent)
    : QObject(parent)
    , _binder(binder)
{
    _pendingMods = Qt::NoModifier;
    // ElaKeyBinder 点击后会弹 ElaContentDialog，焦点落在其内部的 ElaKeyBinderContainer 上。
    // 该容器是 Ela 的私有实现，无法直接引用类型，只能在应用级按类名识别。
    if (qApp != nullptr) {
        qApp->installEventFilter(this);
    }
}

bool KeyComboFilter::eventFilter(QObject* watched, QEvent* event)
{
    if (_binder == nullptr || event->type() != QEvent::KeyPress) {
        return false;
    }

    // 判断当前焦点是否落在 Ela 的按键捕获容器上
    QWidget* focus = QApplication::focusWidget();
    const QString cls = focus ? QString::fromLatin1(focus->metaObject()->className()) : QString();
    if (focus == nullptr || !focus->isVisible()
        || !cls.contains(QLatin1String("KeyBinder"), Qt::CaseInsensitive)) {
        return false;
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

    // 退格/删除视为取消绑定
    if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
        _combo.clear();
        _pendingMods = Qt::NoModifier;
        _binder->setBinderKeyText(QString());
        emit comboCaptured(QString());
        return true;
    }

    // Esc 放弃本次输入
    if (key == Qt::Key_Escape) {
        _pendingMods = Qt::NoModifier;
        return true;
    }

    const Qt::KeyboardModifiers effective = (mods != Qt::NoModifier) ? mods : _pendingMods;
    const QKeySequence seq(effective | key);
    _combo = seq.toString(QKeySequence::NativeText);
    _pendingMods = Qt::NoModifier;

    _binder->setBinderKeyText(_combo);
    emit comboCaptured(_combo);
    return true;   // 阻止 Ela 容器把它记成单键
}