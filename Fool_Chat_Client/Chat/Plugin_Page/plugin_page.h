#ifndef PLUGIN_PAGE_H
#define PLUGIN_PAGE_H

#include "../Chat_Comp/page_base.h"

class ElaPushButton;
class QVBoxLayout;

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
    /** 刷新按钮：重新扫描目录 */
    void rescan();

    QVBoxLayout *_cardLayout;
    ElaPushButton *_refreshBtn;
};

#endif // PLUGIN_PAGE_H
