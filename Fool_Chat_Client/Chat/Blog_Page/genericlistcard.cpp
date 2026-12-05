#include "genericlistcard.h"
#include "ElaTheme.h"
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

GenericListCard::GenericListCard(const QString& title, const QString& subtitle,
                                 const QString& description, QWidget* parent)
    : QWidget(parent)
    , _title(title)
    , _subtitle(subtitle)
    , _description(description)
{
    setFixedHeight(kCardHeight);
    setMinimumWidth(420);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover, true);
}

void GenericListCard::setCardWidth(int width)
{
    setFixedWidth(qMax(420, width));
}

void GenericListCard::setCover(const QPixmap& pix)
{
    _cover = pix;
    update();
}

void GenericListCard::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        emit clicked();
    }
    QWidget::mouseReleaseEvent(event);
}

void GenericListCard::enterEvent(QEnterEvent* event)
{
    _hovered = true;
    update();
    QWidget::enterEvent(event);
}

void GenericListCard::leaveEvent(QEvent* event)
{
    _hovered = false;
    update();
    QWidget::leaveEvent(event);
}

void GenericListCard::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    const bool dark = (mode == ElaThemeType::Dark);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    const QRect card = rect().adjusted(1, 1, -1, -1);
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

    int textLeft = card.left() + kPadding;

    // 有封面时左侧画图，无封面则文字占满
    if (!_cover.isNull()) {
        const QRect coverRect(card.left() + kPadding,
                              card.top() + (card.height() - kCoverHeight) / 2,
                              kCoverWidth, kCoverHeight);
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(coverRect, 6, 6);
        p.setClipPath(clip);
        const QPixmap scaled = _cover.scaled(coverRect.size(),
                                             Qt::KeepAspectRatioByExpanding,
                                             Qt::SmoothTransformation);
        const int x = coverRect.left() - (scaled.width() - coverRect.width()) / 2;
        const int y = coverRect.top() - (scaled.height() - coverRect.height()) / 2;
        p.drawPixmap(x, y, scaled);
        p.restore();
        textLeft = coverRect.right() + kPadding;
    }

    const int textRight = card.right() - kPadding;
    const int textWidth = textRight - textLeft;
    if (textWidth < 60) {
        return;
    }

    const QColor fgPrimary = ElaThemeColor(mode, BasicText);
    const QColor fgSecondary = ElaThemeColor(mode, BasicDetailsText);
    const QColor accent = ElaThemeColor(mode, PrimaryNormal);

    int y = card.top() + kPadding;

    // 标题：单行
    QFont titleFont = font();
    titleFont.setPixelSize(15);
    titleFont.setBold(true);
    const QFontMetrics titleFm(titleFont);
    p.setFont(titleFont);
    p.setPen(fgPrimary);
    p.drawText(QRect(textLeft, y, textWidth, titleFm.height()),
               Qt::AlignLeft | Qt::AlignVCenter,
               titleFm.elidedText(_title, Qt::ElideRight, textWidth));
    y += titleFm.height() + 6;

    // 描述：单行
    if (!_description.isEmpty()) {
        QFont descFont = font();
        descFont.setPixelSize(12);
        const QFontMetrics descFm(descFont);
        p.setFont(descFont);
        p.setPen(fgSecondary);
        p.drawText(QRect(textLeft, y, textWidth, descFm.height()),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   descFm.elidedText(_description, Qt::ElideRight, textWidth));
    }

    // 副标题：贴底，主色
    if (!_subtitle.isEmpty()) {
        QFont subFont = font();
        subFont.setPixelSize(11);
        const QFontMetrics subFm(subFont);
        p.setFont(subFont);
        p.setPen(accent);
        const int baseline = card.bottom() - kPadding - subFm.descent();
        p.drawText(QPoint(textLeft, baseline),
                   subFm.elidedText(_subtitle, Qt::ElideRight, textWidth));
    }
}