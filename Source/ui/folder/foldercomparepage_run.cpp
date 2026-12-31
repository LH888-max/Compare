#include "foldercomparepage.h"
#include "workflowux.h"
#include "foldercomparepage_ui.h"
#include "workflowux.h"

#include "apptheme_tokens.h"
#include "workflowux.h"
#include "asynctaskhost.h"
#include "workflowux.h"
#include "folderactionexecutor.h"
#include "workflowux.h"
#include "folderfilterbar.h"
#include "workflowux.h"
#include "folderfindinfilespanel.h"
#include "workflowux.h"
#include "folderincremental.h"
#include "workflowux.h"
#include "folderquickpreviewpane.h"
#include "workflowux.h"
#include "folderresultmodel.h"
#include "workflowux.h"
#include "foldersessioncodec.h"
#include "workflowux.h"
#include "foldersyncpanel.h"
#include "workflowux.h"
#include "foldertreecontroller.h"
#include "workflowux.h"
#include "folderwidgets.h"
#include "workflowux.h"
#include "formatutils.h"
#include "workflowux.h"
#include "pairedresultview.h"
#include "workflowux.h"
#include "responsivecommandbar.h"
#include "workflowux.h"
#include "settingsstore.h"
#include "workflowux.h"
#include "toastwidget.h"
#include "workflowux.h"
#include "i18n.h"
#include "workflowux.h"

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
#include <QSplitter>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <memory>

using namespace foldercommon;

QString FolderComparePage::workflowId() const
{
    return syncFocusedMode_ ? workflowid::id(workflowid::kFolderSync)
                            : workflowid::id(workflowid::kFolder);
}

bool FolderComparePage::isBusy() const { return busy(); }
void FolderComparePage::requestCancel() { cancelCompare(); }
QJsonObject FolderComparePage::workflowSessionState() const { return sessionState(); }

bool FolderComparePage::restoreWorkflowSessionState(const QJsonObject& state, QString* error)
{
    return restoreState(state, error);
}

void FolderComparePage::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
    if (ui_ && ui_->previewPane) ui_->previewPane->applyTheme();
}

bool FolderComparePage::triggerRecompare()
{
    recompare();
    return true;
}

bool FolderComparePage::openWorkflowPair(const QString& leftPath, const QString& rightPath, bool autoStart)
{
    if (busy()) return false;
    setInputPath(false, leftPath);
    setInputPath(true, rightPath);
    if (autoStart) recompare();
    return true;
}

bool FolderComparePage::handleDropPaths(const QStringList& paths,
                                        QWidget* target,
                                        const QPointF& position,
                                        std::optional<bool> forcedSide)
{
    if (rejectBusyDrop()) return true;
    std::optional<bool> side = forcedSide;
    if (!side && target && position.x() >= 0 && position.y() >= 0) {
        side = dropSide(target->mapToGlobal(position.toPoint()));
    }
    dropFolders(paths, side);
    return true;
}

bool FolderComparePage::supportsPrint() const { return true; }
void FolderComparePage::printWorkflowPreview() { printPreview(); }
void FolderComparePage::promptWorkflowExportPdf() { promptExportPdf(); }

