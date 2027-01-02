#include "tablegridview.h"
#include "tablecelldelegate.h"
#include "tableoverviewbar.h"
#include "tableresultmodel.h"

#include "apptheme_tokens.h"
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
#include <limits>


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
        if (dataset_->arena) {
            maxLines = dataset_->arena->maxCellLineCount(d->cellsA, 4);
            if (maxLines < 4) {
                maxLines = qMax(maxLines, dataset_->arena->maxCellLineCount(d->cellsB, 4));
            }
        }
        if (maxLines > 1) {
            const int h = baseH + (maxLines - 1) * lineH;
            leftView_->setRowHeight(r, h);
            rightView_->setRowHeight(r, h);
            if (leftFrozenView_) leftFrozenView_->setRowHeight(r, h);
            if (rightFrozenView_) rightFrozenView_->setRowHeight(r, h);
        }
    }
    if (leftFrozenView_) leftFrozenView_->verticalHeader()->setDefaultSectionSize(baseH);
    if (rightFrozenView_) rightFrozenView_->verticalHeader()->setDefaultSectionSize(baseH);
}

void TableGridView::configureFrozenPane(QTableView* mainView, QTableView* frozenView,
                                        TableGridModel* model, bool rightSide)
{
    frozenView->setModel(model);
    frozenView->setSelectionModel(mainView->selectionModel());
    frozenView->setSelectionBehavior(QAbstractItemView::SelectItems);
    frozenView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    frozenView->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    frozenView->setAlternatingRowColors(true);
    frozenView->setItemDelegate(new TableCellDelegate(frozenView));
    frozenView->setWordWrap(false);
    frozenView->setTextElideMode(Qt::ElideRight);
    frozenView->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    frozenView->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    frozenView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    frozenView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    frozenView->setFrameShape(QFrame::NoFrame);
    frozenView->setFocusPolicy(Qt::StrongFocus);
    frozenView->verticalHeader()->setVisible(false);
    frozenView->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    frozenView->verticalHeader()->setDefaultSectionSize(mainView->verticalHeader()->defaultSectionSize());
    frozenView->horizontalHeader()->setMinimumSectionSize(48);
    frozenView->horizontalHeader()->setStretchLastSection(false);
    frozenView->horizontalHeader()->setSectionsClickable(true);
    frozenView->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    frozenView->horizontalHeader()->setTextElideMode(Qt::ElideRight);
    frozenView->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    frozenView->setContextMenuPolicy(Qt::CustomContextMenu);
    mainView->viewport()->stackUnder(frozenView);

    connect(frozenView->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        leftView_->verticalScrollBar()->setValue(val);
        rightView_->verticalScrollBar()->setValue(val);
        if (leftFrozenView_) leftFrozenView_->verticalScrollBar()->setValue(val);
        if (rightFrozenView_) rightFrozenView_->verticalScrollBar()->setValue(val);
        syncingScroll_ = false;
        syncOverviewViewport();
    });
    connect(frozenView->horizontalHeader(), &QHeaderView::sectionResized,
            this, [this](int logicalIndex, int, int newSize) {
        if (syncingResize_) return;
        syncingResize_ = true;
        leftView_->setColumnWidth(logicalIndex, newSize);
        rightView_->setColumnWidth(logicalIndex, newSize);
        if (leftFrozenView_) leftFrozenView_->setColumnWidth(logicalIndex, newSize);
        if (rightFrozenView_) rightFrozenView_->setColumnWidth(logicalIndex, newSize);
        syncingResize_ = false;
        updateFrozenGeometry();
    });
    connect(frozenView->horizontalHeader(), &QHeaderView::sectionClicked,
            this, [this, rightSide](int logicalIndex) {
        handleHeaderSectionClicked(rightSide, logicalIndex);
    });
    connect(frozenView->horizontalHeader(), &QHeaderView::customContextMenuRequested,
            this, [this, frozenView, rightSide](const QPoint& pos) {
        auto* header = frozenView->horizontalHeader();
        emit headerMenuRequested(header->mapToGlobal(pos), rightSide, header->logicalIndexAt(pos) - 1);
    });
    connect(frozenView, &QWidget::customContextMenuRequested,
            this, [this, frozenView, rightSide](const QPoint& pos) {
        showCellContextMenu(frozenView, rightSide, pos);
    });
    connect(frozenView, &QTableView::doubleClicked,
            this, [this, rightSide](const QModelIndex& idx) {
        if (!idx.isValid() || idx.column() < 1 || !dataset_) return;
        const tablecompare::TableDifference* diff = dataset_->rowAt(idx.row());
        if (diff && dataset_->isSideCellEditable(*diff, idx.column() - 1, rightSide)
            && dataset_->isCellTruncated(*diff, idx.column() - 1, rightSide)) {
            emit fullCellEditRequested(rightSide, idx.row(), idx.column() - 1);
        }
    });
    frozenView->installEventFilter(this);
    frozenView->setVisible(false);
}

