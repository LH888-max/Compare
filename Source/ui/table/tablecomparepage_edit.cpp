#include "tablecomparepage.h"

#include "asynctaskhost.h"
#include "i18n.h"
#include "tablefixedwidth.h"
#include "tablegridview.h"

#include <QApplication>
#include <QClipboard>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QTreeWidgetItem>

void TableComparePage::editDetailCell(QTreeWidgetItem* item, bool rightSide)
{
    if (!item || busy() || !ui_.gridView) return;
    const int col = item->data(0, Qt::UserRole).toInt();
    const auto* diff = activeDifferenceAtCurrentRow();
    if (col < 0 || !diff) return;
    QString oldVal, err;
    if (!editor_->readFullCellForSide(writeContext(), *diff, col, rightSide, &oldVal, &err)) {
        ui_.gridView->showWriteError(err);
        ui_.statusLabel->setText(err);
        return;
    }
    if (!gridMode_) setViewMode(true);
    const int gRow = findGridRowForDifference(diff->rowA, diff->rowB);
    if (gRow >= 0) {
        ui_.gridView->beginInCellEdit(rightSide, gRow, col, oldVal);
    }
}

void TableComparePage::copyDetailCell(QTreeWidgetItem* item, bool leftToRight)
{
    if (!item || busy()) return;
    const int col = item->data(0, Qt::UserRole).toInt();
    const auto* diff = activeDifferenceAtCurrentRow();
    if (col < 0 || !diff) return;
    const int gRow = findGridRowForDifference(diff->rowA, diff->rowB);
    if (gRow >= 0) copyGridCell(gRow, col, leftToRight);
}

void TableComparePage::clearCellEditHistory()
{
    undoStack_.clear();
    redoStack_.clear();
}

void TableComparePage::editGridCell(bool rightSide, int visualRow, int dataCol, const QString& newValue)
{
    if (busy() || !ui_.gridView || dataCol < 0) return;
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!diff) return;
    const quint64 targetRow = rightSide ? diff->rowB : diff->rowA;
    QString oldVal;
    const bool hasOld = editor_->readFullCellForSide(writeContext(), *diff, dataCol, rightSide, &oldVal, nullptr);
    if (hasOld && oldVal == newValue) return;
    const QString boundPath = rightSide ? lastRightPath_ : lastLeftPath_;
    const QString boundSheet = rightSide
        ? (!lastOptions_.rightSheetName.isEmpty() ? lastOptions_.rightSheetName : lastOptions_.xlsxSheetName)
        : (!lastOptions_.leftSheetName.isEmpty() ? lastOptions_.leftSheetName : lastOptions_.xlsxSheetName);
    const CellUndoEntry entry{rightSide, targetRow, dataCol, boundPath, boundSheet, oldVal, newValue};
    writeSideCells(rightSide, targetRow, {{dataCol, newValue}},
                   i18n::tr("已写回第 %1 行第 %2 列").arg(targetRow).arg(dataCol + 1),
                   [this, hasOld, entry]() {
                       if (!hasOld) return;
                       if (undoStack_.size() >= 100) undoStack_.removeFirst();
                       undoStack_.append(entry);
                       redoStack_.clear();
                   });
}

bool TableComparePage::undoLastCellEdit()
{
    if (busy() || undoStack_.isEmpty()) return false;
    const CellUndoEntry entry = undoStack_.last();
    const QString activePath = entry.rightSide ? lastRightPath_ : lastLeftPath_;
    const QString activeSheet = entry.rightSide
        ? (!lastOptions_.rightSheetName.isEmpty() ? lastOptions_.rightSheetName : lastOptions_.xlsxSheetName)
        : (!lastOptions_.leftSheetName.isEmpty() ? lastOptions_.leftSheetName : lastOptions_.xlsxSheetName);
    if (entry.filePath != activePath || entry.sheetName != activeSheet) {
        clearCellEditHistory();
        return false;
    }
    writeSideCells(entry.rightSide, entry.targetRow1Based, {{entry.logicalCol, entry.oldValue}},
                   i18n::tr("已撤销第 %1 行第 %2 列修改").arg(entry.targetRow1Based).arg(entry.logicalCol + 1),
                   [this, entry]() {
                       if (!undoStack_.isEmpty()) undoStack_.removeLast();
                       if (redoStack_.size() >= 100) redoStack_.removeFirst();
                       redoStack_.append(entry);
                   });
    return true;
}

