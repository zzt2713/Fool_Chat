#include "page_base.h"
#include "ElaScrollArea.h"
#include "ElaWindow.h"
#include "ElaMenu.h"
#include "ElaMenuBar.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "ElaToolButton.h"
#include "ElaMenu.h"
#include "ElaMenuBar.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "ElaToolButton.h"


Page_Base::Page_Base(QWidget *parent):ElaScrollPage(parent){
    connect(eTheme, &ElaTheme::themeModeChanged, this, [=]() {
        if (!parent)
        {
            update();
        }
    });
    setContentsMargins(20, 5, 0, 0);
}

Page_Base::~Page_Base()
{

}

void Page_Base::makeContentTransparent()
{
    // 页面自身不画底
    setAttribute(Qt::WA_StyledBackground, false);
    setAutoFillBackground(false);
    // 只处理 addCentralWidget 直接创建的那一层 ElaScrollArea：
    // 用 findChildren 不限层级会把页面内部的嵌套滚动区（如 ChatView 的 chat_area、
    // SingleColumnFeed）也一起改掉，破坏它们自己的背景逻辑。
    // 这里按"直接子控件里找 ElaScrollArea"限定范围。
    for (ElaScrollArea* area : findChildren<ElaScrollArea*>(QString(), Qt::FindDirectChildrenOnly)) {
        area->setStyleSheet(QStringLiteral("ElaScrollArea { background: transparent; border: none; }"));
        area->setAutoFillBackground(false);
        if (QWidget* vp = area->viewport()) {
            vp->setAutoFillBackground(false);
            vp->setAttribute(Qt::WA_StyledBackground, false);
        }
        // 内容根（ElaScrollPageContainer）也要透明
        if (QWidget* inner = area->widget()) {
            inner->setAutoFillBackground(false);
            inner->setAttribute(Qt::WA_StyledBackground, false);
        }
    }
}

void Page_Base::createCustomWidget(QString desText)
{
    // 顶部元素
    QWidget* customWidget = new QWidget(this);
    ElaText* subTitleText = new ElaText(this);
    subTitleText->setTextInteractionFlags(Qt::TextSelectableByMouse);
    subTitleText->setTextPixelSize(11);

    ElaMenu* documentationMenu = new ElaMenu(this);
    documentationMenu->addElaIconAction(ElaIconType::CardsBlank, "CardsBlank");
    documentationMenu->addElaIconAction(ElaIconType::EarthAmericas, "EarthAmericas");

    ElaMenu* sourceMenu = new ElaMenu(this);
    sourceMenu->addElaIconAction(ElaIconType::FireBurner, "FireBurner");
    sourceMenu->addElaIconAction(ElaIconType::Galaxy, "Galaxy~~~~");

    ElaText* descText = new ElaText(this);
    descText->setText(desText);
    descText->setTextPixelSize(13);

    QVBoxLayout* topLayout = new QVBoxLayout(customWidget);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->addWidget(subTitleText);
    topLayout->addSpacing(5);
    topLayout->addWidget(descText);
    setCustomWidget(customWidget);
}
