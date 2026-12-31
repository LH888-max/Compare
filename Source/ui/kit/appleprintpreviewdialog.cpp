#include "appleprintpreviewdialog.h"

#include "apptheme.h"
#include "i18n.h"
#include "segmentedgroup.h"

#include <QAbstractScrollArea>
#include <QButtonGroup>
#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMarginsF>
#include <QPageLayout>
#include <QPageSetupDialog>
#include <QPageSize>
#include <QPrintDialog>
#include <QPrintPreviewWidget>
#include <QPrinter>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace {

QFrame* makeVDivider(QWidget* parent)
{
    auto* line = new QFrame(parent);
    line->setFrameShape(QFrame::VLine);
    line->setFrameShadow(QFrame::Plain);
    line->setFixedHeight(18);
    return line;
}

QToolButton* makeIconToolBtn(const QString& objName, const QString& tip, QWidget* parent)
{
    auto* btn = new QToolButton(parent);
    btn->setObjectName(objName);
    btn->setAutoRaise(true);
    btn->setIconSize(QSize(15, 15));
    btn->setToolTip(tip);
    btn->setAccessibleName(tip);
    return btn;
}

QToolButton* makeSegmentBtn(const QString& objName, const QString& text, QWidget* parent)
{
    auto* btn = new QToolButton(parent);
    btn->setObjectName(objName);
    btn->setText(text);
    btn->setCheckable(true);
    return btn;
}

} // namespace

ApplePrintPreviewDialog::ApplePrintPreviewDialog(QPrinter* printer, QWidget* parent)
    : QDialog(parent,
              Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint
                  | Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint
                  | Qt::WindowCloseButtonHint),
      printer_(printer)
{
    setObjectName(QStringLiteral("applePrintPreviewDialog"));
    setProperty("bfcThemeAware", true);
    setWindowTitle(i18n::tr("打印预览"));
    resize(1060, 740);
    setMinimumSize(760, 500);
    if (printer_ && (!printer_->pageLayout().isValid() || printer_->pageRect(QPrinter::Point).isEmpty())) {
        printer_->setPageLayout(QPageLayout(
            QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(12.0, 12.0, 12.0, 12.0), QPageLayout::Millimeter));
    }
    initUi();
    refreshIcons();
    syncStateFromPreview();
}

void ApplePrintPreviewDialog::setExportPdfHandler(std::function<void()> handler)
{
    exportPdfHandler_ = std::move(handler);
    if (exportPdfBtn_) {
        exportPdfBtn_->setVisible(static_cast<bool>(exportPdfHandler_));
    }
}

void ApplePrintPreviewDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event && event->type() == QEvent::PaletteChange) {
        refreshIcons();
    }
}

