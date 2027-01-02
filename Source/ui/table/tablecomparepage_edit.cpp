#include "tablecomparepage.h"

#include "asynctaskhost.h"
#include "i18n.h"
#include "jsonl_table_adapter.h"
#include "tablefixedwidth.h"
#include "tablegridview.h"
#include "toastwidget.h"
#include "xls_table_adapter.h"

#include <QApplication>
#include <QClipboard>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QTreeWidgetItem>

bool TableComparePage::hasUnsavedChanges() const
{
    return dirtyBuffer_ && dirtyBuffer_->hasUnsavedChanges();
}

int TableComparePage::undoDepth() const
{
    return dirtyBuffer_ ? dirtyBuffer_->undoDepth() : 0;
}

int TableComparePage::pendingEditCount() const
{
    return dirtyBuffer_ ? dirtyBuffer_->pendingChangeCount() : 0;
}

void TableComparePage::syncDirtyUiState()
{
    const bool dirty = hasUnsavedChanges();
    const int count = pendingEditCount();
    if (ui_.gridView) {
        ui_.gridView->refreshDirtyOverlays();
        ui_.gridView->setPendingDirtyCount(count);
    }
    updateCellDetail();
    if (dirty != lastNotifiedDirty_) {
        lastNotifiedDirty_ = dirty;
        emit unsavedChangesChanged();
    }
}

void TableComparePage::discardUnsavedChanges()
{
    if (!dirtyBuffer_ || !dirtyBuffer_->hasUnsavedChanges()) return;
    dirtyBuffer_->clear();
    syncDirtyUiState();
    ui_.statusLabel->setText(i18n::tr("已放弃未保存的表格修改。"));
}

bool TableComparePage::resolveUnsavedChanges()
{
    if (!hasUnsavedChanges()) return true;
    QMessageBox box(QMessageBox::Question,
                    i18n::tr("保存表格修改"),
                    i18n::tr("当前表格有 %1 处未保存修改。是否先保存再继续？").arg(pendingEditCount()),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                    this);
    box.setObjectName(QStringLiteral("tableUnsavedGuardDialog"));
    box.setDefaultButton(QMessageBox::Cancel);
    box.setEscapeButton(QMessageBox::Cancel);
    if (auto* btn = box.button(QMessageBox::Save)) btn->setText(i18n::tr("保存并继续"));
    if (auto* btn = box.button(QMessageBox::Discard)) btn->setText(i18n::tr("放弃修改"));
    if (auto* btn = box.button(QMessageBox::Cancel)) btn->setText(i18n::tr("取消"));
    const int chosen = box.exec();
    if (chosen == QMessageBox::Cancel) return false;
    if (chosen == QMessageBox::Discard) {
        discardUnsavedChanges();
        return true;
    }
    return saveUnsavedChanges();
}

bool TableComparePage::guardUnsavedChangesBeforeAction()
{
    return resolveUnsavedChanges();
}

bool TableComparePage::saveUnsavedChanges()
{
    if (!hasUnsavedChanges()) return true;
    if (busy()) {
        ui_.statusLabel->setText(i18n::tr("表格任务正在运行，请稍后再保存修改。"));
        return false;
    }
    const auto res = editor_->applyDirtyBufferNow(writeContext(), *dirtyBuffer_);
    if (res.savedLeft) {
        if (res.leftSnap.valid) lastLeftSnapshot_ = res.leftSnap;
        dirtyBuffer_->clearSide(false);
    }
    if (res.savedRight) {
        if (res.rightSnap.valid) lastRightSnapshot_ = res.rightSnap;
        dirtyBuffer_->clearSide(true);
    }
    if (!res.ok) {
        if (res.savedLeft || res.savedRight) {
            syncDirtyUiState();
            emit documentSaved();
        }
        if (ui_.gridView) ui_.gridView->showWriteError(res.error);
        ui_.statusLabel->setText(i18n::tr("保存表格修改失败：") + res.error);
        return false;
    }
    if (ui_.gridView) ui_.gridView->clearWriteError();
    dirtyBuffer_->clear();
    syncDirtyUiState();
    emit documentSaved();
    ui_.statusLabel->setText(i18n::tr("表格修改已原子保存到磁盘。"));
    return true;
}

