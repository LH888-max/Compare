#include "foldercomparedialog_internal.h"
#include "archivecomparer.h"
#include "archivewriter.h"
#include "foldersyncpanel.h"

using namespace foldercomparedialog_detail;

namespace {

bool splitVirtualArchivePath(const QString& path, QString* archOut, QString* innerOut)
{
    int bang = path.indexOf(QLatin1Char('!'));
    while (bang > 0 && bang + 1 < path.size()) {
        const QString candidate = path.left(bang);
        if (QFileInfo(candidate).isFile() && archivewriter::isWritableArchivePath(candidate)) {
            if (archOut) *archOut = candidate;
            if (innerOut) *innerOut = path.mid(bang + 1);
            return true;
        }
        bang = path.indexOf(QLatin1Char('!'), bang + 1);
    }
    return false;
}

bool resolveTargetArchiveInRoot(const QString& rootDir,
                                const QString& relativePath,
                                QString* archOut,
                                QString* innerOut)
{
    const QString norm = QDir::fromNativeSeparators(relativePath);
    int slash = norm.indexOf(QLatin1Char('/'));
    while (slash > 0) {
        const QString prefix = norm.left(slash);
        const QString candidate = QDir(rootDir).filePath(prefix);
        if (QFileInfo(candidate).isFile() && archivewriter::isWritableArchivePath(candidate)) {
            if (archOut) *archOut = candidate;
            if (innerOut) *innerOut = norm.mid(slash + 1);
            return true;
        }
        slash = norm.indexOf(QLatin1Char('/'), slash + 1);
    }
    return false;
}

struct VirtualArchiveCopyOp {
    bool srcIsArchive = false;
    bool dstIsArchive = false;
    QString srcPath;
    QString srcInner;
    QString dstPath;
    QString dstInner;
    QString relPath;
};

} // namespace

void FolderCompareDialog::copyLeftSide()
{
    startCopy(false);
}

void FolderCompareDialog::copyRightSide()
{
    startCopy(true);
}

void FolderCompareDialog::moveLeftSide()
{
    startSelectedOperations(folderoperation::MoveFile, true);
}

void FolderCompareDialog::moveRightSide()
{
    startSelectedOperations(folderoperation::MoveFile, false);
}

void FolderCompareDialog::deleteSelectedLeft()
{
    startSelectedOperations(folderoperation::DeleteFile, false);
}

void FolderCompareDialog::deleteSelectedRight()
{
    startSelectedOperations(folderoperation::DeleteFile, true);
}