QList<int> TableGridView::effectiveFrozenModelColumns() const
{
    QList<int> cols;
    if (!freezeKeyColumns_ || !leftModel_ || leftModel_->columnCount() <= 1) {
        return cols;
    }
    cols.append(0); // Row number column always leads
    QList<int> keys;
    for (int dc : keyDataColumns_) {
        const int mc = dc + 1;
        if (mc >= 1 && mc < leftModel_->columnCount() && !leftView_->isColumnHidden(mc)) {
            keys.append(mc);
        }
    }
    std::sort(keys.begin(), keys.end());
    if (keys.isEmpty()) {
        for (int mc = 1; mc < leftModel_->columnCount(); ++mc) {
            if (!leftView_->isColumnHidden(mc)) {
                keys.append(mc);
                break;
            }
        }
    }
    cols.append(keys);
    return cols;
}

void TableGridView::setKeyColumns(const QSet<int>& keyDataCols)
{
    if (keyDataColumns_ == keyDataCols) return;
    keyDataColumns_ = keyDataCols;
    refreshFrozenColumns();
}

void TableGridView::setFreezeKeyColumns(bool enabled)
{
    if (freezeKeyColumns_ == enabled) return;
    freezeKeyColumns_ = enabled;
    if (freezeKeyColsButton_ && freezeKeyColsButton_->isChecked() != enabled) {
        QSignalBlocker b(freezeKeyColsButton_);
        freezeKeyColsButton_->setChecked(enabled);
    }
    refreshFrozenColumns();
}

int TableGridView::frozenColumnCount() const
{
    return effectiveFrozenModelColumns().size();
}

void TableGridView::refreshFrozenColumns()
{
    if (!leftView_ || !rightView_ || !leftFrozenView_ || !rightFrozenView_) return;
    const int colCount = leftModel_->columnCount();
    const QList<int> frozenCols = effectiveFrozenModelColumns();

    const auto restoreOrder = [this, colCount](QHeaderView* hdr) {
        QVector<int> baseOrder;
        baseOrder.reserve(colCount);
        baseOrder.append(0);
        QSet<int> placed;
        placed.insert(0);
        for (int dc : std::as_const(userColumnOrder_)) {
            const int mc = dc + 1;
            if (mc >= 1 && mc < colCount && !placed.contains(mc)) {
                baseOrder.append(mc);
                placed.insert(mc);
            }
        }
        for (int mc = 1; mc < colCount; ++mc) {
            if (!placed.contains(mc)) baseOrder.append(mc);
        }
        for (int targetVis = 0; targetVis < baseOrder.size(); ++targetVis) {
            const int vis = hdr->visualIndex(baseOrder.at(targetVis));
            if (vis >= 0 && vis != targetVis) {
                hdr->moveSection(vis, targetVis);
            }
        }
    };

    syncingMove_ = true;
    if (frozenCols.isEmpty()) {
        restoreOrder(leftView_->horizontalHeader());
        restoreOrder(rightView_->horizontalHeader());
        syncingMove_ = false;
        leftFrozenView_->setVisible(false);
        rightFrozenView_->setVisible(false);
        return;
    }

    restoreOrder(leftView_->horizontalHeader());
    restoreOrder(rightView_->horizontalHeader());
    restoreOrder(leftFrozenView_->horizontalHeader());
    restoreOrder(rightFrozenView_->horizontalHeader());

    int targetVis = 0;
    for (int mc : frozenCols) {
        for (QHeaderView* hdr : {leftView_->horizontalHeader(), rightView_->horizontalHeader(),
                                 leftFrozenView_->horizontalHeader(), rightFrozenView_->horizontalHeader()}) {
            const int vis = hdr->visualIndex(mc);
            if (vis >= 0 && vis != targetVis) {
                hdr->moveSection(vis, targetVis);
            }
        }
        ++targetVis;
    }
    syncingMove_ = false;

    const QSet<int> frozenSet(frozenCols.cbegin(), frozenCols.cend());
    syncingResize_ = true;
    for (int c = 0; c < colCount; ++c) {
        const bool showInFrozen = frozenSet.contains(c);
        leftFrozenView_->setColumnHidden(c, !showInFrozen);
        rightFrozenView_->setColumnHidden(c, !showInFrozen);
        if (showInFrozen) {
            const int w = leftView_->columnWidth(c);
            leftFrozenView_->setColumnWidth(c, w);
            rightFrozenView_->setColumnWidth(c, w);
        }
    }
    syncingResize_ = false;
    leftFrozenView_->verticalScrollBar()->setValue(leftView_->verticalScrollBar()->value());
    rightFrozenView_->verticalScrollBar()->setValue(rightView_->verticalScrollBar()->value());
    leftFrozenView_->setVisible(true);
    rightFrozenView_->setVisible(true);
    updateFrozenGeometry();
}

