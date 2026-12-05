#include "f_setting.h"
#include "editprofiledlg.h"
#include "../src/core/localdb.h"
#include "../core/apppaths.h"
#include "../src/core/imagesource.h"
#include "../src/core/pluginmgr.h"
#include "../src/core/themeprovider.h"
#include "../src/core/bubblestyle.h"
#include <QDesktopServices>
#include <QFileInfo>
#include <QListWidget>
#include <QStackedWidget>
#include <QUrl>
#include <ElaScrollPage.h>
#include <ElaScrollArea.h>
#include "ElaKeyBinder.h"
#include "../src/widgets/keycombo_filter.h"
#include "../src/widgets/shortcutbinderwidget.h"
#include "../src/core/shortcutplugin.h"
#include "../src/core/shortcutsettings.h"
#include "ElaApplication.h"
#include "ElaComboBox.h"
#include "ElaDialog.h"
#include <QComboBox>
#include "ElaLog.h"
#include "ElaRadioButton.h"
#include "ElaScrollPageArea.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "ElaToggleSwitch.h"
#include "ElaWindow.h"
#include <QButtonGroup>
#include <QHBoxLayout>
#include "ElaPushButton.h"
#include <QThread>
#include "ElaToolButton.h"
#include <QSettings>
#include <QCoreApplication>
#include <QFileDialog>
#include <QFile>
#include <QDir>
#include <QDate>
#include <QApplication>
#include <QFont>
#include <QSqlDatabase>
#include <QSqlQuery>
#include "msgtip.h"
#include "Logger.h"
#include "usermgr.h"
#include "tcpmgr.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include "ElaContentDialog.h"
#include "ElaToolTip.h"
#include "ElaLineEdit.h"
#include "ElaSlider.h"
#include "aimgr.h"
#include <QPainter>
#include <QPointer>
#include <memory>

// 壁纸缓存目录（应用目录/wallpaper/）：刷新/自定义时覆盖，启动与主题切换时读取
static QString WallpaperFile(const QString& name)
{
    const QString dir = AppPaths::wallpaperDir();
    QDir().mkpath(dir);
    return dir + "/" + name;
}

// 壁纸按 ui_settings 的 wallpaperAlpha（10-100，默认100）与主题底色混合后交给窗口
static QPixmap ComposeWallpaper(const QPixmap& src, ElaThemeType::ThemeMode mode)
{
    if (src.isNull()) {
        return src;
    }
    QSettings uiSettings(AppPaths::uiSettingsFile(),
                         QSettings::IniFormat);
    const int alpha = uiSettings.value("wallpaperAlpha", 100).toInt();
    if (alpha >= 100) {
        return src;
    }
    QPixmap canvas(src.size());
    canvas.fill(eTheme->getThemeColor(mode, ElaThemeType::WindowCentralStackBase));
    QPainter painter(&canvas);
    painter.setOpacity(qBound(10, alpha, 100) / 100.0);
    painter.drawPixmap(0, 0, src);
    painter.end();
    return canvas;
}

