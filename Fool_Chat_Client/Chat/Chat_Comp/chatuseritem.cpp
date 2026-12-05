#include "chatuseritem.h"
#include "ui_chatuseritem.h"
#include "themedtext.h"
#include "friendops.h"
#include "../Chat_Page/chatdialog.h"
#include "pixmaputil.h"
#include "uitokens.h"
#include <QPixmap>
#include <QFontMetrics>
#include <QRegularExpression>
#include <QDateTime>
#include <QStyle>
#include <QStyleOption>

// 超宽文本省略号截断（完整文本由调用方放悬停提示）
static QString elidedForItem(const QString& text, const QFont& font, int width)
{
    return QFontMetrics(font).elidedText(text, Qt::ElideRight, width);
}

// 会话行只显示一行纯文本：AI 回复是 Markdown，直接把 **加粗**、列表符号、
// 代码围栏这类标记去掉，否则预览里会出现字面的星号和井号
static QString plainPreview(const QString& markdown)
{
    QString text = markdown;
    // 代码块整体去掉（预览里没有代码可看）
    text.remove(QRegularExpression(QStringLiteral("```[\\s\\S]*?```")));
    // 行内代码只留内容
    text.remove(QRegularExpression(QStringLiteral("`([^`]*)`")));
    // 链接/图片只留文字
    text.replace(QRegularExpression(QStringLiteral("!?\\[([^\\]]*)\\]\\([^)]*\\)")),
                 QStringLiteral("\\1"));
    // 加粗/斜体去掉标记
    text.replace(QRegularExpression(QStringLiteral("\\*\\*([^*]*)\\*\\*")), QStringLiteral("\\1"));
    text.replace(QRegularExpression(QStringLiteral("__([^_]*)__")), QStringLiteral("\\1"));
    // 行首标题、引用、列表符号
    text.replace(QRegularExpression(QStringLiteral("^\\s*[#>*+-]+\\s*"),
                                    QRegularExpression::MultilineOption),
                 QString());
    text.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return text.simplified();
}

// 会话行时间：今天 HH:mm / 昨天 / 更早 MM-dd
static QString formatMsgTime(qint64 msecs)
{
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(msecs);
    const QDateTime now = QDateTime::currentDateTime();
    if (dt.date() == now.date()) {
        return dt.toString("HH:mm");
    }
    if (dt.date().addDays(1) == now.date()) {
        return QStringLiteral("昨天");
    }
    return dt.toString("MM-dd");
}

// 沿父链找到聊天页（置顶/清记录是列表层的动作）
static ChatDialog* FindChatDialog(QWidget* from)
{
    for (QWidget* w = from; w != nullptr; w = w->parentWidget()) {
        if (auto* dlg = qobject_cast<ChatDialog*>(w)) {
            return dlg;
        }
    }
    return nullptr;
}

ChatUseritem::ChatUseritem(QWidget *parent)
    : ListItemBase(parent)
    , ui(new Ui::ChatUseritem)
{
    ui->setupUi(this);
    SetItemType(ListItemType::CHAT_USER_ITEM);
    // ElaText 颜色绑定主题（自带样式表不吃 palette 更新）
    ui->user_name->setTextStyle(ElaTextType::Body);
    ui->user_chat_lib->setTextStyle(ElaTextType::Body);
    ui->time_lb->setTextStyle(ElaTextType::Body);
    BindTextToTheme(ui->user_name);
    BindFaintTextToTheme(ui->time_lb);
    // 最后一条消息预览是次级文字：淡灰/淡白，不随主文字黑白切
    BindMutedTextToTheme(ui->user_chat_lib);
    ui->red_dot_lb->setVisible(false);
    ui->icon_lb->installEventFilter(this);
    // .ui 里的时间占位文案在拿到真实消息前不显示
    refreshTimeLabel();
    refreshBadgeStyle();
    // 主题切换后红点/文字样式跟随
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, [this]() {
        refreshBadgeStyle();
    });

    // 消息页右键菜单：置顶/取消置顶 + 删除聊天记录（AI 的 uid=-1 不出菜单）
    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto info = GetUserInfo();
        if (!info || info->_uid == -1) {
            return;
        }
        ChatDialog* dlg = FindChatDialog(this);
        if (!dlg) {
            return;
        }

        ElaMenu menu(this);
        const bool pinned = UserMgr::GetInstance()->IsPinned(info->_uid);
        QAction* pinAction = menu.addAction(pinned ? QStringLiteral("取消置顶")
                                                    : QStringLiteral("置顶"));
        QAction* clearAction = menu.addAction(QStringLiteral("删除聊天记录"));

        connect(pinAction, &QAction::triggered, this, [dlg, uid = info->_uid]() {
            dlg->togglePin(uid);
        });
        connect(clearAction, &QAction::triggered, this, [this, dlg, uid = info->_uid]() {
            ConfirmAction(this, "删除聊天记录",
                          "删除后将无法恢复与该好友的聊天内容，确定删除吗", "删除",
                          [dlg, uid]() { dlg->clearChatHistory(uid); });
        });
        menu.exec(mapToGlobal(pos));
    });
}

ChatUseritem::~ChatUseritem()
{
    delete ui;
}

bool ChatUseritem::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == ui->icon_lb && event->type() == QEvent::MouseButtonPress) {
        auto info = GetUserInfo();
        if (info && info->_uid > 0) {
            if (ChatDialog* dlg = FindChatDialog(this)) {
                dlg->showFriendProfile(info->_uid);
            }
        }
        return true;
    }
    return ListItemBase::eventFilter(watched, event);
}

QSize ChatUseritem::sizeHint() const
{
    return QSize(250, 64);
}

