#include "binarycomparepage.h"
#include "apptheme_tokens.h"
#include "binarypatchcontroller.h"
#include "diffoverviewwidget.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "settingsstore.h"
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

void BinaryComparePage::updateCompareProgress(quint64 totalBytes, quint64 bytesCompared, quint64 differencesFound)
{
    runner_->setLastCounts(totalBytes, bytesCompared);
    const qint64 elapsedMs = runner_->elapsedMs();
    const bool first = runner_->lastProgressMs() < 0 && bytesCompared > 0;
    const bool done = totalBytes > 0 && bytesCompared >= totalBytes;
    if (!first && !done && runner_->lastProgressMs() >= 0 && elapsedMs - runner_->lastProgressMs() < kBinaryProgressMs) {
        return;
    }
    runner_->setLastProgressMs(elapsedMs);
    binarywidgets::updateProgressLabels(ui_, runner_->lastReportStatus(), runner_->lastOptions(),
                                        runner_->lastSizeA(), runner_->lastSizeB(),
                                        runner_->lastMaxDifferencesReached(), elapsedMs,
                                        totalBytes, bytesCompared, differencesFound);
    ui_.statusLabel->setText(i18n::tr("正在比较文件，请勿关闭窗口"));
    ui_.statusLabel->setToolTip(ui_.progressBar->toolTip());
}

void BinaryComparePage::handleCompareFinished(int status, quint64 totalBytes, quint64 bytesCompared,
                                              bool equal, bool sizeDifferent, bool maxDifferencesReached,
                                              const QString& error, bool isDynamic, bool usesEdits)
{
    ui_.leftHexEdit->setStaleDiffs(false);
    ui_.rightHexEdit->setStaleDiffs(false);
    const auto st = static_cast<binaryreport::Status>(status);
    if (st == binaryreport::Canceled) {
        updateHexDiffs();
        updateDifferenceOverview(totalBytes);
        syncBookmarksToViews();
        binarywidgets::updateProgressLabels(ui_, st, runner_->lastOptions(), runner_->lastSizeA(), runner_->lastSizeB(),
                                            false, runner_->elapsedMs(), totalBytes, bytesCompared,
                                            static_cast<quint64>(runner_->differences().size()));
        ui_.statusLabel->setText(isDynamic ? i18n::tr("动态重比已取消；旧差异仍然失效，请继续编辑或保存后按 F5 重新比较。")
                                           : i18n::tr("已取消比对，当前列表保留已找到的差异段。"));
        setRunning(false);
        return;
    }
    if (st == binaryreport::Failed) {
        updateHexDiffs();
        updateDifferenceOverview(totalBytes);
        syncBookmarksToViews();
        binarywidgets::updateProgressLabels(ui_, st, runner_->lastOptions(), runner_->lastSizeA(), runner_->lastSizeB(),
                                            false, runner_->elapsedMs(), totalBytes, bytesCompared,
                                            static_cast<quint64>(runner_->differences().size()));
        ui_.statusLabel->setText(isDynamic ? i18n::tr("动态重比失败，旧差异仍然失效：") + error : i18n::tr("比对失败：") + error);
        workflowux::setRetryState(ui_.startButton, i18n::tr("重新比较"), true);
        setRunning(false);
        return;
    }
    updateHexDiffs();
    updateDifferenceOverview(totalBytes);
    syncBookmarksToViews();
    const QString msg = BinaryPatchAndExportController::formatCompareFinishedMessage(
        equal, sizeDifferent, maxDifferencesReached, runner_->differences().size(),
        runner_->lastOptions().stopAfterMaxDifferences, isDynamic, usesEdits);
    ui_.statusLabel->setText(msg);
    binarywidgets::updateProgressLabels(ui_, st, runner_->lastOptions(), runner_->lastSizeA(), runner_->lastSizeB(),
                                        maxDifferencesReached, runner_->elapsedMs(), totalBytes, bytesCompared,
                                        static_cast<quint64>(runner_->differences().size()));
    setRunning(false);
    const bool wasSameFile = !isDynamic && property("bfcSameFileRecompare").toBool();
    const quint64 restoredOffset = property("bfcSavedRecompareOffset").toULongLong();
    setProperty("bfcSameFileRecompare", false);
    if (wasSameFile && ui_.leftHexEdit->hasLoadedFile() && restoredOffset < ui_.leftHexEdit->availableLogicalBytes()) {
        ui_.leftHexEdit->setFirstOffset(restoredOffset);
        ui_.rightHexEdit->setFirstOffset(runner_->mapAtoB(restoredOffset));
        ui_.diffOverview->setViewport(restoredOffset, ui_.leftHexEdit->visibleByteCount());
    } else if (!runner_->differences().isEmpty() && !isDynamic) {
        showDifference(0);
        const auto& firstDiff = runner_->differences().first();
        const quint64 logicalA = firstDiff.offsetA >= runner_->lastOptions().startOffsetA
            ? firstDiff.offsetA - runner_->lastOptions().startOffsetA : 0;
        const quint64 logicalB = firstDiff.offsetB >= runner_->lastOptions().startOffsetB
            ? firstDiff.offsetB - runner_->lastOptions().startOffsetB : 0;
        if (logicalA < ui_.leftHexEdit->availableLogicalBytes()) {
            const QSignalBlocker blockRight(ui_.rightHexEdit);
            if (logicalB < ui_.rightHexEdit->availableLogicalBytes()) ui_.rightHexEdit->selectLogicalOffset(logicalB);
            ui_.leftHexEdit->selectLogicalOffset(logicalA);
            ui_.inspectorBar->updateFromView(ui_.leftHexEdit, false);
        }
    } else if (!isDynamic && ui_.leftHexEdit->hasLoadedFile() && ui_.leftHexEdit->availableLogicalBytes() > 0) {
        const QSignalBlocker blockRight(ui_.rightHexEdit);
        if (ui_.rightHexEdit->hasLoadedFile() && ui_.rightHexEdit->availableLogicalBytes() > 0) ui_.rightHexEdit->selectLogicalOffset(0);
        ui_.leftHexEdit->selectLogicalOffset(0);
        ui_.inspectorBar->updateFromView(ui_.leftHexEdit, false);
    }
    if (isDynamic) ui_.statusLabel->setText(msg);
}

