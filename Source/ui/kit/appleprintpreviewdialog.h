#ifndef APPLEPRINTPREVIEWDIALOG_H
#define APPLEPRINTPREVIEWDIALOG_H

#include <QDialog>

#include <functional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPrintPreviewWidget;
class QPrinter;
class QPushButton;
class QSpinBox;
class QToolButton;
class QWidget;
class SegmentedGroup;

class ApplePrintPreviewDialog final : public QDialog {
    Q_OBJECT

public:
    explicit ApplePrintPreviewDialog(QPrinter* printer, QWidget* parent = nullptr);

    void setExportPdfHandler(std::function<void()> handler);
    void syncExportOptionsToPrinter();
    QPrintPreviewWidget* previewWidget() const { return preview_; }

signals:
    void paintRequested(QPrinter* printer);

protected:
    void changeEvent(QEvent* event) override;

private:
    void initUi();
    QWidget* buildInspectorPane();
    void refreshIcons();
    void syncStateFromPreview();
    void syncInspectorFromPrinter();
    void applyPageLayoutFromInspector();
    void applyPrintOptionsToPrinter();
    void applyZoomSelection(int index);
    void openSystemDriverProperties();
    void triggerPrint();

    QPrinter* printer_ = nullptr;
    QPrintPreviewWidget* preview_ = nullptr;
    QWidget* inspectorPane_ = nullptr;
    QToolButton* prevPageBtn_ = nullptr;
    QSpinBox* pageSpin_ = nullptr;
    QLabel* pageCountLabel_ = nullptr;
    QToolButton* nextPageBtn_ = nullptr;
    QToolButton* zoomOutBtn_ = nullptr;
    QComboBox* zoomCombo_ = nullptr;
    QToolButton* zoomInBtn_ = nullptr;
    SegmentedGroup* viewModeGroup_ = nullptr;
    QToolButton* singlePageBtn_ = nullptr;
    QToolButton* facingPagesBtn_ = nullptr;
    QToolButton* overviewBtn_ = nullptr;
    SegmentedGroup* orientationGroup_ = nullptr;
    QToolButton* portraitBtn_ = nullptr;
    QToolButton* landscapeBtn_ = nullptr;
    QPushButton* pageSetupBtn_ = nullptr;
    QPushButton* exportPdfBtn_ = nullptr;
    QPushButton* printBtn_ = nullptr;
    QPushButton* systemPropsBtn_ = nullptr;

    QComboBox* printerCombo_ = nullptr;
    QSpinBox* copiesSpin_ = nullptr;
    QCheckBox* collateCheck_ = nullptr;
    QComboBox* rangeCombo_ = nullptr;
    QSpinBox* fromPageSpin_ = nullptr;
    QSpinBox* toPageSpin_ = nullptr;
    QComboBox* paperSizeCombo_ = nullptr;
    QDoubleSpinBox* marginTopSpin_ = nullptr;
    QDoubleSpinBox* marginBottomSpin_ = nullptr;
    QDoubleSpinBox* marginLeftSpin_ = nullptr;
    QDoubleSpinBox* marginRightSpin_ = nullptr;
    QComboBox* colorModeCombo_ = nullptr;

    std::function<void()> exportPdfHandler_;
    bool syncing_ = false;
};

#endif // APPLEPRINTPREVIEWDIALOG_H
