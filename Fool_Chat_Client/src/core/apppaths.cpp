#include "apppaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace {

// 迁移只做一次：迁移完成 / 新目录已有数据都在这里落一个标记
const char* kOrganisation = "FoolChat";
const char* kAppName = "FoolChat";

QString standardDataRoot()
{
    // 直接用 AppDataLocation 会拼成 %APPDATA%/<组织>/<应用>，
    // 组织名和应用名相同时就出现 FoolChat/FoolChat 两层。
    // 这里取上一级（%APPDATA%）再自己拼一级，得到 %APPDATA%/FoolChat。
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!base.isEmpty()) {
        // 只在"最后一级目录名与父目录名相同"时才上提，避免误伤标准布局
        QDir dir(base);
        const QString appName = dir.dirName();
        if (dir.cdUp()) {
            const QString orgName = dir.dirName();
            if (orgName == appName) {
                return dir.absolutePath();   // 已是 %APPDATA%/FoolChat 这一级
            }
        }
        return base;
    }
    // 极端情况下取不到标准路径，退回 exe 目录，至少不影响启动
    return QCoreApplication::applicationDirPath() + QStringLiteral("/data");
}

// 拷贝单个文件，目标已存在则跳过（不覆盖用户新数据）
bool copyFileIfMissing(const QString& from, const QString& to)
{
    if (!QFileInfo::exists(from) || QFileInfo::exists(to)) {
        return true;
    }
    QDir().mkpath(QFileInfo(to).absolutePath());
    return QFile::copy(from, to);
}

// 递归拷贝目录，目标已存在的同名文件跳过
void copyDirIfMissing(const QString& from, const QString& to)
{
    QDir srcDir(from);
    if (!srcDir.exists()) {
        return;
    }
    QDir().mkpath(to);
    const QFileInfoList entries = srcDir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& fi : entries) {
        const QString target = to + QLatin1Char('/') + fi.fileName();
        if (fi.isDir()) {
            copyDirIfMissing(fi.absoluteFilePath(), target);
        }
        else {
            copyFileIfMissing(fi.absoluteFilePath(), target);
        }
    }
}

} // namespace

namespace AppPaths {

// 自定义路径缓存在 namespace 内部：dataDir() 被调用几十次，
// 每次读 ini 既慢又容易因文件被外部改动而抖动
QString g_customDataDir;
QString g_customPluginsDir;
bool g_pathsLoaded = false;

/** 读取 paths.ini，结果缓存 */
void loadCustomPaths()
{
    if (g_pathsLoaded) {
        return;
    }
    g_pathsLoaded = true;

    const QString path = QCoreApplication::applicationDirPath()
                         + QStringLiteral("/paths.ini");
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        return;
    }
    f.close();

    QSettings s(path, QSettings::IniFormat);
    const QString d = s.value(QStringLiteral("paths/data_dir")).toString().trimmed();
    const QString p = s.value(QStringLiteral("paths/plugins_dir")).toString().trimmed();
    if (!d.isEmpty()) {
        g_customDataDir = QDir::cleanPath(d);
    }
    if (!p.isEmpty()) {
        g_customPluginsDir = QDir::cleanPath(p);
    }
}

QString dataDir()
{
    loadCustomPaths();
    if (!g_customDataDir.isEmpty()) {
        QDir().mkpath(g_customDataDir);
        return g_customDataDir;
    }
    return standardDataRoot();
}

QString logDir()
{
    const QString dir = dataDir() + QStringLiteral("/log");
    QDir().mkpath(dir);
    return dir;
}

QString wallpaperDir()
{
    const QString dir = dataDir() + QStringLiteral("/wallpaper");
    QDir().mkpath(dir);
    return dir;
}

QString coversDir()
{
    const QString dir = dataDir() + QStringLiteral("/covers");
    QDir().mkpath(dir);
    return dir;
}

QString uiSettingsFile()
{
    return dataDir() + QStringLiteral("/ui_settings.ini");
}

QString accountsFile()
{
    return dataDir() + QStringLiteral("/accounts.ini");
}

QString appDir()
{
    return QCoreApplication::applicationDirPath();
}

QString configFile()
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/config.ini");
}

