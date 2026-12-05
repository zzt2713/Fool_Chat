#include "plugin_page.h"
#include "../src/core/pluginmgr.h"
#include "../src/core/luatoolloader.h"
#include "../src/core/messagefilter.h"
#include "../src/core/eventhookmgr.h"
#include "../src/core/widgetpluginmgr.h"
#include "../core/apppaths.h"
#include "../src/core/themeprovider.h"
#include "../src/widgets/msgtip.h"
#include <ElaDropDownButton.h>
#include <ElaIcon.h>
#include <ElaLineEdit.h>
#include <ElaMenu.h>
#include <ElaPopconfirm.h>
#include <ElaPopularCard.h>
#include <QAction>
#include <QPainter>
#include <ElaPushButton.h>
#include <ElaScrollPageArea.h>
#include <ElaText.h>
#include <ElaToolTip.h>
#include <ElaTheme.h>
#include <ElaToggleSwitch.h>
#include <QCoreApplication>
#include <QSettings>
#include <QDir>
#include <ElaFlowLayout.h>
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

/**
 * 生成插件卡片缩略图
 * 优先级：插件目录里的 icon 文件 > 按 id 哈希生成的彩色占位图
 * 哈希版本保证同类型插件也能通过颜色区分
 */
QPixmap iconForPlugin(const PluginManifest& m)
{
    // 1. 插件自带图标
    if (!m.icon.isEmpty()) {
        const QString path = m.dirPath + QLatin1Char('/') + m.icon;
        QPixmap pix(path);
        if (!pix.isNull()) {
            // 统一裁成方形，避免长宽比不一致撑坏布局
            return pix.scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        qWarning() << "plugin icon not found:" << path;
    }

    // 2. 按 id 哈希决定色相，同类型插件颜色也不一样
    uint hash = 0;
    for (const QChar& ch : m.id) {
        hash = hash * 31 + ch.unicode();
    }
    const int hue = static_cast<int>(hash % 360);
    const QColor bg = QColor::fromHsv(hue, 160, 200);

    // 图标字形仍按类型区分
    ushort glyph = 0xf04f;   // Palette
    if (m.type == PluginType::Wallpaper) {
        glyph = 0xeeb5;      // Image
    } else if (m.type == PluginType::Page) {
        glyph = 0xeb5c;      // Code
    } else if (m.type == PluginType::LuaTool) {
        glyph = 0xf184;      // Robot
    } else if (m.type == PluginType::MessageFilter) {
        glyph = 0xed37;      // Filter
    } else if (m.type == PluginType::Shortcut) {
        glyph = 0xeee3;      // Keyboard
    } else if (m.type == PluginType::NotifyRule) {
        glyph = 0xe909;      // Bell
    } else if (m.type == PluginType::PageData) {
        glyph = 0xedbe;      // Globe
    } else if (m.type == PluginType::BubbleStyle) {
        glyph = 0xeb75;      // Comment / 气泡
    } else if (m.type == PluginType::EventHook) {
        glyph = 0xe932;      // Bolt / 事件触发
    } else if (m.type == PluginType::Widget) {
        glyph = 0xf4b9;      // Window / 界面
    }

    const int side = 96;
    QPixmap pix(side, side);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setBrush(bg);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(0, 0, side, side), 10, 10);

    QFont f(QStringLiteral("ElaAwesome"));
    f.setPixelSize(44);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(pix.rect(), Qt::AlignCenter, QChar(glyph));
    p.end();
    return pix;
}

/** 权限名 → 用户可读描述，空列表表示只做纯计算 */
QString permissionLabel(const QStringList& permissions)
{
    if (permissions.isEmpty()) {
        return QStringLiteral("纯计算");
    }
    QStringList labels;
    for (const QString& p : permissions) {
        if (p == PluginPermission::Friends) {
            labels << QStringLiteral("好友列表");
        } else if (p == PluginPermission::Chat) {
            labels << QStringLiteral("聊天内容");
        } else if (p == PluginPermission::Send) {
            labels << QStringLiteral("发送消息");
        } else if (p == PluginPermission::Db) {
            labels << QStringLiteral("本地数据库");
        } else if (p == PluginPermission::Http) {
            labels << QStringLiteral("网络访问");
        } else if (p == PluginPermission::Toast) {
            labels << QStringLiteral("提示条");
        } else {
            labels << p;
        }
    }
    return labels.join(QStringLiteral("、"));
}