F_Setting::F_Setting(QWidget *parent):ElaScrollPage(parent)
{
    ElaWindow* window = dynamic_cast<ElaWindow*>(parent);
    // 后续函数内不再依赖 parent()，统一用这个缓存指针
    _hostWindow = window;

    // 壁纸：明暗主题共用一张图，混合底色按主题区分；缺失时才拉随机图
    QPixmap wallpaper(WallpaperFile("wallpaper.jpg"));
    if (!wallpaper.isNull()) {
        window->setWindowPixmap(ElaThemeType::Light, ComposeWallpaper(wallpaper, ElaThemeType::Light));
        window->setWindowPixmap(ElaThemeType::Dark, ComposeWallpaper(wallpaper, ElaThemeType::Dark));
    }
    else {
        // 缓存缺失才拉网，异步回调补设壁纸并落盘；获取失败就留空，绝不用占位图覆盖缓存。
        // 此处位于主窗口构造路径，同步拉图（双次 5s 超时重试）曾最坏冻结 GUI 20 秒
        QPointer<ElaWindow> win = window;
        ranImg::instance()->getImgOrNullAsync(
            "pc", [win](QPixmap img) {
                if (img.isNull() || win.isNull()) {
                    return;
                }
                img.save(WallpaperFile("wallpaper.jpg"), nullptr, 95);
                win->setWindowPixmap(ElaThemeType::Light,
                                     ComposeWallpaper(img, ElaThemeType::Light));
                win->setWindowPixmap(ElaThemeType::Dark,
                                     ComposeWallpaper(img, ElaThemeType::Dark));
            });
    }
    setWindowTitle("设置");

    // 不再覆盖全局 BasicText：这会改掉所有页面的深色文字色，且会被主题插件冲掉
    _themeComboBox = new ElaComboBox(this);
    _themeComboBox->addItem("日间模式");
    _themeComboBox->addItem("夜间模式");

    ElaScrollPageArea* themeSwitchArea = new ElaScrollPageArea(this);
    QHBoxLayout* themeSwitchLayout = new QHBoxLayout(themeSwitchArea);
    ElaText* themeSwitchText = new ElaText("主题切换", this);
    themeSwitchText->setWordWrap(false);
    themeSwitchText->setTextPixelSize(15);
    themeSwitchLayout->addWidget(themeSwitchText);
    ElaText* themeText = new ElaText("主题设置", this);
    themeText->setWordWrap(false);
    themeText->setTextPixelSize(18);
    // 强制重新设置颜色
    themeSwitchLayout->addStretch();
    themeSwitchLayout->addWidget(_themeComboBox);
    connect(_themeComboBox, QOverload<int>::of(&ElaComboBox::currentIndexChanged), this, [=](int index) {
        if (index == 0)
        {
            eTheme->setThemeMode(ElaThemeType::Light);
        }
        else
        {
            eTheme->setThemeMode(ElaThemeType::Dark);
        }
        saveUiSettings("theme", index);
    });
    // 下拉框文字色跟随 Ela 主题色，避免硬编码黑白与主题插件冲突
    // ElaComboBox 的 onThemeChanged 只处理 lineEdit，下拉列表弹窗的配色不会跟随主题，
    // 这里单独给 QAbstractItemView 设样式，不动 QComboBox 本体以免覆盖 Ela 自身绘制
    auto applyComboColor = [](QComboBox* combo) {
        if (combo == nullptr) {
            return;
        }
        const QColor text = ElaThemeColor(eTheme->getThemeMode(), BasicText);
        const QColor bg = ElaThemeColor(eTheme->getThemeMode(), PopupBase);
        const QColor selected = ElaThemeColor(eTheme->getThemeMode(), BasicSelectedAlpha);
        // 禁用态文字色单独取：暗色主题下默认会落到很低的对比度，看起来像"没改过来"
        const QColor disabled = ElaThemeColor(eTheme->getThemeMode(), BasicTextDisable);
        combo->setStyleSheet(QStringLiteral(
            "QComboBox QAbstractItemView {"
            "  color: %1;"
            "  background-color: %2;"
            "  selection-background-color: %3;"
            "  selection-color: %1;"
            "  outline: none;"
            "}"
            "QComboBox QAbstractItemView::item { min-height: 28px; }"
            // ElaComboBox 内部用 QLineEdit 显示当前文本，所以文字色要同时给 QComboBox 和 lineEdit；
            // 背景仍交给 Ela 自绘（不要设 background，会盖掉圆角与描边）
            "QComboBox { color: %1; }"
            "QComboBox QLineEdit { color: %1; background: transparent; }"
            "QComboBox:disabled { color: %4; }"
            "QComboBox:disabled QLineEdit { color: %4; }")
                                 .arg(text.name(), bg.name(), selected.name(), disabled.name()));
        combo->update();
    };
    connect(eTheme, &ElaTheme::themeModeChanged, _themeComboBox, [=]() {
        applyComboColor(_themeComboBox);
        applyComboColor(_otherComboBox);
    });
    applyComboColor(_themeComboBox);
    applyComboColor(_otherComboBox);

    // ===== 主题样式：只列「已启用」的主题插件，不在这里启用/停用 =====
    // 插件中心启用主题后不再立即换肤，而是把主题放进这个下拉框由用户挑选。
    _themeStyleComboBox = new ElaComboBox(this);
    _themeStyleComboBox->setMinimumWidth(180);
    ElaScrollPageArea* themeStyleArea = new ElaScrollPageArea(this);
    QHBoxLayout* themeStyleLayout = new QHBoxLayout(themeStyleArea);
    ElaText* themeStyleText = new ElaText("主题样式", this);
    themeStyleText->setWordWrap(false);
    themeStyleText->setTextPixelSize(15);
    themeStyleLayout->addWidget(themeStyleText);
    themeStyleLayout->addStretch();
    themeStyleLayout->addWidget(_themeStyleComboBox);
    applyComboColor(_themeStyleComboBox);
    connect(eTheme, &ElaTheme::themeModeChanged, _themeStyleComboBox,
            [this, applyComboColor]() {
                applyComboColor(_themeStyleComboBox);
            });

    // 重建下拉项：数据源 = 插件中心里已启用的主题插件
    auto rebuildThemeStyleCombo = [this]() {
        _themeStyleComboBox->blockSignals(true);
        _themeStyleComboBox->clear();
        auto* pm = PluginMgr::GetInstance().get();
        QList<const PluginManifest*> enabledThemes;
        for (const PluginManifest& m : pm->plugins()) {
            if (m.type == PluginType::Theme && m.enabled) {
                enabledThemes.append(&m);
            }
        }
        if (enabledThemes.isEmpty()) {
            // 一个都没启用：给出引导文案，并禁用下拉
            _themeStyleComboBox->addItem(QStringLiteral("请前往插件中心启用主题样式"));
            _themeStyleComboBox->setEnabled(false);
        }
        else {
            _themeStyleComboBox->setEnabled(true);
            // 第一项是「默认配色」，对应 resetToDefault
            _themeStyleComboBox->addItem(QStringLiteral("默认"), QString());
            for (const PluginManifest* m : enabledThemes) {
                _themeStyleComboBox->addItem(m->name, m->id);
            }
            // 选中当前生效的主题；没有生效主题时落到「默认」
            const QString active = pm->activeThemeId();
            int idx = 0;
            if (!active.isEmpty()) {
                const int found = _themeStyleComboBox->findData(active);
                if (found >= 0) {
                    idx = found;
                }
            }
            _themeStyleComboBox->setCurrentIndex(idx);
        }
        _themeStyleComboBox->blockSignals(false);
    };
    rebuildThemeStyleCombo();

    connect(_themeStyleComboBox, QOverload<int>::of(&ElaComboBox::currentIndexChanged), this, [this](int index) {
        LOG_INFO("主题样式切换：index=" + std::to_string(index));
        if (index < 0) {
            return;
        }
        const QString id = _themeStyleComboBox->itemData(index).toString();
        LOG_INFO("主题样式 id=" + id.toStdString());
        auto* pm = PluginMgr::GetInstance().get();
        if (id.isEmpty()) {
            ThemeProvider::resetToDefault();
            pm->setActiveThemeId(QString());
            return;
        }
        const PluginManifest* m = pm->find(id);
        if (m == nullptr) {
            return;
        }
        ThemeProvider::captureDefaults();
        QString error;
        if (!ThemeProvider::apply(*m, error)) {
            ADDMSG(ElaMessageBarType::Top, QStringLiteral("主题应用失败：%1").arg(error), this, 0, 4000);
            return;
        }
        pm->setActiveThemeId(id);
    });

    // 插件启停后重刷下拉项（启用新主题立即可选，停用则移除）
    connect(PluginMgr::GetInstance().get(), &PluginMgr::sigPluginEnabledChanged,
            this, [rebuildThemeStyleCombo](const QString&) { rebuildThemeStyleCombo(); });

    // ===== 气泡样式：只列已启用的 bubble-style 插件 =====
    _bubbleStyleComboBox = new ElaComboBox(this);
    _bubbleStyleComboBox->setMinimumWidth(180);
    ElaScrollPageArea* bubbleStyleArea = new ElaScrollPageArea(this);
    QHBoxLayout* bubbleStyleLayout = new QHBoxLayout(bubbleStyleArea);
    ElaText* bubbleStyleText = new ElaText("气泡样式", this);
    bubbleStyleText->setWordWrap(false);
    bubbleStyleText->setTextPixelSize(15);
    bubbleStyleLayout->addWidget(bubbleStyleText);
    bubbleStyleLayout->addStretch();
    bubbleStyleLayout->addWidget(_bubbleStyleComboBox);
    applyComboColor(_bubbleStyleComboBox);
    connect(eTheme, &ElaTheme::themeModeChanged, _bubbleStyleComboBox,
            [this, applyComboColor]() { applyComboColor(_bubbleStyleComboBox); });

    auto rebuildBubbleStyleCombo = [this]() {
        _bubbleStyleComboBox->blockSignals(true);
        _bubbleStyleComboBox->clear();
        auto* mgr = BubbleStyleMgr::instance();
        mgr->reload();
        const QList<BubbleStyle>& styles = mgr->all();
        if (styles.isEmpty()) {
            _bubbleStyleComboBox->addItem(QStringLiteral("请前往插件中心启用气泡样式"));
            _bubbleStyleComboBox->setEnabled(false);
        }
        else {
            _bubbleStyleComboBox->setEnabled(true);
            _bubbleStyleComboBox->addItem(QStringLiteral("默认"), QString());
            for (const BubbleStyle& st : styles) {
                _bubbleStyleComboBox->addItem(st.name, st.id);
            }
            const QString active = mgr->activeId();
            int idx = 0;
            if (!active.isEmpty()) {
                const int found = _bubbleStyleComboBox->findData(active);
                if (found >= 0) {
                    idx = found;
                }
            }
            _bubbleStyleComboBox->setCurrentIndex(idx);
        }
        _bubbleStyleComboBox->blockSignals(false);
    };
    rebuildBubbleStyleCombo();

    connect(_bubbleStyleComboBox, QOverload<int>::of(&ElaComboBox::currentIndexChanged), this,
            [this](int index) {
        if (index < 0) {
            return;
        }
        BubbleStyleMgr::instance()->setActive(_bubbleStyleComboBox->itemData(index).toString());
    });

    // 插件启停后重刷（启用新样式立即可选，停用则移除并回退默认）
    connect(PluginMgr::GetInstance().get(), &PluginMgr::sigPluginEnabledChanged,
            this, [rebuildBubbleStyleCombo](const QString&) { rebuildBubbleStyleCombo(); });

    ElaText* windowPaintText = new ElaText("主窗口绘制设置", this);
    windowPaintText->setWordWrap(false);
    windowPaintText->setTextPixelSize(15);

    _windowNormalButton = new ElaRadioButton("默认", this);
    _windowNormalButton->setChecked(true);
    _windowPixmapButton = new ElaRadioButton("随机二次元主题图", this);

    connect(eTheme, &ElaTheme::themeModeChanged, this, [=](ElaThemeType::ThemeMode themeMode) {
        // 同步下拉框状态
        _themeComboBox->blockSignals(true);
        if (themeMode == ElaThemeType::Light)
        {
            _themeComboBox->setCurrentIndex(0);
        }
        else
        {
            _themeComboBox->setCurrentIndex(1);
        }
        _themeComboBox->blockSignals(false);

        QTimer::singleShot(700, this, [=]() {
            // 明暗共用一张壁纸，切主题只需按新主题底色重新混合当前这张
            QPixmap wallpaper(WallpaperFile("wallpaper.jpg"));
            if (wallpaper.isNull()) {
                return;
            }
            window->setWindowPixmap(ElaThemeType::Light,
                                    ComposeWallpaper(wallpaper, ElaThemeType::Light));
            window->setWindowPixmap(ElaThemeType::Dark,
                                    ComposeWallpaper(wallpaper, ElaThemeType::Dark));
            window->update();
        });
    });

    // 自定义壁纸：本地图片作为壁纸并缓存，重启沿用
    ElaPushButton* customWallpaperBtn = new ElaPushButton("自定义壁纸", this);
    customWallpaperBtn->setFixedHeight(38);
    customWallpaperBtn->setMinimumWidth(124);
    connect(customWallpaperBtn, &ElaPushButton::clicked, this, [=]() {
        QString file = QFileDialog::getOpenFileName(this, "选择壁纸图片", QString(),
                                                    "图片文件 (*.png *.jpg *.jpeg *.bmp *.webp)");
        if (file.isEmpty()) {
            return;
        }
        QPixmap custom(file);
        if (custom.isNull()) {
            return;
        }
        // 原样文件复制到缓存（无损，QPixmap 按内容识别格式，不受缓存文件扩展名影响）
        const QString dest = WallpaperFile("wallpaper.jpg");
        QFile::remove(dest);
        QFile::copy(file, dest);
        window->setWindowPixmap(ElaThemeType::Light, ComposeWallpaper(custom, ElaThemeType::Light));
        window->setWindowPixmap(ElaThemeType::Dark, ComposeWallpaper(custom, ElaThemeType::Dark));
        // 壁纸已换，清缓存
        _wallpaperCacheLoaded = false;
        // 壁纸要可见：切到图片绘制模式（复用既有信号链持久化 paintMode）
        _windowPixmapButton->setChecked(true);
        window->update();
    });

    QButtonGroup* windowPaintButtonGroup = new QButtonGroup(this);
    windowPaintButtonGroup->addButton(_windowNormalButton, 0);
    windowPaintButtonGroup->addButton(_windowPixmapButton, 1);

    connect(windowPaintButtonGroup, QOverload<QAbstractButton*, bool>::of(&QButtonGroup::buttonToggled), this, [=](QAbstractButton* button, bool isToggled) {
        if (isToggled)
        {
            const int mode = windowPaintButtonGroup->id(button);
            window->setWindowPaintMode((ElaWindowType::PaintMode)mode);
            // 中央堆栈的透明底必须跟着绘制模式走：壁纸模式要透明好让图透上来，
            // 普通模式必须恢复不透明，否则壁纸会从页面里透出来、整个窗口变半透明。
            window->setIsCentralStackedWidgetTransparent(mode != 0);
            saveUiSettings("paintMode", mode);
        }

    });
    connect(window, &ElaWindow::pWindowPaintModeChanged, this, [=]() {
        auto button = windowPaintButtonGroup->button(window->getWindowPaintMode());
        ElaRadioButton* elaRadioButton = dynamic_cast<ElaRadioButton*>(button);
        if (elaRadioButton)
        {
            elaRadioButton->setChecked(true);
        }

    });

    ElaScrollPageArea* windowPaintModeArea = new ElaScrollPageArea(this);
    QHBoxLayout* windowPaintModeLayout = new QHBoxLayout(windowPaintModeArea);
    windowPaintModeLayout->setSpacing(10);
    windowPaintModeLayout->addWidget(windowPaintText);
    windowPaintModeLayout->addStretch();
    windowPaintModeLayout->addWidget(_windowNormalButton);
    windowPaintModeLayout->addWidget(_windowPixmapButton);
    windowPaintModeLayout->addWidget(customWallpaperBtn);

    // 壁纸透明度：与主题底色混合的 alpha（10-100，默认 100=原图不透明）
    ElaSlider* wallpaperAlphaSlider = new ElaSlider(Qt::Horizontal, this);
    wallpaperAlphaSlider->setRange(10, 100);
    wallpaperAlphaSlider->setFixedWidth(220);
    ElaText* wallpaperAlphaText = new ElaText("壁纸透明度", this);
    wallpaperAlphaText->setWordWrap(false);
    wallpaperAlphaText->setTextPixelSize(15);
    ElaText* wallpaperAlphaValue = new ElaText("100%", this);
    wallpaperAlphaValue->setWordWrap(false);
    wallpaperAlphaValue->setTextPixelSize(15);
    ElaScrollPageArea* wallpaperAlphaArea = new ElaScrollPageArea(this);
    QHBoxLayout* wallpaperAlphaLayout = new QHBoxLayout(wallpaperAlphaArea);
    wallpaperAlphaLayout->addWidget(wallpaperAlphaText);
    wallpaperAlphaLayout->addStretch();
    wallpaperAlphaLayout->addWidget(wallpaperAlphaSlider);
    wallpaperAlphaLayout->addWidget(wallpaperAlphaValue);
    {
        QSettings alphaSettings(AppPaths::uiSettingsFile(),
                                QSettings::IniFormat);
        wallpaperAlphaSlider->setValue(alphaSettings.value("wallpaperAlpha", 100).toInt());
    }
    wallpaperAlphaValue->setText(QStringLiteral("%1%").arg(wallpaperAlphaSlider->value()));
    // 拖动时数值立即更新；壁纸混合做 80ms 节流，兼顾实时预览与流畅度
    auto* alphaThrottle = new QTimer(this);
    alphaThrottle->setSingleShot(true);
    alphaThrottle->setInterval(80);
    connect(alphaThrottle, &QTimer::timeout, this, [this, wallpaperAlphaSlider]() {
        applyWallpaperAlpha(wallpaperAlphaSlider->value());
    });
    connect(wallpaperAlphaSlider, &QSlider::valueChanged, this, [=](int value) {
        wallpaperAlphaValue->setText(QStringLiteral("%1%").arg(value));
        alphaThrottle->start();
    });
    // 松手时立即应用最终值，不等节流窗口
    connect(wallpaperAlphaSlider, &QSlider::sliderReleased, this, [=]() {
        alphaThrottle->stop();
        applyWallpaperAlpha(wallpaperAlphaSlider->value());
    });

    // 窗口透明度：整窗不透明度（把窗口和它的内容一起去和桌面混合）
    ElaSlider* windowOpacitySlider = new ElaSlider(Qt::Horizontal, this);
    windowOpacitySlider->setRange(50, 100);
    windowOpacitySlider->setFixedWidth(220);
    ElaText* windowOpacityText = new ElaText("窗口透明度", this);
    windowOpacityText->setWordWrap(false);
    windowOpacityText->setTextPixelSize(15);
    ElaText* windowOpacityValue = new ElaText("100%", this);
    windowOpacityValue->setWordWrap(false);
    windowOpacityValue->setTextPixelSize(15);
    ElaScrollPageArea* windowOpacityArea = new ElaScrollPageArea(this);
    QHBoxLayout* windowOpacityLayout = new QHBoxLayout(windowOpacityArea);
    windowOpacityLayout->addWidget(windowOpacityText);
    windowOpacityLayout->addStretch();
    windowOpacityLayout->addWidget(windowOpacitySlider);
    windowOpacityLayout->addWidget(windowOpacityValue);
    {
        QSettings opacitySettings(AppPaths::uiSettingsFile(),
                                  QSettings::IniFormat);
        windowOpacitySlider->setValue(opacitySettings.value("windowOpacity", 100).toInt());
    }
    windowOpacityValue->setText(QStringLiteral("%1%").arg(windowOpacitySlider->value()));
    auto* opacityThrottle = new QTimer(this);
    opacityThrottle->setSingleShot(true);
    opacityThrottle->setInterval(60);
    connect(opacityThrottle, &QTimer::timeout, this, [this, windowOpacitySlider]() {
        applyWindowOpacity(windowOpacitySlider->value());
    });
    connect(windowOpacitySlider, &QSlider::valueChanged, this, [=](int value) {
        windowOpacityValue->setText(QStringLiteral("%1%").arg(value));
        opacityThrottle->start();
    });
    connect(windowOpacitySlider, &QSlider::sliderReleased, this, [=]() {
        opacityThrottle->stop();
        applyWindowOpacity(windowOpacitySlider->value());
    });
    // 启动时先应用一次，让上次的透明度立刻生效
    applyWindowOpacity(windowOpacitySlider->value());

    // 导航栏模式选择
    ElaText* navigationText = new ElaText("导航栏设置", this);
    navigationText->setWordWrap(false);
    navigationText->setTextPixelSize(18);

    _minimumButton = new ElaRadioButton("隐藏", this);
    _compactButton = new ElaRadioButton("紧凑", this);
    _maximumButton = new ElaRadioButton("最大化", this);
    _autoButton = new ElaRadioButton("自动", this);
    _autoButton->setChecked(true);

    ElaScrollPageArea* displayModeArea = new ElaScrollPageArea(this);
    QHBoxLayout* displayModeLayout = new QHBoxLayout(displayModeArea);
    ElaText* displayModeText = new ElaText("导航栏模式选择", this);
    displayModeText->setWordWrap(false);
    displayModeText->setTextPixelSize(15);
    displayModeLayout->addWidget(displayModeText);
    displayModeLayout->addStretch();
    displayModeLayout->addWidget(_minimumButton);
    displayModeLayout->addWidget(_compactButton);
    displayModeLayout->addWidget(_maximumButton);
    displayModeLayout->addWidget(_autoButton);

    QButtonGroup* navigationGroup = new QButtonGroup(this);
    navigationGroup->addButton(_autoButton, 0);
    navigationGroup->addButton(_minimumButton, 1);
    navigationGroup->addButton(_compactButton, 2);
    navigationGroup->addButton(_maximumButton, 3);

    connect(navigationGroup, QOverload<QAbstractButton*, bool>::of(&QButtonGroup::buttonToggled), this, [=](QAbstractButton* button, bool isToggled) {
        if (isToggled) {
            window->setNavigationBarDisplayMode((ElaNavigationType::NavigationDisplayMode)navigationGroup->id(button));
            saveUiSettings("navMode", navigationGroup->id(button));
        }
    });

    _noneButton = new ElaRadioButton("无特效", this);
    _popupButton = new ElaRadioButton("弹出", this);
    _popupButton->setChecked(true);
    _scaleButton = new ElaRadioButton("缩放", this);
    _flipButton = new ElaRadioButton("翻转", this);
    _blurButton = new ElaRadioButton("模糊", this);

    ElaScrollPageArea* stackSwitchModeArea = new ElaScrollPageArea(this);
    QHBoxLayout* stackSwitchModeLayout = new QHBoxLayout(stackSwitchModeArea);
    ElaText* stackSwitchModeText = new ElaText("界面切换效果选择", this);
    stackSwitchModeText->setWordWrap(false);
    stackSwitchModeText->setTextPixelSize(15);
    stackSwitchModeLayout->addWidget(stackSwitchModeText);
    stackSwitchModeLayout->addStretch();
    stackSwitchModeLayout->addWidget(_noneButton);
    stackSwitchModeLayout->addWidget(_popupButton);
    stackSwitchModeLayout->addWidget(_scaleButton);
    stackSwitchModeLayout->addWidget(_flipButton);
    stackSwitchModeLayout->addWidget(_blurButton);

    QButtonGroup* stackSwitchGroup = new QButtonGroup(this);
    stackSwitchGroup->addButton(_noneButton, 0);
    stackSwitchGroup->addButton(_popupButton, 1);
    stackSwitchGroup->addButton(_scaleButton, 2);
    stackSwitchGroup->addButton(_flipButton, 3);
    stackSwitchGroup->addButton(_blurButton, 4);

    connect(stackSwitchGroup, QOverload<QAbstractButton*, bool>::of(&QButtonGroup::buttonToggled), this, [=](QAbstractButton* button, bool isToggled) {
        if (isToggled) {
            window->setStackSwitchMode((ElaWindowType::StackSwitchMode)stackSwitchGroup->id(button));
            saveUiSettings("stackMode", stackSwitchGroup->id(button));
        }

    });

    ElaText* functionText = new ElaText("功能设置", this);
    functionText->setWordWrap(false);
    functionText->setTextPixelSize(18);


    // ============ 【创建阶段】各分类页的控件 ============
    // 控件按分类顺序创建，装配在构造函数末尾统一做（见「装配阶段」）

    // ---- 功能页：用户卡片开关 ----
    _userCardSwitchButton = new ElaToggleSwitch(this);
    ElaScrollPageArea* userCardSwitchArea = new ElaScrollPageArea(this);
    QHBoxLayout* userCardSwitchLayout = new QHBoxLayout(userCardSwitchArea);
    ElaText* userCardSwitchText = new ElaText("隐藏用户卡片", this);
    userCardSwitchText->setWordWrap(false);
    userCardSwitchText->setTextPixelSize(15);
    userCardSwitchLayout->addWidget(userCardSwitchText);
    userCardSwitchLayout->addStretch();
    userCardSwitchLayout->addWidget(_userCardSwitchButton);
    // 开关语义是「隐藏」，Ela 接口是「是否可见」，所以取反
    connect(_userCardSwitchButton, &ElaToggleSwitch::toggled, this, [=](bool checked) {
        window->setUserInfoCardVisible(!checked);
        saveUiSettings("userCard", checked);
    });

    ElaText* micaSwitchText = new ElaText("窗口效果", this);
    micaSwitchText->setWordWrap(false);
    micaSwitchText->setTextPixelSize(15);
    _normalButton = new ElaRadioButton("普通", this);
    _elaMicaButton = new ElaRadioButton("新云母", this);
#ifdef Q_OS_WIN
    _micaButton = new ElaRadioButton("云母", this);
    _micaAltButton = new ElaRadioButton("云母-替代", this);
    _acrylicButton = new ElaRadioButton("亚克力", this);
    _dwmBlurnormalButton = new ElaRadioButton("DWM模糊", this);
#endif
    _normalButton->setChecked(true);
    QButtonGroup* displayButtonGroup = new QButtonGroup(this);
    displayButtonGroup->addButton(_normalButton, 0);
    displayButtonGroup->addButton(_elaMicaButton, 1);
#ifdef Q_OS_WIN
    displayButtonGroup->addButton(_micaButton, 2);
    displayButtonGroup->addButton(_micaAltButton, 3);
    displayButtonGroup->addButton(_acrylicButton, 4);
    displayButtonGroup->addButton(_dwmBlurnormalButton, 5);
#endif
    connect(displayButtonGroup, QOverload<QAbstractButton*, bool>::of(&QButtonGroup::buttonToggled), this, [=](QAbstractButton* button, bool isToggled) {
        if (isToggled)
        {
            eApp->setWindowDisplayMode((ElaApplicationType::WindowDisplayMode)displayButtonGroup->id(button));
            saveUiSettings("displayMode", displayButtonGroup->id(button));
        }
    });
    connect(eApp, &ElaApplication::pWindowDisplayModeChanged, this, [=]() {
        auto button = displayButtonGroup->button(eApp->getWindowDisplayMode());
        ElaRadioButton* elaRadioButton = dynamic_cast<ElaRadioButton*>(button);
        if (elaRadioButton)
        {
            elaRadioButton->setChecked(true);
        }
    });
    // 标题在上、选项靠右排一行（与其它设置项的「标签左 / 控件右」风格一致）。
    // 选项较宽时允许换行，所以用流式布局；外面再套一层把整行推到右边。
    ElaScrollPageArea* micaSwitchArea = new ElaScrollPageArea(this);
    auto* micaOuter = new QVBoxLayout(micaSwitchArea);
    micaOuter->setSpacing(8);
    micaOuter->addWidget(micaSwitchText);

    // 用普通 QHBoxLayout + 前置 stretch 把选项整体推到右边。
    // 不要用 ElaFlowLayout 套在 AlignRight 槽位里：流式布局拿不到宽度时
    // 会把其余控件换行到不可见位置，最终只剩第一个可见。
    auto* micaSwitchLayout = new QHBoxLayout();
    micaSwitchLayout->setContentsMargins(0, 0, 0, 0);
    micaSwitchLayout->setSpacing(10);
    micaSwitchLayout->addStretch(1);
    micaSwitchLayout->addWidget(_normalButton);
    micaSwitchLayout->addWidget(_elaMicaButton);
#ifdef Q_OS_WIN
    micaSwitchLayout->addWidget(_micaButton);
    micaSwitchLayout->addWidget(_micaAltButton);
    micaSwitchLayout->addWidget(_acrylicButton);
    micaSwitchLayout->addWidget(_dwmBlurnormalButton);
#endif
    micaOuter->addLayout(micaSwitchLayout);


    // ---- 账号页：加好友策略 ----
    ElaText* otherText = new ElaText("其他设置", this);
    otherText->setWordWrap(false);
    otherText->setTextPixelSize(18);

    _otherComboBox = new ElaComboBox(this);
    _otherComboBox->addItem("拒绝任何人添加好友");
    _otherComboBox->addItem("发送验证信息添加");
    _otherComboBox->addItem("允许任何人添加好友");

    ElaScrollPageArea* otherArea = new ElaScrollPageArea(this);
    QHBoxLayout* otherLayout = new QHBoxLayout(otherArea);
    ElaText* otherComboBoxText = new ElaText("加好友设置", this);
    otherComboBoxText->setWordWrap(false);
    otherComboBoxText->setTextPixelSize(15);
    otherLayout->addWidget(otherComboBoxText);
    otherLayout->addStretch();
    otherLayout->addWidget(_otherComboBox);
    connect(_otherComboBox, QOverload<int>::of(&ElaComboBox::currentIndexChanged), this, [=](int index) {
        saveUiSettings("addFriendMode", index);
        // 同步到服务端（Redis 策略，供他人加好友时校验）
        QJsonObject obj;
        obj["uid"] = UserMgr::GetInstance()->GetUid();
        obj["policy"] = index;
        emit TcpMgr::GetInstance()->sig_send_data(ReqId::ID_SET_ADD_POLICY_REQ,
                                                 QJsonDocument(obj).toJson(QJsonDocument::Compact));
    });

    // ---- 功能页：通用设置（字体 / 通知 / 更新）----
    ElaText* generalText = new ElaText("通用设置", this);
    generalText->setWordWrap(false);
    generalText->setTextPixelSize(18);

    ElaComboBox* fontSizeCombo = new ElaComboBox(this);
    fontSizeCombo->addItem("小");
    fontSizeCombo->addItem("标准");
    fontSizeCombo->addItem("大");
    // ElaComboBox 的下拉列表弹窗不跟主题走，与上面主题/壁纸两个下拉框同样处理
    applyComboColor(fontSizeCombo);
    connect(eTheme, &ElaTheme::themeModeChanged, fontSizeCombo, [fontSizeCombo]() {
        const QColor text = ElaThemeColor(eTheme->getThemeMode(), BasicText);
        const QColor bg = ElaThemeColor(eTheme->getThemeMode(), PopupBase);
        const QColor selected = ElaThemeColor(eTheme->getThemeMode(), BasicSelectedAlpha);
        fontSizeCombo->setStyleSheet(QStringLiteral(
            "QComboBox QAbstractItemView {"
            "  color: %1;"
            "  background-color: %2;"
            "  selection-background-color: %3;"
            "  selection-color: %1;"
            "  outline: none;"
            "}"
            "QComboBox QAbstractItemView::item { min-height: 28px; }")
                                         .arg(text.name(), bg.name(), selected.name()));
        fontSizeCombo->update();
    });
    ElaScrollPageArea* fontArea = new ElaScrollPageArea(this);
    QHBoxLayout* fontLayout = new QHBoxLayout(fontArea);
    ElaText* fontText = new ElaText("字体大小", this);
    fontText->setWordWrap(false);
    fontText->setTextPixelSize(15);
    fontLayout->addWidget(fontText);
    fontLayout->addStretch();
    fontLayout->addWidget(fontSizeCombo);
    // Ela 内部用 setPixelSize(13)，这里保持一致单位，避免点制与像素制混用导致大小错乱
    const QFont defaultFont = qApp->font();
    const int defaultPixel = defaultFont.pixelSize() > 0 ? defaultFont.pixelSize() : 13;
    connect(fontSizeCombo, QOverload<int>::of(&ElaComboBox::currentIndexChanged), this, [=](int index) {
        // 小 11px / 标准 = 原始默认 / 大 16px，只改字号不动字体族
        QFont font = defaultFont;
        if (index == 0) {
            font.setPixelSize(11);
        }
        else if (index == 1) {
            font.setPixelSize(defaultPixel);
        }
        else if (index == 2) {
            font.setPixelSize(16);
        }
        qApp->setFont(font);
        saveUiSettings("fontSize", index);
    });

    // 消息通知开关：控制右下角通知弹窗（新消息/好友申请），偏好持久化
    ElaToggleSwitch* notifySwitch = new ElaToggleSwitch(this);
    ElaScrollPageArea* notifyArea = new ElaScrollPageArea(this);
    QHBoxLayout* notifyLayout = new QHBoxLayout(notifyArea);
    ElaText* notifyText = new ElaText("消息通知", this);
    notifyText->setWordWrap(false);
    notifyText->setTextPixelSize(15);
    notifyLayout->addWidget(notifyText);
    notifyLayout->addStretch();
    notifyLayout->addWidget(notifySwitch);
    connect(notifySwitch, &ElaToggleSwitch::toggled, this, [=](bool checked) {
        saveUiSettings("notifyOn", checked);
    });

    ElaPushButton* checkUpdateBtn = new ElaPushButton("检测更新", this);
    checkUpdateBtn->setFixedHeight(38);
    checkUpdateBtn->setMinimumWidth(112);
    ElaScrollPageArea* updateArea = new ElaScrollPageArea(this);
    QHBoxLayout* updateLayout = new QHBoxLayout(updateArea);
    ElaText* updateText = new ElaText("版本更新", this);
    updateText->setWordWrap(false);
    updateText->setTextPixelSize(15);
    updateLayout->addWidget(updateText);
    updateLayout->addStretch();
    updateLayout->addWidget(checkUpdateBtn);
    connect(checkUpdateBtn, &ElaPushButton::clicked, this, [=]() {
        ADDMSG(ElaMessageBarType::Top, "当前已是最新版本", this, 1);
    });

    // ---- AI 页：接口地址 / 模型 / 密钥 ----
    ElaText* aiText = new ElaText("AI 助手", this);
    aiText->setWordWrap(false);
    aiText->setTextPixelSize(18);

    QSettings aiCfg(QCoreApplication::applicationDirPath() + "/config.ini", QSettings::IniFormat);

    ElaLineEdit* aiUrlEdit = new ElaLineEdit(this);
    aiUrlEdit->setPlaceholderText("接口地址，如 https://api.openai.com/v1");
    aiUrlEdit->setText(aiCfg.value("ai/base_url").toString());
    aiUrlEdit->setMinimumWidth(300);
    ElaScrollPageArea* aiUrlArea = new ElaScrollPageArea(this);
    QHBoxLayout* aiUrlLayout = new QHBoxLayout(aiUrlArea);
    ElaText* aiUrlText = new ElaText("接口地址", this);
    aiUrlText->setWordWrap(false);
    aiUrlText->setTextPixelSize(15);
    aiUrlLayout->addWidget(aiUrlText);
    aiUrlLayout->addStretch();
    aiUrlLayout->addWidget(aiUrlEdit);

    // 模型：可编辑下拉框。填好地址与密钥后点「获取模型」，
    // 从 /v1/models 拉列表，用户不用手打模型名
    ElaComboBox* aiModelEdit = new ElaComboBox(this);
    aiModelEdit->setEditable(true);
    aiModelEdit->setMinimumWidth(300);
    aiModelEdit->setCurrentText(aiCfg.value("ai/model").toString());
    ElaScrollPageArea* aiModelArea = new ElaScrollPageArea(this);
    QHBoxLayout* aiModelLayout = new QHBoxLayout(aiModelArea);
    ElaText* aiModelText = new ElaText("模型", this);
    aiModelText->setWordWrap(false);
    aiModelText->setTextPixelSize(15);
    aiModelLayout->addWidget(aiModelText);
    aiModelLayout->addStretch();
    aiModelLayout->addWidget(aiModelEdit);

    ElaLineEdit* aiKeyEdit = new ElaLineEdit(this);
    aiKeyEdit->setEchoMode(QLineEdit::Password);
    aiKeyEdit->setPlaceholderText("API Key");
    aiKeyEdit->setText(aiCfg.value("ai/api_key").toString());
    aiKeyEdit->setMinimumWidth(300);
    ElaScrollPageArea* aiKeyArea = new ElaScrollPageArea(this);
    QHBoxLayout* aiKeyLayout = new QHBoxLayout(aiKeyArea);
    ElaText* aiKeyText = new ElaText("API 密钥", this);
    aiKeyText->setWordWrap(false);
    aiKeyText->setTextPixelSize(15);
    aiKeyLayout->addWidget(aiKeyText);
    aiKeyLayout->addStretch();
    aiKeyLayout->addWidget(aiKeyEdit);

    // 获取模型按钮：调 {base_url}/models，把返回的 id 填进下拉框
    ElaPushButton* aiFetchBtn = new ElaPushButton("获取模型", this);
    aiFetchBtn->setElaIcon(ElaIconType::ArrowsRotate);
    // 只设高度不设宽度时，按钮会被右侧挤到最小宽度，文字被裁掉
    aiFetchBtn->setFixedSize(120, 34);
    aiModelLayout->addSpacing(8);
    aiModelLayout->addWidget(aiFetchBtn);
    connect(aiFetchBtn, &ElaPushButton::clicked, this, [=]() {
        const QString baseUrl = aiUrlEdit->text().trimmed();
        const QString apiKey = aiKeyEdit->text().trimmed();
        if (baseUrl.isEmpty() || apiKey.isEmpty()) {
            ADDMSG(ElaMessageBarType::Top, "请先填写接口地址与 API 密钥", this, 0, 3000);
            return;
        }
        QNetworkAccessManager* nam = new QNetworkAccessManager(this);
        QNetworkRequest req(QUrl(baseUrl + "/models"));
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        req.setRawHeader("Authorization", "Bearer " + apiKey.toUtf8());
        req.setTransferTimeout(10000);
        QNetworkReply* reply = nam->get(req);
        aiFetchBtn->setEnabled(false);
        connect(reply, &QNetworkReply::finished, this, [=]() {
            aiFetchBtn->setEnabled(true);
            reply->deleteLater();
            nam->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                ADDMSG(ElaMessageBarType::Top,
                       QStringLiteral("获取失败：%1").arg(reply->errorString()), this, 0, 4000);
                return;
            }
            const QJsonObject root =
                QJsonDocument::fromJson(reply->readAll()).object();
            const QJsonArray data = root.value(QLatin1String("data")).toArray();
            if (data.isEmpty()) {
                ADDMSG(ElaMessageBarType::Top, "接口未返回模型列表", this, 0, 3000);
                return;
            }
            const QString current = aiModelEdit->currentText();
            aiModelEdit->clear();
            for (const QJsonValue& v : data) {
                const QString id = v.toObject().value(QLatin1String("id")).toString();
                if (!id.isEmpty()) {
                    aiModelEdit->addItem(id);
                }
            }
            if (!current.isEmpty()) {
                aiModelEdit->setCurrentText(current);
            }
            ADDMSG(ElaMessageBarType::Top,
                   QStringLiteral("已获取 %1 个模型").arg(aiModelEdit->count()), this, 1, 2500);
        });
    });

    ElaPushButton* aiSaveBtn = new ElaPushButton("保存配置", this);
    aiSaveBtn->setFixedHeight(38);
    aiSaveBtn->setMinimumWidth(112);
    ElaScrollPageArea* aiSaveArea = new ElaScrollPageArea(this);
    QHBoxLayout* aiSaveLayout = new QHBoxLayout(aiSaveArea);
    ElaText* aiSaveText = new ElaText("保存并立即生效", this);
    aiSaveText->setWordWrap(false);
    aiSaveText->setTextPixelSize(15);
    aiSaveLayout->addWidget(aiSaveText);
    aiSaveLayout->addStretch();
    aiSaveLayout->addWidget(aiSaveBtn);
    connect(aiSaveBtn, &ElaPushButton::clicked, this, [=]() {
        const QString baseUrl = aiUrlEdit->text().trimmed();
        const QString model = aiModelEdit->currentText().trimmed();
        const QString apiKey = aiKeyEdit->text().trimmed();
        if (baseUrl.isEmpty() || model.isEmpty() || apiKey.isEmpty()) {
            ADDMSG(ElaMessageBarType::Top, "接口地址/模型/密钥不能为空", this, 0, 3000);
            return;
        }
        QSettings cfg(QCoreApplication::applicationDirPath() + "/config.ini", QSettings::IniFormat);
        cfg.setValue("ai/base_url", baseUrl);
        cfg.setValue("ai/model", model);
        cfg.setValue("ai/api_key", apiKey);
        cfg.sync();
        AiMgr::GetInstance()->Init(baseUrl, model, apiKey);
        ADDMSG(ElaMessageBarType::Top, "AI 配置已保存", this, 1, 2000);
    });

    // ---- 数据页：存储 / 音乐库 / 数据管理 ----
    ElaText* storageText = new ElaText("存储管理", this);
    storageText->setWordWrap(false);
    storageText->setTextPixelSize(18);

    ElaPushButton* clearCacheBtn = new ElaPushButton("清理缓存", this);
    clearCacheBtn->setFixedHeight(38);
    clearCacheBtn->setMinimumWidth(112);
    ElaPushButton* clearLogBtn = new ElaPushButton("清理日志", this);
    clearLogBtn->setFixedHeight(38);
    clearLogBtn->setMinimumWidth(112);
    ElaScrollPageArea* storageArea = new ElaScrollPageArea(this);
    QHBoxLayout* storageLayout = new QHBoxLayout(storageArea);
    ElaText* storageDesc = new ElaText("背景图片缓存 / 历史日志", this);
    storageDesc->setWordWrap(false);
    storageDesc->setTextPixelSize(15);
    storageLayout->addWidget(storageDesc);
    storageLayout->addStretch();
    storageLayout->addWidget(clearCacheBtn);
    storageLayout->addWidget(clearLogBtn);
    connect(clearCacheBtn, &ElaPushButton::clicked, this, [=]() {
        const QString dir = AppPaths::wallpaperDir();
        QDir(dir).removeRecursively();
        QDir().mkpath(dir);
        // 图片绘制模式下补一张新随机图，避免壁纸空缺
        if (_windowPixmapButton->isChecked()) {
            QPixmap img = ranImg::instance()->getImgOrNull("pc");
            if (!img.isNull()) {
                img.save(WallpaperFile("wallpaper.jpg"), nullptr, 95);
                window->setWindowPixmap(ElaThemeType::Light, ComposeWallpaper(img, ElaThemeType::Light));
                window->setWindowPixmap(ElaThemeType::Dark, ComposeWallpaper(img, ElaThemeType::Dark));
            }
            // 磁盘上的壁纸已变，清掉内存缓存让下次拖动滑块读到新图
            _wallpaperCacheLoaded = false;
            window->update();
        }
        ADDMSG(ElaMessageBarType::Top, "背景图片缓存已清理", this, 1);
    });
    connect(clearLogBtn, &ElaPushButton::clicked, this, [=]() {
        QDir logDir(AppPaths::logDir());
        const QString today = QDate::currentDate().toString("yyyyMMdd");
        int removed = 0;
        const auto entries = logDir.entryList(QStringList() << "foolchat_*.log",
                                              QDir::Files, QDir::Name);
        for (const QString& name : entries) {
            if (name == "foolchat_" + today + ".log") {
                continue;
            }
            if (logDir.remove(name)) {
                ++removed;
            }
        }
        // 当天文件被 Logger 占用删不掉，调 clear() 清空内容（内部会关→截断→重开）
        Logger::getInstance().clear();
        ADDMSG(ElaMessageBarType::Top,
               QString("已清理 %1 个历史日志，当天日志已清空").arg(removed),
               this, 1);
    });

    ElaPushButton* clearMusicBtn = new ElaPushButton("清理音乐库", this);
    clearMusicBtn->setFixedHeight(38);
    clearMusicBtn->setMinimumWidth(124);
    ElaScrollPageArea* musicArea = new ElaScrollPageArea(this);
    QHBoxLayout* musicLayout = new QHBoxLayout(musicArea);
    ElaText* musicDesc = new ElaText("音乐盒歌单（不动音频原文件）", this);
    musicDesc->setWordWrap(false);
    musicDesc->setTextPixelSize(15);
    musicLayout->addWidget(musicDesc);
    musicLayout->addStretch();
    musicLayout->addWidget(clearMusicBtn);
    connect(clearMusicBtn, &ElaPushButton::clicked, this, [=]() {
        // 只清歌单记录，不动磁盘上的音频原文件。
        // 歌单已并入统一库 foolchat.db，这里删表内容而不是删文件。
        if (LocalDB::instance()->open()) {
            QSqlQuery musicQuery(LocalDB::instance()->database());
            musicQuery.exec(QStringLiteral("DELETE FROM songs"));
        }
        ADDMSG(ElaMessageBarType::Top, "音乐库已清理（音频原文件未动）", this, 1);
    });

    // 数据管理：清理登录历史
    ElaText* dataText = new ElaText("数据管理", this);
    dataText->setWordWrap(false);
    dataText->setTextPixelSize(18);

    ElaPushButton* clearHistoryBtn = new ElaPushButton("清理登录历史", this);
    clearHistoryBtn->setFixedHeight(38);
    clearHistoryBtn->setMinimumWidth(140);
    ElaScrollPageArea* dataArea = new ElaScrollPageArea(this);
    QHBoxLayout* dataLayout = new QHBoxLayout(dataArea);
    ElaText* dataDesc = new ElaText("登录历史（账号与记住的密码）", this);
    dataDesc->setWordWrap(false);
    dataDesc->setTextPixelSize(15);
    dataLayout->addWidget(dataDesc);
    dataLayout->addStretch();
    dataLayout->addWidget(clearHistoryBtn);
    connect(clearHistoryBtn, &ElaPushButton::clicked, this, [=]() {
        QSettings settings(AppPaths::accountsFile(), QSettings::IniFormat);
        settings.remove("accounts");
        settings.remove("last_user");
        ADDMSG(ElaMessageBarType::Top, "登录历史已清理", this, 1);
    });

    // ---- 账号页：个人资料 ----
    ElaText* profileT = new ElaText("个人信息", this);
    profileT->setWordWrap(false);
    profileT->setTextPixelSize(18);

    ElaScrollPageArea* profileArea = new ElaScrollPageArea(this);
    QHBoxLayout* profileLayout = new QHBoxLayout(profileArea);
    ElaText* profileText = new ElaText("个人资料", this);
    profileText->setWordWrap(false);
    profileText->setTextPixelSize(15);
    ElaPushButton* editProfileBtn = new ElaPushButton("编辑资料", this);
    editProfileBtn->setFixedHeight(38);
    editProfileBtn->setMinimumWidth(112);
    connect(editProfileBtn, &ElaPushButton::clicked, this, [this]() {
        auto* dlg = new EditProfileDlg(this->window());
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->show();
    });
    profileLayout->addWidget(profileText);
    profileLayout->addStretch();
    profileLayout->addWidget(editProfileBtn);

    // ============ 【装配阶段】左侧分类导航 + 各页布局 ============
    // 设置项已经 30+ 条，单列长滚动很难找东西，这里拆成若干个分类页。
    // 页头显示「设置」大字，与插件中心、天气等页面一致
    setTitleVisible(true);
    QWidget* centralWidget = new QWidget(this);
    centralWidget->setWindowTitle("设置");
    centralWidget->setAttribute(Qt::WA_StyledBackground, false);

    auto* rootRow = new QHBoxLayout(centralWidget);
    rootRow->setContentsMargins(0, 0, 0, 0);
    rootRow->setSpacing(0);

    // 左：分类列表
    _sectionList = new QListWidget(centralWidget);
    _sectionList->setObjectName("setting_section_list");
    _sectionList->setFixedWidth(120);
    _sectionList->setFrameShape(QFrame::NoFrame);
    _sectionList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    _sectionList->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    _sectionList->setSelectionMode(QAbstractItemView::SingleSelection);
    _sectionList->setFocusPolicy(Qt::NoFocus);
    // 这里不能用 ListItemDelegate：它重写 paint() 且不调基类（只画背景），
    // 是给 setItemWidget 挂自定义控件的列表用的。这个列表是纯文字条目，
    // 用委托会导致文字永远不绘制 → 条目变成空白条。改用 QSS 画背景。
    // 文字色跟随主题：qss 里不能写死，否则暗色下是深灰压在深底上
    auto applySectionListColor = [this]() {
        const QColor text = ElaThemeColor(eTheme->getThemeMode(), BasicText);
        const QColor hover = ElaThemeColor(eTheme->getThemeMode(), BasicHover);
        const QColor sel = ElaThemeColor(eTheme->getThemeMode(), BasicSelectedAlpha);
        _sectionList->setStyleSheet(
            QStringLiteral(
                "QListWidget#setting_section_list { background: transparent;"
                " border: none; outline: none; padding: 8px 6px; font-size: 13px; }"
                "QListWidget#setting_section_list::item {"
                " border: none; outline: none; padding-left: 14px;"
                " border-radius: 6px; color: %1; }"
                "QListWidget#setting_section_list::item:hover { background: %2; }"
                "QListWidget#setting_section_list::item:selected {"
                " background: %3; color: %1; border-radius: 6px; }")
                .arg(text.name(), hover.name(), sel.name()));
    };
    applySectionListColor();
    connect(eTheme, &ElaTheme::themeModeChanged, _sectionList, applySectionListColor);
    rootRow->addWidget(_sectionList);

    // 左右之间的竖分割线：明确"导航 / 内容"两块的分界
    auto* vLine = new QFrame(centralWidget);
    vLine->setObjectName("setting_section_divider");
    vLine->setFixedWidth(1);
    vLine->setFrameShape(QFrame::NoFrame);
    vLine->setAttribute(Qt::WA_StyledBackground, true);
    auto applyDividerColor = [vLine]() {
        const QColor c = ElaThemeColor(eTheme->getThemeMode(), BasicHemline);
        vLine->setStyleSheet(
            QStringLiteral("QFrame#setting_section_divider { background: %1; border: none; }")
                .arg(c.name()));
    };
    applyDividerColor();
    connect(eTheme, &ElaTheme::themeModeChanged, vLine, applyDividerColor);
    rootRow->addWidget(vLine);

    // 右：分类内容栈
    // Ignored 水平策略：允许栈被压缩到可用宽度以下，
    // 否则内部控件的最小宽度会把整个右侧撑出窗口 → 内容被裁
    _sectionStack = new QStackedWidget(centralWidget);
    _sectionStack->setAttribute(Qt::WA_StyledBackground, false);
    _sectionStack->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    _sectionStack->setMinimumWidth(0);
    rootRow->addWidget(_sectionStack, 1);

    // 每个分类页用普通 QScrollArea。
    // 不能再用 ElaScrollPage：外层 addCentralWidget 已经套了一层滚动区，
    // 内层再套会让宽度按内层的 viewport 算，右侧内容被裁掉、间距也被压缩。
    auto makeSectionPage = [this](const QString& title, const QString& iconKey) {
        Q_UNUSED(title);
        Q_UNUSED(iconKey);
        auto* page = new ElaScrollArea(this);
        page->setWidgetResizable(true);
        // 不允许横向滚动：内容宽度由 setWidgetResizable 自适应视口。
        // 若这里允许横向滚动，内容会按 sizeHint 撑出视口 → 右侧被裁。
        page->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        page->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        page->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        page->setStyleSheet("ElaScrollArea { background: transparent; border: none; }");
        page->viewport()->setStyleSheet("background: transparent;");

        auto* host = new QWidget();
        host->setObjectName("setting_section_host");
        host->setAttribute(Qt::WA_StyledBackground, false);
        auto* lay = new QVBoxLayout(host);
        // 左边留白稍大：和分割线拉开距离，避免内容贴线
        lay->setContentsMargins(32, 20, 32, 28);
        lay->setSpacing(0);
        page->setWidget(host);
        return qMakePair(page, lay);
    };

    // 各分类页容器（按需填充）
    const auto pageProfile = makeSectionPage("账号", "User");
    const auto pageAppearance = makeSectionPage("外观", "Palette");
    const auto pageFeature = makeSectionPage("功能", "Gear");
    const auto pageAi = makeSectionPage("AI", "Robot");
    const auto pageData = makeSectionPage("数据", "Database");
    const auto pageShortcut = makeSectionPage("快捷键", "Keyboard");
    const auto pageAdvanced = makeSectionPage("高级", "Wrench");

    QVBoxLayout* profileLayout2 = pageProfile.second;
    QVBoxLayout* appearanceLayout = pageAppearance.second;
    QVBoxLayout* featureLayout = pageFeature.second;
    QVBoxLayout* aiLayout = pageAi.second;
    QVBoxLayout* dataSectionLayout = pageData.second;
    QVBoxLayout* shortcutLayoutTarget = pageShortcut.second;
    QVBoxLayout* advancedLayout = pageAdvanced.second;

    // 加入栈并建立左侧导航项
    struct SectionEntry { const char* name; QWidget* page; };
    const QList<SectionEntry> sections = {
        {"账号", pageProfile.first},
        {"外观", pageAppearance.first},
        {"功能", pageFeature.first},
        {"AI", pageAi.first},
        {"数据", pageData.first},
        {"快捷键", pageShortcut.first},
        {"高级", pageAdvanced.first},
    };
    // 快捷键分类归快捷键插件管：没启用插件时整项不出现
    auto shortcutPluginEnabled = []() {
        for (const PluginManifest& m : PluginMgr::GetInstance()->plugins()) {
            if (m.type == PluginType::Shortcut && m.enabled) {
                return true;
            }
        }
        return false;
    };

    // 快捷键分类归快捷键插件管：插件没启用时**根本不建这一项和这一页**。
    // 之前用 setHidden 隐藏，列表项仍占行号、文字也还显示，等于没藏。
    const bool shortcutOn = shortcutPluginEnabled();
    for (const SectionEntry& e : sections) {
        // 用 QString::fromUtf8 会因源文件编码差异匹配失败（MSVC 下窄字符串字面量
        // 可能被当成 GBK），这里直接比较 QWidget 指针最可靠
        const bool isShortcutSection = (e.page == pageShortcut.first);
        if (isShortcutSection && !shortcutOn) {
            continue;
        }
        const QString name = QString::fromUtf8(e.name);
        _sectionStack->addWidget(e.page);
        auto* item = new QListWidgetItem(name, _sectionList);
        // 宽度取列表实际宽度：给 0 会让条目没有文字空间，显示成空白条
        item->setSizeHint(QSize(_sectionList->width() > 0 ? _sectionList->width() : 168, 40));
        item->setTextAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    }

    // 运行期启停插件：重建整个分类列表最可靠（列表项与栈页索引必须严格对应）
    connect(PluginMgr::GetInstance().get(), &PluginMgr::sigPluginEnabledChanged,
            this, [this](const QString&) {
        // 插件启停会触发页面重建，这里只提示用户重启后生效，
        // 避免在信号栈里动导航结构导致崩溃
        const bool on = [this]() {
            for (const PluginManifest& m : PluginMgr::GetInstance()->plugins()) {
                if (m.type == PluginType::Shortcut && m.enabled) {
                    return true;
                }
            }
            return false;
        }();
        if (on != _shortcutSectionVisible) {
            _shortcutSectionVisible = on;
            ADDMSG(ElaMessageBarType::Top, "快捷键设置将在下次打开设置页时生效", this, 2, 2500);
        }
    });
    _shortcutSectionVisible = shortcutOn;
    _sectionList->setCurrentRow(0);
    connect(_sectionList, &QListWidget::currentRowChanged, _sectionStack,
            &QStackedWidget::setCurrentIndex);

    // 兼容原有代码：centerLayout 指向外观页的内容列（原先大部分设置都在这里）
    QVBoxLayout* centerLayout = appearanceLayout;
    // ---- 账号页装配 ----
    profileLayout2->addSpacing(10);
    profileLayout2->addWidget(profileT);
    profileLayout2->addSpacing(10);
    profileLayout2->addWidget(profileArea);
    profileLayout2->addSpacing(25);
    profileLayout2->addWidget(otherText);
    profileLayout2->addSpacing(10);
    profileLayout2->addWidget(otherArea);
    profileLayout2->addStretch();

    // ---- 外观页装配：主题 / 窗口效果 / 壁纸 / 导航 ----
    centerLayout->addSpacing(10);
    centerLayout->addWidget(themeText);
    centerLayout->addSpacing(10);
    centerLayout->addWidget(themeSwitchArea);
    centerLayout->addSpacing(10);
    centerLayout->addWidget(themeStyleArea);
    centerLayout->addSpacing(10);
    centerLayout->addWidget(bubbleStyleArea);
    centerLayout->addSpacing(15);
    centerLayout->addWidget(micaSwitchArea);
    centerLayout->addSpacing(10);
    centerLayout->addWidget(windowPaintText);
    centerLayout->addSpacing(10);
    centerLayout->addWidget(windowPaintModeArea);
    centerLayout->addSpacing(10);
    // 壁纸来源整行由壁纸源插件提供：用容器承载，插件变更时可即时重建
    _imageSourceHost = new QWidget(this);
    _imageSourceHostLayout = new QVBoxLayout(_imageSourceHost);
    _imageSourceHostLayout->setContentsMargins(0, 0, 0, 0);
    _imageSourceHostLayout->setSpacing(0);
    centerLayout->addWidget(_imageSourceHost);
    centerLayout->addSpacing(10);
    rebuildImageSourceRow();

    // 插件启用状态变化时即时重建壁纸来源行，无需重启
    // 用 UniqueConnection 防止重复连接导致一次信号触发多次重建
    connect(PluginMgr::GetInstance().get(), &PluginMgr::sigPluginEnabledChanged,
            this, [this](const QString&) { rebuildImageSourceRow(); });
    centerLayout->addWidget(wallpaperAlphaArea);
    centerLayout->addSpacing(10);
    centerLayout->addWidget(windowOpacityArea);
    centerLayout->addSpacing(15);
    centerLayout->addWidget(navigationText);
    centerLayout->addSpacing(10);
    centerLayout->addWidget(displayModeArea);
    centerLayout->addSpacing(15);
    centerLayout->addWidget(stackSwitchModeArea);
    centerLayout->addStretch();

    // ===== 功能页：隐藏用户卡片 / 通知 / 字体 =====
    featureLayout->addSpacing(10);
    featureLayout->addWidget(functionText);
    featureLayout->addSpacing(10);
    featureLayout->addWidget(userCardSwitchArea);
    featureLayout->addSpacing(15);
    featureLayout->addWidget(generalText);
    featureLayout->addSpacing(10);
    featureLayout->addWidget(fontArea);
    featureLayout->addSpacing(15);
    featureLayout->addWidget(notifyArea);
    featureLayout->addSpacing(15);
    featureLayout->addWidget(updateArea);
    featureLayout->addStretch();

    // ===== AI 页 =====
    aiLayout->addSpacing(10);
    aiLayout->addWidget(aiText);
    aiLayout->addSpacing(10);
    aiLayout->addWidget(aiUrlArea);
    aiLayout->addSpacing(15);
    aiLayout->addWidget(aiModelArea);
    aiLayout->addSpacing(15);
    aiLayout->addWidget(aiKeyArea);
    aiLayout->addSpacing(10);
    aiLayout->addWidget(aiSaveArea);
    aiLayout->addStretch();

    // ===== 数据页：存储 / 音乐缓存 / 数据管理 =====
    dataSectionLayout->addSpacing(10);
    dataSectionLayout->addWidget(storageText);
    dataSectionLayout->addSpacing(10);
    dataSectionLayout->addWidget(storageArea);
    dataSectionLayout->addSpacing(10);
    dataSectionLayout->addWidget(musicArea);
    dataSectionLayout->addSpacing(28);   // 数据管理是新的一组，拉开距离
    dataSectionLayout->addWidget(dataText);
    dataSectionLayout->addSpacing(10);
    dataSectionLayout->addWidget(dataArea);
    dataSectionLayout->addSpacing(28);

    // ——— 配置与数据目录（开发者模式可见）———
    // 这些路径是给调试/排障用的，普通用户不需要看见
    auto* pathHost = new QWidget(this);
    auto* pathHostLayout = new QVBoxLayout(pathHost);
    pathHostLayout->setContentsMargins(0, 0, 0, 0);
    pathHostLayout->setSpacing(0);

    ElaText* pathTitle = new ElaText("目录位置", pathHost);
    pathTitle->setWordWrap(false);
    pathTitle->setTextPixelSize(18);
    pathHostLayout->addWidget(pathTitle);
    pathHostLayout->addSpacing(10);

    // changeKind: 0=不可改（配置文件），1=可改数据目录，2=可改插件目录
    auto makePathRow = [this, pathHost](const QString& label, const QString& path,
                                        bool isDir, int changeKind) {
        auto* area = new ElaScrollPageArea(pathHost);
        auto* row = new QHBoxLayout(area);
        ElaText* name = new ElaText(label, area);
        name->setWordWrap(false);
        name->setTextPixelSize(15);
        row->addWidget(name);
        row->addSpacing(12);

        // 路径只读展示，长路径靠 elide 截断，完整值挂在 tooltip
        auto* pathText = new ElaText(area);
        pathText->setTextPixelSize(12);
        pathText->setWordWrap(false);
        // 用 ElaToolTip 而不是原生 setToolTip：后者是顶层无边框窗，
        // 在壁纸/深色环境下常被渲染成纯黑方块
        auto* pathTip = new ElaToolTip(pathText);
        pathTip->setToolTip(path);
        const QFontMetrics fm(pathText->font());
        pathText->setText(fm.elidedText(path, Qt::ElideMiddle, 380));
        row->addWidget(pathText);
        row->addStretch();

        auto* openBtn = new ElaPushButton("打开", area);
        openBtn->setElaIcon(ElaIconType::FolderOpen);
        openBtn->setFixedWidth(80);
        connect(openBtn, &ElaPushButton::clicked, this, [path, isDir]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(isDir ? path : QFileInfo(path).path()));
        });
        row->addWidget(openBtn);

        if (changeKind != 0) {
            auto* changeBtn = new ElaPushButton("更改", area);
            changeBtn->setElaIcon(ElaIconType::FolderTree);
            changeBtn->setFixedWidth(80);
            auto* changeTip = new ElaToolTip(changeBtn);
            changeTip->setToolTip(QStringLiteral("更改目录位置，重启后生效"));
            connect(changeBtn, &ElaPushButton::clicked, this,
                    [this, label, path, changeKind]() {
                const QString picked = QFileDialog::getExistingDirectory(
                    this, QStringLiteral("选择%1").arg(label), path);
                if (picked.isEmpty()) {
                    return;
                }
                const QString target = QDir::cleanPath(picked);
                if (target == QDir::cleanPath(path)) {
                    return;
                }

                // 问用户要不要把现有内容搬过去
                auto* dlg = new ElaContentDialog(this->window());
                dlg->setAttribute(Qt::WA_DeleteOnClose);
                dlg->setLeftButtonText("取消");
                dlg->setMiddleButtonText("不搬移");
                dlg->setRightButtonText("搬移过去");

                auto* box = new QWidget(dlg);
                auto* boxLayout = new QVBoxLayout(box);
                boxLayout->setContentsMargins(20, 24, 20, 10);
                boxLayout->setSpacing(10);
                auto* title = new ElaText(QStringLiteral("更改%1").arg(label), box);
                title->setTextPixelSize(18);
                auto* body = new ElaText(
                    QStringLiteral("新位置：%1\n\n"
                                   "是否把现有内容复制到新位置？\n"
                                   "（同名文件不会被覆盖；复制不会删除原目录）")
                        .arg(target),
                    box);
                body->setWordWrap(true);
                body->setTextPixelSize(13);
                boxLayout->addWidget(title);
                boxLayout->addWidget(body);
                boxLayout->addStretch();
                dlg->setCentralWidget(box);

                connect(dlg, &ElaContentDialog::middleButtonClicked, dlg, [this, changeKind, target]() {
                    applyPathChange(changeKind, target, false);
                });
                connect(dlg, &ElaContentDialog::rightButtonClicked, dlg, [this, changeKind, target]() {
                    applyPathChange(changeKind, target, true);
                });
                dlg->show();
            });
            row->addSpacing(6);
            row->addWidget(changeBtn);
        }
        return area;
    };

    pathHostLayout->addWidget(
        makePathRow("配置文件", AppPaths::configFile(), false, 0));
    pathHostLayout->addSpacing(6);
    pathHostLayout->addWidget(
        makePathRow("插件目录", AppPaths::pluginsDir(), true, 2));
    pathHostLayout->addSpacing(6);
    pathHostLayout->addWidget(
        makePathRow("用户数据", AppPaths::dataDir(), true, 1));

    {
        QSettings s(AppPaths::uiSettingsFile(), QSettings::IniFormat);
        pathHost->setVisible(s.value("pluginDevMode", false).toBool());
    }
    dataSectionLayout->addWidget(pathHost);
    dataSectionLayout->addStretch();
    // 高级页的开关要能立即控制这块显隐，通过动态属性把它传过去
    _devModeTargets.append(pathHost);

    // ——— 快捷键配置（由 shortcut 插件控制，未启用则整区不显示）———
    _shortcutHost = new QWidget(this);
    auto* shortcutHostLayout = new QVBoxLayout(_shortcutHost);
    shortcutHostLayout->setContentsMargins(0, 0, 0, 0);
    shortcutHostLayout->setSpacing(0);

    auto* shortcutTitle = new ElaText("快捷键设置", _shortcutHost);
    shortcutTitle->setWordWrap(false);
    shortcutTitle->setTextPixelSize(18);
    shortcutHostLayout->addWidget(shortcutTitle);
    shortcutHostLayout->addSpacing(10);

    for (const ShortcutAction& a : ShortcutSettings::actions()) {
        auto* scArea = new ElaScrollPageArea(_shortcutHost);
        auto* scRow = new QHBoxLayout(scArea);
        auto* scLabel = new ElaText(a.label, _shortcutHost);
        scLabel->setWordWrap(false);
        scLabel->setTextPixelSize(15);
        scRow->addWidget(scLabel);
        scRow->addStretch();

        // 自定义绑定控件：点击弹出带组合键支持的捕获对话框
        auto* binder = new ShortcutBinderWidget(ShortcutSettings::keysFor(a.key), _shortcutHost);
        binder->setFixedHeight(34);
        binder->setMinimumWidth(160);
        binder->setProperty("configKey", a.key);
        _shortcutBinders.append(binder);

        const QString configKey = a.key;
        connect(binder, &ShortcutBinderWidget::keysChanged, this,
                [this, configKey](const QString& text) {
            ShortcutSettings::setKeys(configKey, text);
            if (auto* mgr = ShortcutPluginMgr::instance()) {
                mgr->install(mgr->hostWidget());
            }
            ADDMSG(ElaMessageBarType::Top,
                   text.isEmpty() ? QStringLiteral("已取消该快捷键绑定")
                                  : QStringLiteral("快捷键已更新为 %1").arg(text),
                   this, 1, 1500);
        });

        scRow->addWidget(binder);
        shortcutHostLayout->addWidget(scArea);
        shortcutHostLayout->addSpacing(6);
    }

    auto* resetScBtn = new ElaPushButton("恢复默认快捷键", _shortcutHost);
    resetScBtn->setFixedHeight(38);
    resetScBtn->setMinimumWidth(140);
    auto* resetScArea = new ElaScrollPageArea(_shortcutHost);
    auto* resetScRow = new QHBoxLayout(resetScArea);
    auto* resetScText = new ElaText("恢复为出厂默认按键", _shortcutHost);
    resetScText->setWordWrap(false);
    resetScText->setTextPixelSize(15);
    resetScRow->addWidget(resetScText);
    resetScRow->addStretch();
    resetScRow->addWidget(resetScBtn);
    connect(resetScBtn, &ElaPushButton::clicked, this, [this]() {
        ShortcutSettings::resetToDefaults();
        // 刷新每个 binder 的显示，否则界面看起来毫无变化
        for (auto* w : _shortcutBinders) {
            if (w == nullptr) {
                continue;
            }
            const QString key = w->property("configKey").toString();
            if (auto* binder = qobject_cast<ShortcutBinderWidget*>(w)) {
                binder->setKeys(ShortcutSettings::keysFor(key));
            }
        }
        if (auto* mgr = ShortcutPluginMgr::instance()) {
            mgr->install(mgr->hostWidget());
        }
        ADDMSG(ElaMessageBarType::Top, "已恢复默认快捷键", this, 1, 2500);
    });
    shortcutHostLayout->addWidget(resetScArea);

    shortcutLayoutTarget->addSpacing(10);
    shortcutLayoutTarget->addWidget(_shortcutHost);
    shortcutLayoutTarget->addStretch();

    // 按插件状态控制该区可见性
    auto refreshShortcutVisibility = [this]() {
        if (_shortcutHost == nullptr) {
            return;
        }
        bool enabled = false;
        auto mgr = PluginMgr::GetInstance();
        for (const PluginManifest& m : mgr->plugins()) {
            if (m.type == PluginType::Shortcut && m.enabled) {
                enabled = true;
                break;
            }
        }
        _shortcutHost->setVisible(enabled);
    };
    refreshShortcutVisibility();
    connect(PluginMgr::GetInstance().get(), &PluginMgr::sigPluginEnabledChanged,
            this, [refreshShortcutVisibility](const QString&) { refreshShortcutVisibility(); });

    // ——— 高级页：开发者模式 ———
    // 从插件中心移过来：导入插件/打开插件目录属于开发调试能力，
    // 不该出现在日常使用的插件列表页
    {
        ElaText* devTitle = new ElaText("插件开发", advancedLayout ? advancedLayout->parentWidget() : this);
        devTitle->setWordWrap(false);
        devTitle->setTextPixelSize(18);
        advancedLayout->addWidget(devTitle);
        advancedLayout->addSpacing(10);

        ElaScrollPageArea* devArea = new ElaScrollPageArea(this);
        QHBoxLayout* devRow = new QHBoxLayout(devArea);
        ElaText* devLabel = new ElaText("开发者模式", devArea);
        devLabel->setWordWrap(false);
        devLabel->setTextPixelSize(15);
        devRow->addWidget(devLabel);
        devRow->addStretch();

        auto* devSwitch = new ElaToggleSwitch(devArea);
        auto* devSwitchTip = new ElaToolTip(devSwitch);
        devSwitchTip->setToolTip(QStringLiteral("开启后，插件中心显示「导入插件」与「打开插件目录」"));
        QSettings devSettings(AppPaths::uiSettingsFile(), QSettings::IniFormat);
        devSwitch->setIsToggled(devSettings.value("pluginDevMode", false).toBool());
        connect(devSwitch, &ElaToggleSwitch::toggled, this, [this](bool on) {
            QSettings s(AppPaths::uiSettingsFile(), QSettings::IniFormat);
            s.setValue("pluginDevMode", on);
            s.sync();
            // 数据页的「目录位置」区块跟随开关即时显隐
            for (QWidget* w : _devModeTargets) {
                if (w != nullptr) {
                    w->setVisible(on);
                }
            }
        });
        devRow->addWidget(devSwitch);
        advancedLayout->addWidget(devArea);
        advancedLayout->addSpacing(6);

        ElaText* devHint = new ElaText(
            "开启后可在插件中心导入本地插件、打开插件目录。插件目录位于程序安装目录下的 plugins/。",
            advancedLayout->parentWidget());
        devHint->setWordWrap(true);
        devHint->setTextPixelSize(12);
        advancedLayout->addWidget(devHint);
        advancedLayout->addStretch();
    }

    centerLayout->addStretch();

    // 恢复上次会话的界面偏好（setChecked/setCurrentIndex 触发既有信号自动生效）
    QSettings uiSettings(AppPaths::uiSettingsFile(), QSettings::IniFormat);
    // setCurrentIndex 在值未变时不发 currentIndexChanged，
    // 而 main() 里已经把主题设成了保存值，这里只需同步下拉框显示，
    // 不再依赖信号去改主题（否则会形成「下拉框说夜间、实际是亮色」的不一致）
    {
        const int savedTheme = uiSettings.value("theme", 0).toInt();
        _themeComboBox->blockSignals(true);
        _themeComboBox->setCurrentIndex(savedTheme);
        _themeComboBox->blockSignals(false);
    }
    // 加好友策略以服务端为准（登录时带回）
    _otherComboBox->setCurrentIndex(UserMgr::GetInstance()->GetAddPolicy());
    // 只有用户主动设置过字体才应用，否则保持 Qt 默认字体
    if (uiSettings.contains("fontSize")) {
        fontSizeCombo->setCurrentIndex(uiSettings.value("fontSize").toInt());
    }
    // 消息通知默认开：仅当用户显式关过才恢复为关
    notifySwitch->setIsToggled(uiSettings.value("notifyOn", true).toBool());
    if (uiSettings.value("userCard", false).toBool()) {
        _userCardSwitchButton->setIsToggled(true);
        // setter 不保证发信号，显式应用一次
        window->setUserInfoCardVisible(false);
    }
    if (uiSettings.value("paintMode", 0).toInt() == 1) {
        _windowPixmapButton->setChecked(true);
    }
    int navMode = uiSettings.value("navMode", 3).toInt();
    if (navMode == 0) {
        _minimumButton->setChecked(true);
    }
    else if (navMode == 1) {
        _compactButton->setChecked(true);
    }
    else if (navMode == 2) {
        _maximumButton->setChecked(true);
    }
    int stackMode = uiSettings.value("stackMode", 1).toInt();
    if (stackMode == 0) {
        _noneButton->setChecked(true);
    }
    else if (stackMode == 2) {
        _scaleButton->setChecked(true);
    }
    else if (stackMode == 3) {
        _flipButton->setChecked(true);
    }
    else if (stackMode == 4) {
        _blurButton->setChecked(true);
    }
    int displayMode = uiSettings.value("displayMode", 0).toInt();
    if (displayMode == 1) {
        _elaMicaButton->setChecked(true);
    }
