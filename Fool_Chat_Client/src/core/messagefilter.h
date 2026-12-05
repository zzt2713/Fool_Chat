#ifndef MESSAGEFILTER_H
#define MESSAGEFILTER_H

#include <QString>
#include <QVector>

/**
 * 消息过滤插件的执行结果
 */
struct FilterResult
{
    /** 插件要拦截该消息，不再投递给界面 */
    bool blocked = false;
    /** 插件给出的替换内容，为空表示保持原文 */
    QString replacement;
    /** 是否由插件处理过（blocked 或 replacement 非空） */
    bool handled() const { return blocked || !replacement.isEmpty(); }
};

/**
 * Lua 消息过滤器
 *
 * 每个插件脚本可选实现 on_message(fromUid, fromName, content)：
 *   - 返回 nil           → 放行，保持原文
 *   - 返回字符串         → 用该字符串替换消息内容
 *   - 返回 false         → 拦截，不投递给界面
 *
 * 与 AI 工具插件共用同一套沙箱与超时保护，但使用独立的 lua_State，
 * 避免插件间互相污染。
 */
class MessageFilterMgr
{
public:
    /** 加载所有已启用的 message-filter 插件 */
    static void reload();

    /**
     * 依次询问已加载的插件
     * 任一插件拦截或替换即停止后续询问，返回累积结果
     */
    static FilterResult filter(int fromUid, const QString& fromName, const QString& content);
};

#endif // MESSAGEFILTER_H
