#include "binarycomparepage.h"
#include "apptheme_tokens.h"
#include "binarypatchcontroller.h"
#include "diffoverviewwidget.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "settingsstore.h"
#include "toastwidget.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>

namespace {


constexpr int kBinaryRecompareMs = 350;
constexpr qint64 kBinaryProgressMs = 150;
constexpr quint64 kBinaryRecompareLimit = 4ull * 1024ull * 1024ull;

} // namespace

void BinaryComparePage::openPair(const QString& leftPath, const QString& rightPath, bool autoCompare)
{
    if (busy()) return;
    ui_.leftFileEdit->setText(leftPath);
    ui_.rightFileEdit->setText(rightPath);
    ui_.leftStartEdit->setText(QStringLiteral("0"));
    ui_.rightStartEdit->setText(QStringLiteral("0"));
    ui_.compareLengthEdit->setText(QStringLiteral("0"));
    runner_->clearBookmarks();
    ui_.diffOverview->clearBookmarks();
    refreshBinary(autoCompare);
}

void BinaryComparePage::previewSingleSide(bool rightSide, const QString& path)
{
    if (busy()) return;
    ui_.leftFileEdit->setText(rightSide ? QString() : path);
    ui_.rightFileEdit->setText(rightSide ? path : QString());
    ui_.leftStartEdit->setText(QStringLiteral("0"));
    ui_.rightStartEdit->setText(QStringLiteral("0"));
    ui_.compareLengthEdit->setText(QStringLiteral("0"));
    runner_->clearResult();
    runner_->clearBookmarks();
    ui_.diffOverview->clearDifferences();
    ui_.diffOverview->clearBookmarks();
    if (rightSide) { ui_.leftHexEdit->clearView(); ui_.rightHexEdit->setFiles(path, QString(), 0, 0, 0); }
    else { ui_.leftHexEdit->setFiles(path, QString(), 0, 0, 0); ui_.rightHexEdit->clearView(); }
    setRunning(false);
}

void BinaryComparePage::openAtOffsets(const QString& leftPath, const QString& rightPath, quint64 offsetA, quint64 offsetB)
{
    if (busy()) return;
    ui_.leftFileEdit->setText(leftPath);
    ui_.rightFileEdit->setText(rightPath);
    ui_.leftStartEdit->setText(QString::number(offsetA));
    ui_.rightStartEdit->setText(QString::number(offsetB));
    ui_.compareLengthEdit->setText(QStringLiteral("0"));
    bincompare::CompareOptions opts;
    opts.startOffsetA = offsetA;
    opts.startOffsetB = offsetB;
    runner_->clearResult();
    runner_->setLastEndpoints(leftPath, rightPath, opts);
    runner_->clearBookmarks();
    ui_.diffOverview->clearDifferences();
    ui_.diffOverview->clearBookmarks();
    ui_.leftHexEdit->setFiles(leftPath, rightPath, offsetA, offsetB, 0);
    ui_.rightHexEdit->setFiles(rightPath, leftPath, offsetB, offsetA, 0);
    showOffset(0, false, false, 0, 0, 1);
    ui_.statusLabel->setText(i18n::tr("已从文本差异跳转到二进制偏移：A %1，B %2")
                                 .arg(BinaryCompareRunner::formatHexOffset(offsetA),
                                      BinaryCompareRunner::formatHexOffset(offsetB)));
    setRunning(false);
    emit autoSessionRequested();
}

QJsonObject BinaryComparePage::sessionState() const
{
    return binarywidgets::buildSessionState(ui_, runner_);
}

bool BinaryComparePage::restoreState(const QJsonObject& state, QString* error)
{
    Q_UNUSED(error);
    restoringState_ = true;
    binarywidgets::restoreSessionState(&ui_, runner_, state, &autoLineBytes_);
    syncBookmarksToViews();
    restoringState_ = false;
    setRunning(false);
    return true;
}