void FolderComparePage::bindHostSignals(QObject* receiver,
                                        const std::function<void()>& onInputsChanged,
                                        const std::function<void()>& onBusyChanged,
                                        const std::function<void()>& onDirtyChanged)
{
    Q_UNUSED(onDirtyChanged);
    if (!receiver) return;
    if (onInputsChanged) {
        connect(this, &FolderComparePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
    }
    if (onBusyChanged) {
        connect(this, &FolderComparePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    }
}

bool FolderComparePage::selectChildByRel(const QString& relPath) { return selectRel(relPath); }

void FolderComparePage::childDiffPosition(const QString& currentRel, int* pos, int* total) const
{
    diffPos(currentRel, pos, total);
}

bool FolderComparePage::copyChildByRel(const QString& relPath, bool toRight, QString* error)
{
    return copyRel(relPath, toRight, error);
}

void FolderComparePage::setInlinePreviewVisible(bool visible, bool persist)
{
    if (!ui_ || !ui_->previewPane) return;
    ui_->previewPane->setExpanded(visible);
    if (ui_->previewToggleButton && ui_->previewToggleButton->isChecked() != visible) {
        QSignalBlocker b(ui_->previewToggleButton);
        ui_->previewToggleButton->setChecked(visible);
    }
    if (visible && ui_->mainSplitter) {
        const int totalH = qMax(320, ui_->mainSplitter->height());
        ui_->mainSplitter->setSizes({totalH * 3 / 5, totalH * 2 / 5});
        updateQuickPreviewForSelection(true);
    }
    if (persist) {
        settingsstore::writeCachedValue(
            QLatin1String(settingsstore::kFolderInlinePreview), visible);
    }
}

bool FolderComparePage::isInlinePreviewVisible() const
{
    return ui_ && ui_->previewPane && ui_->previewPane->isExpanded();
}

void FolderComparePage::setFindInFilesVisible(bool visible)
{
    if (!ui_ || !ui_->findInFilesPanel) return;
    ui_->findInFilesPanel->setVisible(visible);
    if (ui_->findInFilesButton && ui_->findInFilesButton->isChecked() != visible) {
        QSignalBlocker b(ui_->findInFilesButton);
        ui_->findInFilesButton->setChecked(visible);
    }
    if (visible) {
        ui_->findInFilesPanel->setEntries(tree_->entries());
        ui_->findInFilesPanel->focusQueryInput();
    } else {
        ui_->findInFilesPanel->stopSearch();
    }
}

bool FolderComparePage::isFindInFilesVisible() const
{
    return ui_ && ui_->findInFilesPanel && ui_->findInFilesPanel->isVisible();
}

void FolderComparePage::updateQuickPreviewForSelection(bool immediate)
{
    if (!ui_ || !ui_->previewPane || !ui_->previewPane->isExpanded()) return;
    if (!ui_->table || !ui_->model) return;
    const QModelIndex cur = ui_->table->currentIndex();
    if (!cur.isValid()) {
        ui_->previewPane->clearPreview();
        return;
    }
    const QModelIndex idx0 = ui_->model->index(cur.row(), 0);
    const int entryIndex = idx0.isValid() ? idx0.data(Qt::UserRole).toInt() : -1;
    if (entryIndex < 0) {
        const QString dirRel = idx0.isValid() ? idx0.data(Qt::UserRole + 2).toString() : QString();
        if (!dirRel.isEmpty()) {
            ui_->previewPane->previewDirectory(dirRel, ui_->model->directorySummary(dirRel));
        } else {
            ui_->previewPane->clearPreview();
        }
        return;
    }
    const auto& entries = tree_->entries();
    if (entryIndex >= entries.size()) {
        ui_->previewPane->clearPreview();
        return;
    }
    const auto& entry = entries.at(entryIndex);
    if (entry.isDirectory) {
        ui_->previewPane->previewDirectory(entry.relativePath, ui_->model->directorySummary(entry.relativePath));
        return;
    }
    ui_->previewPane->previewEntry(entry, session_->buildCurrentCompareOptions(false), immediate);
}

qint64 FolderComparePage::syncToleranceMs() const
{
    return static_cast<qint64>(ui_->modifiedTimeToleranceSpin ? ui_->modifiedTimeToleranceSpin->value() : 0) * 1000ll;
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
    if (ui_->syncPanel) ui_->syncPanel->clearAndHide();
    const QString left = ui_->leftEdit->text().trimmed();
    const QString right = ui_->rightEdit->text().trimmed();
    if (left.isEmpty() || right.isEmpty()) {
        QMessageBox::warning(this, i18n::tr("缺少文件夹"), i18n::tr("请选择左右两个文件夹。"));
        return;
    }
    const foldercompare::FolderCompareOptions options = session_->buildCurrentCompareOptions(bypassScanCache);
    ui_->model->setTimestampToleranceMs(syncToleranceMs());
    ui_->model->setIgnoreDstHour(options.ignoreDstHour);
    ui_->model->setSyncOverrides({});
    const bool sameRoots = (left == leftRoot_ && right == rightRoot_ && !tree_->entries().isEmpty());
    setProperty("bfcSameRootRecompare", sameRoots);
    setProperty("bfcSavedScroll", (sameRoots && ui_->table->verticalScrollBar()) ? ui_->table->verticalScrollBar()->value() : 0);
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
        ui_->pairedResults->setResultAvailable(false);
        ui_->model->replaceEntries({});
        if (ui_->previewPane && ui_->previewPane->isExpanded()) {
            ui_->previewPane->clearPreview(i18n::tr("正在扫描文件夹…"));
        }
    }
    ui_->progressBar->setRange(0, 0);
    ui_->statusLabel->setText(i18n::tr("正在枚举文件夹..."));
    ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                  + i18n::tr("开始比较：") + left + i18n::tr(" ↔ ") + right);
    workflowux::setRetryState(ui_->startButton, i18n::tr("重新比较"), false);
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
            out.error = resultBox->error.isEmpty() ? i18n::tr("无法完成文件夹比较。") : resultBox->error;
            return out;
        },
        [self, resultBox, generation](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (self->streamRefreshTimer_) self->streamRefreshTimer_->stop();
            if (self->compareGeneration_ != generation) return;
            if (out.canceled || resultBox->canceled) {
                self->comparisonCanceled();
            } else if (!out.ok || !resultBox->ok) {
                self->ui_->model->replaceEntries(resultBox->entries);
                self->tree_->refreshTable();
                self->comparisonFailed(out.error);
                if (self->ui_->syncPanel->isVisible()) self->updateSyncPreview();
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
    ui_->model->appendEntriesBatch(batch);
    if (!firstStreamRefreshDone_) {
        firstStreamRefreshDone_ = true;
        flushStreamingRefresh();
    } else if (streamRefreshTimer_ && !streamRefreshTimer_->isActive()) {
        // 33ms fast progressive cadence for small scans, adaptive backoff for huge trees.
        const int count = tree_->entries().size();
        const int intervalMs = (count > 50000) ? 1000
            : ((count > 10000) ? 500 : ((count > 2000) ? 250 : ((count > 500) ? 100 : 33)));
        streamRefreshTimer_->setInterval(intervalMs);
        streamRefreshTimer_->start();
    }
}

void FolderComparePage::flushStreamingRefresh()
{
    if (!compareTaskHost_ || !compareTaskHost_->isRunning() || compareTaskHost_->isCancelRequested()) return;
    ui_->pairedResults->setResultAvailable(true);
    ui_->model->refreshModel();
    ui_->pairedResults->refreshNavigation();
    if (ui_->statusSpine) ui_->statusSpine->update();
}

void FolderComparePage::cancelCompare()
{
    if (session_->isRunning()) {
        session_->requestCancel();
        menuRefs_.cancelAction->setEnabled(false);
        ui_->statusLabel->setText(i18n::tr("正在取消生成目录快照..."));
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
    ui_->statusLabel->setText(opRunning ? i18n::tr("正在取消文件操作...") : i18n::tr("正在取消文件夹比较..."));
}

void FolderComparePage::updateProgress(bool enumerating, quint64 filesTotal, quint64 filesProcessed,
                                         quint64 bytesTotal, quint64 bytesCompared)
{
    if (enumerating) {
        ui_->progressBar->setRange(0, 0);
        ui_->statusLabel->setText(i18n::tr("正在枚举，已发现 ") + QString::number(filesProcessed) + i18n::tr(" 个文件..."));
        return;
    }
    ui_->progressBar->setRange(0, 1000);
    quint64 value = filesTotal == 0 ? 1000 : filesProcessed * 1000 / filesTotal;
    if (bytesTotal > 0 && bytesCompared > 0) {
        value = qMax(value, qMin<quint64>(1000, bytesCompared * 1000 / bytesTotal));
    }
    ui_->progressBar->setValue(static_cast<int>(qMin<quint64>(1000, value)));
    ui_->statusLabel->setText(i18n::tr("正在比较：") + QString::number(filesProcessed) + i18n::tr(" / ")
                              + QString::number(filesTotal) + i18n::tr(" 个文件，已读取 ")
                              + formatutils::formatBytes(static_cast<qint64>(bytesCompared), formatutils::ByteUnitStyle::Short));
}

void FolderComparePage::comparisonCompleted(const QVector<foldercompare::FolderEntry>& entries)
{
    ui_->model->replaceEntries(entries);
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
            for (int r = 0; r < ui_->model->rowCount(); ++r) {
                if (ui_->model->index(r, 0).data(Qt::DisplayRole).toString() == savedRel) { restoreRow = r; break; }
            }
        }
        if (restoreRow >= 0) {
            ui_->pairedResults->selectRow(restoreRow);
        } else {
            ui_->table->clearSelection();
            ui_->pairedResults->rightView()->clearSelection();
        }
        if (ui_->table->verticalScrollBar()) ui_->table->verticalScrollBar()->setValue(savedScroll);
        if (ui_->pairedResults->rightView()->verticalScrollBar()) ui_->pairedResults->rightView()->verticalScrollBar()->setValue(savedScroll);
    } else {
        ui_->table->clearSelection();
        ui_->pairedResults->rightView()->clearSelection();
        ui_->table->scrollToTop();
        ui_->pairedResults->rightView()->scrollToTop();
    }
    ui_->progressBar->setRange(0, 1000);
    if (syncFocusedMode_ && !cur.isEmpty()) syncSuggested();
    ui_->progressBar->setValue(1000);
    QString summary = i18n::tr("文件夹比较完成：相同 ") + QString::number(equalCount)
        + i18n::tr("，不同或单侧 ") + QString::number(differenceCount);
    if (readErrorCount > 0) summary += i18n::tr("，读取错误 ") + QString::number(readErrorCount);
    summary += i18n::tr("。");
    const QString pendingStatus = actions_->takePendingPostRefreshStatus();
    ui_->statusLabel->setText(pendingStatus.isEmpty() ? summary : (pendingStatus + i18n::tr(" | ") + summary));
    ui_->pairedResults->setToolTip(i18n::tr("双击文件可打开子会话查看内容或差异（支持在子会话内按 Ctrl+M 连续切换）。"));
    ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                  + i18n::tr("比较完成：相同 %1，不同或单侧 %2。").arg(equalCount).arg(differenceCount));
    if (ui_->syncPanel->isVisible()) updateSyncPreview();
    if (ui_->findInFilesPanel) ui_->findInFilesPanel->setEntries(cur);
    actions_->handlePostCompareSyncState(cur, leftRoot_, rightRoot_);
    updateQuickPreviewForSelection();
    emit resultsReset();
}

