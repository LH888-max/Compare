#include "binarycomparepage.h"
#include "apptheme.h"
#include "asynctaskhost.h"
#include "binarysession.h"
#include "comparesession.h"
#include "diffoverviewwidget.h"
#include "filecomparer.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "responsivecommandbar.h"

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include "settingsstore.h"
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyle>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace {

inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}

const qint64 kBinaryProgressMs = 150;
const quint64 kBinaryRecompareLimit = 4ull * 1024ull * 1024ull;

} // namespace

void BinaryComparePage::refreshBinary(bool autoCompare)
{
    if (busy()) return;

    const QString pathA = leftFileEdit_->text().trimmed();
    const QString pathB = rightFileEdit_->text().trimmed();
    const QFileInfo infoA(pathA);
    const QFileInfo infoB(pathB);
    const bool validA = infoA.exists() && infoA.isFile();
    const bool validB = infoB.exists() && infoB.isFile();

    binaryResultStale_ = true;
    lastReportStatus_ = binaryreport::Running;
    lastLeftPath_.clear();
    lastRightPath_.clear();
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    differences_.clear();
    lastOverviewBins_.clear();
    diffOverview_->clearDifferences();
    differencesOnlyAction_->setChecked(false);
    differencesOnlyAction_->setEnabled(false);
    progressBar_->setValue(0);
    updateLabels(0, 0, 0);

    const quint64 startA = leftStartEdit_->text().trimmed().toULongLong();
    const quint64 startB = rightStartEdit_->text().trimmed().toULongLong();
    const quint64 compareLength = compareLengthEdit_->text().trimmed().toULongLong();
    const int lineBytes = effectiveLineBytes();
    if (validA) {
        leftHexEdit_->setFiles(pathA, validB ? pathB : QString(),
                               startA, startB, compareLength);
    } else {
        leftHexEdit_->clearView();
    }
    if (validB) {
        rightHexEdit_->setFiles(pathB, validA ? pathA : QString(),
                                startB, startA, compareLength);
    } else {
        rightHexEdit_->clearView();
    }
    leftHexEdit_->setLineBytes(lineBytes);
    rightHexEdit_->setLineBytes(lineBytes);
    if (!autoCompare && validA && leftHexEdit_->availableLogicalBytes() > 0) {
        leftHexEdit_->selectLogicalOffset(0);
        inspectorBar_->updateFromView(leftHexEdit_, false);
    } else if (!autoCompare && validB && rightHexEdit_->availableLogicalBytes() > 0) {
        rightHexEdit_->selectLogicalOffset(0);
        inspectorBar_->updateFromView(rightHexEdit_, true);
    } else {
        inspectorBar_->reset();
    }
    diffOverview_->setViewport(0, (std::max)(leftHexEdit_->visibleByteCount(),
                                             rightHexEdit_->visibleByteCount()));

    if (validA && validB && autoCompare) {
        startCompare();
        return;
    }

    if (validA && validB) {
        statusLabel_->setText(text("左右文件已载入，等待比较。"));
    } else if (validA) {
        statusLabel_->setText(text("已载入左侧文件，等待右侧文件。"));
    } else if (validB) {
        statusLabel_->setText(text("已载入右侧文件，等待左侧文件。"));
    } else {
        statusLabel_->setText(text("请选择左右两个二进制文件"));
    }
    setRunning(false);
    emit autoSessionRequested();
}

