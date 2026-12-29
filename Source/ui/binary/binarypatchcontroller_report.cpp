#include "binarypatchcontroller.h"
#include "apptheme.h"
#include "binarypatch.h"
#include "binaryreportdialog.h"
#include "binarysession.h"
#include "diffoverviewwidget.h"
#include "formatutils.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "printbus.h"
#include "i18n.h"

#include <QAction>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTemporaryDir>
#include <QWidget>

#include <algorithm>
#include <limits>


void BinaryPatchAndExportController::applyBinaryRefresh(HexViewWidget* leftHex,
                                                        HexViewWidget* rightHex,
                                                        HexInspectorBar* inspectorBar,
                                                        DiffOverviewWidget* diffOverview,
                                                        const QString& pathA,
                                                        const QString& pathB,
                                                        quint64 startA,
                                                        quint64 startB,
                                                        quint64 compareLength,
                                                        int lineBytes,
                                                        bool autoCompare,
                                                        QString* statusOut,
                                                        bool* shouldStartCompareOut)
{
    const bool validA = QFileInfo(pathA).exists() && QFileInfo(pathA).isFile();
    const bool validB = QFileInfo(pathB).exists() && QFileInfo(pathB).isFile();
    if (validA) leftHex->setFiles(pathA, validB ? pathB : QString(), startA, startB, compareLength);
    else leftHex->clearView();
    if (validB) rightHex->setFiles(pathB, validA ? pathA : QString(), startB, startA, compareLength);
    else rightHex->clearView();
    leftHex->setLineBytes(lineBytes);
    rightHex->setLineBytes(lineBytes);
    if (!autoCompare && validA && leftHex->availableLogicalBytes() > 0) {
        leftHex->selectLogicalOffset(0);
        inspectorBar->updateFromView(leftHex, false);
    } else if (!autoCompare && validB && rightHex->availableLogicalBytes() > 0) {
        rightHex->selectLogicalOffset(0);
        inspectorBar->updateFromView(rightHex, true);
    } else {
        inspectorBar->reset();
    }
    diffOverview->setViewport(0, (std::max)(leftHex->visibleByteCount(), rightHex->visibleByteCount()));
    if (shouldStartCompareOut) *shouldStartCompareOut = (validA && validB && autoCompare);
    if (statusOut) {
        *statusOut = (validA && validB) ? i18n::tr("左右文件已载入，等待比较。")
            : (validA ? i18n::tr("已载入左侧文件，等待右侧文件。")
                      : (validB ? i18n::tr("已载入右侧文件，等待左侧文件。")
                                : i18n::tr("请选择左右两个二进制文件")));
    }
}

