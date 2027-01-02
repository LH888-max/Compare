#include "appleprintpreviewdialog.h"

#include "apptheme.h"
#include "i18n.h"
#include "segmentedgroup.h"
#include "smoothscroll.h"
#include "toggleswitch.h"

#include <QAbstractScrollArea>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsView>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMarginsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPrintDialog>
#include <QPrintPreviewWidget>
#include <QPrinter>
#include <QPrinterInfo>
#include <QPushButton>
#include <QScrollArea>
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
    resize(1160, 760);
    setMinimumSize(860, 540);
    if (printer_ && (!printer_->pageLayout().isValid() || printer_->pageRect(QPrinter::Point).isEmpty())) {
        printer_->setPageLayout(QPageLayout(
            QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(12.0, 12.0, 12.0, 12.0), QPageLayout::Millimeter));
    }
    initUi();
    refreshIcons();
    syncInspectorFromPrinter();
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

    pageSetupBtn_ = new QPushButton(i18n::tr("打印设置"), topBar);
    pageSetupBtn_->setObjectName(QStringLiteral("printPreviewPageSetupBtn"));
    pageSetupBtn_->setCheckable(true);
    pageSetupBtn_->setChecked(true);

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

    preview_ = new QPrintPreviewWidget(printer_, this);
    preview_->setObjectName(QStringLiteral("printPreviewWidget"));
    for (QAbstractScrollArea* area : preview_->findChildren<QAbstractScrollArea*>()) {
        area->setFrameShape(QFrame::NoFrame);
    }

    inspectorPane_ = buildInspectorPane();

    auto* body = new QWidget(this);
    auto* bodyLay = new QHBoxLayout(body);
    bodyLay->setContentsMargins(0, 0, 0, 0);
    bodyLay->setSpacing(0);
    bodyLay->addWidget(preview_, 1);
    bodyLay->addWidget(inspectorPane_, 0);

    root->addWidget(topBar);
    root->addWidget(body, 1);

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

    connect(pageSetupBtn_, &QPushButton::toggled, this, [this](bool visible) {
        if (inspectorPane_) inspectorPane_->setVisible(visible);
    });
    connect(exportPdfBtn_, &QPushButton::clicked, this, [this]() {
        if (exportPdfHandler_) exportPdfHandler_();
    });
    connect(printBtn_, &QPushButton::clicked, this, &ApplePrintPreviewDialog::triggerPrint);
    connect(systemPropsBtn_, &QPushButton::clicked, this, &ApplePrintPreviewDialog::openSystemDriverProperties);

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

