#include "blogapi.h"
#include "Logger.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace {
const char* kSiteBase = "https://foolblog.me";

/** 把接口返回的相对路径补成绝对 URL */
QString absoluteUrl(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    if (path.startsWith(QLatin1String("http"), Qt::CaseInsensitive)) {
        return path;
    }
    return QString::fromLatin1(kSiteBase) + path;
}

/** 解析 ISO8601 时间，兼容接口里的 +08:00 时区 */
QDateTime parseTime(const QString& text)
{
    QDateTime dt = QDateTime::fromString(text, Qt::ISODate);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(text, Qt::ISODateWithMs);
    }
    return dt;
}
} // namespace

BlogApi::BlogApi(QObject* parent)
    : QObject(parent)
    , _nam(new QNetworkAccessManager(this))
{
}

QString BlogApi::siteUrl()
{
    return QString::fromLatin1(kSiteBase);
}

QString BlogApi::articleUrl(int id)
{
    return QStringLiteral("%1/article/%2").arg(QString::fromLatin1(kSiteBase)).arg(id);
}

void BlogApi::fetchArticles(int page, int pageSize)
{
    const QUrl url(QStringLiteral("%1/api/articles?page=%2&page_size=%3")
                       .arg(QString::fromLatin1(kSiteBase))
                       .arg(page)
                       .arg(pageSize));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FoolChat"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(10000);

    QNetworkReply* reply = _nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit sigFailed(QStringLiteral("网络错误：%1").arg(reply->errorString()));
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            emit sigFailed(QStringLiteral("响应格式异常"));
            return;
        }

        const QJsonObject root = doc.object();
        if (root.value(QLatin1String("code")).toInt(-1) != 0) {
            emit sigFailed(QStringLiteral("接口返回错误码"));
            return;
        }

        const QJsonArray list = root.value(QLatin1String("data")).toObject()
                                    .value(QLatin1String("articles")).toArray();

        QVector<BlogArticle> articles;
        articles.reserve(list.size());
        for (const QJsonValue& v : list) {
            const QJsonObject o = v.toObject();
            BlogArticle a;
            a.id = o.value(QLatin1String("id")).toInt();
            a.title = o.value(QLatin1String("title")).toString();
            a.summary = o.value(QLatin1String("summary")).toString();
            a.coverUrl = absoluteUrl(o.value(QLatin1String("cover")).toString());
            a.author = o.value(QLatin1String("author")).toObject()
                           .value(QLatin1String("nickname")).toString();
            a.publishedAt = parseTime(o.value(QLatin1String("published_at")).toString());
            if (!a.publishedAt.isValid()) {
                a.publishedAt = parseTime(o.value(QLatin1String("created_at")).toString());
            }
            for (const QJsonValue& tag : o.value(QLatin1String("tags")).toArray()) {
                a.tags << tag.toObject().value(QLatin1String("name")).toString();
            }
            a.viewCount = o.value(QLatin1String("view_count")).toInt();
            a.likeCount = o.value(QLatin1String("like_count")).toInt();
            a.commentCount = o.value(QLatin1String("comment_count")).toInt();
            a.isTop = o.value(QLatin1String("is_top")).toInt();
            a.recommended = o.value(QLatin1String("is_recommended")).toBool();
            articles.append(a);
        }

        LOG_INFO("博客文章拉取完成，共 " + std::to_string(articles.size()) + " 篇");
        emit sigArticlesReady(articles);
    });
}

QPixmap BlogApi::cover(const QString& url)
{
    if (url.isEmpty()) {
        return QPixmap();
    }
    const auto it = _coverCache.constFind(url);
    if (it != _coverCache.cend()) {
        return it.value();
    }
    requestCover(url);
    return QPixmap();
}

void BlogApi::requestCover(const QString& url)
{
    if (_pendingCovers.contains(url)) {
        return;
    }
    _pendingCovers.insert(url);

    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FoolChat"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(10000);

    QNetworkReply* reply = _nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url]() {
        reply->deleteLater();
        _pendingCovers.remove(url);
        if (reply->error() != QNetworkReply::NoError) {
            return;   // 封面失败不提示，卡片会显示占位色块
        }
        QPixmap pix;
        if (!pix.loadFromData(reply->readAll())) {
            return;
        }
        _coverCache.insert(url, pix);
        emit sigCoverReady(url);
    });
}