#ifdef Q_OS_WIN
    else if (displayMode == 2) {
        _micaButton->setChecked(true);
    }
    else if (displayMode == 3) {
        _micaAltButton->setChecked(true);
    }
    else if (displayMode == 4) {
        _acrylicButton->setChecked(true);
    }
    else if (displayMode == 5) {
        _dwmBlurnormalButton->setChecked(true);
    }
#endif

    // isWidgetResizeable=true：让外层滚动区把 centralWidget 拉伸到视口宽，
    // 否则分栏容器只按 sizeHint 排布，右侧内容会被裁掉一截。
    addCentralWidget(centralWidget, true, true, 0);

    // 设置页自己就是左右分栏，右侧每页各有滚动区，外层不需要再滚。
    // 关掉外层滚动区可以避免它和内容抢宽度（表现为右侧被裁掉一截）。
    for (ElaScrollArea* area : findChildren<ElaScrollArea*>(QString(), Qt::FindDirectChildrenOnly)) {
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
}

QString F_Setting::loadImageSource()
{
    QSettings settings(AppPaths::uiSettingsFile(),
                       QSettings::IniFormat);
    const QString id = settings.value("wallpaper/source").toString();
    return id.isEmpty() ? ImageSources::defaultId() : id;
}

void F_Setting::saveImageSource(const QString& sourceId)
{
    saveUiSettings("wallpaper/source", sourceId);
}