/** 卡片右下角状态角标：未启用 / 已启用 / 加载失败 / 待重启 */
void applyStateTips(ElaPopularCard* card, const PluginManifest& m)
{
    if (!m.enabled) {
        card->setInteractiveTips(QStringLiteral("未启用"));
    } else if (!m.loadError.isEmpty()) {
        card->setInteractiveTips(QStringLiteral("加载失败"));
    } else if (m.pendingRestart) {
        card->setInteractiveTips(QStringLiteral("待重启"));
    } else {
        card->setInteractiveTips(QStringLiteral("已启用"));
    }
}

/** 插件类型的中文标签 */
QString typeLabel(const QString& type)
{
    if (type == PluginType::Theme) {
        return QStringLiteral("主题");
    }
    if (type == PluginType::Wallpaper) {
        return QStringLiteral("壁纸源");
    }
    if (type == PluginType::Page) {
        return QStringLiteral("页面");
    }
    if (type == PluginType::LuaTool) {
        return QStringLiteral("AI 工具");
    }
    if (type == PluginType::MessageFilter) {
        return QStringLiteral("消息过滤");
    }
    if (type == PluginType::Shortcut) {
        return QStringLiteral("快捷键");
    }
    if (type == PluginType::NotifyRule) {
        return QStringLiteral("通知规则");
    }
    if (type == PluginType::PageData) {
        return QStringLiteral("数据页");
    }
    if (type == PluginType::Sticker) {
        return QStringLiteral("表情包");
    }
    if (type == PluginType::BubbleStyle) {
        return QStringLiteral("气泡样式");
    }
    if (type == PluginType::EventHook) {
        return QStringLiteral("事件钩子");
    }
    if (type == PluginType::Widget) {
        return QStringLiteral("界面插件");
    }
    return type;
}
} // namespace

