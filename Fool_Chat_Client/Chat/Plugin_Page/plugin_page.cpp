#include "plugin_page.h"
#include "../src/core/pluginmgr.h"
#include "../src/core/themeprovider.h"
#include "../src/widgets/msgtip.h"
#include <ElaIcon.h>
#include <ElaPushButton.h>
#include <ElaScrollPageArea.h>
#include <ElaText.h>
#include <ElaTheme.h>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

namespace {
/** 递归复制目录，目标已存在时跳过，返回是否整体成功 */
bool copyDirRecursively(const QString& src, const QString& dst)
{
    QDir srcDir(src);
    if (!QDir().mkpath(dst)) {
        return false;
    }
    const QFileInfoList entries = srcDir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& fi : entries) {
        const QString target = dst + QLatin1Char('/') + fi.fileName();
        if (fi.isDir()) {
            if (!copyDirRecursively(fi.absoluteFilePath(), target)) {
                return false;
            }
        } else {
            QFile::remove(target);
            if (!QFile::copy(fi.absoluteFilePath(), target)) {
                return false;
            }
        }
    }
    return true;
}
} // namespace

PluginPage::PluginPage(QWidget *parent)
    : Page_Base(parent)
{
    setWindowTitle("插件中心");
    createCustomWidget("管理已安装的主题与脚本插件\n");

    QWidget *centralWidget = new QWidget(this);
    centralWidget->setWindowTitle("插件中心");

    _refreshBtn = new ElaPushButton("重新扫描", this);
    _refreshBtn->setElaIcon(ElaIconType::ArrowsRotate);
    _refreshBtn->setFixedWidth(140);

    ElaPushButton *openDirBtn = new ElaPushButton("打开插件目录", this);
    openDirBtn->setElaIcon(ElaIconType::FolderOpen);
    openDirBtn->setFixedWidth(170);

    ElaPushButton *importBtn = new ElaPushButton("导入插件", this);
    importBtn->setElaIcon(ElaIconType::FileImport);
    importBtn->setFixedWidth(140);

    ElaPushButton *downloadBtn = new ElaPushButton("下载插件", this);
    downloadBtn->setElaIcon(ElaIconType::CloudArrowDown);
    downloadBtn->setFixedWidth(140);

    ElaScrollPageArea *toolbarArea = new ElaScrollPageArea(this);
    QHBoxLayout *toolbarLayout = new QHBoxLayout(toolbarArea);
    toolbarLayout->addWidget(new ElaText("已安装插件", 15, this));
    toolbarLayout->addStretch();
    toolbarLayout->addWidget(downloadBtn);
    toolbarLayout->addSpacing(5);
    toolbarLayout->addWidget(openDirBtn);
    toolbarLayout->addSpacing(5);
    toolbarLayout->addWidget(importBtn);
    toolbarLayout->addSpacing(5);
    toolbarLayout->addWidget(_refreshBtn);

    QWidget *cardHost = new QWidget(this);
    _cardLayout = new QVBoxLayout(cardHost);
    _cardLayout->setContentsMargins(0, 0, 0, 0);
    _cardLayout->setSpacing(10);

    QVBoxLayout *centerVLayout = new QVBoxLayout(centralWidget);
    // 顶部留白，避免标题紧贴滚动区上沿
    centerVLayout->setContentsMargins(0, 12, 0, 0);
    centerVLayout->addWidget(toolbarArea);
    centerVLayout->addWidget(cardHost);
    centerVLayout->addStretch();

    addCentralWidget(centralWidget, true, false, 0);

    connect(_refreshBtn, &ElaPushButton::clicked, this, [this]() { rescan(); });

    // 在线插件市场：接口预留，服务端就绪后在此发起 HTTP 请求拉取插件列表
    connect(downloadBtn, &ElaPushButton::clicked, this, [this]() {
        // TODO: 请求插件市场列表 → 展示可选插件 → 下载安装到 plugins/
        ADDMSG(ElaMessageBarType::Top, "在线插件市场尚未开放，敬请期待", this, 2, 3000);
    });

    // 打开插件根目录，便于开发者手工放置插件
    connect(openDirBtn, &ElaPushButton::clicked, this, [this]() {
        const QString root = PluginMgr::pluginRoot();
        QDir().mkpath(root);
        QDesktopServices::openUrl(QUrl::fromLocalFile(root));
    });

    // 导入插件：选一个插件目录，复制到 plugins/ 下再重新扫描
    connect(importBtn, &ElaPushButton::clicked, this, [this]() {
        const QString srcDir = QFileDialog::getExistingDirectory(
            this, "选择插件目录（目录内需含 manifest.json）");
        if (srcDir.isEmpty()) {
            return;
        }
        // 先校验源目录是不是合法插件，避免把无关目录拷进来
        PluginManifest probe;
        QString err;
        if (!PluginMgr::readManifest(srcDir, probe, err)) {
            ADDMSG(ElaMessageBarType::Top, QStringLiteral("不是有效的插件：%1").arg(err),
                   this, 0, 4000);
            return;
        }
        const QString destRoot = PluginMgr::pluginRoot();
        QDir().mkpath(destRoot);
        const QString destDir = destRoot + QLatin1Char('/') + QFileInfo(srcDir).fileName();
        if (QDir(destDir).exists()) {
            ADDMSG(ElaMessageBarType::Top,
                   QStringLiteral("目标目录已存在同名插件：%1").arg(QFileInfo(destDir).fileName()),
                   this, 0, 4000);
            return;
        }
        if (!copyDirRecursively(srcDir, destDir)) {
            ADDMSG(ElaMessageBarType::Top, "插件复制失败，请检查目录权限", this, 0, 4000);
            return;
        }
        ADDMSG(ElaMessageBarType::Top,
               QStringLiteral("插件「%1」已导入，请点「重新扫描」").arg(probe.name),
               this, 1, 3000);
    });

    // 插件管理器重新扫描后自动刷新卡片
    connect(PluginMgr::GetInstance().get(), &PluginMgr::sigPluginsChanged,
            this, [this]() { rebuildCards(); });

    // 主题切换后卡片需按新配色重绘，否则要等手动切回才更新
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        rebuildCards();
        update();
    });

    rescan();
}

