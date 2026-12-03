#include "about_page.h"
#include "../src/core/versionchecker.h"
#include "../src/widgets/msgtip.h"
#include <ElaIcon.h>
#include <ElaPersonPicture.h>
#include <ElaPushButton.h>
#include <ElaScrollPageArea.h>
#include <ElaText.h>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QUrl>
#include <QVBoxLayout>

namespace {
const char* kProjectUrl = "https://github.com/zzt2713/Fool_Chat";
const char* kIssueUrl = "https://github.com/zzt2713/Fool_Chat/issues";

/** 第三方库许可清单，新增依赖时在此登记 */
struct LicenseEntry
{
    const char* name;
    const char* version;
    const char* license;
    const char* url;
};

const LicenseEntry kLicenses[] = {
    {"Qt", "6.8.3", "LGPL v3", "https://www.qt.io/licensing"},
    {"ElaWidgetTools", "-", "MIT", "https://github.com/Liniyous/ElaWidgetTools"},
    {"libdatachannel", "0.24.6", "MPL 2.0", "https://github.com/paullouisageneau/libdatachannel"},
    {"FFmpeg", "6.x", "LGPL v2.1", "https://ffmpeg.org/legal.html"},
    {"Opus", "1.4", "BSD 3-Clause", "https://opus-codec.org/license/"},
    {"Lua", "5.5", "MIT", "https://www.lua.org/license.html"},
};
} // namespace

AboutPage::AboutPage(QWidget *parent)
    : Page_Base(parent)
{
    setWindowTitle("关于");
    createCustomWidget("版本信息、更新检查与开源许可\n");

    QWidget *centralWidget = new QWidget(this);
    centralWidget->setWindowTitle("关于 Fool Chat");

    QVBoxLayout *layout = new QVBoxLayout(centralWidget);
    layout->setContentsMargins(0, 12, 0, 0);
    layout->setSpacing(12);
    layout->addWidget(buildVersionBlock());
    layout->addWidget(buildUpdateBlock());
    layout->addWidget(buildLicenseBlock());
    layout->addWidget(buildLinkBlock());
    layout->addStretch();

    addCentralWidget(centralWidget, true, false, 0);

    _checker = new VersionChecker(this);
    connect(_checker, &VersionChecker::sigChecked, this,
            [this](bool hasUpdate, const QString& latest, const QString& url, const QString&) {
                _checkBtn->setEnabled(true);
                if (hasUpdate) {
                    _updateStatus->setText(
                        QStringLiteral("发现新版本 %1（当前 %2）")
                            .arg(latest, VersionChecker::currentVersion()));
                    _downloadBtn->setVisible(true);
                    _downloadBtn->setProperty("releaseUrl", url);
                    ADDMSG(ElaMessageBarType::Top,
                           QStringLiteral("发现新版本 %1").arg(latest), this, 2, 3000);
                } else {
                    _updateStatus->setText(
                        QStringLiteral("已是最新版本（%1）").arg(VersionChecker::currentVersion()));
                    _downloadBtn->setVisible(false);
                    ADDMSG(ElaMessageBarType::Top, "已是最新版本", this, 1, 2000);
                }
            });
    connect(_checker, &VersionChecker::sigFailed, this, [this](const QString& reason) {
        _checkBtn->setEnabled(true);
        _updateStatus->setText(QStringLiteral("检查失败：%1").arg(reason));
        ADDMSG(ElaMessageBarType::Top, QStringLiteral("检查更新失败：%1").arg(reason),
               this, 0, 3000);
    });
}

AboutPage::~AboutPage() = default;

QWidget* AboutPage::buildVersionBlock()
{
    ElaScrollPageArea *area = new ElaScrollPageArea(this);
    // 三行文字在 75px 固定高度下会挤在一起，解除固定让内容撑开
    area->setFixedHeight(QWIDGETSIZE_MAX);

    QHBoxLayout *row = new QHBoxLayout(area);
    row->setSpacing(16);

    // 左侧文字信息
    QVBoxLayout *col = new QVBoxLayout();
    col->setSpacing(6);
    ElaText *title = new ElaText("Fool Chat", 22, area);
    ElaText *version = new ElaText(
        QStringLiteral("版本 %1").arg(VersionChecker::currentVersion()), 14, area);
    ElaText *desc = new ElaText("基于 Qt 6 的跨平台分布式即时通讯客户端", 13, area);
    col->addWidget(title);
    col->addWidget(version);
    col->addWidget(desc);
    row->addLayout(col, 1);

    // 右侧应用图标
    ElaPersonPicture *logo = new ElaPersonPicture(area);
    logo->setPictureSize(72);
    logo->setPicture(QPixmap(QStringLiteral(":/logo/logo.png")));
    row->addWidget(logo, 0, Qt::AlignVCenter);

    return area;
}

