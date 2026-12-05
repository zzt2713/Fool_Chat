#include "stickerplugin.h"
#include "Logger.h"
#include "pluginmgr.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

QVector<StickerPack> StickerPluginMgr::s_packs;
QMap<QString, QString> StickerPluginMgr::s_tokenToPath;

void StickerPluginMgr::reload()
{
    s_packs.clear();
    s_tokenToPath.clear();

    auto mgr = PluginMgr::GetInstance();
    for (const PluginManifest& m : mgr->plugins()) {
        if (m.type != PluginType::Sticker || !m.enabled) {
            continue;
        }

        StickerPack pack;
        pack.id = m.id;
        pack.name = m.name;

        // 读取 manifest 中声明的图片目录，默认 images/
        const QString imgDirName = m.entry.isEmpty() ? QStringLiteral("images") : m.entry;
        QDir imgDir(m.dirPath + QLatin1Char('/') + imgDirName);
        if (!imgDir.exists()) {
            LOG_WARN("表情包目录不存在：" + imgDir.absolutePath().toStdString());
            continue;
        }

        const QStringList filters = {"*.png", "*.jpg", "*.jpeg", "*.gif", "*.webp"};
        const QFileInfoList files = imgDir.entryInfoList(filters, QDir::Files, QDir::Name);
        for (const QFileInfo& fi : files) {
            pack.imagePaths << fi.absoluteFilePath();
            s_tokenToPath.insert(makeToken(pack.id, fi.fileName()), fi.absoluteFilePath());
        }

        if (pack.imagePaths.isEmpty()) {
            continue;
        }
        s_packs.append(pack);
        LOG_INFO("表情包已加载：" + m.id.toStdString()
                 + "，共 " + std::to_string(pack.imagePaths.size()) + " 张");
    }
}

const QVector<StickerPack>& StickerPluginMgr::packs()
{
    return s_packs;
}

QString StickerPluginMgr::makeToken(const QString& packId, const QString& fileName)
{
    return QStringLiteral("[sticker:%1/%2]").arg(packId, fileName);
}

QPixmap StickerPluginMgr::resolveSticker(const QString& token)
{
    const auto it = s_tokenToPath.constFind(token);
    if (it == s_tokenToPath.cend()) {
        return QPixmap();
    }
    return QPixmap(it.value());
}