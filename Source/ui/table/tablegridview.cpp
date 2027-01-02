#include "tablegridview.h"
#include "workflowux.h"
#include "tablecelldelegate.h"
#include "tableoverviewbar.h"
#include "tableresultmodel.h"

#include "apptheme.h"
#include "emptystateoverlay.h"
#include "smoothscroll.h"
#include "i18n.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QSplitter>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>


TableGridView::TableGridView(QWidget* parent)
    : QWidget(parent),
      dataset_(std::make_shared<TableGridDataset>()),
      leftModel_(new TableGridModel(dataset_, false, this)),
      rightModel_(new TableGridModel(dataset_, true, this)),
      copyCellLtoRButton_(new QToolButton(this)),
      copyCellRtoLButton_(new QToolButton(this)),
      copyRowLtoRButton_(new QToolButton(this)),
      copyRowRtoLButton_(new QToolButton(this)),
      editHintLabel_(new QLabel(i18n::tr("双击单元格可直接编辑（CSV / TSV / XLSX）"), this)),
      errorBanner_(new QFrame(this)),
      errorBannerLabel_(new QLabel(this)),
      splitter_(new QSplitter(Qt::Horizontal, this)),
      leftView_(new QTableView(this)),
      rightView_(new QTableView(this))
{
    setObjectName(QStringLiteral("tableGridView"));
    leftModel_->setObjectName(QStringLiteral("tableGridLeftModel"));
    rightModel_->setObjectName(QStringLiteral("tableGridRightModel"));
    leftView_->setObjectName(QStringLiteral("tableGridLeft"));
    rightView_->setObjectName(QStringLiteral("tableGridRight"));

    actionBar_ = new QWidget(this);
    actionBar_->setObjectName(QStringLiteral("tableGridActionBar"));
    actionBar_->setProperty("flatActionBar", true);
    QHBoxLayout* actionLayout = new QHBoxLayout(actionBar_);
    actionLayout->setContentsMargins(8, 3, 8, 3);
    actionLayout->setSpacing(4);

    copyCellLtoRButton_->setObjectName(QStringLiteral("tableGridCopyCellLtoR"));
    copyCellLtoRButton_->setText(i18n::tr("复制单元格 →"));
    copyCellLtoRButton_->setToolTip(i18n::tr("将左侧当前单元格内容写回右侧对应单元格"));
    copyCellRtoLButton_->setObjectName(QStringLiteral("tableGridCopyCellRtoL"));
    copyCellRtoLButton_->setText(i18n::tr("← 复制单元格"));
    copyCellRtoLButton_->setToolTip(i18n::tr("将右侧当前单元格内容写回左侧对应单元格"));
    copyRowLtoRButton_->setObjectName(QStringLiteral("tableGridCopyRowLtoR"));
    copyRowLtoRButton_->setText(i18n::tr("复制整行 →"));
    copyRowLtoRButton_->setToolTip(i18n::tr("将左侧当前行所有映射列写回右侧对应行"));
    copyRowRtoLButton_->setObjectName(QStringLiteral("tableGridCopyRowRtoL"));
    copyRowRtoLButton_->setText(i18n::tr("← 复制整行"));
    copyRowRtoLButton_->setToolTip(i18n::tr("将右侧当前行所有映射列写回左侧对应行"));
    prevDiffColButton_ = new QToolButton(this);
    prevDiffColButton_->setObjectName(QStringLiteral("tableGridPrevDiffCol"));
    prevDiffColButton_->setToolTip(i18n::tr("横向滚动到当前行左侧视口外的差异列"));
    prevDiffColButton_->setVisible(false);
    nextDiffColButton_ = new QToolButton(this);
    nextDiffColButton_->setObjectName(QStringLiteral("tableGridNextDiffCol"));
    nextDiffColButton_->setToolTip(i18n::tr("横向滚动到当前行右侧视口外的差异列"));
    nextDiffColButton_->setVisible(false);
    freezeKeyColsButton_ = new QToolButton(this);
    freezeKeyColsButton_->setObjectName(QStringLiteral("tableGridFreezeKeyColsBtn"));
    freezeKeyColsButton_->setText(i18n::tr("冻结关键列"));
    freezeKeyColsButton_->setToolTip(i18n::tr("横向滚动超宽表时固定行号与关键列（未指定关键列时固定首列）"));
    freezeKeyColsButton_->setCheckable(true);
    freezeKeyColsButton_->setProperty("compactAction", true);
    saveEditsButton_ = new QToolButton(this);
    saveEditsButton_->setObjectName(QStringLiteral("tableGridSaveEditsBtn"));
    saveEditsButton_->setText(i18n::tr("保存修改"));
    saveEditsButton_->setToolTip(i18n::tr("将当前暂存的单元格/行修改批量原子写回磁盘 (Ctrl+S)"));
    saveEditsButton_->setProperty("primaryAction", true);
    saveEditsButton_->setProperty("compactAction", true);
    saveEditsButton_->setVisible(false);
    for (QToolButton* btn : {copyCellLtoRButton_, copyCellRtoLButton_,
                             copyRowLtoRButton_, copyRowRtoLButton_,
                             prevDiffColButton_, nextDiffColButton_}) {
        btn->setProperty("compactAction", true);
        btn->setEnabled(false);
    }
    editHintLabel_->setObjectName(QStringLiteral("tableGridEditHint"));
    editHintLabel_->setProperty("role", QStringLiteral("mutedHint"));
    actionLayout->addWidget(copyCellLtoRButton_);
    actionLayout->addWidget(copyCellRtoLButton_);
    actionLayout->addWidget(copyRowLtoRButton_);
    actionLayout->addWidget(copyRowRtoLButton_);
    actionLayout->addWidget(freezeKeyColsButton_);
    actionLayout->addWidget(saveEditsButton_);
    actionLayout->addWidget(prevDiffColButton_);
    actionLayout->addWidget(nextDiffColButton_);
    actionLayout->addStretch(1);
    actionLayout->addWidget(editHintLabel_);

    errorBanner_->setObjectName(QStringLiteral("tableWriteErrorBanner"));
    errorBanner_->setProperty("role", QStringLiteral("dangerBanner"));
    QHBoxLayout* errLayout = new QHBoxLayout(errorBanner_);
    errLayout->setContentsMargins(8, 3, 6, 3);
    errorBannerLabel_->setObjectName(QStringLiteral("tableWriteErrorText"));
    errorBannerLabel_->setWordWrap(true);
    QToolButton* closeErrBtn = new QToolButton(errorBanner_);
    closeErrBtn->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeErrBtn->setIconSize(QSize(12, 12));
    closeErrBtn->setFixedSize(22, 22);
    closeErrBtn->setToolTip(i18n::tr("关闭提示"));
    closeErrBtn->setAutoRaise(true);
    connect(closeErrBtn, &QToolButton::clicked, this, &TableGridView::clearWriteError);
    errLayout->addWidget(errorBannerLabel_, 1);
    errLayout->addWidget(closeErrBtn);
    errorBanner_->setVisible(false);

    configurePane(leftView_, leftModel_, false);
    configurePane(rightView_, rightModel_, true);
    leftFrozenView_ = new QTableView(leftView_);
    rightFrozenView_ = new QTableView(rightView_);
    leftFrozenView_->setObjectName(QStringLiteral("tableGridFrozenLeft"));
    rightFrozenView_->setObjectName(QStringLiteral("tableGridFrozenRight"));
    configureFrozenPane(leftView_, leftFrozenView_, leftModel_, false);
    configureFrozenPane(rightView_, rightFrozenView_, rightModel_, true);
    overviewBar_ = new TableOverviewBar(this);

    splitter_->setObjectName(QStringLiteral("tableGridSplitter"));
    splitter_->setChildrenCollapsible(false);
    splitter_->setHandleWidth(6);
    splitter_->setOpaqueResize(true);
    splitter_->addWidget(leftView_);
    splitter_->addWidget(rightView_);
    splitter_->setStretchFactor(0, 100);
    splitter_->setStretchFactor(1, 102);
    workflowux::persistSplitter(splitter_, QStringLiteral("table_grid"));
    workflowux::persistHeaderWidths(leftView_->horizontalHeader(), QStringLiteral("table_grid_left_hdr"));
    workflowux::persistHeaderWidths(rightView_->horizontalHeader(), QStringLiteral("table_grid_right_hdr"));
    emptyOverlay_ = new EmptyStateOverlay(this);
    emptyOverlay_->setIcon(apptheme::IconId::TableCompare);
    emptyOverlay_->setTitle(i18n::tr("开始表格比较"));
    emptyOverlay_->setDescription(i18n::tr("拖入 CSV / TSV / Excel / ODS / JSONL / SQLite 文件，自动对齐行列并支持单元格级对比"));
    emptyOverlay_->attachTo(this);
    connect(splitter_, &QSplitter::splitterMoved, this, [this](int, int) {
        if (!syncingSplitter_) {
            userDraggedSplitter_ = true;
        }
    });

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(errorBanner_);
    root->addWidget(overviewBar_);
    root->addWidget(splitter_, 1);
    root->addWidget(actionBar_);
    actionBar_->setVisible(false);

    connect(leftModel_, &TableGridModel::cellEditRequested,
            this, &TableGridView::cellEditRequested);
    connect(rightModel_, &TableGridModel::cellEditRequested,
            this, &TableGridView::cellEditRequested);

    connect(leftView_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        rightView_->verticalScrollBar()->setValue(val);
        if (leftFrozenView_) leftFrozenView_->verticalScrollBar()->setValue(val);
        if (rightFrozenView_) rightFrozenView_->verticalScrollBar()->setValue(val);
        syncingScroll_ = false;
        syncOverviewViewport();
    });
    smoothscroll::linkPair(leftView_->verticalScrollBar(), rightView_->verticalScrollBar());
    connect(rightView_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        leftView_->verticalScrollBar()->setValue(val);
        if (leftFrozenView_) leftFrozenView_->verticalScrollBar()->setValue(val);
        if (rightFrozenView_) rightFrozenView_->verticalScrollBar()->setValue(val);
        syncingScroll_ = false;
        syncOverviewViewport();
    });
    connect(overviewBar_, &TableOverviewBar::rowActivated, this, [this](int row) {
        selectRow(row, true);
    });
    connect(leftView_->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        rightView_->horizontalScrollBar()->setValue(val);
        syncingScroll_ = false;
        updateOffscreenDiffColumns();
    });
    connect(rightView_->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        leftView_->horizontalScrollBar()->setValue(val);
        syncingScroll_ = false;
        updateOffscreenDiffColumns();
    });

    connect(leftView_->horizontalHeader(), &QHeaderView::sectionResized,
            this, [this](int logicalIndex, int, int newSize) {
        if (syncingResize_) return;
        syncingResize_ = true;
        rightView_->setColumnWidth(logicalIndex, newSize);
        if (leftFrozenView_) leftFrozenView_->setColumnWidth(logicalIndex, newSize);
        if (rightFrozenView_) rightFrozenView_->setColumnWidth(logicalIndex, newSize);
        syncingResize_ = false;
        updateFrozenGeometry();
    });
    connect(rightView_->horizontalHeader(), &QHeaderView::sectionResized,
            this, [this](int logicalIndex, int, int newSize) {
        if (syncingResize_) return;
        syncingResize_ = true;
        leftView_->setColumnWidth(logicalIndex, newSize);
        if (leftFrozenView_) leftFrozenView_->setColumnWidth(logicalIndex, newSize);
        if (rightFrozenView_) rightFrozenView_->setColumnWidth(logicalIndex, newSize);
        syncingResize_ = false;
        updateFrozenGeometry();
    });

    connect(leftView_->selectionModel(), &QItemSelectionModel::currentChanged,
            this, [this](const QModelIndex&, const QModelIndex&) {
        syncSelectionFrom(false);
    });
    connect(rightView_->selectionModel(), &QItemSelectionModel::currentChanged,
            this, [this](const QModelIndex&, const QModelIndex&) {
        syncSelectionFrom(true);
    });

    connect(copyCellLtoRButton_, &QToolButton::clicked, this, [this]() {
        const int r = currentRow();
        const int c = currentDataColumn();
        if (r >= 0 && c >= 0) emit copyCellRequested(r, c, true);
    });
    connect(copyCellRtoLButton_, &QToolButton::clicked, this, [this]() {
        const int r = currentRow();
        const int c = currentDataColumn();
        if (r >= 0 && c >= 0) emit copyCellRequested(r, c, false);
    });
    connect(copyRowLtoRButton_, &QToolButton::clicked, this, [this]() {
        const int r = currentRow();
        if (r >= 0) emit copyRowRequested(r, true);
    });
    connect(copyRowRtoLButton_, &QToolButton::clicked, this, [this]() {
        const int r = currentRow();
        if (r >= 0) emit copyRowRequested(r, false);
    });
    connect(prevDiffColButton_, &QToolButton::clicked, this, [this]() {
        jumpToDiffColumn(-1);
    });
    connect(nextDiffColButton_, &QToolButton::clicked, this, [this]() {
        jumpToDiffColumn(1);
    });
    connect(freezeKeyColsButton_, &QToolButton::toggled, this, &TableGridView::setFreezeKeyColumns);
    connect(saveEditsButton_, &QToolButton::clicked, this, &TableGridView::saveEditsRequested);
}

