#ifndef TOOLUICARD_H
#define TOOLUICARD_H

#include <QJsonArray>
#include <QJsonObject>
#include <QVector>
#include <QWidget>
#include <functional>

class QLabel;
class QVBoxLayout;

/**
 * AI 工具回执卡
 *
 * 工具在返回体里带 "ui":{"kind":...,"data":{...}} 时，聊天区不再显示文字气泡，
 * 而是按 kind 渲染成一块小界面（时钟 / 通讯录 / 通知），把数据交给控件表达。
 * 未知 kind 退回通用回执（标题 + 说明）。
 *
 * 卡片自带底色与描边，直接作为 ChatItemBase 的内容控件使用，不套 BubbleFrame，
 * 否则会出现双层背景。
 */
class ToolUiCard : public QWidget
{
    Q_OBJECT
    // 供 ChatItemBase 通过 metaObject 探测并跟随 Ctrl+滚轮缩放
    Q_PROPERTY(qreal fontScale READ fontScale WRITE setFontScale)

public:
    /**
     * 按回执数组构造卡片
     * 一次调用只渲染最后一个 ui：多个回执往往来自同一次调用的不同视角
     */
    static ToolUiCard* create(const QJsonArray& uis, QWidget* parent = nullptr);

    qreal fontScale() const { return _fontScale; }
    // 由 ChatItemBase 通过 invokeMethod 调用（Ctrl+滚轮缩放）
    Q_INVOKABLE void setFontScale(qreal scale);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    explicit ToolUiCard(QWidget* parent);

    void buildFrom(const QJsonArray& uis);
    QWidget* buildClock(const QJsonObject& data);
    QWidget* buildContacts(const QJsonObject& data);
    QWidget* buildNotices(const QJsonObject& data);
    QWidget* buildReceipt(const QJsonObject& data);

    QWidget* buildHeader(const QString& title, const QString& tool, const QString& status);
    // 带主题色的文字标签，role 决定颜色：title/secondary/muted/mono/primary/success/danger
    QLabel* makeLabel(const QString& text, const QString& role, int pixelSize, bool bold = false);
    QWidget* makeChip(const QString& text, bool mono = false);
    // chip 的底色/描边样式（主题切换时重算）
    QString chipStyle() const;

    // 主题切换后重刷全部标签与背景
    void applyTheme();

    QVBoxLayout* _root{nullptr};
    QVector<QLabel*> _labels;      // 参与主题刷色的文字标签
    QVector<QLabel*> _chips;       // 参与主题刷色的胶囊（独立底色，与标签分开刷）
    QVector<QPair<QLabel*, int>> _fontBases; // 标签与基准字号（缩放用）
    // 主题切换时要重算的自绘样式（头像描边环、未读点等，各自规则不同）
    QVector<std::function<void()>> _themeRefreshers;
    qreal _fontScale{1.0};
};

#endif // TOOLUICARD_H
