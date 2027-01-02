#ifndef BFC_IMAGEVIEWPORTCONTROLLER_H
#define BFC_IMAGEVIEWPORTCONTROLLER_H

#include "imagecomparer.h"

#include <QColor>
#include <QImage>
#include <QObject>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QVector>
#include <functional>

class ColorSwatchWidget;
class ImageBlendCanvas;
class ImageFlickerController;
class ImageLoupeOverlay;
class ImageNavigatorOverlay;
class ImageRegionController;
class QComboBox;
class QEvent;
class QLabel;
class QListWidget;
class QPushButton;
class QScrollArea;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QWidget;

class ImageViewportController : public QObject {
    Q_OBJECT

public:
    struct Widgets {
        QWidget* owner = nullptr;
        QLabel* leftImageLabel = nullptr;
        QLabel* rightImageLabel = nullptr;
        QLabel* diffImageLabel = nullptr;
        QScrollArea* leftScroll = nullptr;
        QScrollArea* rightScroll = nullptr;
        QScrollArea* diffScroll = nullptr;
        QWidget* diffPane = nullptr;
        QComboBox* channelCombo = nullptr;
        QSpinBox* offsetXSpin = nullptr;
        QSpinBox* offsetYSpin = nullptr;
        QStackedWidget* viewportStack = nullptr;
        ImageBlendCanvas* blendCanvas = nullptr;
        QWidget* blendSliderBar = nullptr;
        QSlider* blendSlider = nullptr;
        QLabel* blendSliderLabel = nullptr;
        QWidget* flickerBar = nullptr;
        QPushButton* flickerPlayPauseButton = nullptr;
        QLabel* flickerStateLabel = nullptr;
        ImageFlickerController* flickerController = nullptr;
        ColorSwatchWidget* leftSwatch = nullptr;
        ColorSwatchWidget* rightSwatch = nullptr;
        QLabel* pixelInfoLabel = nullptr;
        QLabel* regionStateLabel = nullptr;
        QLabel* previewStateLabel = nullptr;
        QSlider* zoomQuickSlider = nullptr;
        QLabel* zoomQuickValue = nullptr;
        QListWidget* regionList = nullptr;
        ImageNavigatorOverlay* navigator = nullptr;
        ImageLoupeOverlay* loupe = nullptr;
    };

    explicit ImageViewportController(QObject* parent = nullptr);

    void setWidgets(const Widgets& w) { w_ = w; }
    void setOptionsProvider(std::function<imagecompare::ImageCompareOptions()> fn) { optionsProvider_ = std::move(fn); }
    void setBusyProvider(std::function<bool()> fn) { busyProvider_ = std::move(fn); }
    void setIgnoreColorHandler(std::function<void(const QColor&)> fn) { ignoreColorHandler_ = std::move(fn); }
    void setRegionController(ImageRegionController* ctrl) { regionController_ = ctrl; }

    void setImages(const QImage& left, const QImage& right, const QImage& diff,
                   const QSize& fullA, const QSize& fullB, const QSize& fullCanvas,
                   const QPoint& canvasOrigin, const QVector<QRect>& regions,
                   int blockW, int blockH);
    void clearImages();
    void invalidatePaneCaches();

    const QImage& leftImage() const { return leftPreviewImage_; }
    const QImage& rightImage() const { return rightPreviewImage_; }
    const QImage& diffImage() const { return differencePreviewImage_; }
    const QVector<QRect>& regions() const { return differenceRegions_; }
    int currentRegionIndex() const { return currentRegionIndex_; }
    void setCurrentRegionIndex(int idx) { currentRegionIndex_ = idx; }
    int zoomPercent() const { return zoomPercent_; }
    void setZoomPercent(int z) { zoomPercent_ = z; }
    bool fitToWindow() const { return fitToWindow_; }
    void setFitToWindow(bool f) { fitToWindow_ = f; }
    int rotationDegrees() const { return rotationDegrees_; }
    bool flipHorizontal() const { return flipHorizontal_; }
    bool flipVertical() const { return flipVertical_; }
    int viewMode() const { return viewMode_; }
    const QPoint& lastInspectedPos() const { return lastInspectedPos_; }

