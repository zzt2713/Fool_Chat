#include "momentcover.h"
#include "imagecropperdialog.h"

#include "pixmaputil.h"
#include "../core/apppaths.h"
#include "themedtext.h"
#include "uitokens.h"
#include "msgtip.h"

#include <ElaImageCard.h>
#include <ElaIcon.h>
#include <ElaText.h>
#include <ElaToolTip.h>
#include <QPushButton>

#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

namespace {
// 封面高度（逻辑像素），与 linyu 的 280 接近，但你窗口更小取 220
constexpr int kCoverHeight = 220;
// 圆角
constexpr qreal kRadius = 12.0;
} // namespace

MomentCover::MomentCover(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(kCoverHeight);
    setAttribute(Qt::WA_StyledBackground, false);
    setAutoFillBackground(false);

    // 信息层整体贴底：外层垂直布局用弹簧把内容推到底部
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->addStretch(1);

    auto* bottomRow = new QHBoxLayout();
    bottomRow->setContentsMargins(20, 0, 18, 16);
    bottomRow->setSpacing(12);

    _avatar = new ElaImageCard(this);
    _avatar->setFixedSize(64, 64);
    _avatar->setBorderRadius(16);
    _avatar->setIsPreserveAspectCrop(true);
    bottomRow->addWidget(_avatar, 0, Qt::AlignBottom);

    auto* textCol = new QVBoxLayout();
    textCol->setSpacing(4);
    textCol->setContentsMargins(0, 0, 0, 4);
    textCol->addStretch(1);

    _name = new ElaText(this);
    _name->setTextPixelSize(20);
    _name->setStyleSheet(QStringLiteral("color: #FFFFFF; font-weight: 700;"));
    textCol->addWidget(_name);

    _signature = new ElaText(this);
    _signature->setTextPixelSize(12);
    _signature->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.82);"));
    textCol->addWidget(_signature);

    bottomRow->addLayout(textCol, 1);

    // ===== 右下角操作按钮 =====
    // 这里刻意用普通 QPushButton + QIcon 位图，而不是 ElaToolButton：
    // ElaToolButton 的图标由 ElaToolButtonStyle 在 CE_ToolButtonLabel 里自绘，
    // 一旦 setStyleSheet 就会被 QStyleSheetStyle 接管，自绘失效 → 只剩空框。
    // QPushButton + setIcon 只依赖 QSS 画背景，图标由位图画，不受字体影响。
    const QString btnStyle = QStringLiteral(
        "QPushButton { background: rgba(255,255,255,0.12);"
        " border: 1px solid rgba(255,255,255,0.20); border-radius: 11px; }"
        "QPushButton:hover { background: rgba(255,255,255,0.24); }"
        "QPushButton:pressed { background: rgba(255,255,255,0.30); }");

    auto makeIconBtn = [this, &btnStyle](ElaIconType::IconName icon, const QString& tip) {
        auto* btn = new QPushButton(this);
        btn->setFixedSize(36, 36);
        btn->setCursor(Qt::PointingHandCursor);
        // 用 ElaToolTip 而不是 setToolTip：原生 QToolTip 是顶层无边框窗口，
        // 在壁纸/深色环境下经常渲染成一块纯黑方块。
        auto* toolTip = new ElaToolTip(btn);
        toolTip->setToolTip(tip);
        btn->setIcon(ElaIcon::getInstance()->getElaIcon(icon, QColor(255, 255, 255)));
        btn->setIconSize(QSize(18, 18));
        btn->setStyleSheet(btnStyle);
        return btn;
    };

    _coverBtn = makeIconBtn(ElaIconType::Image, QStringLiteral("更换封面"));
    connect(_coverBtn, &QPushButton::clicked, this, &MomentCover::pickCover);

    _settingBtn = makeIconBtn(ElaIconType::Gear, QStringLiteral("设置"));

    // 按钮单占一格并底对齐，避免被左侧文字列的伸缩挤掉
    auto* btnHost = new QWidget(this);
    btnHost->setAttribute(Qt::WA_StyledBackground, false);
    auto* btnHostLayout = new QHBoxLayout(btnHost);
    btnHostLayout->setContentsMargins(0, 0, 0, 0);
    btnHostLayout->setSpacing(10);
    btnHostLayout->addWidget(_coverBtn);
    btnHostLayout->addWidget(_settingBtn);
    bottomRow->addWidget(btnHost, 0, Qt::AlignBottom);

    rootLayout->addLayout(bottomRow);

    reloadCover();
}

