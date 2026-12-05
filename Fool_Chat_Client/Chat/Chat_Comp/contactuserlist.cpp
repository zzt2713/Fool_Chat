#include "contactuserlist.h"
#include "tcpmgr.h"
#include "../../src/core/global.h"
#include "listitembase.h"
#include "listitemdelegate.h"
#include "ElaTheme.h"
#include <QRandomGenerator>
#include <QLabel>
#include "conuseritem.h"
#include "grouptipitem.h"
#include "uitokens.h"

ContactUserList::ContactUserList(QWidget *parent):QListWidget(parent),_load_pending(false)
{
    this->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // 条目背景（选中主色淡底 / 悬停淡底）由委托统一绘制
    setItemDelegate(new ListItemDelegate(this));
    setMouseTracking(true);
    // 安装事件过滤器
    this->viewport()->installEventFilter(this);

    //模拟从数据库或者后端传输过来的数据,进行列表加载
    addContactUserList();
    //连接点击的信号和槽
    connect(this, &QListWidget::itemClicked, this, &ContactUserList::slot_item_clicked);
     //链接对端同意认证后通知的信号
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_add_auth_friend,this,
       &ContactUserList::slot_add_auth_firend);

    //链接自己点击同意认证后界面刷新
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_auth_rsp,this,
       &ContactUserList::slot_auth_rsp);

    //好友上下线实时刷新状态点
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_friend_status, this,
       &ContactUserList::slot_friend_status);

    // 备注修改成功：同步条目快照的 _back 后刷新显示名
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_back_updated, this,
       [this](int uid, const QString& back) {
        for (int row = 0; row < count(); ++row) {
            auto* conItem = qobject_cast<ConUserItem*>(itemWidget(item(row)));
            if (conItem && conItem->GetInfo() && conItem->GetInfo()->_uid == uid) {
                conItem->GetInfo()->_back = back;
                conItem->RefreshDisplay();
                return;
            }
        }
    });

    // 空列表占位提示（AI 入口恒在，好友区为空时仍提示）
    _emptyLabel = new QLabel("暂无更多联系人，点击右上角添加好友", this->viewport());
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

void ContactUserList::applyThemeStyle()
{
    _emptyLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 12px;").arg(UiTokens::qss(UITokens->textSecondary())));
}

void ContactUserList::updateEmptyLabel()
{
    _emptyLabel->setGeometry(viewport()->rect());
    // 列表恒有"新的朋友"入口，只有条目全空（加载前）才提示
    _emptyLabel->setVisible(count() == 0);
}

void ContactUserList::resizeEvent(QResizeEvent* event)
{
    QListWidget::resizeEvent(event);
    updateEmptyLabel();
}

void ContactUserList::ShowRedPoint(bool bshow)
{
    _add_friend_item->ShowRedPoint(bshow);
}

ContactUserList::~ContactUserList()
{

}

bool ContactUserList::eventFilter(QObject *watched, QEvent *event)
{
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
        if (maxScrollValue - currentValue <= 0) {
            // 通讯录列表查通讯录游标（IsLoadChatFin 是消息页的，两页游标独立推进）
            auto b_loaded = UserMgr::GetInstance()->IsLoadConFin();
            if(b_loaded){
                return true;
            }
            if(_load_pending){
                return true;
            }

            _load_pending = true;

            QTimer::singleShot(100, [this]() {
                _load_pending = false;
            });
            // 滚动到底部，加载新的联系人
            //发送信号通知聊天界面加载更多聊天内容
            emit sig_loading_contact_user();
        }

        return true; // 停止事件传递
    }

    return QListWidget::eventFilter(watched, event);
}

