#ifndef THEMEPROVIDER_H
#define THEMEPROVIDER_H

#include "plugin_api.h"
#include <QColor>
#include <QMap>
#include <QString>

/**
 * 主题插件加载器：把 theme.json 里的颜色映射到 Ela 的主题色槽位
 * 颜色键名必须与 ElaThemeType::ThemeColor 枚举名一致
 */
class ThemeProvider
{
public:
    /**
     * 抓取 Ela 的内置配色作为恢复基准
     * 必须在应用任何主题插件之前调用一次，否则抓到的就是已被覆盖的颜色
     */
    static void captureDefaults();

    /**
     * 应用指定主题插件的配色
     * 找不到插件或配置文件损坏时返回 false，界面保持原样
     */
    static bool apply(const PluginManifest& manifest, QString& error);

    /** 恢复 Ela 内置配色：写回 captureDefaults 抓取的原始值 */
    static void resetToDefault();

    /** ElaThemeType::ThemeColor 枚举名与枚举值的对照表 */
    static const QMap<QString, int>& colorNameMap();

private:
    /** 读取并校验 theme.json，返回 light/dark 两张颜色表 */
    static bool readThemeJson(const QString& path,
                              QMap<QString, QColor>& light,
                              QMap<QString, QColor>& dark,
                              QString& error);
};

#endif // THEMEPROVIDER_H