PluginPage::PluginPage(QWidget *parent)
    : Page_Base(parent)
{
    setWindowTitle("插件中心");

    QWidget *centralWidget = new QWidget(this);
    centralWidget->setWindowTitle("插件中心");

    _refreshBtn = new ElaPushButton("重新扫描", this);
    _refreshBtn->setElaIcon(ElaIconType::ArrowsRotate);
    _refreshBtn->setFixedWidth(140);

    ElaPushButton *importBtn = new ElaPushButton("导入插件", this);
    importBtn->setElaIcon(ElaIconType::FileImport);
    importBtn->setFixedWidth(140);

    ElaPushButton *downloadBtn = new ElaPushButton("下载插件", this);
    downloadBtn->setElaIcon(ElaIconType::CloudArrowDown);
    downloadBtn->setFixedWidth(140);

    // 开发者模式开关已移到「设置 → 高级」，这里只按持久化状态显隐两个按钮
    _devActions = new QWidget(this);
    auto* devLayout = new QHBoxLayout(_devActions);
    devLayout->setContentsMargins(0, 0, 0, 0);
    devLayout->setSpacing(5);
    devLayout->addWidget(importBtn);
    applyDevMode(loadDevMode());

    // 类型筛选：ElaDropDownButton + ElaMenu
    _typeFilter = new ElaDropDownButton(this);
    _typeFilter->setText("全部类型");
    _typeFilter->setElaIcon(ElaIconType::Filter);
    auto* filterMenu = new ElaMenu(_typeFilter);
    const QList<QPair<QString, QString>> typeItems = {
        {QStringLiteral("全部类型"), QString()},
        {QStringLiteral("主题"), PluginType::Theme},
        {QStringLiteral("壁纸源"), PluginType::Wallpaper},
        {QStringLiteral("页面"), PluginType::Page},
        {QStringLiteral("数据页"), PluginType::PageData},
        {QStringLiteral("界面插件"), PluginType::Widget},
        {QStringLiteral("气泡样式"), PluginType::BubbleStyle},
        {QStringLiteral("AI 工具"), PluginType::LuaTool},
        {QStringLiteral("事件钩子"), PluginType::EventHook},
        {QStringLiteral("消息过滤"), PluginType::MessageFilter},
        {QStringLiteral("通知规则"), PluginType::NotifyRule},
        {QStringLiteral("快捷键"), PluginType::Shortcut},
        {QStringLiteral("表情包"), PluginType::Sticker},
    };
    for (const auto& pair : typeItems) {
        const QString label = pair.first;
        const QString type = pair.second;
        QAction* act = filterMenu->addAction(label);
        connect(act, &QAction::triggered, this, [this, label, type]() {
            _filterType = type;
            _typeFilter->setText(label);
            rebuildCards();
        });
    }
    _typeFilter->setMenu(filterMenu);

    // 搜索框：按插件名 / 描述过滤
    _searchEdit = new ElaLineEdit(this);
    _searchEdit->setPlaceholderText("搜索插件…");
    _searchEdit->setFixedWidth(200);
    connect(_searchEdit, &ElaLineEdit::textChanged, this, [this](const QString&) {
        rebuildCards();
    });

    ElaScrollPageArea *toolbarArea = new ElaScrollPageArea(this);
    QHBoxLayout *toolbarLayout = new QHBoxLayout(toolbarArea);
    toolbarLayout->addWidget(new ElaText("已安装插件", 15, this));
    toolbarLayout->addSpacing(12);
    toolbarLayout->addWidget(_typeFilter);
    toolbarLayout->addSpacing(8);
    toolbarLayout->addWidget(_searchEdit);
    toolbarLayout->addStretch();
    toolbarLayout->addWidget(downloadBtn);
    toolbarLayout->addSpacing(8);
    toolbarLayout->addWidget(_devActions);
    toolbarLayout->addSpacing(5);
    toolbarLayout->addWidget(_refreshBtn);

    QWidget *cardHost = new QWidget(this);
    _cardHost = cardHost;
    // 流式布局：按容器宽度自动换行铺满，与 Ela 示例首页一致
    _cardLayout = new ElaFlowLayout(cardHost, 0, 12, 12);
    _cardLayout->setIsAnimation(true);
    _cardLayout->setContentsMargins(0, 0, 0, 0);
    _cardLayout->setSpacing(10);

    // 固定区：标题 + 描述 + 工具栏，滚动时保持不动
    auto *fixedBar = new QWidget(this);
    auto *fixedLayout = new QVBoxLayout(fixedBar);
    fixedLayout->setContentsMargins(0, 8, 0, 8);
    fixedLayout->setSpacing(8);

    auto *descText = new ElaText("管理已安装的主题与脚本插件", 12, fixedBar);
    descText->setWordWrap(true);
    fixedLayout->addWidget(descText);
    fixedLayout->addWidget(toolbarArea);
    setCustomWidget(fixedBar);

    // 卡片区进入滚动内容
    QVBoxLayout *centerVLayout = new QVBoxLayout(centralWidget);
    centerVLayout->setContentsMargins(0, 8, 0, 0);
    centerVLayout->addWidget(cardHost);
    centerVLayout->addStretch();

    addCentralWidget(centralWidget, true, false, 0);

    connect(_refreshBtn, &ElaPushButton::clicked, this, [this]() { rescan(); });

    // 在线插件市场：接口预留，服务端就绪后在此发起 HTTP 请求拉取插件列表
    connect(downloadBtn, &ElaPushButton::clicked, this, [this]() {
        // TODO: 请求插件市场列表 → 展示可选插件 → 下载安装到 plugins/
        ADDMSG(ElaMessageBarType::Top, "在线插件市场尚未开放，敬请期待", this, 2, 3000);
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
        // 同名插件直接覆盖：开发者改完插件重新导入是常态，不该被迫手动删旧目录
        const bool overwrite = QDir(destDir).exists();
        if (overwrite) {
            QDir(destDir).removeRecursively();
        }
        if (!copyDirRecursively(srcDir, destDir)) {
            ADDMSG(ElaMessageBarType::Top, "插件复制失败，请检查目录权限", this, 0, 4000);
            return;
        }
        ADDMSG(ElaMessageBarType::Top,
               overwrite ? QStringLiteral("插件「%1」已覆盖更新，请点「重新扫描」").arg(probe.name)
                         : QStringLiteral("插件「%1」已导入，请点「重新扫描」").arg(probe.name),
               this, 1, 3000);
    });

    // 插件管理器重新扫描后自动刷新卡片
    connect(PluginMgr::GetInstance().get(), &PluginMgr::sigPluginsChanged,
            this, [this]() { rebuildCards(); });

    // 主题切换后卡片需按新配色重绘，否则要等手动切回才更新
    // 主题切换后只需重绘：ElaPopularCard 自身会响应 themeModeChanged 更新配色。
    // 这里绝不能 rebuildCards —— 启用主题插件的点击回调正在栈上，
    // 重建会销毁当前按钮，回调返回即崩溃。
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        update();
    });

    // 不在这里调 rescan()：main() 启动时已经 scan 过一次，插件列表已就绪。
    // 若此处再 scan，会同步 emit sigPluginsChanged，而这时 C_Window::initNav
    // 还在构造中、导航栏尚未建完 —— 触发 widget 页重建会访问半初始化状态，
    // 表现为启动即 fatal signal 11。
    // 这里只重建卡片（读现有列表，不扫描）。
    rebuildCards();
}