void F_Setting::rebuildImageSourceRow()
{
    if (_imageSourceHostLayout == nullptr || _rebuildingSourceRow) {
        return;
    }
    // 重建期间 blockSignals 会触发 radio toggled，用标记防止递归
    _rebuildingSourceRow = true;
    struct Guard {
        bool& flag;
        ~Guard() { flag = false; }
    } guard{_rebuildingSourceRow};
    // 清空旧行
    while (QLayoutItem* item = _imageSourceHostLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }
    _providerRadios.clear();
    _sourceGroup = nullptr;

    if (ImageSources::providers().isEmpty()) {
        _imageSourceHost->setVisible(false);
        return;
    }
    _imageSourceHost->setVisible(true);
    _imageSourceHostLayout->addWidget(buildImageSourceRow());
}

QWidget* F_Setting::buildImageSourceRow()
{
    auto* area = new ElaScrollPageArea(this);
    auto* row = new QHBoxLayout(area);

    // 左侧：标题 + 描述
    auto* infoCol = new QVBoxLayout();
    infoCol->setSpacing(2);
    auto* title = new ElaText("壁纸来源", 15, area);
    title->setWordWrap(false);
    auto* desc = new ElaText("选择图片来源，只下载图片本身。更多图片接口在插件市场开启~", 12, area);
    desc->setWordWrap(false);
    infoCol->addWidget(title);
    infoCol->addWidget(desc);
    row->addLayout(infoCol, 1);

    _refreshButton = new ElaPushButton("换一张", area);
    _refreshButton->setFixedHeight(34);
    _refreshButton->setFixedWidth(96);

    // 右侧：提供商单选，内置三家 + 已启用的壁纸源插件，统一动态生成
    _sourceGroup = new QButtonGroup(this);
    _sourceGroup->setExclusive(true);
    _providerRadios.clear();

    const QStringList providers = ImageSources::providers();
    const ImageSource saved = ImageSources::find(loadImageSource());
    _uapisCategoryId = (saved.provider == QLatin1String("uapis")) ? saved.id
                                                                  : ImageSources::defaultId();
    _alcyCategoryId = (saved.provider == QLatin1String("Alcy")) ? saved.id
                                                                : QStringLiteral("alcy.pc");

    for (const QString& provider : providers) {
        auto* radio = new ElaRadioButton(provider, area);
        radio->setCursor(Qt::PointingHandCursor);
        _sourceGroup->addButton(radio);
        _providerRadios.insert(provider, radio);
        row->addWidget(radio);
        row->addSpacing(8);

        if (provider == saved.provider) {
            radio->setChecked(true);
        }

        connect(radio, &QRadioButton::toggled, this, [this, provider](bool checked) {
            if (!checked) {
                return;
            }
            const QVector<ImageSource> items = ImageSources::byProvider(provider);
            if (items.isEmpty()) {
                return;
            }
            // 只有一个条目的提供商（如 LoliAPI）直接应用，无需选分类
            if (items.size() == 1) {
                saveImageSource(items.first().id);
                fetchWallpaperFromSource(items.first().id, _refreshButton);
                return;
            }
            showCategoryPopup(provider);
        });
    }

    row->addWidget(_refreshButton);

    connect(_refreshButton, &ElaPushButton::clicked, this, [this]() {
        _windowPixmapButton->setChecked(true);
        fetchWallpaperFromSource(loadImageSource(), _refreshButton);
    });

    return area;
}

