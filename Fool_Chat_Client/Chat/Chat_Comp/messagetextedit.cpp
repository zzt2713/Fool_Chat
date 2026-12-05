#include "MessageTextEdit.h"
#include <QDebug>
#include <QMessageBox>
#include <QMenu>
#include <ElaMenu.h>
#include <QGuiApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QPainterPath>
#include "uitokens.h"


MessageTextEdit::MessageTextEdit(QWidget *parent)
    : QTextEdit(parent)
{
    // 高度由 .ui / 外层 splitter 决定，这里不能再写死上限（原来 60 会盖掉 .ui 的 96）
    setMaximumHeight(QWIDGETSIZE_MAX);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
}

MessageTextEdit::~MessageTextEdit()
{

}

QVector<MsgInfo> MessageTextEdit::getMsgList()
{
    mGetMsgList.clear();

    QString doc = this->document()->toPlainText();
    QString text="";//存储文本信息
    int indexUrl = 0;
    int count = mMsgList.size();

    for(int index=0; index<doc.size(); index++)
    {
        if(doc[index]==QChar::ObjectReplacementCharacter)
        {
            if(!text.isEmpty())
            {
                QPixmap pix;
                insertMsgList(mGetMsgList,"text",text,pix);
                text.clear();
            }
            while(indexUrl<count)
            {
                MsgInfo msg =  mMsgList[indexUrl];
                if(this->document()->toHtml().contains(msg.content,Qt::CaseSensitive))
                {
                    indexUrl++;
                    mGetMsgList.append(msg);
                    break;
                }
                indexUrl++;
            }
        }
        else
        {
            text.append(doc[index]);
        }
    }
    if(!text.isEmpty())
    {
        QPixmap pix;
        insertMsgList(mGetMsgList,"text",text,pix);
        text.clear();
    }
    mMsgList.clear();
    this->clear();
    return mGetMsgList;
}

void MessageTextEdit::dragEnterEvent(QDragEnterEvent *event)
{
    if(event->source()==this)
        event->ignore();
    else
        event->accept();
}

void MessageTextEdit::dropEvent(QDropEvent *event)
{
    insertFromMimeData(event->mimeData());
    event->accept();
}

void MessageTextEdit::contextMenuEvent(QContextMenuEvent *event)
{
    // 统一用 ElaMenu：原生 QMenu 不跟随主题
    ElaMenu menu(this);

    QAction* undoAct = menu.addAction(QStringLiteral("撤销"));
    undoAct->setEnabled(document()->isUndoAvailable());
    connect(undoAct, &QAction::triggered, this, &QTextEdit::undo);

    menu.addSeparator();

    const bool hasSel = textCursor().hasSelection();
    QAction* cutAct = menu.addAction(QStringLiteral("剪切"));
    cutAct->setEnabled(hasSel);
    connect(cutAct, &QAction::triggered, this, &QTextEdit::cut);

    QAction* copyAct = menu.addAction(QStringLiteral("复制"));
    copyAct->setEnabled(hasSel);
    connect(copyAct, &QAction::triggered, this, &QTextEdit::copy);

    QAction* pasteAct = menu.addAction(QStringLiteral("粘贴"));
    pasteAct->setEnabled(!QGuiApplication::clipboard()->text().isEmpty());
    connect(pasteAct, &QAction::triggered, this, &QTextEdit::paste);

    QAction* delAct = menu.addAction(QStringLiteral("删除"));
    delAct->setEnabled(hasSel);
    connect(delAct, &QAction::triggered, this, [this]() {
        textCursor().removeSelectedText();
    });

    menu.addSeparator();

    QAction* selAllAct = menu.addAction(QStringLiteral("全选"));
    connect(selAllAct, &QAction::triggered, this, &QTextEdit::selectAll);

    QAction* clearAct = menu.addAction(QStringLiteral("清空输入"));
    clearAct->setEnabled(!toPlainText().isEmpty());
    connect(clearAct, &QAction::triggered, this, &QTextEdit::clear);

    menu.exec(event->globalPos());
}