void ContactUserList::addContactUserList()
{
    // AI 机器人入口：与消息页统一置顶（uid=-1），先插入即占 index0
    auto *ai_wid = new ConUserItem();
    ai_wid->SetInfo(-1, "AI助手", ":/icons/image.png");
    ai_wid->SetItemType(ListItemType::CONTACT_USER_ITEM);
    QListWidgetItem *ai_item = new QListWidgetItem;
    ai_item->setSizeHint(ai_wid->sizeHint());
    this->addItem(ai_item);
    this->setItemWidget(ai_item, ai_wid);

    // 添加新的朋友条目（带图标的功能入口，不需要额外分组条）
    _add_friend_item = new ConUserItem();
    _add_friend_item->setObjectName("new_friend_item");
    _add_friend_item->addNewFriend();
    _add_friend_item->SetItemType(ListItemType::APPLY_FRIEND_ITEM);

    QListWidgetItem *add_item = new QListWidgetItem;
    add_item->setSizeHint(_add_friend_item->sizeHint());
    this->addItem(add_item);
    this->setItemWidget(add_item, _add_friend_item);

    // 联系人分组：可折叠，折叠时隐藏后续好友条目
    auto * groupCon = new GroupTipItem();
    groupCon->SetGroupTip(tr("联系人"));
    groupCon->SetCollapsible(true);
    groupCon->SetExpanded(true);
    groupCon->setAttribute(Qt::WA_StyledBackground, true);

    _groupitem = new QListWidgetItem;
    _groupitem->setSizeHint(groupCon->sizeHint());
    this->addItem(_groupitem);
    this->setItemWidget(_groupitem, groupCon);
    // 保持不可选中状态
    _groupitem->setFlags(_groupitem->flags() & ~Qt::ItemIsSelectable);
    _groupTip = groupCon;
    connect(groupCon, &GroupTipItem::sigClicked, this, &ContactUserList::slot_toggle_contacts_group);

    auto con_list = UserMgr::GetInstance()->GetConListPerPage();
    for(auto& con_ele : con_list){
        auto* con_user_wid = new ConUserItem();
        con_user_wid->SetInfo(con_ele);
        QListWidgetItem* item = new QListWidgetItem;
        item->setSizeHint(con_user_wid->sizeHint());
        this->addItem(item);
        this->setItemWidget(item,con_user_wid);
        con_user_wid->SetItemType(ListItemType::CONTACT_USER_ITEM);
        _contactRows.append(item);
    }
    updateGroupCount();
    // 初始页插入后必须推进游标，否则首次触底 loadMoreConUser 会再取同一页造成重复
    UserMgr::GetInstance()->UpdateContactLoadedCount();
}

// 分组条右侧显示好友总数（折叠后也能看到有多少人）
void ContactUserList::updateGroupCount()
{
    if (_groupTip != nullptr) {
        _groupTip->SetCount(QString::number(_contactRows.size()));
    }
}

void ContactUserList::slot_toggle_contacts_group()
{
    _contactsExpanded = !_contactsExpanded;
    _groupTip->SetExpanded(_contactsExpanded);
    for (QListWidgetItem* row : _contactRows) {
        row->setHidden(!_contactsExpanded);
    }
}

// 新增好友条目挂到联系人分组下（折叠状态下保持隐藏）
void ContactUserList::insertContactRow(QListWidgetItem* item)
{
    _contactRows.append(item);
    item->setHidden(!_contactsExpanded);
    updateGroupCount();
}

void ContactUserList::addContactItem(std::shared_ptr<FriendInfo> friend_info)
{
    if (friend_info == nullptr || hasItemForUid(friend_info->_uid)) {
        return;
    }
    auto* wid = new ConUserItem();
    wid->SetInfo(friend_info);
    wid->SetItemType(ListItemType::CONTACT_USER_ITEM);
    auto* item = new QListWidgetItem;
    item->setSizeHint(wid->sizeHint());
    this->addItem(item);
    this->setItemWidget(item, wid);
    insertContactRow(item);
}

