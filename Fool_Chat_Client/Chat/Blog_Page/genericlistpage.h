#ifndef GENERICLISTPAGE_H
#define GENERICLISTPAGE_H

#include "../Chat_Comp/page_base.h"
#include "../src/core/pagedataplugin.h"
#include <QJsonObject>
#include <QVector>

class ElaPushButton;
class GenericListCard;
class QNetworkAccessManager;
class QVBoxLayout;
class QWidget;

/**
 * 通用列表页
 *
 * 由 page-data 插件驱动：插件给出数据源地址与字段映射，
 * 本页负责拉取 JSON、按映射渲染卡片、点击打开链接。
 * 插件不参与渲染，因此不会执行任何插件代码。
 */
class GenericListPage : public Page_Base
{
    Q_OBJECT
public:
    explicit GenericListPage(const PageDataDesc& desc, QWidget* parent = nullptr);
    ~GenericListPage() override;

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    /** 拉取数据源 */
    void refresh();
    /** 按响应数据重建卡片 */
    void rebuildCards(const QJsonArray& items);
    /** 按 listPath 从响应根对象里取出列表数组 */
    QJsonArray extractList(const QJsonObject& root) const;
    /** 按字段映射取字符串，支持点号路径 */
    static QString mapField(const QJsonObject& item, const QString& path);
    /** 卡片宽度跟随容器 */
    void relayoutCards();

    PageDataDesc _desc;
    QNetworkAccessManager* _nam{nullptr};
    QVBoxLayout* _cardLayout{nullptr};
    QWidget* _cardHost{nullptr};
    ElaPushButton* _refreshBtn{nullptr};
    QVector<GenericListCard*> _cards;
};

#endif // GENERICLISTPAGE_H