bool TableComparePage::savePendingEdits()
{
    if (!hasUnsavedChanges() || busy()) return false;
    QString immErr;
    const QPointer<TableComparePage> self(this);
    if (ui_.gridView) ui_.gridView->clearWriteError();
    ui_.progressBar->setRange(0, 0);
    editor_->startSaveDirtyBufferTask(
        taskHost_, writeContext(), *dirtyBuffer_,
        [self](const TableEditAndExportController::BatchSaveResult& res) {
            if (!self) return;
            self->setRunning(false);
            self->ui_.progressBar->setRange(0, 1000);
            if (res.savedLeft) {
                if (res.leftSnap.valid) self->lastLeftSnapshot_ = res.leftSnap;
                self->dirtyBuffer_->clearSide(false);
            }
            if (res.savedRight) {
                if (res.rightSnap.valid) self->lastRightSnapshot_ = res.rightSnap;
                self->dirtyBuffer_->clearSide(true);
            }
            if (!res.ok) {
                if (res.savedLeft || res.savedRight) {
                    self->syncDirtyUiState();
                    emit self->documentSaved();
                }
                if (self->ui_.gridView) self->ui_.gridView->showWriteError(res.error);
                self->ui_.statusLabel->setText(i18n::tr("保存表格修改失败：") + res.error);
                return;
            }
            self->dirtyBuffer_->clear();
            self->syncDirtyUiState();
            emit self->documentSaved();
            const QString msg = i18n::tr("已批量原子保存全部表格修改，正在重新比较...");
            self->ui_.statusLabel->setText(msg);
            ToastWidget::showToast(self, i18n::tr("表格修改已保存"));
            self->startCompare();
        },
        &immErr);
    if (!immErr.isEmpty()) {
        ui_.progressBar->setRange(0, 1000);
        if (ui_.gridView) ui_.gridView->showWriteError(immErr);
        ui_.statusLabel->setText(immErr);
        return false;
    }
    if (taskHost_->isRunning()) {
        ui_.statusLabel->setText(i18n::tr("正在后台批量原子保存表格修改..."));
        setRunning(true);
        return true;
    }
    return false;
}

void TableComparePage::editDetailCell(QTreeWidgetItem* item, bool rightSide)
{
    if (!item || busy() || !ui_.gridView) return;
    const int col = item->data(0, Qt::UserRole).toInt();
    const auto* diff = activeDifferenceAtCurrentRow();
    if (col < 0 || !diff) return;
    if (!gridMode_) setViewMode(true);
    const int gRow = findGridRowForDifference(diff->rowA, diff->rowB);
    if (gRow < 0) return;
    const auto ref = ui_.gridView->rowRefAt(gRow);
    QString oldVal;
    if (ref && dirtyBuffer_ && dirtyBuffer_->isCellDirty(rightSide, ref->isEqual, ref->index, col)) {
        oldVal = ui_.gridView->displayedCellValue(gRow, col, rightSide);
    } else {
        QString err;
        if (!editor_->readFullCellForSide(writeContext(), *diff, col, rightSide, &oldVal, &err)) {
            ui_.gridView->showWriteError(err);
            ui_.statusLabel->setText(err);
            return;
        }
    }
    ui_.gridView->beginInCellEdit(rightSide, gRow, col, oldVal);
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
    if (!dirtyBuffer_) return;
    dirtyBuffer_->clear();
    syncDirtyUiState();
}

