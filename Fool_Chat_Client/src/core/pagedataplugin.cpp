#include "pagedataplugin.h"
#include "Logger.h"
#include "pluginmgr.h"
#include <QFile>
#include <QJsonDocument>

namespace {
/** 读取并解析插件目录下的 JSON 文件 */
QJsonObject readJson(const QString& path, QString& error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法打开 %1").arg(path);
        return {};
    }
    const QByteArray raw = f.readAll();
    f.close();

    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &pe);
    if (pe.error != QJsonParseError::NoError) {
        error = QStringLiteral("%1 解析失败：%2").arg(path, pe.errorString());
        return {};
    }
    if (!doc.isObject()) {
        error = QStringLiteral("%1 顶层不是 JSON 对象").arg(path);
        return {};
    }
    return doc.object();
}
} // namespace

bool PageDataPlugins::readDesc(const PluginManifest& manifest, PageDataDesc& out, QString& error)
{
    const QString path = manifest.dirPath + QLatin1Char('/') + manifest.entry;
    const QJsonObject root = readJson(path, error);
    if (root.isEmpty()) {
        return false;
    }

    PageDataDesc desc;
    desc.pluginId = manifest.id;
    // 标题优先用 page.json 里的 title，缺失时退回 manifest 的 name
    desc.title = root.value(QLatin1String("title")).toString(manifest.name);
    desc.icon = root.value(QLatin1String("icon")).toString();
    desc.group = root.value(QLatin1String("group")).toString(QStringLiteral("社交动态"));

    const QJsonObject source = root.value(QLatin1String("source")).toObject();
    desc.sourceType = source.value(QLatin1String("type")).toString(QStringLiteral("http-json"));
    desc.url = source.value(QLatin1String("url")).toString();
    desc.listPath = source.value(QLatin1String("listPath")).toString();
    desc.fields = source.value(QLatin1String("fields")).toObject();

    if (desc.title.isEmpty()) {
        error = QStringLiteral("%1 缺少 title").arg(path);
        return false;
    }
    if (desc.url.isEmpty()) {
        error = QStringLiteral("%1 缺少 source.url").arg(path);
        return false;
    }
    if (desc.sourceType != QLatin1String("http-json")) {
        error = QStringLiteral("%1 暂不支持的数据源类型：%2").arg(path, desc.sourceType);
        return false;
    }
    if (desc.fields.isEmpty()) {
        error = QStringLiteral("%1 缺少 source.fields 字段映射").arg(path);
        return false;
    }

    out = desc;
    return true;
}

QVector<PageDataDesc> PageDataPlugins::all()
{
    QVector<PageDataDesc> list;
    auto mgr = PluginMgr::GetInstance();
    for (const PluginManifest& m : mgr->plugins()) {
        if (m.type != PluginType::PageData || !m.enabled) {
            continue;
        }
        PageDataDesc desc;
        QString error;
        if (!readDesc(m, desc, error)) {
            LOG_WARN("数据页插件加载失败：" + error.toStdString());
            continue;
        }
        list.append(desc);
    }
    return list;
}