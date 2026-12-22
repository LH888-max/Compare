#include "folderactionexecutor.h"

#include "archivecomparer.h"
#include "asynctaskhost.h"
#include "folderarchiveops.h"
#include "folderbatchrenamedialog.h"
#include "folderrename.h"
#include "folderresultmodel.h"
#include "foldersync.h"
#include "foldertouchdialog.h"
#include "foldertreecontroller.h"
#include "pairedresultview.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QTableView>
#include <QTemporaryDir>
#include <QWaitCondition>

#include <atomic>

using namespace foldercommon;
using folderarchiveops::VirtualArchiveCopyOp;
using folderarchiveops::resolveTargetArchiveInRoot;
using folderarchiveops::splitVirtualArchivePath;

struct FolderActionExecutor::OperationPauseGate {
    QMutex mutex;
    QWaitCondition cv;
    std::atomic_bool paused{false};
    std::atomic_bool canceled{false};

    void requestPause()
    {
        QMutexLocker locker(&mutex);
        paused.store(true, std::memory_order_release);
    }

    void resume()
    {
        QMutexLocker locker(&mutex);
        paused.store(false, std::memory_order_release);
        cv.wakeAll();
    }

    void cancel()
    {
        QMutexLocker locker(&mutex);
        canceled.store(true, std::memory_order_release);
        paused.store(false, std::memory_order_release);
        cv.wakeAll();
    }
};

FolderActionExecutor::FolderActionExecutor(QObject* parent)
    : QObject(parent),
      operationTaskHost_(new comparetask::AsyncTaskHost(this))
{
}

FolderActionExecutor::~FolderActionExecutor()
{
    cancelAndWait();
}

void FolderActionExecutor::attachContext(const FolderActionContext& ctx)
{
    ctx_ = ctx;
}

bool FolderActionExecutor::isRunning() const
{
    return operationTaskHost_ && operationTaskHost_->isRunning();
}

void FolderActionExecutor::requestCancel()
{
    if (operationPause_) operationPause_->cancel();
    if (operationTaskHost_) operationTaskHost_->requestCancel();
}

void FolderActionExecutor::cancelAndWait()
{
    if (operationPause_) operationPause_->cancel();
    if (operationTaskHost_) operationTaskHost_->cancelAndWait();
}