void BinaryComparePage::compareCompleted(quint64 totalBytes, quint64 bytesCompared, bool equal,
                                         bool sizeDifferent, bool maxDifferencesReached,
                                         const QVector<bincompare::DifferenceRange>& differences)
{
    Q_UNUSED(differences);
    const int st = equal ? binaryreport::CompletedEqual
        : (maxDifferencesReached && runner_->lastOptions().stopAfterMaxDifferences ? binaryreport::StoppedAtLimit : binaryreport::CompletedDifferent);
    handleCompareFinished(st, totalBytes, bytesCompared, equal, sizeDifferent, maxDifferencesReached, QString(), false, false);
}

void BinaryComparePage::compareCanceled(quint64 totalBytes, quint64 bytesCompared,
                                        const QVector<bincompare::DifferenceRange>& differences)
{
    Q_UNUSED(differences);
    handleCompareFinished(binaryreport::Canceled, totalBytes, bytesCompared, false, false, false, QString(), false, false);
}

void BinaryComparePage::compareFailed(const QString& error, quint64 totalBytes, quint64 bytesCompared,
                                      const QVector<bincompare::DifferenceRange>& differences)
{
    Q_UNUSED(differences);
    handleCompareFinished(binaryreport::Failed, totalBytes, bytesCompared, false, false, false, error, false, false);
}

void BinaryComparePage::setRunning(bool running)
{
    binarywidgets::applyRunningState(&ui_, runner_, running, hasUnsavedEdits());
    emit busyChanged();
}

void BinaryComparePage::syncPatchAndNavActions(bool running)
{
    const bool hasBoth = !leftPath().isEmpty() && !rightPath().isEmpty();
    const bool hasAny = !leftPath().isEmpty() || !rightPath().isEmpty();
    if (ui_.exportPatchAction) ui_.exportPatchAction->setEnabled(!running && hasBoth && !hasUnsavedEdits());
    if (ui_.applyPatchAction) ui_.applyPatchAction->setEnabled(!running && hasAny && !hasUnsavedEdits());
    updateNavHistoryActions(running);
}

