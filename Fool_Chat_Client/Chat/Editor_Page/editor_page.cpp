#include "editor_page.h"
#include "ElaCodeEditor.h"
#include "ElaComboBox.h"
#include "ElaScrollPageArea.h"
#include "ElaText.h"
#include "ElaPushButton.h"
#include "ElaIcon.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFileDialog>
#include "ElaTheme.h"
#include <QEvent>
#include <QTimer>
#include "editor_page.h"
#include "ElaCodeEditor.h"
#include "ElaComboBox.h"
#include "ElaScrollPageArea.h"
#include "ElaText.h"
#include "ElaPushButton.h"
#include "ElaIcon.h"
#include "ElaMarkdownViewer.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFileDialog>
#include "qsplitter.h"
#include "ElaPlainTextEdit.h"
#include "ElaDialog.h"
#include <QProcess>
#include <QFontDatabase>
#include <QStandardPaths>
#include <QTextCursor>

static QString getCppDemo()
{
    return "// demo...";
}

// 脚本语言在 Windows 上的常见命令名差异：python 通常不是 python3
// 返回完整路径，避免 start() 二次解析时命中不同位置
QString EditorPage::findInterpreter(const QStringList& candidates)
{
    for (const QString& name : candidates) {
        const QString path = QStandardPaths::findExecutable(name);
        if (path.isEmpty()) {
            continue;
        }
        // 跳过 Windows 应用商店的重定向存根：它不是解释器本体，
        // 直接执行会返回 9009（命令不存在）
        if (path.contains(QLatin1String("WindowsApps"), Qt::CaseInsensitive)) {
            continue;
        }
        return path;
    }
    return QString();
}