void BinaryComparePage::startCompare()
{
    if (busy()) {
        QMessageBox::warning(this, text("任务正在运行"), text("请等待当前比对或搜索任务结束。"));
        return;
    }
    const bool dynamicRecomparePending = recompareTimer_->isActive();
    recompareTimer_->stop();
    const auto restoreDynamicRecompare = [this, dynamicRecomparePending]() {
        if (dynamicRecomparePending) {
            recompareTimer_->start();
        }
    };
    if (hasUnsavedEdits()
            && QMessageBox::question(this,
                                     text("放弃未保存修改"),
                                     text("重新比对会放弃尚未保存的字节修改，是否继续？"),
                                     QMessageBox::Yes | QMessageBox::No,
                                     QMessageBox::No) != QMessageBox::Yes) {
        restoreDynamicRecompare();
        return;
    }
    const QString pathA = leftFileEdit_->text().trimmed();
    const QString pathB = rightFileEdit_->text().trimmed();
    if (pathA.isEmpty() || pathB.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件"), text("请先选择左侧文件 A 和右侧文件 B。"));
        restoreDynamicRecompare();
        return;
    }
    const QFileInfo infoA(pathA);
    const QFileInfo infoB(pathB);
    if (!infoA.exists() || !infoA.isFile()) {
        QMessageBox::warning(this, text("文件 A 无效"), text("左侧文件 A 不存在或不是普通文件。"));
        restoreDynamicRecompare();
        return;
    }
    if (!infoB.exists() || !infoB.isFile()) {
        QMessageBox::warning(this, text("文件 B 无效"), text("右侧文件 B 不存在或不是普通文件。"));
        restoreDynamicRecompare();
        return;
    }
    bincompare::CompareOptions options;
    QString error;
    if (!buildCompareOptions(&options, &error)) {
        QMessageBox::warning(this, text("参数无效"), error);
        restoreDynamicRecompare();
        return;
    }

    recompareTimer_->stop();
    delete recompareTempDir_;
    recompareTempDir_ = nullptr;
    binaryResultStale_ = false;
    binaryUsesEdits_ = false;

    lastOptions_ = options;
    lastLeftPath_ = pathA;
    lastRightPath_ = pathB;
    lastModifiedA_ = infoA.lastModified();
    lastModifiedB_ = infoB.lastModified();
    lastReportStatus_ = binaryreport::Running;
    lastSizeA_ = static_cast<quint64>(infoA.size());
    lastSizeB_ = static_cast<quint64>(infoB.size());
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    lastProgressMs_ = -1;
    lastSizeDifferent_ = false;
    lastMaxDifferencesReached_ = false;
    lastReportError_.clear();
    searchPattern_.clear();
    searchMask_.clear();
    searchPath_.clear();
    searchDescription_.clear();
    hasSearchResult_ = false;
    differences_.clear();
    lastOverviewBins_.clear();
    diffOverview_->clearDifferences();
    diffOverview_->clearBookmarks();
    differencesOnlyAction_->setChecked(false);
    differencesOnlyAction_->setEnabled(false);
    if (!restoreBookmarks_) {
        bookmarks_.clear();
    }
    restoreBookmarks_ = false;
    syncBookmarksToViews();
    hasCurrentLogicalOffset_ = false;
    leftHexEdit_->setFiles(pathA, pathB, options.startOffsetA, options.startOffsetB, options.compareLength);
    rightHexEdit_->setFiles(pathB, pathA, options.startOffsetB, options.startOffsetA, options.compareLength);
    leftHexEdit_->setLineBytes(effectiveLineBytes());
    rightHexEdit_->setLineBytes(effectiveLineBytes());
    diffOverview_->setViewport(0, leftHexEdit_->visibleByteCount());

    progressBar_->setValue(0);
    timer_.restart();
    updateLabels(0, 0, 0);
    progressBar_->setFormat(text("比较中 %p%"));
    progressBar_->setToolTip(progressBar_->format());
    statusLabel_->setText(text("正在比较文件，请勿关闭窗口"));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    emit autoSessionRequested();

    launchCompareTask(pathA, pathB);
}

