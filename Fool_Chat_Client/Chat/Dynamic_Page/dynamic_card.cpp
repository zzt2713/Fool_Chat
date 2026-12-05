#include "dynamic_card.h"
#include "ElaText.h"
#include "ElaIcon.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QDateTime>
#include <QFontMetrics>
#include <QApplication>
#include "ElaPersonPicture.h"
#include "ElaTheme.h"
#include "uitokens.h"

namespace {
// 正文/互动栏相对条目左边的缩进：头像 34px + 头行间距 10px
constexpr int kBodyIndent = 44;
} // namespace

DynamicCard::DynamicCard(QWidget *parent)
    : ListItemBase(parent)
{
    SetItemType(ListItemType::DYNAMIC_ITEM);
    buildUI();
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    refreshStyle();
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, [this]() {
        refreshStyle();
        update();
    });
}

DynamicCard::~DynamicCard()
{

}

void DynamicCard::buildUI()
{
    setObjectName("DynamicCard");
    setProperty("state", "normal");

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 0);
    mainLayout->setSpacing(10);

    // ===== 头部：头像 + 昵称/时间 =====
    auto* headLayout = new QHBoxLayout();
    headLayout->setSpacing(10);

    _avatarWidget = new ElaPersonPicture(this);
    _avatarWidget->setPictureSize(34);
    headLayout->addWidget(_avatarWidget, 0, Qt::AlignTop);

    auto* whoLayout = new QVBoxLayout();
    whoLayout->setSpacing(2);
    whoLayout->setContentsMargins(0, 2, 0, 0);

    _nameLabel = new ElaText();
    _nameLabel->setTextPixelSize(13);
    whoLayout->addWidget(_nameLabel);

    _timeLabel = new ElaText();
    _timeLabel->setTextPixelSize(10);
    whoLayout->addWidget(_timeLabel);

    headLayout->addLayout(whoLayout);
    headLayout->addStretch();

    mainLayout->addLayout(headLayout);

    // 正文与互动栏统一缩进到头像右侧（linyu 的对齐方式），避免左边空一条竖带。
    // 用一个容器的左边距实现，比给每个子控件算 padding 更可靠。
    auto* bodyHost = new QWidget(this);
    bodyHost->setAttribute(Qt::WA_StyledBackground, false);
    auto* bodyLayout = new QVBoxLayout(bodyHost);
    bodyLayout->setContentsMargins(kBodyIndent, 0, 0, 0);
    bodyLayout->setSpacing(10);
    mainLayout->addWidget(bodyHost);

    // ===== 正文：完整展示，最多 12 行超出省略 =====
    _contentLabel = new ElaText();
    _contentLabel->setTextPixelSize(13);
    _contentLabel->setWordWrap(true);
    // ElaText 默认文字垂直居中：高度算大了就会浮在中间，必须强制顶端对齐
    _contentLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    _contentLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    bodyLayout->addWidget(_contentLabel);

    // 图片网格占位（图片链路打通后启用）
    _imageGridWidget = nullptr;

    // ===== 互动栏：点赞 + 评论 =====
    auto* footerLayout = new QHBoxLayout();
    footerLayout->setSpacing(18);

    _likeLabel = new ClickedLabel(this);
    _likeLabel->setTextPixelSize(12);
    footerLayout->addWidget(_likeLabel);

    auto* commentLabel = new ElaText("评论", this);
    commentLabel->setTextPixelSize(12);
    footerLayout->addWidget(commentLabel);
    _commentLabel = commentLabel;

    footerLayout->addStretch();
    bodyLayout->addLayout(footerLayout);

    // 本地点赞态：P0 仅做 UI 反馈（P2 接服务端接口后改为持久化）
    connect(_likeLabel, &ClickedLabel::clicked, this, [this](QString, ClickLbState) {
        _data.likedByMe = !_data.likedByMe;
        _data.likeCount += _data.likedByMe ? 1 : -1;
        refreshLike();
    });

    // ===== 底部分割线：条目之间靠线分层，不画卡片底 =====
    _divider = new QWidget(this);
    _divider->setFixedHeight(1);
    mainLayout->addWidget(_divider);
    mainLayout->setContentsMargins(16, 16, 16, 0);
}

// 设置动态数据并更新所有UI元素
void DynamicCard::SetInfo(const DynamicItem& item)
{
    _data = item;

    // 头像
    if (!item.avatarPath.isEmpty()) {
        QPixmap avatar(item.avatarPath);
        if (!avatar.isNull()) {
            _avatarWidget->setPicture(avatar);
        } else {
            _avatarWidget->setDisplayName(item.userName);
        }
    } else {
        _avatarWidget->setDisplayName(item.userName);
    }
    _avatarWidget->setPictureSize(34);

    refreshLike();
    refreshTexts();

    // 清除旧的图片网格
    if (_imageGridWidget) {
        _imageGridWidget->deleteLater();
        _imageGridWidget = nullptr;
    }
    if (!item.images.isEmpty()) {
        _imageGridWidget = createImageGrid(item.images);
        // 插入到互动栏之前
        auto* mainLayout = qobject_cast<QVBoxLayout*>(layout());
        // 插在正文之后、弹性空隙之前（count-2：末位是分割线，倒数二是互动栏）
        mainLayout->insertWidget(mainLayout->count() - 2, _imageGridWidget);
    }
}