void ContactUserList::slot_item_clicked(QListWidgetItem *item)
{
    QWidget* wid = this->itemWidget(item);
    if(!wid){
        return ;
    }

    ListItemBase* it = qobject_cast<ListItemBase*>(wid);
    if(!it){
        return ;
    }

    auto itemType = it->GetItemType();
    if(itemType == ListItemType::INVALID_ITEM
        || itemType == ListItemType::GROUP_TIP_ITEM){
        return;
    }

    if(itemType == ListItemType::APPLY_FRIEND_ITEM){
        // 创建对话框，提示用户
        //跳转到好友申请界面
        emit sig_switch_apply_friend_page();
        return;
    }

    if(itemType == ListItemType::CONTACT_USER_ITEM){
        // 创建对话框，提示用户
        //跳转到好友信息界面
        auto con_item = qobject_cast<ConUserItem*>(it);
        auto user_info = con_item->GetInfo();
        emit sig_switch_friend_info_page(user_info);
        return;
    }
}

void ContactUserList::slot_add_auth_firend(std::shared_ptr<AuthInfo> auth_info)
{
    bool isFriend = UserMgr::GetInstance()->CheckFriendById(auth_info->_uid);
    if(isFriend || hasItemForUid(auth_info->_uid)){
        return;
    }

    auto *con_user_wid = new ConUserItem();
    con_user_wid->SetInfo(auth_info);
    QListWidgetItem *item = new QListWidgetItem;
    item->setSizeHint(con_user_wid->sizeHint());

    // 获取 groupitem 的索引，插到分组头之后（折叠时保持隐藏）
    int index = this->row(_groupitem);
    this->insertItem(index + 1, item);
    this->setItemWidget(item, con_user_wid);
    insertContactRow(item);
}

void ContactUserList::slot_auth_rsp(std::shared_ptr<AuthRsp> auth_rsp)
{
    bool isFriend = UserMgr::GetInstance()->CheckFriendById(auth_rsp->_uid);
    if(isFriend || hasItemForUid(auth_rsp->_uid)){
        return;
    }

    auto *con_user_wid = new ConUserItem();
    // AuthRsp 重载携带备注（back），三参版会把备注丢掉
    con_user_wid->SetInfo(auth_rsp);

    QListWidgetItem *item = new QListWidgetItem;
    item->setSizeHint(con_user_wid->sizeHint());

    // 获取 groupitem 的索引，插到分组头之后（折叠时保持隐藏）
    int index = this->row(_groupitem);
    this->insertItem(index + 1, item);
    this->setItemWidget(item, con_user_wid);
    insertContactRow(item);
}


void ContactUserList::slot_remove_contact_user(int uid)
{
    if (uid == -1) {
        return;
    }
    for (int row = 0; row < count(); ++row) {
        QListWidgetItem* item = this->item(row);
        QWidget* widget = itemWidget(item);
        auto* conItem = qobject_cast<ConUserItem*>(widget);
        if (!conItem || !conItem->GetInfo() || conItem->GetInfo()->_uid != uid) {
            continue;
        }
        if (widget) {
            widget->deleteLater();
        }
        _contactRows.removeOne(item);
        delete takeItem(row);
        updateGroupCount();
        return;
    }
}

bool ContactUserList::hasItemForUid(int uid) const
{
    for (int row = 0; row < count(); ++row) {
        auto* conItem = qobject_cast<ConUserItem*>(itemWidget(item(row)));
        if (conItem && conItem->GetInfo() && conItem->GetInfo()->_uid == uid) {
            return true;
        }
    }
    return false;
}

void ContactUserList::slot_friend_status(int uid, int status)
{
    for (int row = 0; row < count(); ++row) {
        auto* conItem = qobject_cast<ConUserItem*>(itemWidget(item(row)));
        if (!conItem || !conItem->GetInfo() || conItem->GetInfo()->_uid != uid) {
            continue;
        }
        conItem->SetStatus(status);
        return;
    }
}
