#include "themeprovider.h"
#include "Logger.h"
#include <ElaDef.h>
#include <ElaTheme.h>
#include <QApplication>
#include <QFile>
#include <QWidget>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace {
/** 把 JSON 里的 "#RRGGBB" 或 "#AARRGGBB" 转成 QColor，非法值返回无效色 */
QColor parseColor(const QString& text)
{
    QColor c(text);
    return c.isValid() ? c : QColor();
}

/** ElaThemeType::ThemeColor 枚举总数，与 ElaThemePrivate 的颜色数组长度一致 */
constexpr int kColorCount = 43;

/** 抓取到的内置配色，供 resetToDefault 写回 */
QMap<int, QColor> g_lightOrigin;
QMap<int, QColor> g_darkOrigin;
bool g_captured = false;
} // namespace

const QMap<QString, int>& ThemeProvider::colorNameMap()
{
    // 与 ElaThemeType::ThemeColor 枚举顺序严格对应，新增枚举时需同步此表
    static const QMap<QString, int> map = {
        {"ScrollBarHandle", ElaThemeType::ScrollBarHandle},
        {"ToggleSwitchNoToggledCenter", ElaThemeType::ToggleSwitchNoToggledCenter},
        {"WindowBase", ElaThemeType::WindowBase},
        {"WindowCentralStackBase", ElaThemeType::WindowCentralStackBase},
        {"PrimaryNormal", ElaThemeType::PrimaryNormal},
        {"PrimaryHover", ElaThemeType::PrimaryHover},
        {"PrimaryPress", ElaThemeType::PrimaryPress},
        {"PopupBorder", ElaThemeType::PopupBorder},
        {"PopupBorderHover", ElaThemeType::PopupBorderHover},
        {"PopupBase", ElaThemeType::PopupBase},
        {"PopupHover", ElaThemeType::PopupHover},
        {"DialogBase", ElaThemeType::DialogBase},
        {"DialogLayoutArea", ElaThemeType::DialogLayoutArea},
        {"BasicText", ElaThemeType::BasicText},
        {"BasicTextInvert", ElaThemeType::BasicTextInvert},
        {"BasicDetailsText", ElaThemeType::BasicDetailsText},
        {"BasicTextNoFocus", ElaThemeType::BasicTextNoFocus},
        {"BasicTextDisable", ElaThemeType::BasicTextDisable},
        {"BasicTextPress", ElaThemeType::BasicTextPress},
        {"BasicTextCategory", ElaThemeType::BasicTextCategory},
        {"BasicBorder", ElaThemeType::BasicBorder},
        {"BasicBorderDeep", ElaThemeType::BasicBorderDeep},
        {"BasicBorderHover", ElaThemeType::BasicBorderHover},
        {"BasicBase", ElaThemeType::BasicBase},
        {"BasicBaseDeep", ElaThemeType::BasicBaseDeep},
        {"BasicDisable", ElaThemeType::BasicDisable},
        {"BasicHover", ElaThemeType::BasicHover},
        {"BasicPress", ElaThemeType::BasicPress},
        {"BasicSelectedHover", ElaThemeType::BasicSelectedHover},
        {"BasicBaseLine", ElaThemeType::BasicBaseLine},
        {"BasicHemline", ElaThemeType::BasicHemline},
        {"BasicIndicator", ElaThemeType::BasicIndicator},
        {"BasicChute", ElaThemeType::BasicChute},
        {"BasicAlternating", ElaThemeType::BasicAlternating},
        {"BasicBaseAlpha", ElaThemeType::BasicBaseAlpha},
        {"BasicBaseDeepAlpha", ElaThemeType::BasicBaseDeepAlpha},
        {"BasicHoverAlpha", ElaThemeType::BasicHoverAlpha},
        {"BasicPressAlpha", ElaThemeType::BasicPressAlpha},
        {"BasicSelectedAlpha", ElaThemeType::BasicSelectedAlpha},
        {"BasicSelectedHoverAlpha", ElaThemeType::BasicSelectedHoverAlpha},
        {"StatusDanger", ElaThemeType::StatusDanger},
        {"Win10BorderActive", ElaThemeType::Win10BorderActive},
        {"Win10BorderInactive", ElaThemeType::Win10BorderInactive},
    };
    return map;
}

