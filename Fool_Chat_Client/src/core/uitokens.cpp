#include "uitokens.h"

#include <ElaTheme.h>
#include <QtGlobal>

namespace {
// 把基础色朝目标色插值，t 为 0~1
QColor mixToward(const QColor& base, const QColor& target, qreal t)
{
    const qreal k = qBound(0.0, t, 1.0);
    return QColor::fromRgbF(base.redF() + (target.redF() - base.redF()) * k,
                            base.greenF() + (target.greenF() - base.greenF()) * k,
                            base.blueF() + (target.blueF() - base.blueF()) * k,
                            base.alphaF() + (target.alphaF() - base.alphaF()) * k);
}
} // namespace

UiTokens::UiTokens(QObject* parent)
    : QObject(parent)
{
    // 主题切换与主题插件改槽位都会走到 themeModeChanged（ThemeProvider::apply 里借它触发重绘）
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        emit sigThemeChanged();
    });
}

UiTokens* UiTokens::instance()
{
    static UiTokens s_instance;
    return &s_instance;
}

QColor UiTokens::color(ElaThemeType::ThemeColor slot)
{
    return eTheme->getThemeColor(eTheme->getThemeMode(), slot);
}

// ---------------- 主色 ----------------
QColor UiTokens::primary() const
{
    return color(ElaThemeType::PrimaryNormal);
}

QColor UiTokens::primaryHover() const
{
    return color(ElaThemeType::PrimaryHover);
}

QColor UiTokens::primaryPress() const
{
    return color(ElaThemeType::PrimaryPress);
}

// ---------------- 面 ----------------
QColor UiTokens::surfaceRaised() const
{
    // 卡片底：以基础面为基准朝文字色轻微插值（浅色变灰、深色变亮）
    const QColor base = color(ElaThemeType::BasicBase);
    return mixToward(base, text(), isDark() ? 0.06 : 0.03);
}

QColor UiTokens::surfaceInput() const
{
    const QColor base = color(ElaThemeType::BasicBase);
    return mixToward(base, text(), isDark() ? 0.04 : 0.02);
}

QColor UiTokens::surfaceHover() const
{
    return color(ElaThemeType::BasicHover);
}

// ---------------- 主题模式 ----------------
bool UiTokens::isDark() const
{
    return eTheme->getThemeMode() == ElaThemeType::Dark;
}

// ---------------- 文字 ----------------
QColor UiTokens::text() const
{
    return color(ElaThemeType::BasicText);
}

QColor UiTokens::textSecondary() const
{
    return color(ElaThemeType::BasicDetailsText);
}

QColor UiTokens::textMuted() const
{
    // 比次级文字再淡一档，用于时间戳/占位
    return mixToward(textSecondary(), color(ElaThemeType::BasicBase), 0.35);
}

// ---------------- 线 ----------------
QColor UiTokens::border() const
{
    return color(ElaThemeType::BasicBorder);
}

QColor UiTokens::divider() const
{
    return color(ElaThemeType::BasicHemline);
}

// ---------------- 语义 ----------------
QColor UiTokens::danger() const
{
    return color(ElaThemeType::StatusDanger);
}

QColor UiTokens::success() const
{
    // Ela 没有成功色槽位，用固定绿但按主题微调明度，保证暗色下不发闷
    return isDark() ? QColor(0x3D, 0xD6, 0x8C) : QColor(0x1F, 0xB3, 0x6B);
}

// ---------------- 便捷 ----------------
QString UiTokens::qss(const QColor& color)
{
    if (color.alpha() >= 255) {
        return color.name();
    }
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(QString::number(color.alphaF(), 'f', 3));
}

QColor UiTokens::blend(const QColor& base, const QColor& overlay, int alpha)
{
    QColor o = overlay;
    o.setAlpha(alpha);
    return mixToward(base, o, alpha / 255.0);
}