void TableGridView::updateFrozenGeometry()
{
    if (!freezeKeyColumns_ || !leftFrozenView_ || !rightFrozenView_) return;
    const QList<int> frozenCols = effectiveFrozenModelColumns();
    if (frozenCols.isEmpty()) {
        leftFrozenView_->setVisible(false);
        rightFrozenView_->setVisible(false);
        return;
    }
    const auto placeOne = [&frozenCols](QTableView* mainView, QTableView* frozenView) {
        int totalW = 0;
        for (int c : frozenCols) {
            totalW += mainView->columnWidth(c);
        }
        const int maxW = qMax(0, mainView->viewport()->width() - 40);
        totalW = qMin(totalW, maxW);
        const int fw = mainView->frameWidth();
        const int h = mainView->viewport()->height() + mainView->horizontalHeader()->height();
        frozenView->setGeometry(fw, fw, totalW, qMax(0, h));
    };
    placeOne(leftView_, leftFrozenView_);
    placeOne(rightView_, rightFrozenView_);
}

bool TableGridView::beginInCellEdit(bool rightSide, int visualRow, int dataCol,
                                    const QString& fullInitialText)
{
    if (!dataset_ || dataset_->busy || visualRow < 0 || dataCol < 0) return false;
    const int modelCol = dataCol + 1;
    TableGridModel* model = rightSide ? rightModel_ : leftModel_;
    if (!model || visualRow >= model->rowCount() || modelCol >= model->columnCount()) return false;
    const QModelIndex idx = model->index(visualRow, modelCol);
    if (!idx.isValid() || !(model->flags(idx) & Qt::ItemIsEditable)) return false;

    const QList<int> frozenCols = effectiveFrozenModelColumns();
    const bool inFrozen = freezeKeyColumns_ && frozenCols.contains(modelCol);
    QTableView* targetView = inFrozen
        ? (rightSide ? rightFrozenView_ : leftFrozenView_)
        : (rightSide ? rightView_ : leftView_);
    if (!targetView) return false;
    if (!fullInitialText.isEmpty()) {
        if (auto* del = dynamic_cast<TableCellDelegate*>(targetView->itemDelegate())) {
            del->setPendingInitialText(visualRow, modelCol, fullInitialText);
        }
    }
    targetView->setCurrentIndex(idx);
    targetView->scrollTo(idx, QAbstractItemView::EnsureVisible);
    targetView->setFocus();
    targetView->edit(idx);
    return true;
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
            ? i18n::tr("← 差异列 %1").arg(names.first().left(12))
            : i18n::tr("← %1 个差异列").arg(leftCols.size()));
        prevDiffColButton_->setToolTip(i18n::tr("左侧视口外差异列：")
            + names.join(i18n::isEnglish() ? QStringLiteral(", ") : QStringLiteral("、")));
        prevDiffColButton_->setEnabled(!dataset_->busy);
        prevDiffColButton_->setVisible(true);
    }
    if (rightCols.isEmpty()) {
        nextDiffColButton_->setVisible(false);
        nextDiffColButton_->setEnabled(false);
    } else {
        const QStringList names = formatNames(rightCols);
        nextDiffColButton_->setText(rightCols.size() == 1
            ? i18n::tr("差异列 %1 →").arg(names.first().left(12))
            : i18n::tr("%1 个差异列 →").arg(rightCols.size()));
        nextDiffColButton_->setToolTip(i18n::tr("右侧视口外差异列：")
            + names.join(i18n::isEnglish() ? QStringLiteral(", ") : QStringLiteral("、")));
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

quint64 TableGridView::computeInsertRowForSide(int visualRow, bool rightSide, bool hasHeader) const
{
    const quint64 minDataRow = hasHeader ? 2 : 1;
    if (!dataset_ || dataset_->rows.isEmpty()) return minDataRow;
    const int n = dataset_->rows.size();
    const int start = qBound(0, visualRow, n - 1);
    if (dataset_->sortSection >= 0) {
        // When sorted by a column header, derive insertion position from natural row order
        // rather than sorted visual neighbors so we never insert above the header row.
        const auto* target = dataset_->rowAt(start);
        const quint64 srcRow = target ? (rightSide ? target->rowA : target->rowB) : 0;
        quint64 bestPrevDst = 0;
        quint64 bestPrevSrc = 0;
        quint64 bestNextDst = 0;
        quint64 bestNextSrc = std::numeric_limits<quint64>::max();
        const auto scanList = [&](const QVector<tablecompare::TableDifference>& list) {
            for (const auto& d : list) {
                const quint64 dst = rightSide ? d.rowB : d.rowA;
                const quint64 src = rightSide ? d.rowA : d.rowB;
                if (dst == 0 || src == 0) continue;
                if (srcRow > 0 && src < srcRow && src >= bestPrevSrc) {
                    bestPrevSrc = src;
                    bestPrevDst = dst;
                } else if (srcRow > 0 && src > srcRow && src < bestNextSrc) {
                    bestNextSrc = src;
                    bestNextDst = dst;
                }
            }
        };
        scanList(dataset_->differences);
        scanList(dataset_->equalRows);
        if (bestPrevDst > 0) return qMax(minDataRow, bestPrevDst + 1);
        if (bestNextDst > 0) return qMax(minDataRow, bestNextDst);
        return minDataRow;
    }
    for (int r = start - 1; r >= 0; --r) {
        if (const auto* d = dataset_->rowAt(r)) {
            const quint64 sideRow = rightSide ? d->rowB : d->rowA;
            if (sideRow > 0) return qMax(minDataRow, sideRow + 1);
        }
    }
    for (int r = start + 1; r < n; ++r) {
        if (const auto* d = dataset_->rowAt(r)) {
            const quint64 sideRow = rightSide ? d->rowB : d->rowA;
            if (sideRow > 0) return qMax(minDataRow, sideRow);
        }
    }
    return minDataRow;
}

void TableGridView::updateActionButtons()
{
    const int row = currentRow();
    const int col = currentDataColumn();
    const auto refOpt = dataset_->rowRefAt(row);
    const tablecompare::TableDifference* diff = dataset_->rowAt(row);
    const bool hasRowA = refOpt && !dataset_->isSideMissingForRef(*refOpt, false)
        && !dataset_->isSideRowDeletedForRef(*refOpt, false);
    const bool hasRowB = refOpt && !dataset_->isSideMissingForRef(*refOpt, true)
        && !dataset_->isSideRowDeletedForRef(*refOpt, true);
    const bool hasAnyRow = diff && (hasRowA || hasRowB);
    const bool canLtoR = !dataset_->busy && hasAnyRow && dataset_->rightEditable
        && col >= 0 && dataset_->physicalColumn(col, true) >= 0
        && (!hasRowA || dataset_->physicalColumn(col, false) >= 0);
    const bool canRtoL = !dataset_->busy && hasAnyRow && dataset_->leftEditable
        && col >= 0 && dataset_->physicalColumn(col, false) >= 0
        && (!hasRowB || dataset_->physicalColumn(col, true) >= 0);
    const bool canRowLtoR = !dataset_->busy && hasAnyRow && dataset_->rightEditable
        && dataset_->dataColumnCount > 0;
    const bool canRowRtoL = !dataset_->busy && hasAnyRow && dataset_->leftEditable
        && dataset_->dataColumnCount > 0;
    copyCellLtoRButton_->setEnabled(canLtoR);
    copyCellRtoLButton_->setEnabled(canRtoL);
    copyRowLtoRButton_->setEnabled(canRowLtoR);
    copyRowRtoLButton_->setEnabled(canRowRtoL);
    if (saveEditsButton_) {
        saveEditsButton_->setEnabled(!dataset_->busy);
    }
    if (actionBar_) {
        const bool hasRows = !dataset_->rows.isEmpty();
        const bool anyEditable = dataset_->leftEditable || dataset_->rightEditable;
        const bool hasDirty = saveEditsButton_ && saveEditsButton_->isVisible();
        actionBar_->setVisible(hasRows && (anyEditable || hasDirty));
    }

    if (hasRowA && !hasRowB) {
        copyRowLtoRButton_->setText(i18n::tr("插入整行 →"));
        copyRowLtoRButton_->setToolTip(i18n::tr("右侧缺失此行：将左侧整行插入右侧表格"));
        copyRowRtoLButton_->setText(i18n::tr("删除左侧行"));
        copyRowRtoLButton_->setToolTip(i18n::tr("右侧无此行：从左侧删除该多余行"));
    } else if (!hasRowA && hasRowB) {
        copyRowLtoRButton_->setText(i18n::tr("删除右侧行"));
        copyRowLtoRButton_->setToolTip(i18n::tr("左侧无此行：从右侧删除该多余行"));
        copyRowRtoLButton_->setText(i18n::tr("← 插入整行"));
        copyRowRtoLButton_->setToolTip(i18n::tr("左侧缺失此行：将右侧整行插入左侧表格"));
    } else {
        copyRowLtoRButton_->setText(i18n::tr("复制整行 →"));
        copyRowLtoRButton_->setToolTip(i18n::tr("将左侧当前行所有映射列写回右侧对应行"));
        copyRowRtoLButton_->setText(i18n::tr("← 复制整行"));
        copyRowRtoLButton_->setToolTip(i18n::tr("将右侧当前行所有映射列写回左侧对应行"));
    }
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
    if (QHeaderView* header = view->horizontalHeader()) {
        std::sort(cols.begin(), cols.end(), [header](int a, int b) {
            const int va = header->visualIndex(a);
            const int vb = header->visualIndex(b);
            return va != vb ? (va < vb) : (a < b);
        });
    } else {
        std::sort(cols.begin(), cols.end());
    }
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

void TableGridView::showCellContextMenu(QTableView* sourceView, bool rightSide, const QPoint& pos)
{
    QTableView* view = sourceView ? sourceView : (rightSide ? rightView_ : leftView_);
    const QPoint vpPos = view->viewport()->mapFrom(view, pos);
    const QModelIndex idx = view->indexAt(vpPos);
    if (!idx.isValid()) return;
    view->setCurrentIndex(idx);
    const int row = idx.row();
    const int dataCol = idx.column() - 1;
    const auto refOpt = dataset_->rowRefAt(row);
    const tablecompare::TableDifference* diff = dataset_->rowAt(row);
    if (!refOpt || !diff) return;

    QMenu menu(view);
    if (dataCol >= 0) {
        QAction* editAct = menu.addAction(i18n::tr("编辑此单元格 (双击 / F2)"));
        editAct->setEnabled(dataset_->isSideCellEditableForRef(*refOpt, dataCol, rightSide));
        connect(editAct, &QAction::triggered, this, [this, rightSide, row, dataCol, diff]() {
            if (dataset_->isCellTruncated(*diff, dataCol, rightSide)) {
                emit fullCellEditRequested(rightSide, row, dataCol);
            } else {
                beginInCellEdit(rightSide, row, dataCol);
            }
        });
        menu.addSeparator();

        const bool hasRowA = !dataset_->isSideMissingForRef(*refOpt, false)
            && !dataset_->isSideRowDeletedForRef(*refOpt, false);
        const bool hasRowB = !dataset_->isSideMissingForRef(*refOpt, true)
            && !dataset_->isSideRowDeletedForRef(*refOpt, true);
        const bool hasBoth = hasRowA && hasRowB;
        if (hasBoth) {
            QAction* cellLtoR = menu.addAction(i18n::tr("用左侧值覆写右侧单元格"));
            cellLtoR->setEnabled(!dataset_->busy && dataset_->rightEditable
                                 && dataset_->physicalColumn(dataCol, true) >= 0);
            connect(cellLtoR, &QAction::triggered, this, [this, row, dataCol]() {
                emit copyCellRequested(row, dataCol, true);
            });
            QAction* cellRtoL = menu.addAction(i18n::tr("用右侧值覆写左侧单元格"));
            cellRtoL->setEnabled(!dataset_->busy && dataset_->leftEditable
                                 && dataset_->physicalColumn(dataCol, false) >= 0);
            connect(cellRtoL, &QAction::triggered, this, [this, row, dataCol]() {
                emit copyCellRequested(row, dataCol, false);
            });
            QAction* rowLtoR = menu.addAction(i18n::tr("用左侧整行覆写右侧整行"));
            rowLtoR->setEnabled(!dataset_->busy && dataset_->rightEditable);
            connect(rowLtoR, &QAction::triggered, this, [this, row]() {
                emit copyRowRequested(row, true);
            });
            QAction* rowRtoL = menu.addAction(i18n::tr("用右侧整行覆写左侧整行"));
            rowRtoL->setEnabled(!dataset_->busy && dataset_->leftEditable);
            connect(rowRtoL, &QAction::triggered, this, [this, row]() {
                emit copyRowRequested(row, false);
            });
        } else if (hasRowA) {
            QAction* insertRowR = menu.addAction(i18n::tr("将左侧整行插入右侧"));
            insertRowR->setEnabled(!dataset_->busy && dataset_->rightEditable);
            connect(insertRowR, &QAction::triggered, this, [this, row]() {
                emit copyRowRequested(row, true);
            });
            QAction* insertCellR = menu.addAction(i18n::tr("将左侧单元格插入右侧新行"));
            insertCellR->setEnabled(!dataset_->busy && dataset_->rightEditable
                                    && dataset_->physicalColumn(dataCol, false) >= 0
                                    && dataset_->physicalColumn(dataCol, true) >= 0);
            connect(insertCellR, &QAction::triggered, this, [this, row, dataCol]() {
                emit copyCellRequested(row, dataCol, true);
            });
            QAction* deleteRowL = menu.addAction(i18n::tr("删除左侧多余行"));
            deleteRowL->setEnabled(!dataset_->busy && dataset_->leftEditable);
            connect(deleteRowL, &QAction::triggered, this, [this, row]() {
                emit deleteRowRequested(row, false);
            });
        } else if (hasRowB) {
            QAction* insertRowL = menu.addAction(i18n::tr("将右侧整行插入左侧"));
            insertRowL->setEnabled(!dataset_->busy && dataset_->leftEditable);
            connect(insertRowL, &QAction::triggered, this, [this, row]() {
                emit copyRowRequested(row, false);
            });
            QAction* insertCellL = menu.addAction(i18n::tr("将右侧单元格插入左侧新行"));
            insertCellL->setEnabled(!dataset_->busy && dataset_->leftEditable
                                    && dataset_->physicalColumn(dataCol, true) >= 0
                                    && dataset_->physicalColumn(dataCol, false) >= 0);
            connect(insertCellL, &QAction::triggered, this, [this, row, dataCol]() {
                emit copyCellRequested(row, dataCol, false);
            });
            QAction* deleteRowR = menu.addAction(i18n::tr("删除右侧多余行"));
            deleteRowR->setEnabled(!dataset_->busy && dataset_->rightEditable);
            connect(deleteRowR, &QAction::triggered, this, [this, row]() {
                emit deleteRowRequested(row, true);
            });
        }
        menu.addSeparator();
    }

    QAction* copyVal = menu.addAction(i18n::tr("复制单元格文本 (Ctrl+C)"));
    connect(copyVal, &QAction::triggered, this, [this, view]() {
        copySelectionToClipboard(view);
    });
    if (dataCol >= 0) {
        const bool isUnimp = dataset_->unimportantColumns.contains(dataCol);
        QAction* unimpAct = menu.addAction(
            isUnimp
                ? i18n::tr("取消不重要列 (%1) 并重比").arg(dataset_->headerFor(dataCol, rightSide))
                : i18n::tr("设为不重要列 (%1) 并重比").arg(dataset_->headerFor(dataCol, rightSide)));
        unimpAct->setEnabled(!dataset_->busy);
        connect(unimpAct, &QAction::triggered, this, [this, dataCol, isUnimp]() {
            emit toggleUnimportantColumnRequested(dataCol, !isUnimp);
        });
        QAction* ignoreAct = menu.addAction(
            i18n::tr("忽略此列 (%1) 并重比").arg(dataset_->headerFor(dataCol, rightSide)));
        ignoreAct->setEnabled(!dataset_->busy);
        connect(ignoreAct, &QAction::triggered, this, [this, dataCol]() {
            emit ignoreColumnRequested(dataCol);
        });
    }
    menu.addSeparator();
    QAction* prevAct = menu.addAction(i18n::tr("上一处差异 (F7)"));
    prevAct->setEnabled(!differenceRows().isEmpty());
    connect(prevAct, &QAction::triggered, this, &TableGridView::selectPreviousDifference);
    QAction* nextAct = menu.addAction(i18n::tr("下一处差异 (F8)"));
    nextAct->setEnabled(!differenceRows().isEmpty());
    connect(nextAct, &QAction::triggered, this, &TableGridView::selectNextDifference);

    menu.exec(view->viewport()->mapToGlobal(vpPos));
}
