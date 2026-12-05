#include "c_window.h"
#include <QHBoxLayout>
#include "../core/apppaths.h"
#include <QVBoxLayout>
#include <QMetaEnum>
#include <QMetaType>
#include <QLineEdit>
#include <memory>

#include "ElaDef.h"
#include "ElaTheme.h"
#include "ElaContentDialog.h"
#include "ElaText.h"
#include "ElaMenu.h"
#include "Setting_Page/editprofiledlg.h"
#include "Chat_Comp/chattext.h"
#include "Chat_Comp/callui.h"
#include "ElaStatusBar.h"
#include "About_Page/about_page.h"
#include "Blog_Page/blog_page.h"
#include "../src/core/pagedataplugin.h"
#include "Blog_Page/genericlistpage.h"
// 后台管理页（WebEngine 内嵌）在 Linux 构建中移除
#include "../src/core/global.h"
#include "../src/widgets/msgtip.h"
#include "../src/widgets/notifypopup.h"
#include "../src/core/usermgr.h"
#include "../src/core/tcpmgr.h"
#include "../src/core/aimgr.h"
#include "../src/core/pluginmgr.h"
#include "../src/core/pluginapibridge.h"
#include "../src/core/eventhookmgr.h"
#include "../src/core/widgetpluginmgr.h"
#include <QPointer>
#include <QQuickWidget>
#include "../src/core/Logger.h"
#include "../src/core/notifyrule.h"
#include "../src/core/shortcutplugin.h"
#include "../src/core/stickerplugin.h"
#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QTimer>
#include <QPainter>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFont>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QDir>
#include <QSettings>

namespace {
/**
 * 把插件里写的图标名转成 ElaIconType
 * 只开放一组常用图标，未知名称退回默认，避免插件引用不存在的枚举
 */
ElaIconType::IconName iconFromName(const QString& name)
{
    if (name.isEmpty()) {
        return ElaIconType::Globe;
    }

    // 先查别名表：早期只开放这几个，旧插件文档与内置插件里用的名字保持不变。
    // 其中 Table / Chart 是别名——Ela 里真实枚举名是 TableCells / ChartSimple。
    static const QMap<QString, ElaIconType::IconName> aliases = {
        {"Table", ElaIconType::TableCells},
        {"Chart", ElaIconType::ChartSimple},
    };
    const auto alias = aliases.constFind(name);
    if (alias != aliases.cend()) {
        return alias.value();
    }

    // 再查 Ela 注册的枚举：3281 个图标全可用。
    // IconName 在 ElaDef.h 里注册过 Q_ENUM_CREATE，可以用 QMetaEnum 按名字反查。
    static const QMetaEnum meta = QMetaEnum::fromType<ElaIconType::IconName>();
    bool exact = false;
    const int exactValue = meta.keyToValue(name.toUtf8().constData(), &exact);
    if (exact) {
        return static_cast<ElaIconType::IconName>(exactValue);
    }

    // 大小写不敏感兜底：插件作者常写 cloud / camera 这种小写
    for (int i = 0; i < meta.keyCount(); ++i) {
        const char* key = meta.key(i);
        if (key != nullptr && name.compare(QString::fromLatin1(key), Qt::CaseInsensitive) == 0) {
            return static_cast<ElaIconType::IconName>(meta.value(i));
        }
    }

    // 都没命中才退回地球，并在日志里提示正确写法便于排查
    LOG_WARN("插件图标名无法识别，已退回 Globe：" + name.toStdString());
    return ElaIconType::Globe;
}
} // namespace

C_Window::C_Window(QWidget *parent):ElaWindow(parent),_contactMsg(0)
{
    initWindow();
    initContent();
    initClose();
    initGropAnnouncement();
    initGropMember();
    initNav();
    initStatus();
    initToolBar();
    initTray();
    InitCallUi(this);
    ADDMSG(ElaMessageBarType::Top,"聊天界面初始化成功",this,1,3000);

    // 好友申请消息连接
    qRegisterMetaType<std::shared_ptr<AddFriendApply>>("std::shared_ptr<AddFriendApply>");
    connect(TcpMgr::GetInstance().get(),&TcpMgr::sig_friend_apply,this,&C_Window::slot_apply_friend);

    // 同意申请后角标重算（ApplyFriendPage 槽先执行更新状态，这里后算）
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_auth_rsp, this,
            [this](std::shared_ptr<AuthRsp>) { refreshApplyBadge(); });

    // 好友申请结果提示
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_add_apply_result, this, [this](int error) {
        if (error == 0) {
            ADDMSG(ElaMessageBarType::Top, "申请已发送，等待对方验证", this, 1, 2500);
        }
        else if (error == SERVER_ERR_ADD_REFUSED) {
            ADDMSG(ElaMessageBarType::Top, "对方设置了不允许添加好友", this, 0, 3000);
        }
        else {
            ADDMSG(ElaMessageBarType::Top, "申请发送失败", this, 0, 3000);
        }
    });

    // 备注修改成功提示（列表刷新由各列表自己接信号）
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_back_updated, this, [this](int, const QString&) {
        ADDMSG(ElaMessageBarType::Top, "备注已更新", this, 1, 2000);
    });

    // 加好友策略保存失败提示（成功静默）
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_set_policy_rsp, this, [this](int error) {
        if (error != 0) {
            ADDMSG(ElaMessageBarType::Top, "加好友策略保存失败", this, 0, 3000);
        }
    });

    // 连接状态进状态栏：断线提示重连中，恢复后复位
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_link_state, this, [this](bool online) {
        if (online) {
            SET_STATUS(QString("欢迎回来,%1! ").arg(NAME));
        }
        else {
            SET_STATUS("连接已断开…");
        }
    });

    // AI 窗口工具执行（同线程直连，返回即视为成功）
    connect(AiMgr::GetInstance().get(), &AiMgr::sig_window_op, this,
            &C_Window::slot_window_op, Qt::DirectConnection);

    // 删除好友：回包与对端通知汇入同一套 UI 移除流程
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_delete_friend_rsp,
            this, &C_Window::slot_delete_friend_rsp);
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_delete_friend_notify,
            this, &C_Window::slot_delete_friend_notify);

    // ===== 右下角消息通知弹窗：普通消息仅最小化时提示，来电非前台即提示 =====
    _notifyPopup = new NotifyPopup(this);
    connect(_notifyPopup, &NotifyPopup::sigNoticeClicked,
            this, &C_Window::slot_notice_clicked);

    // 新聊天消息（ChatDialog 连同一信号做列表/未读，互不干扰）
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_text_chat_msg,
            this, &C_Window::slot_popup_text_chat_msg);
    // 对方通过我的好友申请
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_add_auth_friend,
            this, &C_Window::slot_popup_add_auth_friend);

    // 视频来电：主窗口不在前台（含最小化）时右下角弹卡片，点击唤起来电弹窗
    connect(CallManager::GetInstance().get(), &CallManager::sig_incoming_call,
            this, [this](int fromuid, QString callId) {
                Q_UNUSED(callId);
                if (!shouldPopupNotice(false)) {
                    return;
                }
                auto fi = UserMgr::GetInstance()->GetFriendById(fromuid);
                const QString title = fi ? fi->DisplayName() : QString::number(fromuid);
                const QString icon = fi ? fi->_icon : QString();
                const QString body =
                    (CallManager::GetInstance()->callType() == CallType::VOICE)
                        ? QStringLiteral("邀请你进行语音通话")
                        : QStringLiteral("邀请你进行视频通话");
                _notifyPopup->notify(NotifyPopup::IncomingCall, fromuid, title, body, icon);
            });

    // ===== 通话系统消息写入对话（微信式：拒接/通话时长，本地各写各的）=====
    connect(CallManager::GetInstance().get(), &CallManager::sig_rejected_by_self,
            this, [this](int peerUid) {
                if (_chatDialog) {
                    _chatDialog->AppendLocalCallMsg(peerUid, true,
                                                    QStringLiteral("已拒绝通话"));
                }
            });
    connect(CallManager::GetInstance().get(), &CallManager::sig_call_rejected,
            this, [this](int peerUid) {
                if (_chatDialog) {
                    _chatDialog->AppendLocalCallMsg(peerUid, false,
                                                    QStringLiteral("对方已拒绝通话"));
                }
            });
    connect(CallManager::GetInstance().get(), &CallManager::sig_call_ended,
            this, [this](int reason, int durationSec, int peerUid) {
                Q_UNUSED(reason);
                if (durationSec <= 0 || peerUid <= 0 || !_chatDialog) {
                    return; // 未接通的结束不写记录
                }
                const QString text =
                    durationSec < 60
                        ? QStringLiteral("通话时长 %1秒").arg(durationSec)
                        : QStringLiteral("通话时长 %1分%2秒")
                              .arg(durationSec / 60)
                              .arg(durationSec % 60);
                _chatDialog->AppendLocalCallMsg(peerUid,
                                                CallManager::GetInstance()->asCaller(), text);
            });

    // 好友/会话列表刷新回包：消息页与通讯录页共用一个请求，统一在此提示
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_friend_list_refreshed, this,
            [this](bool ok) {
                ADDMSG(ElaMessageBarType::Top, ok ? "刷新成功" : "刷新失败",
                       this, ok ? 1 : 0, 2000);
            });
}

