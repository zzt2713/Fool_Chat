#ifndef PLUGIN_API_H
#define PLUGIN_API_H

#include <QString>
#include <QJsonObject>
#include <QMap>

/**
 * 插件元数据，来源为插件目录下的 manifest.json
 * 所有字段在加载时校验，校验不通过的插件不进入可用列表
 */
struct PluginManifest
{
    /** 插件唯一标识，反向域名风格，如 com.example.ocean-blue */
    QString id;
    /** 展示名称 */
    QString name;
    /** 语义化版本号，用于兼容性判断 */
    QString version;
    /** 作者名 */
    QString author;
    /** 一句话描述 */
    QString description;
    /** 插件类型：theme / lua-tool */
    QString type;
    /** 入口文件相对路径，相对插件目录 */
    QString entry;
    /** 插件要求的宿主最低版本 */
    QString minAppVersion;
    /** 插件所在目录的绝对路径 */
    QString dirPath;
    /** 是否随程序分发（内置插件在界面上标注「内置」） */
    bool builtin = false;
    /** 首次启用状态：settings 中无记录时采用该值 */
    bool defaultEnabled = false;
    /** 是否已启用，持久化在 settings 中 */
    bool enabled = false;
};

namespace PluginType
{
/** 主题插件：提供浅色与深色两套配色 */
inline const QString Theme = QStringLiteral("theme");
/** 脚本插件：提供 Lua 编写的 AI 工具 */
inline const QString LuaTool = QStringLiteral("lua-tool");
/** 壁纸源插件：提供一组可选的随机图片接口 */
inline const QString Wallpaper = QStringLiteral("wallpaper");
/** 页面插件：控制主界面左侧导航项是否显示，页面实现在主程序内 */
inline const QString Page = QStringLiteral("page");
}

#endif // PLUGIN_API_H
