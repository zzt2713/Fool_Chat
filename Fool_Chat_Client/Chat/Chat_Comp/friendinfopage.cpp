#include "friendinfopage.h"
#include "ui_friendinfopage.h"
#include "friendops.h"
#include "callui.h"
#include "pixmaputil.h"
#include "themedtext.h"
#include "uitokens.h"
#include <QDebug>

FriendInfoPage::FriendInfoPage(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::FriendInfoPage),_user_info(nullptr)
{
    ui->setupUi(this);
    // 卡片内字号：名字 19px，其余 13px；提示标签用次级色
    ui->name_lb2->setTextPixelSize(19);
    ui->nick_lb->setTextPixelSize(12);
    ui->bak_tip->setTextPixelSize(13);
    ui->bak_lb->setTextPixelSize(13);
    ui->desc_tip->setTextPixelSize(13);
    ui->desc_lb->setTextPixelSize(13);
    BindTextToTheme(ui->name_lb2);
    BindTextToTheme(ui->bak_lb);
    BindTextToTheme(ui->desc_lb);
    BindMutedTextToTheme(ui->nick_lb);
    BindMutedTextToTheme(ui->bak_tip);
    BindMutedTextToTheme(ui->desc_tip);
    // 标签列固定窄宽，单行显示；值列可换行
    for (ElaText* tip : {ui->bak_tip, ui->desc_tip}) {
        tip->setWordWrap(false);
    }
    ui->bak_lb->setWordWrap(false);
    ui->msg_chat->setElaIcon(ElaIconType::Message);
    ui->video_chat->setElaIcon(ElaIconType::Video);
    ui->voice_chat->setElaIcon(ElaIconType::PhoneRotary);
    ui->delete_chat->setElaIcon(ElaIconType::TrashCan);
    applyThemeStyle();
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, [this]() {
        applyThemeStyle();
    });
}

FriendInfoPage::~FriendInfoPage()
{
    delete ui;
}

// 分割线 / 圆形操作按钮走 token，主题切换后重刷
void FriendInfoPage::applyThemeStyle()
{
    // 卡片不做底也不描边：内容直接浮在页面上，避免在壁纸里套一个灰框
    ui->card->setAttribute(Qt::WA_StyledBackground, false);
    ui->divider_1->setAttribute(Qt::WA_StyledBackground, true);
    ui->card->setStyleSheet(QStringLiteral("QWidget#card { background: transparent; border: none; }"));
    ui->divider_1->setStyleSheet(
        QStringLiteral("background: %1; border: none;").arg(UiTokens::qss(UITokens->divider())));

    // 操作按钮：柔和底圆钮，悬停染主色；删除按钮悬停染危险色
    const QString normalBg = UiTokens::qss(UITokens->surfaceInput());
    QColor hoverFill = UITokens->primary();
    hoverFill.setAlpha(30);
    const QString hoverBg = UiTokens::qss(hoverFill);
    const QString hoverText = UiTokens::qss(UITokens->primary());
    const QString dangerBg = UiTokens::qss(UITokens->danger());
    const QString textColor = UiTokens::qss(UITokens->text());
    const QString base = QStringLiteral(
                             "QPushButton { background: %1; color: %2; border: none; border-radius: 22px;"
                             " font-size: 15px; }"
                             "QPushButton:hover { background: %3; color: %4; }")
                             .arg(normalBg, textColor, hoverBg, hoverText);
    for (ClikedBtn* btn : {ui->msg_chat, ui->voice_chat, ui->video_chat}) {
        btn->setStyleSheet(base);
    }
    ui->delete_chat->setStyleSheet(
        QStringLiteral("QPushButton { background: %1; color: %2; border: none; border-radius: 22px;"
                       " font-size: 15px; }"
                       "QPushButton:hover { background: %3; color: #FFFFFF; }")
            .arg(normalBg, textColor, dangerBg));
}

void FriendInfoPage::SetInfo(std::shared_ptr<UserInfo> user_info)
{
    if (user_info == nullptr) {
        return;
    }
    _user_info = user_info;
    // 头像走高保真方形圆角，与列表/气泡保持一致
    QPixmap pixmap(user_info->_icon);
    // 资料页大头像用正圆（列表/气泡里保持方形圆角，这里刻意不同）
    ui->icon_lb->setPixmap(PixmapUtil::round(pixmap, ui->icon_lb->size(), devicePixelRatioF()));
    ui->icon_lb->setScaledContents(false);

    // 大标题显示昵称（nick，未设置回退账号名）；第二行是账号（数据库 name）
    ui->name_lb2->setText(user_info->_nick.isEmpty() ? user_info->_name : user_info->_nick);
    ui->nick_lb->setText(user_info->_name);
    ui->bak_lb->setText(user_info->_back.isEmpty() ? QStringLiteral("未设置") : user_info->_back);

    // 签名：没填时显示默认文案
    QString desc = user_info->_desc.trimmed();
    ui->desc_lb->setText(desc.isEmpty() ? QStringLiteral("这个人很懒，什么都没有留下") : desc);

    // 性别图标：1男 2女，其余清空
    if (user_info->_sex == 1) {
        QPixmap sexIcon(":/icons/male.png");
        ui->sex_lb->setPixmap(sexIcon.scaled(ui->sex_lb->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    else if (user_info->_sex == 2) {
        QPixmap sexIcon(":/icons/female.png");
        ui->sex_lb->setPixmap(sexIcon.scaled(ui->sex_lb->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    else {
        ui->sex_lb->clear();
    }
}

void FriendInfoPage::on_msg_chat_clicked()
{
    emit sig_jump_chat_item(_user_info);
}

void FriendInfoPage::on_video_chat_clicked()
{
    TryStartCall(this, _user_info ? _user_info->_uid : -1, CallType::VIDEO);
}

void FriendInfoPage::on_voice_chat_clicked()
{
    TryStartCall(this, _user_info ? _user_info->_uid : -1, CallType::VOICE);
}

void FriendInfoPage::on_delete_chat_clicked()
{
    if (!_user_info) {
        return;
    }
    AskDeleteFriend(this, _user_info->_uid);
}