void MessageTextEdit::keyPressEvent(QKeyEvent *e)
{
    // Enter 发送；Shift/Alt+Enter 换行
    if((e->key()==Qt::Key_Enter||e->key()==Qt::Key_Return)&& !(e->modifiers() & (Qt::ShiftModifier | Qt::AltModifier)))
    {
        emit send();
        return;
    }
    QTextEdit::keyPressEvent(e);
}

void MessageTextEdit::insertFileFromUrl(const QStringList &urls)
{
    if(urls.isEmpty())
        return;

    foreach (QString url, urls){
        if(isImage(url))
            insertImages(url);
        else
            insertTextFile(url);
    }
}

void MessageTextEdit::insertImages(const QString &url)
{
    QImage image(url);
    //按比例缩放图片
    if(image.width()>120||image.height()>80)
    {
        if(image.width()>image.height())
        {
            image =  image.scaledToWidth(120,Qt::SmoothTransformation);
        }
        else
            image = image.scaledToHeight(80,Qt::SmoothTransformation);
    }
    QTextCursor cursor = this->textCursor();
    // QTextDocument *document = this->document();
    // document->addResource(QTextDocument::ImageResource, QUrl(url), QVariant(image));
    cursor.insertImage(image,url);

    insertMsgList(mMsgList,"image",url,QPixmap::fromImage(image));
}

void MessageTextEdit::insertTextFile(const QString &url)
{
    QFileInfo fileInfo(url);
    if(fileInfo.isDir())
    {
        QMessageBox::information(this,"提示","只允许拖拽单个文件!");
        return;
    }

    if(fileInfo.size()>100*1024*1024)
    {
        QMessageBox::information(this,"提示","发送的文件大小不能大于100M");
        return;
    }

    QPixmap pix = getFileIconPixmap(url);
    QTextCursor cursor = this->textCursor();
    cursor.insertImage(pix.toImage(), url);
    // 连续拖多个文件时不粘连，插一个空格分隔
    cursor.insertText(QStringLiteral(" "));
    insertMsgList(mMsgList,"file",url,pix);
}

bool MessageTextEdit::canInsertFromMimeData(const QMimeData *source) const
{
    return QTextEdit::canInsertFromMimeData(source);
}

void MessageTextEdit::insertFromMimeData(const QMimeData *source)
{
    // 先检查是否是文件拖拽
    if (source->hasUrls())
    {
        // 处理文件拖拽
        QList<QUrl> urlList = source->urls();
        QStringList urls;
        foreach (QUrl url, urlList) {
            urls.append(url.toLocalFile());
        }

        foreach (QString url, urls)
        {
            if(isImage(url))
                insertImages(url);
            else
                insertTextFile(url);
        }
    }
    else
    {
        // 普通文本粘贴，调用父类处理
        QTextEdit::insertFromMimeData(source);
    }
}

bool MessageTextEdit::isImage(QString url)
{
    QString imageFormat = "bmp,jpg,png,tif,gif,pcx,tga,exif,fpx,svg,psd,cdr,pcd,dxf,ufo,eps,ai,raw,wmf,webp";
    QStringList imageFormatList = imageFormat.split(",");
    QFileInfo fileInfo(url);
    QString suffix = fileInfo.suffix();
    if(imageFormatList.contains(suffix,Qt::CaseInsensitive)){
        return true;
    }
    return false;
}

void MessageTextEdit::insertMsgList(QVector<MsgInfo> &list, QString flag, QString text, QPixmap pix)
{
    MsgInfo msg;
    msg.msgFlag=flag;
    msg.content = text;
    msg.pixmap = pix;
    list.append(msg);
}

QStringList MessageTextEdit::getUrl(QString text)
{
    QStringList urls;
    if(text.isEmpty()) return urls;

    QStringList list = text.split("\n");
    foreach (QString url, list) {
        if(!url.isEmpty()){
            QStringList str = url.split("///");
            if(str.size()>=2)
                urls.append(str.at(1));
        }
    }
    return urls;
}

