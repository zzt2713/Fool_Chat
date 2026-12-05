#ifndef NOTIFYRULE_H
#define NOTIFYRULE_H

#include <QString>
#include <QStringList>
#include <QTime>
#include <QVector>

/**
 * 通知规则插件
 *
 * 插件在 rules.json 里声明免打扰时段与关键词白名单：
 * 时段内不弹通知；消息命中白名单则无视时段强制弹出。
 */
class NotifyRuleMgr
{
public:
    /** 重新读取所有已启用的 notify-rule 插件 */
    static void reload();

    /**
     * 是否允许弹通知
     * @param content 消息内容，用于关键词白名单判断
     */
    static bool allowNotify(const QString& content);

private:
    struct Rule
    {
        bool quietEnabled = false;
        QTime quietStart;
        QTime quietEnd;
        QStringList priorityKeywords;   // 命中则无视免打扰
    };

    static QVector<Rule> s_rules;
};

#endif // NOTIFYRULE_H