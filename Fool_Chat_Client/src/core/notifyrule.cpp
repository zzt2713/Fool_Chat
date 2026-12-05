#include "notifyrule.h"
#include "Logger.h"
#include "pluginmgr.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

QVector<NotifyRuleMgr::Rule> NotifyRuleMgr::s_rules;

void NotifyRuleMgr::reload()
{
    s_rules.clear();

    auto mgr = PluginMgr::GetInstance();
    for (const PluginManifest& m : mgr->plugins()) {
        if (m.type != PluginType::NotifyRule || !m.enabled) {
            continue;
        }

        const QString path = m.dirPath + QLatin1Char('/') + m.entry;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            LOG_WARN("通知规则插件配置无法打开：" + path.toStdString());
            continue;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        f.close();
        if (!doc.isObject()) {
            LOG_WARN("通知规则插件配置格式错误：" + path.toStdString());
            continue;
        }

        Rule rule;
        const QJsonObject root = doc.object();

        const QJsonObject quiet = root.value(QLatin1String("quietHours")).toObject();
        const QString start = quiet.value(QLatin1String("start")).toString();
        const QString end = quiet.value(QLatin1String("end")).toString();
        if (!start.isEmpty() && !end.isEmpty()) {
            rule.quietStart = QTime::fromString(start, QStringLiteral("HH:mm"));
            rule.quietEnd = QTime::fromString(end, QStringLiteral("HH:mm"));
            rule.quietEnabled = rule.quietStart.isValid() && rule.quietEnd.isValid();
        }

        const QJsonArray keywords = root.value(QLatin1String("priorityKeywords")).toArray();
        for (const QJsonValue& v : keywords) {
            const QString kw = v.toString();
            if (!kw.isEmpty()) {
                rule.priorityKeywords << kw;
            }
        }

        s_rules.append(rule);
        LOG_INFO("通知规则已加载：" + m.id.toStdString());
    }
}

bool NotifyRuleMgr::allowNotify(const QString& content)
{
    if (s_rules.isEmpty()) {
        return true;
    }

    const QTime now = QTime::currentTime();
    for (const Rule& rule : s_rules) {
        // 关键词白名单：任何时候都放行
        for (const QString& kw : rule.priorityKeywords) {
            if (content.contains(kw, Qt::CaseInsensitive)) {
                return true;
            }
        }

        if (!rule.quietEnabled) {
            continue;
        }

        // 判断是否处于免打扰时段，支持跨零点（如 22:00 - 08:00）
        bool inQuiet = false;
        if (rule.quietStart <= rule.quietEnd) {
            inQuiet = (now >= rule.quietStart && now < rule.quietEnd);
        } else {
            inQuiet = (now >= rule.quietStart || now < rule.quietEnd);
        }
        if (inQuiet) {
            return false;
        }
    }
    return true;
}