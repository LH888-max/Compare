#include "folderactionexecutor_internal.h"

#include "asynctaskhost.h"
#include "folderbatchprogressdrawer.h"
#include "formatutils.h"
#include "i18n.h"

#include <QAbstractButton>
#include <QDateTime>
#include <QDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>
#include <QMutexLocker>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>

#include <atomic>
#include <memory>
#include <utility>

void FolderActionExecutor::startOperationPlan(folderoperation::Plan plan,
                                              const QString& confirmationText,
                                              bool askConfirmation,
                                              bool prepareNewPlan,
                                              bool persistSyncState)
{
    if (ctx_.isBusy && ctx_.isBusy()) return;
    const QString path = folderoperation::journalPath(plan.leftRoot, plan.rightRoot);
    if (prepareNewPlan && QFileInfo::exists(path)) {
        QMessageBox::warning(ctx_.hostWidget,
                             i18n::tr("存在未完成任务"),
                             i18n::tr("当前文件夹仍有未完成的文件操作。请先恢复、重试或放弃该任务。"));
        updateRecoveryButtons();
        return;
    }
    QString error;
    if (prepareNewPlan && !folderoperation::preparePlan(&plan, &error)) {
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("文件操作计划无效"), error);
        return;
    }
    if (askConfirmation) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            ctx_.hostWidget,
            i18n::tr("确认文件操作"),
            confirmationText,
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || (ctx_.isBusy && ctx_.isBusy())) return;
    }
    if (!folderoperation::savePlan(path, plan, &error)) {
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("无法保存恢复记录"), error);
        return;
    }

    refreshAfterOperation_ = false;
    pendingPostRefreshStatus_.clear();
    pendingSaveSyncState_ = false;
    pendingSyncLeftRoot_.clear();
    pendingSyncRightRoot_.clear();
    operationPaused_ = false;
    if (ctx_.pauseButton) ctx_.pauseButton->setText(i18n::tr("暂停操作"));
    if (ctx_.progressBar) {
        ctx_.progressBar->setRange(0, 1000);
        ctx_.progressBar->setValue(0);
    }
    if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("正在准备文件操作..."));
    if (ctx_.batchDrawer) ctx_.batchDrawer->beginBatch(plan);
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(
            QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
            + i18n::tr("开始文件操作计划：%1 个待处理项，恢复记录 %2。")
                  .arg(folderoperation::pendingOperationCount(plan))
                  .arg(path));
        int loggedItems = 0;
        int suppressedItems = 0;
        for (const folderoperation::Operation& operation : std::as_const(plan.operations)) {
            if (operation.state != folderoperation::Completed) {
                if (loggedItems < 50) {
                    ctx_.logView->appendPlainText(i18n::tr("  %1：%2")
                                                      .arg(folderoperation::operationName(operation.type),
                                                           operation.relativePath));
                    ++loggedItems;
                } else {
                    ++suppressedItems;
                }
            }
        }
        if (suppressedItems > 0) {
            ctx_.logView->appendPlainText(i18n::tr("  ... 其余 %1 项已省略显示").arg(suppressedItems));
        }
    }
    if (ctx_.invalidateScanCache) ctx_.invalidateScanCache();
    auto pauseGate = std::make_shared<OperationPauseGate>();
    operationPause_ = pauseGate;
    auto errorGate = std::make_shared<OperationErrorGate>();
    operationErrorGate_ = errorGate;
    const auto customErrorResolver = errorResolver_;
    auto planBox = std::make_shared<folderoperation::Plan>(plan);
    auto resultBox = std::make_shared<folderoperation::Result>();
    auto lastProgressTickMs = std::make_shared<std::atomic<qint64>>(-1);
    const QString opLeftRoot = plan.leftRoot;
    const QString opRightRoot = plan.rightRoot;
    QPointer<FolderActionExecutor> self(this);
    operationTaskHost_->start(
        [self, planBox, path, pauseGate, errorGate, customErrorResolver, resultBox, lastProgressTickMs](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const auto isCanceled = [&canceled, pauseGate]() {
                return canceled.load(std::memory_order_acquire)
                    || pauseGate->canceled.load(std::memory_order_acquire);
            };
            const folderoperation::ErrorCallback onOpError =
                [self, errorGate, customErrorResolver, &isCanceled](
                    const folderoperation::Operation& op, int idx, const QString& err) {
                    if (isCanceled()) return folderoperation::ErrorResolution::Abort;
                    if (customErrorResolver) {
                        const auto res = customErrorResolver(op, idx, err);
                        if (self && (res == folderoperation::ErrorResolution::Skip
                                     || res == folderoperation::ErrorResolution::SkipAll)) {
                            const QString rel = op.relativePath;
                            QMetaObject::invokeMethod(
                                self,
                                [self, rel, err]() {
                                    if (self && self->ctx_.logView) {
                                        self->ctx_.logView->appendPlainText(
                                            QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                            + i18n::tr("已跳过失败项：%1（%2）").arg(rel, err));
                                    }
                                },
                                Qt::QueuedConnection);
                        }
                        return res;
                    }
                    if (!self) return folderoperation::ErrorResolution::Abort;
                    QMutexLocker locker(&errorGate->mutex);
                    if (errorGate->canceled || isCanceled()) {
                        return folderoperation::ErrorResolution::Abort;
                    }
                    errorGate->waiting = true;
                    errorGate->resolution = folderoperation::ErrorResolution::Abort;
                    locker.unlock();
                    QMetaObject::invokeMethod(
                        self,
                        [self, errorGate, op, err]() {
                            if (self) {
                                self->promptOperationError(errorGate, op, err);
                            } else {
                                errorGate->cancel();
                            }
                        },
                        Qt::QueuedConnection);
                    locker.relock();
                    while (errorGate->waiting && !errorGate->canceled && !isCanceled()) {
                        errorGate->cv.wait(&errorGate->mutex, 100);
                    }
                    return errorGate->canceled ? folderoperation::ErrorResolution::Abort : errorGate->resolution;
                };
            *resultBox = folderoperation::executePlan(
                planBox.get(),
                path,
                8ll * 1024ll * 1024ll,
                [self, pauseGate, &isCanceled]() {
                    QMutexLocker locker(&pauseGate->mutex);
                    if (!pauseGate->paused.load(std::memory_order_acquire)) {
                        return !isCanceled();
                    }
                    locker.unlock();
                    if (self) {
                        QMetaObject::invokeMethod(
                            self,
                            [self]() { if (self) self->operationPauseChanged(true); },
                            Qt::QueuedConnection);
                    }
                    locker.relock();
                    while (pauseGate->paused.load(std::memory_order_acquire) && !isCanceled()) {
                        pauseGate->cv.wait(&pauseGate->mutex);
                    }
                    const bool shouldContinue = !isCanceled();
                    locker.unlock();
                    if (self) {
                        QMetaObject::invokeMethod(
                            self,
                            [self]() { if (self) self->operationPauseChanged(false); },
                            Qt::QueuedConnection);
                    }
                    return shouldContinue;
                },
                isCanceled,
                [self, &isCanceled, lastProgressTickMs](const folderoperation::Progress& progress) {
                    if (isCanceled() || !self) return;
                    const bool isFinal = progress.operationsTotal > 0
                        && progress.operationsCompleted >= progress.operationsTotal;
                    if (!comparetask::AsyncTaskHost::shouldEmitProgress(*lastProgressTickMs, isFinal)) {
                        return;
                    }
                    QMetaObject::invokeMethod(
                        self,
                        [self, progress]() {
                            if (self && self->operationTaskHost_ && self->operationTaskHost_->isRunning()) {
                                self->updateOperationProgress(progress);
                            }
                        },
                        Qt::QueuedConnection);
                },
                folderoperation::DeleteCallback(),
                onOpError);
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || isCanceled();
            out.error = resultBox->error;
            return out;
        },
        [self, planBox, resultBox, persistSyncState, opLeftRoot, opRightRoot](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->operationPause_.reset();
            self->operationErrorGate_.reset();
            self->operationPaused_ = false;
            if (self->ctx_.pauseButton) self->ctx_.pauseButton->setText(i18n::tr("暂停操作"));
            if (self->ctx_.batchDrawer) self->ctx_.batchDrawer->finishBatch(*planBox, *resultBox);
            if (out.canceled || resultBox->canceled) {
                self->operationsCanceled();
            } else if (!out.ok || !resultBox->ok) {
                self->operationsFailed(out.error);
            } else {
                if (persistSyncState && resultBox->skippedCount == 0) {
                    self->pendingSaveSyncState_ = true;
                    self->pendingSyncLeftRoot_ = opLeftRoot;
                    self->pendingSyncRightRoot_ = opRightRoot;
                }
                self->operationsCompleted(resultBox->skippedCount);
            }
            if (self->ctx_.setRunning) self->ctx_.setRunning(false);
            self->updateRecoveryButtons();
            if (self->refreshAfterOperation_) {
                self->refreshAfterOperation_ = false;
                if (self->ctx_.requestCompare) self->ctx_.requestCompare();
            }
        });
    if (ctx_.setRunning) ctx_.setRunning(true);
}

