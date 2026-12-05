#ifndef GENERICLISTCARD_H
#define GENERICLISTCARD_H

#include <QPixmap>
#include <QString>
#include <QWidget>

/**
 * 通用列表卡片
 *
 * 与 BlogCard 同样是自绘控件，但内容来自任意 JSON：
 * 标题、副标题、描述、封面、跳转链接都由插件字段映射得到。
 */
class GenericListCard : public QWidget
{
    Q_OBJECT
public:
    static constexpr int kCardHeight = 132;
    static constexpr int kCoverWidth = 160;
    static constexpr int kCoverHeight = 92;
    static constexpr int kPadding = 16;

    GenericListCard(const QString& title, const QString& subtitle, const QString& description,
                    QWidget* parent = nullptr);

    /** 设置卡片宽度（跟随容器铺满） */
    void setCardWidth(int width);
    /** 封面下载完成后回填 */
    void setCover(const QPixmap& pix);

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QString _title;
    QString _subtitle;
    QString _description;
    QPixmap _cover;
    bool _hovered{false};
};

#endif // GENERICLISTCARD_H