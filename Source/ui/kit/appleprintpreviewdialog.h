#ifndef APPLEPRINTPREVIEWDIALOG_H
#define APPLEPRINTPREVIEWDIALOG_H

#include <QDialog>

#include <functional>

class QComboBox;
class QLabel;
class QPrintPreviewWidget;
class QPrinter;
class QPushButton;
class QSpinBox;
class QToolButton;
class SegmentedGroup;

class ApplePrintPreviewDialog final : public QDialog {
    Q_OBJECT

public:
    explicit ApplePrintPreviewDialog(QPrinter* printer, QWidget* parent = nullptr);

    void setExportPdfHandler(std::function<void()> handler);
    QPrintPreviewWidget* previewWidget() const { return preview_; }

signals:
    void paintRequested(QPrinter* printer);

protected:
    void changeEvent(QEvent* event) override;

private:
    void initUi();
    void refreshIcons();
    void syncStateFromPreview();
    void applyZoomSelection(int index);
    void openPageSetup();
    void triggerPrint();

    QPrinter* printer_ = nullptr;
    QPrintPreviewWidget* preview_ = nullptr;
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
    std::function<void()> exportPdfHandler_;
    bool syncing_ = false;
};

#endif // APPLEPRINTPREVIEWDIALOG_H