C_Window::~C_Window()
{
    // 窗口销毁后回调里的聊天页已失效，先摘掉插件通道再删子控件
    PluginApiBridge::instance()->setChatAccessors(nullptr, nullptr);
}

void C_Window::initStatus()
{
    //状态栏
    ElaStatusBar* statusBar = new ElaStatusBar(this);
    _statusText = STAUTUS();
    // _statusText->setTextPixelSize(14);
    statusBar->addWidget(_statusText);
    // _statusText->setMaximumWidth(800);
    auto userInfo = UserMgr::GetInstance()->GetUserInfo();
    SET_STATUS(QString("UID: %1   欢迎回来,%2! ")
                   .arg(UserMgr::GetInstance()->GetUid())
                   .arg(userInfo ? userInfo->DisplayName() : QString()));
    this->setStatusBar(statusBar);
    // 设置新状态 _statusText->setText("sadasd");
}

void C_Window::initToolBar()
{

}

void C_Window::initTray()
{
    // 无托盘支持的环境（如未装扩展的 GNOME）跳过，否则 show() 可能阻塞主线程
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }
    _trayIcon = new QSystemTrayIcon(QIcon(":/icons/image.png"), this);
    _trayIcon->setToolTip("FoolChat");

    // 与主界面其他菜单保持一致，用 ElaMenu 而非原生 QMenu
    ElaMenu* trayMenu = new ElaMenu(this);
    QAction* showAct = trayMenu->addElaIconAction(ElaIconType::WindowRestore, "显示主窗口");
    trayMenu->addSeparator();
    QAction* logoutAct = trayMenu->addElaIconAction(ElaIconType::RightFromBracket, "退出登录");
    QAction* quitAct = trayMenu->addElaIconAction(ElaIconType::PowerOff, "退出");

    auto showWindow = [this]() {
        showNormal();
        raise();
        activateWindow();
    };
    connect(showAct, &QAction::triggered, this, showWindow);
    connect(_trayIcon, &QSystemTrayIcon::activated, this, [this, showWindow](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            showWindow();
        }
    });
    connect(logoutAct, &QAction::triggered, this, [this]() {
        emit sigLogoutRequested();
    });
    connect(quitAct, &QAction::triggered, this, []() {
        qApp->quit();
    });

    _trayIcon->setContextMenu(trayMenu);
    _trayIcon->show();
}

void C_Window::updateTrayBadge()
{
    if (_trayIcon == nullptr) {
        return;
    }
    const int total = _chatUnread + _noticeUnread + _contactMsg;
    QIcon base(":/icons/image.png");
    if (total <= 0) {
        _trayIcon->setIcon(base);
        return;
    }
    // 未读角标绘制到托盘图标右上角
    QPixmap pix = base.pixmap(32, 32);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(QColor("#ff4d4f"));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPoint(24, 8), 8, 8);
    p.setPen(Qt::white);
    QFont f = p.font();
    f.setPointSize(8);
    f.setBold(true);
    p.setFont(f);
    p.drawText(QRect(14, 0, 20, 16), Qt::AlignCenter, total > 99 ? QStringLiteral("99+") : QString::number(total));
    _trayIcon->setIcon(QIcon(pix));
}

void C_Window::initWindow()
{
    setIsAllowPageOpenInNewWindow(true);
    setUserInfoCardPixmap(QPixmap(UserMgr::GetInstance()->GetIcon()));  //卡片头像
    // 卡片昵称显示 nick，未设置过 nick 的账号回退为账号名
    auto user_info = UserMgr::GetInstance()->GetUserInfo();
    QString nick = user_info ? user_info->_nick : "";
    setUserInfoCardTitle(nick.isEmpty() ? QString("%1").arg(NAME) : nick);   //卡片昵称
    setUserInfoCardSubTitle(QString("%1").arg(EMAIL));   //卡片邮箱
    setWindowTitle("Fool Chat");
    setIsFixedSize(false);      // ElaWindow 默认固定大小，显式放开缩放
    setMinimumSize(1024, 640);  // 限制最小尺寸
    resize(1200, 680);          // 默认尺寸
    setNavigationBarWidth(225); //导航栏宽度
    setWindowIcon(QIcon(":/icons/image.png"));    //窗口icon
    // 中央堆栈是否透明必须跟随「窗口效果」设置：
    // 普通模式要它画实色底（否则壁纸会从页面透出来、整个窗口变半透明）；
    // 壁纸模式才关掉它，让窗口图透上来。
    QSettings uiSettings(AppPaths::uiSettingsFile(),
                         QSettings::IniFormat);
    setIsCentralStackedWidgetTransparent(uiSettings.value("paintMode", 0).toInt() != 0);
}

