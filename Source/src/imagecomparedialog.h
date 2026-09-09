#ifndef IMAGECOMPAREDIALOG_H
#define IMAGECOMPAREDIALOG_H

#include "imagecomparer.h"

#include <QDialog>
#include <QImage>

class ImageCompareThread;
class QCheckBox;
class QAction;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QScrollArea;
class QSpinBox;

class ImageCompareDialog : public QDialog {
    Q_OBJECT

public:
    ImageCompareDialog(const QString& leftPath,
                       const QString& rightPath,
                       QWidget* parent = 0);
    ~ImageCompareDialog();
    void runCompare();

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void browseLeft();
    void browseRight();
    void startCompare();
    void cancelCompare();
    void updateProgress(int rowsTotal, int rowsProcessed);
    void comparisonCompleted(const imagecompare::ImageCompareResult& result);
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
    void saveDifferenceImageToPath(const QString& path);

private:
    void setRunning(bool running);
    void setPreviewControlsEnabled(bool enabled);
    void refreshPreviews();
    void showImagePreview(QLabel* label, QScrollArea* scroll, const QImage& image);
    QImage transformedPreview(const QImage& image) const;
    QRect transformedRegion(const QRect& region, const QSize& imageSize) const;
    void centerCurrentRegion();
    void updateRegionState();
    void updatePreviewState();

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QSpinBox* toleranceSpin_;
    QCheckBox* alphaCheck_;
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
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* saveDifferenceAction_;
    QLabel* regionStateLabel_;
    QLabel* previewStateLabel_;
    ImageCompareThread* thread_;
    QString comparedLeftPath_;
    QString comparedRightPath_;
    QImage leftPreviewImage_;
    QImage rightPreviewImage_;
    QImage differencePreviewImage_;
    QVector<QRect> differenceRegions_;
    int currentRegionIndex_;
    int differenceRegionBlockWidth_;
    int differenceRegionBlockHeight_;
    int zoomPercent_;
    int rotationDegrees_;
    bool fitToWindow_;
    bool flipHorizontal_;
    bool flipVertical_;
};

#endif // IMAGECOMPAREDIALOG_H
