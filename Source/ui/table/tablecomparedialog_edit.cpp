#include "tablecomparedialog.h"
#include "tablefixedwidth.h"
#include "tablegridview.h"
#include "tablehelpers.h"
#include "tableresultmodel.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "htmltableparser.h"
#include "jsonl_table_adapter.h"
#include "pairedresultview.h"
#include "sqlite_table_adapter.h"
#include "xlsx_table_adapter.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>

#include <algorithm>
#include <memory>

using tableui::columnLabel;
using tableui::rowText;
using tableui::text;

void TableCompareDialog::applyFilter(int filter)
{
    table_->setSortingEnabled(false);
    pairedResults_->rightView()->setSortingEnabled(false);
    model_->setFilter(filter);
    table_->setSortingEnabled(true);
    pairedResults_->rightView()->setSortingEnabled(true);
    gridView_->setFilter(filter);
    pairedResults_->refreshNavigation();
    pairedResults_->selectFirstDifference();
    if (gridMode_) {
        gridView_->selectFirstDifference();
    }
    tableui::syncNavigationBar(gridView_, pairedResults_, gridMode_,
                               lastResult_.progress.differencesFound, lastResult_.ok);
    updateFilterCount();
    updateCellDetail();
}

void TableCompareDialog::setSearchFilter(const QString& keyword)
{
    if (searchEdit_) {
        searchEdit_->setText(keyword);
    } else {
        applySearchFilter(keyword);
    }
}

void TableCompareDialog::applySearchFilter(const QString& keyword)
{
    table_->setSortingEnabled(false);
    pairedResults_->rightView()->setSortingEnabled(false);
    model_->setSearchText(keyword);
    table_->setSortingEnabled(true);
    pairedResults_->rightView()->setSortingEnabled(true);
    gridView_->setSearchText(keyword);
    pairedResults_->refreshNavigation();
    pairedResults_->selectFirstDifference();
    if (gridMode_) {
        gridView_->selectFirstDifference();
    }
    tableui::syncNavigationBar(gridView_, pairedResults_, gridMode_,
                               lastResult_.progress.differencesFound, lastResult_.ok);
    updateFilterCount();
    updateCellDetail();
}

void TableCompareDialog::updateFilterCount()
{
    if (!filterCountLabel_) return;
    const int shown = gridMode_ ? gridView_->rowCount() : model_->rowCount();
    const int total = gridMode_ ? gridView_->totalRowsForMode() : model_->totalRowsForMode();
    filterCountLabel_->setText(text("显示 %1 / %2 行").arg(shown).arg(total));
}

void TableCompareDialog::resetColumnLayout()
{
    if (gridView_) {
        gridView_->resetColumnLayout();
    }
    const auto resetHeaderOrder = [](QHeaderView* header) {
        for (int logical = 0; logical < header->count(); ++logical) {
            const int visual = header->visualIndex(logical);
            if (visual != logical) {
                header->moveSection(visual, logical);
            }
        }
    };
    resetHeaderOrder(pairedResults_->leftView()->horizontalHeader());
    resetHeaderOrder(pairedResults_->rightView()->horizontalHeader());
    pairedResults_->setVisibleColumns({0, 1, 3, 5, 6, 7, 9}, {2, 4, 6, 8, 10});
    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->setColumnWidth(0, 64);
        for (int col = 1; col <= 6; ++col) view->setColumnWidth(col, 112);
        view->setColumnWidth(7, 120);
        view->setColumnWidth(8, 120);
        view->setColumnWidth(9, 72);
        view->setColumnWidth(10, 72);
    }
}

