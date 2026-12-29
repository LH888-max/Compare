#ifndef IMAGEBLENDCANVAS_H
#define IMAGEBLENDCANVAS_H

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QWidget>

#include <functional>

class QPainter;

namespace imageui {

void drawCheckerboard(QPainter* painter, const QRect& rect, bool dark);
QImage compositeOnCheckerboard(const QImage& image, bool dark);

} // namespace imageui

class ImageLoupeOverlay : public QWidget {
    Q_OBJECT

public:
    explicit ImageLoupeOverlay(QWidget* parent = nullptr);

    void updateLoupe(const QImage& left,
                     const QImage& right,
                     const QPoint& pixelA,
                     const QPoint& pixelB,
                     const QString& caption,
                     const QPoint& cursorInParent);
    void hideLoupe();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QImage left_;
    QImage right_;
    QPoint pixelA_ = QPoint(-1, -1);
    QPoint pixelB_ = QPoint(-1, -1);
    QString caption_;
};

class ImageBlendCanvas : public QWidget {
    Q_OBJECT

public:
    enum Mode {
        SplitMode = 1,
        OnionMode = 2,
        FlickerMode = 3
    };

    explicit ImageBlendCanvas(QWidget* parent = nullptr);

    void setImages(const QImage& left, const QImage& right);
    void setFullSizes(const QSize& fullLeft, const QSize& fullRight);
    void setZoom(bool fit, int percent);
    void setRightOffset(const QPoint& offset);
    void setZoomStepHandler(const std::function<void(int)>& handler);
    void setMode(int mode);
    int mode() const { return mode_; }
    void setRatio(int percent);
    int ratio() const { return ratio_; }
    void setFlickerShowRight(bool showRight);
    bool flickerShowRight() const { return flickerShowRight_; }
    void setRatioChangedHandler(const std::function<void(int)>& handler);
    void setHoverHandler(const std::function<void(const QPoint&, const QSize&)>& handler);
    void setLeaveHandler(const std::function<void()>& handler);
    void setContextMenuHandler(const std::function<void(const QPoint&, const QPoint&, const QSize&)>& handler);
    void setViewportChangedHandler(const std::function<void()>& handler);
    void setMeasureMode(bool enabled);
    bool isMeasureMode() const { return measureMode_; }
    void setSelectionRect(const QRect& pixelRect);
    void clearSelectionRect();
    void setSelectionChangedHandler(const std::function<void(const QRect&)>& handler);
    QRectF normalizedViewport() const;
    void centerOnNormalized(double normX, double normY);

protected:
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void updateSplitFromX(int x);
    bool mapPosToPixel(const QPoint& pos, QPoint* pixelOut, QSize* baseSizeOut) const;
    void emitHoverAt(const QPoint& pos);

    QImage left_;
    QImage right_;
    QSize fullLeftSize_;
    QSize fullRightSize_;
    QRect targetRect_;
    QRect canvasRect_;
    std::function<void(int)> ratioChanged_;
    std::function<void(const QPoint&, const QSize&)> hoverChanged_;
    std::function<void()> hoverLeft_;
    std::function<void(const QPoint&, const QPoint&, const QSize&)> contextMenuRequested_;
    std::function<void(int)> zoomStep_;
    std::function<void()> viewportChanged_;
    std::function<void(const QRect&)> selectionChanged_;
    int mode_ = SplitMode;
    int ratio_ = 50;
    bool flickerShowRight_ = false;
    bool dragging_ = false;
    bool panning_ = false;
    bool measureMode_ = false;
    bool selecting_ = false;
    QPoint selectStartPixel_;
    QRect selectionPixelRect_;
    bool fitToWindow_ = true;
    int zoomPercent_ = 100;
    QPoint panStart_;
    QPoint panOffset_;
    QPoint rightOffset_;
};

#endif // IMAGEBLENDCANVAS_H
