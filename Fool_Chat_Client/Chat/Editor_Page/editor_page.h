#ifndef EDITOR_PAGE_H
#define EDITOR_PAGE_H
#include "../Chat_Comp/page_base.h"
#include "ElaMarkdownViewer.h"
#include "../src/core/runenv.h"

class ElaCodeEditor;
class ElaDialog;
class ElaPlainTextEdit;
class QProcess;
// editor_page.h
class EditorPage : public Page_Base {
    Q_OBJECT
public:
    explicit EditorPage(QWidget *parent = nullptr);
    ~EditorPage() override;

private:
    // 按当前语言选择解释器并执行代码
    void runCode();
    void stopRun();
    void appendOutput(const QString& text);
    // 首次运行时创建输出窗口；后续复用，避免重复建窗
    void ensureOutputDialog();
    // 运行环境缺失时的提示框：给出安装建议与下载入口
    void showEnvMissingDialog(const RunEnv& env);
    // 环境配置面板：列出各语言检测状态
    void showEnvConfigDialog();
    // 编译型语言：写临时文件 → 编译 → 运行产物
    void runCompiled(const RunEnv& env);

    ElaCodeEditor *_codeEditor;
    ElaMarkdownViewer *_set_Md;
    ElaDialog *_outputDlg;
    ElaPlainTextEdit *_outputView;
    QProcess *_proc;
    QTimer *_updateTimer;
    QString _lastCode;
    int _index;
    QString _srcPath;   // 编译型语言的临时源码路径
    QString _exePath;   // 编译产物路径
};


#endif // EDITOR_PAGE_H