void FolderActionExecutor::startCopy(bool toRight)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree) return;
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    const QString leftRoot = roots.first;
    const QString rightRoot = roots.second;
    const auto& entries = ctx_.tree->entries();

    folderoperation::Plan plan;
    plan.leftRoot = leftRoot;
    plan.rightRoot = rightRoot;
    QVector<VirtualArchiveCopyOp> archiveOps;
    const QVector<int> sel = ctx_.tree->selectedIndices();
    for (int entryIndex : sel) {
        const foldercompare::FolderEntry& entry = entries.at(entryIndex);
        if (entry.isDirectory) continue;
        const QString source = toRight ? entry.leftPath : entry.rightPath;
        const QString existingTarget = toRight ? entry.rightPath : entry.leftPath;
        if (source.isEmpty()) continue;

        QString srcArch, srcInner;
        const bool srcVirt = splitVirtualArchivePath(source, &srcArch, &srcInner);
        QString dstArch, dstInner;
        bool dstVirt = splitVirtualArchivePath(existingTarget, &dstArch, &dstInner);
        if (!dstVirt) {
            dstVirt = resolveTargetArchiveInRoot(
                toRight ? rightRoot : leftRoot, entry.relativePath, &dstArch, &dstInner);
        }
        if (srcVirt || dstVirt) {
            VirtualArchiveCopyOp aop;
            aop.srcIsArchive = srcVirt;
            aop.dstIsArchive = dstVirt;
            aop.srcPath = srcVirt ? srcArch : source;
            aop.srcInner = srcInner;
            aop.dstPath = dstVirt ? dstArch : QDir(toRight ? rightRoot : leftRoot).filePath(entry.relativePath);
            aop.dstInner = dstInner;
            aop.relPath = entry.relativePath;
            archiveOps.append(aop);
            continue;
        }

        folderoperation::Operation operation;
        operation.type = folderoperation::CopyFile;
        operation.sourcePath = source;
        operation.destinationPath = QDir(toRight ? rightRoot : leftRoot).filePath(entry.relativePath);
        operation.relativePath = entry.relativePath;
        operation.expectedSize = toRight ? entry.leftSize : entry.rightSize;
        operation.expectedModifiedMs = toRight ? entry.leftModifiedMs : entry.rightModifiedMs;
        if (toRight) {
            operation.targetSize = entry.rightPath.isEmpty() ? -1 : entry.rightSize;
            operation.targetModifiedMs = entry.rightModifiedMs;
        } else {
            operation.targetSize = entry.leftPath.isEmpty() ? -1 : entry.leftSize;
            operation.targetModifiedMs = entry.leftModifiedMs;
        }
        plan.operations.append(operation);
    }
    if (!archiveOps.isEmpty() && !plan.operations.isEmpty()) {
        QMessageBox::warning(
            ctx_.hostWidget,
            text("不支持混合选择"),
            text("当前同时选中了普通文件（%1 项）和压缩包内部条目（%2 项）。请分开选择后再执行复制，以免遗漏条目。")
                .arg(plan.operations.size())
                .arg(archiveOps.size()));
        return;
    }
    if (!archiveOps.isEmpty() && plan.operations.isEmpty()) {
        const auto answer = QMessageBox::question(
            ctx_.hostWidget,
            text("确认归档条目复制"),
            text("将跨侧写入 %1 个压缩包内部条目到%2（目标压缩包将原子更新）。是否继续？")
                .arg(archiveOps.size())
                .arg(toRight ? text("右侧") : text("左侧")),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || (ctx_.isBusy && ctx_.isBusy())) return;
        if (ctx_.statusLabel) ctx_.statusLabel->setText(text("正在后台更新压缩包条目..."));
        if (ctx_.progressBar) ctx_.progressBar->setRange(0, 0);
        auto errBox = std::make_shared<QString>();
        auto okCount = std::make_shared<int>(0);
        QPointer<FolderActionExecutor> self(this);
        operationTaskHost_->start(
            [archiveOps, errBox, okCount](const std::atomic_bool& cancel,
                                          const comparetask::AsyncTaskHost::ProgressReporter&) {
                return folderarchiveops::executeCopyBatch(archiveOps, cancel, errBox, okCount);
            },
            [self, errBox, okCount](const comparetask::AsyncTaskOutcome& out) {
                if (!self) return;
                if (self->ctx_.setRunning) self->ctx_.setRunning(false);
                if (self->ctx_.progressBar) self->ctx_.progressBar->setRange(0, 1000);
                if (out.canceled) {
                    if (*okCount > 0) {
                        if (self->ctx_.statusLabel)
                            self->ctx_.statusLabel->setText(text("已取消压缩包条目写入（取消前已提交 %1 个条目），正在刷新...").arg(*okCount));
                        if (self->ctx_.requestCompare) self->ctx_.requestCompare();
                    } else if (self->ctx_.statusLabel) {
                        self->ctx_.statusLabel->setText(text("已取消压缩包条目写入。"));
                    }
                    return;
                }
                if (!out.ok) {
                    const QString msg = (*okCount > 0)
                        ? out.error + text("\n\n此前已成功提交 %1 个条目，已刷新视图。").arg(*okCount)
                        : out.error;
                    QMessageBox::warning(self->ctx_.hostWidget, text("压缩包写入失败"), msg);
                    if (self->ctx_.statusLabel) self->ctx_.statusLabel->setText(text("压缩包写入失败：") + out.error);
                    if (*okCount > 0 && self->ctx_.requestCompare) self->ctx_.requestCompare();
                    return;
                }
                if (self->ctx_.statusLabel)
                    self->ctx_.statusLabel->setText(text("已完成 %1 个压缩包条目写入，正在刷新...").arg(*okCount));
                if (self->ctx_.requestCompare) self->ctx_.requestCompare();
            });
        if (ctx_.setRunning) ctx_.setRunning(true);
        return;
    }
    if (plan.operations.isEmpty()) {
        QMessageBox::information(ctx_.hostWidget,
                                 text("没有可复制文件"),
                                 text("所选结果在该方向没有可用的源文件。"));
        return;
    }

    startOperationPlan(
        plan,
        text("将安全复制 ")
            + QString::number(plan.operations.size())
            + (toRight ? text(" 个文件到右侧。") : text(" 个文件到左侧。"))
            + text("\n已存在的目标文件会被替换。是否继续？"),
        true,
        true);
}

void FolderActionExecutor::startCopyOperations(
    const QVector<foldercopy::CopyOperation>& operations,
    const QString& confirmationText,
    bool askConfirmation)
{
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    folderoperation::Plan plan;
    plan.leftRoot = roots.first;
    plan.rightRoot = roots.second;
    for (const foldercopy::CopyOperation& copy : operations) {
        folderoperation::Operation operation;
        operation.type = folderoperation::CopyFile;
        operation.sourcePath = copy.sourcePath;
        operation.destinationPath = copy.destinationPath;
        operation.relativePath = copy.relativePath;
        plan.operations.append(operation);
    }
    startOperationPlan(plan, confirmationText, askConfirmation, true);
}