void FolderActionExecutor::promptOperationError(const std::shared_ptr<OperationErrorGate>& gate,
                                                const folderoperation::Operation& op,
                                                const QString& error)
{
    if (!gate) return;
    auto* box = new QMessageBox(ctx_.hostWidget);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setIcon(QMessageBox::Warning);
    box->setWindowTitle(i18n::tr("文件操作遇到问题"));
    box->setText(i18n::tr("执行“%1”时无法处理文件：%2\n\n原因：%3\n\n请选择处理方式：")
                     .arg(folderoperation::operationName(op.type), op.relativePath, error));
    QPushButton* retryBtn = box->addButton(i18n::tr("重试"), QMessageBox::AcceptRole);
    QPushButton* skipBtn = box->addButton(i18n::tr("跳过"), QMessageBox::ActionRole);
    QPushButton* skipAllBtn = box->addButton(i18n::tr("全部跳过"), QMessageBox::ActionRole);
    QPushButton* abortBtn = box->addButton(i18n::tr("取消"), QMessageBox::RejectRole);
    box->setDefaultButton(retryBtn);
    {
        QMutexLocker locker(&gate->mutex);
        if (gate->canceled) {
            box->deleteLater();
            return;
        }
        gate->activeDialog = box;
    }
    const QString relPath = op.relativePath;
    connect(box, &QDialog::finished, this, [this, gate, box, retryBtn, skipBtn, skipAllBtn, abortBtn, relPath, error](int) {
        QAbstractButton* clicked = box->clickedButton();
        folderoperation::ErrorResolution res = folderoperation::ErrorResolution::Abort;
        if (clicked == retryBtn) res = folderoperation::ErrorResolution::Retry;
        else if (clicked == skipBtn) res = folderoperation::ErrorResolution::Skip;
        else if (clicked == skipAllBtn) res = folderoperation::ErrorResolution::SkipAll;
        else if (clicked == abortBtn || !clicked) res = folderoperation::ErrorResolution::Abort;

        if (ctx_.logView) {
            const QString stamp = QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "));
            if (res == folderoperation::ErrorResolution::Retry) {
                ctx_.logView->appendPlainText(stamp + i18n::tr("正在重试：%1").arg(relPath));
            } else if (res == folderoperation::ErrorResolution::Skip) {
                ctx_.logView->appendPlainText(stamp + i18n::tr("已跳过失败项：%1（%2）").arg(relPath, error));
            } else if (res == folderoperation::ErrorResolution::SkipAll) {
                ctx_.logView->appendPlainText(stamp + i18n::tr("已选择全部跳过后续失败项，当前跳过：%1（%2）").arg(relPath, error));
            }
        }
        QMutexLocker locker(&gate->mutex);
        gate->activeDialog.clear();
        gate->resolution = res;
        gate->waiting = false;
        gate->cv.wakeAll();
    });
    box->open();
}

