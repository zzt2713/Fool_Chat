#include "blogcard.h"
#include "ElaTheme.h"
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTextLayout>

namespace {
/** 按宽度折行，最多 maxLines 行，超出以省略号结尾 */
QStringList wrapLines(const QString& text, const QFont& font, int width, int maxLines)
{
    QStringList lines;
    QTextLayout layout(text, font);
    QTextOption opt;
    opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(opt);

    layout.beginLayout();
    int count = 0;
    for (;;) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(width);
        if (count + 1 >= maxLines) {
            // 最后一行：用剩余文本 + 省略号
            QString remaining = text.mid(line.textStart());
            const int lastLine = line.textLength();
            Q_UNUSED(lastLine);
            const QFontMetrics fm(font);
            lines << fm.elidedText(remaining, Qt::ElideRight, width);
            break;
        }
        lines << text.mid(line.textStart(), line.textLength());
        ++count;
    }
    layout.endLayout();

    if (lines.isEmpty()) {
        lines << text;
    }
    return lines;
}
} // namespace

BlogCard::BlogCard(const BlogArticle& article, QWidget* parent)
    : QWidget(parent)
    , _article(article)
{
    setFixedHeight(kCardHeight);
    setMinimumWidth(kMinCardWidth);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover, true);
}

void BlogCard::setCardWidth(int width)
{
    setFixedWidth(qMax(kMinCardWidth, width));
}

void BlogCard::setCover(const QPixmap& pix)
{
    _cover = pix;
    update();
}

void BlogCard::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        emit clicked();
    }
    QWidget::mouseReleaseEvent(event);
}

void BlogCard::enterEvent(QEnterEvent* event)
{
    _hovered = true;
    update();
    QWidget::enterEvent(event);
}

void BlogCard::leaveEvent(QEvent* event)
{
    _hovered = false;
    update();
    QWidget::leaveEvent(event);
}

void BlogCard::paintPlaceholderCover(QPainter& p, const QRect& rect) const
{
    // 按标题哈希取色，同一篇文章每次颜色一致
    uint hash = 0;
    for (const QChar& c : _article.title) {
        hash = hash * 31 + c.unicode();
    }
    p.setBrush(QColor::fromHsv(static_cast<int>(hash % 360), 110, 175));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(rect, 6, 6);

    QFont f = font();
    f.setPixelSize(44);
    f.setBold(true);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(rect, Qt::AlignCenter,
               _article.title.isEmpty() ? QStringLiteral("?") : _article.title.left(1));
}

