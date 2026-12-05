#include "status_label.h"
#include "uitokens.h"

Status_label::Status_label(QWidget *parent):ElaText(parent),_b_online(false)
{
    setFixedSize(20,20);
    refreshStyle();
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, [this]() {
        refreshStyle();
    });
}

Status_label::~Status_label()
{

}

void Status_label::setStatus(bool b_online)
{
    _b_online = b_online;
    refreshStyle();
}

void Status_label::refreshStyle()
{
    // 圆点尺寸以控件自身宽高为准，调用方改 setFixedSize 后不用再改样式
    const int d = qMin(width(), height());
    const QString color = _b_online ? UiTokens::qss(UITokens->success())
                                    : UiTokens::qss(UITokens->textMuted());
    setStyleSheet(QStringLiteral("background-color: %1;"
                                 "border-radius: %2px;"
                                 "border: none;"
                                 "padding: 0px;")
                      .arg(color)
                      .arg(d / 2));
    setToolTip(_b_online ? QStringLiteral("在线") : QStringLiteral("离线"));
}
