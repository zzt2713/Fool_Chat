#include "localdb.h"

#include "apppaths.h"
#include "Logger.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>

namespace {
const char* kConnectionName = "foolchat_local";
const char* kDbFileName = "foolchat.db";

// 旧版本把歌单单独存在 music_player.db，首次打开时把数据搬过来
const char* kLegacyMusicDb = "music_player.db";
} // namespace

LocalDB* LocalDB::instance()
{
    static LocalDB s_instance;
    return &s_instance;
}

LocalDB::~LocalDB()
{
    if (_db.isOpen()) {
        _db.close();
    }
}

QString LocalDB::filePath()
{
    return AppPaths::dataDir() + QLatin1Char('/') + QString::fromLatin1(kDbFileName);
}

bool LocalDB::open()
{
    if (_db.isValid() && _db.isOpen()) {
        return true;
    }
    QDir().mkpath(AppPaths::dataDir());

    _db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                   QString::fromLatin1(kConnectionName));
    _db.setDatabaseName(filePath());
    if (!_db.open()) {
        _lastError = _db.lastError().text();
        LOG_ERROR("local db open failed: " + _lastError.toStdString());
        return false;
    }

    if (!ensureSchema()) {
        return false;
    }

    // 迁移旧歌单库（只做一次：目标库已有 songs 数据就跳过）
    const QString legacy = AppPaths::dataDir() + QLatin1Char('/')
                           + QString::fromLatin1(kLegacyMusicDb);
    if (QFileInfo::exists(legacy)) {
        QSqlQuery count(_db);
        int existing = 0;
        if (count.exec(QStringLiteral("SELECT COUNT(*) FROM songs")) && count.next()) {
            existing = count.value(0).toInt();
        }
        if (existing == 0) {
            migrateLegacyMusicDb(legacy);
        }
    }
    return true;
}

bool LocalDB::isOpen() const
{
    return _db.isValid() && _db.isOpen();
}

QSqlDatabase LocalDB::database() const
{
    return _db;
}

QString LocalDB::lastError() const
{
    return _lastError;
}

// 建表：songs 立即启用；messages / friends 先占位，供后续实现
bool LocalDB::ensureSchema()
{
    QSqlQuery q(_db);

    const QString songs = QStringLiteral(R"(
        CREATE TABLE IF NOT EXISTS songs (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            file_path TEXT NOT NULL,
            title TEXT,
            artist TEXT,
            album TEXT,
            duration TEXT
        )
    )");
    if (!q.exec(songs)) {
        _lastError = q.lastError().text();
        LOG_ERROR("create table songs failed: " + _lastError.toStdString());
        return false;
    }

    // ---- 以下为后续计划，仅建表 ----
    // messages：聊天记录本地持久化（待实现）
    const QString messages = QStringLiteral(R"(
        CREATE TABLE IF NOT EXISTS messages (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            msg_id TEXT,
            peer_uid INTEGER NOT NULL,
            from_uid INTEGER NOT NULL,
            content TEXT,
            msg_type TEXT DEFAULT 'text',
            send_time INTEGER,
            status INTEGER DEFAULT 0
        )
    )");
    if (!q.exec(messages)) {
        _lastError = q.lastError().text();
        LOG_ERROR("create table messages failed: " + _lastError.toStdString());
        return false;
    }
    q.exec(QStringLiteral(
        "CREATE INDEX IF NOT EXISTS idx_messages_peer_time ON messages(peer_uid, send_time)"));

    // friends：好友列表离线缓存（待实现）
    const QString friends = QStringLiteral(R"(
        CREATE TABLE IF NOT EXISTS friends (
            uid INTEGER PRIMARY KEY,
            name TEXT,
            nick TEXT,
            icon TEXT,
            sex INTEGER DEFAULT 0,
            desc TEXT,
            back TEXT,
            status INTEGER DEFAULT 0,
            updated_at INTEGER
        )
    )");
    if (!q.exec(friends)) {
        _lastError = q.lastError().text();
        LOG_ERROR("create table friends failed: " + _lastError.toStdString());
        return false;
    }

    return true;
}

// 把旧 music_player.db 的 songs 全量搬进新库，成功后删掉旧文件
void LocalDB::migrateLegacyMusicDb(const QString& legacyPath)
{
    const QString conn = QStringLiteral("foolchat_legacy_music");
    bool ok = false;
    {
        QSqlDatabase legacy = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
        legacy.setDatabaseName(legacyPath);
        if (legacy.open()) {
            QSqlQuery src(legacy);
            if (src.exec(QStringLiteral(
                    "SELECT file_path, title, artist, album, duration FROM songs"))) {
                QSqlQuery dst(_db);
                _db.transaction();
                bool allOk = true;
                while (src.next()) {
                    dst.prepare(QStringLiteral(
                        "INSERT INTO songs (file_path, title, artist, album, duration)"
                        " VALUES (?, ?, ?, ?, ?)"));
                    for (int i = 0; i < 5; ++i) {
                        dst.addBindValue(src.value(i));
                    }
                    if (!dst.exec()) {
                        allOk = false;
                        break;
                    }
                }
                if (allOk) {
                    _db.commit();
                    ok = true;
                }
                else {
                    _db.rollback();
                }
            }
            legacy.close();
        }
        QSqlDatabase::removeDatabase(conn);
    }

    if (ok) {
        QFile::remove(legacyPath);
        LOG_INFO("已迁移旧歌单库到 foolchat.db");
    }
    else {
        LOG_WARN("迁移旧歌单库失败，保留 music_player.db 以便下次重试");
    }
}
