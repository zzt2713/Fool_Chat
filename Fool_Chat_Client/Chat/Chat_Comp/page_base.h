#ifndef PAGE_BASE_H
#define PAGE_BASE_H
#include "ElaScrollPage.h"
#include <QVBoxLayout>
/******************************************************************************
*
* @file       page_base.h
* @brief      页面内容基类 Function
*
* @author     Fool
* @date       2026/03/03
* @history
*****************************************************************************/
class Page_Base:public ElaScrollPage
{
    Q_OBJECT
public:
    Q_INVOKABLE explicit Page_Base(QWidget* parent = nullptr);
    ~Page_Base() override;
protected:
    void createCustomWidget(QString desText);
    /**
     * 让页面内容透出主窗口壁纸
     *
     * addCentralWidget 内部创建的 ElaScrollArea 的 viewport 会用 palette 填色，
     * 在壁纸环境下表现为一大块实色底。关掉 viewport 的自动填充即可。
     * 需在 addCentralWidget 之后调用。
     */
    void makeContentTransparent();

};

#endif // PAGE_BASE_H
