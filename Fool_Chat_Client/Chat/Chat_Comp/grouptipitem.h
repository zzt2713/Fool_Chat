#ifndef GROUPTIPITEM_H
#define GROUPTIPITEM_H

#include <QWidget>
#include "listitembase.h"

namespace Ui {
class GroupTipItem;
}

class GroupTipItem : public ListItemBase
{
    Q_OBJECT

public:
    explicit GroupTipItem(QWidget *parent = nullptr);
    ~GroupTipItem();
    QSize sizeHint() const override;
    void SetGroupTip(QString str);
    // 右侧数量（好友数/群数），传空则隐藏
    void SetCount(const QString& count);
    // 展开/收起箭头：true 朝下（展开），false 朝右（收起）
    void SetExpanded(bool expanded);
    // 分组条是否可点击折叠（不可点的不显示箭头）
    void SetCollapsible(bool collapsible);

signals:
    void sigClicked();

protected:
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void refreshStyle();

    Ui::GroupTipItem *ui;
    QString _tip;
    bool _expanded{true};
    bool _collapsible{false};
};

#endif // GROUPTIPITEM_H