DynamicItem DynamicCard::GetInfo() const
{
    return _data;
}

// 按当前宽度刷新所有依赖尺寸的文字
void DynamicCard::refreshTexts()
{
    if (!_contentLabel || !_nameLabel || !_timeLabel) {
        return;
    }
    const int w = width();
    if (w <= 0) {
        return;
    }
    refreshTextsForWidth(w);
}

// 按给定条目宽度刷新文字与正文高度（refreshTexts 与 heightForWidth 共用）
void DynamicCard::refreshTextsForWidth(int cardW)
{
    if (!_contentLabel || !_nameLabel || !_timeLabel || cardW <= 0) {
        return;
    }
    const int w = cardW;
    // 正文宽度 = 条目宽 - 左右内边距 - 头像缩进。
    // 不能用控件当前宽度：布局尚未跑过时它是旧值或 0，会算出偏窄的宽度、
    // 进而把正文高度算高，文字就浮在条目中间。
    const int innerW = qMax(80, w - 32 - kBodyIndent);

    // 正文：单列展示，最多 12 行超出省略
    QString labelText;
    int fitLines = 0;
    if (_data.content.trimmed().isEmpty()) {
        labelText.clear();
    } else {
        const int maxLines = 12;
        const QFontMetrics bodyFm(_contentLabel->font());
        const int lineH = bodyFm.lineSpacing();
        const QRect need = bodyFm.boundingRect(QRect(0, 0, innerW, 1 << 20),
                                               Qt::TextWordWrap, _data.content);
        const int estLines = (need.height() + lineH - 1) / lineH;
        labelText = _data.content;
        if (estLines > maxLines) {
            labelText = bodyFm.elidedText(_data.content, Qt::ElideRight, int(innerW * (maxLines - 0.1)));
        }
        fitLines = qBound(1, estLines, maxLines);
    }

    // 昵称按剩余宽度省略
    const int nameW = qMax(40, innerW - 34 - 10 - 60);
    const QFontMetrics nameFm(_nameLabel->font());
    _nameLabel->setText(nameFm.elidedText(_data.userName, Qt::ElideRight, nameW));
    _timeLabel->setText(timeAgo(_data.publishTime));

    if (w == _fittedW && labelText == _fittedText) {
        return;
    }
    _fittedW = w;
    _fittedText = labelText;

    if (labelText.isEmpty()) {
        _contentLabel->setVisible(false);
        _contentLabel->setFixedHeight(0);
        return;
    }
    _contentLabel->setVisible(true);
    _contentLabel->setText(labelText);
    // QLabel::heightForWidth 返回的是"上次布局的"高度，宽度变了也不会重算，
    // 用它定死高度会让条目多留一大片空白。这里直接用字体度量把文本量一遍。
    const QFontMetrics bodyFm(_contentLabel->font());
    const int lineH = bodyFm.lineSpacing();
    const QRect need = bodyFm.boundingRect(QRect(0, 0, innerW, 1 << 20),
                                           Qt::TextWordWrap, labelText);
    const int lines = qMax(1, qMin(fitLines, (need.height() + lineH - 1) / lineH));
    _contentLabel->setFixedHeight(lines * lineH + 2);
}

// 按 token 重刷底/分割线/文字色
void DynamicCard::refreshStyle()
{
    const bool dark = eTheme->getThemeMode() == ElaThemeType::Dark;
    // 按下反馈：整行极淡底色（不做卡片底/圆角，保持时间线的轻盈）
    QColor hover = UITokens->text();
    hover.setAlpha(dark ? 14 : 10);
    QColor press = UITokens->text();
    press.setAlpha(dark ? 22 : 16);

    // 普通 QWidget 要生效 QSS 的 background，必须开 WA_StyledBackground
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
                      "QWidget#DynamicCard { background: transparent; border: none; }"
                      "QWidget#DynamicCard:hover { background: %1; }"
                      "QWidget#DynamicCard[state='press'] { background: %2; }")
                      .arg(UiTokens::qss(hover), UiTokens::qss(press)));
    if (_divider != nullptr) {
        _divider->setAttribute(Qt::WA_StyledBackground, true);
    }

    if (_divider != nullptr) {
        _divider->setStyleSheet(
            QStringLiteral("background: %1; border: none;").arg(UiTokens::qss(UITokens->divider())));
    }
    if (_nameLabel != nullptr) {
        _nameLabel->setStyleSheet(
            QStringLiteral("color: %1; font-weight: 600;").arg(UiTokens::qss(UITokens->text())));
    }
    if (_timeLabel != nullptr) {
        _timeLabel->setStyleSheet(
            QStringLiteral("color: %1;").arg(UiTokens::qss(UITokens->textMuted())));
    }
    if (_contentLabel != nullptr) {
        _contentLabel->setStyleSheet(
            QStringLiteral("color: %1;").arg(UiTokens::qss(UITokens->text())));
    }
    if (_commentLabel != nullptr) {
        _commentLabel->setStyleSheet(
            QStringLiteral("color: %1;").arg(UiTokens::qss(UITokens->textSecondary())));
    }
    refreshLike();
}