EditorPage::EditorPage(QWidget *parent)
    : Page_Base(parent), _index(0)
{
    setWindowTitle("代码编辑器");
    createCustomWidget("支持行号显示与多语言语法高亮\n");

    QWidget *centralWidget = new QWidget(this);
    centralWidget->setWindowTitle("代码编辑器");
    ElaComboBox *langCombo = new ElaComboBox(this);
    langCombo->addItems({"C++", "C", "C#", "Python", "JavaScript", "Lua", "Rust", "PHP", "Markdown"});
    langCombo->setCurrentIndex(0);

    ElaPushButton *insertFileBtn = new ElaPushButton("插入文件", this);
    insertFileBtn->setElaIcon(ElaIconType::FileImport);
    insertFileBtn->setFixedWidth(150);

    ElaPushButton *saveFileBtn = new ElaPushButton("保存文件", this);
    saveFileBtn->setElaIcon(ElaIconType::FileArrowDown);
    saveFileBtn->setFixedWidth(150);

    ElaPushButton *runBtn = new ElaPushButton("运行", this);
    runBtn->setElaIcon(ElaIconType::CirclePlay);
    runBtn->setFixedWidth(120);

    ElaScrollPageArea *langArea = new ElaScrollPageArea(this);
    QHBoxLayout *langLayout = new QHBoxLayout(langArea);
    langLayout->addWidget(new ElaText("语言", 15, this));
    langLayout->addWidget(langCombo);
    langLayout->addSpacing(5);
    langLayout->addWidget(insertFileBtn);
    langLayout->addSpacing(5);
    langLayout->addWidget(saveFileBtn);
    langLayout->addSpacing(5);
    langLayout->addWidget(runBtn);
    langLayout->addStretch();

    _codeEditor = new ElaCodeEditor(this);
    _codeEditor->setIsReadOnly(false);
    _codeEditor->setCode(getCppDemo());
    _lastCode = getCppDemo();

    _set_Md = new ElaMarkdownViewer(this);
    _set_Md->setBorderRadius(8);
    _set_Md->setMarkdown(getCppDemo());
    _set_Md->setVisible(_index == 8);

    // 输出窗口按需创建，见 ensureOutputDialog()
    _outputDlg = nullptr;
    _outputView = nullptr;

    _proc = new QProcess(this);
    _proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(_proc, &QProcess::readyReadStandardOutput, this, [this]() {
        appendOutput(QString::fromLocal8Bit(_proc->readAllStandardOutput()));
    });
    connect(_proc, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        if (status == QProcess::CrashExit) {
            appendOutput("\n[进程被终止]\n");
        } else {
            appendOutput(QString("\n[进程结束，退出码 %1]\n").arg(exitCode));
        }
    });
    connect(_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            appendOutput("\n[启动失败：找不到解释器]");
        }
    });

    _updateTimer = new QTimer(this);
    _updateTimer->setInterval(300);

    connect(_updateTimer, &QTimer::timeout, this, [=]() {
        if (_index != 8) {
            return;
        }

        QString currentCode = _codeEditor->getCode();

        if (currentCode != _lastCode) {
            _lastCode = currentCode;
            _set_Md->setMarkdown(currentCode);
        }
    });

    _updateTimer->start();

    // 语言切换
    connect(langCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [=](int index) {
        _index = index;

        if (index < 8) {  // 代码模式
            _codeEditor->setLanguage(static_cast<ElaCodeEditor::Language>(index));
            _codeEditor->setCode(_codeEditor->getCode());
            _lastCode = _codeEditor->getCode();
            _set_Md->setVisible(false);  // 隐藏预览
        } else {  // Markdown 模式
            _codeEditor->setLanguage(ElaCodeEditor::Language::CPP);
            _codeEditor->setCode(_codeEditor->getCode());
            _lastCode =_codeEditor->getCode();
            _set_Md->setVisible(true);  // 显示预览
            _set_Md->setMarkdown(_codeEditor->getCode());
        }
    });

    connect(insertFileBtn, &ElaPushButton::clicked, this, [=]() {
        QString fileName = QFileDialog::getOpenFileName(
            this,
            "选择文件",
            "",
            "文本文件 (*.txt *.cpp *.h *.py *.js *.php *.md);;所有文件 (*.*)"
            );
        if (!fileName.isEmpty()) {
            QFile file(fileName);
            if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QString content = QString::fromUtf8(file.readAll());
                _codeEditor->setCode(content);
                _lastCode = content;

                if (_index == 8) {
                    _set_Md->setMarkdown(content);
                }
                file.close();
            }
        }
    });

    // 保存文件
    connect(saveFileBtn, &ElaPushButton::clicked, this, [=]() {
        QString saveFile("");
        QString extension("");
        switch(_index) {
        case 0: saveFile = "C++ 文件(*.cpp)"; extension = "未命名.cpp"; break;
        case 1: saveFile = "C 文件 (*.c)"; extension = "未命名.c"; break;
        case 2: saveFile = "C# 文件 (*.cs)"; extension = "未命名.cs"; break;
        case 3: saveFile = "Python 文件 (*.py)"; extension = "未命名.py"; break;
        case 4: saveFile = "JavaScript 文件 (*.js)"; extension = "未命名.js"; break;
        case 5: saveFile = "Lua 文件 (*.lua)"; extension = "未命名.lua"; break;
        case 6: saveFile = "Rust 文件 (*.rs)"; extension = "未命名.rs"; break;
        case 7: saveFile = "PHP 文件 (*.php)"; extension = "未命名.php"; break;
        case 8: saveFile = "Markdown 文件 (*.md)"; extension = "未命名.md"; break;
        }

        QString fileName = QFileDialog::getSaveFileName(
            this,
            "保存文件",
            extension,
            saveFile + ";; 文本文件 (*.txt);;所有文件 (*.*)"
            );
        if (!fileName.isEmpty()) {
            QFile file(fileName);
            if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                file.write(_codeEditor->getCode().toUtf8());
                file.close();
            }
        }
    });

    connect(runBtn, &ElaPushButton::clicked, this, [this]() {
        runCode();
    });

    // 代码编辑器与 Markdown 预览左右分屏
    QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->addWidget(_codeEditor);
    splitter->addWidget(_set_Md);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);

    QVBoxLayout *centerVLayout = new QVBoxLayout(centralWidget);
    centerVLayout->setContentsMargins(0, 0, 0, 0);
    centerVLayout->addWidget(langArea);
    centerVLayout->addWidget(splitter);

    addCentralWidget(centralWidget, true, false, 0);

    // 主题切换
    connect(eTheme, &ElaTheme::themeModeChanged, langCombo, [=]() {
        if (eTheme->getThemeMode() == ElaThemeType::Dark) {
            langCombo->setStyleSheet("QComboBox { color: white; } QComboBox QAbstractItemView { color: white; background-color: #1E1E1E; }");
        } else {
            langCombo->setStyleSheet("QComboBox { color: black; } QComboBox QAbstractItemView { color: black; }");
        }
        langCombo->update();
    });
}

