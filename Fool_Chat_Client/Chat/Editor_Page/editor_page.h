#ifndef EDITOR_PAGE_H
#define EDITOR_PAGE_H
#include "../Chat_Comp/page_base.h"
#include "ElaMarkdownViewer.h"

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
    // 按当前语言选择解释器并执行代码；不支持的语言直接输出提示
    void runCode();
    void stopRun();
    void appendOutput(const QString& text);
    // 首次运行时创建输出窗口；后续复用，避免重复建窗
    void ensureOutputDialog();
    // 依次尝试候选命令名，返回第一个可用的完整路径；都不可用返回空串
    static QString findInterpreter(const QStringList& candidates);

    ElaCodeEditor *_codeEditor;
    ElaMarkdownViewer *_set_Md;
    ElaDialog *_outputDlg;
    ElaPlainTextEdit *_outputView;
    QProcess *_proc;
    QTimer *_updateTimer;
    QString _lastCode;
    int _index;
};


#endif // EDITOR_PAGE_H
