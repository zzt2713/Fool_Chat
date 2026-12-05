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

    // 环境配置入口：查看各语言运行环境状态、打开对应下载页
    ElaPushButton *envBtn = new ElaPushButton("环境配置", this);
    envBtn->setElaIcon(ElaIconType::Gear);
    envBtn->setFixedWidth(140);
    connect(envBtn, &ElaPushButton::clicked, this, [this]() { showEnvConfigDialog(); });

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
    langLayout->addSpacing(5);
    langLayout->addWidget(envBtn);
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

void EditorPage::showEnvMissingDialog(const RunEnv& env)
{
    auto* dlg = new ElaDialog(this->window());
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(QStringLiteral("%1 运行环境").arg(env.language));
    dlg->setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    dlg->resize(520, 240);

    auto* root = new QVBoxLayout(dlg);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(14);

    auto* title = new ElaText(QStringLiteral("无法运行 %1 代码").arg(env.language), 16, dlg);
    root->addWidget(title);

    auto* reason = new ElaText(env.hint, 13, dlg);
    reason->setWordWrap(true);
    root->addWidget(reason);

    auto* typeTip = new ElaText(
        env.autoDetectable
            ? QStringLiteral("该语言可自动检测：安装后重启应用即可使用。")
            : QStringLiteral("该语言需要编译工具链，编辑器暂不支持直接运行。"),
        12, dlg);
    typeTip->setWordWrap(true);
    root->addWidget(typeTip);
    root->addStretch();

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();

    if (env.autoDetectable) {
        auto* downloadBtn = new ElaPushButton("打开下载页", dlg);
        downloadBtn->setFixedSize(130, 36);
        const int langIndex = _index;
        connect(downloadBtn, &ElaPushButton::clicked, dlg, [langIndex]() {
            RunEnvMgr::openDownloadPage(langIndex);
        });
        btnRow->addWidget(downloadBtn);
        btnRow->addSpacing(8);
    }

    auto* envBtn = new ElaPushButton("环境变量设置", dlg);
    envBtn->setFixedSize(150, 36);
    connect(envBtn, &ElaPushButton::clicked, dlg, []() { RunEnvMgr::openEnvSettings(); });
    btnRow->addWidget(envBtn);
    btnRow->addSpacing(8);

    auto* closeBtn = new ElaPushButton("关闭", dlg);
    closeBtn->setFixedSize(100, 36);
    connect(closeBtn, &ElaPushButton::clicked, dlg, &QDialog::close);
    btnRow->addWidget(closeBtn);

    root->addLayout(btnRow);

    dlg->show();
    const QRect hostRect = this->window()->geometry();
    dlg->move(hostRect.center() - dlg->rect().center());
}

void EditorPage::showEnvConfigDialog()
{
    auto* dlg = new ElaDialog(this->window());
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle("运行环境配置");
    dlg->setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    dlg->resize(600, 460);

    auto* root = new QVBoxLayout(dlg);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(10);

    auto* tip = new ElaText("以下是各语言的检测结果，未安装的可点「下载」前往官网。", 13, dlg);
    tip->setWordWrap(true);
    root->addWidget(tip);

    // 逐语言展示检测结果，与下拉框顺序一致
    const QList<int> indices = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    for (int idx : indices) {
        const RunEnv env = RunEnvMgr::detect(idx);

        auto* area = new ElaScrollPageArea(dlg);
        area->setFixedHeight(QWIDGETSIZE_MAX);
        auto* row = new QHBoxLayout(area);
        row->setContentsMargins(12, 8, 12, 8);

        auto* nameText = new ElaText(env.language, 14, area);
        nameText->setFixedWidth(110);
        row->addWidget(nameText);

        QString statusText;
        if (!env.autoDetectable) {
            statusText = QStringLiteral("不支持运行");
        } else if (env.runnable) {
            statusText = QStringLiteral("已检测到：%1").arg(env.executable);
        } else {
            statusText = QStringLiteral("未安装");
        }
        auto* status = new ElaText(statusText, 12, area);
        status->setWordWrap(false);
        row->addWidget(status, 1);

        if (env.autoDetectable && !env.runnable) {
            auto* downloadBtn = new ElaPushButton("下载", area);
            downloadBtn->setFixedSize(80, 30);
            connect(downloadBtn, &ElaPushButton::clicked, dlg, [idx]() {
                RunEnvMgr::openDownloadPage(idx);
            });
            row->addWidget(downloadBtn);
        }

        root->addWidget(area);
    }

    root->addStretch();

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* envBtn = new ElaPushButton("打开环境变量设置", dlg);
    envBtn->setFixedSize(170, 36);
    connect(envBtn, &ElaPushButton::clicked, dlg, []() { RunEnvMgr::openEnvSettings(); });
    btnRow->addWidget(envBtn);
    btnRow->addSpacing(8);
    auto* closeBtn = new ElaPushButton("关闭", dlg);
    closeBtn->setFixedSize(100, 36);
    connect(closeBtn, &ElaPushButton::clicked, dlg, &QDialog::close);
    btnRow->addWidget(closeBtn);
    root->addLayout(btnRow);

    dlg->show();
    const QRect hostRect = this->window()->geometry();
    dlg->move(hostRect.center() - dlg->rect().center());
}

