#include "tablegridview.h"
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
            ? i18n::tr("← 差异列 %1").arg(names.first().left(12))
            : i18n::tr("← %1 个差异列").arg(leftCols.size()));
        prevDiffColButton_->setToolTip(i18n::tr("左侧视口外差异列：") + names.join(QStringLiteral("、")));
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
        nextDiffColButton_->setToolTip(i18n::tr("右侧视口外差异列：") + names.join(QStringLiteral("、")));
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
    if (!dataset_ || dataset_->rows.isEmpty()) return hasHeader ? 2 : 1;
    const int n = dataset_->rows.size();
    const int start = qBound(0, visualRow, n - 1);
    for (int r = start - 1; r >= 0; --r) {
        if (const auto* d = dataset_->rowAt(r)) {
            const quint64 sideRow = rightSide ? d->rowB : d->rowA;
            if (sideRow > 0) return sideRow + 1;
        }
    }
    for (int r = start + 1; r < n; ++r) {
        if (const auto* d = dataset_->rowAt(r)) {
            const quint64 sideRow = rightSide ? d->rowB : d->rowA;
            if (sideRow > 0) return sideRow;
        }
    }
    return hasHeader ? 2 : 1;
}

void TableGridView::updateActionButtons()
{
    const int row = currentRow();
    const int col = currentDataColumn();
    const tablecompare::TableDifference* diff = dataset_->rowAt(row);
    const bool hasRowA = diff && diff->rowA > 0;
    const bool hasRowB = diff && diff->rowB > 0;
    const bool hasAnyRow = hasRowA || hasRowB;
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
        QAction* editAct = menu.addAction(i18n::tr("编辑此单元格 (双击 / F2)"));
        editAct->setEnabled(dataset_->isSideCellEditable(*diff, dataCol, rightSide));
        connect(editAct, &QAction::triggered, this, [this, view, idx, rightSide, row, dataCol, diff]() {
            if (dataset_->isCellTruncated(*diff, dataCol, rightSide)) {
                emit fullCellEditRequested(rightSide, row, dataCol);
            } else {
                view->edit(idx);
            }
        });
        menu.addSeparator();

        const bool hasRowA = diff->rowA > 0;
        const bool hasRowB = diff->rowB > 0;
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

    menu.exec(view->viewport()->mapToGlobal(pos));
}
