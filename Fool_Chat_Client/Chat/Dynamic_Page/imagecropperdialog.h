#ifndef IMAGECROPPERDIALOG_H
#define IMAGECROPPERDIALOG_H

#include <ElaDialog.h>

#include <QPixmap>
#include <QRect>
#include <QWidget>

class QPushButton;

/**
 * 矩形裁剪选区控件
 *
 * 固定宽高比（默认 1600:720），拖中间移动、拖四角缩放，
 * 选区外压半透明黑遮罩表示「这块不会保留」。
 */
class CropAreaWidget : public QWidget
{
    Q_OBJECT

public:
    explicit CropAreaWidget(QWidget* parent = nullptr);

    /** 设置待裁剪的原图与固定宽高比（如 1600.0 / 720.0） */
    void setImage(const QPixmap& image, qreal aspectRatio);

    /** 当前选区在原图坐标系里的矩形（像素） */
    QRect cropRectInImage() const;

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    /** 拖拽模式 */
    enum class DragMode
    {
        None,
        Move,
        TopLeft,
        TopRight,
        BottomLeft,
        BottomRight
    };

    /** 图片在控件里的显示矩形（保持比例居中） */
    QRect imageDisplayRect() const;
    /** 皮肤坐标 → 图片显示坐标 */
    QPointF toDisplay(const QPointF& pt) const;
    /** 选区四个角的命中检测，返回对应拖拽模式 */
    DragMode hitTest(const QPointF& pos) const;
    /** 按比例约束选区尺寸（不超图、不小于最小尺寸） */
    void clampRect(QRectF& rect) const;
    /** 拖动时根据鼠标位置更新选区 */
    void applyDrag(const QPointF& pos);

    QPixmap _image;
    /** 显示缩放后的图（控件内缓存） */
    QPixmap _display;
    qreal _aspect{1600.0 / 720.0};
    /** 选区（控件坐标系，非图片坐标） */
    QRectF _sel;
    DragMode _dragMode{DragMode::None};
    QPointF _dragStartPos;
    QRectF _dragStartSel;
    /** 手柄半径 */
    static constexpr qreal kHandleR = 6.0;
    /** 选区最小边长（控件坐标） */
    static constexpr qreal kMinSelSize = 40.0;
};

/**
 * 图片裁剪对话框
 *
 * 用于动态封面这类固定比例的图：用户拖出满意区域后，
 * 按选区裁剪并缩放到目标尺寸返回。
 */
class ImageCropperDialog : public ElaDialog
{
    Q_OBJECT

public:
    explicit ImageCropperDialog(const QPixmap& source, const QSize& targetSize,
                                QWidget* parent = nullptr);

    /** 裁剪后的结果，未确认时为空 */
    QPixmap croppedPixmap() const { return _result; }

Q_SIGNALS:
    /** 用户点了确定 */
    void accepted();

private:
    CropAreaWidget* _cropArea{nullptr};
    QSize _targetSize;
    QPixmap _result;
};

#endif // IMAGECROPPERDIALOG_H