void TableGridView::configurePane(QTableView* view, TableGridModel* model, bool rightSide)
{
    view->setModel(model);
    view->setSelectionBehavior(QAbstractItemView::SelectItems);
    view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    view->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    view->setAlternatingRowColors(true);
    view->setItemDelegate(new TableCellDelegate(view));
    view->setWordWrap(false);
    view->setTextElideMode(Qt::ElideRight);
    view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    if (!rightSide) {
        view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
    smoothscroll::install(view);
    view->verticalHeader()->setVisible(false);
    view->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    const int baseRowH = qMax(28, view->fontMetrics().height() + 10);
    view->verticalHeader()->setDefaultSectionSize(baseRowH);
    view->horizontalHeader()->setMinimumSectionSize(48);
    view->horizontalHeader()->setStretchLastSection(false);
    view->horizontalHeader()->setSectionsMovable(true);
    view->horizontalHeader()->setSectionsClickable(true);
    view->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    view->horizontalHeader()->setTextElideMode(Qt::ElideRight);
    view->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    view->setContextMenuPolicy(Qt::CustomContextMenu);
    view->setAccessibleName(rightSide ? i18n::tr("右侧表格网格") : i18n::tr("左侧表格网格"));

    connect(view->horizontalHeader(), &QHeaderView::sectionClicked,
            this, [this, rightSide](int logicalIndex) {
        handleHeaderSectionClicked(rightSide, logicalIndex);
    });
    connect(view->horizontalHeader(), &QHeaderView::sectionMoved,
            this, [this, rightSide](int logicalIndex, int oldVisualIndex, int newVisualIndex) {
        handleHeaderSectionMoved(rightSide, logicalIndex, oldVisualIndex, newVisualIndex);
    });

    connect(view->horizontalHeader(), &QHeaderView::customContextMenuRequested,
            this, [this, view, rightSide](const QPoint& pos) {
        auto* header = view->horizontalHeader();
        emit headerMenuRequested(header->mapToGlobal(pos), rightSide, header->logicalIndexAt(pos) - 1);
    });
    connect(view, &QWidget::customContextMenuRequested,
            this, [this, view, rightSide](const QPoint& pos) {
        showCellContextMenu(view, rightSide, pos);
    });
    connect(view, &QTableView::doubleClicked,
            this, [this, rightSide](const QModelIndex& idx) {
        if (!idx.isValid() || idx.column() < 1 || !dataset_) return;
        const tablecompare::TableDifference* diff = dataset_->rowAt(idx.row());
        if (diff && dataset_->isSideCellEditable(*diff, idx.column() - 1, rightSide)
            && dataset_->isCellTruncated(*diff, idx.column() - 1, rightSide)) {
            emit fullCellEditRequested(rightSide, idx.row(), idx.column() - 1);
        }
    });

    view->installEventFilter(this);
    QShortcut* copySc = new QShortcut(QKeySequence::Copy, view);
    copySc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copySc, &QShortcut::activated, this, [this, view]() {
        copySelectionToClipboard(view);
    });
}