void BinaryComparePage::updateNavHistoryActions(bool running)
{
    if (ui_.navBackAction) ui_.navBackAction->setEnabled(!running && runner_->canNavigateBack());
    if (ui_.navForwardAction) ui_.navForwardAction->setEnabled(!running && runner_->canNavigateForward());
}

void BinaryComparePage::showDifference(int index)
{
    if (index < 0 || index >= runner_->differences().size()) return;
    ui_.diffOverview->setSelectedIndex(index);
    showBytes(runner_->differences().at(index));
}

void BinaryComparePage::updateDifferenceOverview(quint64 totalBytes)
{
    ui_.diffOverview->setDifferences(runner_->differences(), runner_->lastOptions(), totalBytes);
    if (!runner_->overviewBins().isEmpty()) {
        ui_.diffOverview->setOverviewBins(runner_->overviewBins(), totalBytes);
    }
}

void BinaryComparePage::updateHexDiffs()
{
    BinaryPatchAndExportController::updateDiffOverviewAndHexRanges(
        ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, ui_.differencesOnlyAction, runner_);
}

void BinaryComparePage::showBytes(const bincompare::DifferenceRange& range)
{
    const QString status = BinaryPatchAndExportController::applyShowBytes(
        ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, runner_, &synchronizingScroll_,
        effectiveLineBytes(), range);
    updateNavHistoryActions(busy());
    ui_.statusLabel->setText(status);
}

void BinaryComparePage::showOffset(quint64 logicalOffset, bool highlightLeft, bool highlightRight,
                                   quint64 highlightOffset, quint64 highlightLength, quint64 currentLength)
{
    BinaryPatchAndExportController::applyShowOffset(
        ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, runner_, &synchronizingScroll_,
        effectiveLineBytes(), logicalOffset, highlightLeft, highlightRight,
        highlightOffset, highlightLength, currentLength);
    updateNavHistoryActions(busy());
}

void BinaryComparePage::jumpToOffset()
{
    quint64 logicalOffset = 0;
    if (!BinaryPatchAndExportController::promptJumpToOffset(
            this, runner_, ui_.leftHexEdit, ui_.rightHexEdit,
            ui_.diffOverview->selectedIndex(), &logicalOffset)) {
        return;
    }
    showOffset(logicalOffset);
    ui_.statusLabel->setText(i18n::tr("已跳转到逻辑偏移 ") + BinaryCompareRunner::formatHexOffset(logicalOffset));
}

void BinaryComparePage::syncBookmarksToViews()
{
    BinaryPatchAndExportController::syncBookmarksToViews(
        ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, runner_);
}

void BinaryComparePage::toggleBookmark()
{
    QString status;
    if (!BinaryPatchAndExportController::toggleBookmarkAtActiveSelection(
            activeHexView(), ui_.leftHexEdit, ui_.rightHexEdit, runner_, &status)) return;
    ui_.statusLabel->setText(status);
    syncBookmarksToViews();
    setRunning(false);
    emit inputsChanged();
    emit autoSessionRequested();
}

void BinaryComparePage::previousBookmark()
{
    QString status;
    if (BinaryPatchAndExportController::jumpToBookmark(
            false, ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, runner_,
            [this](quint64 off) { showOffset(off); }, &status)) {
        ui_.statusLabel->setText(status);
    }
}

void BinaryComparePage::nextBookmark()
{
    QString status;
    if (BinaryPatchAndExportController::jumpToBookmark(
            true, ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, runner_,
            [this](quint64 off) { showOffset(off); }, &status)) {
        ui_.statusLabel->setText(status);
    }
}

void BinaryComparePage::clearBookmarks()
{
    runner_->clearBookmarks();
    syncBookmarksToViews();
    ui_.statusLabel->setText(i18n::tr("已清空全部书签。"));
    setRunning(false);
    emit inputsChanged();
    emit autoSessionRequested();
}

HexViewWidget* BinaryComparePage::activeHexView() const
{
    if (ui_.rightHexEdit->hasFocus() || ui_.rightHexEdit->viewport()->hasFocus()) return ui_.rightHexEdit;
    if (ui_.leftHexEdit->hasFocus() || ui_.leftHexEdit->viewport()->hasFocus() || ui_.leftHexEdit->hasLoadedFile()) return ui_.leftHexEdit;
    return nullptr;
}