PluginPage::~PluginPage() = default;

// 开发者模式默认关闭：普通用户只需要在插件中心启用/停用，不该看到导入和目录入口
bool PluginPage::loadDevMode()
{
    QSettings uiSettings(AppPaths::uiSettingsFile(),
                         QSettings::IniFormat);
    return uiSettings.value("pluginDevMode", false).toBool();
}

void PluginPage::saveDevMode(bool on)
{
    QSettings uiSettings(AppPaths::uiSettingsFile(),
                         QSettings::IniFormat);
    uiSettings.setValue("pluginDevMode", on);
    uiSettings.sync();
}

void PluginPage::applyDevMode(bool on)
{
    if (_devActions != nullptr) {
        _devActions->setVisible(on);
    }
}

// 开发者模式开关在「设置 → 高级」，插件中心是常驻页不会重建。
// 每次显示时重读一次配置，用户改完开关切回来才能立刻生效。
void PluginPage::showEvent(QShowEvent* event)
{
    Page_Base::showEvent(event);
    applyDevMode(loadDevMode());
}

void PluginPage::rescan()
{
    // scan() 会 emit sigPluginsChanged 触发 rebuildCards，此时加载状态还是空的。
    // 先屏蔽信号，重载完工具表再手动重建，卡片才能显示真实的加载结果。
    auto mgr = PluginMgr::GetInstance();
    mgr->blockSignals(true);
    mgr->scan();
    mgr->blockSignals(false);
    LuaToolLoader::reload();
    MessageFilterMgr::reload();
    EventHookMgr::reload();
    // widget 插件不在这里 reload：导航项归 C_Window 管，
    // 它监听 sigPluginsChanged 自己重建，避免两处都持有页面指针
    rebuildCards();

    const int count = mgr->plugins().size();
    if (count > 0) {
        ADDMSG(ElaMessageBarType::Top, QStringLiteral("扫描完成，共发现 %1 个插件").arg(count),
               this, 1, 2000);
    } else {
        // 空目录提示
        ADDMSG(ElaMessageBarType::Top, "未发现插件，可点「导入插件」或手工放入插件目录",
               this, 2, 3000);
    }
}

