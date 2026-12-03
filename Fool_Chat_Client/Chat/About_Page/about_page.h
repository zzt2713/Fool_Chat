#ifndef ABOUT_PAGE_H
#define ABOUT_PAGE_H

#include "../Chat_Comp/page_base.h"

class ElaPushButton;
class ElaText;
class VersionChecker;
class QVBoxLayout;

/**
 * 关于页面（独立页，非弹窗）
 *
 * 展示版本信息、检查更新、开源许可清单与项目链接。
 * 更新检测只在用户点击时发起，不做后台轮询。
 */
class AboutPage : public Page_Base
{
    Q_OBJECT
public:
    explicit AboutPage(QWidget *parent = nullptr);
    ~AboutPage() override;

private:
    /** 构建版本信息区（Logo、名称、当前版本） */
    QWidget* buildVersionBlock();
    /** 构建检查更新区 */
    QWidget* buildUpdateBlock();
    /** 构建开源许可清单 */
    QWidget* buildLicenseBlock();
    /** 构建底部链接行 */
    QWidget* buildLinkBlock();

    void onCheckUpdateClicked();

    ElaText *_updateStatus{nullptr};
    ElaPushButton *_checkBtn{nullptr};
    ElaPushButton *_downloadBtn{nullptr};
    VersionChecker *_checker{nullptr};
};

#endif // ABOUT_PAGE_H