void C_Window::initContent()
{

}

void C_Window::initClose()
{
    ElaContentDialog* closeConfirmDialog = new ElaContentDialog(this);
    closeConfirmDialog->resize(500, 250);
    closeConfirmDialog->setStyleSheet(
        "ElaContentDialog {"
        "   background: transparent;"
        "   border-radius: 12px;"
        "}"
    );
    closeConfirmDialog->setLeftButtonText("取消");
    closeConfirmDialog->setMiddleButtonText("最小化");
    closeConfirmDialog->setRightButtonText("关闭");

    QWidget* customWidget = new QWidget(closeConfirmDialog);
    QVBoxLayout* layout = new QVBoxLayout(customWidget);
    layout->setContentsMargins(20, 30, 20, 10);

    ElaText* title = new ElaText("关闭窗口", closeConfirmDialog);
    title->setTextPixelSize(36);
    title->setTextStyle(ElaTextType::Title);

    ElaText* subTitle = new ElaText("确定要关闭窗口吗", closeConfirmDialog);
    subTitle->setTextStyle(ElaTextType::Body);

    layout->addWidget(title);
    layout->addSpacing(15);
    layout->addWidget(subTitle);
    layout->addStretch();

    closeConfirmDialog->setCentralWidget(customWidget);

    connect(closeConfirmDialog, &ElaContentDialog::rightButtonClicked, this, &QWidget::close);
    connect(closeConfirmDialog, &ElaContentDialog::middleButtonClicked, this, [=]() {
        closeConfirmDialog->close();
        showMinimized();
    });
    connect(this, &C_Window::closeButtonClicked, this, [=]() {
        closeConfirmDialog->exec();
    });

    // 禁用默认关闭
    setIsDefaultClosed(false);
}

void C_Window::initGropMember()
{
    // todo...
}

void C_Window::initGropAnnouncement()
{
    // todo...
}

