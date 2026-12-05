#include "applyfriendlist.h"
#include "listitemdelegate.h"
#include <QEvent>
#include <QWheelEvent>
#include <QScrollBar>
#include "ElaScrollBar.h"

ApplyFriendList::ApplyFriendList(QWidget *parent)
{
    Q_UNUSED(parent);
    this->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // 与聊天/通讯录列表共用同一个委托：悬停/选中背景由主题统一管理，
    // 条目自身不再画底（否则会出现 Qt 默认的灰色选中块）
    setItemDelegate(new ListItemDelegate(this));
    setMouseTracking(true);
    // 申请列表只读展示，「同意/拒绝」用条目内的按钮
    setSelectionMode(QAbstractItemView::NoSelection);
    setFocusPolicy(Qt::NoFocus);
    // 安装事件过滤器
    this->viewport()->installEventFilter(this);
}

void ApplyFriendList::resizeEvent(QResizeEvent* event)
{
    QListWidget::resizeEvent(event);
    syncItemWidths();
}

// 列表宽度变化时同步条目 sizeHint：条目 widget 的宽度由 sizeHint 决定，
// 不同步就会按旧宽度排版，右侧「已同意」会被裁掉。
void ApplyFriendList::syncItemWidths()
{
    const int w = viewport()->width();
    if (w <= 0) {
        return;
    }
    for (int row = 0; row < count(); ++row) {
        QListWidgetItem* item = this->item(row);
        if (item == nullptr) {
            continue;
        }
        QSize hint = item->sizeHint();
        if (hint.width() != w) {
            hint.setWidth(w);
            item->setSizeHint(hint);
        }
    }
}

bool ApplyFriendList::eventFilter(QObject *watched, QEvent *event)
{

    // 检查事件是否是鼠标悬浮进入或离开
    if (watched == this->viewport()) {
        if (event->type() == QEvent::Enter) {
            // 鼠标悬浮，显示滚动条
            this->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        } else if (event->type() == QEvent::Leave) {
            // 鼠标离开，隐藏滚动条
            this->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        }
    }

    if (watched == this->viewport()) {
        if (event->type() == QEvent::MouseButtonPress) {
            emit sig_show_search(false);
        }
    }

    // 检查事件是否是鼠标滚轮事件
    if (watched == this->viewport() && event->type() == QEvent::Wheel) {
        QWheelEvent *wheelEvent = static_cast<QWheelEvent*>(event);
        int numDegrees = wheelEvent->angleDelta().y() / 8;
        int numSteps = numDegrees / 15; // 计算滚动步数

        // 设置滚动幅度
        this->verticalScrollBar()->setValue(this->verticalScrollBar()->value() - numSteps);

        return true; // 停止事件传递
    }

    return QListWidget::eventFilter(watched, event);

}
