#ifndef CONTACTUSERLIST_H
#define CONTACTUSERLIST_H
#include <QListWidget>
#include <QScrollBar>
#include <QEvent>
#include <QWheelEvent>
#include <memory>
#include "userdata.h"
#include "usermgr.h"

class ConUserItem;
class GroupTipItem;
class QLabel;

class ContactUserList: public QListWidget
{
    Q_OBJECT
public:
    ContactUserList(QWidget* parent = nullptr);
    void ShowRedPoint(bool bshow = true);
    ~ContactUserList();
    // 外部（刷新/分页）补好友条目：统一走这里，才能纳入折叠分组管理
    void addContactItem(std::shared_ptr<FriendInfo> friend_info);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void addContactUserList();
    void updateEmptyLabel();
    // 空态文字/颜色按 token 重刷（主题切换后调用）
    void applyThemeStyle();
    // 分组条右侧显示好友总数
    void updateGroupCount();
    // 新增好友条目挂到联系人分组下（折叠状态下保持隐藏）
    void insertContactRow(QListWidgetItem* item);
    ConUserItem* _add_friend_item;
    QListWidgetItem * _groupitem;
    GroupTipItem* _groupTip{nullptr};          // 联系人分组头（可折叠）
    QList<QListWidgetItem*> _contactRows;      // 好友条目（折叠时统一隐藏）
    bool _contactsExpanded{true};
    bool _load_pending;
    QLabel* _emptyLabel{nullptr}; // 空列表占位提示

public slots:
    void slot_item_clicked(QListWidgetItem *item);
    void slot_add_auth_firend(std::shared_ptr<AuthInfo>);
    void slot_auth_rsp(std::shared_ptr<AuthRsp>);
    // 好友被删除：按 uid 遍历移除条目（AI 的 -1 不处理）
    void slot_remove_contact_user(int uid);
    // 好友上下线：按 uid 遍历刷新条目状态点
    void slot_friend_status(int uid, int status);
    // 点击"联系人"分组头：展开/收起好友列表
    void slot_toggle_contacts_group();
    bool hasItemForUid(int uid) const;

signals:
    void sig_loading_contact_user();
    void sig_switch_apply_friend_page();
    void sig_switch_friend_info_page(std::shared_ptr<UserInfo> user_info);
};

#endif // CONTACTUSERLIST_H