void FolderCompareDialog::startCopy(bool toRight)
{
    if (busy()) return;
    folderoperation::Plan plan;
    plan.leftRoot = leftRoot_;
    plan.rightRoot = rightRoot_;
    QVector<VirtualArchiveCopyOp> archiveOps;
    for (int entryIndex : selectedIndices()) {
        const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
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
                toRight ? rightRoot_ : leftRoot_, entry.relativePath, &dstArch, &dstInner);
        }
        if (srcVirt || dstVirt) {
            VirtualArchiveCopyOp aop;
            aop.srcIsArchive = srcVirt;
            aop.dstIsArchive = dstVirt;
            aop.srcPath = srcVirt ? srcArch : source;
            aop.srcInner = srcInner;
            aop.dstPath = dstVirt ? dstArch : QDir(toRight ? rightRoot_ : leftRoot_).filePath(entry.relativePath);
            aop.dstInner = dstInner;
            aop.relPath = entry.relativePath;
            archiveOps.append(aop);
            continue;
        }

        folderoperation::Operation operation;
        operation.type = folderoperation::CopyFile;
        operation.sourcePath = source;
        operation.destinationPath = QDir(toRight ? rightRoot_ : leftRoot_)
                                        .filePath(entry.relativePath);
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
            this,
            text("不支持混合选择"),
            text("当前同时选中了普通文件（%1 项）和压缩包内部条目（%2 项）。请分开选择后再执行复制，以免遗漏条目。")
                .arg(plan.operations.size())
                .arg(archiveOps.size()));
        return;
    }
    if (!archiveOps.isEmpty() && plan.operations.isEmpty()) {
        const auto answer = QMessageBox::question(
            this,
            text("确认归档条目复制"),
            text("将跨侧写入 %1 个压缩包内部条目到%2（目标压缩包将原子更新）。是否继续？")
                .arg(archiveOps.size())
                .arg(toRight ? text("右侧") : text("左侧")),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || busy()) return;
        statusLabel_->setText(text("正在后台更新压缩包条目..."));
        progressBar_->setRange(0, 0);
        auto errBox = std::make_shared<QString>();
        auto okCount = std::make_shared<int>(0);
        operationTaskHost_->start(
            [archiveOps, errBox, okCount](const std::atomic_bool& cancel,
                                          const comparetask::AsyncTaskHost::ProgressReporter&) {
                comparetask::AsyncTaskOutcome out;
                QHash<QString, QVector<VirtualArchiveCopyOp>> byDestArchive;
                QStringList destOrder;
                QVector<VirtualArchiveCopyOp> extractOnly;
                for (const VirtualArchiveCopyOp& op : archiveOps) {
                    if (op.dstIsArchive) {
                        QString key = QFileInfo(op.dstPath).absoluteFilePath();
#ifdef Q_OS_WIN
                        key = key.toLower();
#endif
                        if (!byDestArchive.contains(key)) destOrder.append(key);
                        byDestArchive[key].append(op);
                    } else if (op.srcIsArchive) {
                        extractOnly.append(op);
                    }
                }
                for (const VirtualArchiveCopyOp& op : extractOnly) {
                    if (cancel.load(std::memory_order_acquire)) {
                        out.canceled = true;
                        return out;
                    }
                    QString err;
                    QDir().mkpath(QFileInfo(op.dstPath).absolutePath());
                    if (!archivecompare::extractEntry(
                            op.srcPath, op.srcInner, op.dstPath, 512ull * 1024ull * 1024ull, &err)) {
                        *errBox = err.isEmpty() ? text("写入压缩包条目失败：") + op.relPath : err;
                        out.ok = false;
                        out.error = *errBox;
                        return out;
                    }
                    ++(*okCount);
                }
                // Batch all writes per destination archive into a single atomic modifyArchive call.
                for (const QString& key : destOrder) {
                    if (cancel.load(std::memory_order_acquire)) {
                        out.canceled = true;
                        return out;
                    }
                    const QVector<VirtualArchiveCopyOp>& group = byDestArchive.value(key);
                    const QString dstPath = group.first().dstPath;
                    QTemporaryDir tempDir;
                    QVector<archivewriter::WriteOperation> batchOps;
                    batchOps.reserve(group.size());
                    int tempIdx = 0;
                    for (const VirtualArchiveCopyOp& op : group) {
                        if (cancel.load(std::memory_order_acquire)) {
                            out.canceled = true;
                            return out;
                        }
                        archivewriter::WriteOperation wop;
                        wop.kind = archivewriter::WriteOperation::PutFile;
                        wop.entryPath = op.dstInner;
                        if (op.srcIsArchive) {
                            if (!tempDir.isValid()) {
                                *errBox = text("无法创建临时解压目录。");
                                out.ok = false;
                                out.error = *errBox;
                                return out;
                            }
                            const QString extracted = tempDir.filePath(QStringLiteral("entry_%1.bin").arg(tempIdx++));
                            QString err;
                            if (!archivecompare::extractEntry(
                                    op.srcPath, op.srcInner, extracted, 512ull * 1024ull * 1024ull, &err)) {
                                *errBox = err.isEmpty() ? text("写入压缩包条目失败：") + op.relPath : err;
                                out.ok = false;
                                out.error = *errBox;
                                return out;
                            }
                            wop.localSourcePath = extracted;
                        } else {
                            wop.localSourcePath = op.srcPath;
                        }
                        batchOps.append(wop);
                    }
                    QString err;
                    if (!archivewriter::modifyArchive(dstPath, batchOps, &err)) {
                        *errBox = err.isEmpty() ? text("写入压缩包条目失败：") + dstPath : err;
                        out.ok = false;
                        out.error = *errBox;
                        return out;
                    }
                    *okCount += group.size();
                }
                out.ok = true;
                return out;
            },
            [this, errBox, okCount](const comparetask::AsyncTaskOutcome& out) {
                setRunning(false);
                progressBar_->setRange(0, 1000);
                if (out.canceled) {
                    if (*okCount > 0) {
                        statusLabel_->setText(text("已取消压缩包条目写入（取消前已提交 %1 个条目），正在刷新...").arg(*okCount));
                        startCompare();
                    } else {
                        statusLabel_->setText(text("已取消压缩包条目写入。"));
                    }
                    return;
                }
                if (!out.ok) {
                    const QString msg = (*okCount > 0)
                        ? out.error + text("\n\n此前已成功提交 %1 个条目，已刷新视图。").arg(*okCount)
                        : out.error;
                    QMessageBox::warning(this, text("压缩包写入失败"), msg);
                    statusLabel_->setText(text("压缩包写入失败：") + out.error);
                    if (*okCount > 0) startCompare();
                    return;
                }
                statusLabel_->setText(text("已完成 %1 个压缩包条目写入，正在刷新...").arg(*okCount));
                startCompare();
            });
        setRunning(true);
        return;
    }
    if (plan.operations.isEmpty()) {
        QMessageBox::information(this,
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

void FolderCompareDialog::startCopyOperations(
    const QVector<foldercopy::CopyOperation>& operations,
    const QString& confirmationText,
    bool askConfirmation)
{
    folderoperation::Plan plan;
    plan.leftRoot = leftRoot_;
    plan.rightRoot = rightRoot_;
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

void FolderCompareDialog::startSelectedOperations(folderoperation::OperationType type,
                                                  bool onRight)
{
    if (busy() || !table_->selectionModel()) return;
    folderoperation::Plan plan;
    plan.leftRoot = leftRoot_;
    plan.rightRoot = rightRoot_;
    QVector<QPair<QString, QString>> archiveDeletes;
    for (int entryIndex : selectedIndices()) {
        const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
        if (entry.isDirectory) continue;
        const QString source = onRight ? entry.rightPath : entry.leftPath;
        if (source.isEmpty()) continue;
        QString archPath, innerPath;
        if (type == folderoperation::DeleteFile
            && splitVirtualArchivePath(source, &archPath, &innerPath)
            && archivewriter::isWritableArchivePath(archPath)) {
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
            operation.destinationPath = QDir(onRight ? leftRoot_ : rightRoot_)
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
            this,
            text("确认删除压缩包条目"),
            text("确定从%1压缩包中永久删除选中的 %2 个内部条目吗？")
                .arg(onRight ? text("右侧") : text("左侧"))
                .arg(archiveDeletes.size()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || busy()) return;
        statusLabel_->setText(text("正在后台删除压缩包条目..."));
        progressBar_->setRange(0, 0);
        auto okCount = std::make_shared<int>(0);
        operationTaskHost_->start(
            [archiveDeletes, okCount](const std::atomic_bool& cancel,
                                      const comparetask::AsyncTaskHost::ProgressReporter&) {
                comparetask::AsyncTaskOutcome out;
                QHash<QString, QPair<QString, QVector<archivewriter::WriteOperation>>> byArchive;
                QStringList order;
                for (const auto& pair : archiveDeletes) {
                    QString key = QFileInfo(pair.first).absoluteFilePath();
#ifdef Q_OS_WIN
                    key = key.toLower();
#endif
                    if (!byArchive.contains(key)) {
                        order.append(key);
                        byArchive.insert(key, {pair.first, {}});
                    }
                    archivewriter::WriteOperation wop;
                    wop.kind = archivewriter::WriteOperation::DeletePath;
                    wop.entryPath = pair.second;
                    wop.deleteDirectoryPrefix = false;
                    byArchive[key].second.append(wop);
                }
                // Batch all deletions per archive into a single atomic modifyArchive call.
                for (const QString& key : order) {
                    if (cancel.load(std::memory_order_acquire)) {
                        out.canceled = true;
                        return out;
                    }
                    const auto& entry = byArchive.value(key);
                    QString err;
                    if (!archivewriter::modifyArchive(entry.first, entry.second, &err)) {
                        out.ok = false;
                        out.error = err;
                        return out;
                    }
                    *okCount += entry.second.size();
                }
                out.ok = true;
                return out;
            },
            [this, okCount](const comparetask::AsyncTaskOutcome& out) {
                setRunning(false);
                progressBar_->setRange(0, 1000);
                if (out.canceled) {
                    if (*okCount > 0) {
                        statusLabel_->setText(text("已取消删除压缩包条目（取消前已删除 %1 个条目），正在刷新...").arg(*okCount));
                        startCompare();
                    } else {
                        statusLabel_->setText(text("已取消删除压缩包条目。"));
                    }
                    return;
                }
                if (!out.ok) {
                    const QString msg = (*okCount > 0)
                        ? out.error + text("\n\n此前已成功删除 %1 个条目，已刷新视图。").arg(*okCount)
                        : out.error;
                    QMessageBox::warning(this, text("删除压缩包条目失败"), msg);
                    statusLabel_->setText(text("删除压缩包条目失败：") + out.error);
                    if (*okCount > 0) startCompare();
                    return;
                }
                statusLabel_->setText(text("已删除 %1 个压缩包条目，正在刷新...").arg(*okCount));
                startCompare();
            });
        setRunning(true);
        return;
    }
    if (plan.operations.isEmpty()) {
        QMessageBox::information(this,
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

void FolderCompareDialog::startOperationPlan(folderoperation::Plan plan,
                                             const QString& confirmationText,
                                             bool askConfirmation,
                                             bool prepareNewPlan,
                                             bool persistSyncState)
{
    if (busy()) return;
    const QString path = folderoperation::journalPath(plan.leftRoot, plan.rightRoot);
    if (prepareNewPlan && QFileInfo::exists(path)) {
        QMessageBox::warning(this,
                             text("存在未完成任务"),
                             text("当前文件夹仍有未完成的文件操作。请先恢复、重试或放弃该任务。"));
        updateRecoveryButtons();
        return;
    }
    QString error;
    if (prepareNewPlan && !folderoperation::preparePlan(&plan, &error)) {
        QMessageBox::warning(this, text("文件操作计划无效"), error);
        return;
    }
    if (askConfirmation) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this,
            text("确认文件操作"),
            confirmationText,
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || busy()) return;
    }
    if (!folderoperation::savePlan(path, plan, &error)) {
        QMessageBox::warning(this, text("无法保存恢复记录"), error);
        return;
    }

    refreshAfterOperation_ = false;
    pendingPostRefreshStatus_.clear();
    pendingSaveSyncState_ = false;
    pendingSyncLeftRoot_.clear();
    pendingSyncRightRoot_.clear();
    operationPaused_ = false;
    pauseOperationsButton_->setText(text("暂停操作"));
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在准备文件操作..."));
    logView_->appendPlainText(
        QDateTime::currentDateTime().toString(text("HH:mm:ss "))
        + text("开始文件操作计划：%1 个待处理项，恢复记录 %2。")
              .arg(folderoperation::pendingOperationCount(plan))
              .arg(path));
    int loggedItems = 0;
    int suppressedItems = 0;
    for (const folderoperation::Operation& operation : plan.operations) {
        if (operation.state != folderoperation::Completed) {
            if (loggedItems < 50) {
                logView_->appendPlainText(text("  %1：%2")
                                              .arg(folderoperation::operationName(operation.type),
                                                   operation.relativePath));
                ++loggedItems;
            } else {
                ++suppressedItems;
            }
        }
    }
    if (suppressedItems > 0) {
        logView_->appendPlainText(text("  ... 其余 %1 项已省略显示").arg(suppressedItems));
    }
    auto pauseGate = std::make_shared<OperationPauseGate>();
    operationPause_ = pauseGate;
    auto planBox = std::make_shared<folderoperation::Plan>(plan);
    auto resultBox = std::make_shared<folderoperation::Result>();
    const QString opLeftRoot = plan.leftRoot;
    const QString opRightRoot = plan.rightRoot;
    operationTaskHost_->start(
        [this, planBox, path, pauseGate, resultBox](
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
                [this, pauseGate, &isCanceled]() {
                    QMutexLocker locker(&pauseGate->mutex);
                    if (!pauseGate->paused.load(std::memory_order_acquire)) {
                        return !isCanceled();
                    }
                    locker.unlock();
                    QMetaObject::invokeMethod(
                        this,
                        [this]() { operationPauseChanged(true); },
                        Qt::QueuedConnection);
                    locker.relock();
                    while (pauseGate->paused.load(std::memory_order_acquire) && !isCanceled()) {
                        pauseGate->cv.wait(&pauseGate->mutex);
                    }
                    const bool shouldContinue = !isCanceled();
                    locker.unlock();
                    QMetaObject::invokeMethod(
                        this,
                        [this]() { operationPauseChanged(false); },
                        Qt::QueuedConnection);
                    return shouldContinue;
                },
                isCanceled,
                [this, &isCanceled](const folderoperation::Progress& progress) {
                    if (isCanceled()) return;
                    QMetaObject::invokeMethod(
                        this,
                        [this, progress]() {
                            if (operationTaskHost_ && operationTaskHost_->isRunning()) {
                                updateOperationProgress(progress.operationsTotal,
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
        [this, resultBox, persistSyncState, opLeftRoot, opRightRoot](const comparetask::AsyncTaskOutcome& out) {
            operationPause_.reset();
            operationPaused_ = false;
            pauseOperationsButton_->setText(text("暂停操作"));
            if (out.canceled || resultBox->canceled) {
                operationsCanceled();
            } else if (!out.ok || !resultBox->ok) {
                operationsFailed(out.error);
            } else {
                if (persistSyncState) {
                    pendingSaveSyncState_ = true;
                    pendingSyncLeftRoot_ = opLeftRoot;
                    pendingSyncRightRoot_ = opRightRoot;
                }
                operationsCompleted();
            }
            setRunning(false);
            updateRecoveryButtons();
            if (refreshAfterOperation_) {
                refreshAfterOperation_ = false;
                startCompare();
            }
        });
    setRunning(true);
}

void FolderCompareDialog::togglePause()
{
    if (!operationTaskHost_ || !operationTaskHost_->isRunning() || !operationPause_) return;
    if (operationPaused_) {
        operationPause_->resume();
        pauseOperationsButton_->setEnabled(false);
        statusLabel_->setText(text("正在继续文件操作..."));
    } else {
        operationPause_->requestPause();
        pauseOperationsButton_->setEnabled(false);
        statusLabel_->setText(text("将在当前文件提交后暂停..."));
    }
}

void FolderCompareDialog::operationPauseChanged(bool paused)
{
    operationPaused_ = paused;
    pauseOperationsButton_->setText(paused ? text("继续操作") : text("暂停操作"));
    pauseOperationsButton_->setEnabled(operationTaskHost_ && operationTaskHost_->isRunning());
    statusLabel_->setText(paused
                              ? text("文件操作已在文件边界暂停。")
                              : text("文件操作已继续。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + (paused ? text("文件操作已暂停。")
                                        : text("文件操作已继续。")));
}

void FolderCompareDialog::updateOperationProgress(quint64 operationsTotal,
                                                  quint64 operationsCompleted,
                                                  quint64 bytesTotal,
                                                  quint64 bytesCompleted,
                                                  const QString& currentPath,
                                                  const QString& currentAction)
{
    const quint64 value = bytesTotal == 0
        ? (operationsTotal == 0 ? 0 : operationsCompleted * 1000 / operationsTotal)
        : qMin<quint64>(1000, bytesCompleted * 1000 / bytesTotal);
    progressBar_->setValue(static_cast<int>(value));
    statusLabel_->setText(text("正在%1：%2；已完成 %3 / %4 项，%5 / %6")
                              .arg(currentAction,
                                   currentPath,
                                   QString::number(operationsCompleted),
                                   QString::number(operationsTotal),
                                   formatSize(static_cast<qint64>(bytesCompleted)),
                                   formatSize(static_cast<qint64>(bytesTotal))));
}

void FolderCompareDialog::operationsCompleted()
{
    refreshAfterOperation_ = true;
    statusLabel_->setText(text("文件操作完成，正在刷新比较结果..."));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("文件操作计划全部完成，恢复记录已清除。"));
}

void FolderCompareDialog::operationsCanceled()
{
    refreshAfterOperation_ = true;
    const QString msg = text("文件操作已取消；已提交项保留，未完成项可恢复。");
    pendingPostRefreshStatus_ = msg;
    statusLabel_->setText(msg);
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("文件操作已取消，恢复记录已保留。"));
}

void FolderCompareDialog::operationsFailed(const QString& error)
{
    refreshAfterOperation_ = true;
    const QString msg = text("文件操作失败：") + error + text("；失败项可重试。");
    pendingPostRefreshStatus_ = msg;
    statusLabel_->setText(msg);
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("文件操作失败：") + error);
}

void FolderCompareDialog::resumeOperations()
{
    if (busy() || leftRoot_.isEmpty() || rightRoot_.isEmpty()) return;
    folderoperation::Plan plan;
    QString error;
    const QString path = folderoperation::journalPath(leftRoot_, rightRoot_);
    if (!folderoperation::loadPlan(path, &plan, &error)) {
        QMessageBox::warning(this, text("无法恢复文件操作"), error);
        updateRecoveryButtons();
        return;
    }
    startOperationPlan(plan, QString(), false, false);
}

void FolderCompareDialog::retryOperations()
{
    resumeOperations();
}

void FolderCompareDialog::discardOperationRecovery()
{
    if (busy() || leftRoot_.isEmpty() || rightRoot_.isEmpty()) return;
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this,
        text("放弃恢复"),
        text("只会删除未完成任务的恢复记录，不会回滚或删除已提交文件。是否继续？"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    QString error;
    if (!folderoperation::discardPlan(folderoperation::journalPath(leftRoot_, rightRoot_),
                                      &error)) {
        QMessageBox::warning(this, text("无法放弃恢复"), error);
        return;
    }
    statusLabel_->setText(text("已放弃未完成任务的恢复记录；已提交文件保持不变。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("已放弃文件操作恢复记录。"));
    updateRecoveryButtons();
}

void FolderCompareDialog::updateRecoveryButtons()
{
    const bool available = !busy()
        && !leftRoot_.isEmpty() && !rightRoot_.isEmpty()
        && QFileInfo::exists(folderoperation::journalPath(leftRoot_, rightRoot_));
    bool hasFailure = false;
    if (available) {
        folderoperation::Plan plan;
        QString error;
        if (folderoperation::loadPlan(folderoperation::journalPath(leftRoot_, rightRoot_),
                                      &plan,
                                      &error)) {
            for (const folderoperation::Operation& operation : plan.operations) {
                hasFailure = hasFailure || operation.state == folderoperation::Failed;
            }
        }
    }
    resumeOperationsButton_->setEnabled(available);
    retryOperationsButton_->setEnabled(available && hasFailure);
    discardRecoveryButton_->setEnabled(available);
}

void FolderCompareDialog::updateCopyButtons()
{
    int selectedLeft = 0;
    int selectedRight = 0;
    if (!busy() && table_->selectionModel()) {
        for (int entryIndex : selectedIndices()) {
            const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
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

bool FolderCompareDialog::copyRel(const QString& relPath, bool toRight, QString* error)
{
    if (busy()) {
        if (error) *error = text("父文件夹正在运行任务，请稍后再试。");
        return false;
    }
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    int entryIndex = -1;
    for (int i = 0; i < entries_.size(); ++i) {
        if (!entries_.at(i).isDirectory
            && QString::compare(QDir::fromNativeSeparators(entries_.at(i).relativePath),
                                normRel, Qt::CaseInsensitive) == 0) {
            entryIndex = i;
            break;
        }
    }
    if (entryIndex < 0) {
        if (error) *error = text("未在当前文件夹结果中找到目标文件。");
        return false;
    }
    foldercompare::FolderEntry& entry = entries_[entryIndex];
    const QString source = toRight ? entry.leftPath : entry.rightPath;
    if (source.isEmpty()) {
        if (error) {
            *error = toRight ? text("左侧不存在该文件，无法复制到右侧。")
                             : text("右侧不存在该文件，无法复制到左侧。");
        }
        return false;
    }
    const QString dest = QDir(toRight ? rightRoot_ : leftRoot_).filePath(entry.relativePath);
    folderoperation::Plan plan;
    plan.leftRoot = leftRoot_;
    plan.rightRoot = rightRoot_;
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
    model_->refreshModel();
    refreshTable();
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + (toRight ? text("子会话已复制到右侧：") : text("子会话已复制到左侧："))
                              + entry.relativePath);
    return true;
}

qint64 FolderCompareDialog::syncToleranceMs() const
{
    return static_cast<qint64>(modifiedTimeToleranceSpin_
                                   ? modifiedTimeToleranceSpin_->value()
                                   : 0) * 1000ll;
}

void FolderCompareDialog::startCompare()
{
    if (busy()) return;
    if (syncPanel_) syncPanel_->clearAndHide();
    const QString left = leftEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    if (left.isEmpty() || right.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件夹"), text("请选择左右两个文件夹。"));
        return;
    }

    const foldercompare::FolderCompareOptions options = buildCurrentCompareOptions();
    model_->setTimestampToleranceMs(syncToleranceMs());
    model_->setIgnoreDstHour(options.ignoreDstHour);
    model_->setSyncOverrides({});
    leftRoot_ = left;
    rightRoot_ = right;
    updateBreadcrumbBar();
    if (streamRefreshTimer_) streamRefreshTimer_->stop();
    const quint64 generation = ++compareGeneration_;
    firstStreamRefreshDone_ = false;
    pairedResults_->setResultAvailable(false);
    model_->replaceEntries({});
    progressBar_->setRange(0, 0);
    statusLabel_->setText(text("正在枚举文件夹..."));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("开始比较：") + left + text(" ↔ ") + right);
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    auto resultBox = std::make_shared<foldercompare::FolderCompareResult>();
    compareTaskHost_->start(
        [this, left, right, options, resultBox, generation](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *resultBox = foldercompare::compareFolders(
                left, right, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [this, &canceled, generation](const foldercompare::FolderProgress& p) {
                    if (canceled.load(std::memory_order_acquire)) return;
                    QMetaObject::invokeMethod(
                        this,
                        [this, p, generation]() {
                            if (compareGeneration_ == generation
                                && compareTaskHost_ && compareTaskHost_->isRunning()
                                && !compareTaskHost_->isCancelRequested()) {
                                updateProgress(p.enumerating, p.filesTotal, p.filesProcessed,
                                               p.bytesTotal, p.bytesCompared);
                            }
                        },
                        Qt::QueuedConnection);
                },
                [this, &canceled, generation](const QVector<foldercompare::FolderEntry>& batch) {
                    if (canceled.load(std::memory_order_acquire) || batch.isEmpty()) return;
                    QMetaObject::invokeMethod(
                        this,
                        [this, generation, batch]() {
                            appendStreamingBatch(generation, batch);
                        },
                        Qt::QueuedConnection);
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("无法完成文件夹比较。") : resultBox->error;
            return out;
        },
        [this, resultBox, generation](const comparetask::AsyncTaskOutcome& out) {
            if (streamRefreshTimer_) streamRefreshTimer_->stop();
            if (compareGeneration_ != generation) return;
            if (out.canceled || resultBox->canceled) {
                comparisonCanceled();
            } else if (!out.ok || !resultBox->ok) {
                model_->replaceEntries(resultBox->entries);
                refreshTable();
                comparisonFailed(out.error);
                if (syncPanel_->isVisible()) updateSyncPreview();
                emit resultsReset();
            } else {
                comparisonCompleted(resultBox->entries);
            }
            setRunning(false);
            updateRecoveryButtons();
        });
    setRunning(true);
}

void FolderCompareDialog::appendStreamingBatch(quint64 generation,
                                               const QVector<foldercompare::FolderEntry>& batch)
{
    if (generation != compareGeneration_ || !compareTaskHost_ || !compareTaskHost_->isRunning()
        || compareTaskHost_->isCancelRequested()) {
        return;
    }
    model_->appendEntriesBatch(batch);
    if (!firstStreamRefreshDone_) {
        firstStreamRefreshDone_ = true;
        flushStreamingRefresh();
    } else if (streamRefreshTimer_ && !streamRefreshTimer_->isActive()) {
        streamRefreshTimer_->start();
    }
}

void FolderCompareDialog::flushStreamingRefresh()
{
    if (!compareTaskHost_ || !compareTaskHost_->isRunning()
        || compareTaskHost_->isCancelRequested()) {
        return;
    }
    model_->refreshModel();
    pairedResults_->refreshNavigation();
    if (statusSpine_) statusSpine_->update();
}

void FolderCompareDialog::cancelCompare()
{
    if (snapshotTaskHost_ && snapshotTaskHost_->isRunning()) {
        snapshotTaskHost_->requestCancel();
        cancelAction_->setEnabled(false);
        statusLabel_->setText(text("正在取消生成目录快照..."));
        return;
    }
    const bool opRunning = operationTaskHost_ && operationTaskHost_->isRunning();
    if (compareTaskHost_ && compareTaskHost_->isRunning()) {
        compareTaskHost_->requestCancel();
    } else if (opRunning) {
        if (operationPause_) operationPause_->cancel();
        operationTaskHost_->requestCancel();
    } else {
        return;
    }
    cancelAction_->setEnabled(false);
    statusLabel_->setText(opRunning
                              ? text("正在取消文件操作...")
                              : text("正在取消文件夹比较..."));
}

void FolderCompareDialog::updateProgress(bool enumerating,
                                         quint64 filesTotal,
                                         quint64 filesProcessed,
                                         quint64 bytesTotal,
                                         quint64 bytesCompared)
{
    if (enumerating) {
        progressBar_->setRange(0, 0);
        statusLabel_->setText(text("正在枚举，已发现 ")
                              + QString::number(filesProcessed)
                              + text(" 个文件..."));
        return;
    }
    progressBar_->setRange(0, 1000);
    quint64 value = filesTotal == 0 ? 1000 : filesProcessed * 1000 / filesTotal;
    if (bytesTotal > 0 && bytesCompared > 0) {
        value = qMax(value, qMin<quint64>(1000, bytesCompared * 1000 / bytesTotal));
    }
    progressBar_->setValue(static_cast<int>(qMin<quint64>(1000, value)));
    statusLabel_->setText(text("正在比较：")
                          + QString::number(filesProcessed)
                          + text(" / ")
                          + QString::number(filesTotal)
                          + text(" 个文件，已读取 ")
                          + formatSize(static_cast<qint64>(bytesCompared)));
}

void FolderCompareDialog::comparisonCompleted(
    const QVector<foldercompare::FolderEntry>& entries)
{
    model_->replaceEntries(entries);
    int equalCount = 0;
    int differenceCount = 0;
    int readErrorCount = 0;
    for (int i = 0; i < entries_.size(); ++i) {
        const auto st = entries_.at(i).status;
        if (st == foldercompare::Equal) ++equalCount;
        else if (st == foldercompare::ReadError) ++readErrorCount;
        else ++differenceCount;
    }
    refreshTable();
    table_->clearSelection();
    pairedResults_->rightView()->clearSelection();
    table_->scrollToTop();
    pairedResults_->rightView()->scrollToTop();
    progressBar_->setRange(0, 1000);
    if (syncFocusedMode_ && !entries_.isEmpty()) syncSuggested();
    progressBar_->setValue(1000);
    QString summary = text("文件夹比较完成：相同 ")
        + QString::number(equalCount)
        + text("，不同或单侧 ")
        + QString::number(differenceCount);
    if (readErrorCount > 0) {
        summary += text("，读取错误 ") + QString::number(readErrorCount);
    }
    summary += text("。");
    if (!pendingPostRefreshStatus_.isEmpty()) {
        statusLabel_->setText(pendingPostRefreshStatus_ + text(" | ") + summary);
        pendingPostRefreshStatus_.clear();
    } else {
        statusLabel_->setText(summary);
    }
    pairedResults_->setToolTip(
        text("双击文件可打开子会话查看内容或差异（支持在子会话内按 Ctrl+M 连续切换）。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("比较完成：相同 %1，不同或单侧 %2。")
                                    .arg(equalCount).arg(differenceCount));
    if (syncPanel_->isVisible()) updateSyncPreview();
    if (pendingSaveSyncState_) {
        pendingSaveSyncState_ = false;
        const QString cleanLeft = QDir::cleanPath(QFileInfo(leftRoot_).absoluteFilePath());
        const QString cleanRight = QDir::cleanPath(QFileInfo(rightRoot_).absoluteFilePath());
        const QString targetLeft = QDir::cleanPath(QFileInfo(pendingSyncLeftRoot_).absoluteFilePath());
        const QString targetRight = QDir::cleanPath(QFileInfo(pendingSyncRightRoot_).absoluteFilePath());
        pendingSyncLeftRoot_.clear();
        pendingSyncRightRoot_.clear();
        if (cleanLeft.compare(targetLeft, Qt::CaseInsensitive) == 0
            && cleanRight.compare(targetRight, Qt::CaseInsensitive) == 0) {
            const foldersync::SyncState state =
                foldersync::captureSyncState(entries_, leftRoot_, rightRoot_, false);
            QString saveError;
            const QString statePath = foldersync::syncStatePath(leftRoot_, rightRoot_);
            if (foldersync::saveSyncState(statePath, state, &saveError)) {
                logView_->appendPlainText(
                    QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                    + text("已更新双向同步基线状态（%1 项）。").arg(state.entries.size()));
            } else {
                logView_->appendPlainText(
                    QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                    + text("保存双向同步基线失败：%1").arg(saveError));
            }
        }
    }
    emit resultsReset();
}

void FolderCompareDialog::comparisonCanceled()
{
    pendingSaveSyncState_ = false;
    pendingSyncLeftRoot_.clear();
    pendingSyncRightRoot_.clear();
    model_->replaceEntries({});
    pairedResults_->setResultAvailable(false);
    refreshTable();
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("文件夹比较已取消。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("文件夹比较已取消。"));
    emit resultsReset();
}

void FolderCompareDialog::comparisonFailed(const QString& error)
{
    pendingSaveSyncState_ = false;
    pendingSyncLeftRoot_.clear();
    pendingSyncRightRoot_.clear();
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("文件夹比较失败：") + error);
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void FolderCompareDialog::syncSuggested()
{
    if (busy() || entries_.isEmpty() || !syncPanel_) return;
    syncPanel_->openPreview(entries_, leftRoot_, rightRoot_, syncToleranceMs(),
                            ignoreDstCheck_ && ignoreDstCheck_->isChecked());
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("已生成文件夹同步预览。"));
}

void FolderCompareDialog::updateSyncPreview()
{
    if (!syncPanel_) return;
    syncPanel_->refreshPreview(entries_, leftRoot_, rightRoot_, syncToleranceMs(),
                               ignoreDstCheck_ && ignoreDstCheck_->isChecked());
}

void FolderCompareDialog::setSyncFocusedMode(bool enabled)
{
    syncFocusedMode_ = enabled;
    if (enabled) {
        setWindowTitle(text("文件夹同步"));
        if (syncPanel_) syncPanel_->setBackupBeforeOverwrite(true);
        statusLabel_->setText(text("请选择左右两个文件夹，比对后自动打开同步预览与覆盖前版本备份。"));
    }
}

void FolderCompareDialog::updateSyncButton()
{
    bool hasSuggestion = false;
    if (!busy()) {
        for (int i = 0; i < entries_.size(); ++i) {
            const foldercompare::EntryStatus status = entries_.at(i).status;
            if (status != foldercompare::Equal && status != foldercompare::ReadError) {
                hasSuggestion = true;
                break;
            }
        }
    }
    syncButton_->setEnabled(hasSuggestion);
}