void PluginPage::togglePlugin(ElaPopularCard* card, const QString& id)
{
    if (card == nullptr) {
        return;
    }

    auto mgr = PluginMgr::GetInstance();
    const PluginManifest* found = mgr->find(id);
    if (found == nullptr) {
        return;
    }
    // 拷贝一份：setEnabled 内部会清缓存并延迟发信号，原指针随时可能失效
    const PluginManifest manifest = *found;
    const bool next = !manifest.enabled;

    // 页面类插件（page / widget）启用后导航栏会重建，窗口会闪一下。
    // 首次启用前先确认，避免用户以为界面出问题。
    if (next && (manifest.type == PluginType::Page || manifest.type == PluginType::Widget)) {
        auto* confirm = new ElaPopconfirm(this);
        confirm->setAttribute(Qt::WA_DeleteOnClose);
        confirm->setTitle(QStringLiteral("启用「%1」").arg(manifest.name));
        confirm->setContent(QStringLiteral(
            "该插件会在导航栏新增页面。启用瞬间窗口可能闪一下，"
            "这是页面重建造成的正常现象，不影响使用。\n\n继续启用吗？"));
        confirm->setConfirmButtonText(QStringLiteral("启用"));
        confirm->setCancelButtonText(QStringLiteral("取消"));
        confirm->setIcon(ElaIconType::WindowMaximize);
        connect(confirm, &ElaPopconfirm::confirmed, this, [this, card, id, manifest]() {
            applyPluginToggle(card, id, manifest);
        });
        confirm->showPopconfirm(card);
        return;
    }

    applyPluginToggle(card, id, manifest);
}

// 真正执行启停：从 togglePlugin 拆出来，便于确认框通过后再调用
void PluginPage::applyPluginToggle(ElaPopularCard* card, const QString& id,
                                   const PluginManifest& manifest)
{
    auto mgr = PluginMgr::GetInstance();
    const bool next = !manifest.enabled;

    mgr->setEnabled(id, next);

    // 主题插件：启用只是"允许可选"，不立即换肤。真正生效由设置页「主题样式」下拉框决定。
    // 若停用的正是当前生效的主题，则回退到默认配色，避免界面停在已禁用的主题上。
    if (manifest.type == PluginType::Theme && !next
        && mgr->activeThemeId() == id) {
        ThemeProvider::resetToDefault();
        mgr->setActiveThemeId(QString());
    }

    // 脚本类插件重建工具表：否则卡片显示「已启用」，AI 那边却没有这个工具。
    // 消息过滤器要重建 lua_State，一并重载。
    if (manifest.type == PluginType::LuaTool) {
        LuaToolLoader::reload();
    } else if (manifest.type == PluginType::MessageFilter) {
        MessageFilterMgr::reload();
    } else if (manifest.type == PluginType::EventHook) {
        EventHookMgr::reload();
    }
    // widget 插件的导航项增删由 C_Window 监听 sigPluginEnabledChanged 处理，
    // 这里不能碰 WidgetPluginMgr：两处同时改导航栏会导致页面指针失效

    // 就地更新卡片外观，不销毁重建，避免 ElaPopularCard 内部浮动层悬空
    // 重新读一次状态：setEnabled 刚更新过 enabled / pendingRestart
    card->setCardButtonText(next ? "停用" : "启用");
    if (const PluginManifest* updated = mgr->find(id)) {
        applyStateTips(card, *updated);
        const QString state = mgr->loadStateText(*updated);
        if (!state.isEmpty()) {
            auto* stateTip = new ElaToolTip(card);
            stateTip->setToolTip(state);
        }
    }

    if (manifest.type == PluginType::Theme) {
        ADDMSG(ElaMessageBarType::Top,
               QStringLiteral("主题「%1」已%2，可在「设置 → 主题样式」中选择")
                   .arg(manifest.name, next ? "启用" : "停用"),
               this, 1, 2600);
        return;
    }

    ADDMSG(ElaMessageBarType::Top,
           QStringLiteral("插件「%1」已%2").arg(manifest.name, next ? "启用" : "停用"),
           this, 1, 2000);
}

