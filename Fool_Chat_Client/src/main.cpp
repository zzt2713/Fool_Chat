#include "ui/mainwindow.h"
#include "ElaApplication.h"
#include "ElaTheme.h"
#include "core/global.h"
#include "core/apppaths.h"
#include "core/localdb.h"
#include "core/bubblestyle.h"
#include <QSqlDatabase>
#include <QLoggingCategory>
#include <QPalette>
#include "core/tcpmgr.h"
#include "core/aimgr.h"
#include "core/pluginmgr.h"
#include "core/themeprovider.h"
#include "core/luaplugin.h"
#include "core/luatoolloader.h"
#include "core/eventhookmgr.h"
#include "core/messagefilter.h"
#include "core/notifyrule.h"
#include "core/stickerplugin.h"
#include <memory>
#include <vector>

namespace {
QPalette makeAppPalette(ElaThemeType::ThemeMode mode)
{
    if (mode == ElaThemeType::Light) {
        return QPalette();
    }
    QPalette pal;
    pal.setColor(QPalette::Window, QColor(53, 53, 53));
    pal.setColor(QPalette::WindowText, Qt::white);
    pal.setColor(QPalette::Base, QColor(42, 42, 42));
    pal.setColor(QPalette::AlternateBase, QColor(66, 66, 66));
    pal.setColor(QPalette::ToolTipBase, Qt::white);
    pal.setColor(QPalette::ToolTipText, QColor(53, 53, 53));
    pal.setColor(QPalette::Text, Qt::white);
    pal.setColor(QPalette::Button, QColor(53, 53, 53));
    pal.setColor(QPalette::ButtonText, Qt::white);
    pal.setColor(QPalette::BrightText, Qt::red);
    pal.setColor(QPalette::Link, QColor(42, 130, 218));
    pal.setColor(QPalette::LinkVisited, QColor(42, 130, 218));
    pal.setColor(QPalette::Highlight, QColor(42, 130, 218));
    pal.setColor(QPalette::HighlightedText, Qt::black);
    pal.setColor(QPalette::PlaceholderText, QColor(128, 128, 128));
    pal.setColor(QPalette::Disabled, QPalette::Text, QColor(128, 128, 128));
    pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor(128, 128, 128));
    return pal;
}
} // namespace

int main(int argc, char *argv[])
{

    QApplication a(argc, argv);
    // 组织名/应用名决定 AppData 目录（%APPDATA%/FoolChat），必须早于 AppPaths 使用
    QCoreApplication::setOrganizationName(QStringLiteral("FoolChat"));
    QCoreApplication::setApplicationName(QStringLiteral("FoolChat"));
    // 用户数据（设置/账号/日志/壁纸/封面）统一放系统数据目录，并迁移旧版本残留
    AppPaths::initialize();
    // 本地库（歌单等）：首次打开会建表并迁移旧 music_player.db
    LocalDB::instance()->open();
    // 日志目录必须早于首次写日志设置，否则会落在 exe 目录
    Logger::setLogDirectory(AppPaths::logDir().toStdString());
    // 日志崩溃捕获：Qt 消息/未捕获异常/致命信号统一写入 log/
    Logger::installCrashHook();
    // Qt 自身的 info 噪音（多媒体后端、字体 OpenType 等）不落日志，只保留警告及以上；
    // Logger 自己的 LOG_* 直接写文件，不经过此过滤
    QLoggingCategory::setFilterRules(QStringLiteral("*.info=false"));

    // ELA初始化
    eApp->init();

    // 恢复用户上次选的主题。必须在 eApp->init() 之后：
    // init() 内部会调 syncSystemTheme()，把主题强制设成系统当前模式。
    {
        QSettings ui(AppPaths::uiSettingsFile(), QSettings::IniFormat);
        const int saved = ui.value("theme", 0).toInt();
        eTheme->setThemeMode(saved == 0 ? ElaThemeType::Light : ElaThemeType::Dark);
    }

    // 抓取内置配色作为基准，必须早于任何主题插件应用
    ThemeProvider::captureDefaults();

    // 扫描插件目录并应用上次选中的主题
    auto pluginMgr = PluginMgr::GetInstance();
    pluginMgr->scan();
    const QString activeTheme = pluginMgr->activeThemeId();
    if (!activeTheme.isEmpty()) {
        const PluginManifest* theme = pluginMgr->find(activeTheme);
        if (theme != nullptr && theme->type == PluginType::Theme && theme->enabled) {
            QString err;
            if (!ThemeProvider::apply(*theme, err)) {
                LOG_WARN("启动时应用主题失败：" + err.toStdString());
            }
        }
    }

    // 加载脚本插件：加载失败的原因会写回 PluginMgr，插件中心据此在卡片上提示
    LuaToolLoader::loadOnStartup();
    // 事件钩子插件：脚本在 onAppStart 等钩子里响应应用事件
    EventHookMgr::reload();
    // widget 插件不在这里加载：导航项归 C_Window 管，
    // 它在 initNav() 里调 addWidgetPluginPages() 统一创建与注册

    // 加载消息过滤插件（Lua 脚本可拦截或改写收到的消息）
    MessageFilterMgr::reload();
    // 加载通知规则插件（免打扰时段与关键词白名单）
    NotifyRuleMgr::reload();
    // 加载表情包插件
    StickerPluginMgr::reload();
    // 加载气泡样式插件（扫描并解析各插件的 bubble.json）
    BubbleStyleMgr::instance()->reload();

    // 加载QSS样式
    QFile qss(":/style/stylesheet.qss");
    if(qss.open(QFile::ReadOnly)){
        QString style = QLatin1StringView(qss.readAll());
        a.setStyleSheet(style);
        qss.close();
    }else{
        LOG_ERROR("Err is main qss.open(QFile::ReadOnly).");
    }

    // 应用 palette 跟随 Ela 主题（创建于主题切换之后的标签/输入框靠它取色）
    a.setPalette(makeAppPalette(eTheme->getThemeMode()));
    QObject::connect(eTheme, &ElaTheme::themeModeChanged, &a, [](ElaThemeType::ThemeMode mode) {
        qApp->setPalette(makeAppPalette(mode));
    });

    // 加载配置文件
    QString fileName = "config.ini";
    QString app_path = QCoreApplication::applicationDirPath();
    QString config_path = QDir::toNativeSeparators(app_path + QDir::separator() + fileName);

    QSettings settings(config_path,QSettings::IniFormat);
    QString gate_host = settings.value("GateServer/host").toString();
    QString gate_port = settings.value("GateServer/port").toString();
    gate_url_prefix = "http://" + gate_host + ":" + gate_port;

    // AI 机器人配置（[ai] 段，密钥不打印）
    AiMgr::GetInstance()->Init(settings.value("ai/base_url").toString(),
                               settings.value("ai/model").toString(),
                               settings.value("ai/api_key").toString());

    MainWindow w;
    // emit TcpMgr::GetInstance()->sig_switch_chatdlg();
    w.show();
    return a.exec();
}
