#ifndef BLOGAPI_H
#define BLOGAPI_H

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QObject>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <QVector>

class QNetworkAccessManager;

/**
 * 一篇博客文章
 */
struct BlogArticle
{
    int id = 0;
    QString title;
    QString summary;
    /** 封面绝对 URL，可能为空 */
    QString coverUrl;
    /** 作者昵称 */
    QString author;
    /** 发布时间 */
    QDateTime publishedAt;
    /** 标签名列表 */
    QStringList tags;
    int viewCount = 0;
    int likeCount = 0;
    int commentCount = 0;
    /** 置顶标记，> 0 表示置顶 */
    int isTop = 0;
    /** 是否推荐 */
    bool recommended = false;
};

/**
 * Fool Blog 站点接口封装
 *
 * 只读拉取文章列表，不做登录与写操作。封面图按 URL 缓存，避免重复下载。
 */
class BlogApi : public QObject
{
    Q_OBJECT
public:
    explicit BlogApi(QObject* parent = nullptr);

    /** 拉取文章列表；成功发出 sigArticlesReady，失败发出 sigFailed */
    void fetchArticles(int page = 1, int pageSize = 20);

    /** 文章详情页的浏览器地址 */
    static QString articleUrl(int id);

    /** 取封面图；未缓存时返回空并触发异步下载，下载完成后发 sigCoverReady */
    QPixmap cover(const QString& url);

    /** 站点首页 */
    static QString siteUrl();

Q_SIGNALS:
    void sigArticlesReady(const QVector<BlogArticle>& articles);
    void sigFailed(const QString& reason);
    /** 某张封面下载完成，调用方可据此刷新对应卡片 */
    void sigCoverReady(const QString& url);

private:
    void requestCover(const QString& url);

    QNetworkAccessManager* _nam;
    QHash<QString, QPixmap> _coverCache;
    QSet<QString> _pendingCovers;
};

#endif // BLOGAPI_H