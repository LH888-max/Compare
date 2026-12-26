#include "foldercomparepage.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "folderactionexecutor.h"
#include "folderfilterbar.h"
#include "folderincremental.h"
#include "folderresultmodel.h"
#include "foldersessioncodec.h"
#include "foldersyncpanel.h"
#include "foldertreecontroller.h"
#include "folderwidgets.h"
#include "formatutils.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"

#include <QAbstractItemDelegate>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSpinBox>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <memory>

using namespace foldercommon;

namespace {

FolderComparePage::FileItem toFileItem(const FolderTreeFileItem& item)
{
    return {item.relPath, item.leftPath, item.rightPath, item.status};
}

} // namespace

qint64 FolderComparePage::syncToleranceMs() const
{
    return static_cast<qint64>(modifiedTimeToleranceSpin_ ? modifiedTimeToleranceSpin_->value() : 0) * 1000ll;
}

void FolderComparePage::startCompare()
{
    startCompareInternal(true);
}

void FolderComparePage::reapplyFiltersFromCache()
{
    startCompareInternal(false);
}

void FolderComparePage::startCompareInternal(bool bypassScanCache)
{
    if (busy()) return;
    if (syncPanel_) syncPanel_->clearAndHide();
    const QString left = leftEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    if (left.isEmpty() || right.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件夹"), text("请选择左右两个文件夹。"));
        return;
    }
    const foldercompare::FolderCompareOptions options = session_->buildCurrentCompareOptions(bypassScanCache);
    model_->setTimestampToleranceMs(syncToleranceMs());
    model_->setIgnoreDstHour(options.ignoreDstHour);
    model_->setSyncOverrides({});
    const bool sameRoots = (left == leftRoot_ && right == rightRoot_ && !tree_->entries().isEmpty());
    setProperty("bfcSameRootRecompare", sameRoots);
    setProperty("bfcSavedScroll", (sameRoots && table_->verticalScrollBar()) ? table_->verticalScrollBar()->value() : 0);
    QString savedRel;
    if (sameRoots) {
        const QVector<int> sel = tree_->selectedIndices();
        if (!sel.isEmpty() && sel.first() >= 0 && sel.first() < tree_->entries().size()) {
            savedRel = tree_->entries().at(sel.first()).relativePath;
        }
    }
    setProperty("bfcSavedSelectedRelPath", savedRel);
    leftRoot_ = left;
    rightRoot_ = right;
    tree_->updateBreadcrumbBar(leftRoot_, rightRoot_);
    if (streamRefreshTimer_) streamRefreshTimer_->stop();
    const quint64 generation = ++compareGeneration_;
    firstStreamRefreshDone_ = false;
    if (!sameRoots) {
        pairedResults_->setResultAvailable(false);
        model_->replaceEntries({});
    }
    progressBar_->setRange(0, 0);
    statusLabel_->setText(text("正在枚举文件夹..."));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("开始比较：") + left + text(" ↔ ") + right);
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    auto resultBox = std::make_shared<foldercompare::FolderCompareResult>();
    auto lastProgressTickMs = std::make_shared<std::atomic<qint64>>(-1);
    QPointer<FolderComparePage> self(this);
    compareTaskHost_->start(
        [self, left, right, options, resultBox, lastProgressTickMs, generation](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *resultBox = foldercompare::compareFolders(
                left, right, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [self, &canceled, lastProgressTickMs, generation](const foldercompare::FolderProgress& p) {
                    if (canceled.load(std::memory_order_acquire) || !self) return;
                    const bool isFinal = !p.enumerating && p.filesTotal > 0 && p.filesProcessed >= p.filesTotal;
                    if (!comparetask::AsyncTaskHost::shouldEmitProgress(*lastProgressTickMs, isFinal)) {
                        return;
                    }
                    QMetaObject::invokeMethod(
                        self,
                        [self, p, generation]() {
                            if (self && self->compareGeneration_ == generation
                                && self->compareTaskHost_ && self->compareTaskHost_->isRunning()
                                && !self->compareTaskHost_->isCancelRequested()) {
                                self->updateProgress(p.enumerating, p.filesTotal, p.filesProcessed,
                                                     p.bytesTotal, p.bytesCompared);
                            }
                        },
                        Qt::QueuedConnection);
                },
                [self, &canceled, generation](const QVector<foldercompare::FolderEntry>& batch) {
                    if (canceled.load(std::memory_order_acquire) || batch.isEmpty() || !self) return;
                    QMetaObject::invokeMethod(
                        self,
                        [self, generation, batch]() {
                            if (self) self->appendStreamingBatch(generation, batch);
                        },
                        Qt::QueuedConnection);
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("无法完成文件夹比较。") : resultBox->error;
            return out;
        },
        [self, resultBox, generation](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (self->streamRefreshTimer_) self->streamRefreshTimer_->stop();
            if (self->compareGeneration_ != generation) return;
            if (out.canceled || resultBox->canceled) {
                self->comparisonCanceled();
            } else if (!out.ok || !resultBox->ok) {
                self->model_->replaceEntries(resultBox->entries);
                self->tree_->refreshTable();
                self->comparisonFailed(out.error);
                if (self->syncPanel_->isVisible()) self->updateSyncPreview();
                emit self->resultsReset();
            } else {
                self->comparisonCompleted(resultBox->entries);
            }
            self->setRunning(false);
            self->actions_->updateRecoveryButtons();
        });
    setRunning(true);
}

void FolderComparePage::appendStreamingBatch(quint64 generation, const QVector<foldercompare::FolderEntry>& batch)
{
    if (generation != compareGeneration_ || !compareTaskHost_ || !compareTaskHost_->isRunning()
        || compareTaskHost_->isCancelRequested()) {
        return;
    }
    // Preserve previous rows during same-root in-place recompare (no flash-clear mid-scan).
    if (property("bfcSameRootRecompare").toBool()) {
        return;
    }
    model_->appendEntriesBatch(batch);
    if (!firstStreamRefreshDone_) {
        firstStreamRefreshDone_ = true;
        flushStreamingRefresh();
    } else if (streamRefreshTimer_ && !streamRefreshTimer_->isActive()) {
        // Exponential backoff interval prevents O(N^2) full model resets on huge directories.
        const int count = tree_->entries().size();
        const int intervalMs = (count > 50000) ? 1000 : ((count > 10000) ? 500 : ((count > 2000) ? 250 : 100));
        streamRefreshTimer_->setInterval(intervalMs);
        streamRefreshTimer_->start();
    }
}

void FolderComparePage::flushStreamingRefresh()
{
    if (!compareTaskHost_ || !compareTaskHost_->isRunning() || compareTaskHost_->isCancelRequested()) return;
    model_->refreshModel();
    pairedResults_->refreshNavigation();
    if (statusSpine_) statusSpine_->update();
}

void FolderComparePage::cancelCompare()
{
    if (session_->isRunning()) {
        session_->requestCancel();
        menuRefs_.cancelAction->setEnabled(false);
        statusLabel_->setText(text("正在取消生成目录快照..."));
        return;
    }
    const bool opRunning = actions_->isRunning();
    if (compareTaskHost_ && compareTaskHost_->isRunning()) {
        compareTaskHost_->requestCancel();
    } else if (opRunning) {
        actions_->requestCancel();
    } else {
        return;
    }
    menuRefs_.cancelAction->setEnabled(false);
    statusLabel_->setText(opRunning ? text("正在取消文件操作...") : text("正在取消文件夹比较..."));
}

void FolderComparePage::updateProgress(bool enumerating, quint64 filesTotal, quint64 filesProcessed,
                                         quint64 bytesTotal, quint64 bytesCompared)
{
    if (enumerating) {
        progressBar_->setRange(0, 0);
        statusLabel_->setText(text("正在枚举，已发现 ") + QString::number(filesProcessed) + text(" 个文件..."));
        return;
    }
    progressBar_->setRange(0, 1000);
    quint64 value = filesTotal == 0 ? 1000 : filesProcessed * 1000 / filesTotal;
    if (bytesTotal > 0 && bytesCompared > 0) {
        value = qMax(value, qMin<quint64>(1000, bytesCompared * 1000 / bytesTotal));
    }
    progressBar_->setValue(static_cast<int>(qMin<quint64>(1000, value)));
    statusLabel_->setText(text("正在比较：") + QString::number(filesProcessed) + text(" / ")
                          + QString::number(filesTotal) + text(" 个文件，已读取 ")
                          + formatutils::formatBytes(static_cast<qint64>(bytesCompared), formatutils::ByteUnitStyle::Short));
}

void FolderComparePage::comparisonCompleted(const QVector<foldercompare::FolderEntry>& entries)
{
    model_->replaceEntries(entries);
    int equalCount = 0, differenceCount = 0, readErrorCount = 0;
    const auto& cur = tree_->entries();
    for (int i = 0; i < cur.size(); ++i) {
        const auto st = cur.at(i).status;
        if (st == foldercompare::Equal) ++equalCount;
        else if (st == foldercompare::ReadError) ++readErrorCount;
        else ++differenceCount;
    }
    tree_->refreshTable();
    const bool sameRoots = property("bfcSameRootRecompare").toBool();
    const int savedScroll = property("bfcSavedScroll").toInt();
    const QString savedRel = property("bfcSavedSelectedRelPath").toString();
    setProperty("bfcSameRootRecompare", false);
    if (sameRoots) {
        int restoreRow = -1;
        if (!savedRel.isEmpty()) {
            for (int r = 0; r < model_->rowCount(); ++r) {
                if (model_->index(r, 0).data(Qt::DisplayRole).toString() == savedRel) { restoreRow = r; break; }
            }
        }
        if (restoreRow >= 0) {
            pairedResults_->selectRow(restoreRow);
        } else {
            table_->clearSelection();
            pairedResults_->rightView()->clearSelection();
        }
        if (table_->verticalScrollBar()) table_->verticalScrollBar()->setValue(savedScroll);
        if (pairedResults_->rightView()->verticalScrollBar()) pairedResults_->rightView()->verticalScrollBar()->setValue(savedScroll);
    } else {
        table_->clearSelection();
        pairedResults_->rightView()->clearSelection();
        table_->scrollToTop();
        pairedResults_->rightView()->scrollToTop();
    }
    progressBar_->setRange(0, 1000);
    if (syncFocusedMode_ && !cur.isEmpty()) syncSuggested();
    progressBar_->setValue(1000);
    QString summary = text("文件夹比较完成：相同 ") + QString::number(equalCount)
        + text("，不同或单侧 ") + QString::number(differenceCount);
    if (readErrorCount > 0) summary += text("，读取错误 ") + QString::number(readErrorCount);
    summary += text("。");
    const QString pendingStatus = actions_->takePendingPostRefreshStatus();
    statusLabel_->setText(pendingStatus.isEmpty() ? summary : (pendingStatus + text(" | ") + summary));
    pairedResults_->setToolTip(text("双击文件可打开子会话查看内容或差异（支持在子会话内按 Ctrl+M 连续切换）。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("比较完成：相同 %1，不同或单侧 %2。").arg(equalCount).arg(differenceCount));
    if (syncPanel_->isVisible()) updateSyncPreview();
    actions_->handlePostCompareSyncState(cur, leftRoot_, rightRoot_);
    emit resultsReset();
}

void FolderComparePage::comparisonCanceled()
{
    actions_->clearPendingSyncState();
    model_->replaceEntries({});
    pairedResults_->setResultAvailable(false);
    tree_->refreshTable();
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("文件夹比较已取消。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss ")) + text("文件夹比较已取消。"));
    emit resultsReset();
}

void FolderComparePage::comparisonFailed(const QString& error)
{
    actions_->clearPendingSyncState();
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("文件夹比较失败：") + error);
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss ")) + text("比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void FolderComparePage::updateCopyButtons()
{
    int selectedLeft = 0, selectedRight = 0;
    if (!busy() && table_->selectionModel()) {
        const auto& entries = tree_->entries();
        const QVector<int> sel = tree_->selectedIndices();
        for (int entryIndex : sel) {
            const foldercompare::FolderEntry& entry = entries.at(entryIndex);
            if (!entry.leftPath.isEmpty()) ++selectedLeft;
            if (!entry.rightPath.isEmpty()) ++selectedRight;
        }
    }
    copyToLeftButton_->setEnabled(selectedRight > 0);
    copyToRightButton_->setEnabled(selectedLeft > 0);
    moveToLeftButton_->setEnabled(selectedRight > 0);
    moveToRightButton_->setEnabled(selectedLeft > 0);
    deleteLeftButton_->setEnabled(selectedLeft > 0);
    deleteRightButton_->setEnabled(selectedRight > 0);
    renameLeftButton_->setEnabled(selectedLeft > 0);
    renameRightButton_->setEnabled(selectedRight > 0);
    updateSyncButton();
}

void FolderComparePage::updateSyncButton()
{
    bool hasSuggestion = false;
    if (!busy()) {
        const auto& entries = tree_->entries();
        for (int i = 0; i < entries.size(); ++i) {
            const foldercompare::EntryStatus status = entries.at(i).status;
            if (status != foldercompare::Equal && status != foldercompare::ReadError) {
                hasSuggestion = true;
                break;
            }
        }
    }
    syncButton_->setEnabled(hasSuggestion);
}

void FolderComparePage::syncSuggested()
{
    if (busy() || tree_->entries().isEmpty() || !syncPanel_) return;
    syncPanel_->openPreview(tree_->entries(), leftRoot_, rightRoot_, syncToleranceMs(),
                            ignoreDstCheck_ && ignoreDstCheck_->isChecked());
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss ")) + text("已生成文件夹同步预览。"));
}

void FolderComparePage::updateSyncPreview()
{
    if (!syncPanel_) return;
    syncPanel_->refreshPreview(tree_->entries(), leftRoot_, rightRoot_, syncToleranceMs(),
                               ignoreDstCheck_ && ignoreDstCheck_->isChecked());
}

void FolderComparePage::setSyncFocusedMode(bool enabled)
{
    syncFocusedMode_ = enabled;
    if (enabled) {
        setWindowTitle(text("文件夹同步"));
        if (syncPanel_) syncPanel_->setBackupBeforeOverwrite(true);
        statusLabel_->setText(text("请选择左右两个文件夹，比对后自动打开同步预览与覆盖前版本备份。"));
    }
}

bool FolderComparePage::setSubfolderAsBase(const QString& dirRel)
{
    const auto target = tree_->resolveSubfolderBase(dirRel, leftRoot_, rightRoot_, busy());
    if (!target) return false;
    leftEdit_->setText(target->first);
    rightEdit_->setText(target->second);
    startCompare();
    return true;
}

bool FolderComparePage::navigateToBaseLevel(int levelIndex)
{
    const auto target = tree_->resolveBaseLevel(levelIndex, busy());
    if (!target) return false;
    leftEdit_->setText(target->first);
    rightEdit_->setText(target->second);
    startCompare();
    return true;
}

bool FolderComparePage::navigateParentBase()
{
    const auto target = tree_->resolveParentBase(leftRoot_, rightRoot_, busy());
    if (!target) return false;
    leftEdit_->setText(target->first);
    rightEdit_->setText(target->second);
    startCompare();
    return true;
}

bool FolderComparePage::applyQuickExclude(const QString& pattern)
{
    return tree_->applyQuickExclude(
        pattern, busy(),
        [this]() { return session_->buildCurrentCompareOptions(); },
        [this]() { updateSyncPreview(); });
}

bool FolderComparePage::handleCrossSideDrop(int sourceSide, int targetSide, bool moveAction)
{
    if (busy() || sourceSide == targetSide || (sourceSide != 1 && sourceSide != 2)
        || (targetSide != 1 && targetSide != 2)) {
        return false;
    }
    const bool toRight = (sourceSide == 1 && targetSide == 2);
    if (moveAction) actions_->startSelectedOperations(folderoperation::MoveFile, !toRight);
    else actions_->startCopy(toRight);
    return true;
}

void FolderComparePage::openSelectedFile(int row, int)
{
    const QModelIndex index = model_->index(row, 0);
    const int entryIndex = index.isValid() ? index.data(Qt::UserRole).toInt() : -1;
    if (entryIndex < 0) {
        if (model_->toggleDirectory(row)) pairedResults_->refreshNavigation();
        return;
    }
    if (entryIndex >= tree_->entries().size()) return;
    const foldercompare::FolderEntry& entry = tree_->entries().at(entryIndex);
    if (entry.isDirectory || (entry.leftPath.isEmpty() && entry.rightPath.isEmpty())) return;
    bool leftSnap = false, rightSnap = false;
    QString err;
    const QString resolvedLeft = actions_->resolveVirtualPath(entry.leftPath, &leftSnap, &err);
    if (!err.isEmpty()) {
        statusLabel_->setText(text("无法提取左侧归档条目：") + err);
        QMessageBox::warning(this, text("无法打开归档文件"), err);
        return;
    }
    const QString resolvedRight = actions_->resolveVirtualPath(entry.rightPath, &rightSnap, &err);
    if (!err.isEmpty()) {
        statusLabel_->setText(text("无法提取右侧归档条目：") + err);
        QMessageBox::warning(this, text("无法打开归档文件"), err);
        return;
    }
    if (resolvedLeft.isEmpty() && resolvedRight.isEmpty()) {
        statusLabel_->setText((leftSnap || rightSnap)
            ? text("目录快照仅保存元数据与 CRC32 校验和，无法直接查看文件内容。")
            : text("当前条目无可打开的本地文件内容。"));
        return;
    }
    emit openFilesRequested(resolvedLeft, resolvedRight);
}

void FolderComparePage::refreshSelectedSubset()
{
    if (busy() || !table_ || !table_->selectionModel()) return;
    QStringList fileRels, dirRels;
    const auto& entries = tree_->entries();
    const QModelIndexList rows = table_->selectionModel()->selectedRows();
    for (const QModelIndex& idx : rows) {
        const int entryIndex = idx.data(Qt::UserRole).toInt();
        if (entryIndex >= 0 && entryIndex < entries.size()) {
            const foldercompare::FolderEntry& entry = entries.at(entryIndex);
            if (entry.isDirectory) dirRels.append(entry.relativePath);
            else {
                fileRels.append(entry.relativePath);
                if (!entry.rightRelativePath.isEmpty()) fileRels.append(entry.rightRelativePath);
            }
            continue;
        }
        const QString dirRel = idx.data(Qt::UserRole + 2).toString();
        if (!dirRel.isEmpty()) dirRels.append(dirRel);
    }
    if (fileRels.isEmpty() && dirRels.isEmpty()) {
        statusLabel_->setText(text("请先在结果列表中选择要局部刷新的文件或子目录。"));
        return;
    }
    refreshRelativePaths(fileRels, dirRels);
}

bool FolderComparePage::refreshRelativePaths(const QStringList& fileRels, const QStringList& dirRels)
{
    if (busy()) return false;
    if (leftRoot_.isEmpty() || rightRoot_.isEmpty()) {
        statusLabel_->setText(text("请先完成文件夹比较，再执行局部刷新。"));
        return false;
    }
    foldercompare::IncrementalRefreshRequest req;
    req.relativeFilePaths = fileRels;
    req.relativeDirPrefixes = dirRels;
    session_->invalidateScanCache();
    const QString left = leftRoot_, right = rightRoot_;
    const QVector<foldercompare::FolderEntry> existing = tree_->entries();
    const foldercompare::FolderCompareOptions options = session_->buildCurrentCompareOptions(true);
    if (options.ignoreFolderStructure) {
        startCompare();
        return true;
    }
    model_->setTimestampToleranceMs(syncToleranceMs());
    model_->setIgnoreDstHour(options.ignoreDstHour);
    progressBar_->setRange(0, 0);
    statusLabel_->setText(text("正在局部刷新选中项..."));
    auto resultBox = std::make_shared<foldercompare::IncrementalRefreshResult>();
    QPointer<FolderComparePage> self(this);
    compareTaskHost_->start(
        [left, right, existing, req, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *resultBox = foldercompare::refreshFolderSubset(
                left, right, existing, req, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("局部刷新失败。") : resultBox->error;
            return out;
        },
        [self, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->progressBar_->setRange(0, 1000);
            self->progressBar_->setValue(1000);
            if (out.canceled || resultBox->canceled) {
                self->statusLabel_->setText(text("局部刷新已取消。"));
            } else if (!out.ok || !resultBox->ok) {
                self->statusLabel_->setText(out.error);
            } else {
                self->model_->replaceEntries(resultBox->mergedEntries);
                self->tree_->refreshTable();
                if (self->syncPanel_->isVisible()) self->updateSyncPreview();
                self->statusLabel_->setText(
                    text("局部刷新完成：更新 %1 项，新增 %2 项，移除 %3 项（当前共 %4 项）。")
                        .arg(resultBox->refreshedItems).arg(resultBox->addedItems)
                        .arg(resultBox->removedItems).arg(self->tree_->entries().size()));
                self->logView_->appendPlainText(
                    QDateTime::currentDateTime().toString(text("HH:mm:ss ")) + self->statusLabel_->text());
            }
            self->setRunning(false);
            self->actions_->updateRecoveryButtons();
        });
    setRunning(true);
    return true;
}