void FolderActionExecutor::startSelectedOperations(folderoperation::OperationType type,
                                                   bool onRight)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree || !ctx_.pairedResults
        || !ctx_.pairedResults->leftView() || !ctx_.pairedResults->leftView()->selectionModel()) {
        return;
    }
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    const auto& entries = ctx_.tree->entries();
    folderoperation::Plan plan;
    plan.leftRoot = roots.first;
    plan.rightRoot = roots.second;
    QVector<QPair<QString, QString>> archiveDeletes;
    const QVector<int> sel = ctx_.tree->selectedIndices();
    for (int entryIndex : sel) {
        const foldercompare::FolderEntry& entry = entries.at(entryIndex);
        if (entry.isDirectory) continue;
        const QString source = onRight ? entry.rightPath : entry.leftPath;
        if (source.isEmpty()) continue;
        QString archPath, innerPath;
        if (type == folderoperation::DeleteFile
            && splitVirtualArchivePath(source, &archPath, &innerPath)) {
            archiveDeletes.append({archPath, innerPath});
            continue;
        }
        folderoperation::Operation operation;
        operation.type = type;
        operation.sourcePath = source;
        operation.relativePath = entry.relativePath;
        operation.expectedSize = onRight ? entry.rightSize : entry.leftSize;
        operation.expectedModifiedMs = onRight ? entry.rightModifiedMs : entry.leftModifiedMs;
        if (type == folderoperation::MoveFile) {
            operation.destinationPath = QDir(onRight ? roots.first : roots.second)
                .filePath(entry.relativePath);
            if (onRight) {
                operation.targetSize = entry.leftPath.isEmpty() ? -1 : entry.leftSize;
                operation.targetModifiedMs = entry.leftModifiedMs;
            } else {
                operation.targetSize = entry.rightPath.isEmpty() ? -1 : entry.rightSize;
                operation.targetModifiedMs = entry.rightModifiedMs;
            }
        }
        plan.operations.append(operation);
    }
    if (!archiveDeletes.isEmpty() && plan.operations.isEmpty()) {
        const auto answer = QMessageBox::question(
            ctx_.hostWidget,
            text("确认删除压缩包条目"),
            text("确定从%1压缩包中永久删除选中的 %2 个内部条目吗？")
                .arg(onRight ? text("右侧") : text("左侧"))
                .arg(archiveDeletes.size()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || (ctx_.isBusy && ctx_.isBusy())) return;
        if (ctx_.statusLabel) ctx_.statusLabel->setText(text("正在后台删除压缩包条目..."));
        if (ctx_.progressBar) ctx_.progressBar->setRange(0, 0);
        auto okCount = std::make_shared<int>(0);
        QPointer<FolderActionExecutor> self(this);
        operationTaskHost_->start(
            [archiveDeletes, okCount](const std::atomic_bool& cancel,
                                      const comparetask::AsyncTaskHost::ProgressReporter&) {
                return folderarchiveops::executeDeleteBatch(archiveDeletes, cancel, okCount);
            },
            [self, okCount](const comparetask::AsyncTaskOutcome& out) {
                if (!self) return;
                if (self->ctx_.setRunning) self->ctx_.setRunning(false);
                if (self->ctx_.progressBar) self->ctx_.progressBar->setRange(0, 1000);
                if (out.canceled) {
                    if (*okCount > 0) {
                        if (self->ctx_.statusLabel)
                            self->ctx_.statusLabel->setText(text("已取消删除压缩包条目（取消前已删除 %1 个条目），正在刷新...").arg(*okCount));
                        if (self->ctx_.requestCompare) self->ctx_.requestCompare();
                    } else if (self->ctx_.statusLabel) {
                        self->ctx_.statusLabel->setText(text("已取消删除压缩包条目。"));
                    }
                    return;
                }
                if (!out.ok) {
                    const QString msg = (*okCount > 0)
                        ? out.error + text("\n\n此前已成功删除 %1 个条目，已刷新视图。").arg(*okCount)
                        : out.error;
                    QMessageBox::warning(self->ctx_.hostWidget, text("删除压缩包条目失败"), msg);
                    if (self->ctx_.statusLabel) self->ctx_.statusLabel->setText(text("删除压缩包条目失败：") + out.error);
                    if (*okCount > 0 && self->ctx_.requestCompare) self->ctx_.requestCompare();
                    return;
                }
                if (self->ctx_.statusLabel)
                    self->ctx_.statusLabel->setText(text("已删除 %1 个压缩包条目，正在刷新...").arg(*okCount));
                if (self->ctx_.requestCompare) self->ctx_.requestCompare();
            });
        if (ctx_.setRunning) ctx_.setRunning(true);
        return;
    }
    if (plan.operations.isEmpty()) {
        QMessageBox::information(ctx_.hostWidget,
                                 text("没有可操作文件"),
                                 text("所选结果在指定侧没有普通文件。"));
        return;
    }
    QStringList preview;
    const int previewCount = qMin(8, plan.operations.size());
    for (int i = 0; i < previewCount; ++i) {
        preview.append(text("• ") + plan.operations.at(i).relativePath);
    }
    if (plan.operations.size() > previewCount) {
        preview.append(text("• 其余 %1 个文件").arg(plan.operations.size() - previewCount));
    }
    const QString side = onRight ? text("右侧 B") : text("左侧 A");
    const QString boundary = type == folderoperation::DeleteFile
        ? text("删除只尝试移入系统回收站；失败时停止，不会永久删除。")
        : text("目标侧同名文件会先安全复制替换，确认完成后才删除源文件。");
    startOperationPlan(
        plan,
        text("将对 %1 的 %2 个文件执行“%3”：\n%4\n\n%5\n是否继续？")
            .arg(side)
            .arg(plan.operations.size())
            .arg(folderoperation::operationName(type))
            .arg(preview.join(QLatin1Char('\n')))
            .arg(boundary),
        true,
        true);
}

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
                             text("存在未完成任务"),
                             text("当前文件夹仍有未完成的文件操作。请先恢复、重试或放弃该任务。"));
        updateRecoveryButtons();
        return;
    }
    QString error;
    if (prepareNewPlan && !folderoperation::preparePlan(&plan, &error)) {
        QMessageBox::warning(ctx_.hostWidget, text("文件操作计划无效"), error);
        return;
    }
    if (askConfirmation) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            ctx_.hostWidget,
            text("确认文件操作"),
            confirmationText,
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || (ctx_.isBusy && ctx_.isBusy())) return;
    }
    if (!folderoperation::savePlan(path, plan, &error)) {
        QMessageBox::warning(ctx_.hostWidget, text("无法保存恢复记录"), error);
        return;
    }

    refreshAfterOperation_ = false;
    pendingPostRefreshStatus_.clear();
    pendingSaveSyncState_ = false;
    pendingSyncLeftRoot_.clear();
    pendingSyncRightRoot_.clear();
    operationPaused_ = false;
    if (ctx_.pauseButton) ctx_.pauseButton->setText(text("暂停操作"));
    if (ctx_.progressBar) {
        ctx_.progressBar->setRange(0, 1000);
        ctx_.progressBar->setValue(0);
    }
    if (ctx_.statusLabel) ctx_.statusLabel->setText(text("正在准备文件操作..."));
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(
            QDateTime::currentDateTime().toString(text("HH:mm:ss "))
            + text("开始文件操作计划：%1 个待处理项，恢复记录 %2。")
                  .arg(folderoperation::pendingOperationCount(plan))
                  .arg(path));
        int loggedItems = 0;
        int suppressedItems = 0;
        for (const folderoperation::Operation& operation : std::as_const(plan.operations)) {
            if (operation.state != folderoperation::Completed) {
                if (loggedItems < 50) {
                    ctx_.logView->appendPlainText(text("  %1：%2")
                                                      .arg(folderoperation::operationName(operation.type),
                                                           operation.relativePath));
                    ++loggedItems;
                } else {
                    ++suppressedItems;
                }
            }
        }
        if (suppressedItems > 0) {
            ctx_.logView->appendPlainText(text("  ... 其余 %1 项已省略显示").arg(suppressedItems));
        }
    }
    auto pauseGate = std::make_shared<OperationPauseGate>();
    operationPause_ = pauseGate;
    auto planBox = std::make_shared<folderoperation::Plan>(plan);
    auto resultBox = std::make_shared<folderoperation::Result>();
    const QString opLeftRoot = plan.leftRoot;
    const QString opRightRoot = plan.rightRoot;
    QPointer<FolderActionExecutor> self(this);
    operationTaskHost_->start(
        [self, planBox, path, pauseGate, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const auto isCanceled = [&canceled, pauseGate]() {
                return canceled.load(std::memory_order_acquire)
                    || pauseGate->canceled.load(std::memory_order_acquire);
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
                [self, &isCanceled](const folderoperation::Progress& progress) {
                    if (isCanceled() || !self) return;
                    QMetaObject::invokeMethod(
                        self,
                        [self, progress]() {
                            if (self && self->operationTaskHost_ && self->operationTaskHost_->isRunning()) {
                                self->updateOperationProgress(progress.operationsTotal,
                                                              progress.operationsCompleted,
                                                              progress.bytesTotal,
                                                              progress.bytesCompleted,
                                                              progress.currentPath,
                                                              progress.currentAction);
                            }
                        },
                        Qt::QueuedConnection);
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || isCanceled();
            out.error = resultBox->error;
            return out;
        },
        [self, resultBox, persistSyncState, opLeftRoot, opRightRoot](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->operationPause_.reset();
            self->operationPaused_ = false;
            if (self->ctx_.pauseButton) self->ctx_.pauseButton->setText(text("暂停操作"));
            if (out.canceled || resultBox->canceled) {
                self->operationsCanceled();
            } else if (!out.ok || !resultBox->ok) {
                self->operationsFailed(out.error);
            } else {
                if (persistSyncState) {
                    self->pendingSaveSyncState_ = true;
                    self->pendingSyncLeftRoot_ = opLeftRoot;
                    self->pendingSyncRightRoot_ = opRightRoot;
                }
                self->operationsCompleted();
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

void FolderActionExecutor::renameSelected(bool onRight)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree || !ctx_.pairedResults
        || !ctx_.pairedResults->leftView() || !ctx_.pairedResults->leftView()->selectionModel()) {
        return;
    }
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    const auto& entries = ctx_.tree->entries();
    QVector<foldercompare::FolderEntry> targets;
    const QVector<int> sel = ctx_.tree->selectedIndices();
    for (int entryIndex : sel) {
        const foldercompare::FolderEntry& entry = entries.at(entryIndex);
        const QString source = onRight ? entry.rightPath : entry.leftPath;
        if (!source.isEmpty()) targets.append(entry);
    }
    if (targets.isEmpty()) {
        QMessageBox::information(ctx_.hostWidget,
                                 text("没有可重命名文件"),
                                 text("所选结果在指定侧没有普通文件。"));
        return;
    }
    if (targets.size() > 1) {
        BatchRenameDialog dialog(targets, onRight, roots.first, roots.second, ctx_.hostWidget);
        if (dialog.exec() != QDialog::Accepted) return;
        startOperationPlan(dialog.plan(), QString(), false, true);
        return;
    }
    const foldercompare::FolderEntry& entry = targets.first();
    const QString source = onRight ? entry.rightPath : entry.leftPath;
    bool accepted = false;
    const QString currentName = QFileInfo(source).fileName();
    const QString newName = QInputDialog::getText(
        ctx_.hostWidget,
        onRight ? text("重命名右侧文件") : text("重命名左侧文件"),
        text("新文件名："),
        QLineEdit::Normal,
        currentName,
        &accepted).trimmed();
    if (!accepted) return;
    QString nameError;
    if (!folderrename::isValidName(newName, &nameError)) {
        QMessageBox::warning(ctx_.hostWidget, text("文件名无效"), nameError);
        return;
    }
    if (newName == currentName) {
        QMessageBox::information(ctx_.hostWidget, text("文件名未变化"), text("新文件名与当前文件名相同。"));
        return;
    }
    folderoperation::Plan plan;
    plan.leftRoot = roots.first;
    plan.rightRoot = roots.second;
    folderoperation::Operation operation;
    operation.type = folderoperation::RenameFile;
    operation.sourcePath = source;
    operation.destinationPath = QFileInfo(source).dir().filePath(newName);
    operation.relativePath = entry.relativePath;
    plan.operations.append(operation);
    startOperationPlan(plan,
                       text("将“%1”重命名为“%2”。\n目标已存在时会停止，不会覆盖。是否继续？")
                           .arg(currentName, newName),
                       true,
                       true);
}

bool FolderActionExecutor::beginInlineRename(int row, bool onRight)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree || !ctx_.tree->model() || !ctx_.pairedResults) {
        return false;
    }
    FolderResultModel* model = ctx_.tree->model();
    const auto& entries = ctx_.tree->entries();
    if (row < 0 || row >= model->rowCount()) return false;
    const QModelIndex idx0 = model->index(row, 0);
    const int entryIndex = idx0.data(Qt::UserRole).toInt();
    if (entryIndex < 0 || entryIndex >= entries.size()) return false;
    const foldercompare::FolderEntry& entry = entries.at(entryIndex);
    if (entry.isDirectory) return false;
    const QString targetPath = onRight ? entry.rightPath : entry.leftPath;
    if (targetPath.isEmpty() || isVirtualPath(targetPath)) {
        if (ctx_.statusLabel) ctx_.statusLabel->setText(text("当前侧没有可原地重命名的本地文件。"));
        return false;
    }
    QTableView* view = onRight ? ctx_.pairedResults->rightView() : ctx_.pairedResults->leftView();
    if (!view) return false;
    model->armInlineEdit(row, onRight ? 2 : 1);
    const QModelIndex editIdx = model->index(row, 1);
    view->setFocus();
    view->setCurrentIndex(editIdx);
    view->edit(editIdx);
    if (!view->viewport() || !view->viewport()->findChild<QLineEdit*>()) {
        model->disarmInlineEdit();
        return false;
    }
    return true;
}

void FolderActionExecutor::commitInlineRename(int entryIndex, bool onRight, const QString& newName)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree) return;
    const auto& entries = ctx_.tree->entries();
    if (entryIndex < 0 || entryIndex >= entries.size()) return;
    const foldercompare::FolderEntry& entry = entries.at(entryIndex);
    if (entry.isDirectory) return;
    const QString source = onRight ? entry.rightPath : entry.leftPath;
    if (source.isEmpty() || isVirtualPath(source)) return;
    const QString currentName = QFileInfo(source).fileName();
    const QString trimmed = newName.trimmed();
    if (trimmed.isEmpty() || trimmed == currentName) return;

    QString nameError;
    if (!folderrename::isValidName(trimmed, &nameError)) {
        if (ctx_.statusLabel) ctx_.statusLabel->setText(text("重命名失败：") + nameError);
        QMessageBox::warning(ctx_.hostWidget, text("文件名无效"), nameError);
        return;
    }
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    folderoperation::Plan plan;
    plan.leftRoot = roots.first;
    plan.rightRoot = roots.second;
    folderoperation::Operation op;
    op.type = folderoperation::RenameFile;
    op.sourcePath = source;
    op.destinationPath = QFileInfo(source).dir().filePath(trimmed);
    op.relativePath = entry.relativePath;
    plan.operations.append(op);
    startOperationPlan(plan, QString(), false, true);
}