void C_Window::initNav()
{
    QString chatKey,starKey,aboutKey;
    _contactDialog = new ContactDialog(this);
    _chatDialog = new ChatDialog(this);
    // 插件 app.getCurrentChat / sendMessage 的数据通道：跟随聊天页生命周期
    PluginApiBridge::instance()->setChatAccessors(
        [this]() { return _chatDialog ? _chatDialog->currentChatUid() : 0; },
        [this](int uid, const QString& text) {
            return _chatDialog != nullptr && _chatDialog->sendTextToFriend(uid, text);
        });
    _noticePage = new NoticePage(this);
    _dynamicPage = new Dynamic_Page(this);
    // 冷门页懒加载：音乐盒/编辑器/博客先占位，首次点击导航再构建，缩短首开时间
    QWidget* musicHolder = new QWidget(this);
    QWidget* editorHolder = new QWidget(this);
    QWidget* blogHolder = new QWidget(this);

    // 连接通讯录跳转聊天信号
    connect(_contactDialog, &ContactDialog::sig_jump_chat_item,
            _chatDialog, &ChatDialog::slot_jump_chat_item_from_user_info);
    // 连接切换到聊天页面信号
    connect(_contactDialog, &ContactDialog::sig_switch_to_chat_page,
            this, &C_Window::slot_switch_to_chat_page);

    addExpanderNode("聊天通讯", chatKey, ElaIconType::MessageDots);
    addPageNode("消息", _chatDialog, chatKey, ElaIconType::Comments);
    addPageNode("通讯录", _contactDialog, chatKey, ElaIconType::FileUser);
    addPageNode("通知", _noticePage, chatKey, ElaIconType::Bell);

    addExpanderNode("社交动态", starKey, ElaIconType::CalendarStar);
    // 这两页由 page 插件控制：插件禁用则导航项不注册
    auto pagePluginEnabled = [](const QString& id) {
        const PluginManifest* m = PluginMgr::GetInstance()->find(id);
        return m != nullptr && m->enabled;
    };
    // page 插件与 page-data 插件归到「插件」分组，和内置功能页分开。
    // 例外：音乐盒语义上属于社交动态里的内容消费，仍留在原分组。
    const bool hasEditor = pagePluginEnabled(QStringLiteral("com.foolchat.page.editor"));
    const bool hasMusic = pagePluginEnabled(QStringLiteral("com.foolchat.page.music"));
    const bool hasBlog = pagePluginEnabled(QStringLiteral("com.foolchat.page.blog"));
    const QVector<PageDataDesc> dataPageDescs = PageDataPlugins::all();
    const bool hasAnyPluginPage = hasEditor || hasBlog || !dataPageDescs.isEmpty();

    if (hasAnyPluginPage) {
        ensurePluginGroup();
    }
    if (hasEditor) {
        addPageNode("代码编辑器(娱乐)", editorHolder, _pluginGroupKey, ElaIconType::Code);
        _editorHolder = editorHolder;
        _editorNodeKey = editorHolder->property("ElaPageKey").toString();
    }
    if (hasMusic) {
        addPageNode("音乐盒", musicHolder, starKey, ElaIconType::Music);
        _musicHolder = musicHolder;
        _musicNodeKey = musicHolder->property("ElaPageKey").toString();
    }
    if (hasBlog) {
        addPageNode("博客文章", blogHolder, _pluginGroupKey, ElaIconType::Globe);
        _blogHolder = blogHolder;
        _blogNodeKey = blogHolder->property("ElaPageKey").toString();
    }

    // 数据页插件：插件给 JSON 描述，宿主渲染成通用列表页
    for (const PageDataDesc& desc : dataPageDescs) {
        auto* holder = new QWidget(this);
        addPageNode(desc.title, holder, _pluginGroupKey, iconFromName(desc.icon));
        _dataPageHolders.insert(desc.pluginId, holder);
    }

    // widget 插件（nav-page）：插件用 QML 画完整页面
    addWidgetPluginPages();

    addPageNode("心情树洞", _dynamicPage, starKey, ElaIconType::Star);

    // 页面插件启用状态变化时即时增删导航项
    // 延迟执行：信号可能来自插件中心按钮的 clicked 栈，同栈改导航会与卡片重建冲突
    connect(PluginMgr::GetInstance().get(), &PluginMgr::sigPluginEnabledChanged,
            this, [this, starKey, editorHolder, musicHolder, blogHolder](const QString& changedId) {
        QMetaObject::invokeMethod(this, [this, starKey, editorHolder, musicHolder, blogHolder, changedId]() {
        const PluginManifest* m = PluginMgr::GetInstance()->find(changedId);
        if (m == nullptr) {
            return;
        }
        const bool enabled = m->enabled;
        const QString id = changedId;

        // 只在页面插件变更时处理；先切走当前页再删除节点，避免 Ela 访问已移除页
        if (id == QLatin1String("com.foolchat.page.editor")) {
            if (enabled && _editorNodeKey.isEmpty()) {
                ensurePluginGroup();
                const auto result = addPageNode("代码编辑器(娱乐)", editorHolder, _pluginGroupKey, ElaIconType::Code);
                if (result == ElaNavigationType::Success) {
                    _editorNodeKey = editorHolder->property("ElaPageKey").toString();
                    _editorHolder = editorHolder;
                }
            } else if (!enabled && !_editorNodeKey.isEmpty()) {
                // 若当前停在该页，先切到聊天页再移除
                if (getCurrentNavigationPageKey() == _editorNodeKey) {
                    navigation(_chatDialog->property("ElaPageKey").toString());
                }
                if (!_editorNodeKey.isEmpty()) {
                    removeNavigationNode(_editorNodeKey);
                }
                _editorNodeKey.clear();
            }
        } else if (id == QLatin1String("com.foolchat.page.music")) {
            if (enabled && _musicNodeKey.isEmpty()) {
                const auto result = addPageNode("音乐盒", musicHolder, starKey, ElaIconType::Music);
                if (result == ElaNavigationType::Success) {
                    _musicNodeKey = musicHolder->property("ElaPageKey").toString();
                    _musicHolder = musicHolder;
                }
            } else if (!enabled && !_musicNodeKey.isEmpty()) {
                if (getCurrentNavigationPageKey() == _musicNodeKey) {
                    navigation(_chatDialog->property("ElaPageKey").toString());
                }
                if (!_musicNodeKey.isEmpty()) {
                    removeNavigationNode(_musicNodeKey);
                }
                _musicNodeKey.clear();
            }
        } else if (id == QLatin1String("com.foolchat.page.blog")) {
            if (enabled && _blogNodeKey.isEmpty()) {
                ensurePluginGroup();
                const auto result = addPageNode("博客文章", blogHolder, _pluginGroupKey, ElaIconType::Globe);
                if (result == ElaNavigationType::Success) {
                    _blogNodeKey = blogHolder->property("ElaPageKey").toString();
                    _blogHolder = blogHolder;
                }
            } else if (!enabled && !_blogNodeKey.isEmpty()) {
                if (getCurrentNavigationPageKey() == _blogNodeKey) {
                    navigation(_chatDialog->property("ElaPageKey").toString());
                }
                if (!_blogNodeKey.isEmpty()) {
                    removeNavigationNode(_blogNodeKey);
                }
                _blogNodeKey.clear();
            }
        } else if (m->type == PluginType::PageData) {
            // 数据页插件：按需创建/移除导航项，并重建页面
            if (enabled && !_dataPageHolders.contains(id)) {
                PageDataDesc desc;
                QString error;
                if (!PageDataPlugins::readDesc(*m, desc, error)) {
                    LOG_WARN("数据页插件描述无效：" + error.toStdString());
                    return;
                }
                ensurePluginGroup();
                auto* holder = new QWidget(this);
                const auto result = addPageNode(desc.title, holder, _pluginGroupKey,
                                                iconFromName(desc.icon));
                if (result == ElaNavigationType::Success) {
                    _dataPageHolders.insert(id, holder);
                } else {
                    holder->deleteLater();
                }
            } else if (!enabled && _dataPageHolders.contains(id)) {
                QWidget* holder = _dataPageHolders.take(id);
                const QString nodeKey = holder->property("ElaPageKey").toString();
                // 若当前停在该页，先切到聊天页再移除
                if (!nodeKey.isEmpty() && getCurrentNavigationPageKey() == nodeKey) {
                    navigation(_chatDialog->property("ElaPageKey").toString());
                }
                if (!nodeKey.isEmpty()) {
                    removeNavigationNode(nodeKey);
                }
                // 已构建的页面实例一并丢弃，重新启用时重新拉数据
                if (QWidget* page = _dataPages.take(id)) {
                    page->deleteLater();
                }
                holder->deleteLater();
            }
        } else if (m->type == PluginType::Widget) {
            // 整表重建：移除 → 销毁 → 重建 → 重新注册。
            // 再推迟一轮：外层 QueuedConnection 只保证离开按钮的点击栈，
            // Ela 的导航模型内部还有一次异步布局，连着两次重建会读到
            // 尚未稳定的 node 表并段错误。
            QTimer::singleShot(50, this, [this]() { addWidgetPluginPages(); });
        }

        // 任一插件页被停用后，「插件」组可能已经空了，这里统一收尾
        cleanupPluginGroupIfEmpty();
        }, Qt::QueuedConnection);
    });

    // 首次导航到冷门页时构建真实页面
    // 构建动作延后到本次点击处理结束之后：页面构造含同步 IO/解码，留在信号栈里会拖住 Ela 的切页动画
    connect(this, &ElaWindow::navigationNodeClicked, this,
            [this, musicHolder, editorHolder, blogHolder](ElaNavigationType::NavigationNodeType, QString nodeKey) {
        if (_musicPage == nullptr && nodeKey == musicHolder->property("ElaPageKey").toString()) {
            QTimer::singleShot(0, this, [this, musicHolder]() {
                if (_musicPage != nullptr || !_musicHolder) {
                    return;
                }
                _musicPage = new MusicPage(musicHolder);
                auto* lay = new QVBoxLayout(musicHolder);
                lay->setContentsMargins(0, 0, 0, 0);
                lay->addWidget(_musicPage);
            });
        }
        if (_editorPage == nullptr && nodeKey == editorHolder->property("ElaPageKey").toString()) {
            QTimer::singleShot(0, this, [this, editorHolder]() {
                if (_editorPage != nullptr || !_editorHolder) {
                    return;
                }
                _editorPage = new EditorPage(editorHolder);
                auto* lay = new QVBoxLayout(editorHolder);
                lay->setContentsMargins(0, 0, 0, 0);
                lay->addWidget(_editorPage);
            });
        }
        if (_blogPage == nullptr && nodeKey == blogHolder->property("ElaPageKey").toString()) {
            QTimer::singleShot(0, this, [this, blogHolder]() {
                if (_blogPage != nullptr || !_blogHolder) {
                    return;
                }
                _blogPage = new BlogPage(blogHolder);
                auto* lay = new QVBoxLayout(blogHolder);
                lay->setContentsMargins(0, 0, 0, 0);
                lay->addWidget(_blogPage);
            });
        }

        // widget 插件：首次点开时才创建 QQuickWidget。
        // 提前创建会抢在 ElaWindow 之前固化 HWND，导致窗口效果失效。
        for (auto it = _widgetPages.cbegin(); it != _widgetPages.cend(); ++it) {
            if (nodeKey != it.value() || _widgetLoaded.contains(it.key())) {
                continue;
            }
            const PluginManifest* m = PluginMgr::GetInstance()->find(it.key());
            if (m == nullptr) {
                continue;
            }
            QWidget* holder = nullptr;
            for (WidgetPluginMgr::Entry& e :
                 WidgetPluginMgr::instance()->entries()) {
                if (e.pluginId == it.key()) {
                    holder = e.holder;
                    break;
                }
            }
            if (holder == nullptr) {
                continue;
            }
            // 用 QPointer 防止 holder 在这 0ms 窗口内被销毁（插件被快速停用时会发生）
            QPointer<QWidget> holderGuard(holder);
            QTimer::singleShot(0, this, [this, holderGuard, m, pluginId = it.key()]() {
                if (_widgetLoaded.contains(pluginId) || holderGuard.isNull()) {
                    return;
                }
                QWidget* holder = holderGuard.data();
                QString error;
                QQuickWidget* quick = WidgetPluginMgr::createQuickWidget(*m, error);
                if (quick == nullptr) {
                    LOG_WARN("widget 插件加载失败：" + pluginId.toStdString() + " → "
                             + error.toStdString());
                    PluginMgr::GetInstance()->setLoadError(pluginId, error);
                    return;
                }
                auto* lay = new QVBoxLayout(holder);
                lay->setContentsMargins(0, 0, 0, 0);
                lay->addWidget(quick);
                _widgetLoaded.insert(pluginId);
            });
        }

        // 数据页插件：首次点击时才创建页面并拉数据
        for (auto it = _dataPageHolders.cbegin(); it != _dataPageHolders.cend(); ++it) {
            QWidget* holder = it.value();
            if (holder == nullptr || _dataPages.contains(it.key())
                || nodeKey != holder->property("ElaPageKey").toString()) {
                continue;
            }
            PageDataDesc desc;
            QString error;
            const PluginManifest* m = PluginMgr::GetInstance()->find(it.key());
            if (m == nullptr || !PageDataPlugins::readDesc(*m, desc, error)) {
                continue;
            }
            auto* page = new GenericListPage(desc, holder);
            auto* lay = new QVBoxLayout(holder);
            lay->setContentsMargins(0, 0, 0, 0);
            lay->addWidget(page);
            _dataPages.insert(it.key(), page);
        }
    });
    QString aboutPageKey;
    _aboutPage = new AboutPage(this);
    addFooterNode("关于", _aboutPage, aboutPageKey, 0, ElaIconType::CircleInfo);

    QString pluginKey;
    _pluginPage = new PluginPage(this);
    addFooterNode("插件中心", _pluginPage, pluginKey, 0, ElaIconType::PuzzlePiece);

    // widget 插件：sidebar 挂载点，作为页脚导航项排在「设置」之前。
    // Ela 没有提供往导航栏底部塞任意控件的接口，页脚节点是最接近的落点。
    for (WidgetPluginMgr::Entry& e : WidgetPluginMgr::instance()->entries()) {
        if (e.mount != WidgetMount::Sidebar) {
            continue;
        }
        const PluginManifest* m = PluginMgr::GetInstance()->find(e.pluginId);
        if (m == nullptr) {
            continue;
        }
        QString error;
        QQuickWidget* quick = WidgetPluginMgr::createQuickWidget(*m, error);
        if (quick == nullptr) {
            LOG_WARN("sidebar 插件加载失败：" + e.pluginId.toStdString() + " → "
                     + error.toStdString());
            PluginMgr::GetInstance()->setLoadError(e.pluginId, error);
            continue;
        }
        auto* holder = new QWidget(this);
        auto* lay = new QVBoxLayout(holder);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->addWidget(quick);
        e.holder = holder;
        QString sidebarKey;
        addFooterNode(e.title, holder, sidebarKey, 0, iconFromName(e.icon));
        e.nodeKey = sidebarKey;
    }

    QString settingKey;
    _settingPage = new F_Setting(this);
    addFooterNode("设置", _settingPage, settingKey, 0, ElaIconType::Gear);

    // 用户卡片点击弹菜单：编辑资料 / 设置 / 退出登录
    connect(this, &ElaWindow::userInfoCardClicked, this, [this, settingKey]() {
        ElaMenu menu(this);
        QAction* profileAct = menu.addAction(QStringLiteral("编辑资料"));
        QAction* settingAct = menu.addAction(QStringLiteral("设置"));
        menu.addSeparator();
        QAction* logoutAct = menu.addAction(QStringLiteral("退出登录"));

        QAction* chosen = menu.exec(QCursor::pos());
        if (chosen == profileAct) {
            auto* dlg = new EditProfileDlg(this);
            dlg->setAttribute(Qt::WA_DeleteOnClose);
            dlg->show();
        }
        else if (chosen == settingAct) {
            navigation(settingKey);
        }
        else if (chosen == logoutAct) {
            emit sigLogoutRequested();
        }
    });

    // 展开导航（含「插件」组：否则新装的插件页要手动点开才看得到）
    expandNavigationNode(chatKey);
    expandNavigationNode(starKey);
    if (!_pluginGroupKey.isEmpty()) {
        expandNavigationNode(_pluginGroupKey);
    }

    connect(_noticePage,&NoticePage::sig_num_msg,this,&C_Window::Slot_Set_Msg_Num);

    // 聊天页未读总数 → 导航"聊天"节点红点 + 托盘角标
    connect(_chatDialog, &ChatDialog::sig_chat_unread, this, [this](int total) {
        setMsgNum(_chatDialog, total);
        _chatUnread = total;
        updateTrayBadge();
    });

    // 头像点击跳好友资料页：切到通讯录并展示该好友
    connect(_chatDialog, &ChatDialog::sig_show_friend_profile, this, [this](int uid) {
        navigation(_contactDialog->property("ElaPageKey").toString());
        _contactDialog->ShowFriendInfo(uid);
    });

    // 点"消息"导航节点：有未读则直达第一个未读会话
    connect(this, &ElaWindow::navigationNodeClicked, this,
            [this](ElaNavigationType::NavigationNodeType, QString nodeKey) {
        if (nodeKey == _chatDialog->property("ElaPageKey").toString()) {
            _chatDialog->openFirstUnread();
        }
    });

    // 离线期间积压的好友申请：按未处理数补角标
    refreshApplyBadge();
    updateTrayBadge();

    // 测试信号链接
    _noticePage->loadData();

    // AI open_page 工具映射：页面节点用 widget 属性里的 key，footer 节点用创建时输出的 key
    _aiPageMap.insert("chat", _chatDialog->property("ElaPageKey").toString());
    _aiPageMap.insert("contacts", _contactDialog->property("ElaPageKey").toString());
    _aiPageMap.insert("notice", _noticePage->property("ElaPageKey").toString());
    _aiPageMap.insert("dynamics", _dynamicPage->property("ElaPageKey").toString());
    _aiPageMap.insert("music", musicHolder->property("ElaPageKey").toString());
    _aiPageMap.insert("editor", editorHolder->property("ElaPageKey").toString());
    _aiPageMap.insert("setting", settingKey);
    _aiPageMap.insert("settings", settingKey);
    _aiPageMap.insert("about", _aboutPage->property("ElaPageKey").toString());

    // 安装快捷键插件：按键触发复用 AI 的动作通道
    _shortcutMgr = new ShortcutPluginMgr(this);
    connect(_shortcutMgr, &ShortcutPluginMgr::sigAction,
            this, &C_Window::slot_window_op, Qt::DirectConnection);
    _shortcutMgr->install(this);

    // 插件启停后重装快捷键、重读通知规则
    connect(PluginMgr::GetInstance().get(), &PluginMgr::sigPluginEnabledChanged,
            this, [this](const QString&) {
        _shortcutMgr->install(this);
        NotifyRuleMgr::reload();
        StickerPluginMgr::reload();
    });

    // 插件目录重新扫描后重建 widget 页面（scan() 会清空插件列表，旧页面必须重建）
    connect(PluginMgr::GetInstance().get(), &PluginMgr::sigPluginsChanged,
            this, [this, starKey]() {
        // 同样不要预清 _widgetPages / _widgetLoaded：
        // addWidgetPluginPages 的移除回调需要它们才能找回 ownerId，
        // 并顺带执行 _widgetLoaded.remove()，清早了就漏删。
        addWidgetPluginPages();
    });

    initEventHooks();
}

