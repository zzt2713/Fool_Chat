#ifndef UITOKENS_H
#define UITOKENS_H

#include <QColor>
#include <QObject>
#include <QString>

#include "ElaDef.h"

/**
 * 界面设计 token 统一出口
 *
 * 所有颜色都从 ElaTheme 的 ThemeColor 槽位派生，不写死色值，
 * 这样主题插件（ThemeProvider）改槽位后本类跟随，界面整体换肤。
 * 派生规则：卡片/输入框等"面"用 BasicBase 与 BasicText 低透明度叠加，
 * 主色用 PrimaryNormal 系列，保证明暗两套主题下层次一致。
 */
class UiTokens : public QObject
{
    Q_OBJECT
public:
    static UiTokens* instance();

    // ---- 主色 ----
    QColor primary() const;
    QColor primaryHover() const;
    QColor primaryPress() const;

    // ---- 面 ----
    QColor surfaceRaised() const; // 卡片/浮层（比基础面亮一档）
    QColor surfaceInput() const;  // 输入框底
    QColor surfaceHover() const;  // 悬停底

    // ---- 主题模式 ----
    bool isDark() const;

    // ---- 文字 ----
    QColor text() const;
    QColor textSecondary() const;
    QColor textMuted() const;

    // ---- 线 ----
    QColor border() const;
    QColor divider() const;

    // ---- 语义 ----
    QColor danger() const;
    QColor success() const;

    // ---- 便捷 ----
    // 转成 QSS 可用的 rgba(...) 字符串
    static QString qss(const QColor& color);
    // 在 base 上以 alpha 叠加 overlay
    static QColor blend(const QColor& base, const QColor& overlay, int alpha);

signals:
    // 主题模式切换（或主题插件改槽位）后发出，页面据此重建样式
    void sigThemeChanged();

private:
    explicit UiTokens(QObject* parent = nullptr);
    static QColor color(ElaThemeType::ThemeColor slot);
};

// 全局便捷入口：UITokens->primary()。
// 用宏是因为 token 访问点很多（60+ 处），函数式写法会变成 UITokens()-> 噪音；
// 宏名与类名 UiTokens 大小写不同，不干扰 UiTokens::qss(...) 这类静态调用。
#define UITokens UiTokens::instance()

#endif // UITOKENS_H
