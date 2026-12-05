#include "qmlbridge.h"
#include "Logger.h"
#include "pluginapibridge.h"
#include "uitokens.h"
#include "usermgr.h"
#include "msgtip.h"

#include "ElaTheme.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

QmlBridge::QmlBridge(QObject* parent)
    : QObject(parent)
{
    hookTheme();
}

void QmlBridge::hookTheme()
{
    connect(UITokens, &UiTokens::sigThemeChanged, this, [this]() {
        // 版本号先自增再发信号，QML 侧读到的一定是新值
        ++_themeVersion;
        emit themeChanged();
    });
}

bool QmlBridge::isDark() const
{
    return UITokens->isDark();
}

QColor QmlBridge::windowBase() const
{
    // 用 Ela 的 WindowBase 槽位，与主窗口底色一致
    return ElaThemeColor(eTheme->getThemeMode(), WindowBase);
}

QColor QmlBridge::pageBackground() const
{
    // BasicBase 就是内置页面（聊天/通讯录/设置）铺的底色，插件页保持一致
    return eTheme->getThemeColor(eTheme->getThemeMode(), ElaThemeType::BasicBase);
}

QColor QmlBridge::textColor() const
{
    return UITokens->text();
}

QColor QmlBridge::textSecondary() const
{
    return UITokens->textSecondary();
}

QColor QmlBridge::primary() const
{
    return UITokens->primary();
}

QColor QmlBridge::surfaceRaised() const
{
    return UITokens->surfaceRaised();
}

QColor QmlBridge::borderColor() const
{
    return UITokens->border();
}

QString QmlBridge::userName() const
{
    auto info = UserMgr::GetInstance()->GetUserInfo();
    return info != nullptr ? info->DisplayName() : QString();
}

bool QmlBridge::toast(const QString& text)
{
    if (text.trimmed().isEmpty()) {
        return false;
    }
    ADDMSG(ElaMessageBarType::Top, text, static_cast<QWidget*>(nullptr), 2, 3000);
    return true;
}

void QmlBridge::log(const QString& text)
{
    LOG_INFO("[qml] " + text.toStdString());
}

QString QmlBridge::httpGet(const QString& url)
{
    // 同步版本直接复用 Lua 侧的实现，白名单/超时/UA/截断规则完全一致
    const QJsonObject root = QJsonDocument::fromJson(
        PluginApiBridge::instance()->httpGet(QStringLiteral("qml"), url).toUtf8()).object();
    if (root.value(QLatin1String("status")).toString() != QLatin1String("ok")) {
        LOG_WARN("QML httpGet 失败：" + root.value(QLatin1String("reason")).toString().toStdString());
        return {};
    }
    return root.value(QLatin1String("data")).toObject()
        .value(QLatin1String("body")).toString();
}

void QmlBridge::httpGetAsync(const QString& url)
{
    // 异步版本：白名单与 UA 复用 PluginApiBridge 的配置，
    // 但请求本身不阻塞事件循环，避免 QML 页面在等网络时界面卡住
    const QUrl target(url);
    const QString scheme = target.scheme().toLower();
    if (!target.isValid() || (scheme != QLatin1String("http") && scheme != QLatin1String("https"))) {
        emit httpFinished(QString(), QStringLiteral("invalid url"));
        return;
    }
    if (!PluginApiBridge::instance()->isHostAllowed(target.host())) {
        LOG_WARN("QML httpGet 请求非白名单域名：" + target.host().toStdString());
        emit httpFinished(QString(), QStringLiteral("domain not allowed: %1").arg(target.host()));
        return;
    }

    QNetworkRequest req{target};
    req.setTransferTimeout(5000);
    req.setHeader(QNetworkRequest::UserAgentHeader, PluginApiBridge::instance()->userAgent());

    QNetworkReply* reply = _nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit httpFinished(QString(), reply->errorString());
            return;
        }
        QByteArray body = reply->readAll();
        if (body.size() > 512 * 1024) {
            body.truncate(512 * 1024);
        }
        emit httpFinished(QString::fromUtf8(body), QString());
    });
}

// ==================== 数据 API ====================
// 全部委托给 PluginApiBridge，与 Lua 侧共用同一套校验、限流与日志。
// 权限不足时返回 null，QML 侧判空即可。

QString QmlBridge::getFriends()
{
    if (!hasPermission(QStringLiteral("friends"))) {
        return {};
    }
    return PluginApiBridge::instance()->getFriends();
}

QString QmlBridge::getCurrentChat()
{
    if (!hasPermission(QStringLiteral("chat"))) {
        return {};
    }
    return PluginApiBridge::instance()->getCurrentChat();
}

QString QmlBridge::sendMessage(int uid, const QString& text)
{
    if (!hasPermission(QStringLiteral("send"))) {
        return {};
    }
    // pluginId 传给底层做每分钟 20 条的限流
    return PluginApiBridge::instance()->sendMessage(_pluginId, uid, text);
}

QString QmlBridge::queryDb(const QString& sql)
{
    if (!hasPermission(QStringLiteral("db"))) {
        return {};
    }
    return PluginApiBridge::instance()->queryDb(sql);
}

void QmlBridge::setPluginContext(const QString& pluginId, const QString& dataDir,
                                 const QStringList& permissions)
{
    _pluginId = pluginId;
    _pluginDir = dataDir;
    _permissions = permissions;
}

bool QmlBridge::hasPermission(const QString& name) const
{
    return _permissions.contains(name, Qt::CaseInsensitive);
}

// ==================== 本地持久化 ====================

QString QmlBridge::dataFilePath() const
{
    if (_pluginDir.isEmpty()) {
        return QString();
    }
    return _pluginDir + QStringLiteral("/data.json");
}

QJsonObject QmlBridge::readDataFile() const
{
    const QString path = dataFilePath();
    if (path.isEmpty()) {
        return {};
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    return doc.isObject() ? doc.object() : QJsonObject();
}

bool QmlBridge::writeDataFile(const QJsonObject& obj) const
{
    const QString path = dataFilePath();
    if (path.isEmpty()) {
        return false;
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        LOG_WARN("插件数据写入失败：" + path.toStdString());
        return false;
    }
    f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    f.close();
    return true;
}

bool QmlBridge::saveData(const QString& key, const QVariant& value)
{
    if (key.isEmpty()) {
        return false;
    }
    QJsonObject obj = readDataFile();
    obj.insert(key, QJsonValue::fromVariant(value));
    return writeDataFile(obj);
}

QVariant QmlBridge::loadData(const QString& key)
{
    if (key.isEmpty()) {
        return {};
    }
    const QJsonObject obj = readDataFile();
    return obj.contains(key) ? obj.value(key).toVariant() : QVariant();
}

bool QmlBridge::removeData(const QString& key)
{
    QJsonObject obj = readDataFile();
    if (!obj.contains(key)) {
        return true;
    }
    obj.remove(key);
    return writeDataFile(obj);
}

bool QmlBridge::clearData()
{
    return writeDataFile(QJsonObject());
}
