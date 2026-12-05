#include "pluginapibridge.h"
#include "Logger.h"
#include "apppaths.h"
#include "localdb.h"
#include "usermgr.h"
#include "msgtip.h"

#include <QDateTime>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTimer>
#include <QUrl>
#include <QVariant>

namespace {
/** queryDb 允许访问的表 */
const QStringList& allowedTables()
{
    static const QStringList tables = {
        QStringLiteral("songs"), QStringLiteral("messages"), QStringLiteral("friends")};
    return tables;
}

/** 取 SQL 里 FROM / JOIN 后面紧跟的表名（小写） */
QStringList referencedTables(const QString& sql)
{
    QStringList out;
    static const QRegularExpression re(
        QStringLiteral("\\b(?:from|join)\\s+([A-Za-z_][A-Za-z0-9_]*)"),
        QRegularExpression::CaseInsensitiveOption);
    auto it = re.globalMatch(sql);
    while (it.hasNext()) {
        out << it.next().captured(1).toLower();
    }
    return out;
}
} // namespace

PluginApiBridge* PluginApiBridge::instance()
{
    static PluginApiBridge bridge;
    return &bridge;
}

void PluginApiBridge::setChatAccessors(std::function<int()> currentUid,
                                       std::function<bool(int, const QString&)> sendText)
{
    _currentUid = std::move(currentUid);
    _sendText = std::move(sendText);
}