bool TableGridView::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == leftView_ || watched == rightView_
         || watched == leftFrozenView_ || watched == rightFrozenView_)
        && event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->matches(QKeySequence::Copy)) {
            copySelectionToClipboard(qobject_cast<QTableView*>(watched));
            ke->accept();
            return true;
        }
    }
    if ((watched == leftView_ || watched == rightView_) && event && event->type() == QEvent::Resize) {
        updateFrozenGeometry();
    }
    return QWidget::eventFilter(watched, event);
}

void TableGridView::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (splitter_ && width() > 160 && !userDraggedSplitter_) {
        const int sbW = rightView_ && rightView_->verticalScrollBar()
            ? qMax(10, rightView_->verticalScrollBar()->sizeHint().width())
            : 12;
        const int avail = qMax(100, width() - splitter_->handleWidth());
        const int leftW = qMax(40, (avail - sbW) / 2);
        const int rightW = qMax(40, avail - leftW);
        syncingSplitter_ = true;
        splitter_->setSizes({leftW, rightW});
        syncingSplitter_ = false;
    }
    updateFrozenGeometry();
    updateOffscreenDiffColumns();
}

void TableGridView::setResults(const QVector<tablecompare::TableDifference>& differences,
                               const QVector<tablecompare::TableDifference>& equalRows,
                               const QStringList& headerA,
                               const QStringList& headerB,
                               const QVector<int>& rightColumnOrder,
                               const QSet<int>& ignoredColumns,
                               const QSet<int>& unimportantColumns,
                               bool leftEditable,
                               bool rightEditable,
                               const std::shared_ptr<tablecompare::TableTextArena>& arena)
{
    leftModel_->beginReset();
    rightModel_->beginReset();
    dataset_->arena = arena;
    dataset_->differences = differences;
    dataset_->equalRows = equalRows;
    dataset_->headerA = headerA;
    dataset_->headerB = headerB;
    dataset_->rightColumnOrder = rightColumnOrder;
    dataset_->ignoredColumns = ignoredColumns;
    dataset_->unimportantColumns = unimportantColumns;
    dataset_->leftEditable = leftEditable;
    dataset_->rightEditable = rightEditable;

    int maxCols = qMax(headerA.size(), headerB.size());
    for (const auto& d : differences) {
        maxCols = qMax(maxCols, qMax(d.cellCount(false), d.cellCount(true)));
        maxCols = qMax(maxCols, qMax(d.fieldCountA, d.fieldCountB));
    }
    for (const auto& d : equalRows) {
        maxCols = qMax(maxCols, qMax(d.cellCount(false), d.cellCount(true)));
        maxCols = qMax(maxCols, qMax(d.fieldCountA, d.fieldCountB));
    }
    dataset_->dataColumnCount = qMin(maxCols, tablecompare::kMaxGridColumns);
    dataset_->rebuildRows();
    leftModel_->endReset();
    rightModel_->endReset();

    applyDefaultColumnWidths();
    applySampledRowHeights();
    applyStoredColumnLayout();
    refreshFrozenColumns();
    syncSortIndicators();
    syncOverview();
    updateActionButtons();
    if (emptyOverlay_) emptyOverlay_->setVisible(false);
}