void BinaryPatchAndExportController::wireHexViewSync(QWidget* page,
                                                     HexViewWidget* leftHex,
                                                     HexViewWidget* rightHex,
                                                     HexInspectorBar* inspectorBar,
                                                     DiffOverviewWidget* diffOverview,
                                                     BinaryCompareRunner* runner,
                                                     bool* synchronizingScroll,
                                                     const std::function<void(int)>& onFontZoom,
                                                     const std::function<void()>& onEdited,
                                                     const std::function<void()>& onCopyLtoR,
                                                     const std::function<void()>& onCopyRtoL,
                                                     const std::function<void()>& onEditStateChanged,
                                                     const std::function<void()>& onBookmarkEnabledSync)
{
    if (inspectorBar) {
        inspectorBar->bindViews(leftHex, rightHex);
        inspectorBar->setOffsetMapper([runner](bool fromRight, quint64 off) {
            return fromRight ? runner->mapBtoA(off) : runner->mapAtoB(off);
        });
    }
    QObject::connect(leftHex, &HexViewWidget::fontZoomRequested, page, [onFontZoom](int d) { if (onFontZoom) onFontZoom(d); });
    QObject::connect(rightHex, &HexViewWidget::fontZoomRequested, page, [onFontZoom](int d) { if (onFontZoom) onFontZoom(d); });
    QObject::connect(leftHex, &HexViewWidget::contentsEdited, page, [onEdited, inspectorBar, leftHex]() {
        if (onEdited) onEdited();
        inspectorBar->updateFromView(leftHex, false);
    });
    QObject::connect(rightHex, &HexViewWidget::contentsEdited, page, [onEdited, inspectorBar, rightHex]() {
        if (onEdited) onEdited();
        inspectorBar->updateFromView(rightHex, true);
    });
    QObject::connect(leftHex, &HexViewWidget::copyToOtherRequested, page, [onCopyLtoR]() { if (onCopyLtoR) onCopyLtoR(); });
    QObject::connect(rightHex, &HexViewWidget::copyToOtherRequested, page, [onCopyRtoL]() { if (onCopyRtoL) onCopyRtoL(); });
    QObject::connect(leftHex, &HexViewWidget::editStateChanged, page, [onEditStateChanged](bool) { if (onEditStateChanged) onEditStateChanged(); });
    QObject::connect(rightHex, &HexViewWidget::editStateChanged, page, [onEditStateChanged](bool) { if (onEditStateChanged) onEditStateChanged(); });
    QObject::connect(leftHex, &HexViewWidget::firstOffsetChanged, page,
                     [leftHex, rightHex, diffOverview, runner, synchronizingScroll, onBookmarkEnabledSync](quint64 logicalOffset) {
        if (*synchronizingScroll) return;
        *synchronizingScroll = true;
        if (leftHex->hasAlignmentGaps()) rightHex->setFirstVisualLine(leftHex->firstVisualLine());
        else rightHex->setFirstOffset(runner->mapAtoB(logicalOffset));
        *synchronizingScroll = false;
        diffOverview->setViewport(logicalOffset, leftHex->visibleByteCount());
        runner->setCurrentLogicalOffset(logicalOffset);
        if (onBookmarkEnabledSync) onBookmarkEnabledSync();
    });
    QObject::connect(rightHex, &HexViewWidget::firstOffsetChanged, page,
                     [leftHex, rightHex, diffOverview, runner, synchronizingScroll, onBookmarkEnabledSync](quint64 logicalOffset) {
        if (*synchronizingScroll) return;
        const quint64 leftOff = runner->mapBtoA(logicalOffset);
        *synchronizingScroll = true;
        if (rightHex->hasAlignmentGaps()) leftHex->setFirstVisualLine(rightHex->firstVisualLine());
        else leftHex->setFirstOffset(leftOff);
        *synchronizingScroll = false;
        diffOverview->setViewport(leftHex->firstOffset(), rightHex->visibleByteCount());
        runner->setCurrentLogicalOffset(leftHex->firstOffset());
        if (onBookmarkEnabledSync) onBookmarkEnabledSync();
    });
    QObject::connect(leftHex, &HexViewWidget::selectionChanged, page,
                     [leftHex, inspectorBar, runner, onBookmarkEnabledSync](quint64 logicalOffset, quint64) {
        runner->setCurrentLogicalOffset(logicalOffset);
        if (onBookmarkEnabledSync) onBookmarkEnabledSync();
        inspectorBar->updateFromView(leftHex, false);
    });
    QObject::connect(rightHex, &HexViewWidget::selectionChanged, page,
                     [rightHex, inspectorBar, runner, onBookmarkEnabledSync](quint64 logicalOffset, quint64) {
        runner->setCurrentLogicalOffset(runner->mapBtoA(logicalOffset));
        if (onBookmarkEnabledSync) onBookmarkEnabledSync();
        inspectorBar->updateFromView(rightHex, true);
    });
}

void BinaryPatchAndExportController::updateDiffOverviewAndHexRanges(DiffOverviewWidget* diffOverview,
                                                                      HexViewWidget* leftHex,
                                                                      HexViewWidget* rightHex,
                                                                      QAction* diffsOnlyAction,
                                                                      const BinaryCompareRunner* runner)
{
    QVector<QPair<quint64, quint64> > leftRanges;
    QVector<QPair<quint64, quint64> > rightRanges;
    const auto& diffs = runner->differences();
    const auto& opts = runner->lastOptions();
    leftRanges.reserve(diffs.size());
    rightRanges.reserve(diffs.size());
    for (int i = 0; i < diffs.size(); ++i) {
        const auto& d = diffs.at(i);
        if (d.offsetA >= opts.startOffsetA && d.lengthA > 0) leftRanges.append(qMakePair(d.offsetA - opts.startOffsetA, d.lengthA));
        if (d.offsetB >= opts.startOffsetB && d.lengthB > 0) rightRanges.append(qMakePair(d.offsetB - opts.startOffsetB, d.lengthB));
    }
    leftHex->setDifferenceRanges(leftRanges);
    rightHex->setDifferenceRanges(rightRanges);
    leftHex->setAlignmentRanges(diffs, opts.startOffsetA, opts.startOffsetB, false);
    rightHex->setAlignmentRanges(diffs, opts.startOffsetA, opts.startOffsetB, true);
    diffsOnlyAction->setEnabled(!leftRanges.isEmpty() || !rightRanges.isEmpty());
    if (leftRanges.isEmpty() && rightRanges.isEmpty()) diffsOnlyAction->setChecked(false);
    Q_UNUSED(diffOverview);
}

