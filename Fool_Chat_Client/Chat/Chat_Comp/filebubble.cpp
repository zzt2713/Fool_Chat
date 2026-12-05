#include "filebubble.h"

#include "uitokens.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QUrl>
#include <QVBoxLayout>

namespace {
// 把字节数转成人读的大小
QString humanSize(qint64 bytes)
{
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if (bytes < 1024 * 1024) {
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    }
    if (bytes < 1024LL * 1024 * 1024) {
        return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    }
    return QStringLiteral("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}
} // namespace

FileBubble::FileBubble(ChatRole role, const QString& filePath, QWidget* parent)
    : BubbleFrame(role, parent)
    , _filePath(filePath)
{
    const QFileInfo info(filePath);

    auto* box = new QWidget();
    box->setAttribute(Qt::WA_StyledBackground, false);
    box->setCursor(Qt::PointingHandCursor);
    box->setToolTip(QStringLiteral("点击用系统默认程序打开"));

    auto* row = new QHBoxLayout(box);
    row->setContentsMargins(2, 2, 6, 2);
    row->setSpacing(10);

    // 左侧文件图标：用主题色文字色画一个方块，避免依赖外部资源
    _iconLabel = new QLabel(box);
    _iconLabel->setFixedSize(36, 36);
    _iconLabel->setAlignment(Qt::AlignCenter);
    _iconLabel->setText(QStringLiteral("📄"));
    row->addWidget(_iconLabel, 0, Qt::AlignVCenter);

    auto* textCol = new QVBoxLayout();
    textCol->setSpacing(3);
    textCol->setContentsMargins(0, 0, 0, 0);

    _nameLabel = new QLabel(box);
    _nameLabel->setText(info.fileName());
    _nameLabel->setMaximumWidth(220);
    _nameLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 13px;").arg(UiTokens::qss(UITokens->text())));
    textCol->addWidget(_nameLabel);

    _sizeLabel = new QLabel(box);
    _sizeLabel->setText(humanSize(info.size()));
    _sizeLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 11px;").arg(UiTokens::qss(UITokens->textSecondary())));
    textCol->addWidget(_sizeLabel);

    row->addLayout(textCol);
    setWidget(box);

    box->installEventFilter(this);
}

void FileBubble::openFile()
{
    if (_filePath.isEmpty()) {
        return;
    }
    if (!QFileInfo::exists(_filePath)) {
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(_filePath));
}

// 点击气泡打开文件：事件先经过本类，再交给基类
void FileBubble::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        openFile();
        event->accept();
        return;
    }
    BubbleFrame::mousePressEvent(event);
}
