#include "blog_page.h"
#include "blogcard.h"
#include "../src/widgets/msgtip.h"
#include <ElaIcon.h>
#include <ElaPushButton.h>
#include <ElaScrollPageArea.h>
#include <ElaText.h>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QUrl>
#include <QVBoxLayout>

BlogPage::BlogPage(QWidget* parent)
    : Page_Base(parent)
{
    setWindowTitle("博客文章");

    QWidget* centralWidget = new QWidget(this);
    centralWidget->setWindowTitle("博客文章");

    _refreshBtn = new ElaPushButton("刷新", this);
    _refreshBtn->setElaIcon(ElaIconType::ArrowsRotate);
    _refreshBtn->setFixedWidth(110);

    ElaPushButton* siteBtn = new ElaPushButton("打开站点", this);
    siteBtn->setElaIcon(ElaIconType::Globe);
    siteBtn->setFixedWidth(140);
    connect(siteBtn, &ElaPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl(BlogApi::siteUrl()));
    });

    ElaScrollPageArea* toolbarArea = new ElaScrollPageArea(this);
    auto* toolbar = new QHBoxLayout(toolbarArea);
    toolbar->addWidget(new ElaText("来自 Fool Blog 的文章", 15, this));
    toolbar->addStretch();
    toolbar->addWidget(siteBtn);
    toolbar->addSpacing(8);
    toolbar->addWidget(_refreshBtn);

    // 工具栏固定，不随卡片滚动
    auto* fixedBar = new QWidget(this);
    auto* fixedLayout = new QVBoxLayout(fixedBar);
    fixedLayout->setContentsMargins(0, 8, 0, 8);
    fixedLayout->setSpacing(8);
    auto* desc = new ElaText("内容实时来自 foolblog.me，点击卡片在浏览器中阅读全文", 12, fixedBar);
    desc->setWordWrap(true);
    fixedLayout->addWidget(desc);
    fixedLayout->addWidget(toolbarArea);
    setCustomWidget(fixedBar);

    _cardHost = new QWidget(this);
    // 文章卡片单列铺满，用垂直布局而非流式布局，避免被拆成两列
    _cardLayout = new QVBoxLayout(_cardHost);
    _cardLayout->setContentsMargins(0, 0, 0, 0);
    _cardLayout->setSpacing(10);

    auto* centerVLayout = new QVBoxLayout(centralWidget);
    centerVLayout->setContentsMargins(0, 8, 0, 0);
    centerVLayout->addWidget(_cardHost);
    centerVLayout->addStretch();

    addCentralWidget(centralWidget, true, false, 0);

    _api = new BlogApi(this);
    connect(_api, &BlogApi::sigArticlesReady, this,
            [this](const QVector<BlogArticle>& articles) {
        _refreshBtn->setEnabled(true);
        rebuildCards(articles);
    });
    connect(_api, &BlogApi::sigFailed, this, [this](const QString& reason) {
        _refreshBtn->setEnabled(true);
        ADDMSG(ElaMessageBarType::Top, QStringLiteral("加载博客失败：%1").arg(reason), this, 0, 3500);
    });
    connect(_refreshBtn, &ElaPushButton::clicked, this, [this]() { refresh(); });

    // 封面下载完成：在构造函数里只连一次。
    // 放在 rebuildCards 里连会有两个问题：
    //   1) Qt::UniqueConnection 对 lambda 无效，每次重建都叠加一条连接
    //   2) 下载可能在 connect 之前就完成，卡片永远收不到通知
    connect(_api, &BlogApi::sigCoverReady, this, [this](const QString& url) {
        for (const BlogArticle& a : _articles) {
            if (a.coverUrl != url) {
                continue;
            }
            auto* card = qobject_cast<BlogCard*>(_cardById.value(a.id));
            if (card != nullptr) {
                const QPixmap pix = _api->cover(url);
                if (!pix.isNull()) {
                    card->setCover(pix);
                }
            }
            break;
        }
    });

    refresh();
}

BlogPage::~BlogPage() = default;

void BlogPage::resizeEvent(QResizeEvent* event)
{
    Page_Base::resizeEvent(event);
    relayoutCards();
}

void BlogPage::relayoutCards()
{
    if (_cardLayout == nullptr || _cardHost == nullptr || _cards.isEmpty()) {
        return;
    }
    // 文章卡片始终单列铺满整行，不做多列排布
    const int cardWidth = _cardHost->width();

    for (BlogCard* card : _cards) {
        card->setCardWidth(cardWidth);
    }
}

void BlogPage::refresh()
{
    _refreshBtn->setEnabled(false);
    _api->fetchArticles();
}

void BlogPage::rebuildCards(const QVector<BlogArticle>& articles)
{
    _articles = articles;
    _cardById.clear();
    _cards.clear();

    // 清空旧卡片
    while (QLayoutItem* item = _cardLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }

    if (articles.isEmpty()) {
        _cardLayout->addWidget(new ElaText("暂无文章", 13, _cardHost));
        return;
    }

    for (const BlogArticle& a : articles) {
        // 自绘卡片：比插件卡片更宽更高，按文章条目排版
        auto* card = new BlogCard(a, _cardHost);

        const QString url = BlogApi::articleUrl(a.id);
        connect(card, &BlogCard::clicked, this, [url]() {
            QDesktopServices::openUrl(QUrl(url));
        });

        // 先登记映射再请求封面：cover() 会异步发起下载，
        // 若下载在本轮循环内完成，sigCoverReady 需要能查到这张卡
        _cardById.insert(a.id, card);
        _cards.append(card);
        _cardLayout->addWidget(card);

        // 有缓存立即用，没有则触发下载、先显示占位图
        const QPixmap pix = _api->cover(a.coverUrl);
        if (!pix.isNull()) {
            card->setCover(pix);
        }
    }

    // 已在构造函数里连接 sigCoverReady，这里只重排宽度
    relayoutCards();
}