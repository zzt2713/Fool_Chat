#ifndef STICKERPLUGIN_H
#define STICKERPLUGIN_H

#include <QMap>
#include <QPixmap>
#include <QString>
#include <QVector>

/**
 * 一个表情包插件
 */
struct StickerPack
{
    /** 插件 id，同时作为消息标记里的命名空间 */
    QString id;
    /** 展示名 */
    QString name;
    /** 图片绝对路径列表 */
    QStringList imagePaths;
};

/**
 * 表情包插件管理器
 *
 * 约定：聊天协议只传文本，因此表情以 [sticker:包名/文件名] 的文本标记发送。
 * 双方都装了同一表情包时，气泡里渲染成图片；没装则显示标记文本。
 */
class StickerPluginMgr
{
public:
    /** 重新扫描已启用的表情包插件 */
    static void reload();

    /** 当前可用的表情包 */
    static const QVector<StickerPack>& packs();

    /**
     * 把 [sticker:包名/文件名] 标记解析为图片
     * 解析失败返回空图，调用方回退为显示原文
     */
    static QPixmap resolveSticker(const QString& token);

    /** 生成消息用的标记文本 */
    static QString makeToken(const QString& packId, const QString& fileName);

private:
    static QVector<StickerPack> s_packs;
    /** 标记 → 图片路径，供气泡快速查找 */
    static QMap<QString, QString> s_tokenToPath;
};

#endif // STICKERPLUGIN_H