void FolderActionExecutor::touchSelected()
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree) return;
    const auto& entries = ctx_.tree->entries();
    const QVector<int> indices = ctx_.tree->selectedIndices();
    int fileCount = 0;
    for (int idx : indices) {
        if (idx >= 0 && idx < entries.size() && !entries.at(idx).isDirectory) ++fileCount;
    }
    if (fileCount == 0) {
        QMessageBox::information(ctx_.hostWidget, text("修改时间戳与属性"),
                                 text("请先选择至少一个文件条目（目录本身不支持批量修改时间戳）。"));
        return;
    }

    FolderTouchDialog dlg(fileCount, ctx_.hostWidget);
    if (dlg.exec() != QDialog::Accepted) return;
    const FolderTouchOptions opts = dlg.options();
    if (opts.timeAction == FolderTouchOptions::TimeAction::Keep
        && opts.readOnlyAction == FolderTouchOptions::ReadOnlyAction::Keep) {
        return;
    }

    int updated = 0;
    QStringList errors;
    QStringList touchedRels;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const bool affectLeft = opts.sideScope != FolderTouchOptions::SideScope::RightOnly;
    const bool affectRight = opts.sideScope != FolderTouchOptions::SideScope::LeftOnly;

    const auto applyToPath = [&](const QString& path, bool applyTime, qint64 targetMs) -> bool {
        if (path.isEmpty()) return false;
        bool changed = false;
        QString err;
        if (opts.readOnlyAction == FolderTouchOptions::ReadOnlyAction::ClearReadOnly) {
            if (foldercompare::setFileReadOnly(path, false, &err)) changed = true;
            else errors << err;
        }
        if (applyTime) {
            if (foldercompare::touchFile(path, targetMs, &err)) changed = true;
            else errors << err;
        }
        if (opts.readOnlyAction == FolderTouchOptions::ReadOnlyAction::SetReadOnly) {
            if (foldercompare::setFileReadOnly(path, true, &err)) changed = true;
            else errors << err;
        }
        return changed;
    };

    for (int idx : indices) {
        if (idx < 0 || idx >= entries.size()) continue;
        const foldercompare::FolderEntry& e = entries.at(idx);
        if (e.isDirectory) continue;
        bool entryChanged = false;
        if (opts.timeAction == FolderTouchOptions::TimeAction::CopyLeftToRight) {
            if (!e.leftPath.isEmpty() && !e.rightPath.isEmpty() && e.leftModifiedMs >= 0) {
                if (applyToPath(e.rightPath, true, e.leftModifiedMs)) { ++updated; entryChanged = true; }
            }
        } else if (opts.timeAction == FolderTouchOptions::TimeAction::CopyRightToLeft) {
            if (!e.leftPath.isEmpty() && !e.rightPath.isEmpty() && e.rightModifiedMs >= 0) {
                if (applyToPath(e.leftPath, true, e.rightModifiedMs)) { ++updated; entryChanged = true; }
            }
        } else {
            const bool applyTime = (opts.timeAction != FolderTouchOptions::TimeAction::Keep);
            const qint64 targetMs = (opts.timeAction == FolderTouchOptions::TimeAction::SetCustom)
                ? opts.customMs : nowMs;
            if (affectLeft && !e.leftPath.isEmpty()) {
                if (applyToPath(e.leftPath, applyTime, targetMs)) { ++updated; entryChanged = true; }
            }
            if (affectRight && !e.rightPath.isEmpty()) {
                if (applyToPath(e.rightPath, applyTime, targetMs)) { ++updated; entryChanged = true; }
            }
        }
        if (entryChanged && e.rightRelativePath.isEmpty()) {
            touchedRels.append(e.relativePath);
        }
    }
    if (!errors.isEmpty()) {
        QMessageBox::warning(ctx_.hostWidget, text("部分时间戳/属性修改失败"),
                             errors.mid(0, 5).join(QLatin1Char('\n')));
    }
    if (updated > 0) {
        pendingPostRefreshStatus_ = text("已更新 %1 个文件的时间戳/属性").arg(updated);
        const bool overridesEmpty = !ctx_.alignmentOverridesEmpty || ctx_.alignmentOverridesEmpty();
        if (!touchedRels.isEmpty() && overridesEmpty && touchedRels.size() <= 200) {
            if (ctx_.requestRefreshPaths) ctx_.requestRefreshPaths(touchedRels, {});
        } else if (ctx_.requestCompare) {
            ctx_.requestCompare();
        }
    }
}