void TableComparePage::editGridCell(bool rightSide, int visualRow, int dataCol, const QString& newValue)
{
    if (busy() || !ui_.gridView || !dirtyBuffer_ || dataCol < 0) return;
    const auto ctx = writeContext();
    const QString targetPath = rightSide ? lastRightPath_ : lastLeftPath_;
    const bool fixedReadOnly = (lastOptions_.delimiter == '\0' || !lastOptions_.fixedColumnWidths.isEmpty());
    if (fixedReadOnly || !editor_->isSideEditable(ctx, rightSide)) {
        const QString err = fixedReadOnly
            ? i18n::tr("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
            : (xlscompare::isXlsPath(targetPath)
                   ? i18n::tr("旧版 Excel（.xls）工作簿当前为只读格式，暂不支持直接保存修改；请另存为 .xlsx 或 .csv 后再编辑。")
                   : i18n::tr("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。"));
        ui_.gridView->showWriteError(err);
        ui_.statusLabel->setText(err);
        return;
    }
    const auto refOpt = ui_.gridView->rowRefAt(visualRow);
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!refOpt || !diff) return;
    if (dirtyBuffer_->isRowDeleted(rightSide, refOpt->isEqual, refOpt->index)) return;

    const quint64 targetRow = rightSide ? diff->rowB : diff->rowA;
    const bool isInserted = dirtyBuffer_->isRowInserted(rightSide, refOpt->isEqual, refOpt->index);
    if (targetRow == 0 && !isInserted) return;
    if (editor_->physicalColumnForSide(ctx, dataCol, rightSide) < 0) {
        const QString err = i18n::tr("当前行或映射列在该侧不存在对应物理记录。");
        ui_.gridView->showWriteError(err);
        ui_.statusLabel->setText(err);
        return;
    }
    const QString oldVal = ui_.gridView->displayedCellValue(visualRow, dataCol, rightSide);
    if (oldVal == newValue) return;

    ui_.gridView->clearWriteError();
    dirtyBuffer_->pushCellEdit(rightSide, refOpt->isEqual, refOpt->index, targetRow, dataCol, oldVal, newValue);
    syncDirtyUiState();
    ui_.statusLabel->setText(
        i18n::tr("已暂存单元格修改（共 %1 处未保存 · Ctrl+S 保存，Ctrl+Z 撤销）。").arg(pendingEditCount()));
}

bool TableComparePage::undoLastCellEdit()
{
    if (busy() || !dirtyBuffer_ || !dirtyBuffer_->undo()) return false;
    syncDirtyUiState();
    ui_.statusLabel->setText(hasUnsavedChanges()
        ? i18n::tr("已撤销上一步修改（剩余 %1 处未保存 · Ctrl+S 保存）。").arg(pendingEditCount())
        : i18n::tr("已撤销全部未保存修改。"));
    return true;
}

bool TableComparePage::redoLastCellEdit()
{
    if (busy() || !dirtyBuffer_ || !dirtyBuffer_->redo()) return false;
    syncDirtyUiState();
    ui_.statusLabel->setText(
        i18n::tr("已重做修改（共 %1 处未保存 · Ctrl+S 保存）。").arg(pendingEditCount()));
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
    const auto ref = ui_.gridView->rowRefAt(visualRow);
    if (!diff || !ref) return;
    QString oldVal;
    if (dirtyBuffer_ && dirtyBuffer_->isCellDirty(rightSide, ref->isEqual, ref->index, dataCol)) {
        oldVal = ui_.gridView->displayedCellValue(visualRow, dataCol, rightSide);
    } else {
        QString err;
        if (!editor_->readFullCellForSide(writeContext(), *diff, dataCol, rightSide, &oldVal, &err)) {
            ui_.gridView->showWriteError(err);
            ui_.statusLabel->setText(err);
            return;
        }
    }
    ui_.gridView->beginInCellEdit(rightSide, visualRow, dataCol, oldVal);
}