void FolderComparePage::comparisonCanceled()
{
    actions_->clearPendingSyncState();
    ui_->model->replaceEntries({});
    ui_->pairedResults->setResultAvailable(false);
    tree_->refreshTable();
    ui_->progressBar->setRange(0, 1000);
    ui_->progressBar->setValue(0);
    ui_->statusLabel->setText(i18n::tr("文件夹比较已取消。"));
    ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss ")) + i18n::tr("文件夹比较已取消。"));
    if (ui_->previewPane && ui_->previewPane->isExpanded()) ui_->previewPane->clearPreview();
    emit resultsReset();
}

void FolderComparePage::comparisonFailed(const QString& error)
{
    actions_->clearPendingSyncState();
    ui_->progressBar->setRange(0, 1000);
    ui_->progressBar->setValue(0);
    ui_->statusLabel->setText(i18n::tr("文件夹比较失败：") + error);
    ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss ")) + i18n::tr("比较失败：") + error);
    workflowux::setRetryState(ui_->startButton, i18n::tr("重新比较"), true);
}

void FolderComparePage::updateCopyButtons()
{
    int selectedLeft = 0, selectedRight = 0;
    if (!busy() && ui_->table->selectionModel()) {
        const auto& entries = tree_->entries();
        const QVector<int> sel = tree_->selectedIndices();
        for (int entryIndex : sel) {
            const foldercompare::FolderEntry& entry = entries.at(entryIndex);
            if (!entry.leftPath.isEmpty()) ++selectedLeft;
            if (!entry.rightPath.isEmpty()) ++selectedRight;
        }
    }
    const bool leftIsSnap = foldercompare::isSnapshotPath(leftRoot_);
    const bool rightIsSnap = foldercompare::isSnapshotPath(rightRoot_);
    ui_->copyToLeftButton->setEnabled(selectedRight > 0 && !leftIsSnap && !rightIsSnap);
    ui_->copyToRightButton->setEnabled(selectedLeft > 0 && !leftIsSnap && !rightIsSnap);
    ui_->moveToLeftButton->setEnabled(selectedRight > 0 && !leftIsSnap && !rightIsSnap);
    ui_->moveToRightButton->setEnabled(selectedLeft > 0 && !leftIsSnap && !rightIsSnap);
    ui_->deleteLeftButton->setEnabled(selectedLeft > 0 && !leftIsSnap);
    ui_->deleteRightButton->setEnabled(selectedRight > 0 && !rightIsSnap);
    ui_->renameLeftButton->setEnabled(selectedLeft > 0 && !leftIsSnap);
    ui_->renameRightButton->setEnabled(selectedRight > 0 && !rightIsSnap);
    updateSyncButton();
}