QString BinaryPatchAndExportController::applyShowBytes(DiffOverviewWidget* diffOverview,
                                                       HexViewWidget* leftHex,
                                                       HexViewWidget* rightHex,
                                                       BinaryCompareRunner* runner,
                                                       bool* synchronizingScroll,
                                                       int lineBytes,
                                                       const bincompare::DifferenceRange& range)
{
    const auto& opts = runner->lastOptions();
    const quint64 logicalA = range.offsetA >= opts.startOffsetA ? range.offsetA - opts.startOffsetA : 0;
    const quint64 logicalB = range.offsetB >= opts.startOffsetB ? range.offsetB - opts.startOffsetB : 0;
    runner->recordLogicalOffset(logicalA);
    leftHex->setLineBytes(lineBytes);
    rightHex->setLineBytes(lineBytes);
    leftHex->setCurrentRange(logicalA, range.lengthA);
    rightHex->setCurrentRange(logicalB, range.lengthB);
    leftHex->setSearchRange(0, 0);
    rightHex->setSearchRange(0, 0);
    *synchronizingScroll = true;
    leftHex->scrollOffset(logicalA);
    if (leftHex->hasAlignmentGaps()) rightHex->setFirstVisualLine(leftHex->firstVisualLine());
    else rightHex->scrollOffset(logicalB);
    *synchronizingScroll = false;
    diffOverview->setViewport(leftHex->firstOffset(), leftHex->visibleByteCount());
    const quint64 lineNumber = (logicalA / static_cast<quint64>(lineBytes)) + 1;
    return i18n::tr("差异：第 ") + QString::number(lineNumber)
        + i18n::tr(" 行 · A ") + BinaryCompareRunner::formatHexOffset(range.offsetA)
        + i18n::tr(" · B ") + BinaryCompareRunner::formatHexOffset(range.offsetB)
        + i18n::tr(" · ") + formatutils::formatBytes(range.lengthA, formatutils::ByteUnitStyle::Short)
        + i18n::tr(" / ") + formatutils::formatBytes(range.lengthB, formatutils::ByteUnitStyle::Short);
}

void BinaryPatchAndExportController::applyShowOffset(DiffOverviewWidget* diffOverview,
                                                     HexViewWidget* leftHex,
                                                     HexViewWidget* rightHex,
                                                     BinaryCompareRunner* runner,
                                                     bool* synchronizingScroll,
                                                     int lineBytes,
                                                     quint64 logicalOffset,
                                                     bool highlightLeft,
                                                     bool highlightRight,
                                                     quint64 highlightOffset,
                                                     quint64 highlightLength,
                                                     quint64 currentLength)
{
    runner->recordLogicalOffset(logicalOffset);
    const quint64 leftLogical = highlightRight ? runner->mapBtoA(logicalOffset) : logicalOffset;
    const quint64 rightLogical = highlightRight ? logicalOffset : runner->mapAtoB(logicalOffset);
    leftHex->setLineBytes(lineBytes);
    rightHex->setLineBytes(lineBytes);
    leftHex->setCurrentRange(leftLogical, currentLength);
    rightHex->setCurrentRange(rightLogical, currentLength);
    leftHex->setSearchRange(highlightLeft ? highlightOffset : 0, highlightLeft ? highlightLength : 0);
    rightHex->setSearchRange(highlightRight ? highlightOffset : 0, highlightRight ? highlightLength : 0);
    *synchronizingScroll = true;
    leftHex->scrollOffset(leftLogical);
    if (leftHex->hasAlignmentGaps()) rightHex->setFirstVisualLine(leftHex->firstVisualLine());
    else rightHex->scrollOffset(rightLogical);
    *synchronizingScroll = false;
    diffOverview->setViewport(leftHex->firstOffset(), leftHex->visibleByteCount());
}