PluginPage::~PluginPage() = default;

void PluginPage::rescan()
{
    PluginMgr::GetInstance()->scan();
    const int count = PluginMgr::GetInstance()->plugins().size();
    if (count > 0) {
        ADDMSG(ElaMessageBarType::Top, QStringLiteral("扫描完成，共发现 %1 个插件").arg(count),
               this, 1, 2000);
    } else {
        ADDMSG(ElaMessageBarType::Top, "未发现插件，可点「导入插件」或手工放入插件目录",
               this, 2, 3000);
    }
}

void PluginPage::rebuildCards()
{
    // 清空旧卡片，避免刷新后重复堆叠
    while (QLayoutItem *item = _cardLayout->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    auto mgr = PluginMgr::GetInstance();
    const QList<PluginManifest> &list = mgr->plugins();
    if (list.isEmpty()) {
        ElaText *empty = new ElaText("未发现插件。把插件目录放到程序目录下的 plugins/ 中，"
                                     "然后点「重新扫描」。", 13, this);
        _cardLayout->addWidget(empty);
        return;
    }

    for (const PluginManifest &m : list) {
        ElaScrollPageArea *card = new ElaScrollPageArea(this);
        card->setFixedHeight(QWIDGETSIZE_MAX);
        QHBoxLayout *row = new QHBoxLayout(card);
        row->setContentsMargins(16, 14, 16, 14);
        row->setSpacing(14);

        // 左侧图标：按插件类型给不同底色与图标
        auto *iconBox = new QLabel(card);
        iconBox->setFixedSize(56, 56);
        iconBox->setAlignment(Qt::AlignCenter);
        QString glyph;
        QString bgColor;
        if (m.type == PluginType::Theme) {
            glyph = QStringLiteral("");
            bgColor = QStringLiteral("#7B68EE");
        } else if (m.type == PluginType::Wallpaper) {
            glyph = QStringLiteral("");
            bgColor = QStringLiteral("#2E9E6B");
        } else if (m.type == PluginType::Page) {
            glyph = QStringLiteral("");
            bgColor = QStringLiteral("#2A85E0");
        } else {
            glyph = QStringLiteral("");
            bgColor = QStringLiteral("#B06000");
        }
        QFont iconFont(QStringLiteral("ElaAwesome"));
        iconFont.setPixelSize(26);
        iconBox->setFont(iconFont);
        iconBox->setText(glyph);
        iconBox->setStyleSheet(QStringLiteral(
            "QLabel { background: %1; border-radius: 10px; color: white; }").arg(bgColor));
        row->addWidget(iconBox, 0, Qt::AlignTop);

        QVBoxLayout *infoCol = new QVBoxLayout();
        infoCol->setSpacing(4);

        // 名称 + 版本
        auto *titleRow = new QHBoxLayout();
        ElaText *title = new ElaText(m.name, 15, card);
        title->setWordWrap(false);
        titleRow->addWidget(title);
        if (m.builtin) {
            ElaText *builtinTag = new ElaText("内置", 11, card);
            builtinTag->setStyleSheet(QStringLiteral("color: #2A85E0;"));
            titleRow->addWidget(builtinTag);
        }
        titleRow->addStretch();
        infoCol->addLayout(titleRow);

        // 版本 + 类型（仿「5.0 ★ 实用程序与工具」）
        QString typeText = m.type;
        if (m.type == PluginType::Theme) {
            typeText = QStringLiteral("主题");
        } else if (m.type == PluginType::Wallpaper) {
            typeText = QStringLiteral("壁纸源");
        } else if (m.type == PluginType::Page) {
            typeText = QStringLiteral("页面");
        } else if (m.type == PluginType::LuaTool) {
            typeText = QStringLiteral("AI 工具");
        }
        ElaText *meta = new ElaText(QStringLiteral("v%1  ★  %2").arg(m.version, typeText), 12, card);
        meta->setWordWrap(false);
        infoCol->addWidget(meta);

        // 描述
        ElaText *desc = new ElaText(
            m.description.isEmpty() ? QStringLiteral("（无描述）") : m.description, 12, card);
        desc->setWordWrap(true);
        infoCol->addWidget(desc);

        row->addLayout(infoCol, 1);

        // 已启用时按钮显示「停用」，点击可关闭该插件
        // ElaPushButton 自绘背景与边框，qss 的 border 会被覆盖，
        // 这里用普通 QPushButton 以便完整控制描边样式
        QPushButton *actionBtn = new QPushButton(m.enabled ? "停用" : "启用", card);
        actionBtn->setFixedWidth(120);
        actionBtn->setFixedHeight(34);
        actionBtn->setCursor(Qt::PointingHandCursor);
        if (m.enabled) {
            // 已启用：透明底 + 红边红字，hover 时淡红填充
            actionBtn->setStyleSheet(QStringLiteral(
                "QPushButton {"
                "  background: transparent;"
                "  border: 1px solid #D9534F;"
                "  border-radius: 4px;"
                "  color: #D9534F;"
                "  font-size: 13px;"
                "}"
                "QPushButton:hover {"
                "  background: rgba(217, 83, 79, 0.12);"
                "  border: 1px solid #C9302C;"
                "  color: #C9302C;"
                "}"
                "QPushButton:pressed {"
                "  background: rgba(217, 83, 79, 0.22);"
                "  border: 1px solid #AC2925;"
                "  color: #AC2925;"
                "}"));
        } else {
            // 未启用：主题色描边
            actionBtn->setStyleSheet(QStringLiteral(
                "QPushButton {"
                "  background: transparent;"
                "  border: 1px solid #1B6FC4;"
                "  border-radius: 4px;"
                "  color: #1B6FC4;"
                "  font-size: 13px;"
                "}"
                "QPushButton:hover {"
                "  background: rgba(27, 111, 196, 0.12);"
                "  border: 1px solid #1559A0;"
                "  color: #1559A0;"
                "}"
                "QPushButton:pressed {"
                "  background: rgba(27, 111, 196, 0.22);"
                "  border: 1px solid #104170;"
                "  color: #104170;"
                "}"));
        }
        const QString id = m.id;
        const bool currentlyEnabled = m.enabled;
        connect(actionBtn, &QPushButton::clicked, this, [this, id, currentlyEnabled]() {
            auto mgr2 = PluginMgr::GetInstance();
            const PluginManifest *p = mgr2->find(id);
            if (p == nullptr) {
                return;
            }

            const bool next = !currentlyEnabled;
            mgr2->setEnabled(id, next);

            if (p->type == PluginType::Theme) {
                QString error;
                if (next) {
                    ThemeProvider::captureDefaults();
                    if (!ThemeProvider::apply(*p, error)) {
                        mgr2->setEnabled(id, false);
                        ADDMSG(ElaMessageBarType::Top,
                               QStringLiteral("主题应用失败：%1").arg(error), this, 0, 4000);
                        return;
                    }
                    mgr2->setActiveThemeId(id);
                } else {
                    ThemeProvider::resetToDefault();
                    mgr2->setActiveThemeId(QString());
                }
            }

            // 页面插件的导航项在启动时注册，需要重启才能看到变化
            if (p->type == PluginType::Page) {
                ADDMSG(ElaMessageBarType::Top,
                       QStringLiteral("插件「%1」已%2，重启应用后左侧导航生效")
                           .arg(p->name, next ? "启用" : "停用"),
                       this, 1, 4000);
            } else {
                ADDMSG(ElaMessageBarType::Top,
                       QStringLiteral("插件「%1」已%2").arg(p->name, next ? "启用" : "停用"),
                       this, 1, 2000);
            }

            rebuildCards();
        });
        row->addWidget(actionBtn);

        _cardLayout->addWidget(card);
    }
}