void TableGridView::setDirtyBuffer(const std::shared_ptr<TableDirtyBuffer>& buffer)
{
    dataset_->dirtyBuffer = buffer;
    refreshDirtyOverlays();
}

void TableGridView::refreshDirtyOverlays()
{
    if (leftModel_) leftModel_->notifyAllDataChanged();
    if (rightModel_) rightModel_->notifyAllDataChanged();
    updateActionButtons();
}

void TableGridView::setPendingDirtyCount(int count)
{
    if (!saveEditsButton_) return;
    if (count > 0) {
        saveEditsButton_->setText(i18n::tr("保存修改 (%1)").arg(count));
        saveEditsButton_->setVisible(true);
        saveEditsButton_->setEnabled(!dataset_->busy);
    } else {
        saveEditsButton_->setVisible(false);
    }
}

void TableGridView::sortBySection(int section, Qt::SortOrder order, bool rightSide)
{
    if (section < 0 || section > dataset_->dataColumnCount) {
        clearSort();
        return;
    }
    leftModel_->beginReset();
    rightModel_->beginReset();
    dataset_->sortSection = section;
    dataset_->sortOrder = order;
    dataset_->sortByRightSide = rightSide;
    dataset_->rebuildRows();
    leftModel_->endReset();
    rightModel_->endReset();
    applySampledRowHeights();
    syncSortIndicators();
    syncOverview();
    updateActionButtons();
}

