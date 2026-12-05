#ifndef LISTITEMDELEGATE_H
#define LISTITEMDELEGATE_H

#include <QStyledItemDelegate>

/**
 * 列表条目背景绘制（聊天/通讯录/搜索结果共用）
 *
 * 只画背景：选中 = 主色淡底 + 主色描边，悬停 = 文字色淡底。
 * 条目内容仍是 setItemWidget 挂的自定义控件，本类不参与内容绘制。
 * 颜色全部走 UiTokens，主题切换后自动跟随。
 */
class ListItemDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    explicit ListItemDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    // 圆角半径（逻辑像素）
    void setRadius(int radius);

private:
    int _radius{6};
};

#endif // LISTITEMDELEGATE_H