bool ThemeProvider::readThemeJson(const QString& path,
                                  QMap<QString, QColor>& light,
                                  QMap<QString, QColor>& dark,
                                  QString& error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法打开 %1").arg(path);
        return false;
    }
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    f.close();
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("%1 解析失败").arg(path);
        return false;
    }

    const QJsonObject root = doc.object();
    const QMap<QString, int>& known = colorNameMap();

    // 逐个模式读取，未知键跳过并记录，避免一个笔误导致整包失效
    const auto readMode = [&](const char* key, QMap<QString, QColor>& out) {
        const QJsonObject obj = root.value(QLatin1String(key)).toObject();
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            if (!known.contains(it.key())) {
                LOG_WARN("主题包含未知颜色键，已忽略：" + it.key().toStdString());
                continue;
            }
            const QColor c = parseColor(it.value().toString());
            if (!c.isValid()) {
                LOG_WARN("主题颜色值非法，已忽略：" + it.key().toStdString());
                continue;
            }
            out.insert(it.key(), c);
        }
    };
    readMode("light", light);
    readMode("dark", dark);

    if (light.isEmpty() && dark.isEmpty()) {
        error = QStringLiteral("%1 未提供任何有效颜色").arg(path);
        return false;
    }
    return true;
}

bool ThemeProvider::apply(const PluginManifest& manifest, QString& error)
{
    const QString themePath = manifest.dirPath + QStringLiteral("/theme.json");
    QMap<QString, QColor> light;
    QMap<QString, QColor> dark;
    if (!readThemeJson(themePath, light, dark, error)) {
        return false;
    }

    const QMap<QString, int>& known = colorNameMap();
    int applied = 0;
    int skipped = 0;
    for (auto it = light.begin(); it != light.end(); ++it) {
        // 未知键必须跳过：known.value() 缺失时返回 0，而 0 是合法枚举值，
        // 直接强转会把 ScrollBarHandle 槽位改成这个颜色，污染整个主题
        if (!known.contains(it.key())) {
            ++skipped;
            continue;
        }
        eTheme->setThemeColor(ElaThemeType::Light,
                              static_cast<ElaThemeType::ThemeColor>(known.value(it.key())),
                              it.value());
        ++applied;
    }
    for (auto it = dark.begin(); it != dark.end(); ++it) {
        if (!known.contains(it.key())) {
            ++skipped;
            continue;
        }
        eTheme->setThemeColor(ElaThemeType::Dark,
                              static_cast<ElaThemeType::ThemeColor>(known.value(it.key())),
                              it.value());
    }
    LOG_INFO("主题槽位写入：light " + std::to_string(applied) + " 个，跳过未知键 "
             + std::to_string(skipped) + " 个");

    // setThemeColor 只改内部颜色表，不发信号也不重绘；
    // 借 setThemeMode 触发 themeModeChanged，让所有 Ela 控件更新内部配色与 palette
    eTheme->setThemeMode(eTheme->getThemeMode());

    // Ela 控件在信号回调里只改 palette，不主动重绘，需等下次 paint 才变色；
    // 这里遍历所有顶层窗口强制重绘，避免"鼠标划过才刷新"
    for (QWidget* w : QApplication::topLevelWidgets()) {
        w->update();
        const auto children = w->findChildren<QWidget*>();
        for (QWidget* c : children) {
            c->update();
        }
    }

    LOG_INFO("已应用主题插件：" + manifest.id.toStdString());
    return true;
}

void ThemeProvider::captureDefaults()
{
    if (g_captured) {
        return;
    }
    for (int i = 0; i < kColorCount; ++i) {
        const auto slot = static_cast<ElaThemeType::ThemeColor>(i);
        g_lightOrigin.insert(i, eTheme->getThemeColor(ElaThemeType::Light, slot));
        g_darkOrigin.insert(i, eTheme->getThemeColor(ElaThemeType::Dark, slot));
    }
    g_captured = true;
    LOG_INFO("已记录内置配色基准");
}

void ThemeProvider::resetToDefault()
{
    // Ela 未暴露重置接口，_initThemeColor 是私有方法，
    // 因此用启动时抓取的原始值写回
    if (!g_captured) {
        LOG_WARN("未记录配色基准，无法恢复内置配色");
        return;
    }
    for (auto it = g_lightOrigin.cbegin(); it != g_lightOrigin.cend(); ++it) {
        eTheme->setThemeColor(ElaThemeType::Light,
                              static_cast<ElaThemeType::ThemeColor>(it.key()),
                              it.value());
    }
    for (auto it = g_darkOrigin.cbegin(); it != g_darkOrigin.cend(); ++it) {
        eTheme->setThemeColor(ElaThemeType::Dark,
                              static_cast<ElaThemeType::ThemeColor>(it.key()),
                              it.value());
    }
    eTheme->setThemeMode(eTheme->getThemeMode());
    for (QWidget* w : QApplication::topLevelWidgets()) {
        w->update();
        const auto children = w->findChildren<QWidget*>();
        for (QWidget* c : children) {
            c->update();
        }
    }
    LOG_INFO("已恢复内置配色");
}