// 所有插件页面共用一个「插件」分组。首次需要时创建，返回组 key。
//
// 分组一旦建成就常驻不删：Ela 的 removeNode 对 category 节点会连带删子页，
// 但内部 _compactMenuMap / _suggestDataList 的清理不完整，反复建删后
// addPageNode 里 getNavigationNode() 会返回空指针并段错误。
// 留一个空分组标题对用户无害，比崩溃好。
QString C_Window::ensurePluginGroup()
{
    if (_pluginGroupKey.isEmpty()) {
        addExpanderNode(QStringLiteral("插件"), _pluginGroupKey, ElaIconType::PuzzlePiece);
        if (!_pluginGroupKey.isEmpty()) {
            LOG_INFO("已创建「插件」导航分组");
        }
    }
    return _pluginGroupKey;
}

// 「插件」组内一个页面都不剩时，把分组本身也摘掉，避免留下空标题
void C_Window::cleanupPluginGroupIfEmpty()
{
    // 分组一旦创建就常驻，不再删除。
    // 原因：Ela 的 addExpanderNode / removeNavigationNode 对同一分组反复
    // 创建与销毁时，navigationModel 内部状态会残留，配合子页增删很快段错误。
    // 空分组只是个标题，留着不影响使用，换稳定性。
    Q_UNUSED(_pluginGroupKey);
}