void FolderComparePage::updateSyncButton()
{
    bool hasSuggestion = false;
    const bool hasSnapshot = foldercompare::isSnapshotPath(leftRoot_)
        || foldercompare::isSnapshotPath(rightRoot_);
    if (!busy() && !hasSnapshot) {
        const auto& entries = tree_->entries();
        for (int i = 0; i < entries.size(); ++i) {
            const foldercompare::EntryStatus status = entries.at(i).status;
            if (status != foldercompare::Equal && status != foldercompare::ReadError) {
                hasSuggestion = true;
                break;
            }
        }
    }
    ui_->syncButton->setEnabled(hasSuggestion);
    if (hasSnapshot) {
        ui_->syncButton->setToolTip(i18n::tr("快照对比模式为只读基线，无法直接同步修改；请切换为两个真实文件夹后再同步。"));
        syncButtonSnapshotTooltip_ = true;
    } else if (syncButtonSnapshotTooltip_) {
        ui_->syncButton->setToolTip(i18n::tr("文件夹同步"));
        syncButtonSnapshotTooltip_ = false;
    }
}

void FolderComparePage::syncSuggested()
{
    if (busy() || tree_->entries().isEmpty() || !ui_->syncPanel) return;
    ui_->syncPanel->openPreview(tree_->entries(), leftRoot_, rightRoot_, syncToleranceMs(),
                                ui_->ignoreDstCheck && ui_->ignoreDstCheck->isChecked());
    ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss ")) + i18n::tr("已生成文件夹同步预览。"));
}

