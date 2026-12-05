#include "imagesource.h"
#include "pluginmgr.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>


const QVector<ImageSource>& ImageSources::builtin()
{
    // 所有壁纸源均由插件提供（见 plugins/wallpapers/），此处保留空表以兼容调用方
    static const QVector<ImageSource> sources;
    return sources;
}

namespace {
/**
 * 读取单个壁纸源插件的 source.json
 * 结构：{ "provider": "显示名", "items": [ {id, name, group, url} ] }
 */
QVector<ImageSource> readPluginSources(const PluginManifest& manifest)
{
    QVector<ImageSource> out;
    const QString path = manifest.dirPath + QLatin1Char('/') + manifest.entry;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return out;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    if (!doc.isObject()) {
        return out;
    }

    const QJsonObject root = doc.object();
    const QString provider = root.value(QLatin1String("provider")).toString(manifest.name);
    const QJsonArray items = root.value(QLatin1String("items")).toArray();
    for (const QJsonValue& v : items) {
        const QJsonObject item = v.toObject();
        ImageSource s;
        s.id = item.value(QLatin1String("id")).toString();
        s.name = item.value(QLatin1String("name")).toString();
        s.provider = provider;
        s.category = item.value(QLatin1String("group")).toString();
        s.url = item.value(QLatin1String("url")).toString();
        // id 与 url 缺一不可，否则界面项点了也拉不到图
        if (s.id.isEmpty() || s.url.isEmpty()) {
            continue;
        }
        if (s.name.isEmpty()) {
            s.name = s.id;
        }
        out.append(s);
    }
    return out;
}
} // namespace

namespace {
QVector<ImageSource> g_allCache;
bool g_allCacheValid = false;
} // namespace

QVector<ImageSource> ImageSources::all()
{
    // 结果缓存：同一轮逻辑里 providers()/find()/byProvider() 会反复调用，
    // 每次重扫插件目录既慢又放大调用栈
    if (g_allCacheValid) {
        return g_allCache;
    }

    QVector<ImageSource> out = builtin();
    auto mgr = PluginMgr::GetInstance();
    for (const PluginManifest& m : mgr->plugins()) {
        if (m.type != PluginType::Wallpaper || !m.enabled) {
            continue;
        }
        out += readPluginSources(m);
    }

    g_allCache = out;
    g_allCacheValid = true;
    return g_allCache;
}

void ImageSources::invalidateCache()
{
    g_allCacheValid = false;
    g_allCache.clear();
}

ImageSource ImageSources::find(const QString& id)
{
    // 查全部（内置 + 插件），插件源同样可以被选中与恢复
    const QVector<ImageSource> sources = all();
    for (const ImageSource& s : sources) {
        if (s.id == id) {
            return s;
        }
    }
    for (const ImageSource& s : sources) {
        if (s.isDefault) {
            return s;
        }
    }
    return sources.isEmpty() ? ImageSource() : sources.first();
}

QString ImageSources::defaultId()
{
    const QVector<ImageSource> sources = all();
    for (const ImageSource& s : sources) {
        if (s.isDefault) {
            return s.id;
        }
    }
    return sources.isEmpty() ? QString() : sources.first().id;
}

QStringList ImageSources::providers()
{
    // 保持内置三家在前，插件源按扫描顺序追加
    QStringList out;
    for (const ImageSource& s : all()) {
        if (!out.contains(s.provider)) {
            out.append(s.provider);
        }
    }
    return out;
}

QVector<ImageSource> ImageSources::byProvider(const QString& provider)
{
    QVector<ImageSource> out;
    for (const ImageSource& s : all()) {
        if (s.provider == provider) {
            out.append(s);
        }
    }
    return out;
}