// widget 插件：把每个 nav-page 插件的 QML 控件注册成导航页
//
// 全部归到专属的「插件」分组，不混进「社交动态」。
//
// 关键约束：**导航项一旦创建就不删除**，插件停用时只把 holder 从栈里移出去。
// Ela 的 addPageNode / removeNavigationNode 对同一个 expander 反复增删子节点时，
// 内部 navigationModel 与 _compactMenuMap 会残留引用，连续三两轮就段错误。
// 换成「只增不删」，导航结构不再变动，彻底规避这个问题。
// 代价是停用过的插件在导航栏里仍占一个节点（点击时提示已停用），
// 但换来了稳定性，值得。
void C_Window::addWidgetPluginPages()
{
    // 连续快速启停会让 Ela 的导航模型来不及消化上一次的增删，
    // 下一次 addPageNode 里 getNavigationNode() 可能拿到空指针并段错误。
    // 重建期间直接忽略新请求，保证串行。
    if (_rebuildingWidgetNav) {
        LOG_INFO("[widget-nav] 正在重建，忽略本次请求");
        return;
    }
    _rebuildingWidgetNav = true;
    struct Guard
    {
        bool* flag;
        ~Guard() { *flag = false; }
    } guard{&_rebuildingWidgetNav};

    const QString chatKey = _chatDialog->property("ElaPageKey").toString();

    WidgetPluginMgr::instance()->reload(
        // 移除阶段：切走当前页 → 摘导航项 → 控件推迟销毁
        [this, chatKey](const QString& nodeKey) {
            if (nodeKey.isEmpty()) {
                return;
            }
            if (getCurrentNavigationPageKey() == nodeKey) {
                navigation(chatKey);
            }
            QString ownerId;
            for (auto it = _widgetPages.cbegin(); it != _widgetPages.cend(); ++it) {
                if (it.value() == nodeKey) {
                    ownerId = it.key();
                    break;
                }
            }
            QWidget* holder = _widgetHolders.take(ownerId).data();
            if (!ownerId.isEmpty()) {
                _widgetLoaded.remove(ownerId);
                _widgetPages.remove(ownerId);
            }
            removeNavigationNode(nodeKey);
            if (holder == nullptr) {
                return;
            }
            holder->hide();

            // QQuickWidget 的析构会拆 scene graph 与 RHI 资源，不能在
            // removeNavigationNode 的同步栈里做，也不能和 holder 一起删。
            // 分两步：先把 QQuickWidget 从 holder 上摘下来单独排队销毁，
            // 等它真的没了，再销毁 holder 本身。
            QWidget* quickChild = nullptr;
            for (QObject* child : holder->children()) {
                auto* q = qobject_cast<QQuickWidget*>(child);
                if (q != nullptr) {
                    quickChild = q;
                    break;
                }
            }
            if (quickChild != nullptr) {
                quickChild->hide();
                quickChild->setParent(nullptr);
            }
            QPointer<QWidget> holderGuard(holder);
            QPointer<QWidget> quickGuard(quickChild);
            // 全部用 deleteLater，交给事件循环按队列顺序处理：
            //   QQuickWidget 先（拆 scene graph / RHI 资源）
            //   holder 后（此时它的子控件已清空）
            // 不用 delete：删除时机若落在信号/回调栈里，Qt 内部还在遍历该对象。
            QTimer::singleShot(0, this, [quickGuard, holderGuard]() {
                if (!quickGuard.isNull()) {
                    quickGuard->deleteLater();
                }
                if (!holderGuard.isNull()) {
                    holderGuard->deleteLater();
                }
            });
        },
        // 新增阶段：新建导航节点
        [this](WidgetPluginMgr::Entry& entry) {
            if (entry.mount != WidgetMount::NavPage) {
                return;
            }
            ensurePluginGroup();
            if (_pluginGroupKey.isEmpty()) {
                LOG_WARN("「插件」导航分组创建失败");
                return;
            }

            // 不设 parent：addPageNode 会把控件挂到 Ela 的 stacked widget 上，
            // 若同时给 C_Window 当 parent，两边的所有权会打架（Ela 移除时可能
            // 已经 delete 过一次，我们再 delete 就是双重释放 → 段错误）。
            // 生命周期完全由 _widgetHolders 里的 QPointer 跟踪。
            auto* placeholder = new QWidget();
            const auto result = addPageNode(entry.title, placeholder, _pluginGroupKey,
                                            iconFromName(entry.icon));
            if (result != ElaNavigationType::Success) {
                LOG_WARN("widget 插件导航项注册失败：" + entry.pluginId.toStdString());
                placeholder->deleteLater();
                return;
            }
            entry.holder = placeholder;
            entry.nodeKey = placeholder->property("ElaPageKey").toString();
            _widgetPages.insert(entry.pluginId, entry.nodeKey);
            _widgetHolders.insert(entry.pluginId, placeholder);
        });

    // 运行时新建的分组默认是收起状态，这里主动展开，
    // 否则用户启用插件后要手动点一下才能看到新页面
    if (!_pluginGroupKey.isEmpty()) {
        expandNavigationNode(_pluginGroupKey);
    }
}

