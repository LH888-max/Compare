#ifndef BFC_IMAGEREGIONCONTROLLER_H
#define BFC_IMAGEREGIONCONTROLLER_H

#include "imagecomparer.h"

#include <QObject>
#include <QRect>
#include <QSize>
#include <QSizeF>
#include <QVector>
#include <functional>

class QLabel;
class QPainter;
class QPushButton;
class QWidget;
class ToggleSwitch;

// Dedicated controller for interactive image comparison ROI ("compare only selected region"),
// ignore masks, and mismatched-dimension adaptive scaling.
class ImageRegionController final : public QObject {
    Q_OBJECT

public:
    enum class PendingDragAction {
        None = 0,
        SetRoi = 1,
        AddIgnoreMask = 2
    };

    explicit ImageRegionController(QObject* parent = nullptr);

    QWidget* createSidebarWidget(QWidget* parent);

    void applyToOptions(imagecompare::ImageCompareOptions* options) const;

    void setRoi(const QRect& rect, bool emitRecompare = true);
    void clearRoi(bool emitRecompare = true);
    void addIgnoreMask(const QRect& rect, bool emitRecompare = true);
    void removeIgnoreMask(int index, bool emitRecompare = true);
    void clearRegions(bool emitRecompare = true);
    void cancelPendingDrag();
    void setScaleToFitMismatch(bool enabled, bool emitRecompare = true);

    QRect roiRect() const { return roiRect_; }
    const QVector<QRect>& ignoreMasks() const { return ignoreMasks_; }
    bool scaleToFitMismatch() const { return scaleToFitMismatch_; }
    bool hasAnyRegionFilter() const { return !roiRect_.isEmpty() || !ignoreMasks_.isEmpty(); }
    PendingDragAction pendingDragAction() const { return pendingDragAction_; }

    void setMeasuredRectProvider(std::function<QRect()> provider) { measuredRectProvider_ = std::move(provider); }
    void setEnableMeasureModeHandler(std::function<void(bool)> handler) { enableMeasureModeHandler_ = std::move(handler); }
    void onViewportRegionDragged(const QRect& rect);
    void setBusy(bool busy);

    void paintOverlays(QPainter* painter,
                       const QSizeF& dispSize,
                       const QSize& transFull,
                       const QPoint& paneOriginInCanvas,
                       const std::function<QRect(const QRect&)>& transformRegion,
                       bool dark) const;

signals:
    void regionConfigChanged(bool triggerRecompare);
    void statusHint(const QString& message);
    void pendingDragHintChanged(const QString& hint);

private:
    void updateSummaryUi();
    void rebuildRegionItemsList();

    QRect roiRect_;
    QVector<QRect> ignoreMasks_;
    bool scaleToFitMismatch_ = false;
    PendingDragAction pendingDragAction_ = PendingDragAction::None;

    ToggleSwitch* scaleToFitToggle_ = nullptr;
    QPushButton* setRoiBtn_ = nullptr;
    QPushButton* addMaskBtn_ = nullptr;
    QPushButton* clearRegionsBtn_ = nullptr;
    QWidget* regionItemsHost_ = nullptr;
    QLabel* summaryLabel_ = nullptr;

    std::function<QRect()> measuredRectProvider_;
    std::function<void(bool)> enableMeasureModeHandler_;
};

#endif // BFC_IMAGEREGIONCONTROLLER_H