void FolderActionExecutor::togglePause()
{
    if (!operationTaskHost_ || !operationTaskHost_->isRunning() || !operationPause_) return;
    if (operationPaused_) {
        operationPause_->resume();
        if (ctx_.pauseButton) ctx_.pauseButton->setEnabled(false);
        if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("正在继续文件操作..."));
    } else {
        operationPause_->requestPause();
        if (ctx_.pauseButton) ctx_.pauseButton->setEnabled(false);
        if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("将在当前文件提交后暂停..."));
    }
}

void FolderActionExecutor::operationPauseChanged(bool paused)
{
    operationPaused_ = paused;
    if (ctx_.pauseButton) {
        ctx_.pauseButton->setText(paused ? i18n::tr("继续操作") : i18n::tr("暂停操作"));
        ctx_.pauseButton->setEnabled(operationTaskHost_ && operationTaskHost_->isRunning());
    }
    if (ctx_.batchDrawer) ctx_.batchDrawer->setPaused(paused);
    if (ctx_.statusLabel) {
        ctx_.statusLabel->setText(paused ? i18n::tr("文件操作已在文件边界暂停。") : i18n::tr("文件操作已继续。"));
    }
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + (paused ? i18n::tr("文件操作已暂停。") : i18n::tr("文件操作已继续。")));
    }
}