QWidget* AboutPage::buildUpdateBlock()
{
    ElaScrollPageArea *area = new ElaScrollPageArea(this);
    QHBoxLayout *row = new QHBoxLayout(area);

    QVBoxLayout *infoCol = new QVBoxLayout();
    ElaText *title = new ElaText("版本更新", 15, area);
    _updateStatus = new ElaText("尚未检查", 13, area);
    infoCol->addWidget(title);
    infoCol->addWidget(_updateStatus);

    row->addLayout(infoCol, 1);

    _downloadBtn = new ElaPushButton("下载更新", area);
    _downloadBtn->setElaIcon(ElaIconType::CloudArrowDown);
    _downloadBtn->setFixedWidth(140);
    _downloadBtn->setVisible(false);
    connect(_downloadBtn, &ElaPushButton::clicked, this, [this]() {
        const QString url = _downloadBtn->property("releaseUrl").toString();
        if (!url.isEmpty()) {
            QDesktopServices::openUrl(QUrl(url));
        }
    });
    row->addWidget(_downloadBtn);

    _checkBtn = new ElaPushButton("检查更新", area);
    _checkBtn->setElaIcon(ElaIconType::ArrowsRotate);
    _checkBtn->setFixedWidth(140);
    connect(_checkBtn, &ElaPushButton::clicked, this, [this]() { onCheckUpdateClicked(); });
    row->addWidget(_checkBtn);

    return area;
}

QWidget* AboutPage::buildLicenseBlock()
{
    ElaScrollPageArea *area = new ElaScrollPageArea(this);
    // ElaScrollPageArea 构造时固定 75px 高，许可条目多时需要解除固定
    area->setFixedHeight(QWIDGETSIZE_MAX);
    QVBoxLayout *col = new QVBoxLayout(area);
    col->setSpacing(6);

    col->addWidget(new ElaText("开源许可", 15, area));

    for (const LicenseEntry& entry : kLicenses) {
        QHBoxLayout *row = new QHBoxLayout();
        ElaText *name = new ElaText(
            QStringLiteral("%1  %2").arg(QString::fromUtf8(entry.name),
                                          QString::fromUtf8(entry.version)), 13, area);
        name->setFixedWidth(240);
        ElaText *license = new ElaText(QString::fromUtf8(entry.license), 13, area);

        ElaPushButton *linkBtn = new ElaPushButton("查看", area);
        linkBtn->setFixedWidth(70);
        const QString url = QString::fromUtf8(entry.url);
        connect(linkBtn, &ElaPushButton::clicked, this, [url]() {
            QDesktopServices::openUrl(QUrl(url));
        });

        row->addWidget(name);
        row->addWidget(license, 1);
        row->addWidget(linkBtn);
        col->addLayout(row);
    }
    return area;
}

QWidget* AboutPage::buildLinkBlock()
{
    ElaScrollPageArea *area = new ElaScrollPageArea(this);
    QHBoxLayout *row = new QHBoxLayout(area);

    ElaPushButton *homeBtn = new ElaPushButton("项目主页", area);
    homeBtn->setElaIcon(ElaIconType::CodeBranch);
    homeBtn->setFixedWidth(140);
    connect(homeBtn, &ElaPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl(QString::fromUtf8(kProjectUrl)));
    });

    ElaPushButton *issueBtn = new ElaPushButton("问题反馈", area);
    issueBtn->setElaIcon(ElaIconType::CircleExclamation);
    issueBtn->setFixedWidth(140);
    connect(issueBtn, &ElaPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl(QString::fromUtf8(kIssueUrl)));
    });

    row->addWidget(homeBtn);
    row->addSpacing(8);
    row->addWidget(issueBtn);
    row->addStretch();
    return area;
}

void AboutPage::onCheckUpdateClicked()
{
    _checkBtn->setEnabled(false);
    _updateStatus->setText("正在检查...");
    _checker->checkLatest();
}
