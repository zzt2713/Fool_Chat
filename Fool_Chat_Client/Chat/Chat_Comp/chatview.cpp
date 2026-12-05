#include "chatview.h"
#include <QScrollBar>
#include <QApplication>
#include <QWheelEvent>
#include <QLabel>
#include "ElaScrollBar.h"
#include "uitokens.h"
#include <QTimer>
#include <QStyleOption>
#include <QEvent>
#include <QPainter>

ChatView::ChatView(QWidget *parent):QWidget(parent),isAppended(false)
{
    QVBoxLayout *pMainLayout = new QVBoxLayout();
    this->setLayout(pMainLayout);
    pMainLayout->setContentsMargins(0,0,0,0);

    m_pScrollArea = new ElaScrollArea();
    m_pScrollArea->setObjectName("chat_area");
    pMainLayout->addWidget(m_pScrollArea);

    QWidget *w = new QWidget(this);
    w->setObjectName("chat_bg");
    // 必须关掉自动填充，否则 QWidget 会用 palette 底色把滚动的消息区刷成实色
    w->setAutoFillBackground(false);

    QVBoxLayout *pVLayout_1 = new QVBoxLayout();
    // 消息流左右留白 + 条目间距，避免气泡贴边
    pVLayout_1->setContentsMargins(16, 12, 16, 8);
    pVLayout_1->setSpacing(10);
    pVLayout_1->addWidget(new QWidget(), 100000);
    w->setLayout(pVLayout_1);
    m_pScrollArea->setWidget(w);

    m_pScrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *pVScrollBar = m_pScrollArea->verticalScrollBar();
    connect(pVScrollBar, &ElaScrollBar::rangeChanged,this, &ChatView::onVScrollBarMoved);

    QHBoxLayout *pHLayout_2 = new QHBoxLayout();
    pHLayout_2->addWidget(pVScrollBar, 0, Qt::AlignRight);
    pHLayout_2->setContentsMargins(0,0,0,0);
    m_pScrollArea->setLayout(pHLayout_2);
    pVScrollBar->setHidden(true);

    m_pScrollArea->setWidgetResizable(true);
    m_pScrollArea->installEventFilter(this);
    initStyleSheet();

    // 空态提示：没有消息时居中显示，避免大片空白
    _emptyLabel = new QLabel("还没有消息，说点什么吧", m_pScrollArea->viewport());
    _emptyLabel->setAlignment(Qt::AlignCenter);
    _emptyLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    applyThemeStyle();
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, [this]() {
        applyThemeStyle();
    });
    updateEmptyVisible();
}

// 空态文字颜色按 token 重刷（主题切换后调用）
void ChatView::applyThemeStyle()
{
    if (_emptyLabel == nullptr) {
        return;
    }
    _emptyLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 12px;").arg(UiTokens::qss(UITokens->textSecondary())));
}

// 没有消息条目时显示空态
void ChatView::updateEmptyVisible()
{
    if (_emptyLabel == nullptr) {
        return;
    }
    auto* lay = qobject_cast<QVBoxLayout*>(m_pScrollArea->widget()->layout());
    // 布局里最后一个是撑满用的弹簧，条目数 = count - 1
    const int items = lay != nullptr ? qMax(0, lay->count() - 1) : 0;
    _emptyLabel->setGeometry(m_pScrollArea->viewport()->rect());
    _emptyLabel->setVisible(items == 0);
}

ChatView::~ChatView()
{

}

void ChatView::appendItem(QWidget *item)
{
    QVBoxLayout *vl = qobject_cast<QVBoxLayout *>(m_pScrollArea->widget()->layout());
    vl->insertWidget(vl->count()-1, item);
    isAppended = true;
    updateEmptyVisible();
}

bool ChatView::isAtBottom() const
{
    QScrollBar* bar = m_pScrollArea->verticalScrollBar();
    // 留 4px 容差：亚像素布局下 value 与 maximum 常有 1~2px 误差
    return bar->value() >= bar->maximum() - 4;
}

void ChatView::scrollToBottom()
{
    QScrollBar* bar = m_pScrollArea->verticalScrollBar();
    bar->setSliderPosition(bar->maximum());
}

void ChatView::removeItem(QWidget *item)
{
    if (!item) {
        return;
    }
    QVBoxLayout *vl = qobject_cast<QVBoxLayout *>(m_pScrollArea->widget()->layout());
    if (!vl) {
        return;
    }
    const int idx = vl->indexOf(item);
    if (idx >= 0) {
        vl->removeWidget(item);
        item->deleteLater();
    }
    updateEmptyVisible();
}

void ChatView::prependItem(QWidget *item)
{

}

void ChatView::insertItem(QWidget *before, QWidget *item)
{

}

QList<QWidget*> ChatView::items() const
{
    QList<QWidget*> out;
    auto* lay = qobject_cast<QVBoxLayout*>(m_pScrollArea->widget()->layout());
    if (lay == nullptr) {
        return out;
    }
    for (int i = 0; i < lay->count(); ++i) {
        if (QWidget* w = lay->itemAt(i)->widget()) {
            out.append(w);
        }
    }
    return out;
}

bool ChatView::eventFilter(QObject *o, QEvent *e)
{
    // Ctrl+滚轮：气泡字体缩放（拦下后不触发滚动）
    if (e->type() == QEvent::Wheel && (QApplication::keyboardModifiers() & Qt::ControlModifier)) {
        auto* we = static_cast<QWheelEvent*>(e);
        emit sigFontZoom(we->angleDelta().y() > 0);
        return true;
    }
    /*if(e->type() == QEvent::Resize && o == )
    {

    }
    else */if(e->type() == QEvent::Enter && o == m_pScrollArea)
    {
        m_pScrollArea->verticalScrollBar()->setHidden(m_pScrollArea->verticalScrollBar()->maximum() == 0);
    }
    else if(e->type() == QEvent::Leave && o == m_pScrollArea)
    {
        m_pScrollArea->verticalScrollBar()->setHidden(true);
    }
    return QWidget::eventFilter(o, e);
}

void ChatView::paintEvent(QPaintEvent *event)
{
    QStyleOption opt;
    opt.initFrom(this);
    QPainter p(this);
    style()->drawPrimitive(QStyle::PE_Widget, &opt, &p, this);
}

void ChatView::onVScrollBarMoved(int min, int max)
{
    if(isAppended) //添加item可能调用多次
    {
        QScrollBar *pVScrollBar = m_pScrollArea->verticalScrollBar();
        pVScrollBar->setSliderPosition(pVScrollBar->maximum());
        //500毫秒内可能调用多次
        QTimer::singleShot(500, [this]()
                           {
                               isAppended = false;
                           });
    }
}

void ChatView::initStyleSheet()
{

}


void ChatView::removeAllItem()
{
    QVBoxLayout *layout = qobject_cast<QVBoxLayout *>(m_pScrollArea->widget()->layout());

    int count = layout->count();

    for (int i = 0; i < count - 1; ++i) {
        QLayoutItem *item = layout->takeAt(0); // 始终从第一个控件开始删除
        if (item) {
            if (QWidget *widget = item->widget()) {
                delete widget;
            }
            delete item;
        }
    }
    updateEmptyVisible();
}