void BinaryPatchAndExportController::syncBookmarksToViews(DiffOverviewWidget* diffOverview,
                                                          HexViewWidget* leftHex,
                                                          HexViewWidget* rightHex,
                                                          const BinaryCompareRunner* runner)
{
    const auto& marks = runner->bookmarks();
    diffOverview->setBookmarks(marks);
    if (leftHex) leftHex->setBookmarks(marks);
    if (rightHex) {
        QVector<quint64> rightMarks;
        rightMarks.reserve(marks.size());
        for (quint64 leftOff : marks) rightMarks.append(runner->mapAtoB(leftOff));
        rightHex->setBookmarks(rightMarks);
    }
}

bool BinaryPatchAndExportController::toggleBookmarkAtActiveSelection(HexViewWidget* activeHex,
                                                                     HexViewWidget* leftHex,
                                                                     HexViewWidget* rightHex,
                                                                     BinaryCompareRunner* runner,
                                                                     QString* statusOut)
{
    quint64 target = runner->currentLogicalOffset();
    bool hasTarget = runner->hasCurrentLogicalOffset();
    if (activeHex && activeHex->hasSelection()) {
        target = (activeHex == rightHex) ? runner->mapBtoA(activeHex->selectedLogicalOffset()) : activeHex->selectedLogicalOffset();
        hasTarget = true;
    } else if (leftHex->hasSelection()) {
        target = leftHex->selectedLogicalOffset();
        hasTarget = true;
    } else if (rightHex->hasSelection()) {
        target = runner->mapBtoA(rightHex->selectedLogicalOffset());
        hasTarget = true;
    }
    if (!hasTarget) return false;
    const bool added = runner->toggleBookmark(target);
    if (statusOut) {
        *statusOut = (added ? i18n::tr("已添加书签：逻辑偏移 ") : i18n::tr("已删除书签：逻辑偏移 "))
            + BinaryCompareRunner::formatHexOffset(target);
    }
    return true;
}

bool BinaryPatchAndExportController::jumpToBookmark(bool next,
                                                    DiffOverviewWidget* diffOverview,
                                                    HexViewWidget* leftHex,
                                                    HexViewWidget* rightHex,
                                                    BinaryCompareRunner* runner,
                                                    const std::function<void(quint64)>& showOffsetFn,
                                                    QString* statusOut)
{
    quint64 target = 0;
    const bool found = next ? runner->nextBookmark(&target) : runner->prevBookmark(&target);
    if (!found) return false;
    Q_UNUSED(diffOverview);
    if (showOffsetFn) showOffsetFn(target);
    {
        const QSignalBlocker blockRight(rightHex);
        rightHex->selectLogicalOffset(runner->mapAtoB(target));
    }
    leftHex->selectLogicalOffset(target);
    runner->setCurrentLogicalOffset(target);
    if (statusOut) *statusOut = i18n::tr("书签：逻辑偏移 ") + BinaryCompareRunner::formatHexOffset(target);
    return true;
}

bool BinaryPatchAndExportController::exportBinaryPatchTo(const QString& leftPath,
                                                         const QString& rightPath,
                                                         const QString& patchPath,
                                                         QString* error)
{
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        if (error) *error = i18n::tr("请先选择左右两个二进制文件。");
        return false;
    }
    const binpatch::BuildPatchResult built = binpatch::buildBinaryPatch(leftPath, rightPath);
    if (!built.ok) {
        if (error) *error = built.error;
        return false;
    }
    return binpatch::saveBinaryPatch(patchPath, built.patch, error);
}

bool BinaryPatchAndExportController::applyBinaryPatchFile(const QString& targetPath,
                                                          const QString& patchPath,
                                                          bool reverse,
                                                          int* appliedChunksOut,
                                                          QString* error)
{
    binpatch::BinaryPatch patch;
    if (!binpatch::loadBinaryPatch(patchPath, &patch, error)) {
        return false;
    }
    const binpatch::ApplyPatchResult res = binpatch::applyBinaryPatchToFile(
        targetPath, patch, reverse, false);
    if (!res.ok) {
        if (error) *error = res.error;
        return false;
    }
    if (appliedChunksOut) *appliedChunksOut = res.appliedChunks;
    return true;
}