void ApplePrintPreviewDialog::initUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* topBar = new QWidget(this);
    topBar->setObjectName(QStringLiteral("applePrintPreviewBar"));
    auto* barLay = new QHBoxLayout(topBar);
    barLay->setContentsMargins(12, 7, 12, 7);
    barLay->setSpacing(6);

    prevPageBtn_ = makeIconToolBtn(QStringLiteral("printPreviewPrevPageBtn"), i18n::tr("上一页 (PageUp)"), topBar);
    pageSpin_ = new QSpinBox(topBar);
    pageSpin_->setObjectName(QStringLiteral("printPreviewPageSpin"));
    pageSpin_->setMinimum(1);
    pageSpin_->setMaximum(1);
    pageSpin_->setMinimumWidth(56);
    pageSpin_->setAccessibleName(i18n::tr("当前页码"));

    pageCountLabel_ = new QLabel(QStringLiteral("/ 1"), topBar);
    pageCountLabel_->setObjectName(QStringLiteral("printPreviewPageCountLabel"));
    pageCountLabel_->setProperty("role", QStringLiteral("mutedHint"));

    nextPageBtn_ = makeIconToolBtn(QStringLiteral("printPreviewNextPageBtn"), i18n::tr("下一页 (PageDown)"), topBar);

    zoomOutBtn_ = makeIconToolBtn(QStringLiteral("printPreviewZoomOutBtn"), i18n::tr("缩小 (Ctrl+-)"), topBar);
    zoomCombo_ = new QComboBox(topBar);
    zoomCombo_->setObjectName(QStringLiteral("printPreviewZoomCombo"));
    zoomCombo_->setMinimumWidth(104);
    zoomCombo_->setAccessibleName(i18n::tr("缩放比例"));
    zoomCombo_->addItem(i18n::tr("适合整页"), -2.0);
    zoomCombo_->addItem(i18n::tr("适合宽度"), -1.0);
    for (const int pct : {50, 75, 100, 125, 150, 200}) {
        zoomCombo_->addItem(QStringLiteral("%1%").arg(pct), static_cast<double>(pct) / 100.0);
    }
    zoomInBtn_ = makeIconToolBtn(QStringLiteral("printPreviewZoomInBtn"), i18n::tr("放大 (Ctrl++)"), topBar);

    viewModeGroup_ = new SegmentedGroup(topBar);
    viewModeGroup_->setObjectName(QStringLiteral("printPreviewViewModeGroup"));
    auto* vmButtons = new QButtonGroup(this);
    vmButtons->setExclusive(true);
    singlePageBtn_ = makeSegmentBtn(QStringLiteral("printPreviewSinglePageBtn"), i18n::tr("单页"), viewModeGroup_);
    facingPagesBtn_ = makeSegmentBtn(QStringLiteral("printPreviewFacingPagesBtn"), i18n::tr("双页"), viewModeGroup_);
    overviewBtn_ = makeSegmentBtn(QStringLiteral("printPreviewOverviewBtn"), i18n::tr("概览"), viewModeGroup_);
    singlePageBtn_->setChecked(true);
    vmButtons->addButton(singlePageBtn_, 0);
    vmButtons->addButton(facingPagesBtn_, 1);
    vmButtons->addButton(overviewBtn_, 2);
    viewModeGroup_->setButtons({singlePageBtn_, facingPagesBtn_, overviewBtn_});

    orientationGroup_ = new SegmentedGroup(topBar);
    orientationGroup_->setObjectName(QStringLiteral("printPreviewOrientationGroup"));
    auto* oriButtons = new QButtonGroup(this);
    oriButtons->setExclusive(true);
    portraitBtn_ = makeSegmentBtn(QStringLiteral("printPreviewPortraitBtn"), i18n::tr("纵向"), orientationGroup_);
    landscapeBtn_ = makeSegmentBtn(QStringLiteral("printPreviewLandscapeBtn"), i18n::tr("横向"), orientationGroup_);
    oriButtons->addButton(portraitBtn_, 0);
    oriButtons->addButton(landscapeBtn_, 1);
    orientationGroup_->setButtons({portraitBtn_, landscapeBtn_});

    pageSetupBtn_ = new QPushButton(i18n::tr("页面设置"), topBar);
    pageSetupBtn_->setObjectName(QStringLiteral("printPreviewPageSetupBtn"));

    exportPdfBtn_ = new QPushButton(i18n::tr("导出 PDF"), topBar);
    exportPdfBtn_->setObjectName(QStringLiteral("printPreviewExportPdfBtn"));
    exportPdfBtn_->setVisible(false);

    printBtn_ = new QPushButton(i18n::tr("打印"), topBar);
    printBtn_->setObjectName(QStringLiteral("printPreviewPrintBtn"));
    printBtn_->setProperty("primaryAction", true);
    printBtn_->setDefault(true);

    barLay->addWidget(prevPageBtn_);
    barLay->addWidget(pageSpin_);
    barLay->addWidget(pageCountLabel_);
    barLay->addWidget(nextPageBtn_);
    barLay->addWidget(makeVDivider(topBar));
    barLay->addWidget(zoomOutBtn_);
    barLay->addWidget(zoomCombo_);
    barLay->addWidget(zoomInBtn_);
    barLay->addWidget(makeVDivider(topBar));
    barLay->addWidget(viewModeGroup_);
    barLay->addWidget(orientationGroup_);
    barLay->addStretch(1);
    barLay->addWidget(pageSetupBtn_);
    barLay->addWidget(exportPdfBtn_);
    barLay->addWidget(printBtn_);

    preview_ = new QPrintPreviewWidget(printer_, this);
    preview_->setObjectName(QStringLiteral("printPreviewWidget"));
    for (QAbstractScrollArea* area : preview_->findChildren<QAbstractScrollArea*>()) {
        area->setFrameShape(QFrame::NoFrame);
    }

    root->addWidget(topBar);
    root->addWidget(preview_, 1);

    connect(preview_, &QPrintPreviewWidget::paintRequested, this, &ApplePrintPreviewDialog::paintRequested);
    connect(preview_, &QPrintPreviewWidget::previewChanged, this, &ApplePrintPreviewDialog::syncStateFromPreview);

    connect(prevPageBtn_, &QToolButton::clicked, this, [this]() {
        if (preview_ && preview_->currentPage() > 1) {
            preview_->setCurrentPage(preview_->currentPage() - 1);
            syncStateFromPreview();
        }
    });
    connect(nextPageBtn_, &QToolButton::clicked, this, [this]() {
        if (preview_ && preview_->currentPage() < preview_->pageCount()) {
            preview_->setCurrentPage(preview_->currentPage() + 1);
            syncStateFromPreview();
        }
    });
    connect(pageSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int page) {
        if (syncing_ || !preview_) return;
        preview_->setCurrentPage(page);
        syncStateFromPreview();
    });
    connect(zoomOutBtn_, &QToolButton::clicked, this, [this]() {
        if (preview_) {
            preview_->zoomOut();
            syncStateFromPreview();
        }
    });
    connect(zoomInBtn_, &QToolButton::clicked, this, [this]() {
        if (preview_) {
            preview_->zoomIn();
            syncStateFromPreview();
        }
    });
    connect(zoomCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &ApplePrintPreviewDialog::applyZoomSelection);

    connect(singlePageBtn_, &QToolButton::clicked, this, [this]() {
        if (preview_) preview_->setSinglePageViewMode();
    });
    connect(facingPagesBtn_, &QToolButton::clicked, this, [this]() {
        if (preview_) preview_->setFacingPagesViewMode();
    });
    connect(overviewBtn_, &QToolButton::clicked, this, [this]() {
        if (preview_) preview_->setAllPagesViewMode();
    });
    connect(portraitBtn_, &QToolButton::clicked, this, [this]() {
        if (preview_) preview_->setPortraitOrientation();
    });
    connect(landscapeBtn_, &QToolButton::clicked, this, [this]() {
        if (preview_) preview_->setLandscapeOrientation();
    });

    connect(pageSetupBtn_, &QPushButton::clicked, this, &ApplePrintPreviewDialog::openPageSetup);
    connect(exportPdfBtn_, &QPushButton::clicked, this, [this]() {
        if (exportPdfHandler_) exportPdfHandler_();
    });
    connect(printBtn_, &QPushButton::clicked, this, &ApplePrintPreviewDialog::triggerPrint);

    auto addSc = [this](const QKeySequence& seq, auto slot) {
        auto* sc = new QShortcut(seq, this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, slot);
    };
    addSc(QKeySequence::Print, [this]() { triggerPrint(); });
    addSc(QKeySequence::ZoomIn, [this]() { if (preview_) { preview_->zoomIn(); syncStateFromPreview(); } });
    addSc(QKeySequence::ZoomOut, [this]() { if (preview_) { preview_->zoomOut(); syncStateFromPreview(); } });
    addSc(QKeySequence(Qt::CTRL | Qt::Key_0), [this]() { if (preview_) { preview_->fitInView(); syncStateFromPreview(); } });
    addSc(QKeySequence(Qt::Key_PageUp), [this]() { if (prevPageBtn_ && prevPageBtn_->isEnabled()) prevPageBtn_->click(); });
    addSc(QKeySequence(Qt::Key_PageDown), [this]() { if (nextPageBtn_ && nextPageBtn_->isEnabled()) nextPageBtn_->click(); });
}

