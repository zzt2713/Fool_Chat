#include "runenv.h"
#include <QCoreApplication>
#include "apppaths.h"
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace {
/** 依次尝试候选命令名，返回第一个可用的完整路径 */
QString findExe(const QStringList& candidates)
{
    for (const QString& name : candidates) {
        const QString path = QStandardPaths::findExecutable(name);
        if (path.isEmpty()) {
            continue;
        }
        // 跳过 Windows 应用商店的重定向存根
        if (path.contains(QLatin1String("WindowsApps"), Qt::CaseInsensitive)) {
            continue;
        }
        return path;
    }
    return QString();
}

/**
 * 在 Qt 安装目录下探测自带的 MinGW 编译器
 *
 * Qt Creator 通常把 MinGW 放在 <QtRoot>/Tools/mingw<版本>_64/bin，
 * 但该目录不在 PATH 中，需要主动去找。QtRoot 从当前 exe 路径推断，
 * 也兼容用户手动指定的路径（存在 settings 里）。
 */
QString findQtMinGw()
{
    QStringList roots;

    // 1) 用户手动指定过编译器
    QSettings settings(AppPaths::uiSettingsFile(), QSettings::IniFormat);
    const QString custom = settings.value(QStringLiteral("editor/cppCompiler")).toString();
    if (!custom.isEmpty() && QFile::exists(custom)) {
        return custom;
    }

    // 2) 由当前进程的 Qt 安装位置推断 Tools 目录
    const QString qtBin = QCoreApplication::applicationDirPath();
    QDir dir(qtBin);
    // 典型结构：D:/Qt/6.8.3/msvc2022_64/bin → 上溯三级到 D:/Qt
    for (int i = 0; i < 3; ++i) {
        dir.cdUp();
    }
    const QString maybeQtRoot = dir.absolutePath();
    if (QFile::exists(maybeQtRoot + QStringLiteral("/Tools"))) {
        roots << maybeQtRoot;
    }

    // 3) 常见安装位置兜底
    roots << QStringLiteral("D:/Qt") << QStringLiteral("C:/Qt")
          << QStringLiteral("E:/Qt");

    for (const QString& root : roots) {
        QDir tools(root + QStringLiteral("/Tools"));
        if (!tools.exists()) {
            continue;
        }
        // 目录名形如 mingw1310_64 / mingw1120_64，取最新的一个
        const QStringList subDirs = tools.entryList({QStringLiteral("mingw*_64")},
                                                    QDir::Dirs | QDir::NoDotAndDotDot,
                                                    QDir::Name | QDir::Reversed);
        for (const QString& sub : subDirs) {
            for (const char* exe : {"g++.exe", "g++.bat"}) {
                const QString path = tools.absolutePath() + QLatin1Char('/') + sub
                                     + QStringLiteral("/bin/") + QLatin1String(exe);
                if (QFile::exists(path)) {
                    return path;
                }
            }
        }
    }
    return QString();
}
} // namespace

RunEnv RunEnvMgr::detect(int languageIndex)
{
    RunEnv env;
    switch (languageIndex) {
    case 0:   // C++
    case 1: { // C
        env.language = (languageIndex == 0) ? QStringLiteral("C++") : QStringLiteral("C");
        // 先查 PATH，再探测 Qt 自带的 MinGW（该目录通常不在 PATH 中）
        env.executable = findExe({"g++", "clang++"});
        if (env.executable.isEmpty()) {
            env.executable = findQtMinGw();
        }
        env.autoDetectable = true;
        // 编译型语言：由编辑器先编译成临时 exe 再运行，这里标记为需要编译
        env.needsCompile = true;
        env.runnable = !env.executable.isEmpty();
        env.hint = env.runnable
            ? QString()
            : QStringLiteral("未检测到 C/C++ 编译器。可安装 MinGW-w64，"
                             "或在设置中指定 Qt 自带 MinGW 的 g++.exe 路径。");
        return env;
    }
    case 3: { // Python
        env.language = QStringLiteral("Python");
        env.executable = findExe({"python3", "python"});
        env.baseArgs.append(QStringLiteral("-c"));
        env.runnable = !env.executable.isEmpty();
        env.hint = env.runnable ? QString()
                                : QStringLiteral("未检测到 Python 解释器。请安装 Python 3 并勾选"
                                                 "「Add Python to PATH」。");
        return env;
    }
    case 4: { // JavaScript
        env.language = QStringLiteral("JavaScript");
        env.executable = findExe({"node", "nodejs"});
        env.baseArgs.append(QStringLiteral("-e"));
        env.runnable = !env.executable.isEmpty();
        env.hint = env.runnable ? QString()
                                : QStringLiteral("未检测到 Node.js。请安装 Node.js LTS 后重启应用。");
        return env;
    }
    case 5: { // Lua
        env.language = QStringLiteral("Lua");
        env.executable = findExe({"lua", "lua5.4", "lua5.3"});
        env.baseArgs.append(QStringLiteral("-e"));
        env.runnable = !env.executable.isEmpty();
        env.hint = env.runnable ? QString()
                                : QStringLiteral("未检测到 Lua 解释器。可从 lua.org 下载二进制版，"
                                                 "解压后把目录加入 PATH。");
        return env;
    }
    case 7: { // PHP
        env.language = QStringLiteral("PHP");
        env.executable = findExe({"php"});
        env.baseArgs.append(QStringLiteral("-r"));
        env.runnable = !env.executable.isEmpty();
        env.hint = env.runnable ? QString()
                                : QStringLiteral("未检测到 PHP。请安装 PHP 并把安装目录加入 PATH。");
        return env;
    }
    case 2: // C#
    case 6: // Rust
        env.language = (languageIndex == 2) ? QStringLiteral("C#") : QStringLiteral("Rust");
        env.runnable = false;
        env.autoDetectable = false;
        env.hint = QStringLiteral("%1 需要编译后再运行，当前编辑器仅支持脚本语言直接运行。")
                       .arg(env.language);
        return env;
    default: // Markdown
        env.language = QStringLiteral("Markdown");
        env.runnable = false;
        env.autoDetectable = false;
        env.hint = QStringLiteral("Markdown 是标记语言，不支持运行。");
        return env;
    }
}

void RunEnvMgr::openDownloadPage(int languageIndex)
{
    QString url;
    switch (languageIndex) {
    case 0:
    case 1:
        url = QStringLiteral("https://winlibs.com/");   // MinGW-w64 预编译包
        break;
    case 3:
        url = QStringLiteral("https://www.python.org/downloads/");
        break;
    case 4:
        url = QStringLiteral("https://nodejs.org/zh-cn/download");
        break;
    case 5:
        url = QStringLiteral("https://www.lua.org/download.html");
        break;
    case 7:
        url = QStringLiteral("https://windows.php.net/download/");
        break;
    default:
        return;
    }
    QDesktopServices::openUrl(QUrl(url));
}

void RunEnvMgr::openEnvSettings()
{
#ifdef Q_OS_WIN
    // 直接打开系统「环境变量」设置窗口，用户可自行添加 PATH
    QProcess::startDetached(QStringLiteral("rundll32.exe"),
                            {QStringLiteral("sysdm.cpl,EditEnvironmentVariables")});
#else
    QDesktopServices::openUrl(QUrl(QStringLiteral("file:///etc/environment")));
#endif
}