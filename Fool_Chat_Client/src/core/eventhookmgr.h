#ifndef EVENTHOOKMGR_H
#define EVENTHOOKMGR_H

#include "plugin_api.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

struct lua_State;

/**
 * 事件钩子管理器
 *
 * 插件在 main.lua 里实现形如 function onMessageReceived(msg) 的全局函数，
 * 宿主在对应事件发生时调用。与 message-filter 的分工：
 *   - message-filter：同步改写/拦截消息内容
 *   - event-hook：只读通知，不能改消息
 *
 * 保护措施：
 *   - 单次调用超时（默认 100ms）直接中断并跳过该插件
 *   - 同一插件同一钩子连续超时达阈值后自动禁用该插件
 *   - 所有调用在主线程同步执行，插件里不能做耗时操作
 */
class EventHookMgr
{
public:
    /** 单次钩子调用的时间上限（毫秒） */
    static constexpr int kTimeoutMs = 100;
    /** 指令计数钩子的触发间隔 */
    static constexpr int kHookCount = 200;
    /** 连续超时多少次后自动禁用该插件 */
    static constexpr int kMaxTimeouts = 5;

    /** 支持的钩子名，与插件脚本里的函数名一一对应 */
    static QStringList supportedHooks();

    /** 重新扫描并加载所有启用的 event-hook 插件 */
    static void reload();

    /**
     * 触发一个钩子
     * hook 为钩子名（如 "onMessageReceived"），args 为传给脚本的 JSON 参数
     * 插件按加载顺序依次调用，任一超时只跳过该插件，不影响后续插件
     */
    static void dispatch(const QString& hook, const QJsonObject& args);

    /** 本次运行中已成功加载的插件 id */
    static QStringList loadedIds();
};

#endif // EVENTHOOKMGR_H