void TableGridView::clearSort()
{
    if (dataset_->sortSection < 0) return;
    leftModel_->beginReset();
    rightModel_->beginReset();
    dataset_->sortSection = -1;
    dataset_->sortOrder = Qt::AscendingOrder;
    dataset_->sortByRightSide = false;
    dataset_->rebuildRows();
    leftModel_->endReset();
    rightModel_->endReset();
    applySampledRowHeights();
    syncSortIndicators();
    syncOverview();
    updateActionButtons();
}

int TableGridView::sortSection() const { return dataset_->sortSection; }
Qt::SortOrder TableGridView::sortOrder() const { return dataset_->sortOrder; }

void TableGridView::handleHeaderSectionClicked(bool fromRight, int logicalIndex)
{
    if (dataset_->busy || dataset_->rows.isEmpty()) return;
    if (logicalIndex < 0 || logicalIndex > dataset_->dataColumnCount) return;
    if (dataset_->sortSection != logicalIndex) {
        sortBySection(logicalIndex, Qt::AscendingOrder, fromRight);
    } else if (dataset_->sortOrder == Qt::AscendingOrder) {
        sortBySection(logicalIndex, Qt::DescendingOrder, fromRight);
    } else {
        clearSort();
    }
}

void TableGridView::syncSortIndicators()
{
    const bool shown = (dataset_->sortSection >= 0);
    for (QTableView* view : {leftView_, rightView_, leftFrozenView_, rightFrozenView_}) {
        if (!view || !view->horizontalHeader()) continue;
        view->horizontalHeader()->setSortIndicatorShown(shown);
        if (shown) {
            view->horizontalHeader()->setSortIndicator(dataset_->sortSection, dataset_->sortOrder);
        }
    }
}

