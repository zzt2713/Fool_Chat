#ifndef C_WINDOW_H
#define C_WINDOW_H
/******************************************************************************
*
* @file       c_window.h
* @brief      聊天界面 Function
*
* @author     Fool
* @date       2026/03/08
* @history
*****************************************************************************/

#include "ElaWindow.h"
#include "ElaSuggestBox.h"
#include <QPointer>
#include <QSet>
#include <QSystemTrayIcon>
#include "Chat_Comp/chatuseritem.h"
#include "Setting_Page/f_setting.h"
#include "Notice_Page/noticepage.h"
#include "Music_Page/musicpage.h"
#include "Chat_Page/chatdialog.h"
#include "Dynamic_Page/dynamic_page.h"
#include "Contact_Page/contactdialog.h"
#include "Editor_Page/editor_page.h"
#include "Plugin_Page/plugin_page.h"
#include "Chat_Comp/userdata.h"

class AboutPage;
class NotifyPopup;
class ShortcutPluginMgr;
class BlogPage;

class C_Window:public ElaWindow
{
    Q_OBJECT
public:
    explicit C_Window(QWidget* parent = nullptr);
    ~C_Window();

private:
    void initStatus();  // 状态栏
    void initToolBar(); // 工具栏
    void initWindow();  // 初始化窗口
    void initContent(); // 初始化界面内容
    void initClose();  // 关闭窗口
    void initGropMember();    //群成员显示   todo...
    void initGropAnnouncement(); // 群公告显示   todo...
    void initNav(); // 左侧导航
    // 事件钩子插件：把应用内事件分发给 Lua 脚本
    void initEventHooks();
    // 所有插件页面的分组统一为「插件」，首次用到时创建，空了自动移除
    QString ensurePluginGroup();
    // 若「插件」组已无任何页面，把分组也摘掉
    void cleanupPluginGroupIfEmpty();

    // widget 插件：把 nav-page 插件的 QML 控件注册成导航页。
    // 分组固定为「插件」，由本函数按需创建/移除，不混进社交动态。
    void addWidgetPluginPages();
    // 删除好友：两页 UI + 内存统一移除
    void removeFriendUi(int uid);

    template <typename T>
    void setMsgNum(T t,int n);

    F_Setting* _settingPage{nullptr};
    QString _settingKey;
    ElaText* _statusText{nullptr};
    ChatDialog* _chatDialog{nullptr};
    NoticePage* _noticePage{nullptr};
    MusicPage* _musicPage{nullptr};
    Dynamic_Page* _dynamicPage{nullptr};
    QMap<QString, QString> _pageTitleMap;
    ContactDialog* _contactDialog{nullptr};
    EditorPage * _editorPage{nullptr};
    PluginPage * _pluginPage{nullptr};
    ShortcutPluginMgr* _shortcutMgr{nullptr};
    // 页面插件对应的导航项，用于插件启停时动态增删
    QWidget* _editorHolder{nullptr};
    QString _editorNodeKey;
    QWidget* _musicHolder{nullptr};
    QString _musicNodeKey;
    QWidget* _blogHolder{nullptr};
    QString _blogNodeKey;
    BlogPage* _blogPage{nullptr};
    /** 数据页插件的导航容器：pluginId → holder */
    QMap<QString, QWidget*> _dataPageHolders;
    /** 已构建的数据页：pluginId → 页面实例（懒加载） */
    QMap<QString, QWidget*> _dataPages;
    /** widget 插件的导航节点：pluginId → nodeKey */
    QMap<QString, QString> _widgetPages;
    /** widget 插件页面容器：pluginId → holder（导航节点只建一次，启停时复用） */
    QMap<QString, QPointer<QWidget>> _widgetHolders;
    /** 已创建 QML 控件的 widget 插件，避免重复创建 */
    QSet<QString> _widgetLoaded;
    /** widget 插件专属导航分组的 key，空表示尚未创建（没有插件时不显示该组） */
    QString _pluginGroupKey;
    /** 正在重建 widget 导航项，期间忽略重复请求 */
    bool _rebuildingWidgetNav{false};
    AboutPage* _aboutPage{nullptr};
    QMap<QString, QString> _aiPageMap; // AI open_page 工具：page名 → 导航节点key
    int _contactMsg;
    QSystemTrayIcon* _trayIcon{nullptr}; // 系统托盘
    int _chatUnread{0};                  // 聊天未读（托盘角标）
    int _noticeUnread{0};                // 通知未读（托盘角标）
    void initTray();                     // 托盘图标 + 菜单
    void updateTrayBadge();              // 未读角标重绘
    void refreshApplyBadge();            // 申请角标按未处理数重算
    // 是否允许弹右下角通知：普通消息仅最小化时弹；requireMinimized=false（来电）非前台即弹
    bool shouldPopupNotice(bool requireMinimized) const;

    NotifyPopup* _notifyPopup{nullptr};  // 右下角消息通知弹窗控制器

public slots:
    void Slot_Set_Msg_Num(QWidget* p,int n);
    void slot_apply_friend(std::shared_ptr<AddFriendApply> apply);
    void slot_switch_to_chat_page();
    // AI 工具执行：open_page / window_minimize / window_center
    void slot_window_op(const QString& op, const QString& arg);
    // 删除好友回包（error 非 0 仅提示）与被删通知
    void slot_delete_friend_rsp(int uid, int error);
    void slot_delete_friend_notify(int fromuid);
    // 右下角通知：新消息 / 对方通过好友申请
    void slot_popup_text_chat_msg(std::shared_ptr<TextChatMsg> msg);
    void slot_popup_add_auth_friend(std::shared_ptr<AuthInfo> auth);
    // 通知卡片点击：激活主窗口并跳转对应页面
    void slot_notice_clicked(int kind, int uid);

Q_SIGNALS:
    Q_SIGNAL void themeButtonClicked();

signals:
    void SigContactApply(std::shared_ptr<AddFriendApply>);
    // 退出登录：通知主窗口回到登录页
    void sigLogoutRequested();

};

#endif // C_WINDOW_H
