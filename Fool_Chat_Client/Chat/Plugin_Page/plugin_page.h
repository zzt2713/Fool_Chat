#ifndef PLUGIN_PAGE_H
#define PLUGIN_PAGE_H

#include "../Chat_Comp/page_base.h"
#include "../src/core/plugin_api.h"

class ElaPushButton;
class ElaFlowLayout;
class ElaPopularCard;
class ElaToggleSwitch;
class ElaDropDownButton;
class ElaLineEdit;

/**
 * 插件中心页面
 *
 * 展示 plugins/ 目录下扫描到的插件卡片，支持启用/禁用与刷新。
 * 主题类插件启用后立即应用配色；脚本类插件启用后注册到 AI 工具表。
 */
class PluginPage : public Page_Base
{
    Q_OBJECT
public:
    explicit PluginPage(QWidget *parent = nullptr);
    ~PluginPage() override;

private:
    /** 清空并重建插件卡片列表 */
    void rebuildCards();
    /** 按容器宽度重排卡片列数，实现响应式铺满 */
    void relayoutCards();
    /** 切换插件启用状态：页面类插件会先弹确认框 */
    void togglePlugin(ElaPopularCard* card, const QString& id);
    /** 真正执行启停并处理各类型副作用（确认框通过后调用） */
    void applyPluginToggle(ElaPopularCard* card, const QString& id,
                           const PluginManifest& manifest);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    /** 刷新按钮：重新扫描目录 */
    void rescan();
    /** 从 ui_settings.ini 读取开发者模式开关 */
    static bool loadDevMode();
    /** 写回开发者模式开关 */
    static void saveDevMode(bool on);
    /** 按开发者模式显隐「导入插件」「打开插件目录」 */
    void applyDevMode(bool on);
    /** 当前筛选条件是否命中该插件（类型 + 搜索词） */
    bool matchFilter(const PluginManifest& m) const;

    ElaFlowLayout *_cardLayout;
    QWidget *_cardHost{nullptr};
    QList<QWidget*> _cards;   // 便于按窗口宽度重排
    ElaPushButton *_refreshBtn;
    QWidget *_devActions{nullptr};   // 开发者模式下才显示的两个按钮的容器
    ElaDropDownButton *_typeFilter{nullptr};  // 类型筛选
    ElaLineEdit *_searchEdit{nullptr};        // 搜索插件名
    QString _filterType;                      // 空 = 全部
};

#endif // PLUGIN_PAGE_H