QString PluginApiBridge::okReply(const QJsonObject& data)
{
    QJsonObject root;
    root[QStringLiteral("status")] = QStringLiteral("ok");
    root[QStringLiteral("data")] = data;
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

QString PluginApiBridge::errorReply(const QString& reason)
{
    QJsonObject root;
    root[QStringLiteral("status")] = QStringLiteral("error");
    root[QStringLiteral("reason")] = reason;
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

QString PluginApiBridge::getFriends(bool includePrivate) const
{
    QJsonArray friends;
    for (const auto& f : UserMgr::GetInstance()->GetAllFriends()) {
        if (f == nullptr) {
            continue;
        }
        QJsonObject item;
        item[QStringLiteral("uid")] = f->_uid;
        item[QStringLiteral("name")] = f->_name;
        item[QStringLiteral("nick")] = f->_nick;
        item[QStringLiteral("icon")] = f->_icon;
        item[QStringLiteral("status")] = f->_status;
        if (includePrivate) {
            item[QStringLiteral("back")] = f->_back;
            item[QStringLiteral("desc")] = f->_desc;
        }
        friends.append(item);
    }
    QJsonObject data;
    data[QStringLiteral("total")] = static_cast<int>(friends.size());
    data[QStringLiteral("friends")] = friends;
    return okReply(data);
}

QString PluginApiBridge::getCurrentChat() const
{
    if (!_currentUid) {
        return errorReply(QStringLiteral("chat page not ready"));
    }
    const int uid = _currentUid();
    if (uid == 0) {
        return errorReply(QStringLiteral("no chat opened"));
    }
    auto info = UserMgr::GetInstance()->GetFriendById(uid);
    if (info == nullptr) {
        return errorReply(QStringLiteral("friend not found"));
    }

    QJsonArray messages;
    const auto& msgs = info->_chat_msgs;
    const int total = static_cast<int>(msgs.size());
    const int begin = qMax(0, total - kMaxChatMessages);
    for (int i = begin; i < total; ++i) {
        QJsonObject item;
        item[QStringLiteral("msgid")] = msgs[i]->_msg_id;
        item[QStringLiteral("from")] = msgs[i]->_from_uid;
        item[QStringLiteral("content")] = msgs[i]->_msg_content;
        item[QStringLiteral("time")] = static_cast<double>(msgs[i]->_time);
        messages.append(item);
    }

    QJsonObject data;
    data[QStringLiteral("uid")] = info->_uid;
    data[QStringLiteral("name")] = info->DisplayName();
    data[QStringLiteral("messages")] = messages;
    return okReply(data);
}

QString PluginApiBridge::sendMessage(const QString& pluginId, int uid, const QString& text)
{
    if (uid <= 0) {
        return errorReply(QStringLiteral("invalid uid (must be a real friend)"));
    }
    if (text.trimmed().isEmpty()) {
        return errorReply(QStringLiteral("text is empty"));
    }
    if (text.length() > kMaxTextLength) {
        return errorReply(QStringLiteral("text too long (max %1)").arg(kMaxTextLength));
    }
    if (!_sendText) {
        return errorReply(QStringLiteral("chat page not ready"));
    }
    if (UserMgr::GetInstance()->GetFriendById(uid) == nullptr) {
        return errorReply(QStringLiteral("not a friend"));
    }

    // 每分钟滑动窗口限流，防脚本 bug 刷屏
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QList<qint64>& stamps = _sendStamps[pluginId];
    while (!stamps.isEmpty() && now - stamps.first() > 60 * 1000) {
        stamps.removeFirst();
    }
    if (stamps.size() >= kSendPerMinute) {
        LOG_WARN("插件 " + pluginId.toStdString() + " 发送超限，已拒绝");
        return errorReply(QStringLiteral("rate limited (max %1 per minute)").arg(kSendPerMinute));
    }
    stamps.append(now);

    if (!_sendText(uid, text)) {
        return errorReply(QStringLiteral("send failed"));
    }
    LOG_INFO("插件 " + pluginId.toStdString() + " 发送消息 → uid " + std::to_string(uid));
    return okReply(QJsonObject{{QStringLiteral("touid"), uid}});
}

QString PluginApiBridge::queryDb(const QString& sql) const
{
    const QString trimmed = sql.trimmed();
    if (trimmed.isEmpty()) {
        return errorReply(QStringLiteral("sql is empty"));
    }
    // 只读：必须以 SELECT 开头，且不含多语句与写操作关键字
    static const QRegularExpression writeRe(
        QStringLiteral("\\b(insert|update|delete|drop|alter|create|replace|attach|pragma|vacuum)\\b"),
        QRegularExpression::CaseInsensitiveOption);
    if (!trimmed.startsWith(QStringLiteral("select"), Qt::CaseInsensitive)
        || trimmed.contains(QLatin1Char(';'))
        || writeRe.match(trimmed).hasMatch()) {
        return errorReply(QStringLiteral("only single SELECT is allowed"));
    }
    const QStringList tables = referencedTables(trimmed);
    if (tables.isEmpty()) {
        return errorReply(QStringLiteral("no table referenced"));
    }
    for (const QString& t : tables) {
        if (!allowedTables().contains(t)) {
            return errorReply(QStringLiteral("table not allowed: %1").arg(t));
        }
    }
    if (!LocalDB::instance()->isOpen()) {
        return errorReply(QStringLiteral("local db not open"));
    }

    QSqlQuery query(LocalDB::instance()->database());
    if (!query.exec(trimmed)) {
        return errorReply(query.lastError().text());
    }

    QJsonArray rows;
    while (query.next() && rows.size() < kMaxDbRows) {
        QJsonObject row;
        const auto rec = query.record();
        for (int i = 0; i < rec.count(); ++i) {
            const QVariant v = query.value(i);
            if (v.isNull()) {
                row.insert(rec.fieldName(i), QJsonValue::Null);
            } else {
                row.insert(rec.fieldName(i), QJsonValue::fromVariant(v));
            }
        }
        rows.append(row);
    }
    QJsonObject data;
    data[QStringLiteral("rows")] = rows;
    return okReply(data);
}

PluginApiBridge::HttpPolicy PluginApiBridge::loadHttpPolicy()
{
    HttpPolicy policy;
    QSettings settings(AppPaths::configFile(), QSettings::IniFormat);
    // 空 = 放行所有公网域名，插件作者不用改配置就能调任意 API。
    // 填了就是白名单模式，只有列出的域名（含子域）能访问。
    const QString domains = settings.value(QStringLiteral("plugin/http/allowed_domains")).toString();
    for (const QString& d : domains.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString host = d.trimmed().toLower();
        if (!host.isEmpty()) {
            policy.domains << host;
        }
    }
    const int timeout = settings.value(QStringLiteral("plugin/http/timeout_ms"), 5000).toInt();
    const int maxKb = settings.value(QStringLiteral("plugin/http/max_response_kb"), 512).toInt();
    policy.timeoutMs = qBound(500, timeout, 15000);
    policy.maxResponseKb = qBound(8, maxKb, 4096);
    const QString ua = settings.value(QStringLiteral("plugin/http/user_agent")).toString().trimmed();
    if (!ua.isEmpty()) {
        policy.userAgent = ua;
    }
    return policy;
}

bool PluginApiBridge::hostAllowed(const QString& host, const QStringList& domains)
{
    const QString h = host.toLower();
    // 黑名单：拦掉本机与内网，防止插件探测用户局域网服务。
    // 公网域名一律放行，插件作者无需改配置。
    static const QStringList blocked = {
        QStringLiteral("localhost"),
        QStringLiteral("127.0.0.1"),
        QStringLiteral("0.0.0.0"),
        QStringLiteral("::1"),
    };
    if (blocked.contains(h)) {
        return false;
    }
    // 私有网段 10.x / 192.168.x / 172.16-31.x
    if (h.startsWith(QLatin1String("10.")) || h.startsWith(QLatin1String("192.168."))) {
        return false;
    }
    if (h.startsWith(QLatin1String("172."))) {
        const QStringList segs = h.split(QLatin1Char('.'));
        if (segs.size() > 1) {
            bool ok = false;
            const int second = segs.at(1).toInt(&ok);
            if (ok && second >= 16 && second <= 31) {
                return false;
            }
        }
    }

    // 白名单非空时再做域名匹配（兼容旧配置）
    if (domains.isEmpty()) {
        return true;
    }
    for (const QString& d : domains) {
        if (h == d || h.endsWith(QLatin1Char('.') + d)) {
            return true;
        }
    }
    return false;
}

QString PluginApiBridge::httpGet(const QString& pluginId, const QString& url)
{
    const HttpPolicy policy = loadHttpPolicy();
    const QUrl target(url);
    const QString scheme = target.scheme().toLower();
    if (!target.isValid() || (scheme != QLatin1String("http") && scheme != QLatin1String("https"))) {
        return errorReply(QStringLiteral("invalid url"));
    }
    if (!hostAllowed(target.host(), policy.domains)) {
        LOG_WARN("插件 " + pluginId.toStdString() + " 请求被拒绝：" + target.host().toStdString());
        return errorReply(QStringLiteral("host blocked: %1").arg(target.host()));
    }

    // Lua 侧是同步调用，这里用局部事件循环等待结果；超时强制中止避免卡住界面
    QNetworkRequest req(target);
    req.setTransferTimeout(policy.timeoutMs);
    // wttr.in 这类服务对浏览器 UA 返回 HTML、对 curl/* 返回 JSON，
    // 所以 UA 走配置，插件自己没法改请求头
    if (!policy.userAgent.isEmpty()) {
        req.setHeader(QNetworkRequest::UserAgentHeader, policy.userAgent);
    }
    QNetworkReply* reply = _nam.get(req);

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&loop, reply]() {
        reply->abort();
        loop.quit();
    });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    timer.start(policy.timeoutMs);
    loop.exec();
    timer.stop();

    const QString error = reply->error() == QNetworkReply::NoError
                              ? QString()
                              : reply->errorString();
    QByteArray body = reply->readAll();
    reply->deleteLater();

    if (!error.isEmpty()) {
        LOG_WARN("插件 " + pluginId.toStdString() + " httpGet 失败：" + error.toStdString());
        return errorReply(error);
    }
    const int maxBytes = policy.maxResponseKb * 1024;
    if (body.size() > maxBytes) {
        body.truncate(maxBytes);
    }
    QJsonObject data;
    data[QStringLiteral("body")] = QString::fromUtf8(body);
    return okReply(data);
}

bool PluginApiBridge::isHostAllowed(const QString& host) const
{
    const HttpPolicy policy = loadHttpPolicy();
    return hostAllowed(host, policy.domains);
}

QString PluginApiBridge::userAgent() const
{
    return loadHttpPolicy().userAgent;
}

QString PluginApiBridge::toast(const QString& text)
{
    if (text.trimmed().isEmpty()) {
        return errorReply(QStringLiteral("text is empty"));
    }
    // 父控件传空：msgTip 会退到当前活动窗口，避免在无窗口场景下静默丢弃
    ADDMSG(ElaMessageBarType::Top, text, static_cast<QWidget*>(nullptr), 2, 3000);
    return okReply(QJsonObject{});
}
