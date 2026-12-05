#include "bubbleframe.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QtMath>

#include "ElaTheme.h"
#include "Logger.h"
#include "uitokens.h"

namespace {

// 解析颜色字符串：支持 #RGB / #RRGGBB / #AARRGGBB / rgba(r,g,b,a)
QColor parseColor(const QString& text, const QColor& fallback)
{
    if (text.isEmpty()) {
        return fallback;
    }
    const QString trimmed = text.trimmed();

    // rgba(r, g, b, a)：a 取 0~1
    static const QRegularExpression rx(
        QStringLiteral(R"(^rgba?\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*(?:,\s*([\d.]+)\s*)?\)$)"));
    const auto match = rx.match(trimmed);
    if (match.hasMatch()) {
        QColor c(match.captured(1).toInt(),
                 match.captured(2).toInt(),
                 match.captured(3).toInt());
        if (!match.captured(4).isEmpty()) {
            c.setAlphaF(qBound(0.0, match.captured(4).toDouble(), 1.0));
        }
        return c;
    }

    QColor c(trimmed);
    return c.isValid() ? c : fallback;
}

// 解析 linear-gradient(角度,色1,色2[,色3])；不是渐变时返回 false
bool parseGradient(const QString& text, QLinearGradient& out, const QRectF& rect)
{
    if (!text.startsWith(QLatin1String("linear-gradient"), Qt::CaseInsensitive)) {
        return false;
    }
    const int open = text.indexOf(QLatin1Char('('));
    const int close = text.lastIndexOf(QLatin1Char(')'));
    if (open < 0 || close <= open) {
        return false;
    }
    const QStringList parts =
        text.mid(open + 1, close - open - 1).split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() < 3) {
        return false;
    }

    // 角度：deg 结尾则按角度算，否则按 to bottom/right 之类的关键字近似
    const QString angleText = parts.first().trimmed();
    qreal angleDeg = 135.0;
    if (angleText.endsWith(QLatin1String("deg"), Qt::CaseInsensitive)) {
        angleDeg = angleText.left(angleText.size() - 3).toDouble();
    }
    else if (angleText.compare(QLatin1String("to right"), Qt::CaseInsensitive) == 0) {
        angleDeg = 90.0;
    }
    else if (angleText.compare(QLatin1String("to bottom"), Qt::CaseInsensitive) == 0) {
        angleDeg = 180.0;
    }

    const qreal rad = qDegreesToRadians(angleDeg);
    const QPointF center = rect.center();
    const qreal half = qMax(rect.width(), rect.height()) / 2.0;
    const QPointF dir(qSin(rad), -qCos(rad));
    QLinearGradient g(center - dir * half, center + dir * half);

    const int colorCount = parts.size() - 1;
    for (int i = 0; i < colorCount; ++i) {
        const QColor c = parseColor(parts.at(i + 1), Qt::transparent);
        g.setColorAt(colorCount == 1 ? 0.0 : qreal(i) / (colorCount - 1), c);
    }
    out = g;
    return true;
}

// 从插件配置的色池里按种子挑一个颜色。
// 同一 seed 每次结果相同，保证重绘不变色；不同气泡 seed 不同 → 每条消息颜色随机。
// 色池由插件的 bubble.json 提供（"randomColors": [...]），宿主不写死任何色值。
QColor pickRandomColor(const QStringList& pool, quint32 seed, bool dark)
{
    // 插件没配置色池时的兜底：中性灰，保证至少能看见
    if (pool.isEmpty()) {
        return dark ? QColor(0x57, 0x56, 0x56) : QColor(0xe3, 0xe3, 0xe3);
    }
    const int index = static_cast<int>(seed % static_cast<quint32>(pool.size()));
    QColor c(pool.at(index).trimmed());
    if (!c.isValid()) {
        return dark ? QColor(0x57, 0x56, 0x56) : QColor(0xe3, 0xe3, 0xe3);
    }
    if (dark) {
        c = c.darker(115);
    }
    return c;
}

} // namespace

