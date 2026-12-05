#ifndef CHATVIEW_H
#define CHATVIEW_H
#include <QWidget>
#include <QVBoxLayout>
#include "ElaScrollArea.h"

class QLabel;

class ChatView:public QWidget
{
    Q_OBJECT
public:
    explicit ChatView(QWidget* parent = Q_NULLPTR);
    ~ChatView();
    void appendItem(QWidget* item);
    void prependItem(QWidget* item);
    void insertItem(QWidget* before,QWidget* item);
    void removeItem(QWidget* item);
    void removeAllItem();
    // 枚举当前气泡条目（Ctrl+滚轮缩放字体时遍历用）
    QList<QWidget*> items() const;
    // 视口是否停在底部（换更高内容前判断，避免打断正在翻历史的用户）
    bool isAtBottom() const;
    void scrollToBottom();
signals:
    // Ctrl+滚轮：true 放大 false 缩小
    void sigFontZoom(bool zoomIn);
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
    void paintEvent(QPaintEvent *event) override;
private slots:
    void onVScrollBarMoved(int min, int max);
private:
    void initStyleSheet();
    // 空态文字颜色按 token 重刷（主题切换后调用）
    void applyThemeStyle();
    // 没有消息条目时显示空态
    void updateEmptyVisible();
    QVBoxLayout *m_pVl;
    ElaScrollArea *m_pScrollArea;
    QLabel *_emptyLabel{nullptr};
    bool isAppended;
};
#endif // CHATVIEW_H
