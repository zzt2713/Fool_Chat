#ifndef APPPATHS_H
#define APPPATHS_H

#include <QString>

/**
 * 用户数据路径统一出口
 *
 * 用户数据（设置/账号/日志/壁纸缓存/封面/音乐库）放系统标准位置
 * （Windows 下为 %APPDATA%/FoolChat），不再散落在 exe 同目录。
 * 程序自身资源（config.ini、plugins/、static/）仍留在 exe 目录，方便部署修改。
 *
 * initialize() 必须在 QApplication 创建后、且早于任何路径使用前调用一次，
 * 它会顺带把旧版本遗留在 exe 目录的平铺数据迁移过来。
 */
namespace AppPaths {

// 应用数据根目录：%APPDATA%/FoolChat
QString dataDir();

// 具体子路径（目录会自动创建）
QString logDir();          // 日志
QString wallpaperDir();    // 壁纸缓存
QString coversDir();       // 动态页封面

// 具体文件路径（不保证文件存在）
QString uiSettingsFile();  // ui_settings.ini
QString accountsFile();    // accounts.ini（保存账号与密码）

// 程序资源（仍在 exe 目录）
QString appDir();          // exe 所在目录
QString configFile();      // config.ini
QString pluginsDir();      // plugins/

/**
 * 初始化：确保数据目录存在，并把旧版本遗留在 exe 目录的用户数据迁移过来。
 * 幂等，重复调用无副作用。
 *
 * 会先读 exe 目录下的 paths.ini（见 readCustomPaths 的说明），
 * 有自定义路径就优先用它。
 */
void initialize();

// ---- 自定义路径 ----

/**
 * paths.ini 的位置：exe 目录下，**永远不随自定义路径变化**
 *
 * 内容：
 *   [paths]
 *   data_dir=D:/MyChatData      ; 留空或删除该行 = 用默认 %APPDATA%/FoolChat
 *   plugins_dir=D:/MyChatPlugins ; 留空或删除该行 = 用默认 <exe>/plugins
 */
QString pathsConfigFile();

/** 当前生效的数据目录（可能是自定义的，也可能是默认 %APPDATA%/FoolChat） */
QString currentDataDir();
/** 当前生效的插件目录（可能是自定义的，也可能是默认 <exe>/plugins） */
QString currentPluginsDir();
/** 是否为用户自定义路径（非默认） */
bool hasCustomDataDir();
bool hasCustomPluginsDir();

/**
 * 写入自定义路径并立即生效（下次启动才真正生效）
 * 空串表示恢复默认。返回是否写入成功。
 * 只写 paths.ini，不动数据；迁移由调用方另行处理。
 */
bool setCustomDataDir(const QString& dir);
bool setCustomPluginsDir(const QString& dir);

/**
 * 把 from 目录里的内容搬到 to 目录
 * 目标已存在的同名文件跳过（不覆盖）。返回搬移的文件数。
 */
int migrateDirectory(const QString& from, const QString& to);

} // namespace AppPaths

#endif // APPPATHS_H