    void resetPixelInfo();
    void inspectPixel(int x, int y);
    void setMeasureMode(bool enabled);
    bool isMeasureMode() const { return measureMode_; }
    void setLoupeEnabled(bool enabled);
    bool isLoupeEnabled() const { return loupeEnabled_; }
    QString measureRegion(const QRect& region);
    void clearMeasuredRegion();
    const QRect& measuredRegion() const { return measuredRegion_; }
    void refreshPreviews();
    void refreshBlendCanvas();
    void centerCurrentRegion();
    void updateRegionState();
    void updatePreviewState();
    void updateFlickerControls();
    void updateNavigator();
    void navigateToNormalized(double normX, double normY);
    void setViewMode(int mode);
    void zoomIn();
    void zoomOut();
    void fitPreviews();
    void rotateLeft();
    void rotateRight();
    void flipHorizontalToggle();
    void flipVerticalToggle();
    void previousRegion();
    void nextRegion();
    void connectScrollSync();
    bool handleEventFilter(QObject* watched, QEvent* event);
    QImage transformedPreview(const QImage& image, bool applyChannelFilter = true) const;

private:
    QSize effectiveFullCanvasSize() const;
    double sharedPreviewScale(const QScrollArea* scroll) const;
    imagecompare::PixelSample sampleFullPixel(int fullX, int fullY) const;
    QPoint inverseTransformPos(const QPoint& transPos, const QSize& origSize) const;
    QPoint mapPreviewPos(const QLabel* label, const QPoint& pos, const QSize& origSize) const;
    QRect transformedRegion(const QRect& region, const QSize& imageSize) const;
    void showImagePreview(QLabel* label, QScrollArea* scroll, const QImage& image,
                          const QSize& fullPaneSize, const QPoint& paneOriginInCanvas,
                          bool applyChannelFilter = true, int paneSlot = -1);
    void refreshRegionOverlaysOnly();
    void updateLoupeAt(int fullX, int fullY, const QPoint& cursorInStack);
    void showPixelContextMenu(const QPoint& globalPos, int x, int y);

    struct CachedPaneBase {
        qint64 imageKey = 0;
        QSize targetSize;
        qreal dpr = 1.0;
        int rotation = 0;
        bool flipH = false;
        bool flipV = false;
        int channel = 0;
        bool dark = false;
        bool fastScale = false;
        QPixmap basePixmap;
    };
    CachedPaneBase paneCaches_[3];
    struct NavigatorSourceKey {
        qint64 imageKey = 0;
        QSize fullCanvas;
        int rotation = 0;
        bool flipH = false;
        bool flipV = false;
        qsizetype regionCount = 0;
        QRect firstRegion;
        bool operator==(const NavigatorSourceKey& o) const = default;
    };
    NavigatorSourceKey navSourceKey_;
    bool navSourceValid_ = false;

    Widgets w_;
    std::function<imagecompare::ImageCompareOptions()> optionsProvider_;
    std::function<bool()> busyProvider_;
    std::function<void(const QColor&)> ignoreColorHandler_;
    ImageRegionController* regionController_ = nullptr;

    QImage leftPreviewImage_;
    QImage rightPreviewImage_;
    QImage differencePreviewImage_;
    QSize fullSizeA_;
    QSize fullSizeB_;
    QSize fullCanvasSize_;
    QPoint canvasOrigin_;
    QVector<QRect> differenceRegions_;
    int currentRegionIndex_ = -1;
    int blockWidth_ = 0;
    int blockHeight_ = 0;
    int zoomPercent_ = 100;
    int rotationDegrees_ = 0;
    int viewMode_ = 0;
    bool fitToWindow_ = true;
    bool flipHorizontal_ = false;
    bool flipVertical_ = false;
    bool panDragging_ = false;
    bool measureMode_ = false;
    bool loupeEnabled_ = false;
    bool measureDragging_ = false;
    QPoint measureStartPos_;
    QRect measuredRegion_;
    QPoint panLastPos_;
    QPoint lastInspectedPos_ = QPoint(-1, -1);
    QScrollArea* panSourceScroll_ = nullptr;
};

#endif // BFC_IMAGEVIEWPORTCONTROLLER_H
