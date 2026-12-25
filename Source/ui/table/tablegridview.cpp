#include "tablegridview.h"
#include "tablecelldelegate.h"
#include "tableoverviewbar.h"
#include "tableresultmodel.h"

#include "apptheme.h"
#include "emptystateoverlay.h"
#include "smoothscroll.h"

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

using tableui::text;

TableGridView::TableGridView(QWidget* parent)
    : QWidget(parent),
      dataset_(std::make_shared<TableGridDataset>()),
      leftModel_(new TableGridModel(dataset_, false, this)),
      rightModel_(new TableGridModel(dataset_, true, this)),
      copyCellLtoRButton_(new QToolButton(this)),
      copyCellRtoLButton_(new QToolButton(this)),
      copyRowLtoRButton_(new QToolButton(this)),
      copyRowRtoLButton_(new QToolButton(this)),
      editHintLabel_(new QLabel(text("双击单元格可直接编辑（CSV / TSV / XLSX）"), this)),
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

    QWidget* actionBar = new QWidget(this);
    actionBar->setObjectName(QStringLiteral("tableGridActionBar"));
    actionBar->setProperty("flatActionBar", true);
    QHBoxLayout* actionLayout = new QHBoxLayout(actionBar);
    actionLayout->setContentsMargins(8, 3, 8, 3);
    actionLayout->setSpacing(4);

    copyCellLtoRButton_->setObjectName(QStringLiteral("tableGridCopyCellLtoR"));
    copyCellLtoRButton_->setText(text("复制单元格 →"));
    copyCellLtoRButton_->setToolTip(text("将左侧当前单元格内容写回右侧对应单元格"));
    copyCellRtoLButton_->setObjectName(QStringLiteral("tableGridCopyCellRtoL"));
    copyCellRtoLButton_->setText(text("← 复制单元格"));
    copyCellRtoLButton_->setToolTip(text("将右侧当前单元格内容写回左侧对应单元格"));
    copyRowLtoRButton_->setObjectName(QStringLiteral("tableGridCopyRowLtoR"));
    copyRowLtoRButton_->setText(text("复制整行 →"));
    copyRowLtoRButton_->setToolTip(text("将左侧当前行所有映射列写回右侧对应行"));
    copyRowRtoLButton_->setObjectName(QStringLiteral("tableGridCopyRowRtoL"));
    copyRowRtoLButton_->setText(text("← 复制整行"));
    copyRowRtoLButton_->setToolTip(text("将右侧当前行所有映射列写回左侧对应行"));
    prevDiffColButton_ = new QToolButton(this);
    prevDiffColButton_->setObjectName(QStringLiteral("tableGridPrevDiffCol"));
    prevDiffColButton_->setToolTip(text("横向滚动到当前行左侧视口外的差异列"));
    prevDiffColButton_->setVisible(false);
    nextDiffColButton_ = new QToolButton(this);
    nextDiffColButton_->setObjectName(QStringLiteral("tableGridNextDiffCol"));
    nextDiffColButton_->setToolTip(text("横向滚动到当前行右侧视口外的差异列"));
    nextDiffColButton_->setVisible(false);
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
    closeErrBtn->setText(QStringLiteral("×"));
    closeErrBtn->setAutoRaise(true);
    connect(closeErrBtn, &QToolButton::clicked, this, &TableGridView::clearWriteError);
    errLayout->addWidget(errorBannerLabel_, 1);
    errLayout->addWidget(closeErrBtn);
    errorBanner_->setVisible(false);

    configurePane(leftView_, leftModel_, false);
    configurePane(rightView_, rightModel_, true);
    overviewBar_ = new TableOverviewBar(this);

    splitter_->setObjectName(QStringLiteral("tableGridSplitter"));
    splitter_->setChildrenCollapsible(false);
    splitter_->setHandleWidth(6);
    splitter_->setOpaqueResize(true);
    splitter_->addWidget(leftView_);
    splitter_->addWidget(rightView_);
    splitter_->setStretchFactor(0, 100);
    splitter_->setStretchFactor(1, 102);
    emptyOverlay_ = new EmptyStateOverlay(this);
    emptyOverlay_->setIcon(apptheme::IconId::TableCompare);
    emptyOverlay_->setTitle(text("开始表格比较"));
    emptyOverlay_->setDescription(text("拖入 CSV / TSV / Excel / ODS / JSONL / SQLite 文件，自动对齐行列并支持单元格级对比"));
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
    root->addWidget(actionBar);

    connect(leftModel_, &TableGridModel::cellEditRequested,
            this, &TableGridView::cellEditRequested);
    connect(rightModel_, &TableGridModel::cellEditRequested,
            this, &TableGridView::cellEditRequested);

    connect(leftView_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        rightView_->verticalScrollBar()->setValue(val);
        syncingScroll_ = false;
        syncOverviewViewport();
    });
    connect(rightView_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        leftView_->verticalScrollBar()->setValue(val);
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
        syncingResize_ = false;
    });
    connect(rightView_->horizontalHeader(), &QHeaderView::sectionResized,
            this, [this](int logicalIndex, int, int newSize) {
        if (syncingResize_) return;
        syncingResize_ = true;
        leftView_->setColumnWidth(logicalIndex, newSize);
        syncingResize_ = false;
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
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerItem);
    if (!rightSide) {
        view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
    smoothscroll::install(view);
    view->verticalHeader()->setVisible(false);
    const int baseRowH = qMax(28, view->fontMetrics().height() + 10);
    view->verticalHeader()->setDefaultSectionSize(baseRowH);
    view->horizontalHeader()->setMinimumSectionSize(48);
    view->horizontalHeader()->setStretchLastSection(false);
    view->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    view->horizontalHeader()->setTextElideMode(Qt::ElideRight);
    view->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    view->setContextMenuPolicy(Qt::CustomContextMenu);
    view->setAccessibleName(rightSide ? text("右侧表格网格") : text("左侧表格网格"));

    connect(view->horizontalHeader(), &QHeaderView::customContextMenuRequested,
            this, [this, view, rightSide](const QPoint& pos) {
        auto* header = view->horizontalHeader();
        emit headerMenuRequested(header->mapToGlobal(pos), rightSide, header->logicalIndexAt(pos) - 1);
    });
    connect(view, &QWidget::customContextMenuRequested,
            this, [this, rightSide](const QPoint& pos) {
        showCellContextMenu(rightSide, pos);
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
    if ((watched == leftView_ || watched == rightView_) && event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->matches(QKeySequence::Copy)) {
            copySelectionToClipboard(qobject_cast<QTableView*>(watched));
            ke->accept();
            return true;
        }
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
                               bool rightEditable)
{
    leftModel_->beginReset();
    rightModel_->beginReset();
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
        maxCols = qMax(maxCols, qMax(d.gridCellsA.size(), d.gridCellsB.size()));
        maxCols = qMax(maxCols, qMax(d.fieldCountA, d.fieldCountB));
    }
    for (const auto& d : equalRows) {
        maxCols = qMax(maxCols, qMax(d.gridCellsA.size(), d.gridCellsB.size()));
        maxCols = qMax(maxCols, qMax(d.fieldCountA, d.fieldCountB));
    }
    dataset_->dataColumnCount = qMin(maxCols, tablecompare::kMaxGridColumns);
    dataset_->rebuildRows();
    leftModel_->endReset();
    rightModel_->endReset();

    applyDefaultColumnWidths();
    applySampledRowHeights();
    syncOverview();
    updateActionButtons();
    if (emptyOverlay_) emptyOverlay_->setVisible(false);
}

void TableGridView::clearResults()
{
    leftModel_->beginReset();
    rightModel_->beginReset();
    dataset_->differences.clear();
    dataset_->equalRows.clear();
    dataset_->headerA.clear();
    dataset_->headerB.clear();
    dataset_->rightColumnOrder.clear();
    dataset_->ignoredColumns.clear();
    dataset_->unimportantColumns.clear();
    dataset_->dataColumnCount = 0;
    dataset_->rows.clear();
    leftModel_->endReset();
    rightModel_->endReset();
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
    return leftView_->isColumnHidden(dataCol + 1);
}

void TableGridView::setColumnHidden(int dataCol, bool hidden)
{
    leftView_->setColumnHidden(dataCol + 1, hidden);
    rightView_->setColumnHidden(dataCol + 1, hidden);
}

void TableGridView::resetColumnLayout()
{
    for (int c = 0; c < dataset_->dataColumnCount; ++c) {
        setColumnHidden(c, false);
    }
    applyDefaultColumnWidths();
}

void TableGridView::applyDefaultColumnWidths()
{
    syncingResize_ = true;
    const QFontMetrics cellFm(leftView_->font());
    const QFontMetrics headerFm(leftView_->horizontalHeader()->font());
    const QFontMetrics rowNumFm(apptheme::monoFont(9));

    quint64 maxRowNum = 100;
    const int totalRows = dataset_->rows.size();
    const int sampleLimit = qMin(totalRows, 64);
    for (int r = 0; r < sampleLimit; ++r) {
        if (const auto* d = dataset_->rowAt(r)) {
            maxRowNum = qMax(maxRowNum, qMax(d->rowA, d->rowB));
        }
    }
    if (totalRows > sampleLimit) {
        if (const auto* last = dataset_->rowAt(totalRows - 1)) {
            maxRowNum = qMax(maxRowNum, qMax(last->rowA, last->rowB));
        }
    }
    const int rowColW = qBound(52, rowNumFm.horizontalAdvance(QString::number(maxRowNum)) + 24, 96);
    leftView_->setColumnWidth(0, rowColW);
    rightView_->setColumnWidth(0, rowColW);

    const int maxSampledCols = qMin(dataset_->dataColumnCount, 256);
    for (int dataCol = 0; dataCol < dataset_->dataColumnCount; ++dataCol) {
        const QString hL = dataset_->headerFor(dataCol, false);
        const QString hR = dataset_->headerFor(dataCol, true);
        int width = qMax(headerFm.horizontalAdvance(hL), headerFm.horizontalAdvance(hR)) + 28;
        if (dataCol < maxSampledCols) {
            for (int r = 0; r < sampleLimit; ++r) {
                const auto* d = dataset_->rowAt(r);
                if (!d) continue;
                for (bool rightSide : {false, true}) {
                    const QString val = dataset_->cellValue(*d, dataCol, rightSide);
                    if (val.isEmpty()) continue;
                    const qsizetype nl = val.indexOf(QLatin1Char('\n'));
                    const QString line = (nl >= 0 ? val.left(nl) : val).left(48);
                    width = qMax(width, cellFm.horizontalAdvance(line) + 22);
                }
            }
        }
        const int clamped = qBound(76, width, 260);
        leftView_->setColumnWidth(dataCol + 1, clamped);
        rightView_->setColumnWidth(dataCol + 1, clamped);
    }
    syncingResize_ = false;
}

void TableGridView::applySampledRowHeights()
{
    const int lineH = qMax(18, leftView_->fontMetrics().height() + 4);
    const int baseH = qMax(28, leftView_->fontMetrics().height() + 10);
    leftView_->verticalHeader()->setDefaultSectionSize(baseH);
    rightView_->verticalHeader()->setDefaultSectionSize(baseH);
    const int scanRows = qMin(dataset_->rows.size(), 4000);
    for (int r = 0; r < scanRows; ++r) {
        const auto* d = dataset_->rowAt(r);
        if (!d) continue;
        int maxLines = 1;
        const auto checkList = [&](const QStringList& cells) {
            for (const QString& cell : cells) {
                if (cell.contains(QLatin1Char('\n'))) {
                    const int lines = qMin(4, static_cast<int>(cell.count(QLatin1Char('\n'))) + 1);
                    if (lines > maxLines) maxLines = lines;
                    if (maxLines >= 4) return;
                }
            }
        };
        checkList(d->gridCellsA);
        if (maxLines < 4) checkList(d->gridCellsB);
        if (maxLines > 1) {
            const int h = baseH + (maxLines - 1) * lineH;
            leftView_->setRowHeight(r, h);
            rightView_->setRowHeight(r, h);
        }
    }
}

QList<int> TableGridView::differenceRows() const
{
    QList<int> list;
    for (int r = 0; r < dataset_->rows.size(); ++r) {
        const auto* d = dataset_->rowAt(r);
        if (d && !dataset_->isEffectiveEqual(*d)) {
            list.append(r);
        }
    }
    return list;
}

QList<int> TableGridView::offscreenDiffColumns(bool rightOfViewport) const
{
    QList<int> out;
    const tablecompare::TableDifference* diff = dataset_->rowAt(currentRow());
    if (!diff || dataset_->isEffectiveEqual(*diff) || diff->changedColumns.isEmpty()) {
        return out;
    }
    const int vpWidth = leftView_->viewport()->width();
    if (vpWidth <= 0) {
        return out;
    }
    QList<int> sorted(diff->changedColumns.cbegin(), diff->changedColumns.cend());
    std::sort(sorted.begin(), sorted.end());
    for (int dataCol : sorted) {
        const int col = dataCol + 1;
        if (col < 1 || col >= leftModel_->columnCount() || leftView_->isColumnHidden(col)) {
            continue;
        }
        const int colLeft = leftView_->columnViewportPosition(col);
        const int colRight = colLeft + leftView_->columnWidth(col);
        if (rightOfViewport) {
            if (colLeft >= vpWidth - 4) {
                out.append(dataCol);
            }
        } else {
            if (colRight <= 4) {
                out.append(dataCol);
            }
        }
    }
    return out;
}

bool TableGridView::jumpToDiffColumn(int direction)
{
    const int row = currentRow();
    if (row < 0) return false;
    const QList<int> cols = offscreenDiffColumns(direction > 0);
    if (cols.isEmpty()) return false;
    const int dataCol = direction > 0 ? cols.first() : cols.last();
    const int targetCol = dataCol + 1;
    syncingSelection_ = true;
    const QModelIndex lIdx = leftModel_->index(row, targetCol);
    const QModelIndex rIdx = rightModel_->index(row, targetCol);
    leftView_->setCurrentIndex(lIdx);
    rightView_->setCurrentIndex(rIdx);
    leftView_->scrollTo(lIdx, QAbstractItemView::PositionAtCenter);
    rightView_->scrollTo(rIdx, QAbstractItemView::PositionAtCenter);
    syncingSelection_ = false;
    updateActionButtons();
    return true;
}

void TableGridView::updateOffscreenDiffColumns()
{
    if (!prevDiffColButton_ || !nextDiffColButton_) return;
    const QList<int> leftCols = offscreenDiffColumns(false);
    const QList<int> rightCols = offscreenDiffColumns(true);
    const auto formatNames = [this](const QList<int>& cols) {
        QStringList names;
        for (int c : cols) names.append(dataset_->headerFor(c, false));
        return names;
    };
    if (leftCols.isEmpty()) {
        prevDiffColButton_->setVisible(false);
        prevDiffColButton_->setEnabled(false);
    } else {
        const QStringList names = formatNames(leftCols);
        prevDiffColButton_->setText(leftCols.size() == 1
            ? text("← 差异列 %1").arg(names.first().left(12))
            : text("← %1 个差异列").arg(leftCols.size()));
        prevDiffColButton_->setToolTip(text("左侧视口外差异列：") + names.join(QStringLiteral("、")));
        prevDiffColButton_->setEnabled(!dataset_->busy);
        prevDiffColButton_->setVisible(true);
    }
    if (rightCols.isEmpty()) {
        nextDiffColButton_->setVisible(false);
        nextDiffColButton_->setEnabled(false);
    } else {
        const QStringList names = formatNames(rightCols);
        nextDiffColButton_->setText(rightCols.size() == 1
            ? text("差异列 %1 →").arg(names.first().left(12))
            : text("%1 个差异列 →").arg(rightCols.size()));
        nextDiffColButton_->setToolTip(text("右侧视口外差异列：") + names.join(QStringLiteral("、")));
        nextDiffColButton_->setEnabled(!dataset_->busy);
        nextDiffColButton_->setVisible(true);
    }
}

bool TableGridView::selectRow(int visualRow, bool focusChangedColumn)
{
    if (visualRow < 0 || visualRow >= dataset_->rows.size()) return false;
    int targetCol = qBound(0, currentDataColumn() + 1, leftModel_->columnCount() - 1);
    if (focusChangedColumn) {
        if (const auto* d = dataset_->rowAt(visualRow)) {
            if (!d->changedColumns.isEmpty()) {
                targetCol = qBound(1, d->changedColumns.first() + 1, leftModel_->columnCount() - 1);
            } else if (leftModel_->columnCount() > 1) {
                targetCol = 1;
            }
        }
    }
    syncingSelection_ = true;
    const int leftH = leftView_->horizontalScrollBar()->value();
    const QModelIndex lIdx = leftModel_->index(visualRow, targetCol);
    const QModelIndex rIdx = rightModel_->index(visualRow, targetCol);
    leftView_->setCurrentIndex(lIdx);
    rightView_->setCurrentIndex(rIdx);
    leftView_->scrollTo(lIdx, QAbstractItemView::PositionAtCenter);
    rightView_->scrollTo(rIdx, QAbstractItemView::PositionAtCenter);
    leftView_->horizontalScrollBar()->setValue(leftH);
    rightView_->horizontalScrollBar()->setValue(leftH);
    syncingSelection_ = false;
    if (overviewBar_) overviewBar_->setSelectedRow(visualRow);
    updateActionButtons();
    emit currentRowChanged(visualRow);
    return true;
}

void TableGridView::syncOverview()
{
    if (!overviewBar_) return;
    const QList<int> list = differenceRows();
    const QVector<int> diffRows(list.cbegin(), list.cend());
    overviewBar_->setRows(dataset_->rows.size(), diffRows);
    syncOverviewViewport();
}

void TableGridView::syncOverviewViewport()
{
    if (!overviewBar_ || dataset_->rows.isEmpty()) return;
    int first = leftView_->rowAt(0);
    int last = leftView_->rowAt(leftView_->viewport()->height() - 1);
    if (first < 0) first = 0;
    if (last < first) last = dataset_->rows.size() - 1;
    overviewBar_->setViewport(first, qMax(1, last - first + 1));
    if (currentRow() >= 0) overviewBar_->setSelectedRow(currentRow());
}

void TableGridView::selectFirstDifference()
{
    const QList<int> diffs = differenceRows();
    if (!diffs.isEmpty()) {
        selectRow(diffs.first(), true);
    } else if (rowCount() > 0) {
        selectRow(0, false);
    }
}

void TableGridView::selectNextDifference()
{
    selectDifference(1);
}

void TableGridView::selectPreviousDifference()
{
    selectDifference(-1);
}

void TableGridView::selectDifference(int direction)
{
    const QList<int> diffs = differenceRows();
    if (diffs.isEmpty()) return;
    const int cur = currentRow();
    int target = direction > 0 ? diffs.first() : diffs.last();
    if (cur >= 0) {
        if (direction > 0) {
            for (int r : diffs) {
                if (r > cur) { target = r; break; }
            }
        } else {
            for (auto it = diffs.crbegin(); it != diffs.crend(); ++it) {
                if (*it < cur) { target = *it; break; }
            }
        }
    }
    selectRow(target, true);
}

void TableGridView::showWriteError(const QString& message)
{
    errorBannerLabel_->setText(message);
    errorBanner_->setVisible(!message.isEmpty());
}

void TableGridView::clearWriteError()
{
    errorBannerLabel_->clear();
    errorBanner_->setVisible(false);
}

void TableGridView::syncSelectionFrom(bool fromRight)
{
    if (syncingSelection_) return;
    QTableView* src = fromRight ? rightView_ : leftView_;
    QTableView* dst = fromRight ? leftView_ : rightView_;
    TableGridModel* dstModel = fromRight ? leftModel_ : rightModel_;
    const QModelIndex idx = src->currentIndex();
    if (!idx.isValid()) {
        updateActionButtons();
        return;
    }
    syncingSelection_ = true;
    const QModelIndex mapped = dstModel->index(idx.row(), idx.column());
    if (mapped.isValid()) {
        dst->setCurrentIndex(mapped);
    }
    syncingSelection_ = false;
    updateActionButtons();
    emit currentRowChanged(idx.row());
}

void TableGridView::updateActionButtons()
{
    const int row = currentRow();
    const int col = currentDataColumn();
    const tablecompare::TableDifference* diff = dataset_->rowAt(row);
    const bool hasBothRows = diff && diff->rowA > 0 && diff->rowB > 0;
    const bool canLtoR = !dataset_->busy && hasBothRows && dataset_->rightEditable
        && col >= 0 && dataset_->physicalColumn(col, true) >= 0;
    const bool canRtoL = !dataset_->busy && hasBothRows && dataset_->leftEditable
        && col >= 0 && dataset_->physicalColumn(col, false) >= 0;
    const bool canRowLtoR = !dataset_->busy && hasBothRows && dataset_->rightEditable
        && dataset_->dataColumnCount > 0;
    const bool canRowRtoL = !dataset_->busy && hasBothRows && dataset_->leftEditable
        && dataset_->dataColumnCount > 0;
    copyCellLtoRButton_->setEnabled(canLtoR);
    copyCellRtoLButton_->setEnabled(canRtoL);
    copyRowLtoRButton_->setEnabled(canRowLtoR);
    copyRowRtoLButton_->setEnabled(canRowRtoL);
    updateOffscreenDiffColumns();
}

void TableGridView::copySelectionToClipboard(QTableView* view) const
{
    if (!view || !view->model()) return;
    QModelIndexList selected;
    if (QItemSelectionModel* sm = view->selectionModel()) {
        selected = sm->selectedIndexes();
    }
    if (selected.isEmpty()) {
        const QModelIndex cur = view->currentIndex();
        if (!cur.isValid()) return;
        if (QClipboard* cb = QApplication::clipboard()) {
            cb->setText(cur.data(Qt::DisplayRole).toString());
        }
        return;
    }
    if (selected.size() == 1) {
        if (QClipboard* cb = QApplication::clipboard()) {
            cb->setText(selected.first().data(Qt::DisplayRole).toString());
        }
        return;
    }
    QSet<int> rowSet;
    QSet<int> colSet;
    QHash<QPair<int, int>, QString> cellTexts;
    for (const QModelIndex& idx : selected) {
        if (!idx.isValid() || view->isColumnHidden(idx.column())) continue;
        rowSet.insert(idx.row());
        colSet.insert(idx.column());
        cellTexts.insert(qMakePair(idx.row(), idx.column()),
                         idx.data(Qt::DisplayRole).toString());
    }
    if (rowSet.isEmpty() || colSet.isEmpty()) return;
    QList<int> rows(rowSet.begin(), rowSet.end());
    QList<int> cols(colSet.begin(), colSet.end());
    std::sort(rows.begin(), rows.end());
    std::sort(cols.begin(), cols.end());
    QStringList lines;
    lines.reserve(rows.size());
    for (int r : rows) {
        QStringList fields;
        fields.reserve(cols.size());
        for (int c : cols) {
            fields.append(cellTexts.value(qMakePair(r, c)));
        }
        lines.append(fields.join(QLatin1Char('\t')));
    }
    if (QClipboard* cb = QApplication::clipboard()) {
        cb->setText(lines.join(QLatin1Char('\n')));
    }
}

void TableGridView::showCellContextMenu(bool rightSide, const QPoint& pos)
{
    QTableView* view = rightSide ? rightView_ : leftView_;
    const QModelIndex idx = view->indexAt(pos);
    if (!idx.isValid()) return;
    view->setCurrentIndex(idx);
    const int row = idx.row();
    const int dataCol = idx.column() - 1;
    const tablecompare::TableDifference* diff = dataset_->rowAt(row);
    if (!diff) return;

    QMenu menu(view);
    if (dataCol >= 0) {
        QAction* editAct = menu.addAction(text("编辑此单元格 (双击 / F2)"));
        editAct->setEnabled(dataset_->isSideCellEditable(*diff, dataCol, rightSide));
        connect(editAct, &QAction::triggered, this, [this, view, idx, rightSide, row, dataCol, diff]() {
            if (dataset_->isCellTruncated(*diff, dataCol, rightSide)) {
                emit fullCellEditRequested(rightSide, row, dataCol);
            } else {
                view->edit(idx);
            }
        });
        menu.addSeparator();

        const bool hasBoth = diff->rowA > 0 && diff->rowB > 0;
        QAction* cellLtoR = menu.addAction(text("用左侧值覆写右侧单元格"));
        cellLtoR->setEnabled(!dataset_->busy && hasBoth && dataset_->rightEditable
                             && dataset_->physicalColumn(dataCol, true) >= 0);
        connect(cellLtoR, &QAction::triggered, this, [this, row, dataCol]() {
            emit copyCellRequested(row, dataCol, true);
        });
        QAction* cellRtoL = menu.addAction(text("用右侧值覆写左侧单元格"));
        cellRtoL->setEnabled(!dataset_->busy && hasBoth && dataset_->leftEditable
                             && dataset_->physicalColumn(dataCol, false) >= 0);
        connect(cellRtoL, &QAction::triggered, this, [this, row, dataCol]() {
            emit copyCellRequested(row, dataCol, false);
        });
        QAction* rowLtoR = menu.addAction(text("用左侧整行覆写右侧整行"));
        rowLtoR->setEnabled(!dataset_->busy && hasBoth && dataset_->rightEditable);
        connect(rowLtoR, &QAction::triggered, this, [this, row]() {
            emit copyRowRequested(row, true);
        });
        QAction* rowRtoL = menu.addAction(text("用右侧整行覆写左侧整行"));
        rowRtoL->setEnabled(!dataset_->busy && hasBoth && dataset_->leftEditable);
        connect(rowRtoL, &QAction::triggered, this, [this, row]() {
            emit copyRowRequested(row, false);
        });
        menu.addSeparator();
    }

    QAction* copyVal = menu.addAction(text("复制单元格文本 (Ctrl+C)"));
    connect(copyVal, &QAction::triggered, this, [this, view]() {
        copySelectionToClipboard(view);
    });
    if (dataCol >= 0) {
        const bool isUnimp = dataset_->unimportantColumns.contains(dataCol);
        QAction* unimpAct = menu.addAction(
            isUnimp
                ? text("取消不重要列 (%1) 并重比").arg(dataset_->headerFor(dataCol, rightSide))
                : text("设为不重要列 (%1) 并重比").arg(dataset_->headerFor(dataCol, rightSide)));
        unimpAct->setEnabled(!dataset_->busy);
        connect(unimpAct, &QAction::triggered, this, [this, dataCol, isUnimp]() {
            emit toggleUnimportantColumnRequested(dataCol, !isUnimp);
        });
        QAction* ignoreAct = menu.addAction(
            text("忽略此列 (%1) 并重比").arg(dataset_->headerFor(dataCol, rightSide)));
        ignoreAct->setEnabled(!dataset_->busy);
        connect(ignoreAct, &QAction::triggered, this, [this, dataCol]() {
            emit ignoreColumnRequested(dataCol);
        });
    }
    menu.addSeparator();
    QAction* prevAct = menu.addAction(text("上一处差异 (F7)"));
    prevAct->setEnabled(!differenceRows().isEmpty());
    connect(prevAct, &QAction::triggered, this, &TableGridView::selectPreviousDifference);
    QAction* nextAct = menu.addAction(text("下一处差异 (F8)"));
    nextAct->setEnabled(!differenceRows().isEmpty());
    connect(nextAct, &QAction::triggered, this, &TableGridView::selectNextDifference);

    menu.exec(view->viewport()->mapToGlobal(pos));
}