bool TableCompareDialog::ignoreDataColumn(int columnIndex, bool triggerRecompare)
{
    if (busy() || columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> keys;
    QString err;
    if (!parseKeyColumns(&keys, &err)) {
        statusLabel_->setText(err);
        return false;
    }
    if (keyColumnSpin_->value() > 0) keys.prepend(keyColumnSpin_->value() - 1);
    if (keys.contains(columnIndex)) {
        statusLabel_->setText(text("关键列不能同时设为忽略列。"));
        return false;
    }
    QSet<int> ignored;
    if (!parseIgnoredColumns(keys, &ignored, &err)) {
        statusLabel_->setText(err);
        return false;
    }
    if (!ignored.contains(columnIndex)) {
        ignored.insert(columnIndex);
        QList<int> sorted(ignored.begin(), ignored.end());
        std::sort(sorted.begin(), sorted.end());
        QStringList parts;
        for (int c : sorted) parts.append(QString::number(c + 1));
        ignoredColumnsEdit_->setText(parts.join(QLatin1Char(',')));
    }
    if (triggerRecompare && canRecompare()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

const tablecompare::TableDifference* TableCompareDialog::activeDifferenceAtCurrentRow() const
{
    if (gridMode_ && gridView_) {
        const int r = gridView_->currentRow();
        return gridView_->differenceAtRow(r >= 0 ? r : 0);
    }
    const QModelIndex cur = table_->currentIndex();
    return model_->differenceAtRow(cur.isValid() ? cur.row() : 0);
}

int TableCompareDialog::findSummaryRowForDifference(quint64 rowA, quint64 rowB) const
{
    for (int r = 0; r < model_->rowCount(); ++r) {
        const auto* d = model_->differenceAtRow(r);
        if (d && d->rowA == rowA && d->rowB == rowB) return r;
    }
    return -1;
}

int TableCompareDialog::findGridRowForDifference(quint64 rowA, quint64 rowB) const
{
    if (!gridView_) return -1;
    for (int r = 0; r < gridView_->rowCount(); ++r) {
        const auto* d = gridView_->differenceAtRow(r);
        if (d && d->rowA == rowA && d->rowB == rowB) return r;
    }
    return -1;
}

void TableCompareDialog::updateCellDetail()
{
    if (!detailPane_ || !detailTree_ || !detailTitleLabel_) return;
    const int activeRows = gridMode_ && gridView_ ? gridView_->rowCount() : model_->rowCount();
    const bool showPanel = detailButton_ && detailButton_->isChecked() && activeRows > 0;
    detailPane_->setVisible(showPanel);
    if (activeRows <= 0) {
        detailTree_->clear();
        return;
    }
    const tablecompare::TableDifference* diff = activeDifferenceAtCurrentRow();
    detailTree_->clear();
    if (!diff) {
        detailTitleLabel_->setText(text("单元格详情：未选中行"));
        return;
    }
    const QString keyInfo = diff->key.isEmpty() ? text("-") : diff->key;
    detailTitleLabel_->setText(
        text("单元格详情 · %1 · 左侧行 %2 / 右侧行 %3 · 键 %4")
            .arg(tablecompare::differenceKindName(diff->kind))
            .arg(rowText(diff->rowA))
            .arg(rowText(diff->rowB))
            .arg(keyInfo));

    const QStringList& headers = model_->headers();
    const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor diffTint = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor leftTint = diffTint;
    const QColor rightTint = diffTint;

    const QVector<int>& cols = !diff->changedColumns.isEmpty()
        ? diff->changedColumns
        : diff->fieldPreviewColumns;
    if (cols.isEmpty()) {
        auto* item = new QTreeWidgetItem(detailTree_);
        item->setText(0, text("整行"));
        item->setText(1, diff->previewA.isEmpty() ? text("<无>") : diff->previewA);
        item->setText(2, diff->previewB.isEmpty() ? text("<无>") : diff->previewB);
        item->setText(3, tablecompare::differenceKindName(diff->kind));
        item->setData(0, Qt::UserRole, -1);
    } else {
        for (int col : cols) {
            const int pos = diff->fieldPreviewColumns.indexOf(col);
            const bool hasA = diff->rowA > 0 && col < diff->fieldCountA;
            const bool hasB = diff->rowB > 0 && col < diff->fieldCountB;
            const QString valA = !hasA ? text("<缺失>")
                : (pos >= 0 && pos < diff->fieldPreviewsA.size()
                    ? diff->fieldPreviewsA.at(pos) : QString(QChar(0x2026)));
            const QString valB = !hasB ? text("<缺失>")
                : (pos >= 0 && pos < diff->fieldPreviewsB.size()
                    ? diff->fieldPreviewsB.at(pos) : QString(QChar(0x2026)));
            QString note;
            if (!hasA && hasB) note = text("仅右侧存在");
            else if (hasA && !hasB) note = text("仅左侧存在");
            else if (valA == valB) note = text("相同");
            else {
                bool okA = false;
                bool okB = false;
                const double numA = valA.trimmed().toDouble(&okA);
                const double numB = valB.trimmed().toDouble(&okB);
                if (okA && okB) {
                    const double delta = numB - numA;
                    note = text("数值差 %1%2")
                        .arg(delta >= 0.0 ? QStringLiteral("+") : QString())
                        .arg(QString::number(delta, 'g', 10));
                } else {
                    note = text("内容不同");
                }
            }
            auto* item = new QTreeWidgetItem(detailTree_);
            item->setText(0, columnLabel(col, headers));
            item->setText(1, valA);
            item->setText(2, valB);
            item->setText(3, note);
            item->setData(0, Qt::UserRole, col);
            if (diff->changedColumns.contains(col)) {
                item->setBackground(1, leftTint);
                item->setBackground(2, rightTint);
            }
        }
    }
    if (contentSplitter_ && contentSplitter_->sizes().value(1) == 0) {
        const int totalH = qMax(240, contentSplitter_->height());
        const int detailH = qBound(88, totalH / 4, 140);
        contentSplitter_->setSizes({totalH - detailH, detailH});
    }
}

void TableCompareDialog::showDetailContextMenu(const QPoint& pos)
{
    QTreeWidgetItem* item = detailTree_ ? detailTree_->itemAt(pos) : nullptr;
    if (!item) return;
    const int colIndex = item->data(0, Qt::UserRole).toInt();
    QMenu menu(this);
    QAction* copyLeft = menu.addAction(text("复制左侧值"));
    QAction* copyRight = menu.addAction(text("复制右侧值"));
    QAction* copyRow = menu.addAction(text("复制该列对比"));
    QAction* editLeft = nullptr;
    QAction* editRight = nullptr;
    QAction* syncLtoR = nullptr;
    QAction* syncRtoL = nullptr;
    QAction* ignoreCol = nullptr;
    if (colIndex >= 0) {
        menu.addSeparator();
        editLeft = menu.addAction(text("编辑左侧单元格..."));
        editRight = menu.addAction(text("编辑右侧单元格..."));
        syncLtoR = menu.addAction(text("用左侧值覆写右侧单元格"));
        syncRtoL = menu.addAction(text("用右侧值覆写左侧单元格"));
        editLeft->setEnabled(!busy() && isSideEditable(false));
        editRight->setEnabled(!busy() && isSideEditable(true));
        syncLtoR->setEnabled(!busy() && isSideEditable(true));
        syncRtoL->setEnabled(!busy() && isSideEditable(false));
        menu.addSeparator();
        ignoreCol = menu.addAction(text("忽略此列 (%1) 并重比").arg(item->text(0)));
        ignoreCol->setEnabled(!busy());
    }
    QAction* picked = menu.exec(detailTree_->viewport()->mapToGlobal(pos));
    if (!picked) return;
    if (picked == copyLeft) QApplication::clipboard()->setText(item->text(1));
    else if (picked == copyRight) QApplication::clipboard()->setText(item->text(2));
    else if (picked == copyRow) {
        QApplication::clipboard()->setText(
            text("%1\t%2\t%3\t%4").arg(item->text(0), item->text(1), item->text(2), item->text(3)));
    } else if (picked == editLeft) editDetailCell(item, false);
    else if (picked == editRight) editDetailCell(item, true);
    else if (picked == syncLtoR) copyDetailCell(item, true);
    else if (picked == syncRtoL) copyDetailCell(item, false);
    else if (picked == ignoreCol) ignoreDataColumn(colIndex, true);
}

int TableCompareDialog::physicalColumnForSide(int logicalCol, bool rightSide) const
{
    if (logicalCol < 0) return -1;
    if (!rightSide || lastResult_.rightColumnOrder.isEmpty()) {
        return logicalCol;
    }
    return logicalCol < lastResult_.rightColumnOrder.size()
        ? lastResult_.rightColumnOrder.at(logicalCol)
        : -1;
}

bool TableCompareDialog::isSideEditable(bool rightSide) const
{
    if (lastOptions_.delimiter == '\0' || !lastOptions_.fixedColumnWidths.isEmpty()) {
        return false;
    }
    const QString path = rightSide ? lastRightPath_ : lastLeftPath_;
    return !path.isEmpty()
        && !htmltable::isHtmlPath(path)
        && !jsonlcompare::isJsonlPath(path)
        && (!xlsxcompare::isSpreadsheetPath(path) || xlsxcompare::isXlsxPath(path));
}

QString TableCompareDialog::effectiveSheetForSide(bool rightSide) const
{
    const QString side = rightSide ? lastOptions_.rightSheetName : lastOptions_.leftSheetName;
    return !side.isEmpty() ? side : lastOptions_.xlsxSheetName;
}

bool TableCompareDialog::readFullCellForSide(const tablecompare::TableDifference& diff,
                                             int logicalCol,
                                             bool rightSide,
                                             QString* valueOut,
                                             QString* error) const
{
    const quint64 targetRow = rightSide ? diff.rowB : diff.rowA;
    const QString targetPath = rightSide ? lastRightPath_ : lastLeftPath_;
    const int physCol = physicalColumnForSide(logicalCol, rightSide);
    if (targetRow == 0 || targetPath.isEmpty() || physCol < 0) {
        if (error) *error = text("当前行或映射列在该侧不存在对应物理单元格。");
        return false;
    }
    if (xlsxcompare::isSpreadsheetPath(targetPath)) {
        const int originRow = rightSide ? lastRightOriginRow_ : lastLeftOriginRow_;
        const int originCol = rightSide ? lastRightOriginCol_ : lastLeftOriginCol_;
        xlsxcompare::ReadOptions opts;
        opts.mergeMode = lastOptions_.mergeMode == 1
            ? xlsxcompare::MergeMode::TopLeft : xlsxcompare::MergeMode::ExpandFill;
        opts.formulaMode = lastOptions_.formulaMode == 1
            ? xlsxcompare::FormulaMode::FormulaText : xlsxcompare::FormulaMode::CachedValue;
        return xlsxcompare::readCellFromXlsx(
            targetPath, effectiveSheetForSide(rightSide),
            originRow + static_cast<int>(targetRow) - 1, originCol + physCol,
            valueOut, error, opts);
    }
    const char delim = rightSide
        ? (lastOptions_.delimiterB ? lastOptions_.delimiterB : lastOptions_.delimiter)
        : lastOptions_.delimiter;
    return tablecompare::readCsvCell(targetPath, delim, targetRow, physCol, valueOut, error);
}

void TableCompareDialog::editDetailCell(QTreeWidgetItem* item, bool rightSide)
{
    if (!item || busy()) return;
    const int colIndex = item->data(0, Qt::UserRole).toInt();
    if (colIndex < 0) return;
    const tablecompare::TableDifference* diff = activeDifferenceAtCurrentRow();
    if (!diff) return;

    QString oldVal;
    QString err;
    if (!readFullCellForSide(*diff, colIndex, rightSide, &oldVal, &err)) {
        QMessageBox::warning(this, text("无法编辑单元格"), err);
        return;
    }
    bool ok = false;
    const QString newVal = QInputDialog::getText(
        this,
        rightSide ? text("编辑右侧单元格") : text("编辑左侧单元格"),
        text("列：%1").arg(item->text(0)),
        QLineEdit::Normal,
        oldVal,
        &ok);
    if (!ok || newVal == oldVal) return;
    writeDetailCell(item, rightSide, newVal);
}

void TableCompareDialog::copyDetailCell(QTreeWidgetItem* item, bool leftToRight)
{
    if (!item || busy()) return;
    const int colIndex = item->data(0, Qt::UserRole).toInt();
    if (colIndex < 0) return;
    const tablecompare::TableDifference* diff = activeDifferenceAtCurrentRow();
    if (!diff) return;
    const int gRow = findGridRowForDifference(diff->rowA, diff->rowB);
    if (gRow >= 0) {
        copyGridCell(gRow, colIndex, leftToRight);
    }
}

void TableCompareDialog::writeDetailCell(QTreeWidgetItem* item, bool rightSide, const QString& newValue)
{
    if (!item || busy()) return;
    const int colIndex = item->data(0, Qt::UserRole).toInt();
    if (colIndex < 0) return;
    const tablecompare::TableDifference* diff = activeDifferenceAtCurrentRow();
    if (!diff) return;
    const quint64 targetRow = rightSide ? diff->rowB : diff->rowA;
    writeSideCells(rightSide, targetRow, {{colIndex, newValue}},
                   text("已写回第 %1 行第 %2 列").arg(targetRow).arg(colIndex + 1));
}

void TableCompareDialog::editGridCell(bool rightSide, int visualRow, int dataCol, const QString& newValue)
{
    if (busy() || !gridView_) return;
    const tablecompare::TableDifference* diff = gridView_->differenceAtRow(visualRow);
    if (!diff || dataCol < 0) return;
    const quint64 targetRow = rightSide ? diff->rowB : diff->rowA;
    writeSideCells(rightSide, targetRow, {{dataCol, newValue}},
                   text("已写回第 %1 行第 %2 列").arg(targetRow).arg(dataCol + 1));
}

void TableCompareDialog::handleGridFullEdit(bool rightSide, int visualRow, int dataCol)
{
    if (busy() || !gridView_) return;
    const tablecompare::TableDifference* diff = gridView_->differenceAtRow(visualRow);
    if (!diff || dataCol < 0) return;
    QString oldVal;
    QString err;
    if (!readFullCellForSide(*diff, dataCol, rightSide, &oldVal, &err)) {
        gridView_->showWriteError(err);
        statusLabel_->setText(err);
        return;
    }
    bool ok = false;
    const QString newVal = QInputDialog::getText(
        this,
        rightSide ? text("编辑右侧完整单元格") : text("编辑左侧完整单元格"),
        text("列：%1").arg(gridView_->headerFor(dataCol, rightSide)),
        QLineEdit::Normal,
        oldVal,
        &ok);
    if (!ok || newVal == oldVal) return;
    editGridCell(rightSide, visualRow, dataCol, newVal);
}

void TableCompareDialog::copyGridCell(int visualRow, int dataCol, bool leftToRight)
{
    if (busy() || !gridView_ || dataCol < 0) return;
    const tablecompare::TableDifference* diff = gridView_->differenceAtRow(visualRow);
    if (!diff) return;
    const bool srcRight = !leftToRight;
    const bool dstRight = leftToRight;
    const quint64 srcRow = srcRight ? diff->rowB : diff->rowA;
    const quint64 dstRow = dstRight ? diff->rowB : diff->rowA;
    const int srcPhysCol = physicalColumnForSide(dataCol, srcRight);
    const int dstPhysCol = physicalColumnForSide(dataCol, dstRight);
    const QString srcPath = srcRight ? lastRightPath_ : lastLeftPath_;
    const QString dstPath = dstRight ? lastRightPath_ : lastLeftPath_;
    const bool fixedWidthReadOnly = (lastOptions_.delimiter == '\0' || !lastOptions_.fixedColumnWidths.isEmpty());
    if (srcRow == 0 || dstRow == 0 || srcPhysCol < 0 || dstPhysCol < 0
        || srcPath.isEmpty() || dstPath.isEmpty() || fixedWidthReadOnly
        || jsonlcompare::isJsonlPath(srcPath) || !isSideEditable(dstRight)) {
        const QString msg = fixedWidthReadOnly
            ? text("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
            : (!isSideEditable(dstRight)
                   ? text("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。")
                   : (jsonlcompare::isJsonlPath(srcPath)
                          ? text("暂不支持直接从 JSONL 源单元格跨侧写回。")
                          : text("当前单元格无法跨侧复制（目标侧不存在对应行/列）。")));
        gridView_->showWriteError(msg);
        statusLabel_->setText(msg);
        return;
    }

    const QString srcSheet = effectiveSheetForSide(srcRight);
    const QString dstSheet = effectiveSheetForSide(dstRight);
    const int srcOriginRow = srcRight ? lastRightOriginRow_ : lastLeftOriginRow_;
    const int srcOriginCol = srcRight ? lastRightOriginCol_ : lastLeftOriginCol_;
    const int dstOriginRow = dstRight ? lastRightOriginRow_ : lastLeftOriginRow_;
    const int dstOriginCol = dstRight ? lastRightOriginCol_ : lastLeftOriginCol_;
    const char srcDelim = srcRight
        ? (lastOptions_.delimiterB ? lastOptions_.delimiterB : lastOptions_.delimiter)
        : lastOptions_.delimiter;
    const char dstDelim = dstRight
        ? (lastOptions_.delimiterB ? lastOptions_.delimiterB : lastOptions_.delimiter)
        : lastOptions_.delimiter;
    xlsxcompare::ReadOptions readOpts;
    readOpts.mergeMode = lastOptions_.mergeMode == 1
        ? xlsxcompare::MergeMode::TopLeft : xlsxcompare::MergeMode::ExpandFill;
    readOpts.formulaMode = lastOptions_.formulaMode == 1
        ? xlsxcompare::FormulaMode::FormulaText : xlsxcompare::FormulaMode::CachedValue;
    const atomicwriter::FileSnapshot expectedSnap = dstRight ? lastRightSnapshot_ : lastLeftSnapshot_;
    auto updatedSnap = std::make_shared<atomicwriter::FileSnapshot>();

    gridView_->clearWriteError();
    statusLabel_->setText(text("正在后台复制单元格至第 %1 行第 %2 列...").arg(dstRow).arg(dstPhysCol + 1));
    progressBar_->setRange(0, 0);
    taskHost_->start(
        [srcPath, dstPath, srcSheet, dstSheet, srcRow, dstRow, srcPhysCol, dstPhysCol,
         srcOriginRow, srcOriginCol, dstOriginRow, dstOriginCol, srcDelim, dstDelim,
         readOpts, expectedSnap, updatedSnap](
            const std::atomic_bool&,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            QString val;
            QString err;
            bool readOk = false;
            if (xlsxcompare::isSpreadsheetPath(srcPath)) {
                readOk = xlsxcompare::readCellFromXlsx(
                    srcPath, srcSheet, srcOriginRow + static_cast<int>(srcRow) - 1,
                    srcOriginCol + srcPhysCol, &val, &err, readOpts);
            } else {
                readOk = tablecompare::readCsvCell(srcPath, srcDelim, srcRow, srcPhysCol, &val, &err);
            }
            if (!readOk) {
                out.ok = false;
                out.error = err;
                return out;
            }
            const atomicwriter::FileSnapshot* snapPtr = expectedSnap.valid ? &expectedSnap : nullptr;
            if (xlsxcompare::isXlsxPath(dstPath)) {
                out.ok = xlsxcompare::writeCellToXlsx(
                    dstPath, dstSheet, dstOriginRow + static_cast<int>(dstRow) - 1,
                    dstOriginCol + dstPhysCol, val, snapPtr, updatedSnap.get(), &err);
            } else {
                out.ok = tablecompare::updateCsvCellAtomically(
                    dstPath, dstDelim, dstRow, dstPhysCol, val, &err, snapPtr, updatedSnap.get());
            }
            out.error = err;
            return out;
        },
        [this, dstRight, dstRow, dstPhysCol, updatedSnap](const comparetask::AsyncTaskOutcome& out) {
            setRunning(false);
            progressBar_->setRange(0, 1000);
            if (!out.ok) {
                gridView_->showWriteError(out.error);
                statusLabel_->setText(text("写回表格失败：") + out.error);
                return;
            }
            if (updatedSnap->valid) {
                if (dstRight) lastRightSnapshot_ = *updatedSnap;
                else lastLeftSnapshot_ = *updatedSnap;
            }
            statusLabel_->setText(text("已复制单元格到第 %1 行第 %2 列，正在重新比较...")
                                      .arg(dstRow).arg(dstPhysCol + 1));
            startCompare();
        });
    setRunning(true);
}

void TableCompareDialog::copyGridRow(int visualRow, bool leftToRight)
{
    if (busy() || !gridView_) return;
    const tablecompare::TableDifference* diff = gridView_->differenceAtRow(visualRow);
    if (!diff) return;
    const bool srcRight = !leftToRight;
    const bool dstRight = leftToRight;
    const quint64 srcRow = srcRight ? diff->rowB : diff->rowA;
    const quint64 dstRow = dstRight ? diff->rowB : diff->rowA;
    const QString srcPath = srcRight ? lastRightPath_ : lastLeftPath_;
    const QString dstPath = dstRight ? lastRightPath_ : lastLeftPath_;
    const bool fixedWidthReadOnly = (lastOptions_.delimiter == '\0' || !lastOptions_.fixedColumnWidths.isEmpty());
    if (srcRow == 0 || dstRow == 0 || srcPath.isEmpty() || dstPath.isEmpty() || fixedWidthReadOnly
        || jsonlcompare::isJsonlPath(srcPath) || !isSideEditable(dstRight)) {
        const QString msg = fixedWidthReadOnly
            ? text("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
            : (!isSideEditable(dstRight)
                   ? text("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。")
                   : (jsonlcompare::isJsonlPath(srcPath)
                          ? text("暂不支持直接从 JSONL 源单元格跨侧写回。")
                          : text("当前行无法跨侧整行复制（目标侧不存在对应行）。")));
        gridView_->showWriteError(msg);
        statusLabel_->setText(msg);
        return;
    }

    const int colCount = gridView_->dataColumnCount();
    QVector<QPair<int, int>> colPairs;
    colPairs.reserve(colCount);
    for (int c = 0; c < colCount; ++c) {
        const int srcPhys = physicalColumnForSide(c, srcRight);
        const int dstPhys = physicalColumnForSide(c, dstRight);
        if (srcPhys >= 0 && dstPhys >= 0) {
            colPairs.append({srcPhys, dstPhys});
        }
    }
    if (colPairs.isEmpty()) return;

    const QString srcSheet = effectiveSheetForSide(srcRight);
    const QString dstSheet = effectiveSheetForSide(dstRight);
    const int srcOriginRow = srcRight ? lastRightOriginRow_ : lastLeftOriginRow_;
    const int dstOriginRow = dstRight ? lastRightOriginRow_ : lastLeftOriginRow_;
    const int dstOriginCol = dstRight ? lastRightOriginCol_ : lastLeftOriginCol_;
    const char srcDelim = srcRight
        ? (lastOptions_.delimiterB ? lastOptions_.delimiterB : lastOptions_.delimiter)
        : lastOptions_.delimiter;
    const char dstDelim = dstRight
        ? (lastOptions_.delimiterB ? lastOptions_.delimiterB : lastOptions_.delimiter)
        : lastOptions_.delimiter;
    xlsxcompare::ReadOptions readOpts;
    readOpts.mergeMode = lastOptions_.mergeMode == 1
        ? xlsxcompare::MergeMode::TopLeft : xlsxcompare::MergeMode::ExpandFill;
    readOpts.formulaMode = lastOptions_.formulaMode == 1
        ? xlsxcompare::FormulaMode::FormulaText : xlsxcompare::FormulaMode::CachedValue;
    const atomicwriter::FileSnapshot expectedSnap = dstRight ? lastRightSnapshot_ : lastLeftSnapshot_;
    auto updatedSnap = std::make_shared<atomicwriter::FileSnapshot>();

    gridView_->clearWriteError();
    statusLabel_->setText(text("正在后台整行写回第 %1 行...").arg(dstRow));
    progressBar_->setRange(0, 0);
    taskHost_->start(
        [srcPath, dstPath, srcSheet, dstSheet, srcRow, dstRow, colPairs,
         srcOriginRow, dstOriginRow, dstOriginCol, srcDelim, dstDelim,
         readOpts, expectedSnap, updatedSnap](
            const std::atomic_bool&,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            QStringList srcFields;
            QString err;
            bool readOk = false;
            if (xlsxcompare::isSpreadsheetPath(srcPath)) {
                readOk = xlsxcompare::readRowFromXlsx(
                    srcPath, srcSheet, srcOriginRow + static_cast<int>(srcRow) - 1,
                    0, &srcFields, &err, readOpts);
            } else {
                readOk = tablecompare::readCsvRow(srcPath, srcDelim, srcRow, &srcFields, &err);
            }
            if (!readOk) {
                out.ok = false;
                out.error = err;
                return out;
            }
            QVector<QPair<int, QString>> updates;
            updates.reserve(colPairs.size());
            const bool dstXlsx = xlsxcompare::isXlsxPath(dstPath);
            for (const auto& pair : colPairs) {
                const QString val = pair.first < srcFields.size() ? srcFields.at(pair.first) : QString();
                updates.append({dstXlsx ? (dstOriginCol + pair.second) : pair.second, val});
            }
            const atomicwriter::FileSnapshot* snapPtr = expectedSnap.valid ? &expectedSnap : nullptr;
            if (dstXlsx) {
                out.ok = xlsxcompare::writeCellsToXlsx(
                    dstPath, dstSheet, dstOriginRow + static_cast<int>(dstRow) - 1,
                    updates, snapPtr, updatedSnap.get(), &err);
            } else {
                out.ok = tablecompare::updateCsvCellsAtomically(
                    dstPath, dstDelim, dstRow, updates, &err, snapPtr, updatedSnap.get());
            }
            out.error = err;
            return out;
        },
        [this, dstRight, dstRow, updatedSnap](const comparetask::AsyncTaskOutcome& out) {
            setRunning(false);
            progressBar_->setRange(0, 1000);
            if (!out.ok) {
                gridView_->showWriteError(out.error);
                statusLabel_->setText(text("写回整行失败：") + out.error);
                return;
            }
            if (updatedSnap->valid) {
                if (dstRight) lastRightSnapshot_ = *updatedSnap;
                else lastLeftSnapshot_ = *updatedSnap;
            }
            statusLabel_->setText(text("已整行写回第 %1 行，正在重新比较...").arg(dstRow));
            startCompare();
        });
    setRunning(true);
}

void TableCompareDialog::writeSideCells(bool rightSide,
                                        quint64 targetRow1Based,
                                        const QVector<QPair<int, QString>>& logicalColValues,
                                        const QString& actionDesc)
{
    if (busy() || targetRow1Based == 0 || logicalColValues.isEmpty()) return;
    const QString targetPath = rightSide ? lastRightPath_ : lastLeftPath_;
    const bool fixedWidthReadOnly = (lastOptions_.delimiter == '\0' || !lastOptions_.fixedColumnWidths.isEmpty());
    if (targetPath.isEmpty() || fixedWidthReadOnly || !isSideEditable(rightSide)) {
        const QString msg = fixedWidthReadOnly
            ? text("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
            : text("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。");
        if (gridView_) gridView_->showWriteError(msg);
        statusLabel_->setText(msg);
        return;
    }
    const bool isXlsx = xlsxcompare::isXlsxPath(targetPath);
    const int originRow = rightSide ? lastRightOriginRow_ : lastLeftOriginRow_;
    const int originCol = rightSide ? lastRightOriginCol_ : lastLeftOriginCol_;
    QVector<QPair<int, QString>> physUpdates;
    physUpdates.reserve(logicalColValues.size());
    for (const auto& entry : logicalColValues) {
        const int phys = physicalColumnForSide(entry.first, rightSide);
        if (phys < 0) continue;
        physUpdates.append({isXlsx ? (originCol + phys) : phys, entry.second});
    }
    if (physUpdates.isEmpty()) {
        const QString msg = text("当前行或映射列在该侧不存在对应物理记录。");
        if (gridView_) gridView_->showWriteError(msg);
        statusLabel_->setText(msg);
        return;
    }

    const QString sheetName = effectiveSheetForSide(rightSide);
    const char delim = rightSide
        ? (lastOptions_.delimiterB ? lastOptions_.delimiterB : lastOptions_.delimiter)
        : lastOptions_.delimiter;
    const atomicwriter::FileSnapshot expectedSnap = rightSide ? lastRightSnapshot_ : lastLeftSnapshot_;
    auto updatedSnap = std::make_shared<atomicwriter::FileSnapshot>();

    if (gridView_) gridView_->clearWriteError();
    statusLabel_->setText(text("正在后台写回第 %1 行...").arg(targetRow1Based));
    progressBar_->setRange(0, 0);
    taskHost_->start(
        [targetPath, isXlsx, sheetName, originRow, targetRow1Based, delim,
         physUpdates, expectedSnap, updatedSnap](
            const std::atomic_bool&,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            QString err;
            const atomicwriter::FileSnapshot* snapPtr = expectedSnap.valid ? &expectedSnap : nullptr;
            if (isXlsx) {
                out.ok = xlsxcompare::writeCellsToXlsx(
                    targetPath, sheetName, originRow + static_cast<int>(targetRow1Based) - 1,
                    physUpdates, snapPtr, updatedSnap.get(), &err);
            } else {
                out.ok = tablecompare::updateCsvCellsAtomically(
                    targetPath, delim, targetRow1Based, physUpdates, &err, snapPtr, updatedSnap.get());
            }
            out.error = err;
            return out;
        },
        [this, rightSide, actionDesc, updatedSnap](const comparetask::AsyncTaskOutcome& out) {
            setRunning(false);
            progressBar_->setRange(0, 1000);
            if (!out.ok) {
                if (gridView_) gridView_->showWriteError(out.error);
                statusLabel_->setText(text("写回表格失败：") + out.error);
                return;
            }
            if (updatedSnap->valid) {
                if (rightSide) lastRightSnapshot_ = *updatedSnap;
                else lastLeftSnapshot_ = *updatedSnap;
            }
            statusLabel_->setText(actionDesc + text("，正在重新比较..."));
            startCompare();
        });
    setRunning(true);
}

void TableCompareDialog::populateTable()
{
    table_->setSortingEnabled(false);
    pairedResults_->rightView()->setSortingEnabled(false);
    const auto differences = lastResult_.differences;
    const auto equalRows = lastResult_.equalRows;
    model_->replaceResults(differences, equalRows, lastResult_.headerA);
    table_->setSortingEnabled(true);
    pairedResults_->rightView()->setSortingEnabled(true);
    gridView_->setResults(differences, equalRows,
                          lastResult_.headerA, lastResult_.headerB,
                          lastResult_.rightColumnOrder, lastOptions_.ignoredColumns,
                          isSideEditable(false), isSideEditable(true));
    gridView_->setHighlightNullToken(
        sqlitecompare::isSqlitePath(lastLeftPath_) || sqlitecompare::isSqlitePath(lastRightPath_));
    gridView_->setEditHint(tableui::editHintText(
        lastLeftPath_, lastRightPath_, isSideEditable(false), isSideEditable(true),
        !lastOptions_.fixedColumnWidths.isEmpty()));
    pairedResults_->refreshNavigation();
    updateFilterCount();
    updateCellDetail();
}

void TableCompareDialog::autoDetectFixedWidths()
{
    const QString path = !leftEdit_->text().trimmed().isEmpty()
        ? leftEdit_->text().trimmed()
        : rightEdit_->text().trimmed();
    if (path.isEmpty()) {
        statusLabel_->setText(text("请先选择左侧或右侧文本报表文件，再自动探测固定列宽。"));
        return;
    }
    const QVector<int> widths = tablecompare::detectFixedWidthColumns(path);
    if (widths.isEmpty()) {
        statusLabel_->setText(text("未能自动识别固定列宽，请手工填写逗号分隔列宽。"));
        return;
    }
    if (fixedWidthsEdit_) {
        fixedWidthsEdit_->setText(tablecompare::formatFixedWidthsSpec(widths));
    }
    statusLabel_->setText(text("已自动探测 %1 列固定宽度。").arg(widths.size()));
    notifyInputsChanged();
}

bool TableCompareDialog::pasteTableText(bool rightSide, const QString& rawText, bool autoStart)
{
    if (busy() || rawText.trimmed().isEmpty()) {
        return false;
    }
    if (!clipboardTempDir_) {
        clipboardTempDir_ = std::make_unique<QTemporaryDir>();
    }
    if (!clipboardTempDir_->isValid()) {
        statusLabel_->setText(text("无法创建临时目录存放剪贴板表格数据。"));
        return false;
    }
    const bool hasTab = rawText.contains(QLatin1Char('\t'));
    const QString fileName = QStringLiteral("clipboard_%1.%2")
        .arg(rightSide ? QStringLiteral("right") : QStringLiteral("left"))
        .arg(hasTab ? QStringLiteral("tsv") : QStringLiteral("csv"));
    const QString filePath = clipboardTempDir_->filePath(fileName);
    QString writeErr;
    if (!atomicwriter::writeBytes(filePath, rawText.toUtf8(), &writeErr)) {
        statusLabel_->setText(text("写入剪贴板表格失败：") + writeErr);
        return false;
    }

    const int delimVal = hasTab ? static_cast<int>('\t')
                                : static_cast<int>(tablecompare::detectDelimiter(filePath, ','));
    const int idx = delimiterCombo_->findData(delimVal);
    if (idx >= 0) {
        delimiterCombo_->blockSignals(true);
        delimiterCombo_->setCurrentIndex(idx);
        delimiterCombo_->blockSignals(false);
        if (fixedWidthsEdit_) fixedWidthsEdit_->setVisible(false);
        if (autoDetectWidthsBtn_) autoDetectWidthsBtn_->setVisible(false);
    }

    setInputPath(rightSide, filePath);
    statusLabel_->setText(rightSide ? text("已从剪贴板载入右侧表格。")
                                    : text("已从剪贴板载入左侧表格。"));
    if (autoStart && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

bool TableCompareDialog::pasteTableFromClipboard(bool rightSide, bool autoStart)
{
    QClipboard* cb = QApplication::clipboard();
    if (!cb) {
        return false;
    }
    const QString content = cb->text();
    if (content.trimmed().isEmpty()) {
        statusLabel_->setText(text("剪贴板中没有可比较的表格文本。"));
        return false;
    }
    return pasteTableText(rightSide, content, autoStart);
}
