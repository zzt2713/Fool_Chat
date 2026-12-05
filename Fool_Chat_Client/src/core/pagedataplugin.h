#ifndef PAGEDATAPLUGIN_H
#define PAGEDATAPLUGIN_H

#include "plugin_api.h"
#include <QJsonObject>
#include <QString>
#include <QVector>

/**
 * 一个数据页插件的描述
 *
 * 插件只声明「页面标题、图标、数据源、字段映射」，
 * 具体渲染由宿主 GenericListPage 完成，插件不执行任何代码。
 */
struct PageDataDesc
{
    /** 来自 manifest 的插件 id */
    QString pluginId;
    /** 页面标题，显示在导航栏与页头 */
    QString title;
    /** Ela 图标名，如 Globe / CodeBranch；找不到时用默认图标 */
    QString icon;
    /** 归入哪个导航分组，默认「社交动态」 */
    QString group;
    /** 数据源类型，当前只支持 http-json */
    QString sourceType;
    /** 数据源地址 */
    QString url;
    /** 列表在响应 JSON 中的路径，点号分隔；为空表示响应本身是数组 */
    QString listPath;
    /** 字段映射：宿主字段名 → JSON 路径 */
    QJsonObject fields;
};

namespace PageDataPlugins
{
/** 读取所有已启用的 page-data 插件描述 */
QVector<PageDataDesc> all();

/** 读取单个插件的 page.json，失败返回 false */
bool readDesc(const PluginManifest& manifest, PageDataDesc& out, QString& error);
} // namespace PageDataPlugins

#endif // PAGEDATAPLUGIN_H