void TableComparePage::copyGridCell(int visualRow, int dataCol, bool leftToRight)
{
    if (busy() || !ui_.gridView || !dirtyBuffer_ || dataCol < 0) return;
    const auto refOpt = ui_.gridView->rowRefAt(visualRow);
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!refOpt || !diff) return;
    const bool srcRight = !leftToRight;
    const bool dstRight = leftToRight;
    const auto ctx = writeContext();
    const QString srcPath = srcRight ? lastRightPath_ : lastLeftPath_;
    const QString dstPath = dstRight ? lastRightPath_ : lastLeftPath_;
    const bool fixedReadOnly = (lastOptions_.delimiter == '\0' || !lastOptions_.fixedColumnWidths.isEmpty());
    const bool srcDeleted = dirtyBuffer_->isRowDeleted(srcRight, refOpt->isEqual, refOpt->index);
    const bool srcInserted = dirtyBuffer_->isRowInserted(srcRight, refOpt->isEqual, refOpt->index);
    const quint64 srcRow = srcRight ? diff->rowB : diff->rowA;
    const quint64 dstRow = dstRight ? diff->rowB : diff->rowA;
    const bool srcExists = !srcDeleted && (srcRow > 0 || srcInserted);
    const bool dstExists = !dirtyBuffer_->isRowDeleted(dstRight, refOpt->isEqual, refOpt->index)
        && (dstRow > 0 || dirtyBuffer_->isRowInserted(dstRight, refOpt->isEqual, refOpt->index));

    if ((!srcExists && !dstExists) || fixedReadOnly || !editor_->isSideEditable(ctx, dstRight)
        || (srcExists && jsonlcompare::isJsonlPath(srcPath))
        || editor_->physicalColumnForSide(ctx, dataCol, dstRight) < 0) {
        const QString err = fixedReadOnly
            ? i18n::tr("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
            : (!editor_->isSideEditable(ctx, dstRight)
                   ? (xlscompare::isXlsPath(dstPath)
                          ? i18n::tr("旧版 Excel（.xls）工作簿当前为只读格式，暂不支持直接保存修改；请另存为 .xlsx 或 .csv 后再编辑。")
                          : i18n::tr("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。"))
                   : i18n::tr("当前单元格无法跨侧复制（目标侧不存在对应列）。"));
        ui_.gridView->showWriteError(err);
        ui_.statusLabel->setText(err);
        return;
    }

    QString srcVal;
    if (srcExists) {
        if (dirtyBuffer_->isCellDirty(srcRight, refOpt->isEqual, refOpt->index, dataCol) || srcRow == 0) {
            srcVal = ui_.gridView->displayedCellValue(visualRow, dataCol, srcRight);
        } else {
            QString err;
            if (!editor_->readFullCellForSide(ctx, *diff, dataCol, srcRight, &srcVal, &err)) {
                ui_.gridView->showWriteError(err);
                ui_.statusLabel->setText(err);
                return;
            }
        }
    }

    ui_.gridView->clearWriteError();
    if (!dstExists && dstRow == 0) {
        const quint64 insertAt = ui_.gridView->computeInsertRowForSide(visualRow, dstRight, lastOptions_.hasHeader);
        dirtyBuffer_->pushRowInsert(dstRight, refOpt->isEqual, refOpt->index, insertAt, {{dataCol, srcVal}});
    } else {
        const bool dstDeleted = dirtyBuffer_->isRowDeleted(dstRight, refOpt->isEqual, refOpt->index);
        const QString oldVal = ui_.gridView->displayedCellValue(visualRow, dataCol, dstRight);
        if (!dstDeleted && oldVal == srcVal) return;
        dirtyBuffer_->pushCellEdit(dstRight, refOpt->isEqual, refOpt->index, dstRow, dataCol, oldVal, srcVal);
    }
    syncDirtyUiState();
    ui_.statusLabel->setText(
        i18n::tr("已暂存单元格复制（共 %1 处未保存 · Ctrl+S 保存，Ctrl+Z 撤销）。").arg(pendingEditCount()));
}

