#ifndef FILEBUBBLE_H
#define FILEBUBBLE_H

#include "bubbleframe.h"

#include <QString>

class QLabel;

/**
 * 文件消息气泡
 *
 * 当前协议没有文件上传能力，服务端只存文本，因此这里只做「本地展示」：
 * 显示文件名 + 大小 + 图标，点击用系统默认程序打开。
 * 跨端发送时对方只会收到占位文本，等上传链路就绪后再补。
 */
class FileBubble : public BubbleFrame
{
    Q_OBJECT
public:
    // filePath 为本地绝对路径
    explicit FileBubble(ChatRole role, const QString& filePath, QWidget* parent = nullptr);

    QString filePath() const { return _filePath; }

protected:
    // 点击气泡用系统默认程序打开文件
    void mousePressEvent(QMouseEvent* event) override;

private:
    void openFile();

    QString _filePath;
    QLabel* _iconLabel{nullptr};
    QLabel* _nameLabel{nullptr};
    QLabel* _sizeLabel{nullptr};
};

#endif // FILEBUBBLE_H
