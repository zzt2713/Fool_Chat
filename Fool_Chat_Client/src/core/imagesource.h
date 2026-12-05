#ifndef IMAGESOURCE_H
#define IMAGESOURCE_H

#include <QString>
#include <QVector>

/**
 * 随机图片源
 *
 * 顶层分三家：LoliAPI、Alcy、uapis。
 * 前两家只有一个固定入口，uapis 下再细分多个类别。
 */
struct ImageSource
{
    /** 稳定标识，持久化用，不随展示名变化 */
    QString id;
    /** 展示名称 */
    QString name;
    /** 所属大类：LoliAPI / Alcy / uapis */
    QString provider;
    /** uapis 内的细分类别名，前两家为空 */
    QString category;
    /** 完整请求地址 */
    QString url;
    /** 是否默认选中 */
    bool isDefault = false;
};

namespace ImageSources
{
/** 内置图源（不含插件提供的） */
const QVector<ImageSource>& builtin();

/**
 * 全部图源：内置 + 已启用的壁纸源插件
 * 每次调用都会重新读取插件目录，插件启用/停用后立即生效
 */
QVector<ImageSource> all();

/** 插件启停后调用，使 all() 的缓存失效 */
void invalidateCache();

/** 按 id 查找，找不到返回默认项 */
ImageSource find(const QString& id);

/** 默认图源 id */
QString defaultId();

/** 提供商顺序：内置三家在前，插件源依次追加 */
QStringList providers();

/** 某提供商下的图源 */
QVector<ImageSource> byProvider(const QString& provider);
} // namespace ImageSources

#endif // IMAGESOURCE_H