void F_Setting::showCategoryPopup(const QString& provider)
{
    // 用 ElaDialog 自建内容与按钮行：ElaContentDialog 无法隐藏中间按钮，会留一个空按钮位
    auto* dlg = new ElaDialog(this->window());
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(QStringLiteral("选择 %1 图片分类").arg(provider));
    dlg->setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    dlg->resize(520, 260);

    auto* root = new QVBoxLayout(dlg);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(16);

    auto* tip = new ElaText(QStringLiteral("选择 %1 图片分类").arg(provider), 15, dlg);
    tip->setWordWrap(false);
    root->addWidget(tip);

    auto* combo = new ElaComboBox(dlg);
    const QVector<ImageSource> list = ImageSources::byProvider(provider);
    QStringList names;
    for (const ImageSource& s : list) {
        names << s.name;
    }
    combo->addItems(names);

    // 恢复该类目下上次的选择
    const ImageSource saved = ImageSources::find(loadImageSource());
    const QString lastId = (provider == QLatin1String("uapis")) ? _uapisCategoryId : _alcyCategoryId;
    int savedIndex = 0;
    for (int i = 0; i < list.size(); ++i) {
        if (list.at(i).id == saved.id || list.at(i).id == lastId) {
            savedIndex = i;
            break;
        }
    }
    combo->setCurrentIndex(savedIndex);
    root->addWidget(combo);
    root->addStretch();

    // 只放「取消」「确定」两个按钮，居右排列
    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();

    auto* cancelBtn = new ElaPushButton("取消", dlg);
    cancelBtn->setFixedSize(100, 36);
    btnRow->addWidget(cancelBtn);

    auto* okBtn = new ElaPushButton("确定", dlg);
    okBtn->setFixedSize(100, 36);
    btnRow->addWidget(okBtn);

    root->addLayout(btnRow);

    connect(cancelBtn, &ElaPushButton::clicked, this, [this, dlg]() {
        // 取消时恢复原有选择，避免出现「选中但没选分类」的悬空状态
        const ImageSource current = ImageSources::find(loadImageSource());
        for (auto it = _providerRadios.begin(); it != _providerRadios.end(); ++it) {
            it.value()->blockSignals(true);
            it.value()->setChecked(it.key() == current.provider);
            it.value()->blockSignals(false);
        }
        dlg->close();
    });

    connect(okBtn, &ElaPushButton::clicked, this, [this, combo, list, dlg, provider]() {
        const int idx = combo->currentIndex();
        if (idx < 0 || idx >= list.size()) {
            dlg->close();
            return;
        }
        const ImageSource picked = list.at(idx);
        if (provider == QLatin1String("uapis")) {
            _uapisCategoryId = picked.id;
        } else {
            _alcyCategoryId = picked.id;
        }
        saveImageSource(picked.id);
        fetchWallpaperFromSource(picked.id, _refreshButton);
        dlg->close();
    });

    dlg->show();
    const QRect hostRect = this->window()->geometry();
    dlg->move(hostRect.center() - dlg->rect().center());
}