void FolderActionExecutor::togglePause()
{
    if (!operationTaskHost_ || !operationTaskHost_->isRunning() || !operationPause_) return;
    if (operationPaused_) {
        operationPause_->resume();
        if (ctx_.pauseButton) ctx_.pauseButton->setEnabled(false);
        if (ctx_.statusLabel) ctx_.statusLabel->setText(text("正在继续文件操作..."));
    } else {
        operationPause_->requestPause();
        if (ctx_.pauseButton) ctx_.pauseButton->setEnabled(false);
        if (ctx_.statusLabel) ctx_.statusLabel->setText(text("将在当前文件提交后暂停..."));
    }
}

void FolderActionExecutor::operationPauseChanged(bool paused)
{
    operationPaused_ = paused;
    if (ctx_.pauseButton) {
        ctx_.pauseButton->setText(paused ? text("继续操作") : text("暂停操作"));
        ctx_.pauseButton->setEnabled(operationTaskHost_ && operationTaskHost_->isRunning());
    }
    if (ctx_.statusLabel) {
        ctx_.statusLabel->setText(paused ? text("文件操作已在文件边界暂停。") : text("文件操作已继续。"));
    }
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                      + (paused ? text("文件操作已暂停。") : text("文件操作已继续。")));
    }
}

void FolderActionExecutor::updateOperationProgress(quint64 operationsTotal,
                                                   quint64 operationsCompleted,
                                                   quint64 bytesTotal,
                                                   quint64 bytesCompleted,
                                                   const QString& currentPath,
                                                   const QString& currentAction)
{
    const quint64 value = bytesTotal == 0
        ? (operationsTotal == 0 ? 0 : operationsCompleted * 1000 / operationsTotal)
        : qMin<quint64>(1000, bytesCompleted * 1000 / bytesTotal);
    if (ctx_.progressBar) ctx_.progressBar->setValue(static_cast<int>(value));
    if (ctx_.statusLabel) {
        ctx_.statusLabel->setText(text("正在%1：%2；已完成 %3 / %4 项，%5 / %6")
                                      .arg(currentAction,
                                           currentPath,
                                           QString::number(operationsCompleted),
                                           QString::number(operationsTotal),
                                           formatSize(static_cast<qint64>(bytesCompleted)),
                                           formatSize(static_cast<qint64>(bytesTotal))));
    }
}

