#include "applyfrienditem.h"
#include "ui_applyfrienditem.h"
#include "themedtext.h"
#include "uitokens.h"
#include <QPainter>
#include <QPainterPath>

// 提高图片清晰度：圆形裁剪（列表统一圆形头像）
static QPixmap getRoundPixmap(const QPixmap &src, QSize size, qreal dpr)
{
    if (src.isNull() || size.isEmpty()) return src;

    int diameter = qMin(size.width(), size.height());
    if (diameter <= 0) return src;

    QSize logicalSize(diameter, diameter);
    QSize physicalSize = logicalSize * dpr;

    QPixmap scaledSrc = src.scaled(physicalSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    scaledSrc.setDevicePixelRatio(dpr);

    QPixmap roundPixmap(physicalSize);
    roundPixmap.fill(Qt::transparent);
    roundPixmap.setDevicePixelRatio(dpr);

    QPainter painter(&roundPixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QPainterPath path;
    path.addEllipse(0, 0, diameter, diameter);
    painter.setClipPath(path);

    qreal x = (diameter - scaledSrc.width() / dpr) / 2.0;
    qreal y = (diameter - scaledSrc.height() / dpr) / 2.0;
    painter.drawPixmap(QPointF(x, y), scaledSrc);

    return roundPixmap;
}

ApplyFriendItem::ApplyFriendItem(QWidget *parent)
    : ListItemBase(parent)
    , ui(new Ui::ApplyFriendItem),_added(false)
{
    ui->setupUi(this);
    SetItemType(ListItemType::APPLY_FRIEND_ITEM);
    ui->user_name_lb->setTextPixelSize(13);
    ui->user_chat_lb->setTextPixelSize(11);
    BindTextToTheme(ui->user_name_lb);
    BindMutedTextToTheme(ui->user_chat_lb);
    // "已同意"做成淡色胶囊标签，颜色统一由 applyThemeStyle 负责（不要再 BindMutedTextToTheme，
    // 否则它会在主题切换时用纯 color 样式覆盖掉胶囊底色）
    ui->already_add_lb->setTextPixelSize(11);
    ui->addBtn->hide();
    ui->rejectBtn->hide();
    applyThemeStyle();
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, [this]() {
        applyThemeStyle();
    });
    connect(ui->addBtn, &ClikedBtn::clicked,  [this](){
        emit this->sig_auth_friend(_apply_info);
    });
    // 拒绝：当前协议没有"拒绝申请"的消息，这里只做本地收起（不发给服务端），
    // 避免像现在这样两个按钮里只有"同意"能用、"拒绝"缺失。
    connect(ui->rejectBtn, &ClikedBtn::clicked, this, [this]() {
        ShowAddBtn(false);
        ui->already_add_lb->setText(QStringLiteral("已忽略"));
        resizeChip();
    });
}

ApplyFriendItem::~ApplyFriendItem()
{
    delete ui;
}

QSize ApplyFriendItem::sizeHint() const
{
    // 宽度必须跟随列表实际宽度：写死 250 时，QListWidget 按 250 排版条目，
    // 右侧"已同意"胶囊会被裁掉一半（列表比 250 宽得多）。
    // 优先取所属列表的视口宽度（setItemWidget 的父控件就是 viewport）。
    int w = parentWidget() ? parentWidget()->width() : 0;
    if (w <= 0) {
        w = 420;
    }
    return QSize(w, 64);
}

// 条目底 / 已同意胶囊 / 同意-拒绝按钮：全部走 token
void ApplyFriendItem::applyThemeStyle()
{
    // 条目自身不画底：背景统一交给列表的 ListItemDelegate（与聊天/通讯录列表一致），
    // 由主题 token 管理。自己画底会和委托的悬停/选中叠成两层，出现灰块。
    setAttribute(Qt::WA_StyledBackground, false);
    setStyleSheet(QStringLiteral("ApplyFriendItem { background: transparent; border: none; }"));

    // B2：已同意 → 淡色胶囊（有边界但不抢眼）
    QColor chipBg = UITokens->text();
    chipBg.setAlpha(23);
    QColor chipText = UITokens->textSecondary();
    ui->already_add_lb->setStyleSheet(
        QStringLiteral("color: %1; background: %2; border-radius: 4px;")
            .arg(UiTokens::qss(chipText), UiTokens::qss(chipBg)));
    resizeChip();

    // C1：同意 = 主色实底；拒绝 = 幽灵按钮（弱一档）
    ui->addBtn->setStyleSheet(
        QStringLiteral("QPushButton { background: %1; color: #FFFFFF; border: none;"
                       " border-radius: 5px; font-size: 12px; font-weight: 500; }"
                       "QPushButton:hover { background: %2; }"
                       "QPushButton:pressed { background: %3; }")
            .arg(UiTokens::qss(UITokens->primary()),
                 UiTokens::qss(UITokens->primaryHover()),
                 UiTokens::qss(UITokens->primaryPress())));

    QColor ghostBg = UITokens->text();
    ghostBg.setAlpha(23);
    QColor ghostHover = UITokens->text();
    ghostHover.setAlpha(40);
    ui->rejectBtn->setStyleSheet(
        QStringLiteral("QPushButton { background: %1; color: %2; border: none;"
                       " border-radius: 5px; font-size: 12px; }"
                       "QPushButton:hover { background: %3; }")
            .arg(UiTokens::qss(ghostBg),
                 UiTokens::qss(UITokens->text()),
                 UiTokens::qss(ghostHover)));
}

void ApplyFriendItem::SetInfo(std::shared_ptr<ApplyInfo> apply_info)
{
    _apply_info = apply_info;
    // 加载图片
    QPixmap pixmap(_apply_info->_icon);
    qreal dpr = this->devicePixelRatioF();
    ui->icon_lb->setPixmap(getRoundPixmap(pixmap, ui->icon_lb->size(), dpr));
    // 账号为主，昵称不同则括号补充
    QString nameText = _apply_info->_name;
    if (!_apply_info->_nick.isEmpty() && _apply_info->_nick != _apply_info->_name) {
        nameText += QStringLiteral("（") + _apply_info->_nick + QStringLiteral("）");
    }
    ui->user_name_lb->setText(nameText);
    ui->user_chat_lb->setText(_apply_info->_desc);
}

void ApplyFriendItem::ShowAddBtn(bool bshow)
{
    if (bshow) {
        ui->addBtn->show();
        ui->rejectBtn->show();
        ui->already_add_lb->hide();
        _added = false;
    }
    else {
        ui->addBtn->hide();
        ui->rejectBtn->hide();
        ui->already_add_lb->setText(QStringLiteral("已同意"));
        resizeChip();
        ui->already_add_lb->show();
        _added = true;
    }
}

// 胶囊尺寸：只约束最小宽度与高度，宽度交给布局按文字自适应。
// 不用 setFixedSize —— 构造期字体度量可能还没生效，会把宽度算成 0 导致整块不可见。
void ApplyFriendItem::resizeChip()
{
    const int textW = ui->already_add_lb->fontMetrics().horizontalAdvance(
                          ui->already_add_lb->text());
    ui->already_add_lb->setMinimumWidth(qMax(48, textW + 20));
    ui->already_add_lb->setMaximumWidth(QWIDGETSIZE_MAX);
    ui->already_add_lb->setFixedHeight(24);
    ui->already_add_lb->adjustSize();
}

int ApplyFriendItem::GetUid() {
    return _apply_info->_uid;
}