// 红点样式：主色/危险色实底 + 数字，max 99+
void ChatUseritem::refreshBadgeStyle()
{
    ui->red_dot_lb->setStyleSheet(
        QStringLiteral("background-color: %1;"
                       "color: #FFFFFF;"
                       "border-radius: 8px;"
                       "padding: 0px 5px;"
                       "font-size: 10px;"
                       "font-weight: 600;")
            .arg(UiTokens::qss(UITokens->danger())));
}

void ChatUseritem::SetInfo(QString name, QString head, QString msg)
{
    _user_info = std::make_shared<UserInfo>(0, name, name, head, 0, msg);

    QPixmap pixmap;
    if (!pixmap.load(head)) {
        pixmap.load(":/default_avatar.png");
    }

    QSize iconSize = ui->icon_lb->size();
    if (iconSize.isEmpty() || iconSize.width() <= 0) {
        iconSize = QSize(44, 44);
    }
    ui->icon_lb->setPixmap(PixmapUtil::round(pixmap, iconSize, this->devicePixelRatioF()));
    ui->icon_lb->setScaledContents(false);

    ui->user_name->setText(_user_info->_name);
    ui->user_chat_lib->setText(_user_info->_last_msg);
    refreshTimeLabel();
}

void ChatUseritem::SetInfo(std::shared_ptr<FriendInfo> friend_info)
{
    _user_info = std::make_shared<UserInfo>(friend_info);
    applyInfo();
}

void ChatUseritem::SetInfo(std::shared_ptr<UserInfo> user_info)
{
    _user_info = user_info;
    applyInfo();
}

// 头像 + 两行文字统一刷新（三个 SetInfo 重载共用）
void ChatUseritem::applyInfo()
{
    if (!_user_info) {
        return;
    }
    // 头像走高保真圆形图，避免二次缩放发糊
    QPixmap pixmap(_user_info->_icon);
    QSize iconSize = ui->icon_lb->size();
    if (iconSize.isEmpty() || iconSize.width() <= 0) {
        iconSize = QSize(44, 44);
    }
    ui->icon_lb->setPixmap(PixmapUtil::round(pixmap, iconSize, this->devicePixelRatioF()));
    ui->icon_lb->setScaledContents(false);

    // 名字宽度按实际可用宽度算：整行宽 - 左右边距 - 头像 - 间距 - 时间列预留
    _fitW = width();
    const int nameWidth = qMax(60, width() - 20 - 44 - 10 - 46);
    ui->user_name->setWordWrap(false);
    ui->user_name->setText(elidedForItem(_user_info->DisplayName(), ui->user_name->font(), nameWidth));
    ui->user_name->setToolTip(_user_info->DisplayName());
    const int msgWidth = qMax(60, width() - 20 - 44 - 10 - 24);
    // ElaText 默认 wordWrap=true，不关掉会折成两行并顶出条目高度
    ui->user_chat_lib->setWordWrap(false);
    ui->user_chat_lib->setIsWrapAnywhere(false);
    const QString preview = plainPreview(_user_info->_last_msg);
    ui->user_chat_lib->setText(elidedForItem(preview, ui->user_chat_lib->font(), msgWidth));
    ui->user_chat_lib->setToolTip(preview);
    refreshTimeLabel();
}

QString ChatUseritem::getName()
{
    return _user_info->_name;
}

std::shared_ptr<UserInfo> ChatUseritem::GetUserInfo()
{
    return _user_info;
}

void ChatUseritem::updateLastMsg(std::vector<std::shared_ptr<TextChatData>> msgs)
{
    QString last_msg = "";
    for(auto msg : msgs){
        last_msg = msg->_msg_content;
        _user_info->_chat_msgs.push_back(msg);
    }

    _user_info->_last_msg = last_msg;
    const int msgWidth = qMax(60, width() - 20 - 44 - 10 - 24);
    // ElaText 默认 wordWrap=true，不关掉会折成两行并顶出条目高度
    ui->user_chat_lib->setWordWrap(false);
    ui->user_chat_lib->setIsWrapAnywhere(false);
    const QString preview = plainPreview(_user_info->_last_msg);
    ui->user_chat_lib->setText(elidedForItem(preview, ui->user_chat_lib->font(), msgWidth));
    ui->user_chat_lib->setToolTip(preview);
    refreshTimeLabel();
}

void ChatUseritem::refreshTimeLabel()
{
    if (!_user_info || _user_info->_chat_msgs.empty()) {
        ui->time_lb->clear();
        ui->time_lb->setVisible(false);
        return;
    }
    ui->time_lb->setText(formatMsgTime(_user_info->_chat_msgs.back()->_time));
    ui->time_lb->setVisible(true);
}

void ChatUseritem::SetUnread(int count)
{
    if (count <= 0) {
        ui->red_dot_lb->setVisible(false);
        return;
    }
    ui->red_dot_lb->setText(count > 99 ? QStringLiteral("99+") : QString::number(count));
    ui->red_dot_lb->setVisible(true);
}

void ChatUseritem::resizeEvent(QResizeEvent* event)
{
    ListItemBase::resizeEvent(event);
    // 列宽变化后重新按新宽度截断文字；宽度没变不重算，避免 setText 触发再次布局
    if (_user_info && width() != _fitW) {
        applyInfo();
    }
}

void ChatUseritem::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    // 选中态/悬停态由列表统一按 token 绘制（见 ChatUserList），
    // 条目本身只负责透明底，避免与 qss 的灰底打架
    QStyleOption opt;
    opt.initFrom(this);
    QPainter p(this);
    style()->drawPrimitive(QStyle::PE_Widget, &opt, &p, this);
}