bool BinaryComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(i18n::tr("当前任务正在运行，请等待完成或取消后再拖放。"));
    return true;
}

void BinaryComparePage::setDropStatus(const QString& message)
{
    if (ui_.statusLabel) ui_.statusLabel->setText(message);
}

std::optional<bool> BinaryComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(this, globalPos,
                                       {ui_.leftPathPane, ui_.leftFileEdit, ui_.leftHexEdit},
                                       {ui_.rightPathPane, ui_.rightFileEdit, ui_.rightHexEdit});
}

bool BinaryComparePage::handleDropPaths(const QStringList& paths, QWidget* target,
                                        const QPointF& position, std::optional<bool> forcedSide)
{
    if (rejectBusyDrop() || paths.isEmpty()) return true;
    const auto side = BinaryPatchAndExportController::resolveTargetDropSide(
        this, target, position, forcedSide,
        [this](const QPoint& gp) { return dropSide(gp); });
    dropFiles(paths, side);
    return true;
}

void BinaryComparePage::bindHostSignals(QObject* receiver,
                                        const std::function<void()>& onInputsChanged,
                                        const std::function<void()>& onBusyChanged,
                                        const std::function<void()>& onDirtyChanged)
{
    if (!receiver) return;
    if (onInputsChanged) connect(this, &BinaryComparePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
    if (onBusyChanged) connect(this, &BinaryComparePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    if (onDirtyChanged) connect(this, &BinaryComparePage::dirtyChanged, receiver, [onDirtyChanged](bool) { onDirtyChanged(); });
}

void BinaryComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop() || paths.isEmpty()) return;
    QString newLeft, newRight, status;
    if (!BinaryPatchAndExportController::handleDropFiles(
            this, paths, side, ui_.leftFileEdit->text(), ui_.rightFileEdit->text(),
            ui_.leftHexEdit, ui_.rightHexEdit, &newLeft, &newRight, &status)) {
        if (!status.isEmpty()) setDropStatus(status);
        return;
    }
    if (!newLeft.isEmpty()) ui_.leftFileEdit->setText(newLeft);
    if (!newRight.isEmpty()) ui_.rightFileEdit->setText(newRight);
    refreshBinary(true);
}

void BinaryComparePage::browseLeftFile()
{
    if (ui_.leftHexEdit->hasEdits() && !BinaryPatchAndExportController::confirmDiscardEditsForReplace(this, i18n::tr("左侧"))) return;
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择左侧文件 A"), ui_.leftFileEdit->text(), ui_.rightFileEdit->text(), QStringLiteral("binary"));
    if (!path.isEmpty()) { ui_.leftFileEdit->setText(path); refreshBinary(true); }
}

void BinaryComparePage::browseRightFile()
{
    if (ui_.rightHexEdit->hasEdits() && !BinaryPatchAndExportController::confirmDiscardEditsForReplace(this, i18n::tr("右侧"))) return;
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择右侧文件 B"), ui_.rightFileEdit->text(), ui_.leftFileEdit->text(), QStringLiteral("binary"));
    if (!path.isEmpty()) { ui_.rightFileEdit->setText(path); refreshBinary(true); }
}

bool BinaryComparePage::navigateHistoryBack()
{
    quint64 target = 0;
    if (busy() || !runner_->stepHistoryBack(&target)) return false;
    showOffset(target);
    updateNavHistoryActions(false);
    setStatusMessage(i18n::tr("已后退到偏移 %1（历史 %2/%3）。")
                         .arg(BinaryCompareRunner::formatHexOffset(target))
                         .arg(runner_->navHistoryIndex() + 1).arg(runner_->navHistorySize()));
    return true;
}

