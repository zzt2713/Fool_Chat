#include "imagecropperdialog.h"

#include "uitokens.h"

#include <ElaPushButton.h>
#include <ElaDef.h>
#include <ElaTheme.h>
#include <ElaText.h>

#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

// ==================== CropAreaWidget ====================

CropAreaWidget::CropAreaWidget(QWidget* parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumSize(560, 380);
    // 背景与虚线用主题色，主题切换要重绘
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, [this]() { update(); });
}

void CropAreaWidget::setImage(const QPixmap& image, qreal aspectRatio)
{
    _image = image;
    _aspect = (aspectRatio > 0.01) ? aspectRatio : (1600.0 / 720.0);
    _display = _image;
    // 初始选区：占显示区域的 80%，居中
    const QRect disp = imageDisplayRect();
    qreal w = disp.width() * 0.8;
    qreal h = w / _aspect;
    if (h > disp.height() * 0.8) {
        h = disp.height() * 0.8;
        w = h * _aspect;
    }
    _sel = QRectF(disp.center().x() - w / 2, disp.center().y() - h / 2, w, h);
    update();
}

QSize CropAreaWidget::sizeHint() const
{
    return QSize(720, 440);
}

QRect CropAreaWidget::imageDisplayRect() const
{
    if (_image.isNull()) {
        return rect();
    }
    // 保持比例缩放到控件里，留 24px 边距
    const QRect avail = rect().adjusted(24, 24, -24, -24);
    const QSize scaled = _image.size().scaled(avail.size(), Qt::KeepAspectRatio);
    return QRect(QPoint(avail.center().x() - scaled.width() / 2,
                        avail.center().y() - scaled.height() / 2),
                 scaled);
}

QPointF CropAreaWidget::toDisplay(const QPointF& pt) const
{
    return pt;
}

QRect CropAreaWidget::cropRectInImage() const
{
    const QRect disp = imageDisplayRect();
    if (disp.isEmpty() || _image.isNull()) {
        return QRect();
    }
    // 控件坐标 → 原图像素坐标
    const qreal scaleX = static_cast<qreal>(_image.width()) / disp.width();
    const qreal scaleY = static_cast<qreal>(_image.height()) / disp.height();
    const qreal x = (_sel.left() - disp.left()) * scaleX;
    const qreal y = (_sel.top() - disp.top()) * scaleY;
    const qreal w = _sel.width() * scaleX;
    const qreal h = _sel.height() * scaleY;
    return QRect(qRound(x), qRound(y), qRound(w), qRound(h)).intersected(_image.rect());
}

CropAreaWidget::DragMode CropAreaWidget::hitTest(const QPointF& pos) const
{
    const qreal hm = kHandleR + 4;
    const auto near = [&](const QPointF& corner) {
        return std::abs(pos.x() - corner.x()) <= hm && std::abs(pos.y() - corner.y()) <= hm;
    };
    if (near(_sel.topLeft())) {
        return DragMode::TopLeft;
    }
    if (near(_sel.topRight())) {
        return DragMode::TopRight;
    }
    if (near(_sel.bottomLeft())) {
        return DragMode::BottomLeft;
    }
    if (near(_sel.bottomRight())) {
        return DragMode::BottomRight;
    }
    if (_sel.contains(pos)) {
        return DragMode::Move;
    }
    return DragMode::None;
}

void CropAreaWidget::clampRect(QRectF& r) const
{
    const QRect disp = imageDisplayRect();

    // 限制在图片显示区域内
    if (r.left() < disp.left()) {
        r.moveLeft(disp.left());
    }
    if (r.top() < disp.top()) {
        r.moveTop(disp.top());
    }
    if (r.right() > disp.right()) {
        r.moveRight(disp.right());
    }
    if (r.bottom() > disp.bottom()) {
        r.moveBottom(disp.bottom());
    }

    // 保持比例：以宽为基准
    r.setHeight(r.width() / _aspect);
    if (r.height() > disp.height()) {
        r.setHeight(disp.height());
        r.setWidth(disp.height() * _aspect);
    }

    // 夹回边界（比例修正后可能又超了）
    if (r.right() > disp.right()) {
        r.moveRight(disp.right());
    }
    if (r.bottom() > disp.bottom()) {
        r.moveBottom(disp.bottom());
    }
    if (r.left() < disp.left()) {
        r.moveLeft(disp.left());
    }
    if (r.top() < disp.top()) {
        r.moveTop(disp.top());
    }
}

