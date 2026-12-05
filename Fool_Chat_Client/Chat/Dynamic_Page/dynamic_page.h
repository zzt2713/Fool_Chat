#ifndef DYNAMIC_PAGE_H
#define DYNAMIC_PAGE_H
/******************************************************************************
*
* @file       dynamic_page.h
* @brief      动态页面 - 展示动态时间线，支持发布新动态和查看详情
*
******************************************************************************/
#include <QWidget>
#include <QList>
#include "newstar.h"
#include "dynamic_card.h"
#include "../Chat_Comp/page_base.h"

class QShowEvent;

class MomentCover;

namespace Ui {
class Dynamic_Page;
}

class Dynamic_Page : public Page_Base
{
    Q_OBJECT

public:
    Q_INVOKABLE explicit Dynamic_Page(QWidget *parent = nullptr);
    ~Dynamic_Page();

protected:
    void showEvent(QShowEvent *event) override;

private:
    Ui::Dynamic_Page *ui;
    MomentCover* _cover{nullptr};      // 顶部封面区
    QList<DynamicItem> _dynamicList;  // 动态数据列表
    bool _refreshPending{false};      // 点了刷新按钮等回包（收到列表才提示成功）

    // 向时间线追加一条动态条目
    void addDynamicCard(const DynamicItem& item);
    // 从服务器加载动态列表
    void loadDynamicList();
    // 打开发布动态弹框
    void openPublishDialog();
    // 页面底/标题条底色按 token 重刷（主题切换后调用）
    void applyThemeStyle();
};

#endif // DYNAMIC_PAGE_H