bool BinaryComparePage::navigateHistoryForward()
{
    quint64 target = 0;
    if (busy() || !runner_->stepHistoryForward(&target)) return false;
    showOffset(target);
    updateNavHistoryActions(false);
    setStatusMessage(i18n::tr("已前进到偏移 %1（历史 %2/%3）。")
                         .arg(BinaryCompareRunner::formatHexOffset(target))
                         .arg(runner_->navHistoryIndex() + 1).arg(runner_->navHistorySize()));
    return true;
}

bool BinaryComparePage::busy() const { return runner_->isBusy(); }
bool BinaryComparePage::hasUnsavedEdits() const { return (ui_.leftHexEdit && ui_.leftHexEdit->hasEdits()) || (ui_.rightHexEdit && ui_.rightHexEdit->hasEdits()); }
bool BinaryComparePage::saveAllEdits() { if (ui_.leftHexEdit->hasEdits()) saveHexEdits(ui_.leftHexEdit, i18n::tr("左侧"), false); if (ui_.rightHexEdit->hasEdits()) saveHexEdits(ui_.rightHexEdit, i18n::tr("右侧"), false); return !hasUnsavedEdits(); }
void BinaryComparePage::discardEdits() { recompareTimer_->stop(); ui_.leftHexEdit->clearView(); ui_.rightHexEdit->clearView(); emit dirtyChanged(false); }
bool BinaryComparePage::canRecompare() const { return !busy(); }
void BinaryComparePage::recompare() { startCompare(); }
void BinaryComparePage::setStatusMessage(const QString& msg) { if (ui_.statusLabel) ui_.statusLabel->setText(msg); }
void BinaryComparePage::focusLeftPath() { ui_.leftFileEdit->setFocus(Qt::ShortcutFocusReason); ui_.leftFileEdit->selectAll(); }
QString BinaryComparePage::leftPath() const { return ui_.leftFileEdit->text().trimmed(); }
QString BinaryComparePage::rightPath() const { return ui_.rightFileEdit->text().trimmed(); }
bool BinaryComparePage::canPrint() const { return ui_.viewReportAction && ui_.viewReportAction->isEnabled(); }

bool BinaryComparePage::resolveUnsavedChanges()
{
    if (!hasUnsavedEdits()) return true;
    const int chosen = BinaryPatchAndExportController::promptUnsavedDecision(this);
    if (chosen == QMessageBox::Cancel) return false;
    if (chosen == QMessageBox::Save) return saveAllEdits();
    discardEdits();
    return true;
}

void BinaryComparePage::showReport()
{
    if (runner_->lastLeftPath().isEmpty() || runner_->lastRightPath().isEmpty()) {
        QMessageBox::information(this, i18n::tr("尚无比对结果"), i18n::tr("请先完成一次比对，再查看差异报告。"));
        return;
    }
    BinaryPatchAndExportController::showReportDialog(this, runner_->currentReportData(),
                                                     [this](int idx) { showDifference(idx); });
}

void BinaryComparePage::exportReport()
{
    if (runner_->lastLeftPath().isEmpty() || runner_->lastRightPath().isEmpty()) {
        QMessageBox::information(this, i18n::tr("尚无比对结果"), i18n::tr("请先完成一次比对，再导出差异报告。"));
        return;
    }
    QString savedPath;
    if (BinaryPatchAndExportController::promptExportReport(this, runner_->currentReportData(), &savedPath)) {
        const QString msg = i18n::tr("差异报告已导出：") + savedPath;
        ui_.statusLabel->setText(msg);
        ToastWidget::showToast(this, msg);
    }
}

void BinaryComparePage::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("打印预览"), i18n::tr("当前二进制会话暂无可打印的比较结果，请先完成比较。"));
        return;
    }
    BinaryPatchAndExportController::printPreview(this, runner_->currentReportData());
}

void BinaryComparePage::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("导出 PDF"), i18n::tr("当前二进制会话暂无可打印的比较结果，请先完成比较。"));
        return;
    }
    QString savedPath;
    if (BinaryPatchAndExportController::promptExportPdf(this, runner_->currentReportData(), &savedPath)) {
        const QString msg = i18n::tr("二进制差异 PDF 已保存：") + QDir::toNativeSeparators(savedPath);
        ui_.statusLabel->setText(msg);
        ToastWidget::showToast(this, msg);
    }
}