void EditorPage::ensureOutputDialog()
{
    if (_outputDlg != nullptr) {
        return;
    }

    _outputDlg = new ElaDialog(this->window());
    _outputDlg->setAttribute(Qt::WA_DeleteOnClose);
    _outputDlg->setWindowTitle("运行输出");
    _outputDlg->setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    _outputDlg->resize(760, 420);

    _outputView = new ElaPlainTextEdit(_outputDlg);
    _outputView->setReadOnly(true);
    _outputView->setMaximumBlockCount(2000);
    QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    monoFont.setPointSize(10);
    _outputView->setFont(monoFont);
    _outputView->setPlaceholderText("运行输出将显示在此处");

    QVBoxLayout *layout = new QVBoxLayout(_outputDlg);
    layout->setContentsMargins(16, 12, 16, 16);
    layout->addWidget(_outputView);

    // 窗口被关闭时同步置空，避免后续访问悬空指针
    connect(_outputDlg, &QObject::destroyed, this, [this]() {
        _outputDlg = nullptr;
        _outputView = nullptr;
    });
}

void EditorPage::appendOutput(const QString& text)
{
    if (text.isEmpty() || _outputView == nullptr) {
        return;
    }
    _outputView->moveCursor(QTextCursor::End);
    _outputView->insertPlainText(text);
    _outputView->moveCursor(QTextCursor::End);
}

void EditorPage::stopRun()
{
    if (_proc->state() != QProcess::NotRunning) {
        _proc->kill();
    }
}

void EditorPage::runCode()
{
    if (_proc->state() != QProcess::NotRunning) {
        ensureOutputDialog();
        appendOutput("\n[上一次运行尚未结束，请等待或终止]\n");
        return;
    }

    ensureOutputDialog();

    // 下拉框顺序：0 C++ / 1 C / 2 C# / 3 Python / 4 JavaScript / 5 Lua / 6 Rust / 7 PHP / 8 Markdown
    QString program;
    QStringList args;
    switch (_index) {
    case 3: {
        program = findInterpreter({"python3", "python"});
        if (program.isEmpty()) {
            appendOutput("[未找到 Python 解释器，请先安装]\n");
            return;
        }
        args << "-c";
        break;
    }
    case 4: {
        program = findInterpreter({"node", "nodejs"});
        if (program.isEmpty()) {
            appendOutput("[未找到 Node.js 解释器，请先安装]\n");
            return;
        }
        args << "-e";
        break;
    }
    case 5: {
        program = findInterpreter({"lua", "lua5.4", "lua5.3"});
        if (program.isEmpty()) {
            appendOutput("[未找到 Lua 解释器，请先安装]\n");
            return;
        }
        args << "-e";
        break;
    }
    case 7: {
        program = findInterpreter({"php"});
        if (program.isEmpty()) {
            appendOutput("[未找到 PHP 解释器，请先安装]\n");
            return;
        }
        args << "-r";
        break;
    }
    default:
        appendOutput("[当前语言需要编译，暂不支持直接运行]\n");
        return;
    }

    args << _codeEditor->getCode();

    if (_outputDlg != nullptr && !_outputDlg->isVisible()) {
        _outputDlg->moveToCenter();
        _outputDlg->show();
    }

    appendOutput("────────── 开始运行 ──────────\n");
    _proc->start(program, args);
}

EditorPage::~EditorPage()
{
    // 页面销毁时终止残留进程，避免孤儿进程
    if (_proc != nullptr && _proc->state() != QProcess::NotRunning) {
        _proc->kill();
        _proc->waitForFinished(1000);
    }
}