QWidget* ApplePrintPreviewDialog::buildInspectorPane()
{
    auto* pane = new QWidget(this);
    pane->setObjectName(QStringLiteral("applePrintInspector"));
    pane->setProperty("appleInspector", true);
    pane->setProperty("appleInspectorSide", QStringLiteral("right"));
    pane->setFixedWidth(332);

    auto* paneLay = new QVBoxLayout(pane);
    paneLay->setContentsMargins(0, 0, 0, 0);
    paneLay->setSpacing(0);

    auto* scroll = new QScrollArea(pane);
    scroll->setProperty("borderlessScroll", true);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    smoothscroll::install(scroll);

    auto* content = new QWidget(scroll);
    auto* lay = new QVBoxLayout(content);
    lay->setContentsMargins(14, 14, 14, 12);
    lay->setSpacing(12);

    auto makeSectionHeader = [content](const QString& text) {
        auto* lbl = new QLabel(text, content);
        lbl->setProperty("role", QStringLiteral("groupHeader"));
        return lbl;
    };

    auto makeMarginSpin = [content](const QString& objName, const QString& tip) {
        auto* sp = new QDoubleSpinBox(content);
        sp->setObjectName(objName);
        sp->setRange(0.0, 50.0);
        sp->setDecimals(1);
        sp->setSingleStep(1.0);
        sp->setSuffix(QStringLiteral(" mm"));
        sp->setMinimumHeight(26);
        sp->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        sp->setToolTip(tip);
        return sp;
    };

    // 1. Printer & Copies
    lay->addWidget(makeSectionHeader(i18n::tr("打印机与份数")));
    auto* printerCard = new QFrame(content);
    printerCard->setProperty("unifiedGroup", true);
    printerCard->setFrameShape(QFrame::NoFrame);
    auto* printerForm = new QFormLayout(printerCard);
    printerForm->setContentsMargins(10, 10, 10, 10);
    printerForm->setSpacing(8);

    printerCombo_ = new QComboBox(printerCard);
    printerCombo_->setObjectName(QStringLiteral("printInspectorPrinterCombo"));
    printerCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    printerCombo_->setMinimumContentsLength(12);
    const QList<QPrinterInfo> printers = QPrinterInfo::availablePrinters();
    const QString defaultName = QPrinterInfo::defaultPrinterName();
    for (const QPrinterInfo& info : printers) {
        const QString name = info.printerName();
        const QString label = (!defaultName.isEmpty() && name == defaultName)
            ? i18n::tr("%1（默认）").arg(name)
            : name;
        printerCombo_->addItem(label, name);
    }
    if (printerCombo_->count() == 0) {
        const QString fallback = printer_ ? printer_->printerName() : QString();
        printerCombo_->addItem(fallback.isEmpty() ? i18n::tr("系统默认打印机") : fallback, fallback);
    }
    printerForm->addRow(i18n::tr("打印机"), printerCombo_);

    copiesSpin_ = new QSpinBox(printerCard);
    copiesSpin_->setObjectName(QStringLiteral("printInspectorCopiesSpin"));
    copiesSpin_->setRange(1, 99);
    copiesSpin_->setValue(1);
    printerForm->addRow(i18n::tr("份数"), copiesSpin_);

    collateCheck_ = new ToggleSwitch(i18n::tr("逐份整理打印"), printerCard);
    collateCheck_->setObjectName(QStringLiteral("printInspectorCollateCheck"));
    collateCheck_->setChecked(true);
    printerForm->addRow(QString(), collateCheck_);

    colorModeCombo_ = new QComboBox(printerCard);
    colorModeCombo_->setObjectName(QStringLiteral("printInspectorColorCombo"));
    colorModeCombo_->addItem(i18n::tr("彩色"), static_cast<int>(QPrinter::Color));
    colorModeCombo_->addItem(i18n::tr("黑白灰度"), static_cast<int>(QPrinter::GrayScale));
    printerForm->addRow(i18n::tr("色彩"), colorModeCombo_);
    lay->addWidget(printerCard);

    // 2. Page Range
    lay->addWidget(makeSectionHeader(i18n::tr("页码范围")));
    auto* rangeCard = new QFrame(content);
    rangeCard->setProperty("unifiedGroup", true);
    rangeCard->setFrameShape(QFrame::NoFrame);
    auto* rangeLay = new QVBoxLayout(rangeCard);
    rangeLay->setContentsMargins(10, 10, 10, 10);
    rangeLay->setSpacing(8);

    rangeCombo_ = new QComboBox(rangeCard);
    rangeCombo_->setObjectName(QStringLiteral("printInspectorRangeCombo"));
    rangeCombo_->addItem(i18n::tr("全部页面"), static_cast<int>(QPrinter::AllPages));
    rangeCombo_->addItem(i18n::tr("指定页码范围"), static_cast<int>(QPrinter::PageRange));
    rangeLay->addWidget(rangeCombo_);

    auto* fromToRow = new QHBoxLayout();
    fromToRow->setContentsMargins(0, 0, 0, 0);
    fromToRow->setSpacing(6);
    fromPageSpin_ = new QSpinBox(rangeCard);
    fromPageSpin_->setObjectName(QStringLiteral("printInspectorFromPageSpin"));
    fromPageSpin_->setRange(1, 1);
    fromPageSpin_->setEnabled(false);
    auto* dashLbl = new QLabel(QStringLiteral("–"), rangeCard);
    dashLbl->setProperty("role", QStringLiteral("mutedHint"));
    toPageSpin_ = new QSpinBox(rangeCard);
    toPageSpin_->setObjectName(QStringLiteral("printInspectorToPageSpin"));
    toPageSpin_->setRange(1, 1);
    toPageSpin_->setEnabled(false);
    fromToRow->addWidget(new QLabel(i18n::tr("从"), rangeCard));
    fromToRow->addWidget(fromPageSpin_, 1);
    fromToRow->addWidget(dashLbl);
    fromToRow->addWidget(toPageSpin_, 1);
    rangeLay->addLayout(fromToRow);
    lay->addWidget(rangeCard);

    // 3. Paper & Margins
    lay->addWidget(makeSectionHeader(i18n::tr("纸张与页边距")));
    auto* paperCard = new QFrame(content);
    paperCard->setProperty("unifiedGroup", true);
    paperCard->setFrameShape(QFrame::NoFrame);
    auto* paperLay = new QVBoxLayout(paperCard);
    paperLay->setContentsMargins(10, 10, 10, 10);
    paperLay->setSpacing(8);

    auto* paperRow = new QHBoxLayout();
    paperRow->setContentsMargins(0, 0, 0, 0);
    paperRow->setSpacing(8);
    paperSizeCombo_ = new QComboBox(paperCard);
    paperSizeCombo_->setObjectName(QStringLiteral("printInspectorPaperSizeCombo"));
    paperSizeCombo_->addItem(QStringLiteral("A4 (210 × 297 mm)"), static_cast<int>(QPageSize::A4));
    paperSizeCombo_->addItem(QStringLiteral("A3 (297 × 420 mm)"), static_cast<int>(QPageSize::A3));
    paperSizeCombo_->addItem(QStringLiteral("A5 (148 × 210 mm)"), static_cast<int>(QPageSize::A5));
    paperSizeCombo_->addItem(QStringLiteral("Letter (216 × 279 mm)"), static_cast<int>(QPageSize::Letter));
    paperSizeCombo_->addItem(QStringLiteral("Legal (216 × 356 mm)"), static_cast<int>(QPageSize::Legal));
    paperSizeCombo_->addItem(QStringLiteral("B5 (176 × 250 mm)"), static_cast<int>(QPageSize::B5));
    paperRow->addWidget(new QLabel(i18n::tr("纸张"), paperCard));
    paperRow->addWidget(paperSizeCombo_, 1);
    paperLay->addLayout(paperRow);

    auto* marginGrid = new QGridLayout();
    marginGrid->setContentsMargins(0, 0, 0, 0);
    marginGrid->setHorizontalSpacing(10);
    marginGrid->setVerticalSpacing(6);
    marginTopSpin_ = makeMarginSpin(QStringLiteral("printInspectorMarginTopSpin"), i18n::tr("上边距（毫米）"));
    marginBottomSpin_ = makeMarginSpin(QStringLiteral("printInspectorMarginBottomSpin"), i18n::tr("下边距（毫米）"));
    marginLeftSpin_ = makeMarginSpin(QStringLiteral("printInspectorMarginLeftSpin"), i18n::tr("左边距（毫米）"));
    marginRightSpin_ = makeMarginSpin(QStringLiteral("printInspectorMarginRightSpin"), i18n::tr("右边距（毫米）"));
    auto makeMarginField = [paperCard](const QString& labelText, QDoubleSpinBox* spin) {
        auto* cell = new QWidget(paperCard);
        auto* cellLay = new QVBoxLayout(cell);
        cellLay->setContentsMargins(0, 0, 0, 0);
        cellLay->setSpacing(3);
        auto* lbl = new QLabel(labelText, cell);
        lbl->setProperty("role", QStringLiteral("mutedHint"));
        cellLay->addWidget(lbl);
        cellLay->addWidget(spin);
        return cell;
    };
    marginGrid->addWidget(makeMarginField(i18n::tr("上边距"), marginTopSpin_), 0, 0);
    marginGrid->addWidget(makeMarginField(i18n::tr("下边距"), marginBottomSpin_), 0, 1);
    marginGrid->addWidget(makeMarginField(i18n::tr("左边距"), marginLeftSpin_), 1, 0);
    marginGrid->addWidget(makeMarginField(i18n::tr("右边距"), marginRightSpin_), 1, 1);
    paperLay->addLayout(marginGrid);
    lay->addWidget(paperCard);

    lay->addStretch(1);
    scroll->setWidget(content);
    paneLay->addWidget(scroll, 1);

    // Sticky footer actions
    auto* footerDivider = new QFrame(pane);
    footerDivider->setProperty("unifiedDivider", true);
    paneLay->addWidget(footerDivider);

    auto* footer = new QWidget(pane);
    auto* footerLay = new QVBoxLayout(footer);
    footerLay->setContentsMargins(14, 10, 14, 12);
    footerLay->setSpacing(8);

    systemPropsBtn_ = new QPushButton(i18n::tr("系统驱动属性..."), footer);
    systemPropsBtn_->setObjectName(QStringLiteral("printPreviewSystemPropsBtn"));
    systemPropsBtn_->setProperty("compactAction", true);

    exportPdfBtn_ = new QPushButton(i18n::tr("导出 PDF"), footer);
    exportPdfBtn_->setObjectName(QStringLiteral("printPreviewExportPdfBtn"));
    exportPdfBtn_->setVisible(false);

    printBtn_ = new QPushButton(i18n::tr("打印"), footer);
    printBtn_->setObjectName(QStringLiteral("printPreviewPrintBtn"));
    printBtn_->setProperty("primaryAction", true);
    printBtn_->setDefault(true);

    auto* primaryRow = new QHBoxLayout();
    primaryRow->setContentsMargins(0, 0, 0, 0);
    primaryRow->setSpacing(8);
    primaryRow->addWidget(exportPdfBtn_, 1);
    primaryRow->addWidget(printBtn_, 1);
    footerLay->addLayout(primaryRow);
    footerLay->addWidget(systemPropsBtn_);
    paneLay->addWidget(footer, 0);

    connect(rangeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this]() {
        const bool isRange = (rangeCombo_->currentData().toInt() == static_cast<int>(QPrinter::PageRange));
        fromPageSpin_->setEnabled(isRange);
        toPageSpin_->setEnabled(isRange);
    });
    connect(fromPageSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (toPageSpin_->value() < val) toPageSpin_->setValue(val);
    });
    connect(toPageSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (fromPageSpin_->value() > val) fromPageSpin_->setValue(val);
    });
    connect(paperSizeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &ApplePrintPreviewDialog::applyPageLayoutFromInspector);
    connect(colorModeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this]() {
        if (syncing_ || !printer_) return;
        printer_->setColorMode(static_cast<QPrinter::ColorMode>(colorModeCombo_->currentData().toInt()));
        if (preview_) {
            preview_->updatePreview();
            syncStateFromPreview();
        }
    });
    for (QDoubleSpinBox* sp : {marginTopSpin_, marginBottomSpin_, marginLeftSpin_, marginRightSpin_}) {
        connect(sp, &QDoubleSpinBox::editingFinished,
                this, &ApplePrintPreviewDialog::applyPageLayoutFromInspector);
    }
    return pane;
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
    if (fromPageSpin_ && toPageSpin_) {
        const QSignalBlocker b1(fromPageSpin_);
        const QSignalBlocker b2(toPageSpin_);
        const int prevMax = toPageSpin_->maximum();
        fromPageSpin_->setMaximum(count);
        toPageSpin_->setMaximum(count);
        if (toPageSpin_->value() == prevMax || toPageSpin_->value() > count) {
            toPageSpin_->setValue(count);
        }
        if (fromPageSpin_->value() > count) {
            fromPageSpin_->setValue(1);
        }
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

void ApplePrintPreviewDialog::syncInspectorFromPrinter()
{
    if (!printer_) return;
    syncing_ = true;
    if (printerCombo_) {
        const QSignalBlocker b(printerCombo_);
        const int idx = printerCombo_->findData(printer_->printerName());
        if (idx >= 0) printerCombo_->setCurrentIndex(idx);
    }
    if (copiesSpin_) {
        const QSignalBlocker b(copiesSpin_);
        copiesSpin_->setValue(qBound(1, printer_->copyCount(), 99));
    }
    if (collateCheck_) {
        const QSignalBlocker b(collateCheck_);
        collateCheck_->setChecked(printer_->collateCopies());
    }
    if (colorModeCombo_) {
        const QSignalBlocker b(colorModeCombo_);
        const int idx = colorModeCombo_->findData(static_cast<int>(printer_->colorMode()));
        if (idx >= 0) colorModeCombo_->setCurrentIndex(idx);
    }
    const QPageLayout layout = printer_->pageLayout();
    if (paperSizeCombo_) {
        const QSignalBlocker b(paperSizeCombo_);
        const int idx = paperSizeCombo_->findData(static_cast<int>(layout.pageSize().id()));
        if (idx >= 0) paperSizeCombo_->setCurrentIndex(idx);
    }
    const QMarginsF m = layout.margins(QPageLayout::Millimeter);
    if (marginTopSpin_) { const QSignalBlocker b(marginTopSpin_); marginTopSpin_->setValue(qBound(0.0, m.top(), 50.0)); }
    if (marginBottomSpin_) { const QSignalBlocker b(marginBottomSpin_); marginBottomSpin_->setValue(qBound(0.0, m.bottom(), 50.0)); }
    if (marginLeftSpin_) { const QSignalBlocker b(marginLeftSpin_); marginLeftSpin_->setValue(qBound(0.0, m.left(), 50.0)); }
    if (marginRightSpin_) { const QSignalBlocker b(marginRightSpin_); marginRightSpin_->setValue(qBound(0.0, m.right(), 50.0)); }
    syncing_ = false;
}

void ApplePrintPreviewDialog::applyPageLayoutFromInspector()
{
    if (syncing_ || !printer_) return;
    QPageLayout layout = printer_->pageLayout();
    if (paperSizeCombo_) {
        const auto pid = static_cast<QPageSize::PageSizeId>(paperSizeCombo_->currentData().toInt());
        layout.setPageSize(QPageSize(pid));
    }
    if (marginLeftSpin_ && marginTopSpin_ && marginRightSpin_ && marginBottomSpin_) {
        layout.setUnits(QPageLayout::Millimeter);
        layout.setMargins(QMarginsF(marginLeftSpin_->value(),
                                    marginTopSpin_->value(),
                                    marginRightSpin_->value(),
                                    marginBottomSpin_->value()));
    }
    printer_->setPageLayout(layout);
    if (preview_) {
        preview_->updatePreview();
        syncStateFromPreview();
    }
}

void ApplePrintPreviewDialog::syncExportOptionsToPrinter()
{
    if (!printer_) return;
    if (colorModeCombo_) {
        printer_->setColorMode(static_cast<QPrinter::ColorMode>(colorModeCombo_->currentData().toInt()));
    }
    if (rangeCombo_ && rangeCombo_->currentData().toInt() == static_cast<int>(QPrinter::PageRange)) {
        printer_->setPrintRange(QPrinter::PageRange);
        printer_->setFromTo(fromPageSpin_ ? fromPageSpin_->value() : 1,
                            toPageSpin_ ? toPageSpin_->value() : qMax(1, preview_ ? preview_->pageCount() : 1));
    } else {
        printer_->setPrintRange(QPrinter::AllPages);
        printer_->setFromTo(0, 0);
    }
    applyPageLayoutFromInspector();
}

void ApplePrintPreviewDialog::applyPrintOptionsToPrinter()
{
    if (!printer_) return;
    if (printer_->outputFormat() == QPrinter::PdfFormat) {
        printer_->setOutputFormat(QPrinter::NativeFormat);
    }
    if (printerCombo_) {
        const QString name = printerCombo_->currentData().toString();
        if (!name.isEmpty()) printer_->setPrinterName(name);
    }
    if (copiesSpin_) printer_->setCopyCount(copiesSpin_->value());
    if (collateCheck_) printer_->setCollateCopies(collateCheck_->isChecked());
    syncExportOptionsToPrinter();
}

void ApplePrintPreviewDialog::openSystemDriverProperties()
{
    if (!printer_ || !preview_) return;
    applyPrintOptionsToPrinter();
    QPrintDialog dlg(printer_, this);
    dlg.setWindowTitle(i18n::tr("系统打印机属性"));
    if (dlg.exec() == QDialog::Accepted) {
        syncInspectorFromPrinter();
        preview_->updatePreview();
        syncStateFromPreview();
    }
}

void ApplePrintPreviewDialog::triggerPrint()
{
    if (!printer_ || !preview_) return;
    applyPrintOptionsToPrinter();
    preview_->print();
    accept();
}