void F_Setting::setRefreshBusy(bool busy)
{
    if (_refreshButton == nullptr) {
        return;
    }
    _refreshButton->setEnabled(!busy);
    _refreshButton->setText(busy ? "刷新中..." : "换一张");
}

void F_Setting::fetchWallpaperFromSource(const QString& sourceId, QWidget* feedbackHost)
{

    ElaWindow* window = _hostWindow;
    if (window == nullptr) {
        LOG_ERROR("[wallpaper] host window is null");
        ADDMSG(ElaMessageBarType::Top, "无法获取主窗口", feedbackHost, 0, 2500);
        return;
    }
    const ImageSource source = ImageSources::find(sourceId);
    if (source.url.isEmpty()) {
        ADDMSG(ElaMessageBarType::Top, "该图源地址为空", feedbackHost, 0, 2500);
        return;
    }

    QPointer<ElaWindow> win = window;
    QPointer<QWidget> host = feedbackHost;
    QPointer<F_Setting> self = this;

    setRefreshBusy(true);

    ranImg::instance()->getByUrlAsync(source.url, [win, host, self, source](QPixmap img) {
        if (self.isNull()) {
            LOG_WARN("[wallpaper] F_Setting destroyed, skip");
            return;
        }
        self->setRefreshBusy(false);
        if (win.isNull()) {
            return;
        }
        if (img.isNull()) {
            ADDMSG(ElaMessageBarType::Top,
                   QStringLiteral("「%1」获取失败，已保留原壁纸").arg(source.name), host, 0, 3000);
            return;
        }
        img.save(WallpaperFile("wallpaper.jpg"), nullptr, 95);
        // 清缓存，下次拖动透明度滑块读到新图
        self->_wallpaperCacheLoaded = false;
        win->setWindowPixmap(ElaThemeType::Light, ComposeWallpaper(img, ElaThemeType::Light));
        win->setWindowPixmap(ElaThemeType::Dark, ComposeWallpaper(img, ElaThemeType::Dark));
        win->update();
        ADDMSG(ElaMessageBarType::Top,
               QStringLiteral("已切换到「%1」").arg(source.name), host, 1, 2000);
    });
}

