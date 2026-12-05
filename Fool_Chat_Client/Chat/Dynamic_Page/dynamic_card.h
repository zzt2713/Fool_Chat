#ifndef DYNAMIC_CARD_H
#define DYNAMIC_CARD_H
/******************************************************************************
*
* @file       dynamic_card.h
* @brief      动态条目 - 单列时间线中的一条动态（头像 + 昵称/时间 + 正文 + 互动栏）
*
******************************************************************************/
#include <QWidget>
#include <QList>
#include <QPixmap>
#include <QDateTime>
#include <QResizeEvent>
#include "../Chat_Comp/listitembase.h"
#include "clickedlabel.h"
#include "ElaPersonPicture.h"
class ElaText;

// 动态数据结构，存储一条动态的所有信息
struct DynamicItem {
    int dynamicId = 0;             // 动态ID
    int uid = 0;                   // 发布者UID
    QString userName = "我";       // 发布者用户名
    QString nick;                  // 发布者昵称
    QString icon;                  // 发布者头像
    QString avatarPath;            // 头像路径（为空时使用默认头像）
    QString content;               // 动态文本内容
    QList<QPixmap> images;         // 附带的图片列表
    QDateTime publishTime;         // 发布时间
    int likeCount = 0;             // 点赞数
    bool likedByMe = false;        // 当前客户端是否已点赞
};

class DynamicCard : public ListItemBase
{
    Q_OBJECT

public:
    explicit DynamicCard(QWidget *parent = nullptr);
    ~DynamicCard();

    // 设置动态数据并刷新界面显示
    void SetInfo(const DynamicItem& item);
    // 获取当前卡片存储的动态数据
    DynamicItem GetInfo() const;
    // 条目高度由布局按当前宽度算出（正文不截断，最多展示 12 行）
    QSize sizeHint() const override;
    // 按给定宽度计算本条目的实际高度（供单列布局使用）
    int heightForWidth(int w) const override;
    bool hasHeightForWidth() const override { return true; }

protected:
    void resizeEvent(QResizeEvent *event) override;
    // 按下/抬起时维护 state 属性，驱动 QSS 的按下反馈
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    // 构建条目 UI 布局
    void buildUI();
    // 按当前宽度刷新依赖尺寸的文字（正文最多 12 行）
    void refreshTexts();
    // 按给定条目宽度刷新文字与正文高度（refreshTexts 与 heightForWidth 共用）
    void refreshTextsForWidth(int cardW);
    // 刷新点赞按钮显示
    void refreshLike();
    // 按 token 重刷底/分割线/文字色（主题切换后调用）
    void refreshStyle();
    // 将时间转换为"刚刚/x分钟前/x小时前"等友好格式
    QString timeAgo(const QDateTime& time) const;
    // 创建图片网格容器（图片链路打通后启用）
    QWidget* createImageGrid(const QList<QPixmap>& images);

    DynamicItem _data;             // 当前卡片的动态数据
    int _fittedW = -1;             // 高度已适配过的宽度
    QString _fittedText;           // 高度已适配过的正文（防 resize↔refresh 重复拉高成死循环）

    ElaPersonPicture* _avatarWidget = nullptr;
    ElaText* _nameLabel = nullptr;       // 昵称
    ElaText* _timeLabel = nullptr;       // 发布时间
    ElaText* _contentLabel = nullptr;    // 正文
    ElaText* _commentLabel = nullptr;    // 评论入口
    QWidget* _imageGridWidget = nullptr; // 图片网格容器
    ClickedLabel* _likeLabel = nullptr;  // 点赞
    QWidget* _divider = nullptr;         // 条目底部分割线
};

#endif // DYNAMIC_CARD_H
