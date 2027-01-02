#ifndef IMAGECOMPAREPAGE_H
#define IMAGECOMPAREPAGE_H

#include "imagecomparer.h"
#include "imagecomparerunner.h"
#include "imagemetadata.h"
#include "imageviewportcontroller.h"
#include "iworkflowpage.h"
#include "shellstatus.h"

#include <QColor>
#include <QJsonObject>
#include <QWidget>
#include <optional>

class EmptyStateOverlay;
class ImageBlendCanvas;
class SessionRulesDialog;
class ImageFlickerController;
class ImageLoupeOverlay;
class ImageMetadataPanel;
class ImageNavigatorOverlay;
class ImageRegionController;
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
class ToggleSwitch;

class ImageComparePage : public QWidget, public IWorkflowPage {
    Q_OBJECT

public:
    ImageComparePage(const QString& leftPath,
                       const QString& rightPath,
                       QWidget* parent = nullptr,
                       const workflowux::AppMenus& menus = {});
    ~ImageComparePage() override;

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

    QString workflowId() const override { return workflowid::id(workflowid::kImage); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelCompare(); }
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override;
    bool triggerRecompare() override { recompare(); return true; }
    bool openWorkflowPair(const QString& leftPath, const QString& rightPath, bool autoStart = true) override;
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override;
    bool supportsPrint() const override { return true; }
    void printWorkflowPreview() override { printPreview(); }
    void promptWorkflowExportPdf() override { promptExportPdf(); }
    void bindHostSignals(QObject* receiver,
                         const std::function<void()>& onInputsChanged,
                         const std::function<void()>& onBusyChanged,
                         const std::function<void()>& onDirtyChanged) override;
    bool previewWorkflowSingleSide(bool rightSide, const QString& path) override;
    void previewSingleSide(bool rightSide, const QString& path);

    Q_INVOKABLE void inspectPixel(int x, int y);
    Q_INVOKABLE QString measureRegion(const QRect& region);
    Q_INVOKABLE void setMeasureMode(bool enabled);
    Q_INVOKABLE void setLoupeEnabled(bool enabled);
    Q_INVOKABLE bool selectFrame(int zeroBasedIndex);
    Q_INVOKABLE bool nextDifferingFrame();
    Q_INVOKABLE int currentFrameIndex() const { return comparedPageIndex_; }
    Q_INVOKABLE int totalFrameCount() const { return totalPageCount_; }
    Q_INVOKABLE void setIgnoreColor(const QColor& color, bool enable = true);
    Q_INVOKABLE void runAutoAlign();
    Q_INVOKABLE void setSideTransform(bool rightSide, int rotationDeg, bool flipH, bool flipV, bool recompareNow = true);
    Q_INVOKABLE void setFlickerIntervalMs(int ms);
    Q_INVOKABLE void setFlickerPlaying(bool playing);
    Q_INVOKABLE void stepFlicker();
    Q_INVOKABLE void setMetadataPanelVisible(bool visible);
    Q_INVOKABLE void setCompareRoi(const QRect& rect, bool recompareNow = true);
    Q_INVOKABLE void addIgnoreMask(const QRect& rect, bool recompareNow = true);
    Q_INVOKABLE void clearRegionMasks(bool recompareNow = true);
    Q_INVOKABLE void setScaleToFitMismatch(bool enabled, bool recompareNow = true);
    Q_INVOKABLE bool isScaleToFitMismatch() const;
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
    void comparisonCompleted(const ImageCompareRunner::ComparePayload& payload);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);
    void saveDifferenceImage();
    void saveDiffImage(const QString& path);
    void pickIgnoreColor();
    void swapSides();