bool BinaryComparePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = i18n::tr("当前二进制会话暂无可导出的比较结果。");
        return false;
    }
    return BinaryPatchAndExportController::exportPdfReport(runner_->currentReportData(), path, error);
}

bool BinaryComparePage::exportBinaryPatchTo(const QString& patchPath, QString* error) const
{
    return BinaryPatchAndExportController::exportBinaryPatchTo(leftPath(), rightPath(), patchPath, error);
}

bool BinaryComparePage::applyBinaryPatchFile(const QString& patchPath, bool targetRightSide, bool reverse, QString* error)
{
    if (busy()) { if (error) *error = i18n::tr("当前任务正在运行，请稍后再应用补丁。"); return false; }
    if (isSideReadOnly(targetRightSide)) {
        if (error) {
            *error = targetRightSide
                ? i18n::tr("右侧文件已设为只读锁定，无法写入。请先解除右侧只读锁。")
                : i18n::tr("左侧文件已设为只读锁定，无法写入。请先解除左侧只读锁。");
        }
        return false;
    }
    if (hasUnsavedEdits()) { if (error) *error = i18n::tr("当前存在未保存的十六进制修改，请先保存或放弃后再应用补丁。"); return false; }
    if (ui_.leftHexEdit) ui_.leftHexEdit->releaseFileHandle();
    if (ui_.rightHexEdit) ui_.rightHexEdit->releaseFileHandle();
    int chunks = 0;
    if (!BinaryPatchAndExportController::applyBinaryPatchFile(targetRightSide ? rightPath() : leftPath(),
                                                              patchPath, reverse, &chunks, error)) return false;
    setStatusMessage(i18n::tr("已安全应用二进制补丁到%1（%2 个字节段）。")
                         .arg(targetRightSide ? i18n::tr("右侧文件") : i18n::tr("左侧文件")).arg(chunks));
    if (!leftPath().isEmpty() && !rightPath().isEmpty()) recompare();
    return true;
}

void BinaryComparePage::promptExportBinaryPatch()
{
    if (busy() || leftPath().isEmpty() || rightPath().isEmpty()) return;
    if (hasUnsavedEdits()) {
        QMessageBox::information(this, i18n::tr("导出二进制补丁"), i18n::tr("请先保存当前未保存的十六进制修改后再导出补丁。"));
        return;
    }
    const QString suggested = QFileInfo(leftPath()).completeBaseName() + QStringLiteral(".bfcpatch");
    const QString outPath = QFileDialog::getSaveFileName(this, i18n::tr("导出二进制补丁"), suggested,
                                                         i18n::tr("Compare 二进制补丁 (*.bfcpatch);;所有文件 (*.*)"));
    if (outPath.isEmpty()) return;
    ui_.progressBar->setRange(0, 0);
    setStatusMessage(i18n::tr("正在后台生成二进制补丁..."));
    runner_->startBuildPatchTask(leftPath(), rightPath(), outPath);
    setRunning(true);
}

void BinaryComparePage::promptApplyBinaryPatch()
{
    if (busy()) return;
    if (hasUnsavedEdits()) {
        QMessageBox::information(this, i18n::tr("应用二进制补丁"), i18n::tr("请先保存或放弃当前十六进制修改后再应用补丁。"));
        return;
    }
    QString patchPath;
    bool targetRight = false;
    if (!BinaryPatchAndExportController::confirmApplyBinaryPatch(this, leftPath(), rightPath(), &patchPath, &targetRight)) return;
    QString err;
    if (!applyBinaryPatchFile(patchPath, targetRight, false, &err)) {
        QMessageBox::warning(this, i18n::tr("应用二进制补丁失败"), err);
    }
}