void FolderActionExecutor::operationsCompleted()
{
    refreshAfterOperation_ = true;
    if (ctx_.statusLabel) ctx_.statusLabel->setText(text("文件操作完成，正在刷新比较结果..."));
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                      + text("文件操作计划全部完成，恢复记录已清除。"));
    }
}

void FolderActionExecutor::operationsCanceled()
{
    refreshAfterOperation_ = true;
    const QString msg = text("文件操作已取消；已提交项保留，未完成项可恢复。");
    pendingPostRefreshStatus_ = msg;
    if (ctx_.statusLabel) ctx_.statusLabel->setText(msg);
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                      + text("文件操作已取消，恢复记录已保留。"));
    }
}

void FolderActionExecutor::operationsFailed(const QString& error)
{
    refreshAfterOperation_ = true;
    const QString msg = text("文件操作失败：") + error + text("；失败项可重试。");
    pendingPostRefreshStatus_ = msg;
    if (ctx_.statusLabel) ctx_.statusLabel->setText(msg);
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                      + text("文件操作失败：") + error);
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
        QMessageBox::warning(ctx_.hostWidget, text("无法恢复文件操作"), error);
        updateRecoveryButtons();
        return;
    }
    startOperationPlan(plan, QString(), false, false);
}

void FolderActionExecutor::retryOperations()
{
    resumeOperations();
}