// 应用目录更改：changeKind 1=数据目录 2=插件目录。
// 只写 paths.ini（+ 可选迁移），真正的生效要重启。
void F_Setting::applyPathChange(int changeKind, const QString& target, bool migrate)
{
    const QString from = (changeKind == 1) ? AppPaths::dataDir() : AppPaths::pluginsDir();
    const bool ok = (changeKind == 1) ? AppPaths::setCustomDataDir(target)
                                      : AppPaths::setCustomPluginsDir(target);
    if (!ok) {
        ADDMSG(ElaMessageBarType::Top, "路径写入失败，请检查程序目录是否可写", this, 0, 4000);
        return;
    }

    int copied = 0;
    if (migrate) {
        copied = AppPaths::migrateDirectory(from, target);
    }

    const QString what = (changeKind == 1) ? QStringLiteral("数据目录")
                                           : QStringLiteral("插件目录");
    ADDMSG(ElaMessageBarType::Top,
           QStringLiteral("%1已改为 %2%3，重启后生效")
               .arg(what, target,
                    migrate ? QStringLiteral("（已复制 %1 个文件）").arg(copied)
                            : QString()),
           this, 1, 5000);
}

void F_Setting::saveUiSettings(const QString& key, const QVariant& value)
{
    // 不能存 config.ini：构建产物会被 PostBuild 覆盖
    QSettings settings(AppPaths::uiSettingsFile(), QSettings::IniFormat);
    settings.setValue(key, value);
    // 必须立即落盘：QSettings 默认延迟写，进程被强杀（编译前 taskkill）时改动会丢，
    // 表现为「切了主题/字体，重启后又变回旧值」
    settings.sync();
}

