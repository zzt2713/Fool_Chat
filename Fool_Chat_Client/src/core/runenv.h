#ifndef RUNENV_H
#define RUNENV_H

#include <QString>
#include <QStringList>

/**
 * 代码运行环境描述
 *
 * 编辑器支持的语言分三类：
 *   1. 脚本语言（Python/JS/Lua/PHP）—— 找得到解释器就能跑，找不到需用户安装
 *   2. 编译语言（C/C++）—— 需要编译器，可用 Qt 自带的 MSVC/MinGW
 *   3. 其他（C#/Rust/Markdown）—— 当前不支持直接运行
 */
struct RunEnv
{
    /** 语言展示名 */
    QString language;
    /** 解释器或编译器可执行文件路径，空表示不可用 */
    QString executable;
    /** 运行所需命令模板，{file} 会被替换为脚本路径 */
    QStringList baseArgs;
    /** 是否可直接运行 */
    bool runnable = false;
    /** 是否需要先编译（C/C++）；为 true 时 executable 是编译器而非解释器 */
    bool needsCompile = false;
    /** 不可用时的原因说明 */
    QString hint;
    /** 自动检测还是必须用户配置 */
    bool autoDetectable = true;
};

namespace RunEnvMgr
{
/** 按语言下拉框索引返回运行环境 */
RunEnv detect(int languageIndex);

/** 打开对应工具的官方下载页，供用户安装 */
void openDownloadPage(int languageIndex);

/** 环境配置入口：打开系统环境变量设置（Windows）/ 说明对话框 */
void openEnvSettings();
} // namespace RunEnvMgr

#endif // RUNENV_H