void FolderActionExecutor::updateOperationProgress(const folderoperation::Progress& progress)
{
    const quint64 value = progress.bytesTotal == 0
        ? (progress.operationsTotal == 0 ? 0 : progress.operationsCompleted * 1000 / progress.operationsTotal)
        : qMin<quint64>(1000, progress.bytesCompleted * 1000 / progress.bytesTotal);
    if (ctx_.progressBar) ctx_.progressBar->setValue(static_cast<int>(value));
    if (ctx_.batchDrawer) ctx_.batchDrawer->updateProgress(progress);
    if (ctx_.statusLabel) {
        ctx_.statusLabel->setText(i18n::tr("正在%1：%2；已完成 %3 / %4 项，%5 / %6")
                                      .arg(progress.currentAction,
                                           progress.currentPath,
                                           QString::number(progress.operationsCompleted),
                                           QString::number(progress.operationsTotal),
                                           formatutils::formatBytes(static_cast<qint64>(progress.bytesCompleted), formatutils::ByteUnitStyle::Short),
                                           formatutils::formatBytes(static_cast<qint64>(progress.bytesTotal), formatutils::ByteUnitStyle::Short)));
    }
}

void FolderActionExecutor::operationsCompleted(int skippedCount)
{
    refreshAfterOperation_ = true;
    if (skippedCount > 0) {
        const QString msg = i18n::tr("文件操作已完成（已跳过 %1 个失败项），正在刷新比较结果...").arg(skippedCount);
        pendingPostRefreshStatus_ = i18n::tr("文件操作已完成，共跳过 %1 个失败项（详情见操作日志）。").arg(skippedCount);
        if (ctx_.statusLabel) ctx_.statusLabel->setText(msg);
        if (ctx_.logView) {
            ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                          + i18n::tr("文件操作计划完成，跳过 %1 个失败项，恢复记录已清除。").arg(skippedCount));
        }
        return;
    }
    if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("文件操作完成，正在刷新比较结果..."));
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("文件操作计划全部完成，恢复记录已清除。"));
    }
}

void FolderActionExecutor::operationsCanceled()
{
    refreshAfterOperation_ = true;
    const QString msg = i18n::tr("文件操作已取消；已提交项保留，未完成项可恢复。");
    pendingPostRefreshStatus_ = msg;
    if (ctx_.statusLabel) ctx_.statusLabel->setText(msg);
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("文件操作已取消，恢复记录已保留。"));
    }
}

void FolderActionExecutor::operationsFailed(const QString& error)
{
    refreshAfterOperation_ = true;
    const QString msg = i18n::tr("文件操作失败：") + error + i18n::tr("；失败项可重试。");
    pendingPostRefreshStatus_ = msg;
    if (ctx_.statusLabel) ctx_.statusLabel->setText(msg);
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("文件操作失败：") + error);
    }
}