// 刷新点赞按钮显示
void DynamicCard::refreshLike()
{
    _likeLabel->setText(QString("%1 %2").arg(_data.likedByMe ? "♥" : "♡").arg(_data.likeCount));
    // 已赞用危险色实显，未赞用次级文字色；悬停给主色反馈
    const QString likedColor = UiTokens::qss(UITokens->danger());
    const QString idleColor = UiTokens::qss(UITokens->textSecondary());
    const QString hoverColor = UiTokens::qss(UITokens->primary());
    _likeLabel->setStyleSheet(
        _data.likedByMe
            ? QStringLiteral("color: %1; font-weight: 600; QLabel:hover { color: %1; }").arg(likedColor)
            : QStringLiteral("color: %1; font-weight: 400; QLabel:hover { color: %2; }")
                  .arg(idleColor, hoverColor));
}

// 列宽变化时重刷按宽度截断的文字
void DynamicCard::resizeEvent(QResizeEvent* event)
{
    ListItemBase::resizeEvent(event);
    if (width() <= 0) {
        return;
    }
    refreshTexts();
}

// 单列布局按宽度取高度：先按目标宽度把正文排好版，再取布局实测高度，
// 否则量到的是"旧宽度下的高度"，条目会被拉高而文字浮在中间
int DynamicCard::heightForWidth(int w) const
{
    auto* lay = layout();
    if (lay == nullptr) {
        return QWidget::heightForWidth(w);
    }
    // 先按目标宽度把正文重排（会顺带把正文高度定死），
    // 否则下面取到的仍是旧宽度下的高度，条目会被多留出空白
    auto* self = const_cast<DynamicCard*>(this);
    self->refreshTextsForWidth(w);
    return lay->totalHeightForWidth(w);
}

void DynamicCard::mousePressEvent(QMouseEvent* event)
{
    setProperty("state", "press");
    repolish(this);
    // 基类默认忽略，不阻断容器的点击过滤器
    ListItemBase::mousePressEvent(event);
}

void DynamicCard::mouseReleaseEvent(QMouseEvent* event)
{
    setProperty("state", "normal");
    repolish(this);
    ListItemBase::mouseReleaseEvent(event);
}

void DynamicCard::leaveEvent(QEvent* event)
{
    // 按下后拖出条目再抬起：离开时兜底复位，避免状态卡在 press
    if (property("state").toString() == "press") {
        setProperty("state", "normal");
        repolish(this);
    }
    ListItemBase::leaveEvent(event);
}

// 条目高度交给布局按当前宽度计算
QSize DynamicCard::sizeHint() const
{
    return layout() ? layout()->sizeHint() : QWidget::sizeHint();
}

// 将时间戳转换为友好的相对时间描述
QString DynamicCard::timeAgo(const QDateTime& time) const
{
    if (!time.isValid()) return "刚刚";

    qint64 secs = time.secsTo(QDateTime::currentDateTime());
    if (secs < 60) return "刚刚";
    if (secs < 3600) return QString("%1分钟前").arg(secs / 60);
    if (secs < 86400) return QString("%1小时前").arg(secs / 3600);
    if (secs < 604800) return QString("%1天前").arg(secs / 86400);
    return time.toString("MM-dd HH:mm");
}

// 创建图片网格，每行最多3张，每张80x80带圆角
QWidget* DynamicCard::createImageGrid(const QList<QPixmap>& images)
{
    auto* container = new QWidget();
    container->setStyleSheet("background: transparent; border: none;");
    auto* gridLayout = new QGridLayout(container);
    gridLayout->setSpacing(6);
    gridLayout->setContentsMargins(0, 0, 0, 0);

    int maxSize = 80;
    int cols = qMin(images.size(), 3);

    for (int i = 0; i < images.size(); ++i) {
        QLabel* imgLabel = new QLabel();
        imgLabel->setFixedSize(maxSize, maxSize);
        imgLabel->setScaledContents(true);
        imgLabel->setStyleSheet("border-radius: 6px;");
        // 等比缩放并裁剪填充
        QPixmap scaled = images[i].scaled(maxSize, maxSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        imgLabel->setPixmap(scaled);
        gridLayout->addWidget(imgLabel, i / cols, i % cols);
    }

    return container;
}