void BinaryComparePage::setSideReadOnly(bool rightSide, bool readOnly)
{
    QToolButton* btn = rightSide ? ui_.rightReadOnlyButton : ui_.leftReadOnlyButton;
    if (btn && btn->isChecked() != readOnly) {
        btn->setChecked(readOnly);
    } else {
        setRunning(busy());
    }
}

bool BinaryComparePage::isSideReadOnly(bool rightSide) const
{
    QToolButton* btn = rightSide ? ui_.rightReadOnlyButton : ui_.leftReadOnlyButton;
    return btn && btn->isChecked();
}

void BinaryComparePage::copyLeftToRight() { copyRangeBetweenSides(true); }
void BinaryComparePage::copyRightToLeft() { copyRangeBetweenSides(false); }

void BinaryComparePage::copyRangeBetweenSides(bool leftToRight)
{
    if (busy()) return;
    if (isSideReadOnly(leftToRight)) {
        ui_.statusLabel->setText(leftToRight
            ? i18n::tr("右侧文件已设为只读锁定，无法写入。请先解除右侧只读锁。")
            : i18n::tr("左侧文件已设为只读锁定，无法写入。请先解除左侧只读锁。"));
        return;
    }
    QString status;
    BinaryPatchAndExportController::copyRangeBetweenSides(
        this, ui_.leftHexEdit, ui_.rightHexEdit, runner_,
        ui_.diffOverview->selectedIndex(),
        ui_.differencesOnlyAction->isChecked(),
        [this]() { ui_.differencesOnlyAction->setChecked(false); },
        leftToRight, &status);
    if (!status.isEmpty()) ui_.statusLabel->setText(status);
}

void BinaryComparePage::saveLeftEdits() { saveHexEdits(ui_.leftHexEdit, i18n::tr("左侧"), true); }
void BinaryComparePage::saveRightEdits() { saveHexEdits(ui_.rightHexEdit, i18n::tr("右侧"), true); }

void BinaryComparePage::saveHexEdits(HexViewWidget* view, const QString& sideName, bool allowAsync)
{
    if (!view || !view->hasEdits() || busy()) return;
    const bool rightSide = (view == ui_.rightHexEdit);
    if (isSideReadOnly(rightSide)) {
        ui_.statusLabel->setText(rightSide
            ? i18n::tr("右侧文件已设为只读锁定，无法写入。请先解除右侧只读锁。")
            : i18n::tr("左侧文件已设为只读锁定，无法写入。请先解除左侧只读锁。"));
        return;
    }
    constexpr quint64 kAsyncSaveThresholdBytes = 4ull * 1024ull * 1024ull;
    if (allowAsync && view->logicalFileSize() > kAsyncSaveThresholdBytes) {
        QString targetPath;
        HexViewWidget::AsyncSaveWriter writer;
        atomicwriter::FileSnapshot expectedSnap;
        QString error;
        if (!view->prepareAsyncSave(&targetPath, &writer, &error, &expectedSnap)) {
            QMessageBox::critical(this, i18n::tr("保存失败"), error);
            return;
        }
        // Suspend both views' persistent read handles so Windows atomic commit cannot hit ERROR_ACCESS_DENIED.
        if (ui_.leftHexEdit) ui_.leftHexEdit->setFileAccessSuspended(true);
        if (ui_.rightHexEdit) ui_.rightHexEdit->setFileAccessSuspended(true);
        setRunning(true);
        ui_.progressBar->setRange(0, 1000);
        ui_.progressBar->setValue(0);
        ui_.statusLabel->setText(i18n::tr("正在后台保存%1字节修改...").arg(sideName));
        QPointer<BinaryComparePage> self(this);
        QPointer<HexViewWidget> viewPtr(view);
        const bool started = runner_->startSaveEditsTask(
            targetPath, writer, sideName,
            [self, viewPtr, sideName](bool ok, bool canceled, const QString& err) {
                if (!self) return;
                if (self->ui_.leftHexEdit) self->ui_.leftHexEdit->setFileAccessSuspended(false);
                if (self->ui_.rightHexEdit) self->ui_.rightHexEdit->setFileAccessSuspended(false);
                self->setRunning(false);
                if (canceled) {
                    self->ui_.statusLabel->setText(i18n::tr("已取消保存%1字节修改（原文件未改动）。").arg(sideName));
                    return;
                }
                if (!ok) {
                    QMessageBox::critical(self, i18n::tr("保存失败"), err);
                    return;
                }
                if (viewPtr) viewPtr->completeAsyncSave();
                emit self->documentSaved();
                if (!self->hasUnsavedEdits()) self->startCompare();
                else self->ui_.statusLabel->setText(i18n::tr("%1字节修改已保存；另一侧仍有未保存修改。 ").arg(sideName));
            },
            expectedSnap);
        if (!started) {
            if (ui_.leftHexEdit) ui_.leftHexEdit->setFileAccessSuspended(false);
            if (ui_.rightHexEdit) ui_.rightHexEdit->setFileAccessSuspended(false);
            setRunning(false);
            ui_.statusLabel->setText(i18n::tr("当前已有后台写入任务正在执行，请稍后再保存。"));
        }
        return;
    }
    HexViewWidget* other = (view == ui_.leftHexEdit) ? ui_.rightHexEdit : ui_.leftHexEdit;
    if (other) other->setFileAccessSuspended(true);
    QString error;
    const bool ok = view->saveEdits(&error);
    if (other) other->setFileAccessSuspended(false);
    if (!ok) { QMessageBox::critical(this, i18n::tr("保存失败"), error); return; }
    emit documentSaved();
    if (!hasUnsavedEdits()) startCompare();
    else ui_.statusLabel->setText(i18n::tr("%1字节修改已保存；另一侧仍有未保存修改。 ").arg(sideName));
}

