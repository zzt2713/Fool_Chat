#include "dynamic_page.h"
#include "ui_dynamic_page.h"
#include "ElaFloatButton.h"
#include "ElaMenu.h"
#include "ElaText.h"
#include "dynamic_detail.h"
#include "momentcover.h"
#include "singlecolumnfeed.h"
#include <QVBoxLayout>
#include <QScrollBar>
#include <QTimer>
#include <QDebug>
#include "tcpmgr.h"
#include <QJsonDocument>
#include "usermgr.h"
#include "ElaScrollBar.h"
#include "ElaToolButton.h"
#include "msgtip.h"
#include "themedtext.h"
#include "uitokens.h"

Dynamic_Page::Dynamic_Page(QWidget *parent)
    : Page_Base(parent)
    , ui(new Ui::Dynamic_Page)
{
    // ElaScrollPage 自带内部布局，页面 UI 挂到滚动区内容上
    auto* content = new QWidget();
    ui->setupUi(content);
    // 关掉内建竖向拖拽手势：它会抢走鼠标拖动，把整页往上卷
    addCentralWidget(content, true, false, 0);
    makeContentTransparent();
    this->setTitleVisible(false);
    setWindowTitle("心情树洞");

    // 页面标题：保留 Ela 默认字号（原先强压成 15px 把它缩没了），只绑颜色
    BindTextToTheme(ui->title);
    ui->subtitle->setTextPixelSize(12);
    BindMutedTextToTheme(ui->subtitle);

    // 页面与列表背景透明：暗黑主题下不留白块
    // 类名限定只作用于本页，避免级联污染子控件（ElaFloatButton 自绘会出重影）
    setStyleSheet("Dynamic_Page { background: transparent; }");
    ui->listWidget->viewport()->setStyleSheet("background: transparent;");

    // 自定义滚动条
    ElaScrollBar* customScrollBar = new ElaScrollBar(this);
    ui->listWidget->setVerticalScrollBar(customScrollBar);
    ui->listWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    ui->listWidget->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    // 顶部封面区：头像 + 昵称 + 签名 + 换封面按钮（不依赖服务端，图存本地）
    _cover = new MomentCover(this);
    auto me = UserMgr::GetInstance()->GetUserInfo();
    if (me != nullptr) {
        _cover->SetUser(UserMgr::GetInstance()->GetUid(),
                        me->_nick.isEmpty() ? me->_name : me->_nick,
                        me->_desc, me->_icon);
    }
    ui->listWidget->setHeaderWidget(_cover);

    // 空态占位：列表无内容时由 SingleColumnFeed 自动居中显示。
    // ElaText 默认开启自动换行，而空容器宽度未约束时会按最小宽度反复折行，
    // 折出的多行叠在一起就成了「文字重叠」。这里关掉换行并给足最小宽度。
    auto* emptyWidget = new QWidget();
    auto* emptyLayout = new QVBoxLayout(emptyWidget);
    emptyLayout->setAlignment(Qt::AlignCenter);
    emptyLayout->setContentsMargins(24, 24, 24, 24);
    auto* emptyText = new ElaText("暂无动态，点击右下角发布第一条");
    emptyText->setTextPixelSize(13);
    emptyText->setWordWrap(false);
    emptyText->setAlignment(Qt::AlignCenter);
    emptyText->setMinimumWidth(280);
    BindMutedTextToTheme(emptyText);
    emptyLayout->addWidget(emptyText);
    ui->listWidget->setEmptyWidget(emptyWidget);

    // 标题行右侧加刷新按钮：重新拉取动态列表
    auto* refresh_btn = new ElaToolButton(this);
    refresh_btn->setIsTransparent(true);
    refresh_btn->setElaIcon(ElaIconType::ArrowsRotate);
    refresh_btn->setToolTip("刷新动态");
    refresh_btn->setFixedSize(30, 30);
    ui->horizontalLayout_2->addWidget(refresh_btn);
    connect(refresh_btn, &ElaToolButton::clicked, this, [this]() {
        _refreshPending = true;
        loadDynamicList();
    });

    applyThemeStyle();
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, [this]() {
        applyThemeStyle();
    });

    // 悬浮按钮：不进布局，作为自由浮动的子控件挂在页面容器上。
    // ElaFloatButton 靠 parentWidget() 的宽高自己定位（右下角），
    // 一旦被放进 QVBoxLayout，布局的 move() 会覆盖它的位置，
    // 切主题触发重新布局时就会跳到左上角。
    auto* floatBtn = new ElaFloatButton(ui->widget_3);
    floatBtn->setPosition(ElaFloatButton::BottomRight);
    floatBtn->setButtonSize(56);
    floatBtn->setMargin(28);
    floatBtn->raise();

    // 悬浮按钮：点击弹出菜单（发布动态等），与原来的行为一致
    auto* floatMenu = new ElaMenu(this);
    QAction* publishAct = floatMenu->addAction(QStringLiteral("发布动态"));
    connect(publishAct, &QAction::triggered, this, [this]() { openPublishDialog(); });
    connect(floatBtn, &ElaFloatButton::clicked, this, [floatBtn, floatMenu]() {
        // 菜单贴在按钮左上方弹出，避免超出窗口右下角
        QPoint pos = floatBtn->mapToGlobal(QPoint(-floatBtn->width(),
                                                  -floatBtn->height()));
        floatMenu->exec(pos);
    });

    // 连接动态列表响应信号
    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_dynamic_list, this, [this](QJsonArray dynamicList) {
        // 刷新按钮触发的这次回包：列表已到即算刷新成功
        if (_refreshPending) {
            _refreshPending = false;
            ADDMSG(ElaMessageBarType::Top, "刷新成功", this, 1, 2000);
        }
        _dynamicList.clear();
        ui->listWidget->clear();

        if (dynamicList.isEmpty()) {
            ui->subtitle->setText("暂无动态");
            return;
        }

        for (int i = 0; i < dynamicList.size(); ++i) {
            const auto item = dynamicList.at(i);
            QJsonObject obj = item.toObject();
            DynamicItem dynamicItem;
            dynamicItem.dynamicId = obj["id"].toInt();
            dynamicItem.uid = obj["uid"].toInt();
            dynamicItem.userName = obj["name"].toString();
            dynamicItem.nick = obj["nick"].toString();
            dynamicItem.icon = obj["icon"].toString();
            dynamicItem.avatarPath = obj["icon"].toString();
            dynamicItem.content = obj["content"].toString();
            dynamicItem.likeCount = obj["like_count"].toInt();

            dynamicItem.publishTime = QDateTime::fromString(obj["create_time"].toString(), "yyyy-MM-ddTHH:mm:ss");
            if (!dynamicItem.publishTime.isValid()) {
                dynamicItem.publishTime = QDateTime::fromString(obj["create_time"].toString(), "yyyy-MM-dd HH:mm:ss");
            }
            _dynamicList.append(dynamicItem);
            addDynamicCard(dynamicItem);
        }
        ui->subtitle->setText(QString("%1 条动态").arg(_dynamicList.size()));

        // 批量插入后统一重排：首帧视口宽度未生效时条目会挤成一团
        ui->listWidget->refreshLayout();
        QTimer::singleShot(0, ui->listWidget, [this]() { ui->listWidget->refreshLayout(); });
    });

    connect(TcpMgr::GetInstance().get(), &TcpMgr::sig_publish_success, this, [this]() {
        QTimer::singleShot(200, this, [this]() {
            loadDynamicList();
        });
    });

    // 点击条目打开详情弹框
    connect(ui->listWidget, &SingleColumnFeed::itemClicked, this, [this](QWidget* widget) {
        DynamicCard* card = qobject_cast<DynamicCard*>(widget);
        if (card) {
            // 将条目数据传给详情弹框
            DynamicDetail* detail = new DynamicDetail(card->GetInfo(), this);
            detail->show();
        }
    });
}