void ApplePrintPreviewDialog::refreshIcons()
{
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    if (prevPageBtn_) prevPageBtn_->setIcon(apptheme::iconForName(QStringLiteral("chevronleft"), tk.textPrimary));
    if (nextPageBtn_) nextPageBtn_->setIcon(apptheme::iconForName(QStringLiteral("chevronright"), tk.textPrimary));
    if (zoomOutBtn_) zoomOutBtn_->setIcon(apptheme::icon(apptheme::IconId::ZoomOut, tk.textPrimary));
    if (zoomInBtn_) zoomInBtn_->setIcon(apptheme::icon(apptheme::IconId::ZoomIn, tk.textPrimary));
    if (preview_) {
        for (QGraphicsView* view : preview_->findChildren<QGraphicsView*>()) {
            view->setBackgroundBrush(tk.sunken);
        }
    }
}

void ApplePrintPreviewDialog::syncStateFromPreview()
{
    if (!preview_ || syncing_) return;
    syncing_ = true;
    const int count = qMax(1, preview_->pageCount());
    const int cur = qBound(1, preview_->currentPage(), count);
    {
        const QSignalBlocker b(pageSpin_);
        pageSpin_->setMaximum(count);
        pageSpin_->setValue(cur);
    }
    pageCountLabel_->setText(QStringLiteral("/ %1").arg(count));
    prevPageBtn_->setEnabled(cur > 1);
    nextPageBtn_->setEnabled(cur < count);

    {
        const QSignalBlocker b(zoomCombo_);
        constexpr int kCustomRole = Qt::UserRole + 1;
        auto removeCustomItem = [&]() {
            const int last = zoomCombo_->count() - 1;
            if (last >= 2 && zoomCombo_->itemData(last, kCustomRole).toBool()) {
                zoomCombo_->removeItem(last);
            }
        };
        if (preview_->zoomMode() == QPrintPreviewWidget::FitInView) {
            removeCustomItem();
            zoomCombo_->setCurrentIndex(0);
        } else if (preview_->zoomMode() == QPrintPreviewWidget::FitToWidth) {
            removeCustomItem();
            zoomCombo_->setCurrentIndex(1);
        } else {
            const double z = preview_->zoomFactor();
            int bestIdx = -1;
            for (int i = 2; i < zoomCombo_->count(); ++i) {
                if (zoomCombo_->itemData(i, kCustomRole).toBool()) continue;
                if (std::abs(zoomCombo_->itemData(i).toDouble() - z) < 0.03) {
                    bestIdx = i;
                    break;
                }
            }
            if (bestIdx >= 0) {
                removeCustomItem();
                zoomCombo_->setCurrentIndex(bestIdx);
            } else {
                const QString label = QStringLiteral("%1%").arg(qMax(10, qRound(z * 100.0)));
                const int last = zoomCombo_->count() - 1;
                if (last >= 2 && zoomCombo_->itemData(last, kCustomRole).toBool()) {
                    zoomCombo_->setItemText(last, label);
                    zoomCombo_->setItemData(last, z, Qt::UserRole);
                    zoomCombo_->setCurrentIndex(last);
                } else {
                    zoomCombo_->addItem(label, z);
                    const int idx = zoomCombo_->count() - 1;
                    zoomCombo_->setItemData(idx, true, kCustomRole);
                    zoomCombo_->setCurrentIndex(idx);
                }
            }
        }
    }

    const auto vm = preview_->viewMode();
    singlePageBtn_->setChecked(vm == QPrintPreviewWidget::SinglePageView);
    facingPagesBtn_->setChecked(vm == QPrintPreviewWidget::FacingPagesView);
    overviewBtn_->setChecked(vm == QPrintPreviewWidget::AllPagesView);
    viewModeGroup_->refreshSelection(false);

    const bool isLandscape = (preview_->orientation() == QPageLayout::Landscape);
    portraitBtn_->setChecked(!isLandscape);
    landscapeBtn_->setChecked(isLandscape);
    orientationGroup_->refreshSelection(false);
    syncing_ = false;
}

void ApplePrintPreviewDialog::applyZoomSelection(int index)
{
    if (syncing_ || !preview_ || index < 0) return;
    const double val = zoomCombo_->itemData(index).toDouble();
    if (val < -1.5) {
        preview_->fitInView();
    } else if (val < 0.0) {
        preview_->fitToWidth();
    } else if (val > 0.0) {
        preview_->setZoomFactor(val);
    }
}

void ApplePrintPreviewDialog::openPageSetup()
{
    if (!printer_) return;
    QPageSetupDialog dlg(printer_, this);
    if (dlg.exec() == QDialog::Accepted && preview_) {
        preview_->updatePreview();
        syncStateFromPreview();
    }
}

void ApplePrintPreviewDialog::triggerPrint()
{
    if (!printer_ || !preview_) return;
    if (printer_->outputFormat() == QPrinter::PdfFormat) {
        printer_->setOutputFormat(QPrinter::NativeFormat);
    }
    QPrintDialog dlg(printer_, this);
    dlg.setWindowTitle(i18n::tr("打印"));
    if (dlg.exec() == QDialog::Accepted) {
        preview_->print();
        accept();
    }
}
