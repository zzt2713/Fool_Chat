#include "grouptipitem.h"
#include "ui_grouptipitem.h"
#include "themedtext.h"
#include "uitokens.h"

#include <QMouseEvent>

GroupTipItem::GroupTipItem(QWidget *parent)
    : ListItemBase(parent)
    , ui(new Ui::GroupTipItem),_tip("")
{
    ui->setupUi(this);
    SetItemType(ListItemType::GROUP_TIP_ITEM);
    // 分组名是次级文字：淡灰/淡白
    ui->label->setTextPixelSize(11);
    ui->count_lb->setTextPixelSize(10);
    ui->arrow_lb->setTextPixelSize(9);
    BindMutedTextToTheme(ui->label);
    BindMutedTextToTheme(ui->count_lb);
    BindMutedTextToTheme(ui->arrow_lb);
    ui->count_lb->hide();
    ui->arrow_lb->hide();
    refreshStyle();
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, [this]() {
        refreshStyle();
    });
}

GroupTipItem::~GroupTipItem()
{
    delete ui;
}

QSize GroupTipItem::sizeHint() const
{
    return QSize(250, 30);
}

void GroupTipItem::SetGroupTip(QString str)
{
    _tip = str;
    ui->label->setText(str);
}

void GroupTipItem::SetCount(const QString& count)
{
    ui->count_lb->setText(count);
    ui->count_lb->setVisible(!count.isEmpty());
}

void GroupTipItem::SetExpanded(bool expanded)
{
    _expanded = expanded;
    // 用图标表达展开态，比纯文本箭头更清晰
    ui->arrow_lb->setElaIcon(expanded ? ElaIconType::AngleDown : ElaIconType::AngleRight);
    ui->arrow_lb->setVisible(_collapsible);
}

void GroupTipItem::SetCollapsible(bool collapsible)
{
    _collapsible = collapsible;
    ui->arrow_lb->setVisible(collapsible);
    if (collapsible) {
        ui->arrow_lb->setElaIcon(_expanded ? ElaIconType::AngleDown : ElaIconType::AngleRight);
        setCursor(Qt::PointingHandCursor);
    }
}

void GroupTipItem::mouseReleaseEvent(QMouseEvent* event)
{
    if (_collapsible && event->button() == Qt::LeftButton) {
        emit sigClicked();
        event->accept();
        return;
    }
    ListItemBase::mouseReleaseEvent(event);
}

// 分组条背景：不再是一条实色带，而是极淡的底 + 圆角，和条目区分但不抢眼
void GroupTipItem::refreshStyle()
{
    // 壁纸环境下分组条不铺底，只靠缩进 + 字号区分层级，避免在壁纸上是一块脏色
    QColor bg = UITokens->text();
    bg.setAlpha(0);
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral("GroupTipItem { background: transparent; border: none; }"));
}