void F_Setting::ensureWallpaperCache()
{
    if (_wallpaperCacheLoaded) {
        return;
    }
    _lightWallpaperCache = QPixmap(WallpaperFile("wallpaper.jpg"));
    _darkWallpaperCache = _lightWallpaperCache;
    _wallpaperCacheLoaded = true;
}

void F_Setting::applyWallpaperAlpha(int value)
{
    saveUiSettings("wallpaperAlpha", value);

    ElaWindow* window = _hostWindow;
    if (window == nullptr) {
        return;
    }

    ensureWallpaperCache();
    if (!_lightWallpaperCache.isNull()) {
        window->setWindowPixmap(ElaThemeType::Light,
                                ComposeWallpaper(_lightWallpaperCache, ElaThemeType::Light));
    }
    if (!_darkWallpaperCache.isNull()) {
        window->setWindowPixmap(ElaThemeType::Dark,
                                ComposeWallpaper(_darkWallpaperCache, ElaThemeType::Dark));
    }
}

// 整窗不透明度：直接作用于主窗口（含导航栏、页面、状态栏）
void F_Setting::applyWindowOpacity(int value)
{
    saveUiSettings("windowOpacity", value);
    if (_hostWindow != nullptr) {
        _hostWindow->setWindowOpacity(qBound(0.5, value / 100.0, 1.0));
    }
}

F_Setting::~F_Setting()
{

}


