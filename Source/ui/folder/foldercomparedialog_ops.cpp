#include "foldercomparedialog_internal.h"

using namespace foldercomparedialog_detail;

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
    for (int entryIndex : selectedIndices()) {
        const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
        if (entry.isDirectory) continue;
        const QString source = toRight ? entry.leftPath : entry.rightPath;
        if (source.isEmpty()) continue;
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
    for (int entryIndex : selectedIndices()) {
        const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
        if (entry.isDirectory) continue;
        const QString source = onRight ? entry.rightPath : entry.leftPath;
        if (source.isEmpty()) continue;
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
                                             bool prepareNewPlan)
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
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            operationPause_.reset();
            operationPaused_ = false;
            pauseOperationsButton_->setText(text("暂停操作"));
            if (out.canceled || resultBox->canceled) {
                operationsCanceled();
            } else if (!out.ok || !resultBox->ok) {
                operationsFailed(out.error);
            } else {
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