bool TableComparePage::redoLastCellEdit()
{
    if (busy() || redoStack_.isEmpty()) return false;
    const CellUndoEntry entry = redoStack_.last();
    const QString activePath = entry.rightSide ? lastRightPath_ : lastLeftPath_;
    const QString activeSheet = entry.rightSide
        ? (!lastOptions_.rightSheetName.isEmpty() ? lastOptions_.rightSheetName : lastOptions_.xlsxSheetName)
        : (!lastOptions_.leftSheetName.isEmpty() ? lastOptions_.leftSheetName : lastOptions_.xlsxSheetName);
    if (entry.filePath != activePath || entry.sheetName != activeSheet) {
        clearCellEditHistory();
        return false;
    }
    writeSideCells(entry.rightSide, entry.targetRow1Based, {{entry.logicalCol, entry.newValue}},
                   i18n::tr("已重做第 %1 行第 %2 列修改").arg(entry.targetRow1Based).arg(entry.logicalCol + 1),
                   [this, entry]() {
                       if (!redoStack_.isEmpty()) redoStack_.removeLast();
                       if (undoStack_.size() >= 100) undoStack_.removeFirst();
                       undoStack_.append(entry);
                   });
    return true;
}

void TableComparePage::setFreezeKeyColumns(bool enabled)
{
    if (ui_.gridView) ui_.gridView->setFreezeKeyColumns(enabled);
}

bool TableComparePage::isFreezeKeyColumnsEnabled() const
{
    return ui_.gridView && ui_.gridView->isFreezeKeyColumnsEnabled();
}

void TableComparePage::handleGridFullEdit(bool rightSide, int visualRow, int dataCol)
{
    if (busy() || !ui_.gridView || dataCol < 0) return;
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!diff) return;
    QString oldVal, err;
    if (!editor_->readFullCellForSide(writeContext(), *diff, dataCol, rightSide, &oldVal, &err)) {
        ui_.gridView->showWriteError(err);
        ui_.statusLabel->setText(err);
        return;
    }
    ui_.gridView->beginInCellEdit(rightSide, visualRow, dataCol, oldVal);
}

void TableComparePage::copyGridCell(int visualRow, int dataCol, bool leftToRight)
{
    if (busy() || !ui_.gridView || dataCol < 0) return;
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!diff) return;
    const quint64 insertRow = ui_.gridView->computeInsertRowForSide(visualRow, leftToRight, lastOptions_.hasHeader);
    const bool inserting = (leftToRight ? diff->rowB : diff->rowA) == 0;
    QString immErr;
    const QPointer<TableComparePage> self(this);
    ui_.gridView->clearWriteError();
    ui_.progressBar->setRange(0, 0);
    editor_->startCopyGridCellTask(
        taskHost_, writeContext(), *diff, dataCol, leftToRight,
        [self, inserting](bool ok, const QString& err, bool dstRight, const atomicwriter::FileSnapshot& snap, quint64 dstRow, int dstPhys) {
            if (!self) return;
            self->setRunning(false);
            self->ui_.progressBar->setRange(0, 1000);
            if (!ok) { self->ui_.gridView->showWriteError(err); self->ui_.statusLabel->setText(i18n::tr("写回表格失败：") + err); return; }
            if (snap.valid) { if (dstRight) self->lastRightSnapshot_ = snap; else self->lastLeftSnapshot_ = snap; }
            if (inserting) self->clearCellEditHistory();
            self->ui_.statusLabel->setText(inserting
                ? i18n::tr("已插入新行第 %1 行第 %2 列，正在重新比较...").arg(dstRow).arg(dstPhys + 1)
                : i18n::tr("已复制单元格到第 %1 行第 %2 列，正在重新比较...").arg(dstRow).arg(dstPhys + 1));
            self->startCompare();
        }, &immErr, insertRow);
    if (!immErr.isEmpty()) { ui_.progressBar->setRange(0, 1000); ui_.gridView->showWriteError(immErr); ui_.statusLabel->setText(immErr); return; }
    if (taskHost_->isRunning()) { ui_.statusLabel->setText(inserting ? i18n::tr("正在后台插入单元格行...") : i18n::tr("正在后台复制单元格...")); setRunning(true); }
}