void BinaryComparePage::launchCompareTask(const QString& pathA, const QString& pathB)
{
    struct BinaryRunPayload {
        bincompare::CompareResult result;
        QVector<bincompare::DifferenceRange> differences;
        QVector<quint8> overviewBins;
    };
    auto payload = std::make_shared<BinaryRunPayload>();
    const bincompare::CompareOptions options = lastOptions_;
    compareTaskHost_->start(
        [this, pathA, pathB, options, payload](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const QByteArray pathAUtf8 = pathA.toUtf8();
            const QByteArray pathBUtf8 = pathB.toUtf8();
            payload->result = bincompare::compareFiles(
                pathAUtf8.constData(),
                pathBUtf8.constData(),
                options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [this, &canceled](const bincompare::CompareProgress& progress) {
                    if (canceled.load(std::memory_order_acquire)) return;
                    const quint64 totalBytes = progress.totalBytes;
                    const quint64 bytesCompared = progress.bytesCompared;
                    const quint64 differencesFound = progress.differencesFound;
                    QMetaObject::invokeMethod(
                        this,
                        [this, totalBytes, bytesCompared, differencesFound]() {
                            if (compareTaskHost_ && compareTaskHost_->isRunning()
                                && !compareTaskHost_->isCancelRequested()) {
                                updateCompareProgress(totalBytes, bytesCompared, differencesFound);
                            }
                        },
                        Qt::QueuedConnection);
                });
            payload->differences.reserve(static_cast<int>(payload->result.differences.size()));
            for (const auto& d : payload->result.differences) {
                payload->differences.push_back(d);
            }
            payload->overviewBins.reserve(static_cast<int>(payload->result.overviewBins.size()));
            for (std::uint8_t b : payload->result.overviewBins) {
                payload->overviewBins.push_back(static_cast<quint8>(b));
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = QString::fromUtf8(payload->result.error.c_str());
            if (out.error.isEmpty()) out.error = text("比较过程中发生未知错误");
            return out;
        },
        [this, payload](const comparetask::AsyncTaskOutcome& out) {
            lastOverviewBins_ = payload->overviewBins;
            if (out.canceled || payload->result.canceled) {
                compareCanceled(payload->result.totalBytes,
                                payload->result.bytesCompared,
                                payload->differences);
            } else if (!out.ok || !payload->result.ok) {
                compareFailed(out.error,
                              payload->result.totalBytes,
                              payload->result.bytesCompared,
                              payload->differences);
            } else {
                compareCompleted(payload->result.totalBytes,
                                 payload->result.bytesCompared,
                                 payload->result.equal,
                                 payload->result.sizeDifferent,
                                 payload->result.maxDifferencesReached,
                                 payload->differences);
            }
            delete recompareTempDir_;
            recompareTempDir_ = nullptr;
            emit busyChanged();
        });
    setRunning(true);
}

void BinaryComparePage::invalidateEdit()
{
    binaryResultStale_ = true;
    binaryUsesEdits_ = false;
    lastReportStatus_ = binaryreport::Running;
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    lastProgressMs_ = -1;
    lastSizeDifferent_ = false;
    lastMaxDifferencesReached_ = false;
    lastReportError_.clear();
    const quint64 leftOffset = leftHexEdit_->firstOffset();
    const quint64 rightOffset = rightHexEdit_->firstOffset();
    differences_.clear();
    lastOverviewBins_.clear();
    diffOverview_->clearDifferences();
    differencesOnlyAction_->setChecked(false);
    leftHexEdit_->clearAlignmentRanges();
    rightHexEdit_->clearAlignmentRanges();
    updateHexDiffs();
    leftHexEdit_->setFirstOffset(leftOffset);
    rightHexEdit_->setFirstOffset(rightOffset);
    leftHexEdit_->setCurrentRange(0, 0);
    rightHexEdit_->setCurrentRange(0, 0);
    hasSearchResult_ = false;
    searchSnapDir_.reset();
    searchSnapPath_.clear();
    hasCurrentLogicalOffset_ = false;
    progressBar_->setValue(0);
    comparedLabel_->setText(text("-"));
    speedLabel_->setText(text("-"));
    diffCountLabel_->setText(text("0"));
    elapsedLabel_->setText(text("0 s"));
    setRunning(false);
}

void BinaryComparePage::binaryContentEdited()
{
    if (busy()) return;

    recompareTimer_->stop();
    invalidateEdit();

    if (leftFileEdit_->text().trimmed() != lastLeftPath_
            || rightFileEdit_->text().trimmed() != lastRightPath_) {
        statusLabel_->setText(text("字节已修改，旧差异已失效；文件路径也已改变，请先保存修改，再按 F5 使用当前路径重新比较。"));
        return;
    }

    const quint64 leftSize = leftHexEdit_->logicalFileSize();
    const quint64 rightSize = rightHexEdit_->logicalFileSize();
    if (leftSize > kBinaryRecompareLimit
            || rightSize > kBinaryRecompareLimit - leftSize) {
        statusLabel_->setText(text("字节已修改，旧差异已失效；左右未保存内容合计超过 4 MiB，不自动重比。请先保存修改，再按 F5 重新比较。"));
        return;
    }

    statusLabel_->setText(text("字节已修改，旧差异已失效；将在停止输入 350 ms 后动态重新比较未保存内容…"));
    recompareTimer_->start();
}

void BinaryComparePage::startRecompare()
{
    if (!binaryResultStale_ || busy()) return;

    const QString pathA = leftFileEdit_->text().trimmed();
    const QString pathB = rightFileEdit_->text().trimmed();
    if (pathA != lastLeftPath_ || pathB != lastRightPath_
            || !QFileInfo(pathA).isFile() || !QFileInfo(pathB).isFile()) {
        statusLabel_->setText(text("无法动态重比：原始文件路径已改变或文件不可用。请先保存可保留的修改，再按 F5 重新比较。"));
        return;
    }

    const quint64 leftSize = leftHexEdit_->logicalFileSize();
    const quint64 rightSize = rightHexEdit_->logicalFileSize();
    if (leftSize > kBinaryRecompareLimit
            || rightSize > kBinaryRecompareLimit - leftSize) {
        statusLabel_->setText(text("左右未保存内容合计超过 4 MiB，无法动态重比。请先保存修改，再按 F5 重新比较。"));
        return;
    }

    bincompare::CompareOptions options;
    QString error;
    if (!buildCompareOptions(&options, &error)) {
        statusLabel_->setText(text("无法动态重比：") + error);
        return;
    }

    delete recompareTempDir_;
    recompareTempDir_ = new QTemporaryDir;
    if (!recompareTempDir_->isValid()) {
        const QString temporaryError = recompareTempDir_->errorString();
        delete recompareTempDir_;
        recompareTempDir_ = nullptr;
        statusLabel_->setText(text("无法创建对比临时目录：") + temporaryError);
        return;
    }

    const QString snapshotA = recompareTempDir_->filePath(QStringLiteral("left.bin"));
    const QString snapshotB = recompareTempDir_->filePath(QStringLiteral("right.bin"));
    if (!leftHexEdit_->writeSnapshot(snapshotA, &error)
            || !rightHexEdit_->writeSnapshot(snapshotB, &error)) {
        delete recompareTempDir_;
        recompareTempDir_ = nullptr;
        statusLabel_->setText(text("无法准备对比临时文件：") + error);
        return;
    }

    lastOptions_ = options;
    lastModifiedA_ = QFileInfo(pathA).lastModified();
    lastModifiedB_ = QFileInfo(pathB).lastModified();
    lastSizeA_ = leftSize;
    lastSizeB_ = rightSize;
    lastReportStatus_ = binaryreport::Running;
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    lastProgressMs_ = -1;
    lastSizeDifferent_ = false;
    lastMaxDifferencesReached_ = false;
    lastReportError_.clear();
    binaryUsesEdits_ = hasUnsavedEdits();

    progressBar_->setValue(0);
    timer_.restart();
    updateLabels(0, 0, 0);
    statusLabel_->setText(binaryUsesEdits_
                              ? text("正在动态重新比较当前未保存的二进制内容…")
                              : text("正在动态恢复原文件的二进制比较结果…"));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    launchCompareTask(snapshotA, snapshotB);
}

void BinaryComparePage::cancelTask()
{
    const bool isReplace = replaceTaskHost_ && replaceTaskHost_->isRunning();
    const bool isSearch = searchTaskHost_ && searchTaskHost_->isRunning();
    const bool isCompare = compareTaskHost_ && compareTaskHost_->isRunning();
    if (isCompare) {
        compareTaskHost_->requestCancel();
    } else if (isSearch) {
        searchTaskHost_->requestCancel();
    } else if (isReplace) {
        replaceTaskHost_->requestCancel();
    } else {
        return;
    }

    cancelAction_->setEnabled(false);
    const QString cancelText = isReplace ? text("正在取消全部替换...")
        : (isSearch ? text("正在取消搜索...") : text("正在取消比对..."));
    progressBar_->setFormat(cancelText + text(" %p%"));
    progressBar_->setToolTip(cancelText + text("。已比对 ") + comparedLabel_->text()
                             + text("，耗时 ") + elapsedLabel_->text());
    statusLabel_->setText(cancelText);
}

void BinaryComparePage::swapSides()
{
    if (busy()) return;
    if (hasUnsavedEdits()
        && QMessageBox::question(
               this,
               text("放弃未保存字节修改"),
               text("当前二进制视图包含未保存的字节修改，互换文件将丢失这些修改。是否继续？"),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString path = leftFileEdit_->text();
    leftFileEdit_->setText(rightFileEdit_->text());
    rightFileEdit_->setText(path);

    const QString start = leftStartEdit_->text();
    leftStartEdit_->setText(rightStartEdit_->text());
    rightStartEdit_->setText(start);

    differences_.clear();
    lastOverviewBins_.clear();
    diffOverview_->clearDifferences();
    leftHexEdit_->clearView();
    rightHexEdit_->clearView();
    differencesOnlyAction_->setChecked(false);
    differencesOnlyAction_->setEnabled(false);
    lastLeftPath_.clear();
    lastRightPath_.clear();
    lastReportStatus_ = binaryreport::Running;
    searchPattern_.clear();
    searchMask_.clear();
    searchPath_.clear();
    searchDescription_.clear();
    hasSearchResult_ = false;
    bookmarks_.clear();
    syncBookmarksToViews();
    restoreBookmarks_ = false;
    hasCurrentLogicalOffset_ = false;
    statusLabel_->setText(text("左右文件及起始位置已互换。"));
    setRunning(false);
    emit autoSessionRequested();
    if (!leftFileEdit_->text().trimmed().isEmpty()
        && !rightFileEdit_->text().trimmed().isEmpty()) {
        startCompare();
    }
}

void BinaryComparePage::updateCompareProgress(quint64 totalBytes,
                                              quint64 bytesCompared,
                                              quint64 differencesFound)
{
    lastTotalBytes_ = totalBytes;
    lastBytesCompared_ = bytesCompared;
    const qint64 elapsedMs = timer_.isValid() ? timer_.elapsed() : 0;
    const bool firstVisibleProgress = lastProgressMs_ < 0 && bytesCompared > 0;
    const bool finished = totalBytes > 0 && bytesCompared >= totalBytes;
    if (!firstVisibleProgress && !finished
        && lastProgressMs_ >= 0
        && elapsedMs - lastProgressMs_ < kBinaryProgressMs) {
        return;
    }
    lastProgressMs_ = elapsedMs;
    updateLabels(totalBytes, bytesCompared, differencesFound);
    statusLabel_->setText(text("正在比较文件，请勿关闭窗口"));
    statusLabel_->setToolTip(progressBar_->toolTip());
}

void BinaryComparePage::compareCompleted(quint64 totalBytes,
                                         quint64 bytesCompared,
                                         bool equal,
                                         bool sizeDifferent,
                                         bool maxDifferencesReached,
                                         const QVector<bincompare::DifferenceRange>& differences)
{
    const bool dynamicResult = recompareTempDir_ != nullptr;
    QString dynamicCompletionText;
    binaryResultStale_ = false;
    lastTotalBytes_ = totalBytes;
    lastBytesCompared_ = bytesCompared;
    lastElapsedMs_ = static_cast<quint64>(qMax<qint64>(0, timer_.elapsed()));
    lastSizeDifferent_ = sizeDifferent;
    lastMaxDifferencesReached_ = maxDifferencesReached;
    lastReportError_.clear();
    differences_ = differences;
    updateHexDiffs();
    updateDifferenceOverview(totalBytes);
    syncBookmarksToViews();

    if (equal) {
        lastReportStatus_ = binaryreport::CompletedEqual;
        statusLabel_->setText(text("比对完成：两个文件在指定范围内完全相同。"));
    } else if (maxDifferencesReached && lastOptions_.stopAfterMaxDifferences) {
        lastReportStatus_ = binaryreport::StoppedAtLimit;
        statusLabel_->setText(text("比对提前停止：至少发现并保留前 %1 处差异，后续范围尚未扫描。可关闭“达到保留上限后提前停止”后重新完整扫描。")
                                  .arg(differences_.size()));
    } else if (maxDifferencesReached) {
        lastReportStatus_ = binaryreport::CompletedDifferent;
        statusLabel_->setText(text("比对完成：已扫描全部范围；至少发现 %1 处差异，当前保留前 %2 处。可在高级参数中调整保留上限或导出当前结果。")
                                  .arg(differences_.size())
                                  .arg(differences_.size()));
    } else if (sizeDifferent) {
        lastReportStatus_ = binaryreport::CompletedDifferent;
        statusLabel_->setText(text("比对完成：内容或长度不同，已列出差异段。"));
    } else {
        lastReportStatus_ = binaryreport::CompletedDifferent;
        statusLabel_->setText(text("比对完成：内容不同，已列出差异段。"));
    }
    updateLabels(totalBytes, bytesCompared, static_cast<quint64>(differences.size()));

    if (dynamicResult) {
        statusLabel_->setText((binaryUsesEdits_
                                   ? text("动态重比完成（当前未保存内容）：")
                                   : text("动态重比完成："))
                              + statusLabel_->text());
        dynamicCompletionText = statusLabel_->text();
    }

    setRunning(false);
    if (!differences_.isEmpty() && !dynamicResult) {
        showDifference(0);
        const auto& firstDiff = differences_.first();
        const quint64 logicalA = firstDiff.offsetA >= lastOptions_.startOffsetA
            ? firstDiff.offsetA - lastOptions_.startOffsetA : 0;
        const quint64 logicalB = firstDiff.offsetB >= lastOptions_.startOffsetB
            ? firstDiff.offsetB - lastOptions_.startOffsetB : 0;
        if (logicalA < leftHexEdit_->availableLogicalBytes()) {
            const QSignalBlocker blockRight(rightHexEdit_);
            if (logicalB < rightHexEdit_->availableLogicalBytes()) {
                rightHexEdit_->selectLogicalOffset(logicalB);
            }
            leftHexEdit_->selectLogicalOffset(logicalA);
            inspectorBar_->updateFromView(leftHexEdit_, false);
        }
    } else if (!dynamicResult && leftHexEdit_->hasLoadedFile()
               && leftHexEdit_->availableLogicalBytes() > 0) {
        const QSignalBlocker blockRight(rightHexEdit_);
        if (rightHexEdit_->hasLoadedFile() && rightHexEdit_->availableLogicalBytes() > 0) {
            rightHexEdit_->selectLogicalOffset(0);
        }
        leftHexEdit_->selectLogicalOffset(0);
        inspectorBar_->updateFromView(leftHexEdit_, false);
    }
    if (!dynamicCompletionText.isEmpty()) {
        statusLabel_->setText(dynamicCompletionText);
    }
}

void BinaryComparePage::compareCanceled(quint64 totalBytes,
                                        quint64 bytesCompared,
                                        const QVector<bincompare::DifferenceRange>& differences)
{
    const bool dynamicResult = recompareTempDir_ != nullptr;
    binaryResultStale_ = dynamicResult;
    lastReportStatus_ = binaryreport::Canceled;
    lastTotalBytes_ = totalBytes;
    lastBytesCompared_ = bytesCompared;
    lastElapsedMs_ = static_cast<quint64>(qMax<qint64>(0, timer_.elapsed()));
    lastMaxDifferencesReached_ = false;
    lastReportError_.clear();
    differences_ = differences;
    updateHexDiffs();
    updateDifferenceOverview(totalBytes);
    syncBookmarksToViews();
    updateLabels(totalBytes, bytesCompared, static_cast<quint64>(differences.size()));
    statusLabel_->setText(dynamicResult
                              ? text("动态重比已取消；旧差异仍然失效，请继续编辑或保存后按 F5 重新比较。")
                              : text("已取消比对，当前列表保留已找到的差异段。"));
    setRunning(false);
}

void BinaryComparePage::compareFailed(const QString& error,
                                      quint64 totalBytes,
                                      quint64 bytesCompared,
                                      const QVector<bincompare::DifferenceRange>& differences)
{
    const bool dynamicResult = recompareTempDir_ != nullptr;
    binaryResultStale_ = dynamicResult;
    lastReportStatus_ = binaryreport::Failed;
    lastTotalBytes_ = totalBytes;
    lastBytesCompared_ = bytesCompared;
    lastElapsedMs_ = static_cast<quint64>(qMax<qint64>(0, timer_.elapsed()));
    lastMaxDifferencesReached_ = false;
    lastReportError_ = error;
    differences_ = differences;
    updateHexDiffs();
    updateDifferenceOverview(totalBytes);
    syncBookmarksToViews();
    updateLabels(totalBytes, bytesCompared, static_cast<quint64>(differences.size()));
    statusLabel_->setText(dynamicResult
                              ? text("动态重比失败，旧差异仍然失效：") + error
                              : text("比对失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
    setRunning(false);
}

void BinaryComparePage::setRunning(bool running)
{
    leftHexEdit_->setEditingEnabled(!running);
    rightHexEdit_->setEditingEnabled(!running);
    leftFileEdit_->setEnabled(!running);
    rightFileEdit_->setEnabled(!running);
    leftFileButton_->setEnabled(!running);
    rightFileButton_->setEnabled(!running);
    leftStartEdit_->setEnabled(!running);
    rightStartEdit_->setEnabled(!running);
    compareLengthEdit_->setEnabled(!running);
    lineBytesEdit_->setEnabled(!running);
    blockSizeEdit_->setEnabled(!running);
    showAllDiffCheck_->setEnabled(!running);
    maxDiffEdit_->setEnabled(!running && !showAllDiffCheck_->isChecked());
    stopAtMaxCheck_->setEnabled(!running && !showAllDiffCheck_->isChecked());
    showAsciiCheck_->setEnabled(!running);
    differencesOnlyAction_->setEnabled(!running && !differences_.isEmpty());
    saveLeftEditsAction_->setEnabled(!running && leftHexEdit_->hasEdits());
    saveRightEditsAction_->setEnabled(!running && rightHexEdit_->hasEdits());
    const bool hasLoaded = !lastLeftPath_.isEmpty() || leftHexEdit_->hasLoadedFile() || rightHexEdit_->hasLoadedFile();
    insertByteAction_->setEnabled(!running && hasLoaded);
    deleteByteAction_->setEnabled(!running && hasLoaded);
    undoEditAction_->setEnabled(!running
                                && (leftHexEdit_->canUndoEdit() || rightHexEdit_->canUndoEdit()));
    redoEditAction_->setEnabled(!running
                                && (leftHexEdit_->canRedoEdit() || rightHexEdit_->canRedoEdit()));
    const bool canCopy = !running && leftHexEdit_->hasLoadedFile() && rightHexEdit_->hasLoadedFile();
    copyLeftToRightAction_->setEnabled(canCopy);
    copyRightToLeftAction_->setEnabled(canCopy);
    startAction_->setEnabled(!running);
    cancelButton_->setVisible(running);
    cancelAction_->setEnabled(running);
    swapAction_->setEnabled(!running);
    jumpAction_->setEnabled(!running && !lastLeftPath_.isEmpty());
    const bool hasCurrentResult = !binaryResultStale_
        && lastReportStatus_ != binaryreport::Running;
    viewReportAction_->setEnabled(!running && hasCurrentResult && !lastLeftPath_.isEmpty());
    exportAction_->setEnabled(!running && hasCurrentResult && !lastLeftPath_.isEmpty());
    const bool canSearchSavedFiles = !running && !binaryResultStale_
        && !hasUnsavedEdits() && !lastLeftPath_.isEmpty();
    findAction_->setEnabled(!running && hasLoaded);
    findNextAction_->setEnabled(!running && hasSearchResult_ && !searchPattern_.isEmpty());
    findPreviousAction_->setEnabled(!running && hasSearchResult_ && !searchPattern_.isEmpty());
    replaceAction_->setEnabled(!running && hasLoaded);
    replaceAllAction_->setEnabled(canSearchSavedFiles && hasSearchResult_ && !searchPattern_.isEmpty());
    searchBar_->setBusy(running);
    searchBar_->setReplaceActionsEnabled(hasSearchResult_ && !searchPattern_.isEmpty(), running);
    toggleBookmarkAction_->setEnabled(!running && hasCurrentLogicalOffset_);
    previousBookmarkAction_->setEnabled(!running && !bookmarks_.isEmpty());
    nextBookmarkAction_->setEnabled(!running && !bookmarks_.isEmpty());
    clearBookmarksAction_->setEnabled(!running && !bookmarks_.isEmpty()); syncV63BinaryActions(running);
    emit busyChanged();
}

void BinaryComparePage::updateBinaryInfo()
{
    const auto describeFile = [this](const QString& path, const QString& emptyText) {
        const QString trimmedPath = path.trimmed();
        if (trimmedPath.isEmpty()) {
            return emptyText;
        }
        const QFileInfo info(trimmedPath);
        if (!info.exists() || !info.isFile()) {
            return emptyText + text(" · 文件不存在");
        }
        const QString modified = info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        const QString lineBytes = QString::number(effectiveLineBytes());
        return modified
            + text("   ")
            + formatBytes(static_cast<quint64>(info.size()))
            + text("（") + QLocale().toString(info.size()) + text(" B）")
            + text("   二进制   ")
            + lineBytes
            + text(" 字节/行");
    };
    const auto describeTooltip = [this](const QString& path, const QString& summary) {
        const QFileInfo info(path.trimmed());
        if (!info.exists() || !info.isFile()) return summary;
        return summary + text("（精确 %1 字节）").arg(QLocale().toString(info.size()));
    };
    const QString leftDesc = describeFile(
        leftFileEdit_->text(), text("A：选择文件后显示时间、大小和行宽"));
    const QString rightDesc = describeFile(
        rightFileEdit_->text(), text("B：选择文件后显示时间、大小和行宽"));
    leftPaneInfoLabel_->setText(leftDesc);
    rightPaneInfoLabel_->setText(rightDesc);
    leftPaneInfoLabel_->setToolTip(describeTooltip(leftFileEdit_->text(), leftDesc));
    rightPaneInfoLabel_->setToolTip(describeTooltip(rightFileEdit_->text(), rightDesc));
}
