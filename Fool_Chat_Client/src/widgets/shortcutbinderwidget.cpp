#include "shortcutbinderwidget.h"
#include "keybindercombo.h"
#include "ElaContentDialog.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QVBoxLayout>

ShortcutBinderWidget::ShortcutBinderWidget(const QString& keys, QWidget* parent)
    : QLabel(parent)
    , _keys(keys)
{
    setAlignment(Qt::AlignCenter);
    setCursor(Qt::PointingHandCursor);
    // 文字与描边都取主题色：原来只设了 border、没设 color，
    // 文字会继承全局 * 规则，切到亮色主题后变成白字压在浅底上，看不清。
    applyThemeStyle();
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this]() { applyThemeStyle(); });
    setText(keys.isEmpty() ? QStringLiteral("未绑定") : keys);
}

void ShortcutBinderWidget::applyThemeStyle()
{
    const QColor text = ElaThemeColor(eTheme->getThemeMode(), BasicText);
    const QColor border = ElaThemeColor(eTheme->getThemeMode(), BasicBorder);
    setStyleSheet(QStringLiteral(
        "QLabel { color: %1; border: 1px solid %2; border-radius: 4px;"
        "         padding: 0 10px; background: transparent; }")
                      .arg(text.name(), border.name()));
}

void ShortcutBinderWidget::setKeys(const QString& keys)
{
    _keys = keys;
    setText(keys.isEmpty() ? QStringLiteral("未绑定") : keys);
}

void ShortcutBinderWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        showCaptureDialog();
    }
    QLabel::mouseReleaseEvent(event);
}

void ShortcutBinderWidget::showCaptureDialog()
{
    auto* dlg = new ElaContentDialog(this->window());
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setLeftButtonText("取消");
    dlg->setMiddleButtonText("清空");
    dlg->setRightButtonText("确认");

    auto* content = new QWidget(dlg);
    auto* col = new QVBoxLayout(content);
    col->setContentsMargins(24, 20, 24, 12);
    col->setSpacing(14);

    auto* tip = new ElaText("按下要绑定的组合键（支持 Ctrl / Alt / Shift）", 14, content);
    tip->setWordWrap(true);
    col->addWidget(tip);

    auto* capture = new KeyBinderCombo(content);
    capture->setFixedHeight(60);
    capture->setInitialKeys(_keys);
    col->addWidget(capture);

    auto* hint = new ElaText("退格清空，Esc 放弃；按组合键后点「确认」生效", 12, content);
    hint->setWordWrap(true);
    col->addWidget(hint);
    col->addStretch();

    dlg->setCentralWidget(content);

    connect(dlg, &ElaContentDialog::rightButtonClicked, this, [this, capture, dlg]() {
        const QString text = capture->comboText();
        setKeys(text);
        emit keysChanged(text);
        dlg->close();
    });
    connect(dlg, &ElaContentDialog::middleButtonClicked, this, [capture]() {
        capture->setInitialKeys(QString());   // 清空显示
    });
    connect(dlg, &ElaContentDialog::leftButtonClicked, dlg, &QDialog::close);

    dlg->show();
    capture->setFocus();
}