std::optional<TableGridDataset::RowRef> TableGridView::rowRefAt(int visualRow) const
{
    return dataset_->rowRefAt(visualRow);
}

QString TableGridView::displayedCellValue(int visualRow, int dataCol, bool rightSide) const
{
    const auto ref = dataset_->rowRefAt(visualRow);
    if (!ref) return QString();
    return dataset_->cellValueForRef(*ref, dataCol, rightSide);
}

void TableGridView::clearResults()
{
    leftModel_->beginReset();
    rightModel_->beginReset();
    dataset_->arena.reset();
    dataset_->differences.clear();
    dataset_->equalRows.clear();
    dataset_->headerA.clear();
    dataset_->headerB.clear();
    dataset_->rightColumnOrder.clear();
    dataset_->ignoredColumns.clear();
    dataset_->unimportantColumns.clear();
    dataset_->dataColumnCount = 0;
    dataset_->sortSection = -1;
    dataset_->rows.clear();
    leftModel_->endReset();
    rightModel_->endReset();
    refreshFrozenColumns();
    syncSortIndicators();
    syncOverview();
    updateActionButtons();
    if (emptyOverlay_) emptyOverlay_->setVisible(true);
}

void TableGridView::setFilter(int filter)
{
    if (dataset_->filter == filter) return;
    leftModel_->beginReset();
    rightModel_->beginReset();
    dataset_->filter = filter;
    dataset_->rebuildRows();
    leftModel_->endReset();
    rightModel_->endReset();
    applySampledRowHeights();
    syncOverview();
    updateActionButtons();
}

void TableGridView::setIgnoreMinorDifferences(bool ignore)
{
    if (dataset_->ignoreMinorDifferences == ignore) return;
    leftModel_->beginReset();
    rightModel_->beginReset();
    dataset_->ignoreMinorDifferences = ignore;
    dataset_->rebuildRows();
    leftModel_->endReset();
    rightModel_->endReset();
    applySampledRowHeights();
    syncOverview();
    updateActionButtons();
}

void TableGridView::setSearchText(const QString& keyword)
{
    const QString trimmed = keyword.trimmed();
    if (dataset_->searchText == trimmed) return;
    leftModel_->beginReset();
    rightModel_->beginReset();
    dataset_->searchText = trimmed;
    dataset_->rebuildRows();
    leftModel_->endReset();
    rightModel_->endReset();
    applySampledRowHeights();
    syncOverview();
    updateActionButtons();
}

void TableGridView::setHighlightNullToken(bool enabled)
{
    if (dataset_->highlightNullToken == enabled) return;
    dataset_->highlightNullToken = enabled;
    leftView_->viewport()->update();
    rightView_->viewport()->update();
}

void TableGridView::setEditHint(const QString& hint)
{
    if (!editHintLabel_) return;
    editHintLabel_->setText(hint);
    editHintLabel_->setToolTip(hint);
}