void BinaryComparePage::insertSelectedByte()
{
    HexViewWidget* v = activeHexView();
    if (!v || !v->hasSelection() || busy()) return;
    if (isSideReadOnly(v == ui_.rightHexEdit)) {
        ui_.statusLabel->setText(i18n::tr("当前侧已设为只读锁定，无法插入字节。"));
        return;
    }
    if (ui_.differencesOnlyAction->isChecked()) ui_.differencesOnlyAction->setChecked(false);
    if (v->insertBytes(v->selectedLogicalOffset(), QByteArray(1, char(0)))) setRunning(false);
}

void BinaryComparePage::deleteSelectedByte()
{
    HexViewWidget* v = activeHexView();
    if (!v || !v->hasSelection() || busy()) return;
    if (isSideReadOnly(v == ui_.rightHexEdit)) {
        ui_.statusLabel->setText(i18n::tr("当前侧已设为只读锁定，无法删除字节。"));
        return;
    }
    if (ui_.differencesOnlyAction->isChecked()) ui_.differencesOnlyAction->setChecked(false);
    if (v->removeBytes(v->selectionStart(), v->selectionLength())) setRunning(false);
}

void BinaryComparePage::undoActiveEdit()
{
    if (HexViewWidget* v = activeHexView(); v && v->undoEdit()) setRunning(false);
}

void BinaryComparePage::redoActiveEdit()
{
    if (HexViewWidget* v = activeHexView(); v && v->redoEdit()) setRunning(false);
}

void BinaryComparePage::openFindBar(bool showReplace)
{
    if (busy()) return;
    ui_.searchBar->setTargetLeft(activeHexView() != ui_.rightHexEdit);
    ui_.searchBar->open(showReplace);
}

void BinaryComparePage::findNext()
{
    if (runner_->searchPattern().isEmpty() || !runner_->hasSearchResult()) {
        if (!ui_.searchBar->patternText().trimmed().isEmpty()) beginSearch(false, false);
        else openFindBar(false);
        return;
    }
    beginSearch(true, false);
}

void BinaryComparePage::findPrevious()
{
    if (runner_->searchPattern().isEmpty() || !runner_->hasSearchResult()) {
        if (!ui_.searchBar->patternText().trimmed().isEmpty()) beginSearch(false, true);
        else openFindBar(false);
        return;
    }
    beginSearch(true, true);
}

