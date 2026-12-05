#ifndef BUBBLEFRAME_H
#define BUBBLEFRAME_H
#include <QFrame>
#include <QHBoxLayout>
#include <QPointer>
#include <QPixmap>
#include "../../src/core/global.h"
#include "../../src/core/bubblestyle.h"

/**
 * 气泡外框
 *
 * 视觉样式全部来自 BubbleStyleMgr 当前生效的气泡样式插件：
 * 背景色/渐变/背景图、圆角（含四角独立）、描边、阴影、内边距。
 * 没装任何气泡样式插件时回落到内置默认（与改造前一致）。
 */
class BubbleFrame : public QFrame
{
    Q_OBJECT
public:
    BubbleFrame(ChatRole role, QWidget* parent = nullptr);
    void setMargin(int margin);
    void setWidget(QWidget *w);

protected:
    void paintEvent(QPaintEvent *e) override;
    // 当前生效的一侧样式（子类据此设置字号/文字色）。
    // 返回副本而非引用：样式插件重载会替换 BubbleStyleMgr 内部的列表，
    // 持有引用会在重载后悬空。
    BubbleSideStyle sideStyle() const;

private:
    // 按样式重设内容边距
    void applyPadding();
    // 背景图按插件目录解析并缓存
    QPixmap backgroundImage() const;

    QHBoxLayout *m_pHLayout;
    ChatRole m_role;
    int      m_margin;
    QPointer<QWidget> m_content;   // 内容控件（用于同步字号）
    quint32 m_randomSeed{0};       // 随机配色种子：构造时定死，保证重绘不变色
    mutable QPixmap m_bgCache;     // 背景图缓存
    mutable QString m_bgCacheKey;  // 缓存对应的路径+样式 id
};

#endif // BUBBLEFRAME_H
