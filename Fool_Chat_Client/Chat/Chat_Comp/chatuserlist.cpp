#include "chatuserlist.h"
#include "usermgr.h"
#include "uitokens.h"
#include "listitemdelegate.h"
#include <QScrollBar>
#include <QDebug>
#include <QTimer>
#include <QCoreApplication>
#include <QLabel>

ChatUserList::ChatUserList(QWidget *parent):QListWidget(parent)
{
    Q_UNUSED(parent);
    this->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // 条目背景（选中主色淡底 / 悬停淡底）由委托统一绘制
    setItemDelegate(new ListItemDelegate(this));
    setMouseTracking(true);
    // 安装事件过滤器
    this->viewport()->installEventFilter(this);

    _emptyLabel = new QLabel("暂无会话，快去找个好友聊天吧", this->viewport());
    _emptyLabel->setAlignment(Qt::AlignCenter);
    _emptyLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    applyThemeStyle();
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, [this]() {
        applyThemeStyle();
        viewport()->update();
    });
    connect(model(), &QAbstractItemModel::rowsInserted, this, [this]() { updateEmptyLabel(); });
    connect(model(), &QAbstractItemModel::rowsRemoved, this, [this]() { updateEmptyLabel(); });
    updateEmptyLabel();
}

void ChatUserList::applyThemeStyle()
{
    _emptyLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 12px;").arg(UiTokens::qss(UITokens->textSecondary())));
}

void ChatUserList::updateEmptyLabel()
{
    _emptyLabel->setGeometry(viewport()->rect());
    _emptyLabel->setVisible(count() == 0);
}

void ChatUserList::resizeEvent(QResizeEvent* event)
{
    QListWidget::resizeEvent(event);
    updateEmptyLabel();
}

bool ChatUserList::eventFilter(QObject *watched, QEvent *event)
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

    // 检查事件是否是鼠标滚轮事件
    if (watched == this->viewport() && event->type() == QEvent::Wheel) {
        QWheelEvent *wheelEvent = static_cast<QWheelEvent*>(event);
        int numDegrees = wheelEvent->angleDelta().y() / 8;
        int numSteps = numDegrees / 15; // 计算滚动步数

        // 设置滚动幅度
        this->verticalScrollBar()->setValue(this->verticalScrollBar()->value() - numSteps);

        // 检查是否滚动到底部
        QScrollBar *scrollBar = this->verticalScrollBar();
        int maxScrollValue = scrollBar->maximum();
        int currentValue = scrollBar->value();
        //int pageSize = 10; // 每页加载的联系人数量

        if (maxScrollValue - currentValue <= 0) {
            auto b_loaded = UserMgr::GetInstance()->IsLoadChatFin();
            if(b_loaded){
                return true;
            }

            if(_load_pending){
                return true;
            }

            _load_pending = true;
            QTimer::singleShot(100, [this](){
                _load_pending = false;
                QCoreApplication::quit();
            });

            emit sig_loading_chat_user();
        }

        return true; // 停止事件传递
    }

    return QListWidget::eventFilter(watched, event);
}