QString pluginsDir()
{
    loadCustomPaths();
    if (!g_customPluginsDir.isEmpty()) {
        QDir().mkpath(g_customPluginsDir);
        return g_customPluginsDir;
    }
    return QCoreApplication::applicationDirPath() + QStringLiteral("/plugins");
}

QString pathsConfigFile()
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/paths.ini");
}

QString currentDataDir()
{
    return dataDir();
}

QString currentPluginsDir()
{
    return pluginsDir();
}

bool hasCustomDataDir()
{
    loadCustomPaths();
    return !g_customDataDir.isEmpty();
}

bool hasCustomPluginsDir()
{
    loadCustomPaths();
    return !g_customPluginsDir.isEmpty();
}

bool setCustomDataDir(const QString& dir)
{
    QSettings s(pathsConfigFile(), QSettings::IniFormat);
    s.setValue(QStringLiteral("paths/data_dir"), dir.trimmed());
    s.sync();
    g_customDataDir = dir.trimmed().isEmpty() ? QString() : QDir::cleanPath(dir.trimmed());
    g_pathsLoaded = true;
    return s.status() == QSettings::NoError;
}

bool setCustomPluginsDir(const QString& dir)
{
    QSettings s(pathsConfigFile(), QSettings::IniFormat);
    s.setValue(QStringLiteral("paths/plugins_dir"), dir.trimmed());
    s.sync();
    g_customPluginsDir = dir.trimmed().isEmpty() ? QString() : QDir::cleanPath(dir.trimmed());
    g_pathsLoaded = true;
    return s.status() == QSettings::NoError;
}

int migrateDirectory(const QString& from, const QString& to)
{
    const QString src = QDir::cleanPath(from);
    const QString dst = QDir::cleanPath(to);
    if (src.isEmpty() || dst.isEmpty() || src == dst || !QDir(src).exists()) {
        return 0;
    }
    // 目标在源里面会导致递归复制，直接拒绝
    if (dst.startsWith(src + QLatin1Char('/'))) {
        return 0;
    }

    int copied = 0;
    QDir().mkpath(dst);
    QDirIterator it(src, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        if (fi.isDir()) {
            continue;
        }
        const QString rel = QDir(src).relativeFilePath(fi.absoluteFilePath());
        const QString target = dst + QLatin1Char('/') + rel;
        QDir().mkpath(QFileInfo(target).absolutePath());
        if (QFileInfo::exists(target)) {
            continue;
        }
        if (QFile::copy(fi.absoluteFilePath(), target)) {
            ++copied;
        }
    }
    return copied;
}

void initialize()
{
    // 先读 paths.ini：有自定义数据目录时，下面的迁移目标要跟着变
    loadCustomPaths();

    const QString oldRoot = QCoreApplication::applicationDirPath();
    const QString newRoot = dataDir();

    // 同一目录时不做任何迁移（例如标准路径不可用退回 exe 目录的情况）
    if (QDir::cleanPath(oldRoot) == QDir::cleanPath(newRoot)) {
        QDir().mkpath(newRoot);
        return;
    }

    QDir().mkpath(newRoot);

    // 一次性迁移：把旧版本平铺在 exe 目录的用户数据搬过来。
    // 只搬用户数据，config.ini / plugins / static 不动。
    copyFileIfMissing(oldRoot + QStringLiteral("/ui_settings.ini"), uiSettingsFile());
    copyFileIfMissing(oldRoot + QStringLiteral("/accounts.ini"), accountsFile());
    // 旧歌单库仍按文件名搬过来，由 LocalDB 首次打开时把 songs 表迁进 foolchat.db
    copyFileIfMissing(oldRoot + QStringLiteral("/music_player.db"),
                      dataDir() + QStringLiteral("/music_player.db"));
    copyDirIfMissing(oldRoot + QStringLiteral("/log"), logDir());
    copyDirIfMissing(oldRoot + QStringLiteral("/wallpaper"), wallpaperDir());
    copyDirIfMissing(oldRoot + QStringLiteral("/covers"), coversDir());

    // 确保后续写文件前目录都在
    logDir();
    wallpaperDir();
    coversDir();
}

} // namespace AppPaths