BubbleFrame::BubbleFrame(ChatRole role, QWidget *parent)
    : QFrame(parent)
    , m_role(role)
    , m_margin(8)
{
    // 气泡背景完全由本类的 paintEvent 自绘（圆角路径），
    // 必须关掉 QFrame 自带的边框与自动填充，否则圆角外会露出一块底色（看起来像黑角）
    setFrameShape(QFrame::NoFrame);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAutoFillBackground(false);

    m_pHLayout = new QHBoxLayout();
    this->setLayout(m_pHLayout);
    // 随机配色种子：每个气泡实例一个，重绘时不变
    m_randomSeed = QRandomGenerator::global()->generate();
    applyPadding();

    // 样式切换后重排边距并重绘
    connect(BubbleStyleMgr::instance(), &BubbleStyleMgr::sigStyleChanged, this, [this]() {
        m_bgCache = QPixmap();
        m_bgCacheKey.clear();
        applyPadding();
        updateGeometry();
        update();
    });
}

BubbleSideStyle BubbleFrame::sideStyle() const
{
    const bool dark = eTheme->getThemeMode() == ElaThemeType::Dark;
    // 返回副本：样式管理器 reload 时会替换内部列表，
    // 任何跨调用持有的引用都会悬空，拷贝一份最省心。
    return BubbleStyleMgr::instance()->sideFor(BubbleStyleMgr::instance()->currentRef(),
                                               dark, m_role == ChatRole::Self);
}

void BubbleFrame::applyPadding()
{
    const BubbleSideStyle s = sideStyle();
    // 保持原来的「自己右侧少 2px、对方左侧少 2px」的视觉平衡
    if (m_role == ChatRole::Self) {
        m_pHLayout->setContentsMargins(s.paddingX, s.paddingY,
                                       qMax(0, s.paddingX - 2), s.paddingY);
    }
    else {
        m_pHLayout->setContentsMargins(qMax(0, s.paddingX - 2), s.paddingY,
                                       s.paddingX, s.paddingY);
    }
}

void BubbleFrame::setMargin(int margin)
{
    m_margin = margin;
}

void BubbleFrame::setWidget(QWidget *w)
{
    if (m_pHLayout->count() > 0) {
        return;
    }
    m_content = w;
    m_pHLayout->addWidget(w);
    applyPadding();
}

QPixmap BubbleFrame::backgroundImage() const
{
    const BubbleSideStyle s = sideStyle();
    if (s.backgroundImage.isEmpty()) {
        return QPixmap();
    }
    const BubbleStyle cur = BubbleStyleMgr::instance()->current();
    const QString path = cur.dirPath + QLatin1Char('/') + s.backgroundImage;
    const QString key = cur.id + QLatin1Char('|') + path;
    if (key == m_bgCacheKey && !m_bgCache.isNull()) {
        return m_bgCache;
    }
    m_bgCache = QPixmap(path);
    m_bgCacheKey = key;
    return m_bgCache;
}

