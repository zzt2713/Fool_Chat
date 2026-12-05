#include "listitemdelegate.h"

#include "uitokens.h"

#include <ElaTheme.h>
#include <QPainter>
#include <QPainterPath>

ListItemDelegate::ListItemDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

void ListItemDelegate::setRadius(int radius)
{
    _radius = radius;
}

void ListItemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                             const QModelIndex& index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    Q_UNUSED(index);
    const QRectF r = QRectF(option.rect).adjusted(1, 1, -1, -1);
    QPainterPath path;
    path.addRoundedRect(r, _radius, _radius);

    const bool selected = (option.state & QStyle::State_Selected) != 0;
    const bool hovered = (option.state & QStyle::State_MouseOver) != 0;
    const bool dark = eTheme->getThemeMode() == ElaThemeType::Dark;

    if (selected) {
        // 选中：主色淡底 + 主色描边，一眼能看出当前项
        QColor fill = UITokens->primary();
        fill.setAlpha(46);
        painter->fillPath(path, fill);
        QColor pen = UITokens->primary();
        pen.setAlpha(150);
        painter->setPen(QPen(pen, 1));
        painter->drawPath(path);
    }
    else if (hovered) {
        QColor fill = UITokens->text();
        fill.setAlpha(dark ? 26 : 20);
        painter->fillPath(path, fill);
    }
    // 常态不画任何底色：列表栏本身透明，条目直接透出壁纸/主题底

    painter->restore();
    // 内容由 setItemWidget 的自定义控件自行绘制，这里不再调用基类 paint
}