void BlogCard::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    const bool dark = (mode == ElaThemeType::Dark);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    const QRect card = rect().adjusted(1, 1, -1, -1);

    // 卡片背景：浅色白底 / 深色深灰底，悬浮时加深描边并轻微提亮
    const QColor bg = dark
        ? (_hovered ? QColor(0x2E, 0x2E, 0x32) : QColor(0x26, 0x26, 0x2A))
        : (_hovered ? QColor(0xFA, 0xFB, 0xFD) : QColor(0xFF, 0xFF, 0xFF));
    const QColor border = dark
        ? (_hovered ? QColor(0x55, 0x55, 0x5C) : QColor(0x3A, 0x3A, 0x40))
        : (_hovered ? QColor(0xC8, 0xCD, 0xD6) : QColor(0xE2, 0xE5, 0xEA));

    QPainterPath path;
    path.addRoundedRect(card, 8, 8);
    p.fillPath(path, bg);
    p.setPen(QPen(border, 1));
    p.drawPath(path);

    // 置顶：左侧 3px 主色条（裁剪进圆角）
    if (_article.isTop > 0) {
        p.save();
        p.setClipPath(path);
        p.fillRect(QRect(card.left(), card.top(), 3, card.height()),
                   ElaThemeColor(mode, PrimaryNormal));
        p.restore();
    }

    // ---------- 封面 ----------
    const QRect coverRect(card.left() + kPadding,
                          card.top() + (card.height() - kCoverHeight) / 2,
                          kCoverWidth, kCoverHeight);
    if (!_cover.isNull()) {
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(coverRect, 6, 6);
        p.setClipPath(clip);
        // 按封面比例裁切填满，避免拉伸变形
        const QPixmap scaled = _cover.scaled(coverRect.size(),
                                             Qt::KeepAspectRatioByExpanding,
                                             Qt::SmoothTransformation);
        const int x = coverRect.left() - (scaled.width() - coverRect.width()) / 2;
        const int y = coverRect.top() - (scaled.height() - coverRect.height()) / 2;
        p.drawPixmap(x, y, scaled);
        p.restore();
    } else {
        paintPlaceholderCover(p, coverRect);
    }

    // ---------- 文字区 ----------
    const int textLeft = coverRect.right() + kPadding;
    const int textRight = card.right() - kPadding;
    const int textWidth = textRight - textLeft;

    const QColor fgPrimary = ElaThemeColor(mode, BasicText);
    const QColor fgSecondary = ElaThemeColor(mode, BasicDetailsText);
    const QColor accent = ElaThemeColor(mode, PrimaryNormal);

    int y = card.top() + kPadding;

    // 标题：最多 2 行
    QFont titleFont = font();
    titleFont.setPixelSize(16);
    titleFont.setBold(true);
    const QFontMetrics titleFm(titleFont);
    p.setFont(titleFont);
    p.setPen(fgPrimary);
    const QStringList titleLines = wrapLines(_article.title, titleFont, textWidth, 2);
    for (const QString& line : titleLines) {
        p.drawText(QRect(textLeft, y, textWidth, titleFm.height()),
                   Qt::AlignLeft | Qt::AlignVCenter, line);
        y += titleFm.lineSpacing();
    }

    // 摘要：1 行
    y += 6;
    QFont summaryFont = font();
    summaryFont.setPixelSize(12);
    const QFontMetrics summaryFm(summaryFont);
    p.setFont(summaryFont);
    p.setPen(fgSecondary);
    if (!_article.summary.isEmpty()) {
        const QString summary = summaryFm.elidedText(_article.summary.simplified(),
                                                     Qt::ElideRight, textWidth);
        p.drawText(QRect(textLeft, y, textWidth, summaryFm.height()),
                   Qt::AlignLeft | Qt::AlignVCenter, summary);
    }

    // ---------- 底部元信息 ----------
    QFont metaFont = font();
    metaFont.setPixelSize(11);
    const QFontMetrics metaFm(metaFont);
    p.setFont(metaFont);

    const int metaBaseline = card.bottom() - kPadding - metaFm.descent();
    int x = textLeft;

    // 置顶标记
    if (_article.isTop > 0) {
        p.setPen(accent);
        const QString topText = QStringLiteral("置顶");
        p.drawText(QPoint(x, metaBaseline), topText);
        x += metaFm.horizontalAdvance(topText) + 10;
    }

    // 作者
    if (!_article.author.isEmpty()) {
        p.setPen(accent);
        p.drawText(QPoint(x, metaBaseline), _article.author);
        x += metaFm.horizontalAdvance(_article.author) + 10;
    }

    // 日期
    if (_article.publishedAt.isValid()) {
        p.setPen(fgSecondary);
        const QString date = _article.publishedAt.toString(QStringLiteral("yyyy-MM-dd"));
        p.drawText(QPoint(x, metaBaseline), date);
        x += metaFm.horizontalAdvance(date) + 10;
    }

    // 右下角：阅读数 / 标签
    QString rightText;
    if (!_article.tags.isEmpty()) {
        rightText = QStringLiteral("#") + _article.tags.join(QStringLiteral("  #"));
    }
    if (_article.viewCount > 0) {
        const QString views = QStringLiteral("%1 阅读").arg(_article.viewCount);
        rightText = rightText.isEmpty() ? views : (views + QStringLiteral("   ") + rightText);
    }
    if (!rightText.isEmpty()) {
        p.setPen(fgSecondary);
        const QString elided = metaFm.elidedText(rightText, Qt::ElideRight, textWidth / 2);
        p.drawText(QRect(textRight - textWidth / 2, metaBaseline - metaFm.ascent(),
                         textWidth / 2, metaFm.height()),
                   Qt::AlignRight | Qt::AlignVCenter, elided);
    }
}