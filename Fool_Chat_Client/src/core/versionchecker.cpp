#include "versionchecker.h"
#include "Logger.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

#ifndef APP_VERSION
#define APP_VERSION "1.0.0"
#endif

namespace {
/** 仓库坐标，换成其他仓库时只改这两行 */
const char* kRepoOwner = "zzt2713";
const char* kRepoName = "Fool_Chat";
} // namespace

VersionChecker::VersionChecker(QObject* parent)
    : QObject(parent)
    , _nam(new QNetworkAccessManager(this))
{
}

QString VersionChecker::currentVersion()
{
    return QString::fromLatin1(APP_VERSION);
}

int VersionChecker::compareVersion(const QString& a, const QString& b)
{
    // 去掉前缀 v，按点分段比较
    const auto norm = [](QString s) {
        if (s.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) {
            s.remove(0, 1);
        }
        return s;
    };
    const QStringList sa = norm(a).split(QLatin1Char('.'));
    const QStringList sb = norm(b).split(QLatin1Char('.'));
    const int n = qMax(sa.size(), sb.size());
    for (int i = 0; i < n; ++i) {
        const int x = i < sa.size() ? sa.at(i).toInt() : 0;
        const int y = i < sb.size() ? sb.at(i).toInt() : 0;
        if (x != y) {
            return x - y;
        }
    }
    return 0;
}

void VersionChecker::checkLatest()
{
    if (_busy) {
        return;
    }
    _busy = true;

    const QUrl url(QStringLiteral("https://api.github.com/repos/%1/%2/releases/latest")
                       .arg(QLatin1String(kRepoOwner), QLatin1String(kRepoName)));
    QNetworkRequest req(url);
    // GitHub API 要求带 User-Agent，否则 403
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FoolChat-Updater"));
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply* reply = _nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        _busy = false;

        if (reply->error() != QNetworkReply::NoError) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 404) {
                emit sigFailed(QStringLiteral("仓库尚未发布任何版本"));
            } else if (status == 403) {
                emit sigFailed(QStringLiteral("请求过于频繁，请稍后再试"));
            } else {
                emit sigFailed(QStringLiteral("网络错误：%1").arg(reply->errorString()));
            }
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            emit sigFailed(QStringLiteral("响应格式异常"));
            return;
        }
        const QJsonObject obj = doc.object();
        const QString tag = obj.value(QLatin1String("tag_name")).toString();
        const QString htmlUrl = obj.value(QLatin1String("html_url")).toString();
        const QString notes = obj.value(QLatin1String("body")).toString();
        if (tag.isEmpty()) {
            emit sigFailed(QStringLiteral("未获取到版本号"));
            return;
        }

        const bool hasUpdate = compareVersion(tag, currentVersion()) > 0;
        LOG_INFO("版本检查完成：当前 " + currentVersion().toStdString()
                 + "，最新 " + tag.toStdString());
        emit sigChecked(hasUpdate, tag, htmlUrl, notes);
    });
}