// 事件钩子：只读通知插件，与 message-filter（可改写消息）分工明确
void C_Window::initEventHooks()
{
    // 应用启动完成
    EventHookMgr::dispatch(QStringLiteral("onAppStart"), QJsonObject{});

    // 收到消息：逐条通知，每条带 from / name / content
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_text_chat_msg,
            this, [](std::shared_ptr<TextChatMsg> msg) {
        if (!msg) {
            return;
        }
        const int selfUid = UserMgr::GetInstance()->GetUid();
        for (const auto& m : msg->_chat_msgs) {
            if (m == nullptr || m->_from_uid == selfUid) {
                continue;
            }
            auto fi = UserMgr::GetInstance()->GetFriendById(m->_from_uid);
            EventHookMgr::dispatch(QStringLiteral("onMessageReceived"),
                               QJsonObject{{QStringLiteral("from"), m->_from_uid},
                                           {QStringLiteral("name"),
                                            fi ? fi->DisplayName()
                                               : QString::number(m->_from_uid)},
                                           {QStringLiteral("content"), m->_msg_content},
                                           {QStringLiteral("time"),
                                            static_cast<double>(m->_time)}});
        }
    });

    // 好友上下线
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_friend_status, this,
            [](int uid, int status) {
        auto fi = UserMgr::GetInstance()->GetFriendById(uid);
        EventHookMgr::dispatch(status == 1 ? QStringLiteral("onFriendOnline")
                                       : QStringLiteral("onFriendOffline"),
                           QJsonObject{{QStringLiteral("uid"), uid},
                                       {QStringLiteral("name"),
                                        fi ? fi->DisplayName() : QString::number(uid)}});
    });

    // 新增好友（对方通过申请）
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_add_auth_friend, this,
            [](std::shared_ptr<AuthInfo> auth) {
        if (!auth) {
            return;
        }
        EventHookMgr::dispatch(QStringLiteral("onFriendAdded"),
                           QJsonObject{{QStringLiteral("uid"), auth->_uid},
                                       {QStringLiteral("name"), auth->_name},
                                       {QStringLiteral("nick"), auth->_nick}});
    });

    // 页面切换：nodeKey 是 Ela 导航节点 key
    connect(this, &ElaWindow::navigationNodeClicked, this,
            [](ElaNavigationType::NavigationNodeType, QString nodeKey) {
        EventHookMgr::dispatch(QStringLiteral("onPageChanged"),
                           QJsonObject{{QStringLiteral("page"), nodeKey}});
    });

    // 主题切换：这里是所有切换来源的唯一收口——
    // 标题栏的太阳/月亮按钮由 ElaAppBar 内部处理（只调 setThemeMode，不写配置），
    // 快捷键和 AI 工具走 slot_window_op，设置页走自己的下拉框。
    // 统一在 themeModeChanged 里持久化，避免各入口各写一遍还漏掉。
    connect(eTheme, &ElaTheme::themeModeChanged, this, [](ElaThemeType::ThemeMode mode) {
        QSettings ui(AppPaths::uiSettingsFile(), QSettings::IniFormat);
        ui.setValue("theme", mode == ElaThemeType::Dark ? 1 : 0);
        ui.sync();

        EventHookMgr::dispatch(QStringLiteral("onThemeChanged"),
                           QJsonObject{{QStringLiteral("mode"),
                                        mode == ElaThemeType::Dark ? QStringLiteral("dark")
                                                                   : QStringLiteral("light")}});
    });
}

void C_Window::Slot_Set_Msg_Num(QWidget *p, int n)
{
    setMsgNum(p,n);
    if (p == _noticePage) {
        _noticeUnread = n;
        updateTrayBadge();
    }
}

void C_Window::slot_apply_friend(std::shared_ptr<AddFriendApply> apply)
{
    // 不做前置拦截：删好友后的重新申请要能再次进来，条目去重由 AddNewApply 负责
    UserMgr::GetInstance()->AddApplyList(std::make_shared<ApplyInfo>(apply));
    refreshApplyBadge();
    ADDMSG(ElaMessageBarType::Top,"您有新的好友申请！",this,2);
    emit SigContactApply(apply);

    // 窗口内提示由上方 ADDMSG 负责，最小化时右下角补一张卡片
    if (shouldPopupNotice(true)) {
        const QString title = apply->_nick.isEmpty() ? apply->_name : apply->_nick;
        const QString body = apply->_desc.isEmpty()
                                 ? QStringLiteral("请求添加你为好友")
                                 : apply->_desc;
        _notifyPopup->notify(NotifyPopup::FriendApply, apply->_from_uid,
                             title, body, apply->_icon);
    }
}

void C_Window::refreshApplyBadge()
{
    _contactMsg = UserMgr::GetInstance()->PendingApplyCount();
    setMsgNum(_contactDialog, _contactMsg);
}

void C_Window::slot_switch_to_chat_page()
{
    this->navigation(_chatDialog->property("ElaPageKey").toString());
}