void FolderComparePage::updateSyncPreview()
{
    if (!ui_->syncPanel) return;
    ui_->syncPanel->refreshPreview(tree_->entries(), leftRoot_, rightRoot_, syncToleranceMs(),
                                   ui_->ignoreDstCheck && ui_->ignoreDstCheck->isChecked());
}

void FolderComparePage::setSyncFocusedMode(bool enabled)
{
    syncFocusedMode_ = enabled;
    if (enabled) {
        setWindowTitle(i18n::tr("文件夹同步"));
        if (ui_->syncPanel) ui_->syncPanel->setBackupBeforeOverwrite(true);
        ui_->statusLabel->setText(i18n::tr("请选择左右两个文件夹，比对后自动打开同步预览与覆盖前版本备份。"));
    }
}

bool FolderComparePage::setSubfolderAsBase(const QString& dirRel)
{
    const auto target = tree_->resolveSubfolderBase(dirRel, leftRoot_, rightRoot_, busy());
    if (!target) return false;
    ui_->leftEdit->setText(target->first);
    ui_->rightEdit->setText(target->second);
    startCompare();
    return true;
}

bool FolderComparePage::navigateToBaseLevel(int levelIndex)
{
    const auto target = tree_->resolveBaseLevel(levelIndex, busy());
    if (!target) return false;
    ui_->leftEdit->setText(target->first);
    ui_->rightEdit->setText(target->second);
    startCompare();
    return true;
}