void BinaryComparePage::beginSearch(bool repeat, bool backwards, std::optional<bool> forcedTargetLeft)
{
    if (busy()) return;
    if (!forcedTargetLeft.has_value()) {
        bothSideSearchFallbackActive_ = false;
    }
    if (runner_->lastLeftPath().isEmpty() || runner_->lastRightPath().isEmpty()) {
        ui_.searchBar->setStatusMessage(i18n::tr("请先完成一次比对后再搜索"), true);
        ui_.statusLabel->setText(i18n::tr("请先完成一次比对，再搜索指定范围。"));
        return;
    }
    BinaryCompareRunner::SearchLaunchParams sp;
    QString statusMsg;
    bool reachedBoundary = false;
    if (!BinaryPatchAndExportController::prepareSearchLaunch(
            ui_.searchBar, ui_.leftHexEdit, ui_.rightHexEdit, runner_,
            repeat, backwards, &sp, &statusMsg, &reachedBoundary, forcedTargetLeft)) {
        if (reachedBoundary && ui_.searchBar->targetMode() == HexSearchBar::TargetMode::Both
            && !bothSideSearchFallbackActive_) {
            const bool otherSideLeft = !runner_->searchTargetLeft();
            bothSideSearchFallbackActive_ = true;
            beginSearch(false, backwards, otherSideLeft);
            return;
        }
        if (!statusMsg.isEmpty()) ui_.statusLabel->setText(statusMsg);
        if (reachedBoundary) setRunning(false);
        return;
    }
    ui_.progressBar->setValue(0);
    ui_.searchBar->setStatusMessage(i18n::tr("搜索中..."));
    ui_.statusLabel->setText((backwards ? i18n::tr("正在反向搜索") : i18n::tr("正在搜索"))
                             + (runner_->searchTargetLeft() ? i18n::tr("左侧 A：") : i18n::tr("右侧 B："))
                             + runner_->searchDescription());
    runner_->startSearchTask(sp);
    setRunning(true);
}

void BinaryComparePage::replaceSearchResult()
{
    if (!runner_->hasSearchResult() || runner_->searchPattern().isEmpty() || busy()) return;
    if (isSideReadOnly(!runner_->searchTargetLeft())) {
        ui_.searchBar->setStatusMessage(i18n::tr("目标侧已设为只读锁定，无法替换"), true);
        return;
    }
    if (BinaryPatchAndExportController::replaceCurrentMatch(
            ui_.searchBar, ui_.leftHexEdit, ui_.rightHexEdit, runner_)) {
        setRunning(false);
    }
}

void BinaryComparePage::replaceAllSearch()
{
    if (!runner_->hasSearchResult() || runner_->searchPattern().isEmpty() || busy()) { openFindBar(true); return; }
    if (isSideReadOnly(!runner_->searchTargetLeft())) {
        ui_.searchBar->setStatusMessage(i18n::tr("目标侧已设为只读锁定，无法全部替换"), true);
        return;
    }
    if (hasUnsavedEdits()) { ui_.searchBar->setStatusMessage(i18n::tr("请先保存或撤销两侧字节修改"), true); return; }
    QByteArray replacement;
    if (!BinaryPatchAndExportController::parseReplaceAllBytes(ui_.searchBar, &replacement)) return;
    const QString sideName = runner_->searchTargetLeft() ? i18n::tr("左侧 A") : i18n::tr("右侧 B");
    if (QMessageBox::question(this, i18n::tr("确认全部替换"),
                              i18n::tr("将在%1的当前比较范围内查找全部非重叠匹配并保存修改；"
                                   "替换内容可以改变文件长度。此操作不进入编辑撤销栈；取消或失败不会修改原文件。是否继续？").arg(sideName),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    ui_.leftHexEdit->setFileAccessSuspended(true);
    ui_.rightHexEdit->setFileAccessSuspended(true);
    ui_.progressBar->setValue(0);
    ui_.statusLabel->setText(i18n::tr("正在全部替换 ") + sideName + i18n::tr("..."));
    recompareAfterReplace_ = false;
    runner_->startReplaceAllTask(replacement, sideName);
    setRunning(true);
}