void FolderActionExecutor::discardOperationRecovery()
{
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    if ((ctx_.isBusy && ctx_.isBusy()) || roots.first.isEmpty() || roots.second.isEmpty()) return;
    const QMessageBox::StandardButton answer = QMessageBox::question(
        ctx_.hostWidget,
        text("放弃恢复"),
        text("只会删除未完成任务的恢复记录，不会回滚或删除已提交文件。是否继续？"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    QString error;
    if (!folderoperation::discardPlan(folderoperation::journalPath(roots.first, roots.second), &error)) {
        QMessageBox::warning(ctx_.hostWidget, text("无法放弃恢复"), error);
        return;
    }
    if (ctx_.statusLabel) ctx_.statusLabel->setText(text("已放弃未完成任务的恢复记录；已提交文件保持不变。"));
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                      + text("已放弃文件操作恢复记录。"));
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

bool FolderActionExecutor::copyRel(const QString& relPath, bool toRight, QString* error)
{
    if (ctx_.isBusy && ctx_.isBusy()) {
        if (error) *error = text("父文件夹正在运行任务，请稍后再试。");
        return false;
    }
    if (!ctx_.tree) {
        if (error) *error = text("未初始化结果模型。");
        return false;
    }
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    auto& entries = ctx_.tree->entries();
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    int entryIndex = -1;
    for (int i = 0; i < entries.size(); ++i) {
        if (!entries.at(i).isDirectory
            && QString::compare(QDir::fromNativeSeparators(entries.at(i).relativePath),
                                normRel, Qt::CaseInsensitive) == 0) {
            entryIndex = i;
            break;
        }
    }
    if (entryIndex < 0) {
        if (error) *error = text("未在当前文件夹结果中找到目标文件。");
        return false;
    }
    foldercompare::FolderEntry& entry = entries[entryIndex];
    const QString source = toRight ? entry.leftPath : entry.rightPath;
    if (source.isEmpty()) {
        if (error) {
            *error = toRight ? text("左侧不存在该文件，无法复制到右侧。")
                             : text("右侧不存在该文件，无法复制到左侧。");
        }
        return false;
    }
    const QString dest = QDir(toRight ? roots.second : roots.first).filePath(entry.relativePath);
    folderoperation::Plan plan;
    plan.leftRoot = roots.first;
    plan.rightRoot = roots.second;
    folderoperation::Operation op;
    op.type = folderoperation::CopyFile;
    op.sourcePath = source;
    op.destinationPath = dest;
    op.relativePath = entry.relativePath;
    op.expectedSize = toRight ? entry.leftSize : entry.rightSize;
    op.expectedModifiedMs = toRight ? entry.leftModifiedMs : entry.rightModifiedMs;
    if (toRight) {
        op.targetSize = entry.rightPath.isEmpty() ? -1 : entry.rightSize;
        op.targetModifiedMs = entry.rightModifiedMs;
    } else {
        op.targetSize = entry.leftPath.isEmpty() ? -1 : entry.leftSize;
        op.targetModifiedMs = entry.leftModifiedMs;
    }
    plan.operations.append(op);
    QString planError;
    if (!folderoperation::preparePlan(&plan, &planError)) {
        if (error) *error = planError;
        return false;
    }
    const folderoperation::Result res = folderoperation::executePlan(&plan, QString(), 1024 * 1024);
    if (!res.ok) {
        if (error) *error = res.error.isEmpty() ? text("复制失败。") : res.error;
        return false;
    }
    const QFileInfo dstInfo(dest);
    if (toRight) {
        entry.rightPath = dest;
        entry.rightSize = dstInfo.size();
        entry.rightModifiedMs = dstInfo.lastModified().toMSecsSinceEpoch();
    } else {
        entry.leftPath = dest;
        entry.leftSize = dstInfo.size();
        entry.leftModifiedMs = dstInfo.lastModified().toMSecsSinceEpoch();
    }
    entry.status = foldercompare::Equal;
    entry.detail.clear();
    ctx_.tree->model()->refreshModel();
    ctx_.tree->refreshTable();
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                      + (toRight ? text("子会话已复制到右侧：") : text("子会话已复制到左侧："))
                                      + entry.relativePath);
    }
    return true;
}

