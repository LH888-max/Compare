#ifndef BFC_IMAGENAVIGATOROVERLAY_H
#define BFC_IMAGENAVIGATOROVERLAY_H

#include "cachedoverviewlane.h"

#include <QImage>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QVector>
#include <QWidget>

class QMouseEvent;
class QPaintEvent;

// Floating bottom-right thumbnail Navigator shown automatically when an image is zoomed
// beyond the viewport. Uses CachedOverviewLane for DPR-aware bounded thumbnail caching
// and supports click/drag panning across synchronized image panes or blend canvas.
class ImageNavigatorOverlay final : public QWidget {
    Q_OBJECT

public:
    explicit ImageNavigatorOverlay(QWidget* parent = nullptr);

    void setThumbnailSource(const QImage& image,
                            const QSize& fullCanvasSize,
                            const QVector<QRect>& regions);
    void clear();
    void setViewportRect(const QRectF& normalizedRect);
    void repositionInParent();

signals:
    void navigateRequested(double normCenterX, double normCenterY);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QRectF thumbnailDrawRect() const;
    void emitNavigateForPos(const QPointF& localPos);

    QImage thumbImage_;
    QSize fullCanvasSize_;
    QVector<QRect> regions_;
    QRectF normalizedViewport_{0.0, 0.0, 1.0, 1.0};
    bool dragging_ = false;
    mutable overviewcache::CachedOverviewLane laneCache_;
};

#endif // BFC_IMAGENAVIGATOROVERLAY_H