void TableComparePage::copyGridRow(int visualRow, bool leftToRight)
{
    if (busy() || !ui_.gridView) return;
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!diff) return;
    const quint64 srcRow = leftToRight ? diff->rowA : diff->rowB;
    const quint64 dstRow = leftToRight ? diff->rowB : diff->rowA;
    const bool inserting = (srcRow > 0 && dstRow == 0);
    const bool deleting = (srcRow == 0 && dstRow > 0);
    const quint64 insertRow = ui_.gridView->computeInsertRowForSide(visualRow, leftToRight, lastOptions_.hasHeader);
    QString immErr;
    const QPointer<TableComparePage> self(this);
    ui_.gridView->clearWriteError();
    ui_.progressBar->setRange(0, 0);
    editor_->startCopyGridRowTask(
        taskHost_, writeContext(), *diff, ui_.gridView->dataColumnCount(), leftToRight,
        [self, inserting, deleting](bool ok, const QString& err, bool dstRight, const atomicwriter::FileSnapshot& snap, quint64 dstRowOut) {
            if (!self) return;
            self->setRunning(false);
            self->ui_.progressBar->setRange(0, 1000);
            if (!ok) { self->ui_.gridView->showWriteError(err); self->ui_.statusLabel->setText(i18n::tr("写回整行失败：") + err); return; }
            if (snap.valid) { if (dstRight) self->lastRightSnapshot_ = snap; else self->lastLeftSnapshot_ = snap; }
            if (inserting || deleting) self->clearCellEditHistory();
            self->ui_.statusLabel->setText(inserting
                ? i18n::tr("已插入缺失行到第 %1 行，正在重新比较...").arg(dstRowOut)
                : (deleting
                       ? i18n::tr("已删除多余第 %1 行，正在重新比较...").arg(dstRowOut)
                       : i18n::tr("已整行写回第 %1 行，正在重新比较...").arg(dstRowOut)));
            self->startCompare();
        }, &immErr, insertRow);
    if (!immErr.isEmpty()) { ui_.progressBar->setRange(0, 1000); ui_.gridView->showWriteError(immErr); ui_.statusLabel->setText(immErr); return; }
    if (taskHost_->isRunning()) {
        ui_.statusLabel->setText(inserting ? i18n::tr("正在后台插入缺失行...")
                                           : (deleting ? i18n::tr("正在后台删除多余行...") : i18n::tr("正在后台整行写回...")));
        setRunning(true);
    }
}

void TableComparePage::deleteGridRow(int visualRow, bool rightSide)
{
    if (busy() || !ui_.gridView) return;
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!diff) return;
    const quint64 targetRow = rightSide ? diff->rowB : diff->rowA;
    if (targetRow == 0) return;

    const QString sideName = rightSide ? i18n::tr("右侧") : i18n::tr("左侧");
    QMessageBox confirmBox(this);
    confirmBox.setObjectName(QStringLiteral("tableDeleteRowConfirmDialog"));
    confirmBox.setIcon(QMessageBox::Warning);
    confirmBox.setWindowTitle(i18n::tr("确认删除该行"));
    confirmBox.setText(i18n::tr("确定要从%1表格中永久删除第 %2 行吗？").arg(sideName).arg(targetRow));
    confirmBox.setInformativeText(
        i18n::tr("此操作会直接写入磁盘文件并移除该行内容，删除后无法通过撤销找回，请确认后再继续。"));
    QPushButton* deleteBtn = confirmBox.addButton(i18n::tr("确认删除"), QMessageBox::DestructiveRole);
    QPushButton* cancelBtn = confirmBox.addButton(QMessageBox::Cancel);
    confirmBox.setDefaultButton(cancelBtn);
    confirmBox.setEscapeButton(cancelBtn);
    confirmBox.exec();
    if (confirmBox.clickedButton() != deleteBtn) {
        return;
    }

    QString immErr;
    const QPointer<TableComparePage> self(this);
    ui_.gridView->clearWriteError();
    ui_.progressBar->setRange(0, 0);
    editor_->startDeleteGridRowTask(
        taskHost_, writeContext(), rightSide, targetRow,
        [self](bool ok, const QString& err, bool dstRight, const atomicwriter::FileSnapshot& snap, quint64 deletedRow) {
            if (!self) return;
            self->setRunning(false);
            self->ui_.progressBar->setRange(0, 1000);
            if (!ok) { self->ui_.gridView->showWriteError(err); self->ui_.statusLabel->setText(i18n::tr("删除行失败：") + err); return; }
            if (snap.valid) { if (dstRight) self->lastRightSnapshot_ = snap; else self->lastLeftSnapshot_ = snap; }
            self->clearCellEditHistory();
            self->ui_.statusLabel->setText(i18n::tr("已删除第 %1 行，正在重新比较...").arg(deletedRow));
            self->startCompare();
        }, &immErr);
    if (!immErr.isEmpty()) { ui_.progressBar->setRange(0, 1000); ui_.gridView->showWriteError(immErr); ui_.statusLabel->setText(immErr); return; }
    if (taskHost_->isRunning()) { ui_.statusLabel->setText(i18n::tr("正在后台删除第 %1 行...").arg(targetRow)); setRunning(true); }
}