Dynamic_Page::~Dynamic_Page()
{
    delete ui;
}

void Dynamic_Page::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    loadDynamicList();
}

// 页面底与标题条底色按 token 重刷
void Dynamic_Page::applyThemeStyle()
{
    // 普通 QWidget 要生效 QSS 的 background/border，必须开 WA_StyledBackground
    ui->widget_2->setAttribute(Qt::WA_StyledBackground, true);
    ui->widget_3->setAttribute(Qt::WA_StyledBackground, true);
    // 壁纸环境：标题条与页面底都透明，只留一条淡分割线
    QColor line = UITokens->divider();
    line.setAlpha(90);
    ui->widget_2->setStyleSheet(
        QStringLiteral("QWidget#widget_2 { background: transparent; border-bottom: 1px solid %1; }")
            .arg(UiTokens::qss(line)));
    ui->widget_3->setStyleSheet(
        QStringLiteral("QWidget#widget_3 { background: transparent; border: none; }"));
}

// 打开发布动态弹框
void Dynamic_Page::openPublishDialog()
{
    NewStar* content = new NewStar(this);
    // 监听发布信号，收到后通过网络发送到服务器
    connect(content, &NewStar::sigPublish, this, [this](const QString& text, const QList<QPixmap>& images) {
        // 图片上传链路未接，先只发文本
        Q_UNUSED(images);
        QJsonObject jsonObj;
        jsonObj["uid"] = UserMgr::GetInstance()->GetUid();
        jsonObj["content"] = text;
        QJsonDocument doc(jsonObj);
        emit TcpMgr::GetInstance()->sig_send_data(ReqId::ID_PUBLISH_DYNAMIC_REQ, doc.toJson());
    });
    content->show();
}

// 创建动态条目并追加到单列时间线（高度由容器按宽度计算）
void Dynamic_Page::addDynamicCard(const DynamicItem& item)
{
    DynamicCard* card = new DynamicCard(ui->listWidget);
    card->SetInfo(item);
    ui->listWidget->addWidget(card);
}

// 从服务器加载动态列表
void Dynamic_Page::loadDynamicList()
{
    QJsonObject jsonObj;
    jsonObj["begin"] = 0;
    QJsonDocument doc(jsonObj);
    emit TcpMgr::GetInstance()->sig_send_data(ReqId::ID_GET_DYNAMIC_LIST_REQ, doc.toJson());
}
