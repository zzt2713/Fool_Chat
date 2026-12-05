#ifndef LUAPLUGIN_H
#define LUAPLUGIN_H

#include "plugin_api.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>

struct lua_State;

/**
 * Lua 脚本插件加载器
 *
 * 每个插件独占一个 lua_State，插件之间互不可见。
 * 沙箱只开放 base/string/table/math 四个标准库，禁用 io/os/package/debug。
 * 每次调用脚本都挂指令计数钩子，超时即中断，防止死循环卡住界面。
 */
class LuaPlugin
{
public:
    /** 脚本单次执行的时间上限（毫秒） */
    static constexpr int kTimeoutMs = 2000;
    /** 钩子触发间隔：每执行这么多条 Lua 指令检查一次是否超时 */
    static constexpr int kHookCount = 1000;

    explicit LuaPlugin(const PluginManifest& manifest);
    ~LuaPlugin();

    /** 创建 lua_State、开沙箱、加载脚本、注册 AI 工具，失败时 error 填入原因 */
    bool load(QString& error);

    /** 插件声明的工具名，未加载成功时为空 */
    const QString& toolName() const { return _toolName; }
    /** 工具描述，用于生成 Function Calling 的 schema */
    const QString& toolDescription() const { return _toolDescription; }
    /** 工具的 JSON Schema 参数定义 */
    const QJsonObject& toolParameters() const { return _toolParameters; }

    /**
     * 调用脚本里的 invoke(args) 函数
     * 脚本返回字符串即为工具执行结果，出错时返回 JSON 形式的错误描述
     */
    QString invoke(const QJsonObject& args);

    /** 插件 id，宿主 API 里用于限流与日志 */
    const QString& pluginId() const { return _manifest.id; }
    /** 判断 manifest 是否声明了某项权限 */
    bool hasPermission(const QString& name) const;

private:
    /** 把宿主侧可用的 API 注入到 lua_State 的 app 表 */
    void registerHostApi();

    PluginManifest _manifest;
    /** manifest 声明的权限名，未声明的 app.* 调用直接返回错误 */
    QStringList _permissions;
    lua_State* _L = nullptr;
    QString _toolName;
    QString _toolDescription;
    QJsonObject _toolParameters;
};

#endif // LUAPLUGIN_H
