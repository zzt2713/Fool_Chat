#include "singlecolumnfeed.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QVBoxLayout>

namespace {
// 条目高度优先取 heightForWidth（正文按列宽折行），退化时用布局实测高度
int contentHeightAt(QWidget* widget, int width)
{
    if (widget == nullptr) {
        return 0;
    }
    if (widget->hasHeightForWidth()) {
        return widget->heightForWidth(width);
    }
    if (widget->layout() != nullptr) {
        return widget->layout()->totalHeightForWidth(width);
    }
    return widget->sizeHint().height();
}
} // namespace

SingleColumnFeed::SingleColumnFeed(QWidget *parent)
    : ElaScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setAutoFillBackground(false);
    viewport()->setAutoFillBackground(false);
    setStyleSheet("SingleColumnFeed { background: transparent; border: none; }");
    setAlignment(Qt::AlignLeft | Qt::AlignTop);

    _container = new QWidget(this);
    _container->setAutoFillBackground(false);
    setWidget(_container);

    auto* containerLayout = new QVBoxLayout(_container);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(0);
    containerLayout->setAlignment(Qt::AlignTop);

    // 空态占位区：无条目时水平居中显示
    _emptyHolder = new QWidget(_container);
    _emptyHolder->setAutoFillBackground(false);
    auto* emptyLayout = new QVBoxLayout(_emptyHolder);
    emptyLayout->setContentsMargins(0, 72, 0, 72);
    emptyLayout->setAlignment(Qt::AlignHCenter);
    emptyLayout->setSpacing(0);
    _emptyHolder->setVisible(false);
    containerLayout->addWidget(_emptyHolder);

    // 单列宿主：水平居中，最大宽度受限
    auto* centerRow = new QHBoxLayout();
    centerRow->setContentsMargins(0, 0, 0, 0);
    centerRow->setSpacing(0);
    centerRow->addStretch(1);

    _columnHost = new QWidget(_container);
    _columnHost->setAutoFillBackground(false);
    _columnHost->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    _columnLayout = new QVBoxLayout(_columnHost);
    _columnLayout->setContentsMargins(16, 8, 16, 32);
    _columnLayout->setSpacing(0);
    _columnLayout->setAlignment(Qt::AlignTop);
    centerRow->addWidget(_columnHost, 1000);

    centerRow->addStretch(1);
    containerLayout->addLayout(centerRow);
}

void SingleColumnFeed::setEmptyWidget(QWidget *widget)
{
    if (!widget || !_emptyHolder) {
        return;
    }
    _emptyWidget = widget;
    _emptyHolder->layout()->addWidget(widget);
    updateEmptyVisible();
}

void SingleColumnFeed::setHeaderWidget(QWidget* widget)
{
    if (widget == nullptr) {
        return;
    }
    if (_headerWidget != nullptr) {
        _columnLayout->removeWidget(_headerWidget);
        _headerWidget->deleteLater();
    }
    _headerWidget = widget;
    // 插到最前面（索引 0），条目全部排在它下面
    _columnLayout->insertWidget(0, widget);
    reflow();
}

void SingleColumnFeed::updateEmptyVisible()
{
    if (_emptyHolder) {
        _emptyHolder->setVisible(_items.isEmpty() && _emptyWidget != nullptr);
    }
}

void SingleColumnFeed::clear()
{
    qDeleteAll(_items);
    _items.clear();
    updateEmptyVisible();
}

void SingleColumnFeed::refreshLayout()
{
    reflow();
}

void SingleColumnFeed::addWidget(QWidget *widget)
{
    if (!widget) {
        return;
    }
    if (_columnWidth <= 0) {
        reflow();
    }
    if (_columnWidth <= 0) {
        return;
    }

    widget->installEventFilter(this);
    _items.append(widget);

    widget->setFixedWidth(_columnWidth);
    // 显式锁定高度=布局实测值：交给策略猜可能被拉伸，与条目内部适配形成闭环
    widget->setFixedHeight(contentHeightAt(widget, _columnWidth));

    _columnLayout->addWidget(widget);
    updateEmptyVisible();
}

void SingleColumnFeed::removeWidget(QWidget *widget)
{
    if (!widget || !_items.removeOne(widget)) {
        return;
    }
    widget->removeEventFilter(this);
    widget->setParent(nullptr);
    widget->deleteLater();
    reflow();
    updateEmptyVisible();
}

void SingleColumnFeed::reflow()
{
    int usable = viewport()->width()
        - _columnLayout->contentsMargins().left()
        - _columnLayout->contentsMargins().right();
    if (usable <= 60) {
        // 窗口尚未显示或视口异常：先给个兜底宽度，稍后 resizeEvent 会重排
        usable = 600;
    }
    // 宽屏下整列铺满可用宽度（去掉原先 720 上限，避免"两边大片空白、文字挤在中间"）
    _columnWidth = usable;
    _columnHost->setMaximumWidth(QWIDGETSIZE_MAX);

    for (QWidget* item : _items) {
        item->setFixedWidth(_columnWidth);
        item->setFixedHeight(contentHeightAt(item, _columnWidth));
    }
    // 表头（封面区）也跟随列宽
    if (_headerWidget != nullptr) {
        _headerWidget->setFixedWidth(_columnWidth);
    }
}

void SingleColumnFeed::resizeEvent(QResizeEvent *event)
{
    QScrollArea::resizeEvent(event);
    reflow();
}

bool SingleColumnFeed::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        auto *item = qobject_cast<QWidget *>(watched);
        if (item && _items.contains(item)) {
            emit itemClicked(item);
        }
    }
    return QScrollArea::eventFilter(watched, event);
}
