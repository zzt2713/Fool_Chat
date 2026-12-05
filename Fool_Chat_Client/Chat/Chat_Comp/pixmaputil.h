#ifndef PIXMAPUTIL_H
#define PIXMAPUTIL_H

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

/******************************************************************************
*
* @file       pixmaputil.h
* @brief      头像等图片的高保真圆形裁剪
*
* @author     Fool
* @date       2026/09/27
*****************************************************************************/

namespace PixmapUtil {

// 物理像素画布绘制 + devicePixelRatio 还原，避免高 DPI 下缩放发糊
// radius 为 0 时裁成圆形；>0 时裁成圆角矩形（桌面 IM 常用方形圆角头像）
inline QPixmap round(const QPixmap& src, QSize size, qreal dpr, int radius = 0)
{
    if (src.isNull() || size.isEmpty()) {
        return src;
    }
    if (dpr <= 0) {
        dpr = 1.0;
    }

    int diameter = qMin(size.width(), size.height());
    if (diameter <= 0) {
        return src;
    }

    QSize logicalSize(diameter, diameter);
    QSize physicalSize = logicalSize * dpr;

    QPixmap scaledSrc = src.scaled(physicalSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    scaledSrc.setDevicePixelRatio(dpr);

    QPixmap roundPixmap(physicalSize);
    roundPixmap.fill(Qt::transparent);
    roundPixmap.setDevicePixelRatio(dpr);

    QPainter painter(&roundPixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // 注意：roundPixmap 已 setDevicePixelRatio(dpr)，painter 的坐标系是「逻辑像素」，
    // 所以这里的路径一律用逻辑尺寸 diameter，Qt 会自动按 dpr 换算到物理像素。
    // 若写成 diameter * dpr，会被再放大一次，只裁到左上角一块 → 头像变方角。
    QPainterPath path;
    if (radius > 0) {
        const qreal r = qMin(qreal(diameter) / 2.0, qreal(radius));
        path.addRoundedRect(QRectF(0, 0, diameter, diameter), r, r);
    }
    else {
        path.addEllipse(0, 0, diameter, diameter);
    }
    painter.setClipPath(path);

    // scaledSrc 已带 dpr，width() 返回物理像素，除 dpr 换成逻辑像素再居中
    const qreal x = (diameter - scaledSrc.width() / dpr) / 2.0;
    const qreal y = (diameter - scaledSrc.height() / dpr) / 2.0;
    painter.drawPixmap(QPointF(x, y), scaledSrc);

    return roundPixmap;
}

}

#endif // PIXMAPUTIL_H