QString FolderActionExecutor::resolveVirtualPath(const QString& rawPath,
                                                 bool* isSnapshotOut,
                                                 QString* error)
{
    if (isSnapshotOut) *isSnapshotOut = false;
    if (rawPath.isEmpty()) return QString();

    const int hashPos = rawPath.indexOf(QLatin1Char('#'));
    if (hashPos > 0) {
        const QString snapPrefix = rawPath.left(hashPos);
        if (foldercompare::isSnapshotPath(snapPrefix)) {
            if (isSnapshotOut) *isSnapshotOut = true;
            return QString();
        }
    }

    const int bangPos = rawPath.indexOf(QLatin1Char('!'));
    if (bangPos > 0) {
        const QString archivePath = rawPath.left(bangPos);
        const QString innerPath = rawPath.mid(bangPos + 1);
        if (archivecompare::isSupportedArchivePath(archivePath) && !innerPath.isEmpty()) {
            if (!virtualExtractDir_ || !virtualExtractDir_->isValid()) {
                virtualExtractDir_ = std::make_unique<QTemporaryDir>(
                    QDir::tempPath() + QStringLiteral("/Compare_folder_arch_XXXXXX"));
            }
            if (!virtualExtractDir_->isValid()) {
                if (error) *error = text("无法创建归档预览临时目录。");
                return QString();
            }
            static quint64 extractCounter = 0;
            const QString leafName = QFileInfo(innerPath).fileName();
            const QString subDir = virtualExtractDir_->filePath(
                QStringLiteral("item_%1").arg(++extractCounter));
            QDir().mkpath(subDir);
            const QString outFile = QDir(subDir).filePath(
                leafName.isEmpty() ? QStringLiteral("entry.bin") : leafName);
            constexpr quint64 kMaxExtractBytes = 64ull * 1024ull * 1024ull;
            if (!archivecompare::extractEntry(archivePath, innerPath, outFile, kMaxExtractBytes, error)) {
                return QString();
            }
            QFile::setPermissions(outFile, QFileDevice::ReadOwner | QFileDevice::ReadUser);
            return outFile;
        }
    }
    return rawPath;
}

QString FolderActionExecutor::takePendingPostRefreshStatus()
{
    const QString result = pendingPostRefreshStatus_;
    pendingPostRefreshStatus_.clear();
    return result;
}

void FolderActionExecutor::clearPendingSyncState()
{
    pendingSaveSyncState_ = false;
    pendingSyncLeftRoot_.clear();
    pendingSyncRightRoot_.clear();
}

void FolderActionExecutor::handlePostCompareSyncState(
    const QVector<foldercompare::FolderEntry>& entries,
    const QString& leftRoot,
    const QString& rightRoot)
{
    if (!pendingSaveSyncState_) return;
    pendingSaveSyncState_ = false;
    const QString cleanLeft = QDir::cleanPath(QFileInfo(leftRoot).absoluteFilePath());
    const QString cleanRight = QDir::cleanPath(QFileInfo(rightRoot).absoluteFilePath());
    const QString targetLeft = QDir::cleanPath(QFileInfo(pendingSyncLeftRoot_).absoluteFilePath());
    const QString targetRight = QDir::cleanPath(QFileInfo(pendingSyncRightRoot_).absoluteFilePath());
    pendingSyncLeftRoot_.clear();
    pendingSyncRightRoot_.clear();
    if (cleanLeft.compare(targetLeft, Qt::CaseInsensitive) != 0
        || cleanRight.compare(targetRight, Qt::CaseInsensitive) != 0) {
        return;
    }
    const foldersync::SyncState state =
        foldersync::captureSyncState(entries, leftRoot, rightRoot, false);
    QString saveError;
    const QString statePath = foldersync::syncStatePath(leftRoot, rightRoot);
    if (foldersync::saveSyncState(statePath, state, &saveError)) {
        if (ctx_.logView) {
            ctx_.logView->appendPlainText(
                QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                + text("已更新双向同步基线状态（%1 项）。").arg(state.entries.size()));
        }
    } else if (ctx_.logView) {
        ctx_.logView->appendPlainText(
            QDateTime::currentDateTime().toString(text("HH:mm:ss "))
            + text("保存双向同步基线失败：%1").arg(saveError));
    }
}
