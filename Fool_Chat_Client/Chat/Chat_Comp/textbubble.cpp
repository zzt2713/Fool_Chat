#include "textbubble.h"
#include <QTextBlock>
#include <QAbstractTextDocumentLayout>
#include <QtMath>
#include "ElaTheme.h"
#include "uitokens.h"
#include "bubblestyle.h"

TextBubble::TextBubble(ChatRole role, const QString &text, QWidget *parent)
    :BubbleFrame(role, parent)
{
    m_pTextEdit = new QTextEdit();
    m_pTextEdit->setReadOnly(true);
    m_pTextEdit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_pTextEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_pTextEdit->installEventFilter(this);
    setWidget(m_pTextEdit);

    // 字号与文字色都来自当前气泡样式插件；没装插件时用内置默认（14px + 主题文字色）。
    // 必须先设字体再量宽度：setPlainText 内部会调 updateMaxWidth，
    // 若字体还没生效，量出来的是默认字体的宽度，字号一变就折行。
    auto applyStyle = [this]() {
        const BubbleSideStyle s = sideStyle();
        QFont f("Microsoft YaHei");
        f.setPixelSize(s.fontSize > 0 ? s.fontSize : 14);
        m_pTextEdit->setFont(f);
        const QColor textColor = s.textColor.isEmpty()
                                     ? UITokens->text()
                                     : QColor(s.textColor);
        m_pTextEdit->setStyleSheet(
            QStringLiteral("QTextEdit{background:transparent;border:none;color:%1;}")
                .arg(UiTokens::qss(textColor.isValid() ? textColor : UITokens->text())));
        // 字号变了必须重新量宽度，否则气泡会按旧字体宽度折行
        updateMaxWidth();
        this->update(); // 气泡底色也在主题里（BubbleFrame 自绘），一并重绘
    };
    applyStyle();
    setPlainText(text);
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, m_pTextEdit, applyStyle);
    connect(BubbleStyleMgr::instance(), &BubbleStyleMgr::sigStyleChanged, m_pTextEdit, applyStyle);
}

bool TextBubble::eventFilter(QObject *o, QEvent *e)
{
    if(m_pTextEdit == o && e->type() == QEvent::Paint)
    {
        adjustTextHeight(); //PaintEvent中设置
    }
    return BubbleFrame::eventFilter(o, e);
}

void TextBubble::adjustTextHeight()
{
    QTextDocument *doc = m_pTextEdit->document();
    // updateMaxWidth 会把排版宽度置成自然宽，这里恢复成 QTextEdit 同款的视口宽度再量
    const int vw = m_pTextEdit->viewport()->width();
    if (vw > 0) {
        doc->setPageSize(QSize(vw, -1));
    }
    // 文档整体尺寸与滚动条判定同源（含段落间距和文档边距）：气泡取它，不矮（可滚）也不胖（留白）
    const int contentHeight = qCeil(doc->documentLayout()->documentSize().height());
    int vMargin = this->layout()->contentsMargins().top();
    setFixedHeight(contentHeight + vMargin * 2);
}

void TextBubble::setPlainText(const QString &text)
{
    m_pTextEdit->setPlainText(text);
    updateMaxWidth();
}

void TextBubble::setMarkdownText(const QString& text)
{
    m_pTextEdit->document()->setMarkdown(text);
    updateMaxWidth();
    adjustTextHeight();
}

void TextBubble::updateMaxWidth()
{
    qreal doc_margin = m_pTextEdit->document()->documentMargin();
    int margin_left = this->layout()->contentsMargins().left();
    int margin_right = this->layout()->contentsMargins().right();

    // 获取整个文档的理想宽度
    m_pTextEdit->document()->setTextWidth(-1); // 先取消固定宽度
    QSizeF doc_size = m_pTextEdit->document()->size();
    int max_width = doc_size.width();

    // 设置这个气泡的最大宽度
    setMaximumWidth(max_width + doc_margin * 2 + (margin_left + margin_right));
}