private:
    void notifyInputsChanged();
    void setRunning(bool running);
    void setPreview(bool enabled);
    void updateIgnoreColorBtn();
    void updateFrameBar();
    void updateDiffPaneTitle();
    void triggerSideTransformRecompare();
    imagecompare::ImageCompareOptions currentOptions() const;

    ImageCompareRunner* runner_ = nullptr;
    ImageViewportController* viewport_ = nullptr;
    ImageFlickerController* flickerController_ = nullptr;
    ImageMetadataPanel* metadataPanel_ = nullptr;
    ImageRegionController* regionController_ = nullptr;
    QTimer* resizeTimer_ = nullptr;
    QTimer* zoomDebounceTimer_ = nullptr;

    QLineEdit* leftEdit_ = nullptr;
    QLineEdit* rightEdit_ = nullptr;
    QPushButton* leftButton_ = nullptr;
    QPushButton* rightButton_ = nullptr;
    QSpinBox* toleranceSpin_ = nullptr;
    QSlider* toleranceQuickSlider_ = nullptr;
    QLabel* toleranceQuickValue_ = nullptr;
    ToggleSwitch* perceptualToggle_ = nullptr;
    ToggleSwitch* perceptualQuickToggle_ = nullptr;
    QSlider* zoomQuickSlider_ = nullptr;
    QLabel* zoomQuickValue_ = nullptr;
    QPushButton* quickFitButton_ = nullptr;
    QLabel* sizeMismatchBanner_ = nullptr;
    QLabel* downsampledBanner_ = nullptr;
    QLabel* regionPendingBanner_ = nullptr;
    QLabel* diffTitleLabel_ = nullptr;
    QWidget* diffPane_ = nullptr;
    QLabel* legendLabel_ = nullptr;
    QLabel* regionSummaryLabel_ = nullptr;
    QListWidget* regionList_ = nullptr;
    QCheckBox* alphaCheck_ = nullptr;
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
    QPushButton* startButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QProgressBar* progressBar_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QLabel* leftMetadataLabel_ = nullptr;
    QLabel* rightMetadataLabel_ = nullptr;
    QLabel* leftImageLabel_ = nullptr;
    QLabel* rightImageLabel_ = nullptr;
    QLabel* differenceImageLabel_ = nullptr;
    QScrollArea* leftScroll_ = nullptr;
    QScrollArea* rightScroll_ = nullptr;
    QScrollArea* differenceScroll_ = nullptr;
    QPushButton* zoomInButton_ = nullptr;
    QPushButton* zoomOutButton_ = nullptr;
    QPushButton* fitButton_ = nullptr;
    QPushButton* rotateLeftButton_ = nullptr;
    QPushButton* rotateRightButton_ = nullptr;
    QPushButton* flipHorizontalButton_ = nullptr;
    QPushButton* flipVerticalButton_ = nullptr;
    QPushButton* previousRegionButton_ = nullptr;
    QPushButton* nextRegionButton_ = nullptr;
    QPushButton* saveDifferenceButton_ = nullptr;
    QPushButton* swapButton_ = nullptr;
    QPushButton* autoAlignButton_ = nullptr;
    QPushButton* metadataToggleButton_ = nullptr;
    QAction* startAction_ = nullptr;
    QAction* cancelAction_ = nullptr;
    QAction* leftBrowseAction_ = nullptr;
    QAction* rightBrowseAction_ = nullptr;
    QAction* saveDifferenceAction_ = nullptr;
    QAction* printPreviewAction_ = nullptr;
    QAction* exportPdfAction_ = nullptr;
    SessionRulesDialog* rulesDialog_ = nullptr;
    EmptyStateOverlay* emptyOverlay_ = nullptr;
    ImageNavigatorOverlay* navigatorOverlay_ = nullptr;
    ImageLoupeOverlay* loupeOverlay_ = nullptr;
    QWidget* frameBar_ = nullptr;
    QPushButton* prevFrameButton_ = nullptr;
    QSpinBox* frameSpin_ = nullptr;
    QLabel* frameTotalLabel_ = nullptr;
    QPushButton* nextFrameButton_ = nullptr;
    QPushButton* nextDiffFrameButton_ = nullptr;
    QLabel* frameDiffSummaryLabel_ = nullptr;
    QPushButton* measureToggleButton_ = nullptr;
    QPushButton* loupeToggleButton_ = nullptr;
    QString comparedLeftPath_;
    QString comparedRightPath_;
    imagecompare::ImageMetadata leftMetadata_;
    imagecompare::ImageMetadata rightMetadata_;
    QVector<int> differingPages_;
    int requestedPageIndex_ = -1;
    int comparedPageIndex_ = 0;
    int totalPageCount_ = 1;
    bool restoring_ = false;
};

#endif // IMAGECOMPAREPAGE_H
