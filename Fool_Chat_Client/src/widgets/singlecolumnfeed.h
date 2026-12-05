#ifndef SINGLECOLUMNFEED_H
#define SINGLECOLUMNFEED_H

#include "ElaScrollArea.h"
#include <QList>
#include <QResizeEvent>

class QVBoxLayout;

/**
 * @brief 单列居中时间线容器
 *
 * 条目单列自上而下排列，整列水平居中且限制最大宽度（桌面端宽屏下正文
 * 行宽不会拉得过长）。条目高度按各自宽度用 heightForWidth 计算。
 * 另提供一个"空态占位"（setEmptyWidget），无条目时居中显示。
 */
class SingleColumnFeed : public ElaScrollArea
{
    Q_OBJECT
public:
    explicit SingleColumnFeed(QWidget *parent = nullptr);

    // 清空所有条目（空态占位保留，清空后若无内容会自动重新显示）
    void clear();
    // 加入条目，容器接管宽度
    void addWidget(QWidget *widget);
    // 移除并销毁单个条目
    void removeWidget(QWidget *widget);
    // 批量插入后统一重排（首帧视口宽度未生效时避免条目挤成一团）
    void refreshLayout();
    // 设置空态占位（无条目时自动居中显示）
    void setEmptyWidget(QWidget *widget);
    // 设置表头（封面区等固定内容）：不参与 clear()，始终排在所有条目之上
    void setHeaderWidget(QWidget* widget);

signals:
    // 点击条目（子控件未消费的鼠标释放事件会传播到条目上）
    void itemClicked(QWidget *widget);

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // 依据视口宽度重算列宽并重排全部条目
    void reflow();
    void updateEmptyVisible();

    QWidget *_container = nullptr;   // 滚动视口内容根
    QWidget *_emptyHolder = nullptr; // 空态占位容器
    QWidget *_columnHost = nullptr;  // 单列宿主
    QVBoxLayout *_columnLayout = nullptr;
    QWidget *_emptyWidget = nullptr; // 外部传入的空态控件
    QWidget *_headerWidget = nullptr;// 表头（封面区），不随条目清空

    QList<QWidget *> _items;         // 条目（保持插入顺序）
    int _columnWidth = 0;
};

#endif // SINGLECOLUMNFEED_H
