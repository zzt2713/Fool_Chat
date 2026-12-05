#ifndef BLOG_PAGE_H
#define BLOG_PAGE_H

#include "../Chat_Comp/page_base.h"
#include "../src/core/blogapi.h"

class BlogApi;
class BlogCard;
class ElaPushButton;
class QVBoxLayout;
class QWidget;

/**
 * 博客文章页
 *
 * 从 Fool Blog 拉取文章列表，以卡片形式展示；点击卡片用浏览器打开原文。
 * 顶部提供「刷新」与「打开站点」，卡片区随窗口宽度自动换行铺满。
 */
class BlogPage : public Page_Base
{
    Q_OBJECT
public:
    explicit BlogPage(QWidget* parent = nullptr);
    ~BlogPage() override;

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    /** 按拉取到的文章重建卡片 */
    void rebuildCards(const QVector<BlogArticle>& articles);
    /** 重新拉取 */
    void refresh();
    /** 按容器宽度重排卡片宽度：一列铺满或两列等分 */
    void relayoutCards();

    BlogApi* _api{nullptr};
    QVBoxLayout* _cardLayout{nullptr};
    QWidget* _cardHost{nullptr};
    ElaPushButton* _refreshBtn{nullptr};
    QVector<BlogArticle> _articles;
    /** 卡片指针与文章 id 的对应，用于封面下载完后刷新 */
    QHash<int, QWidget*> _cardById;
    /** 当前所有卡片，便于按窗口宽度统一调整宽度 */
    QVector<BlogCard*> _cards;
};

#endif // BLOG_PAGE_H