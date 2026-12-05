#ifndef APPLYFRIENDLIST_H
#define APPLYFRIENDLIST_H

#include <QListWidget>

class ApplyFriendList: public QListWidget
{
    Q_OBJECT
public:
    ApplyFriendList(QWidget *parent = nullptr);
    // 新增条目的 sizeHint 是按插入前的旧宽度算的，插入后调用一次校正
    void syncItemWidths();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:

signals:
    void sig_show_search(bool);
};

#endif // APPLYFRIENDLIST_H