bool BinaryPatchAndExportController::confirmApplyBinaryPatch(QWidget* parent,
                                                             const QString& leftPath,
                                                             const QString& rightPath,
                                                             QString* patchPathOut,
                                                             bool* targetRightOut)
{
    const QString patchPath = QFileDialog::getOpenFileName(
        parent, i18n::tr("选择二进制补丁文件"), QString(),
        i18n::tr("Compare 二进制补丁 (*.bfcpatch);;所有文件 (*.*)"));
    if (patchPath.isEmpty()) return false;

    binpatch::BinaryPatch patch;
    QString err;
    if (!binpatch::loadBinaryPatch(patchPath, &patch, &err)) {
        QMessageBox::warning(parent, i18n::tr("读取补丁失败"), err);
        return false;
    }
    const QString targetPath = !leftPath.isEmpty() ? leftPath : rightPath;
    const binpatch::ApplyPatchResult dry = binpatch::applyBinaryPatchToFile(
        targetPath, patch, false, true);
    if (!dry.ok) {
        QMessageBox::warning(parent, i18n::tr("补丁预检未通过"), dry.error);
        return false;
    }
    const QMessageBox::StandardButton ans = QMessageBox::question(
        parent,
        i18n::tr("确认应用二进制补丁"),
        i18n::tr("校验通过：将把 %1 个差异字节段安全写入：\n%2\n\n是否继续？")
            .arg(dry.appliedChunks)
            .arg(QDir::toNativeSeparators(targetPath)),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (ans != QMessageBox::Yes) return false;
    if (patchPathOut) *patchPathOut = patchPath;
    if (targetRightOut) *targetRightOut = leftPath.isEmpty();
    return true;
}

void BinaryPatchAndExportController::showReportDialog(QWidget* parent,
                                                      const binaryreport::Data& data,
                                                      const std::function<void(int)>& onDiffActivated)
{
    auto* dialog = new BinaryReportDialog(data, parent);
    QObject::connect(dialog, &BinaryReportDialog::differenceActivated, parent,
                     [dialog, onDiffActivated](int index) {
                         if (onDiffActivated) onDiffActivated(index);
                         dialog->close();
                     });
    dialog->show();
    apptheme::applyWindowFrame(dialog, apptheme::isDark());
}

bool BinaryPatchAndExportController::promptExportReport(QWidget* parent,
                                                        const binaryreport::Data& data,
                                                        QString* savedPathOut)
{
    QString selectedFilter;
    QString path = QFileDialog::getSaveFileName(
        parent, i18n::tr("导出差异报告"),
        QStringLiteral("Compare_Difference_Report.html"),
        i18n::tr("HTML 报告 (*.html);;JSON 报告 (*.json);;CSV 报告 (*.csv)"),
        &selectedFilter);
    if (path.isEmpty()) return false;

    QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QLatin1String("html") && suffix != QLatin1String("json") && suffix != QLatin1String("csv")) {
        suffix = selectedFilter.startsWith(QStringLiteral("JSON")) ? QStringLiteral("json")
            : (selectedFilter.startsWith(QStringLiteral("CSV")) ? QStringLiteral("csv") : QStringLiteral("html"));
        path += QLatin1Char('.') + suffix;
    }

    QString error;
    bool saved = false;
    if (suffix == QLatin1String("json")) {
        saved = binaryreport::saveJson(path, data, &error);
    } else if (suffix == QLatin1String("csv")) {
        saved = binaryreport::saveCsv(path, data, &error);
    } else {
        saved = binaryreport::saveHtml(path, data, &error);
    }
    if (!saved) {
        QMessageBox::warning(parent, i18n::tr("导出失败"), error);
        return false;
    }
    if (savedPathOut) *savedPathOut = path;
    return true;
}

void BinaryPatchAndExportController::printPreview(QWidget* parent,
                                                  const binaryreport::Data& data)
{
    printbus::PrintJob job;
    job.title = i18n::tr("二进制差异报告");
    job.html = binaryreport::buildHtml(data);
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    printbus::preview(parent, job);
}

bool BinaryPatchAndExportController::promptExportPdf(QWidget* parent,
                                                     const binaryreport::Data& data,
                                                     QString* savedPathOut)
{
    printbus::PrintJob job;
    job.title = i18n::tr("二进制差异报告");
    job.html = binaryreport::buildHtml(data);
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    return printbus::promptExportPdf(parent, job, savedPathOut);
}

bool BinaryPatchAndExportController::exportPdfReport(const binaryreport::Data& data,
                                                     const QString& path,
                                                     QString* error)
{
    printbus::PrintJob job;
    job.title = i18n::tr("二进制差异报告");
    job.html = binaryreport::buildHtml(data);
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    return printbus::exportPdf(job, path, error);
}
