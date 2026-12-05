#ifndef THEMEDTEXT_H
#define THEMEDTEXT_H

#include "ElaText.h"
#include "ElaTheme.h"
#include "uitokens.h"

// ElaText 自带样式表后不吃应用 palette 更新，颜色可能停在创建时的主题：
// 用 QSS color（优先级高于 palette）绑定主题切换，强制对齐 token
inline void BindTextToTheme(ElaText* text)
{
    auto apply = [text]() {
        text->setStyleSheet(QStringLiteral("color: %1;").arg(UiTokens::qss(UITokens->text())));
    };
    apply();
    QObject::connect(UiTokens::instance(), &UiTokens::sigThemeChanged, text, apply);
}

// 次级文字（最后消息预览/申请描述/分组名）：亮色淡灰、暗色淡白
inline void BindMutedTextToTheme(QWidget* text)
{
    auto apply = [text]() {
        text->setStyleSheet(QStringLiteral("color: %1;").arg(UiTokens::qss(UITokens->textSecondary())));
    };
    apply();
    QObject::connect(UiTokens::instance(), &UiTokens::sigThemeChanged, text, apply);
}

// 更淡一档（时间戳/占位/元信息）
inline void BindFaintTextToTheme(QWidget* text)
{
    auto apply = [text]() {
        text->setStyleSheet(QStringLiteral("color: %1;").arg(UiTokens::qss(UITokens->textMuted())));
    };
    apply();
    QObject::connect(UiTokens::instance(), &UiTokens::sigThemeChanged, text, apply);
}

// 主色文字（副标题/强调/可点标签）
inline void BindAccentTextToTheme(QWidget* text)
{
    auto apply = [text]() {
        text->setStyleSheet(QStringLiteral("color: %1;").arg(UiTokens::qss(UITokens->primary())));
    };
    apply();
    QObject::connect(UiTokens::instance(), &UiTokens::sigThemeChanged, text, apply);
}

#endif // THEMEDTEXT_H
