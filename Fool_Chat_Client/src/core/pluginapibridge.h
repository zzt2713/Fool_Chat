#ifndef PLUGINAPIBRIDGE_H
#define PLUGINAPIBRIDGE_H

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QString>
#include <QStringList>
#include <functional>

/**
 * 插件宿主 API 的统一出口
 *
 * Lua 侧 app.* 的每个函数最终都落到这里，集中做权限外的数据校验、
 * 频率限制、SQL/域名白名单与日志，便于排查插件滥用。
 * 所有调用都在主线程执行。
 */
class PluginApiBridge
{
public:
    /** 单插件每分钟最多发送的消息条数（防脚本 bug 刷屏，非防恶意） */
    static constexpr int kSendPerMinute = 20;
    /** 单条消息最大字符数，与输入框分片上限一致 */
    static constexpr int kMaxTextLength = 1024;
    /** getCurrentChat 返回的最大消息条数 */
    static constexpr int kMaxChatMessages = 50;
    /** queryDb 单次返回的最大行数 */
    static constexpr int kMaxDbRows = 200;

    static PluginApiBridge* instance();

    /**
     * 注入当前会话访问器，由 C_Window 构造时调用
     * 窗口销毁时传空函数清空，避免回调里访问已删除的页面
     */
    void setChatAccessors(std::function<int()> currentUid,
                          std::function<bool(int, const QString&)> sendText);

    /**
     * 好友列表：uid/name/nick/icon/status
     * includePrivate=true 时额外带 back（备注）与 desc（签名），仅供内置工具使用；
     * 插件 app.getFriends() 永远走 false，不向插件暴露这两项。
     */
    QString getFriends(bool includePrivate = false) const;
    /** 当前打开的会话：uid/name + 最近 50 条消息 */
    QString getCurrentChat() const;
    /** 向好友发送文本消息，pluginId 用于频率限制 */
    QString sendMessage(const QString& pluginId, int uid, const QString& text);
    /** 只读查询本地 foolchat.db，仅允许 SELECT 与白名单表 */
    QString queryDb(const QString& sql) const;
    /** 受限 HTTP GET，域名白名单来自 config.ini 的 [plugin.http] */
    QString httpGet(const QString& pluginId, const QString& url);

    /** 域名是否在白名单内，供 QML 侧异步请求复用同一套策略 */
    bool isHostAllowed(const QString& host) const;
    /** 当前配置的 User-Agent */
    QString userAgent() const;
    /** 右上角提示条 */
    QString toast(const QString& text);

private:
    PluginApiBridge() = default;

    /** config.ini [plugin.http] 的解析结果 */
    struct HttpPolicy
    {
        /** 允许访问的域名，空表示全部拒绝 */
        QStringList domains;
        /** 单次请求超时（毫秒） */
        int timeoutMs = 5000;
        /** 响应体最大字节数，超出截断 */
        int maxResponseKb = 512;
        /** 请求 User-Agent；部分 API（如 wttr.in）靠它决定返回 JSON 还是 HTML */
        QString userAgent = QStringLiteral("curl/8.0");
    };

    static HttpPolicy loadHttpPolicy();
    /** 域名匹配：精确相等或为其子域 */
    static bool hostAllowed(const QString& host, const QStringList& domains);
    /** 组装统一回包 */
    static QString okReply(const QJsonObject& data);
    static QString errorReply(const QString& reason);

    QNetworkAccessManager _nam;
    /** 当前会话 uid 的取值函数，为空表示聊天页尚未就绪 */
    std::function<int()> _currentUid;
    /** 发消息回调，返回 false 表示聊天页不可用或好友不存在 */
    std::function<bool(int, const QString&)> _sendText;
    /** 各插件的发送时间戳（毫秒），用于每分钟频率限制 */
    QHash<QString, QList<qint64>> _sendStamps;
};

#endif // PLUGINAPIBRIDGE_H
