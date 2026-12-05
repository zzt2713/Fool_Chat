#include "chatitembase.h"
#include "pixmaputil.h"
#include "themedtext.h"
#include "uitokens.h"
#include <QTextEdit>
#include <QContextMenuEvent>
#include <QMetaObject>

ChatItemBase::ChatItemBase(ChatRole role, QWidget *parent):QWidget(parent),_role(role)
{
    // 用户昵称
    _pNameLabel = new ElaText();
    _pNameLabel->setObjectName("chat_user_name");
    // 不设 TextStyle 则颜色不跟主题走，暗黑下会是黑字
    _pNameLabel->setTextStyle(ElaTextType::Body);
    BindMutedTextToTheme(_pNameLabel);
    QFont font("Microsoft YaHei");
    // 统一像素制：与气泡正文（14px）拉开一档，作为次级信息
    font.setPixelSize(11);
    _pNameLabel->setFont(font);
    _pNameLabel->setFixedHeight(16);

    // 用户头像
    _pIconLabel = new QLabel();
    _pIconLabel->setScaledContents(false);
    _pIconLabel->setFixedSize(38,38);
    _pIconLabel->installEventFilter(this);

    _pBubble = new QWidget();

    QGridLayout *pGLayout = new QGridLayout();
    pGLayout->setVerticalSpacing(4);
    pGLayout->setHorizontalSpacing(4);
    pGLayout->setContentsMargins(4,4,4,4);

    QSpacerItem *pSpacer = new QSpacerItem(40, 20, QSizePolicy::Expanding, QSizePolicy::Minimum);
    if(_role == ChatRole::Self)
    {
        // 自己发的消息不显示昵称，隐藏而非置空，避免留下空行
        _pNameLabel->hide();
        pGLayout->addWidget(_pNameLabel, 0,1, 1,1);
        pGLayout->addWidget(_pIconLabel, 0, 2, 2,1, Qt::AlignTop);
        pGLayout->addItem(pSpacer, 1, 0, 1, 1);
        pGLayout->addWidget(_pBubble, 1,1, 1,1);
        pGLayout->setColumnStretch(0, 2);
        pGLayout->setColumnStretch(1, 3);
    }else{
        _pNameLabel->setContentsMargins(10,0,0,0);
        _pNameLabel->setAlignment(Qt::AlignLeft);
        pGLayout->addWidget(_pIconLabel, 0, 0, 2,1, Qt::AlignTop);
        pGLayout->addWidget(_pNameLabel, 0,1, 1,1);
        pGLayout->addWidget(_pBubble, 1,1, 1,1);
        pGLayout->addItem(pSpacer, 2, 2, 1, 1);
        pGLayout->setColumnStretch(1, 3);
        pGLayout->setColumnStretch(2, 2);
    }
    this->setLayout(pGLayout);
}

void ChatItemBase::setShowName(bool show)
{
    // 自己发的消息永远不显示昵称
    _pNameLabel->setVisible(show && _role != ChatRole::Self);
}

void ChatItemBase::setUserName(const QString &name)
{
    _pNameLabel->setText(name);
}

void ChatItemBase::setUserIcon(const QPixmap &icon)
{
    // 高保真圆形头像（与列表一致），避免 setScaledContents 二次拉伸发糊
    _pIconLabel->setPixmap(PixmapUtil::round(icon, QSize(38, 38), devicePixelRatioF()));
}

void ChatItemBase::setUserId(int uid)
{
    _userId = uid;
}