void TableComparePage::copyGridRow(int visualRow, bool leftToRight)
{
    if (busy() || !ui_.gridView || !dirtyBuffer_) return;
    const auto refOpt = ui_.gridView->rowRefAt(visualRow);
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!refOpt || !diff) return;
    const bool srcRight = !leftToRight;
    const bool dstRight = leftToRight;
    const auto ctx = writeContext();
    const bool srcDeleted = dirtyBuffer_->isRowDeleted(srcRight, refOpt->isEqual, refOpt->index);
    const bool srcInserted = dirtyBuffer_->isRowInserted(srcRight, refOpt->isEqual, refOpt->index);
    const quint64 srcRow = srcRight ? diff->rowB : diff->rowA;
    const quint64 dstRow = dstRight ? diff->rowB : diff->rowA;
    const bool srcExists = !srcDeleted && (srcRow > 0 || srcInserted);
    const bool dstDeleted = dirtyBuffer_->isRowDeleted(dstRight, refOpt->isEqual, refOpt->index);
    const bool dstInserted = dirtyBuffer_->isRowInserted(dstRight, refOpt->isEqual, refOpt->index);
    const bool dstExists = !dstDeleted && (dstRow > 0 || dstInserted);

    if (!srcExists && dstExists) {
        deleteGridRow(visualRow, dstRight);
        return;
    }

    const QString srcPath = srcRight ? lastRightPath_ : lastLeftPath_;
    const QString dstPath = dstRight ? lastRightPath_ : lastLeftPath_;
    const bool fixedReadOnly = (lastOptions_.delimiter == '\0' || !lastOptions_.fixedColumnWidths.isEmpty());
    if (!srcExists || fixedReadOnly || !editor_->isSideEditable(ctx, dstRight)
        || jsonlcompare::isJsonlPath(srcPath)) {
        const QString err = fixedReadOnly
            ? i18n::tr("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
            : (!editor_->isSideEditable(ctx, dstRight)
                   ? (xlscompare::isXlsPath(dstPath)
                          ? i18n::tr("旧版 Excel（.xls）工作簿当前为只读格式，暂不支持直接保存修改；请另存为 .xlsx 或 .csv 后再编辑。")
                          : i18n::tr("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。"))
                   : i18n::tr("当前行无法跨侧整行复制。"));
        ui_.gridView->showWriteError(err);
        ui_.statusLabel->setText(err);
        return;
    }

    const int colCount = ui_.gridView->dataColumnCount();
    QVector<QPair<int, QString>> rowVals;
    rowVals.reserve(colCount);
    for (int c = 0; c < colCount; ++c) {
        if (editor_->physicalColumnForSide(ctx, c, dstRight) < 0) continue;
        QString val;
        if (dirtyBuffer_->isCellDirty(srcRight, refOpt->isEqual, refOpt->index, c) || srcRow == 0) {
            val = ui_.gridView->displayedCellValue(visualRow, c, srcRight);
        } else {
            QString err;
            if (!editor_->readFullCellForSide(ctx, *diff, c, srcRight, &val, &err)) {
                val = ui_.gridView->displayedCellValue(visualRow, c, srcRight);
            }
        }
        rowVals.append({c, val});
    }
    if (rowVals.isEmpty()) return;

    ui_.gridView->clearWriteError();
    if (!dstExists && dstRow == 0) {
        const quint64 insertAt = ui_.gridView->computeInsertRowForSide(visualRow, dstRight, lastOptions_.hasHeader);
        dirtyBuffer_->pushRowInsert(dstRight, refOpt->isEqual, refOpt->index, insertAt, rowVals);
    } else if (dstRow > 0) {
        QVector<QPair<int, QString>> changedVals;
        changedVals.reserve(rowVals.size());
        for (const auto& cv : rowVals) {
            const QString oldVal = ui_.gridView->displayedCellValue(visualRow, cv.first, dstRight);
            if (dstDeleted || oldVal != cv.second) {
                changedVals.append(cv);
            }
        }
        if (changedVals.isEmpty()) return;
        dirtyBuffer_->pushRowReplace(dstRight, refOpt->isEqual, refOpt->index, dstRow, changedVals);
    } else {
        dirtyBuffer_->pushRowInsert(dstRight, refOpt->isEqual, refOpt->index,
                                    ui_.gridView->computeInsertRowForSide(visualRow, dstRight, lastOptions_.hasHeader),
                                    rowVals);
    }
    syncDirtyUiState();
    ui_.statusLabel->setText(
        i18n::tr("已暂存整行复制（共 %1 处未保存 · Ctrl+S 保存，Ctrl+Z 撤销）。").arg(pendingEditCount()));
}