void BubbleFrame::paintEvent(QPaintEvent *e)
{
    Q_UNUSED(e);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setPen(Qt::NoPen);

    const BubbleSideStyle s = sideStyle();
    const QRectF rect = QRectF(0, 0, width(), height());

    // 四角独立圆角：未指定（-1）时统一用 radius
    const qreal tl = (s.radiusTopLeft >= 0 ? s.radiusTopLeft : s.radius);
    const qreal tr = (s.radiusTopRight >= 0 ? s.radiusTopRight : s.radius);
    const qreal bl = (s.radiusBottomLeft >= 0 ? s.radiusBottomLeft : s.radius);
    const qreal br = (s.radiusBottomRight >= 0 ? s.radiusBottomRight : s.radius);

    QPainterPath path;
    // addRoundedRect 只支持统一半径，这里手动拼四角路径
    path.moveTo(rect.left() + tl, rect.top());
    path.lineTo(rect.right() - tr, rect.top());
    path.quadTo(rect.right(), rect.top(), rect.right(), rect.top() + tr);
    path.lineTo(rect.right(), rect.bottom() - br);
    path.quadTo(rect.right(), rect.bottom(), rect.right() - br, rect.bottom());
    path.lineTo(rect.left() + bl, rect.bottom());
    path.quadTo(rect.left(), rect.bottom(), rect.left(), rect.bottom() - bl);
    path.lineTo(rect.left(), rect.top() + tl);
    path.quadTo(rect.left(), rect.top(), rect.left() + tl, rect.top());
    path.closeSubpath();

    // 阴影：用多层半透明描边近似，避免依赖 QGraphicsDropShadowEffect。
    // 描边会向路径两侧各画一半，内侧那半截渗进气泡会在圆角处形成黑点，
    // 所以先把气泡本体从裁剪区里挖掉，只保留外圈。
    if (s.shadowBlur > 0 && s.shadowOffsetY != 0) {
        const QColor shadow = parseColor(s.shadowColor, QColor(0, 0, 0, 40));
        const int steps = qMin(s.shadowBlur, 12);
        painter.save();
        QPainterPath outer;
        outer.addRect(rect.adjusted(-s.shadowBlur * 2, -s.shadowBlur * 2,
                                    s.shadowBlur * 2, s.shadowBlur * 2));
        painter.setClipPath(outer.subtracted(path));
        painter.setBrush(Qt::NoBrush);
        for (int i = steps; i >= 1; --i) {
            QColor c = shadow;
            c.setAlphaF(shadow.alphaF() * (qreal(i) / (steps * 2.0)));
            QPainterPath sp = path;
            sp.translate(0, s.shadowOffsetY);
            painter.setPen(QPen(c, i * 2.0));
            painter.drawPath(sp);
        }
        painter.restore();
    }

    // 背景：背景图优先，其次渐变，最后纯色
    const QPixmap bg = backgroundImage();
    if (!bg.isNull()) {
        painter.save();
        painter.setClipPath(path);
        painter.drawPixmap(rect.toRect(), bg.scaled(size(), Qt::IgnoreAspectRatio,
                                                    Qt::SmoothTransformation));
        painter.restore();
    }
    else {
        const bool dark = eTheme->getThemeMode() == ElaThemeType::Dark;
        QLinearGradient gradient;
        if (s.background.startsWith(QLatin1String("random"), Qt::CaseInsensitive)) {
            // 随机纯色：每条消息从插件配置的色池里挑一个
            painter.setBrush(pickRandomColor(s.randomColors, m_randomSeed, dark));
        }
        else if (parseGradient(s.background, gradient, rect)) {
            painter.setBrush(gradient);
        }
        else {
            // 兜底：没有配置背景时用主题的抬升面，暗色下不会变成白块
            painter.setBrush(parseColor(s.background, UITokens->surfaceRaised()));
        }
        painter.drawPath(path);
    }

    // 描边：borderSide 0=全边 1=仅左 2=仅右
    if (s.borderWidth > 0) {
        const QColor bc = parseColor(s.borderColor, UITokens->border());
        QPen pen(bc, s.borderWidth);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(pen);
        if (s.borderSide == 0) {
            painter.drawPath(path);
        }
        else {
            painter.save();
            painter.setClipPath(path);
            if (s.borderSide == 1) {
                painter.drawLine(QPointF(s.borderWidth / 2.0, 0),
                                 QPointF(s.borderWidth / 2.0, rect.height()));
            }
            else {
                painter.drawLine(QPointF(rect.right() - s.borderWidth / 2.0, 0),
                                 QPointF(rect.right() - s.borderWidth / 2.0, rect.height()));
            }
            painter.restore();
        }
    }

    // 不调用 QFrame::paintEvent：它会按 frameShape 画边框，
    // 而气泡外形已由上面的圆角路径自绘完毕。
}