void EditorPage::runCode()
{
    if (_proc->state() != QProcess::NotRunning) {
        ensureOutputDialog();
        appendOutput("\n[上一次运行尚未结束，请等待或终止]\n");
        return;
    }

    // 下拉框顺序：0 C++ / 1 C / 2 C# / 3 Python / 4 JavaScript / 5 Lua / 6 Rust / 7 PHP / 8 Markdown
    const RunEnv env = RunEnvMgr::detect(_index);
    if (!env.runnable) {
        showEnvMissingDialog(env);
        return;
    }

    ensureOutputDialog();

    if (_outputDlg != nullptr && !_outputDlg->isVisible()) {
        _outputDlg->moveToCenter();
        _outputDlg->show();
    }

    // 编译型语言（C/C++）：先写临时文件编译成 exe，再运行
    if (env.needsCompile) {
        runCompiled(env);
        return;
    }

    QString program = env.executable;
    QStringList args = env.baseArgs;
    args << _codeEditor->getCode();

    appendOutput("────────── 开始运行 ──────────\n");
    _proc->start(program, args);
}

void EditorPage::runCompiled(const RunEnv& env)
{
    // 1. 把源码写到临时目录
    const QString tmpDir = QDir::tempPath() + QStringLiteral("/foolchat_editor");
    QDir().mkpath(tmpDir);
    const QString ext = (_index == 0) ? QStringLiteral(".cpp") : QStringLiteral(".c");
    _srcPath = tmpDir + QStringLiteral("/demo") + ext;
    _exePath = tmpDir + QStringLiteral("/demo.exe");

    {
        QFile f(_srcPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            appendOutput("[无法写入临时文件：" + _srcPath + "]\n");
            return;
        }
        QTextStream ts(&f);
        ts.setEncoding(QStringConverter::Utf8);
        ts << _codeEditor->getCode();
    }
    QFile::remove(_exePath);

    appendOutput(QStringLiteral("────────── 开始编译（%1）──────────\n").arg(env.language));

    // 2. 编译
    auto* compiler = new QProcess(this);
    compiler->setProcessChannelMode(QProcess::MergedChannels);
    QStringList args;
    args << _srcPath << QStringLiteral("-o") << _exePath << QStringLiteral("-O0");
    if (_index == 0) {
        // C++ 需要 C++ 标准库；GCC 默认链接，显式指定语言更稳
        args << QStringLiteral("-x") << QStringLiteral("c++");
    }
    compiler->start(env.executable, args);

    if (!compiler->waitForFinished(30000)) {
        compiler->kill();
        compiler->deleteLater();
        appendOutput("[编译超时，已终止]\n");
        return;
    }

    const QString buildLog = QString::fromLocal8Bit(compiler->readAll());
    const int rc = compiler->exitCode();
    compiler->deleteLater();

    if (!buildLog.trimmed().isEmpty()) {
        appendOutput(buildLog);
    }
    if (rc != 0 || !QFile::exists(_exePath)) {
        appendOutput(QStringLiteral("[编译失败，退出码 %1]\n").arg(rc));
        return;
    }

    appendOutput("────────── 编译成功，开始运行 ──────────\n");

    // 3. 运行编译产物
    _proc->start(_exePath, {});
}

EditorPage::~EditorPage()
{
    // 页面销毁时终止残留进程，避免孤儿进程
    if (_proc != nullptr && _proc->state() != QProcess::NotRunning) {
        _proc->kill();
        _proc->waitForFinished(1000);
    }
    // 清理临时源码与可执行文件
    if (!_srcPath.isEmpty()) {
        QFile::remove(_srcPath);
    }
    if (!_exePath.isEmpty()) {
        QFile::remove(_exePath);
    }
}