void TableComparePage::deleteGridRow(int visualRow, bool rightSide)
{
    if (busy() || !ui_.gridView || !dirtyBuffer_) return;
    const auto refOpt = ui_.gridView->rowRefAt(visualRow);
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!refOpt || !diff) return;
    const quint64 targetRow = rightSide ? diff->rowB : diff->rowA;
    const bool isInserted = dirtyBuffer_->isRowInserted(rightSide, refOpt->isEqual, refOpt->index);
    if (targetRow == 0 && !isInserted) return;

    const auto ctx = writeContext();
    const QString dstPath = rightSide ? lastRightPath_ : lastLeftPath_;
    const bool fixedReadOnly = (lastOptions_.delimiter == '\0' || !lastOptions_.fixedColumnWidths.isEmpty());
    if (fixedReadOnly || !editor_->isSideEditable(ctx, rightSide)) {
        const QString err = fixedReadOnly
            ? i18n::tr("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
            : (xlscompare::isXlsPath(dstPath)
                   ? i18n::tr("旧版 Excel（.xls）工作簿当前为只读格式，暂不支持直接保存修改；请另存为 .xlsx 或 .csv 后再编辑。")
                   : i18n::tr("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。"));
        ui_.gridView->showWriteError(err);
        ui_.statusLabel->setText(err);
        return;
    }

    const QString sideName = rightSide ? i18n::tr("右侧") : i18n::tr("左侧");
    QMessageBox confirmBox(this);
    confirmBox.setObjectName(QStringLiteral("tableDeleteRowConfirmDialog"));
    confirmBox.setIcon(QMessageBox::Warning);
    confirmBox.setWindowTitle(i18n::tr("确认删除该行"));
    confirmBox.setText(targetRow > 0
                           ? i18n::tr("确定要从%1表格中删除第 %2 行吗？").arg(sideName).arg(targetRow)
                           : i18n::tr("确定要移除%1表格中这条暂存新增行吗？").arg(sideName));
    confirmBox.setInformativeText(
        i18n::tr("该删除会先在内存中标记，按 Ctrl+Z 可随时撤销，按 Ctrl+S 后批量原子写入磁盘。"));
    QPushButton* deleteBtn = confirmBox.addButton(i18n::tr("确认删除"), QMessageBox::DestructiveRole);
    QPushButton* cancelBtn = confirmBox.addButton(QMessageBox::Cancel);
    confirmBox.setDefaultButton(cancelBtn);
    confirmBox.setEscapeButton(cancelBtn);
    confirmBox.exec();
    if (confirmBox.clickedButton() != deleteBtn) {
        return;
    }

    ui_.gridView->clearWriteError();
    dirtyBuffer_->pushRowDelete(rightSide, refOpt->isEqual, refOpt->index, targetRow);
    syncDirtyUiState();
    ui_.statusLabel->setText(
        i18n::tr("已标记删除第 %1 行（Ctrl+Z 可撤销 · 共 %2 处未保存 · Ctrl+S 保存）。")
            .arg(targetRow)
            .arg(pendingEditCount()));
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
    if (busy() || !guardUnsavedChangesBeforeAction()) return false;
    clearCellEditHistory();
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