MomentCover::~MomentCover()
{
}

// 自定义封面文件路径：用户数据目录/covers/<uid>.jpg
QString MomentCover::coverFileOf(int uid)
{
    return AppPaths::coversDir() + QStringLiteral("/%1.jpg").arg(uid);
}

QString MomentCover::defaultCoverPath()
{
    return QStringLiteral(":/images/moment_cover.jpg");
}

void MomentCover::reloadCover()
{
    QString path = (_uid > 0) ? coverFileOf(_uid) : QString();
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        path = defaultCoverPath();
    }
    QPixmap pix(path);
    _cover = pix;
    update();
}

void MomentCover::SetUser(int uid, const QString& nick, const QString& signature, const QString& iconPath)
{
    _uid = uid;
    _name->setText(nick);
    _signature->setText(signature.isEmpty()
                            ? QStringLiteral("这个人很懒，什么都没有留下")
                            : signature);
    QPixmap avatar(iconPath);
    if (!avatar.isNull()) {
        _avatar->setCardImage(avatar.toImage());
    }
    reloadCover();
}

// 封面图按 cover 方式铺满 + 底部渐变压暗 + 自身圆角裁切
void MomentCover::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QRectF r(0, 0, width(), height());
    QPainterPath clip;
    clip.addRoundedRect(r, kRadius, kRadius);
    p.setClipPath(clip);

    // 1) 封面图：等比放大铺满并居中裁切
    if (!_cover.isNull()) {
        const QPixmap scaled = _cover.scaled(size(), Qt::KeepAspectRatioByExpanding,
                                             Qt::SmoothTransformation);
        const int x = (scaled.width() - width()) / 2;
        const int y = (scaled.height() - height()) / 2;
        p.drawPixmap(rect(), scaled, QRect(x, y, width(), height()));
    }
    else {
        // 没有图时给一层主色渐变兜底
        QLinearGradient g(r.topLeft(), r.bottomRight());
        g.setColorAt(0.0, UITokens->primary());
        g.setColorAt(1.0, UITokens->primaryPress());
        p.fillRect(r, g);
    }

    // 2) 底部渐变压暗，保证白字可读（与 linyu 同款分段）
    QLinearGradient shade(r.topLeft(), r.bottomLeft());
    shade.setColorAt(0.00, QColor(7, 10, 18, 5));
    shade.setColorAt(0.46, QColor(7, 10, 18, 0));
    shade.setColorAt(0.66, QColor(7, 10, 18, 20));
    shade.setColorAt(1.00, QColor(7, 10, 18, 118));
    p.fillRect(r, shade);
}

void MomentCover::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    update();
}

void MomentCover::pickCover()
{
    const QString file = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择封面图"), QString(),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.webp)"));
    if (file.isEmpty()) {
        return;
    }

    QPixmap src(file);
    if (src.isNull()) {
        ADDMSG(ElaMessageBarType::Top, "图片读取失败", this, 0, 2500);
        return;
    }

    // 弹裁剪对话框：用户自己拖选区，比自动居中裁更能保住主体（比如人像的脸）
    const QSize target(1600, 720);
    auto* cropper = new ImageCropperDialog(src, target, window());
    cropper->show();
    connect(cropper, &ImageCropperDialog::accepted, this, [this, cropper]() {
        const QPixmap cropped = cropper->croppedPixmap();
        if (cropped.isNull()) {
            return;
        }
        const QString out = coverFileOf(_uid > 0 ? _uid : 0);
        if (!cropped.save(out, "JPG", 86)) {
            ADDMSG(ElaMessageBarType::Top, "封面保存失败", this, 0, 2500);
            return;
        }
        reloadCover();
        ADDMSG(ElaMessageBarType::Top, "封面已更新", this, 1, 2000);
    });
}