void TableComparePage::writeSideCells(bool rightSide, quint64 targetRow1Based,
                                      const QVector<QPair<int, QString>>& logicalColValues, const QString& actionDesc,
                                      const std::function<void()>& onCommitted)
{
    if (busy() || targetRow1Based == 0 || logicalColValues.isEmpty()) return;
    QString immErr;
    const QPointer<TableComparePage> self(this);
    if (ui_.gridView) ui_.gridView->clearWriteError();
    ui_.progressBar->setRange(0, 0);
    editor_->startWriteSideCellsTask(
        taskHost_, writeContext(), rightSide, targetRow1Based, logicalColValues,
        [self, actionDesc, onCommitted](bool ok, const QString& err, bool dstRight, const atomicwriter::FileSnapshot& snap) {
            if (!self) return;
            self->setRunning(false);
            self->ui_.progressBar->setRange(0, 1000);
            if (!ok) { if (self->ui_.gridView) self->ui_.gridView->showWriteError(err); self->ui_.statusLabel->setText(i18n::tr("写回表格失败：") + err); return; }
            if (snap.valid) { if (dstRight) self->lastRightSnapshot_ = snap; else self->lastLeftSnapshot_ = snap; }
            if (onCommitted) onCommitted();
            self->ui_.statusLabel->setText(actionDesc + i18n::tr("，正在重新比较..."));
            self->startCompare();
        }, &immErr);
    if (!immErr.isEmpty()) { ui_.progressBar->setRange(0, 1000); if (ui_.gridView) ui_.gridView->showWriteError(immErr); ui_.statusLabel->setText(immErr); return; }
    if (taskHost_->isRunning()) { ui_.statusLabel->setText(i18n::tr("正在后台写回第 %1 行...").arg(targetRow1Based)); setRunning(true); }
}

void TableComparePage::autoDetectFixedWidths()
{
    const QString path = !ui_.leftEdit->text().trimmed().isEmpty() ? ui_.leftEdit->text().trimmed() : ui_.rightEdit->text().trimmed();
    if (path.isEmpty()) { ui_.statusLabel->setText(i18n::tr("请先选择左侧或右侧文本报表文件，再自动探测固定列宽。")); return; }
    const QVector<int> widths = tablecompare::detectFixedWidthColumns(path);
    if (widths.isEmpty()) { ui_.statusLabel->setText(i18n::tr("未能自动识别固定列宽，请手工填写逗号分隔列宽。")); return; }
    if (ui_.fixedWidthsEdit) ui_.fixedWidthsEdit->setText(tablecompare::formatFixedWidthsSpec(widths));
    ui_.statusLabel->setText(i18n::tr("已自动探测 %1 列固定宽度。").arg(widths.size()));
    notifyInputsChanged();
}

bool TableComparePage::pasteTableText(bool rightSide, const QString& rawText, bool autoStart)
{
    if (busy()) return false;
    QString path, status;
    if (!editor_->pasteTableText(rightSide, rawText, ui_.delimiterCombo, ui_.fixedWidthsEdit, ui_.autoDetectWidthsBtn, &path, &status)) {
        if (!status.isEmpty()) ui_.statusLabel->setText(status);
        return false;
    }
    setInputPath(rightSide, path);
    if (!status.isEmpty()) ui_.statusLabel->setText(status);
    if (autoStart && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    return true;
}

bool TableComparePage::pasteTableFromClipboard(bool rightSide, bool autoStart)
{
    QClipboard* cb = QApplication::clipboard();
    if (!cb) return false;
    const QString content = cb->text();
    if (content.trimmed().isEmpty()) { ui_.statusLabel->setText(i18n::tr("剪贴板中没有可比较的表格文本。")); return false; }
    return pasteTableText(rightSide, content, autoStart);
}
