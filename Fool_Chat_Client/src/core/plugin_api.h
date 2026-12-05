#ifndef PLUGIN_API_H
#define PLUGIN_API_H

#include <QString>
#include <QStringList>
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
    /** 作者主页或仓库地址（可选），插件中心展示便于用户溯源 */
    QString homepage;
    /** 插件类型：theme / lua-tool */
    QString type;
    /** 入口文件相对路径，相对插件目录 */
    QString entry;
    /** 图标文件相对路径（可选）；为空时按 id 哈希生成占位图 */
    QString icon;
    /** 插件要求的宿主最低版本 */
    QString minAppVersion;
    /** 插件所在目录的绝对路径 */
    QString dirPath;
    /** 是否随程序分发（内置插件在界面上标注「内置」） */
    bool builtin = false;
    /** 首次启用状态：settings 中无记录时采用该值 */
    bool defaultEnabled = false;
    /** 插件申请的宿主能力（friends / chat / send / db / http / toast），空表示未声明 */
    QStringList permissions;
    /** widget 插件的挂载点：nav-page / chat-toolbar / sidebar / chat-panel */
    QString mount;
    /** widget 插件在导航栏的标题（mount=nav-page 时用） */
    QString navTitle;
    /** widget 插件在导航栏的图标名（Ela 图标名，见 iconFromName） */
    QString navIcon;
    /** widget 插件归属的导航分组，默认「社交动态」 */
    QString navGroup;
    /** 最近一次加载失败的原因，空表示加载成功或尚未尝试（运行期状态，不来自 manifest.json） */
    QString loadError;
    /** 已启用但需要重启应用才生效（运行期状态） */
    bool pendingRestart = false;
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
/** 数据页插件：插件提供 JSON 描述，宿主渲染成通用列表页 */
inline const QString PageData = QStringLiteral("page-data");
/** 消息过滤插件：Lua 脚本拦截/改写收到的消息 */
inline const QString MessageFilter = QStringLiteral("message-filter");
/** 快捷键插件：声明「按键 → 已有动作」映射 */
inline const QString Shortcut = QStringLiteral("shortcut");
/** 通知规则插件：免打扰时段与关键词白名单 */
inline const QString NotifyRule = QStringLiteral("notify-rule");
/** 表情包插件：提供一组自定义表情图片 */
inline const QString Sticker = QStringLiteral("sticker");
/** 气泡样式插件：提供一套消息气泡的视觉样式（纯 JSON，不执行代码） */
inline const QString BubbleStyle = QStringLiteral("bubble-style");
/** 事件钩子插件：Lua 脚本响应应用内事件（只读，不改消息） */
inline const QString EventHook = QStringLiteral("event-hook");
/** 界面插件：QML 文件，宿主用 QQuickWidget 挂到指定挂载点 */
inline const QString Widget = QStringLiteral("widget");
}

/** widget 插件的挂载点 */
namespace WidgetMount
{
/** 导航栏新增一项，点开是完整 QML 页面（当前唯一实现） */
inline const QString NavPage = QStringLiteral("nav-page");
/** 聊天输入框工具条右侧（未实现） */
inline const QString ChatToolbar = QStringLiteral("chat-toolbar");
/** 左侧导航栏底部（未实现） */
inline const QString Sidebar = QStringLiteral("sidebar");
/** 聊天区右侧抽屉（未实现） */
inline const QString ChatPanel = QStringLiteral("chat-panel");
}

/** manifest 里声明的权限名 */
namespace PluginPermission
{
/** 读取好友列表（app.getFriends） */
inline const QString Friends = QStringLiteral("friends");
/** 读取当前会话与最近消息（app.getCurrentChat） */
inline const QString Chat = QStringLiteral("chat");
/** 向好友发送文本消息（app.sendMessage） */
inline const QString Send = QStringLiteral("send");
/** 只读查询本地 foolchat.db（app.queryDb） */
inline const QString Db = QStringLiteral("db");
/** 受限 HTTP GET（app.httpGet） */
inline const QString Http = QStringLiteral("http");
/** 右上角提示条（app.toast） */
inline const QString Toast = QStringLiteral("toast");
}

#endif // PLUGIN_API_H