void TableGridView::setBusy(bool busy)
{
    dataset_->busy = busy;
    const QAbstractItemView::EditTriggers triggers = busy
        ? QAbstractItemView::NoEditTriggers
        : (QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    leftView_->setEditTriggers(triggers);
    rightView_->setEditTriggers(triggers);
    if (leftFrozenView_) leftFrozenView_->setEditTriggers(triggers);
    if (rightFrozenView_) rightFrozenView_->setEditTriggers(triggers);
    updateActionButtons();
}

int TableGridView::rowCount() const
{
    return dataset_->rows.size();
}

int TableGridView::totalRowsForMode() const
{
    return dataset_->totalRowsForMode();
}

int TableGridView::dataColumnCount() const
{
    return dataset_->dataColumnCount;
}

int TableGridView::currentRow() const
{
    if (leftView_->currentIndex().isValid()) return leftView_->currentIndex().row();
    if (rightView_->currentIndex().isValid()) return rightView_->currentIndex().row();
    return -1;
}

int TableGridView::currentDataColumn() const
{
    const QModelIndex idx = rightView_->hasFocus() && rightView_->currentIndex().isValid()
        ? rightView_->currentIndex()
        : leftView_->currentIndex();
    if (idx.isValid() && idx.column() >= 1) {
        return idx.column() - 1;
    }
    return dataset_->dataColumnCount > 0 ? 0 : -1;
}

const tablecompare::TableDifference* TableGridView::differenceAtRow(int visualRow) const
{
    return dataset_->rowAt(visualRow);
}

QString TableGridView::headerFor(int logicalCol, bool rightSide) const
{
    return dataset_->headerFor(logicalCol, rightSide);
}

bool TableGridView::isColumnHidden(int dataCol) const
{
    if (dataCol < 0) return false;
    if (dataCol >= dataset_->dataColumnCount) {
        return persistedHiddenDataCols_.contains(dataCol);
    }
    return leftView_->isColumnHidden(dataCol + 1);
}

void TableGridView::setColumnHidden(int dataCol, bool hidden)
{
    if (dataCol < 0) return;
    if (hidden) persistedHiddenDataCols_.insert(dataCol);
    else persistedHiddenDataCols_.remove(dataCol);
    if (dataCol < dataset_->dataColumnCount) {
        leftView_->setColumnHidden(dataCol + 1, hidden);
        rightView_->setColumnHidden(dataCol + 1, hidden);
        refreshFrozenColumns();
        updateOffscreenDiffColumns();
    }
    emit columnLayoutChanged();
}

QVector<int> TableGridView::hiddenDataColumns() const
{
    QSet<int> hidden = persistedHiddenDataCols_;
    for (int c = 0; c < dataset_->dataColumnCount; ++c) {
        if (leftView_->isColumnHidden(c + 1)) hidden.insert(c);
        else hidden.remove(c);
    }
    QVector<int> out(hidden.cbegin(), hidden.cend());
    std::sort(out.begin(), out.end());
    return out;
}

void TableGridView::setHiddenDataColumns(const QSet<int>& hiddenDataCols)
{
    persistedHiddenDataCols_ = hiddenDataCols;
    for (int c = 0; c < dataset_->dataColumnCount; ++c) {
        const bool hide = persistedHiddenDataCols_.contains(c);
        leftView_->setColumnHidden(c + 1, hide);
        rightView_->setColumnHidden(c + 1, hide);
    }
    refreshFrozenColumns();
    updateOffscreenDiffColumns();
    emit columnLayoutChanged();
}

void TableGridView::showAllColumns()
{
    persistedHiddenDataCols_.clear();
    for (int c = 0; c < dataset_->dataColumnCount; ++c) {
        leftView_->setColumnHidden(c + 1, false);
        rightView_->setColumnHidden(c + 1, false);
    }
    refreshFrozenColumns();
    updateOffscreenDiffColumns();
    emit columnLayoutChanged();
}

void TableGridView::showOnlyDiffColumns()
{
    if (dataset_->dataColumnCount <= 0) return;
    QSet<int> diffCols;
    for (const auto& d : dataset_->differences) {
        for (int c : d.changedColumns) {
            if (c >= 0 && c < dataset_->dataColumnCount) diffCols.insert(c);
        }
    }
    if (diffCols.isEmpty()) {
        showAllColumns();
        return;
    }
    QSet<int> toHide;
    for (int c = 0; c < dataset_->dataColumnCount; ++c) {
        if (!diffCols.contains(c) && !keyDataColumns_.contains(c)) {
            toHide.insert(c);
        }
    }
    setHiddenDataColumns(toHide);
}

QVector<int> TableGridView::dataColumnOrder() const
{
    if (!userColumnOrder_.isEmpty()) {
        return userColumnOrder_;
    }
    QVector<int> order;
    const int colCount = leftModel_ ? leftModel_->columnCount() : 0;
    if (colCount <= 1) return order;
    const QHeaderView* hdr = leftView_->horizontalHeader();
    bool nonDefault = false;
    for (int vis = 1; vis < colCount; ++vis) {
        const int logical = hdr->logicalIndex(vis);
        if (logical >= 1) {
            const int dataCol = logical - 1;
            if (dataCol != order.size()) nonDefault = true;
            order.append(dataCol);
        }
    }
    return nonDefault ? order : QVector<int>{};
}

void TableGridView::setDataColumnOrder(const QVector<int>& dataOrder)
{
    userColumnOrder_.clear();
    QSet<int> seen;
    for (int dc : dataOrder) {
        if (dc >= 0 && dc < tablecompare::kMaxGridColumns && !seen.contains(dc)) {
            seen.insert(dc);
            userColumnOrder_.append(dc);
        }
    }
    applyStoredColumnLayout();
    refreshFrozenColumns();
    updateOffscreenDiffColumns();
    emit columnLayoutChanged();
}

bool TableGridView::moveDataColumn(int fromVisualDataIdx, int toVisualDataIdx)
{
    const int n = dataset_->dataColumnCount;
    if (n <= 1 || fromVisualDataIdx < 0 || fromVisualDataIdx >= n
        || toVisualDataIdx < 0 || toVisualDataIdx >= n
        || fromVisualDataIdx == toVisualDataIdx) {
        return false;
    }
    leftView_->horizontalHeader()->moveSection(fromVisualDataIdx + 1, toVisualDataIdx + 1);
    return true;
}

void TableGridView::applyStoredColumnLayout()
{
    const int colCount = leftModel_ ? leftModel_->columnCount() : 0;
    if (colCount <= 1) return;
    syncingMove_ = true;
    for (int c = 0; c < dataset_->dataColumnCount; ++c) {
        const bool hide = persistedHiddenDataCols_.contains(c);
        leftView_->setColumnHidden(c + 1, hide);
        rightView_->setColumnHidden(c + 1, hide);
    }
    QVector<int> desiredModelOrder;
    desiredModelOrder.reserve(colCount);
    desiredModelOrder.append(0);
    QSet<int> placed;
    placed.insert(0);
    for (int dc : std::as_const(userColumnOrder_)) {
        const int mc = dc + 1;
        if (mc >= 1 && mc < colCount && !placed.contains(mc)) {
            desiredModelOrder.append(mc);
            placed.insert(mc);
        }
    }
    for (int mc = 1; mc < colCount; ++mc) {
        if (!placed.contains(mc)) desiredModelOrder.append(mc);
    }
    for (QHeaderView* hdr : {leftView_->horizontalHeader(), rightView_->horizontalHeader()}) {
        for (int targetVis = 0; targetVis < desiredModelOrder.size(); ++targetVis) {
            const int curVis = hdr->visualIndex(desiredModelOrder.at(targetVis));
            if (curVis >= 0 && curVis != targetVis) {
                hdr->moveSection(curVis, targetVis);
            }
        }
    }
    syncingMove_ = false;
}

void TableGridView::handleHeaderSectionMoved(bool fromRight, int logicalIndex, int oldVisualIndex, int newVisualIndex)
{
    Q_UNUSED(oldVisualIndex);
    if (syncingMove_) return;
    QHeaderView* src = fromRight ? rightView_->horizontalHeader() : leftView_->horizontalHeader();
    QHeaderView* dst = fromRight ? leftView_->horizontalHeader() : rightView_->horizontalHeader();
    const int colCount = leftModel_ ? leftModel_->columnCount() : 0;
    if (!src || !dst || colCount <= 1) return;

    syncingMove_ = true;
    // Pin row-number column (logical 0) at visual index 0.
    if (logicalIndex == 0 && newVisualIndex != 0) {
        src->moveSection(newVisualIndex, 0);
    } else if (newVisualIndex == 0) {
        src->moveSection(0, 1);
    }
    if (const int rowNumVis = src->visualIndex(0); rowNumVis > 0) {
        src->moveSection(rowNumVis, 0);
    }

    QVector<int> nextDataOrder;
    nextDataOrder.reserve(qMax(0, colCount - 1));
    for (int vis = 0; vis < colCount; ++vis) {
        const int logical = src->logicalIndex(vis);
        const int dstVis = dst->visualIndex(logical);
        if (dstVis >= 0 && dstVis != vis) {
            dst->moveSection(dstVis, vis);
        }
        if (logical >= 1) {
            nextDataOrder.append(logical - 1);
        }
    }
    bool isNatural = true;
    for (int i = 0; i < nextDataOrder.size(); ++i) {
        if (nextDataOrder.at(i) != i) {
            isNatural = false;
            break;
        }
    }
    userColumnOrder_ = isNatural ? QVector<int>{} : nextDataOrder;
    syncingMove_ = false;

    if (freezeKeyColumns_) {
        refreshFrozenColumns();
    }
    updateOffscreenDiffColumns();
    emit columnLayoutChanged();
}

void TableGridView::resetColumnLayout()
{
    persistedHiddenDataCols_.clear();
    userColumnOrder_.clear();
    for (int c = 0; c < dataset_->dataColumnCount; ++c) {
        leftView_->setColumnHidden(c + 1, false);
        rightView_->setColumnHidden(c + 1, false);
    }
    applyStoredColumnLayout();
    applyDefaultColumnWidths();
    refreshFrozenColumns();
    updateOffscreenDiffColumns();
    emit columnLayoutChanged();
}

