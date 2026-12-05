#ifndef LOCALDB_H
#define LOCALDB_H

#include <QSqlDatabase>
#include <QString>

/**
 * 本地 SQLite 数据库统一入口
 *
 * 一个应用只开一个连接、一个库文件（%APPDATA%/FoolChat/foolchat.db），
 * 各页面不再自己 addDatabase / 建表。
 *
 * 当前已接入：songs（音乐歌单）
 * 后续计划（只建表，暂无读写实现）：
 *   - messages  聊天记录落地
 *   - friends   好友列表离线缓存
 */
class LocalDB
{
public:
    static LocalDB* instance();

    /** 打开数据库并建表；重复调用安全。失败时返回 false 并记录错误 */
    bool open();
    bool isOpen() const;

    /** 供各模块执行 SQL（连接已打开） */
    QSqlDatabase database() const;

    /** 最近一次错误信息 */
    QString lastError() const;

    /** 库文件路径（%APPDATA%/FoolChat/foolchat.db） */
    static QString filePath();

private:
    LocalDB() = default;
    ~LocalDB();

    bool ensureSchema();
    /** 把旧版 music_player.db 的歌单搬进新库，成功后续删旧文件 */
    void migrateLegacyMusicDb(const QString& legacyPath);

    QSqlDatabase _db;
    QString _lastError;
};

#endif // LOCALDB_H
