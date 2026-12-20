#ifndef IMAGECOMPAREDIALOG_H
#define IMAGECOMPAREDIALOG_H

#include "imagecomparer.h"
#include "imagemetadata.h"

#include "iworkflowpage.h"
#include "workflowux.h"

#include <QColor>
#include <QDialog>
#include <QImage>
#include <QJsonObject>
#include <optional>

namespace comparetask {
class AsyncTaskHost;
}
class ImageBlendCanvas;
class ImageFlickerController;
class ImageMetadataPanel;
class QAction;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QScrollArea;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QTimer;

class ImageCompareDialog : public QDialog, public IWorkflowPage {
    Q_OBJECT

public:
    ImageCompareDialog(const QString& leftPath,
                       const QString& rightPath,
                       QWidget* parent = 0,
                       const workflowux::AppMenus& menus = {});
    ~ImageCompareDialog();
    void runCompare();
    bool canRecompare() const override;
    void recompare();
    bool busy() const;
    void cancelCompare();
    QString inputPath(bool rightSide) const;
    void setInputPath(bool rightSide, const QString& path);
    bool rejectBusyDrop() override;
    void setDropStatus(const QString& message) override;
    std::optional<bool> dropSide(const QPoint& globalPos) const;
    void dropFiles(const QStringList& paths, std::optional<bool> side);
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error);
    QString workflowId() const override { return QStringLiteral("image"); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelCompare(); }
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override { workflowux::refreshPagePreferences(this); }
    bool triggerRecompare() override { recompare(); return true; }
    bool openWorkflowPair(const QString& leftPath,
                          const QString& rightPath,
                          bool autoStart = true) override
    {
        if (busy()) return false;
        setInputPath(false, leftPath);
        setInputPath(true, rightPath);
        if (autoStart) recompare();
        return true;
    }
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override
    {
        if (rejectBusyDrop()) return true;
        std::optional<bool> side = forcedSide;
        if (!side && target && position.x() >= 0 && position.y() >= 0) {
            side = dropSide(target->mapToGlobal(position.toPoint()));
        }
        dropFiles(paths, side);
        return true;
    }
    bool supportsPrint() const override { return true; }
    void printWorkflowPreview() override { printPreview(); }
    void promptWorkflowExportPdf() override { promptExportPdf(); }
    void bindHostSignals(QObject* receiver,
                         const std::function<void()>& onInputsChanged,
                         const std::function<void()>& onBusyChanged,
                         const std::function<void()>& onDirtyChanged) override
    {
        Q_UNUSED(onDirtyChanged);
        if (!receiver) return;
        if (onInputsChanged) connect(this, &ImageCompareDialog::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
        if (onBusyChanged) connect(this, &ImageCompareDialog::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    }
    bool previewWorkflowSingleSide(bool rightSide, const QString& path) override
    {
        previewSingleSide(rightSide, path);
        return true;
    }
    void previewSingleSide(bool rightSide, const QString& path);
    Q_INVOKABLE void inspectPixel(int x, int y);
    Q_INVOKABLE void setIgnoreColor(const QColor& color, bool enable = true);
    Q_INVOKABLE void runAutoAlign();
    Q_INVOKABLE void setSideTransform(bool rightSide,
                                      int rotationDeg,
                                      bool flipH,
                                      bool flipV,
                                      bool recompareNow = true);
    Q_INVOKABLE void setFlickerIntervalMs(int ms);
    Q_INVOKABLE void setFlickerPlaying(bool playing);
    Q_INVOKABLE void stepFlicker();
    Q_INVOKABLE void setMetadataPanelVisible(bool visible);
    bool canPrint() const;
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;

signals:
    void busyChanged();
    void inputsChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void browseLeft();
    void browseRight();
    void startCompare();
    void updateProgress(int rowsTotal, int rowsProcessed);
    void comparisonCompleted(const imagecompare::ImageCompareResult& result,
                             const QImage& leftPreview,
                             const QImage& rightPreview,
                             const imagecompare::ImageMetadata& leftMeta,
                             const imagecompare::ImageMetadata& rightMeta,
                             const QString& leftCsFallback,
                             const QString& rightCsFallback);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);
    void zoomIn();
    void zoomOut();
    void fitPreviews();
    void rotateLeft();
    void rotateRight();
    void flipHorizontal();
    void flipVertical();
    void previousDifferenceRegion();
    void nextDifferenceRegion();
    void saveDifferenceImage();
    void saveDiffImage(const QString& path);
    void pickIgnoreColor();
    void swapSides();

private:
    void notifyInputsChanged();
    void setRunning(bool running);
    void setPreview(bool enabled);
    void refreshPreviews();
    void showImagePreview(QLabel* label,
                          QScrollArea* scroll,
                          const QImage& image,
                          const QSize& fullPaneSize,
                          const QPoint& paneOriginInCanvas);
    double sharedPreviewScale(const QScrollArea* scroll) const;
    QSize effectiveFullCanvasSize() const;
    imagecompare::PixelSample sampleFullPixel(int fullX, int fullY) const;
    QImage transformedPreview(const QImage& image) const;
    QRect transformedRegion(const QRect& region, const QSize& imageSize) const;
    void centerCurrentRegion();
    void updateRegionState();
    void updatePreviewState();
    void updateFlickerControls();
    void setViewMode(int mode);
    void refreshBlendCanvas();
    void updateIgnoreColorBtn();
    void resetPixelInfo();
    void showPixelContextMenu(const QPoint& globalPos, int x, int y);
    void triggerSideTransformRecompare();
    void connectPreviewScrollSync();
    imagecompare::ImageCompareOptions currentOptions() const;
    QPoint mapPreviewPos(const QLabel* label, const QPoint& pos, const QSize& origSize) const;
    QPoint inverseTransformPos(const QPoint& transPos, const QSize& origSize) const;

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QSpinBox* toleranceSpin_;
    QSlider* toleranceQuickSlider_ = nullptr;
    QLabel* toleranceQuickValue_ = nullptr;
    QSlider* zoomQuickSlider_ = nullptr;
    QLabel* zoomQuickValue_ = nullptr;
    QPushButton* quickFitButton_ = nullptr;
    QLabel* sizeMismatchBanner_ = nullptr;
    QLabel* regionSummaryLabel_ = nullptr;
    QListWidget* regionList_ = nullptr;
    QCheckBox* alphaCheck_;
    QCheckBox* ignoreColorCheck_ = nullptr;
    QPushButton* ignoreColorBtn_ = nullptr;
    QSpinBox* ignoreTolSpin_ = nullptr;
    QSpinBox* offsetXSpin_ = nullptr;
    QSpinBox* offsetYSpin_ = nullptr;
    QComboBox* diffModeCombo_ = nullptr;
    QComboBox* channelCombo_ = nullptr;
    QComboBox* leftRotationCombo_ = nullptr;
    QComboBox* rightRotationCombo_ = nullptr;
    QCheckBox* leftFlipHCheck_ = nullptr;
    QCheckBox* leftFlipVCheck_ = nullptr;
    QCheckBox* rightFlipHCheck_ = nullptr;
    QCheckBox* rightFlipVCheck_ = nullptr;
    QPushButton* resetSideTransformsButton_ = nullptr;
    QList<QPushButton*> offsetNudgeButtons_;
    QColor ignoreColor_ = QColor(255, 0, 255, 255);
    QLabel* leftSwatch_ = nullptr;
    QLabel* rightSwatch_ = nullptr;
    QLabel* pixelInfoLabel_ = nullptr;
    QPoint lastInspectedPos_ = QPoint(-1, -1);
    QPushButton* startButton_;
    QPushButton* cancelButton_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    QLabel* leftMetadataLabel_;
    QLabel* rightMetadataLabel_;
    QLabel* leftImageLabel_;
    QLabel* rightImageLabel_;
    QLabel* differenceImageLabel_;
    QScrollArea* leftScroll_;
    QScrollArea* rightScroll_;
    QScrollArea* differenceScroll_;
    QPushButton* zoomInButton_;
    QPushButton* zoomOutButton_;
    QPushButton* fitButton_;
    QPushButton* rotateLeftButton_;
    QPushButton* rotateRightButton_;
    QPushButton* flipHorizontalButton_;
    QPushButton* flipVerticalButton_;
    QPushButton* previousRegionButton_;
    QPushButton* nextRegionButton_;
    QPushButton* saveDifferenceButton_;
    QPushButton* swapButton_;
    QPushButton* splitModeButton_ = nullptr;
    QPushButton* onionModeButton_ = nullptr;
    QPushButton* flickerModeButton_ = nullptr;
    QPushButton* autoAlignButton_ = nullptr;
    QPushButton* metadataToggleButton_ = nullptr;
    QStackedWidget* viewportStack_ = nullptr;
    ImageBlendCanvas* blendCanvas_ = nullptr;
    QWidget* blendSliderBar_ = nullptr;
    QSlider* blendSlider_ = nullptr;
    QLabel* blendSliderLabel_ = nullptr;
    QWidget* flickerBar_ = nullptr;
    QPushButton* flickerPlayPauseButton_ = nullptr;
    QPushButton* flickerStepButton_ = nullptr;
    QSpinBox* flickerIntervalSpin_ = nullptr;
    QLabel* flickerStateLabel_ = nullptr;
    ImageFlickerController* flickerController_ = nullptr;
    ImageMetadataPanel* metadataPanel_ = nullptr;
    int viewMode_ = 0;
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* saveDifferenceAction_;
    QAction* printPreviewAction_ = nullptr;
    QAction* exportPdfAction_ = nullptr;
    QLabel* regionStateLabel_;
    QLabel* previewStateLabel_;
    comparetask::AsyncTaskHost* taskHost_;
    QString comparedLeftPath_;
    QString comparedRightPath_;
    QImage leftPreviewImage_;
    QImage rightPreviewImage_;
    QImage differencePreviewImage_;
    QSize fullSizeA_;
    QSize fullSizeB_;
    QSize fullCanvasSize_;
    QPoint canvasOrigin_;
    int comparedPageIndex_ = 0;
    int totalPageCount_ = 1;
    imagecompare::ImageMetadata leftMetadata_;
    imagecompare::ImageMetadata rightMetadata_;
    QVector<QRect> differenceRegions_;
    int currentRegionIndex_;
    int differenceRegionBlockWidth_;
    int differenceRegionBlockHeight_;
    int zoomPercent_;
    int rotationDegrees_;
    bool fitToWindow_;
    bool flipHorizontal_;
    bool flipVertical_;
    bool restoring_;
    bool panDragging_ = false;
    QPoint panLastPos_;
    QScrollArea* panSourceScroll_ = nullptr;
    QTimer* resizeTimer_ = nullptr;
};

#endif // IMAGECOMPAREDIALOG_H