void C_Window::slot_window_op(const QString& op, const QString& arg)
{
    if (op == QLatin1String("open_page")) {
        const QString pageKey = _aiPageMap.value(arg);
        if (!pageKey.isEmpty()) {
            navigation(pageKey);
        }
        return;
    }
    if (op == QLatin1String("set_font_size")) {
        // 与设置页保持同一套像素制，Ela 默认 13px
        QFont font = qApp->font();
        font.setPixelSize(arg == QLatin1String("small") ? 11 : (arg == QLatin1String("large") ? 16 : 13));
        qApp->setFont(font);
        ADDMSG(ElaMessageBarType::Top, "字体大小已调整", this, 1, 2000);
        return;
    }
    if (op == QLatin1String("edit_remark")) {
        const QStringList parts = arg.split('|');
        if (parts.size() != 2) {
            return;
        }
        // 按显示名（备注>昵称>账号名）或账号名找好友
        for (auto& f : UserMgr::GetInstance()->GetConListPerPage()) {
            if (f->DisplayName() == parts.at(0) || f->_name == parts.at(0)) {
                QJsonObject obj;
                obj["uid"] = UserMgr::GetInstance()->GetUid();
                obj["touid"] = f->_uid;
                obj["back"] = parts.at(1).trimmed();
                emit TcpMgr::GetInstance()->sig_send_data(ReqId::ID_UPDATE_BACK_REQ,
                                                         QJsonDocument(obj).toJson(QJsonDocument::Compact));
                return;
            }
        }
        return;
    }
    if (op == QLatin1String("clear_cache")) {
        if (arg == QLatin1String("wallpaper")) {
            const QString dir = AppPaths::wallpaperDir();
            QDir(dir).removeRecursively();
            QDir().mkpath(dir);
        }
        else if (arg == QLatin1String("music")) {
            if (QSqlDatabase::contains("music_sqlite")) {
                QSqlDatabase musicDb = QSqlDatabase::database("music_sqlite");
                if (musicDb.isOpen()) {
                    QSqlQuery q(musicDb);
                    q.exec("DELETE FROM songs");
                }
            }
        }
        ADDMSG(ElaMessageBarType::Top, "缓存已清理", this, 1, 2000);
        return;
    }
    if (op == QLatin1String("switch_theme")) {
        const bool dark = (arg == QLatin1String("dark"));
        eTheme->setThemeMode(dark ? ElaThemeType::Dark : ElaThemeType::Light);
        ADDMSG(ElaMessageBarType::Top, dark ? "已切换到深色模式" : "已切换到浅色模式",
               this, 1, 1500);
        return;
    }
    if (op == QLatin1String("window_minimize")) {
        showMinimized();
        return;
    }
    if (op == QLatin1String("window_center")) {
        if (QScreen* screen = QGuiApplication::primaryScreen()) {
            const QRect ag = screen->availableGeometry();
            move(ag.center() - rect().center());
        }
    }
}

template<typename T>
void C_Window::setMsgNum(T t, int n)
{
    QString key = t->property("ElaPageKey").toString();
    setNodeKeyPoints(key,n);
}

void C_Window::removeFriendUi(int uid)
{
    UserMgr::GetInstance()->RemoveFriend(uid);
    _chatDialog->slot_remove_chat_user(uid);
    _contactDialog->slot_remove_contact_user(uid);
    refreshApplyBadge();
    updateTrayBadge();
}

void C_Window::slot_delete_friend_rsp(int uid, int error)
{
    if (error != ErrorCodes::SUCCESS) {
        ADDMSG(ElaMessageBarType::Top, "删除好友失败", this, 0, 3000);
        return;
    }
    removeFriendUi(uid);
    ADDMSG(ElaMessageBarType::Top, "已删除该好友", this, 1, 3000);
}

void C_Window::slot_delete_friend_notify(int fromuid)
{
    // 先取昵称再移除（移除后 map 查不到）
    auto fi = UserMgr::GetInstance()->GetFriendById(fromuid);
    const QString name = fi ? fi->_name : QString::number(fromuid);
    removeFriendUi(fromuid);
    ADDMSG(ElaMessageBarType::Top, QString("你与 %1 已不是好友").arg(name), this, 2, 3000);
}

bool C_Window::shouldPopupNotice(bool requireMinimized) const
{
    // 设置页"消息通知"总开关（默认开），关掉则右下角一律不弹
    QSettings uiSettings(AppPaths::uiSettingsFile(),
                         QSettings::IniFormat);
    if (!uiSettings.value("notifyOn", true).toBool()) {
        return false;
    }
    // 最小化时 Windows 可能仍把本窗标为活动窗，必须先单独判
    if (isMinimized()) {
        return true;
    }
    // 普通消息：只有最小化才弹，前台/失焦在屏一律不弹
    if (requireMinimized) {
        return false;
    }
    // 来电：非前台（焦点在其它应用）也弹
    // activeWindow() 只返回本应用的活动窗口：null = 焦点在其它应用 → 该弹
    QWidget* active = QApplication::activeWindow();
    if (active == nullptr) {
        return true;
    }
    // 活动窗口是主窗口本身或其子孙（对话框均以 this 为父）→ 前台使用中，不弹
    for (QWidget* w = active; w != nullptr; w = w->parentWidget()) {
        if (w == this) {
            return false;
        }
    }
    return true;
}

void C_Window::slot_popup_text_chat_msg(std::shared_ptr<TextChatMsg> msg)
{
    if (!msg || msg->_chat_msgs.empty()) {
        return;
    }
    // 自己发出的回显不通知（与 ChatDialog 的守卫一致）
    if (msg->_from_uid == UserMgr::GetInstance()->GetUid()) {
        return;
    }
    if (!shouldPopupNotice(true)) {
        return;
    }
    // 通知规则插件：免打扰时段内不弹，命中关键词白名单除外
    const QString lastContent = msg->_chat_msgs.back()->_msg_content;
    if (!NotifyRuleMgr::allowNotify(lastContent)) {
        return;
    }
    auto fi = UserMgr::GetInstance()->GetFriendById(msg->_from_uid);
    const QString title = fi ? fi->DisplayName() : QString::number(msg->_from_uid);
    const QString icon = fi ? fi->_icon : QString();
    _notifyPopup->notify(NotifyPopup::TextChat, msg->_from_uid, title,
                         msg->_chat_msgs.back()->_msg_content, icon);
}

void C_Window::slot_popup_add_auth_friend(std::shared_ptr<AuthInfo> auth)
{
    if (!auth || !shouldPopupNotice(true)) {
        return;
    }
    const QString title = auth->_nick.isEmpty() ? auth->_name : auth->_nick;
    _notifyPopup->notify(NotifyPopup::AuthFriend, auth->_uid, title,
                         QStringLiteral("已通过你的好友申请"), auth->_icon);
}

void C_Window::slot_notice_clicked(int kind, int uid)
{
    // 卡片点击会激活卡片小窗，先把焦点收回主窗口（托盘 showWindow 同款三连）
    showNormal();
    raise();
    activateWindow();

    // 来电卡片：主窗口最小化时来电弹窗是其从属窗也处于最小化，需单独唤起
    if (kind == NotifyPopup::IncomingCall) {
        if (auto* dlg = findChild<ElaDialog*>("IncomingCallDlg")) {
            dlg->showNormal();
            dlg->raise();
            dlg->activateWindow();
        }
        return;
    }

    if (kind == NotifyPopup::FriendApply) {
        navigation(_contactDialog->property("ElaPageKey").toString());
        // 申请子页只有 private slot，经 meta-object 调用；失败则停留在通讯录
        QMetaObject::invokeMethod(_contactDialog, "slot_switch_apply_friend_page");
        return;
    }

    // TextChat / AuthFriend：打开与该 uid 的会话
    navigation(_chatDialog->property("ElaPageKey").toString());
    auto fi = UserMgr::GetInstance()->GetFriendById(uid);
    if (fi == nullptr) {
        // 好友已被删除等异常：仅激活主窗口，不跳会话
        return;
    }
    _chatDialog->slot_jump_chat_item_from_user_info(std::make_shared<UserInfo>(fi));
}
