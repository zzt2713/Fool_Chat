#include "genericlistpage.h"
#include "genericlistcard.h"
#include "../src/widgets/msgtip.h"
#include <ElaIcon.h>
#include <ElaPushButton.h>
#include <ElaScrollPageArea.h>
#include <ElaText.h>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QVBoxLayout>

namespace {
/** 按点号路径从 JSON 对象里取值，如 "owner.avatar_url" */
QJsonValue valueAtPath(const QJsonObject& root, const QString& path)
{
    if (path.isEmpty()) {
        return QJsonValue();
    }
    QJsonValue cur = root;
    for (const QString& seg : path.split(QLatin1Char('.'), Qt::SkipEmptyParts)) {
        if (!cur.isObject()) {
            return QJsonValue();
        }
        cur = cur.toObject().value(seg);
    }
    return cur;
}
} // namespace

GenericListPage::GenericListPage(const PageDataDesc& desc, QWidget* parent)
    : Page_Base(parent)
    , _desc(desc)
    , _nam(new QNetworkAccessManager(this))
{
    setWindowTitle(desc.title);

    QWidget* centralWidget = new QWidget(this);
    centralWidget->setWindowTitle(desc.title);

    _refreshBtn = new ElaPushButton("刷新", this);
    _refreshBtn->setElaIcon(ElaIconType::ArrowsRotate);
    _refreshBtn->setFixedWidth(110);

    ElaScrollPageArea* toolbarArea = new ElaScrollPageArea(this);
    auto* toolbar = new QHBoxLayout(toolbarArea);
    toolbar->addWidget(new ElaText(desc.title, 15, this));
    toolbar->addStretch();
    toolbar->addWidget(_refreshBtn);

    // 工具栏固定，不随卡片滚动
    auto* fixedBar = new QWidget(this);
    auto* fixedLayout = new QVBoxLayout(fixedBar);
    fixedLayout->setContentsMargins(0, 8, 0, 8);
    fixedLayout->setSpacing(8);
    auto* descText = new ElaText(
        QStringLiteral("数据来源：%1").arg(QUrl(desc.url).host()), 12, fixedBar);
    descText->setWordWrap(true);
    fixedLayout->addWidget(descText);
    fixedLayout->addWidget(toolbarArea);
    setCustomWidget(fixedBar);

    _cardHost = new QWidget(this);
    _cardLayout = new QVBoxLayout(_cardHost);
    _cardLayout->setContentsMargins(0, 0, 0, 0);
    _cardLayout->setSpacing(10);

    auto* centerVLayout = new QVBoxLayout(centralWidget);
    centerVLayout->setContentsMargins(0, 8, 0, 0);
    centerVLayout->addWidget(_cardHost);
    centerVLayout->addStretch();

    addCentralWidget(centralWidget, true, false, 0);

    connect(_refreshBtn, &ElaPushButton::clicked, this, [this]() { refresh(); });

    refresh();
}

GenericListPage::~GenericListPage() = default;

void GenericListPage::resizeEvent(QResizeEvent* event)
{
    Page_Base::resizeEvent(event);
    relayoutCards();
}

void GenericListPage::relayoutCards()
{
    if (_cardLayout == nullptr || _cardHost == nullptr) {
        return;
    }
    const int width = _cardHost->width();
    for (GenericListCard* card : _cards) {
        card->setCardWidth(width);
    }
}

QString GenericListPage::mapField(const QJsonObject& item, const QString& path)
{
    const QJsonValue v = valueAtPath(item, path);
    if (v.isString()) {
        return v.toString();
    }
    if (v.isDouble()) {
        // 整数型字段去掉小数尾巴
        const double d = v.toDouble();
        return qFuzzyCompare(d, qRound(d)) ? QString::number(qRound(d))
                                           : QString::number(d);
    }
    if (v.isBool()) {
        return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    }
    return QString();
}

QJsonArray GenericListPage::extractList(const QJsonObject& root) const
{
    if (_desc.listPath.isEmpty()) {
        // 没有指定路径时，若响应本身带 data 数组就用它，否则按空处理
        const QJsonValue data = root.value(QLatin1String("data"));
        return data.isArray() ? data.toArray() : QJsonArray();
    }
    const QJsonValue v = valueAtPath(root, _desc.listPath);
    return v.isArray() ? v.toArray() : QJsonArray();
}

void GenericListPage::refresh()
{
    _refreshBtn->setEnabled(false);

    QNetworkRequest req{QUrl(_desc.url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FoolChat"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(12000);

    QNetworkReply* reply = _nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        _refreshBtn->setEnabled(true);

        if (reply->error() != QNetworkReply::NoError) {
            ADDMSG(ElaMessageBarType::Top,
                   QStringLiteral("加载失败：%1").arg(reply->errorString()), this, 0, 3500);
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            ADDMSG(ElaMessageBarType::Top, "响应格式异常", this, 0, 3000);
            return;
        }

        const QJsonArray items = extractList(doc.object());
        if (items.isEmpty()) {
            ADDMSG(ElaMessageBarType::Top, "未获取到数据，请检查 listPath 配置", this, 0, 3500);
        }
        rebuildCards(items);
    });
}

void GenericListPage::rebuildCards(const QJsonArray& items)
{
    // 清空旧卡片
    while (QLayoutItem* item = _cardLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
    _cards.clear();

    if (items.isEmpty()) {
        _cardLayout->addWidget(new ElaText("暂无数据", 13, _cardHost));
        return;
    }

    const QString titleField = _desc.fields.value(QLatin1String("title")).toString();
    const QString subField = _desc.fields.value(QLatin1String("subtitle")).toString();
    const QString descField = _desc.fields.value(QLatin1String("description")).toString();
    const QString coverField = _desc.fields.value(QLatin1String("cover")).toString();
    const QString linkField = _desc.fields.value(QLatin1String("link")).toString();

    for (const QJsonValue& v : items) {
        if (!v.isObject()) {
            continue;
        }
        const QJsonObject obj = v.toObject();

        const QString title = mapField(obj, titleField);
        if (title.isEmpty()) {
            continue;   // 没有标题的条目直接跳过
        }
        auto* card = new GenericListCard(title,
                                         mapField(obj, subField),
                                         mapField(obj, descField),
                                         _cardHost);

        const QString link = mapField(obj, linkField);
        if (!link.isEmpty()) {
            connect(card, &GenericListCard::clicked, this, [link]() {
                QDesktopServices::openUrl(QUrl(link));
            });
        }

        _cards.append(card);
        _cardLayout->addWidget(card);
    }

    relayoutCards();
}