void PluginPage::rebuildCards()
{
    // 清空旧卡片与浮动层
    // ElaPopularCard 内部的 ElaPopularCardFloater 父控件是 cardHost 而非卡片，
    // 只删卡片会留下悬空浮动层（其 _card 指向已销毁对象），鼠标移入即崩溃。
    // 因此先把 cardHost 下所有直接子控件摘除并销毁。
    while (QLayoutItem *item = _cardLayout->takeAt(0)) {
        delete item;   // 只摘布局项，控件由下面统一处理
    }
    if (_cardHost != nullptr) {
        const QList<QWidget*> children = _cardHost->findChildren<QWidget*>(
            QString(), Qt::FindDirectChildrenOnly);
        for (QWidget* w : children) {
            w->hide();
            w->setParent(nullptr);
            w->deleteLater();
        }
    }

    _cards.clear();

    auto mgr = PluginMgr::GetInstance();
    const QList<PluginManifest> &list = mgr->plugins();
    if (list.isEmpty()) {
        ElaText *empty = new ElaText("未发现插件。把插件目录放到程序目录下的 plugins/ 中，"
                                     "然后点「重新扫描」。", 13, this);
        _cardLayout->addWidget(empty);
        return;
    }

    int shown = 0;
    for (const PluginManifest &m : list) {
        if (!matchFilter(m)) {
            continue;
        }
        ++shown;
        // 用 Ela 官方卡片组件，样式与应用商店一致
        auto *card = new ElaPopularCard(this);
        card->setBorderRadius(8);
        card->setCardPixmap(iconForPlugin(m));
        card->setTitle(m.name);
        // 副标题：版本 ★ 类型，内置插件追加「内置」标记，与启用状态分开
        const QString subtitle = m.builtin
            ? QStringLiteral("v%1 ★ %2 ★ 内置").arg(m.version, typeLabel(m.type))
            : QStringLiteral("v%1 ★ %2").arg(m.version, typeLabel(m.type));
        card->setSubTitle(subtitle);
        // 描述首行标注来源：官方内置 vs 第三方作者
        const QString authorTag = m.builtin
            ? QStringLiteral("官方")
            : (m.author.isEmpty() ? QStringLiteral("第三方") : m.author);
        // Ela 卡片详情区只画两行：作者与权限并一行，第二行留给描述
        const QString detail = QStringLiteral("作者：%1 ★ 权限：%2\n%3")
                                   .arg(authorTag, permissionLabel(m.permissions),
                                        m.description.isEmpty() ? QStringLiteral("（无描述）")
                                                                : m.description);
        card->setDetailedText(detail);
        // 仓库/主页地址不塞进卡片正文（占不下），挂 tooltip 里供溯源
        if (!m.homepage.isEmpty()) {
            auto* homeTip = new ElaToolTip(card);
            homeTip->setToolTip(QStringLiteral("来源：%1").arg(m.homepage));
        }
        card->setCardButtonText(m.enabled ? "停用" : "启用");
        applyStateTips(card, m);
        // 失败/待重启原因完整挂在 tooltip 上，卡片角标位置放不下长文本
        const QString state = PluginMgr::GetInstance()->loadStateText(m);
        if (!state.isEmpty()) {
            auto* cardStateTip = new ElaToolTip(card);
            cardStateTip->setToolTip(state);
        }

        const QString id = m.id;
        connect(card, &ElaPopularCard::popularCardButtonClicked, this,
                [this, card, id]() { togglePlugin(card, id); });

        // 固定宽度，流式布局据此计算每行能放几个
        card->setFixedWidth(380);
        _cards.append(card);
        _cardLayout->addWidget(card);
    }

    // 筛选后一个都没命中时给出提示，避免用户以为列表加载失败
    if (shown == 0) {
        ElaText* empty = new ElaText("没有匹配的插件，试试换个类型或清空搜索词", 13, this);
        _cardLayout->addWidget(empty);
    }
}

bool PluginPage::matchFilter(const PluginManifest& m) const
{
    if (!_filterType.isEmpty() && m.type != _filterType) {
        return false;
    }
    if (_searchEdit != nullptr) {
        const QString kw = _searchEdit->text().trimmed();
        if (!kw.isEmpty()
            && !m.name.contains(kw, Qt::CaseInsensitive)
            && !m.description.contains(kw, Qt::CaseInsensitive)
            && !m.id.contains(kw, Qt::CaseInsensitive)) {
            return false;
        }
    }
    return true;
}

void PluginPage::relayoutCards()
{
    // ElaFlowLayout 自己按宽度换行，这里只需触发一次重排
    if (_cardLayout != nullptr) {
        _cardLayout->invalidate();
        _cardLayout->update();
    }
}

void PluginPage::resizeEvent(QResizeEvent* event)
{
    Page_Base::resizeEvent(event);
    relayoutCards();
}