void FolderActionExecutor::resumeOperations()
{
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    if ((ctx_.isBusy && ctx_.isBusy()) || roots.first.isEmpty() || roots.second.isEmpty()) return;
    folderoperation::Plan plan;
    QString error;
    const QString path = folderoperation::journalPath(roots.first, roots.second);
    if (!folderoperation::loadPlan(path, &plan, &error)) {
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("无法恢复文件操作"), error);
        updateRecoveryButtons();
        return;
    }
    startOperationPlan(plan, QString(), false, false);
}

void FolderActionExecutor::retryOperations()
{
    resumeOperations();
}

void FolderActionExecutor::retryFromDrawer(const folderoperation::Plan& retryPlan)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || retryPlan.operations.isEmpty()) return;
    folderoperation::Plan effectivePlan = retryPlan;
    const QString jPath = folderoperation::journalPath(retryPlan.leftRoot, retryPlan.rightRoot);
    if (QFileInfo::exists(jPath)) {
        folderoperation::Plan existingJournal;
        QString loadErr;
        if (folderoperation::loadPlan(jPath, &existingJournal, &loadErr)) {
            const auto opKey = [](const folderoperation::Operation& op) {
                return QString::number(static_cast<int>(op.type))
                    + QLatin1Char('\x1f') + op.sourcePath
                    + QLatin1Char('\x1f') + op.destinationPath;
            };
            QSet<QString> retryKeys;
            retryKeys.reserve(effectivePlan.operations.size());
            for (const folderoperation::Operation& op : std::as_const(effectivePlan.operations)) {
                retryKeys.insert(opKey(op));
            }
            for (const folderoperation::Operation& existingOp : std::as_const(existingJournal.operations)) {
                if (existingOp.state == folderoperation::Pending
                    && !retryKeys.contains(opKey(existingOp))) {
                    effectivePlan.operations.append(existingOp);
                }
            }
        }
        QString ignoreErr;
        folderoperation::discardPlan(jPath, &ignoreErr);
    }
    startOperationPlan(effectivePlan, QString(), false, true);
}

void FolderActionExecutor::discardOperationRecovery()
{
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    if ((ctx_.isBusy && ctx_.isBusy()) || roots.first.isEmpty() || roots.second.isEmpty()) return;
    const QMessageBox::StandardButton answer = QMessageBox::question(
        ctx_.hostWidget,
        i18n::tr("放弃恢复"),
        i18n::tr("只会删除未完成任务的恢复记录，不会回滚或删除已提交文件。是否继续？"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    QString error;
    if (!folderoperation::discardPlan(folderoperation::journalPath(roots.first, roots.second), &error)) {
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("无法放弃恢复"), error);
        return;
    }
    if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("已放弃未完成任务的恢复记录；已提交文件保持不变。"));
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("已放弃文件操作恢复记录。"));
    }
    updateRecoveryButtons();
}

void FolderActionExecutor::updateRecoveryButtons()
{
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    const bool busyNow = ctx_.isBusy && ctx_.isBusy();
    const bool available = !busyNow
        && !roots.first.isEmpty() && !roots.second.isEmpty()
        && QFileInfo::exists(folderoperation::journalPath(roots.first, roots.second));
    bool hasFailure = false;
    if (available) {
        folderoperation::Plan plan;
        QString error;
        if (folderoperation::loadPlan(folderoperation::journalPath(roots.first, roots.second),
                                      &plan, &error)) {
            for (const folderoperation::Operation& operation : std::as_const(plan.operations)) {
                hasFailure = hasFailure || operation.state == folderoperation::Failed;
            }
        }
    }
    if (ctx_.resumeButton) ctx_.resumeButton->setEnabled(available);
    if (ctx_.retryButton) ctx_.retryButton->setEnabled(available && hasFailure);
    if (ctx_.discardButton) ctx_.discardButton->setEnabled(available);
}
