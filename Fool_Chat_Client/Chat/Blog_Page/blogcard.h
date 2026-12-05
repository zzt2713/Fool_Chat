#ifndef BLOGCARD_H
#define BLOGCARD_H

#include "../src/core/blogapi.h"
#include <QPixmap>
#include <QWidget>

/**
 * 博客文章卡片
 *
 * 参照 QT-Fool-BLog 的文章列表项：左侧封面、右侧标题两行 + 摘要一行 + 元信息，
 * 整体自绘保证流畅。卡片尺寸比插件卡片更宽更高，更像文章条目。
 */
class BlogCard : public QWidget
{
    Q_OBJECT
public:
    /** 卡片最小宽度：低于此值文字区会挤成一团 */
    static constexpr int kMinCardWidth = 420;
    static constexpr int kCardHeight = 148;
    static constexpr int kCoverWidth = 180;
    static constexpr int kCoverHeight = 100;
    static constexpr int kPadding = 16;

    explicit BlogCard(const BlogArticle& article, QWidget* parent = nullptr);

    /** 设置卡片宽度（跟随容器铺满） */
    void setCardWidth(int width);

    /** 封面异步下载完成后回填 */
    void setCover(const QPixmap& pix);

    const BlogArticle& article() const { return _article; }

signals:
    /** 点击卡片 */
    void clicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    /** 无封面时画标题首字占位 */
    void paintPlaceholderCover(QPainter& p, const QRect& rect) const;

    BlogArticle _article;
    QPixmap _cover;
    bool _hovered{false};
};

#endif // BLOGCARD_H