void CropAreaWidget::applyDrag(const QPointF& pos)
{
    const QRect disp = imageDisplayRect();
    const QPointF delta = pos - _dragStartPos;

    switch (_dragMode) {
    case DragMode::Move: {
        QRectF r = _dragStartSel.translated(delta);
        // 移动时只挪不改大小
        if (r.left() < disp.left()) {
            r.moveLeft(disp.left());
        }
        if (r.right() > disp.right()) {
            r.moveRight(disp.right());
        }
        if (r.top() < disp.top()) {
            r.moveTop(disp.top());
        }
        if (r.bottom() > disp.bottom()) {
            r.moveBottom(disp.bottom());
        }
        _sel = r;
        break;
    }
    case DragMode::BottomRight: {
        qreal w = _dragStartSel.width() + delta.x();
        w = qBound(kMinSelSize, w, static_cast<qreal>(disp.width()));
        QRectF r(_dragStartSel.topLeft(), QSizeF(w, w / _aspect));
        clampRect(r);
        _sel = r;
        break;
    }
    case DragMode::BottomLeft: {
        qreal w = _dragStartSel.width() - delta.x();
        w = qBound(kMinSelSize, w, static_cast<qreal>(disp.width()));
        QRectF r(_dragStartSel.topLeft(), QSizeF(w, w / _aspect));
        r.moveRight(_dragStartSel.right());
        clampRect(r);
        _sel = r;
        break;
    }
    case DragMode::TopRight: {
        qreal w = _dragStartSel.width() + delta.x();
        w = qBound(kMinSelSize, w, static_cast<qreal>(disp.width()));
        QRectF r(_dragStartSel.bottomLeft(), QSizeF(w, w / _aspect));
        r.moveBottom(_dragStartSel.bottom());
        clampRect(r);
        _sel = r;
        break;
    }
    case DragMode::TopLeft: {
        qreal w = _dragStartSel.width() - delta.x();
        w = qBound(kMinSelSize, w, static_cast<qreal>(disp.width()));
        QRectF r(_dragStartSel.bottomLeft(), QSizeF(w, w / _aspect));
        r.moveRight(_dragStartSel.right());
        r.moveBottom(_dragStartSel.bottom());
        clampRect(r);
        _sel = r;
        break;
    }
    default:
        return;
    }
    update();
}

void CropAreaWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    _dragStartPos = event->position();
    _dragStartSel = _sel;
    _dragMode = hitTest(event->position());
    if (_dragMode != DragMode::None) {
        event->accept();
    }
}

void CropAreaWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (_dragMode != DragMode::None) {
        applyDrag(event->position());
        event->accept();
        return;
    }

    // 光标随位置变化，提示哪里能拖
    switch (hitTest(event->position())) {
    case DragMode::TopLeft:
    case DragMode::BottomRight:
        setCursor(Qt::SizeFDiagCursor);
        break;
    case DragMode::TopRight:
    case DragMode::BottomLeft:
        setCursor(Qt::SizeBDiagCursor);
        break;
    case DragMode::Move:
        setCursor(Qt::SizeAllCursor);
        break;
    default:
        setCursor(Qt::ArrowCursor);
        break;
    }
}

void CropAreaWidget::mouseReleaseEvent(QMouseEvent* event)
{
    Q_UNUSED(event);
    _dragMode = DragMode::None;
}

void CropAreaWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRect disp = imageDisplayRect();

    // 背景铺主题面底色，避免露出对话框的灰底
    p.fillRect(rect(), ElaThemeColor(eTheme->getThemeMode(), BasicBase));

    // 图片
    if (!_image.isNull()) {
        p.drawPixmap(disp, _image, _image.rect());
    }

    // 选区外压半透明黑遮罩（只覆盖图片区域，不盖到面板留白上）
    QPainterPath mask;
    mask.addRect(disp);
    QPainterPath hole;
    hole.addRect(_sel);
    p.fillPath(mask.subtracted(hole), QColor(0, 0, 0, 150));

    // 选区描边：虚线，和微信/系统截图工具的观感一致
    QPen pen(UiTokens::instance()->primary());
    pen.setWidthF(1.5);
    pen.setStyle(Qt::DashLine);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawRect(_sel);

    // 四角手柄（实心白点，虚线框上打点更醒目）
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255));
    const QList<QPointF> corners = {
        _sel.topLeft(), _sel.topRight(), _sel.bottomLeft(), _sel.bottomRight()};
    for (const QPointF& c : corners) {
        p.drawEllipse(c, kHandleR, kHandleR);
    }
}

// ==================== ImageCropperDialog ====================

ImageCropperDialog::ImageCropperDialog(const QPixmap& source, const QSize& targetSize,
                                       QWidget* parent)
    : ElaDialog(parent)
    , _targetSize(targetSize)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(QStringLiteral("裁剪图片"));
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);

    auto* root = new QVBoxLayout(this);
    // 留出 Ela 标题栏高度，内容不贴边
    root->setContentsMargins(20, 8, 20, 16);
    root->setSpacing(10);

    auto* title = new ElaText(
        QStringLiteral("拖动选框选择保留区域（比例 %1:%2）")
            .arg(targetSize.width()).arg(targetSize.height()),
        this);
    title->setTextPixelSize(13);
    root->addWidget(title);

    _cropArea = new CropAreaWidget(this);
    _cropArea->setImage(source,
                        static_cast<qreal>(targetSize.width()) / targetSize.height());
    root->addWidget(_cropArea, 1);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* cancelBtn = new ElaPushButton(QStringLiteral("取消"), this);
    cancelBtn->setFixedSize(96, 34);
    auto* okBtn = new ElaPushButton(QStringLiteral("确定"), this);
    okBtn->setFixedSize(96, 34);
    btnRow->addWidget(cancelBtn);
    btnRow->addSpacing(8);
    btnRow->addWidget(okBtn);
    root->addLayout(btnRow);

    connect(cancelBtn, &ElaPushButton::clicked, this, &QDialog::reject);
    connect(okBtn, &ElaPushButton::clicked, this, [this, source]() {
        const QRect crop = _cropArea->cropRectInImage();
        if (crop.isEmpty()) {
            reject();
            return;
        }
        _result = source.copy(crop).scaled(_targetSize, Qt::IgnoreAspectRatio,
                                          Qt::SmoothTransformation);
        emit accepted();
        accept();
    });

    resize(780, 560);
}