// 输入框里的文件预览块：图标 + 文件名 + 大小，圆角卡片样式
// 关键点：
//   1. 按 devicePixelRatio 画到物理像素，高 DPI 下不发糊
//   2. 颜色取主题 token，暗色主题下不再是黑字
//   3. 文件名按固定宽度省略，避免长名字把输入框撑爆
QPixmap MessageTextEdit::getFileIconPixmap(const QString &url)
{
    QFileIconProvider provider;
    const QFileInfo fileInfo(url);
    const QIcon icon = provider.icon(fileInfo);
    const QString sizeText = getFileSize(fileInfo.size());

    const qreal dpr = devicePixelRatioF() > 0 ? devicePixelRatioF() : 1.0;

    // 逻辑尺寸（单位：像素，未乘 dpr）
    constexpr int kHeight = 52;
    constexpr int kIconSize = 32;
    constexpr int kPadX = 10;
    constexpr int kPadY = 8;
    constexpr int kGap = 10;
    constexpr int kTextMaxWidth = 180;

    QFont nameFont = font();
    nameFont.setPixelSize(13);
    QFont sizeFont = font();
    sizeFont.setPixelSize(11);

    const QFontMetrics nameFm(nameFont);
    const QFontMetrics sizeFm(sizeFont);
    const QString elidedName =
        nameFm.elidedText(fileInfo.fileName(), Qt::ElideMiddle, kTextMaxWidth);
    const int textW = qMax(nameFm.horizontalAdvance(elidedName),
                           sizeFm.horizontalAdvance(sizeText));

    const int width = kPadX + kIconSize + kGap + textW + kPadX;

    QPixmap pix(static_cast<int>(width * dpr), static_cast<int>(kHeight * dpr));
    pix.setDevicePixelRatio(dpr);
    pix.fill(Qt::transparent);

    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // 圆角底：用主题的输入框底色，暗色下自然变深
    const QRectF bgRect(0, 0, width, kHeight);
    QColor bg = UITokens->surfaceRaised();
    bg.setAlpha(UITokens->isDark() ? 200 : 235);
    painter.setPen(Qt::NoPen);
    painter.setBrush(bg);
    painter.drawRoundedRect(bgRect, 8, 8);

    // 文件图标：按 kIconSize 取原尺寸，不做拉伸变形
    const QRect iconRect(kPadX, (kHeight - kIconSize) / 2, kIconSize, kIconSize);
    painter.drawPixmap(iconRect, icon.pixmap(QSize(kIconSize, kIconSize), dpr));

    // 文字：文件名在上、大小在下，均取主题色
    const int textX = kPadX + kIconSize + kGap;
    const int nameH = nameFm.height();
    const int sizeH = sizeFm.height();
    const int totalTextH = nameH + 2 + sizeH;
    const int textTop = (kHeight - totalTextH) / 2;

    painter.setFont(nameFont);
    painter.setPen(UITokens->text());
    painter.drawText(QRect(textX, textTop, textW, nameH),
                     Qt::AlignLeft | Qt::AlignVCenter, elidedName);

    painter.setFont(sizeFont);
    painter.setPen(UITokens->textSecondary());
    painter.drawText(QRect(textX, textTop + nameH + 2, textW, sizeH),
                     Qt::AlignLeft | Qt::AlignVCenter, sizeText);

    painter.end();
    return pix;
}

QString MessageTextEdit::getFileSize(qint64 size)
{
    QString Unit;
    double num;
    if(size < 1024){
        num = size;
        Unit = "B";
    }
    else if(size < 1024 * 1224){
        num = size / 1024.0;
        Unit = "KB";
    }
    else if(size <  1024 * 1024 * 1024){
        num = size / 1024.0 / 1024.0;
        Unit = "MB";
    }
    else{
        num = size / 1024.0 / 1024.0/ 1024.0;
        Unit = "GB";
    }
    return QString::number(num,'f',2) + " " + Unit;
}

void MessageTextEdit::textEditChanged()
{
    //qDebug() << "text changed!" << endl;
}