void ChatItemBase::setFontScale(qreal scale)
{
    // 自绘回执卡（ToolUiCard）自己维护基准字号，交给它的 fontScale 属性。
    // 用 invokeMethod 而不是 setProperty：动态属性不会触发 Q_PROPERTY 的 setter
    if (_pBubble != nullptr && _pBubble->metaObject()->indexOfProperty("fontScale") >= 0) {
        QMetaObject::invokeMethod(_pBubble, "setFontScale", Q_ARG(qreal, scale));
    }
    for (QTextEdit* edit : _pBubble->findChildren<QTextEdit*>()) {
        QFont f = edit->font();
        // 字号统一像素制：首次记录基准像素字号，之后按比例缩放
        if (_baseFontPx <= 0) {
            _baseFontPx = f.pixelSize() > 0 ? f.pixelSize() : 14;
        }
        f.setPixelSize(qMax(10, qRound(_baseFontPx * scale)));
        edit->setFont(f);
    }
}

void ChatItemBase::setSendStatus(int st)
{
    if (_pStatus == nullptr) {
        _pStatus = new ElaText(this);
        _pStatus->setWordWrap(false);
        _pStatus->setTextPixelSize(10);
        _pStatus->installEventFilter(this);
        auto* grid = qobject_cast<QGridLayout*>(layout());
        if (grid != nullptr) {
            grid->addWidget(_pStatus, 2, 1, 1, 1,
                            _role == ChatRole::Self ? Qt::AlignRight : Qt::AlignLeft);
        }
    }
    _sendStatus = st;
    if (st == 0) {
        _pStatus->setText(QStringLiteral("发送中…"));
        _pStatus->setStyleSheet(QStringLiteral("color: %1;").arg(UiTokens::qss(UITokens->textMuted())));
        _pStatus->setCursor(Qt::ArrowCursor);
    }
    else if (st == 1) {
        _pStatus->setText(QStringLiteral("已送达"));
        _pStatus->setStyleSheet(QStringLiteral("color: %1;").arg(UiTokens::qss(UITokens->textMuted())));
        _pStatus->setCursor(Qt::ArrowCursor);
    }
    else {
        _pStatus->setText(QStringLiteral("发送失败，点击重试"));
        _pStatus->setStyleSheet(QStringLiteral("color: %1;").arg(UiTokens::qss(UITokens->danger())));
        _pStatus->setCursor(Qt::PointingHandCursor);
    }
}

QString ChatItemBase::textContent() const
{
    for (QTextEdit* edit : _pBubble->findChildren<QTextEdit*>()) {
        return edit->toPlainText();
    }
    return QString();
}

void ChatItemBase::contextMenuEvent(QContextMenuEvent* event)
{
    emit sigContextMenuRequested(event->globalPos(), this);
    event->accept();
}

bool ChatItemBase::eventFilter(QObject* watched, QEvent* event)
{
    // 点击"发送失败"状态文字 → 重试
    if (watched == _pStatus && event->type() == QEvent::MouseButtonPress && _sendStatus == 2) {
        emit sigRetrySend(this);
        return true;
    }
    // 气泡内部任意位置右键 → 统一弹条目菜单（拦截后抑制 QTextEdit 自带菜单）
    if (event->type() == QEvent::ContextMenu && _pBubble != nullptr &&
        qobject_cast<QWidget*>(watched) != nullptr &&
        (watched == _pBubble || _pBubble->isAncestorOf(qobject_cast<QWidget*>(watched)))) {
        auto* ce = static_cast<QContextMenuEvent*>(event);
        emit sigContextMenuRequested(ce->globalPos(), this);
        return true;
    }
    if (watched == _pIconLabel && event->type() == QEvent::MouseButtonPress) {
        if (_userId > 0) {
            emit sigIconClicked(_userId);
        }
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void ChatItemBase::setWidget(QWidget *w)
{
    QGridLayout *pGLayout = (qobject_cast<QGridLayout *>)(this->layout());
    pGLayout->replaceWidget(_pBubble, w);
    delete _pBubble;
    _pBubble = w;
    // 右键会被气泡内部控件（QTextEdit 等）消费，装过滤器统一截获
    if (_pBubble != nullptr) {
        _pBubble->installEventFilter(this);
        for (QWidget* child : _pBubble->findChildren<QWidget*>()) {
            child->installEventFilter(this);
        }
    }
}