bool FolderComparePage::navigateParentBase()
{
    const auto target = tree_->resolveParentBase(leftRoot_, rightRoot_, busy());
    if (!target) return false;
    ui_->leftEdit->setText(target->first);
    ui_->rightEdit->setText(target->second);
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

int FolderComparePage::expandDiffDirectoriesOnly()
{
    if (busy() || !ui_->model) return 0;
    if (ui_->structureButton && !ui_->structureButton->isChecked()) {
        ui_->structureButton->setChecked(true);
    }
    const int expanded = ui_->model->expandDiffDirectoriesOnly();
    ui_->pairedResults->refreshNavigation();
    if (ui_->statusSpine) ui_->statusSpine->update();
    const QString msg = expanded > 0
        ? i18n::tr("已仅展开 %1 个含差异目录（其余完全相同目录已折叠）。").arg(expanded)
        : i18n::tr("当前未发现含差异目录，已折叠全部目录。");
    ui_->statusLabel->setText(msg);
    ToastWidget::showToast(this, msg);
    return expanded;
}

void FolderComparePage::setExpandArchives(bool enabled)
{
    if (busy() || !ui_->expandArchivesCheck) return;
    if (ui_->expandArchivesCheck->isChecked() != enabled) {
        ui_->expandArchivesCheck->setChecked(enabled);
        if (canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    }
}

bool FolderComparePage::expandArchives() const
{
    return ui_->expandArchivesCheck && ui_->expandArchivesCheck->isChecked();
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
    const QModelIndex index = ui_->model->index(row, 0);
    const int entryIndex = index.isValid() ? index.data(Qt::UserRole).toInt() : -1;
    if (entryIndex < 0) {
        if (ui_->model->toggleDirectory(row)) ui_->pairedResults->refreshNavigation();
        return;
    }
    if (entryIndex >= tree_->entries().size()) return;
    const foldercompare::FolderEntry& entry = tree_->entries().at(entryIndex);
    if (entry.isDirectory || (entry.leftPath.isEmpty() && entry.rightPath.isEmpty())) return;
    bool leftSnap = false, rightSnap = false;
    QString err;
    const QString resolvedLeft = actions_->resolveVirtualPath(entry.leftPath, &leftSnap, &err);
    if (!err.isEmpty()) {
        ui_->statusLabel->setText(i18n::tr("无法提取左侧归档条目：") + err);
        QMessageBox::warning(this, i18n::tr("无法打开归档文件"), err);
        return;
    }
    const QString resolvedRight = actions_->resolveVirtualPath(entry.rightPath, &rightSnap, &err);
    if (!err.isEmpty()) {
        ui_->statusLabel->setText(i18n::tr("无法提取右侧归档条目：") + err);
        QMessageBox::warning(this, i18n::tr("无法打开归档文件"), err);
        return;
    }
    if (resolvedLeft.isEmpty() && resolvedRight.isEmpty()) {
        ui_->statusLabel->setText((leftSnap || rightSnap)
            ? i18n::tr("目录快照仅保存元数据与 CRC32 校验和，无法直接查看文件内容。")
            : i18n::tr("当前条目无可打开的本地文件内容。"));
        return;
    }
    emit openFilesRequested(resolvedLeft, resolvedRight);
}

void FolderComparePage::collectSelectedRelativePaths(QStringList* fileRels, QStringList* dirRels) const
{
    if (!fileRels || !dirRels || !ui_->table || !ui_->table->selectionModel()) return;
    const auto& entries = tree_->entries();
    const QModelIndexList rows = ui_->table->selectionModel()->selectedRows();
    for (const QModelIndex& idx : rows) {
        const int entryIndex = idx.data(Qt::UserRole).toInt();
        if (entryIndex >= 0 && entryIndex < entries.size()) {
            const foldercompare::FolderEntry& entry = entries.at(entryIndex);
            if (entry.isDirectory) dirRels->append(entry.relativePath);
            else {
                fileRels->append(entry.relativePath);
                if (!entry.rightRelativePath.isEmpty()) fileRels->append(entry.rightRelativePath);
            }
            continue;
        }
        const QString dirRel = idx.data(Qt::UserRole + 2).toString();
        if (!dirRel.isEmpty()) dirRels->append(dirRel);
    }
}

void FolderComparePage::refreshSelectedSubset()
{
    if (busy() || !ui_->table || !ui_->table->selectionModel()) return;
    QStringList fileRels, dirRels;
    collectSelectedRelativePaths(&fileRels, &dirRels);
    if (fileRels.isEmpty() && dirRels.isEmpty()) {
        ui_->statusLabel->setText(i18n::tr("请先在结果列表中选择要局部刷新的文件或子目录。"));
        return;
    }
    refreshRelativePaths(fileRels, dirRels);
}

bool FolderComparePage::compareSelectedContents(bool rulesBased,
                                                const QStringList& fileRelsOverride,
                                                const QStringList& dirRelsOverride)
{
    if (busy() || leftRoot_.isEmpty() || rightRoot_.isEmpty()) return false;
    QStringList fileRels = fileRelsOverride;
    QStringList dirRels = dirRelsOverride;
    if (fileRels.isEmpty() && dirRels.isEmpty()) {
        collectSelectedRelativePaths(&fileRels, &dirRels);
    }
    if (fileRels.isEmpty() && dirRels.isEmpty()) {
        ui_->statusLabel->setText(i18n::tr("请先选择要按内容比较的文件或目录。"));
        return false;
    }
    foldercompare::IncrementalRefreshRequest req;
    req.relativeFilePaths = fileRels;
    req.relativeDirPrefixes = dirRels;
    foldercompare::FolderCompareOptions options = session_->buildCurrentCompareOptions(true);
    options.compareContent = !rulesBased;
    options.compareRules = rulesBased;
    const QString left = leftRoot_, right = rightRoot_;
    const QVector<foldercompare::FolderEntry> existing = tree_->entries();
    ui_->progressBar->setRange(0, 0);
    ui_->statusLabel->setText(rulesBased ? i18n::tr("正在对选中项按文本规则比较内容...")
                                         : i18n::tr("正在对选中项按二进制逐字节比较内容..."));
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
            out.error = resultBox->error.isEmpty() ? i18n::tr("局部内容比较失败。") : resultBox->error;
            return out;
        },
        [self, resultBox, rulesBased](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->ui_->progressBar->setRange(0, 1000);
            self->ui_->progressBar->setValue(1000);
            if (out.canceled || resultBox->canceled) {
                self->ui_->statusLabel->setText(i18n::tr("选中项内容比较已取消。"));
            } else if (!out.ok || !resultBox->ok) {
                self->ui_->statusLabel->setText(out.error);
            } else {
                self->ui_->model->replaceEntries(resultBox->mergedEntries);
                self->tree_->refreshTable();
                if (self->ui_->syncPanel->isVisible()) self->updateSyncPreview();
                self->ui_->statusLabel->setText(
                    (rulesBased ? i18n::tr("已对选中 %1 项完成文本规则内容比较。")
                                : i18n::tr("已对选中 %1 项完成二进制内容比较。"))
                        .arg(resultBox->refreshedItems));
                self->ui_->logView->appendPlainText(
                    QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss ")) + self->ui_->statusLabel->text());
                self->updateQuickPreviewForSelection();
            }
            self->setRunning(false);
            self->actions_->updateRecoveryButtons();
        });
    setRunning(true);
    return true;
}

bool FolderComparePage::refreshRelativePaths(const QStringList& fileRels, const QStringList& dirRels)
{
    if (busy()) return false;
    if (leftRoot_.isEmpty() || rightRoot_.isEmpty()) {
        ui_->statusLabel->setText(i18n::tr("请先完成文件夹比较，再执行局部刷新。"));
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
    ui_->model->setTimestampToleranceMs(syncToleranceMs());
    ui_->model->setIgnoreDstHour(options.ignoreDstHour);
    ui_->progressBar->setRange(0, 0);
    ui_->statusLabel->setText(i18n::tr("正在局部刷新选中项..."));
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
            out.error = resultBox->error.isEmpty() ? i18n::tr("局部刷新失败。") : resultBox->error;
            return out;
        },
        [self, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->ui_->progressBar->setRange(0, 1000);
            self->ui_->progressBar->setValue(1000);
            if (out.canceled || resultBox->canceled) {
                self->ui_->statusLabel->setText(i18n::tr("局部刷新已取消。"));
            } else if (!out.ok || !resultBox->ok) {
                self->ui_->statusLabel->setText(out.error);
            } else {
                self->ui_->model->replaceEntries(resultBox->mergedEntries);
                self->tree_->refreshTable();
                if (self->ui_->syncPanel->isVisible()) self->updateSyncPreview();
                self->ui_->statusLabel->setText(
                    i18n::tr("局部刷新完成：更新 %1 项，新增 %2 项，移除 %3 项（当前共 %4 项）。")
                        .arg(resultBox->refreshedItems).arg(resultBox->addedItems)
                        .arg(resultBox->removedItems).arg(self->tree_->entries().size()));
                self->ui_->logView->appendPlainText(
                    QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss ")) + self->ui_->statusLabel->text());
                self->updateQuickPreviewForSelection();
            }
            self->setRunning(false);
            self->actions_->updateRecoveryButtons();
        });
    setRunning(true);
    return true;
}
