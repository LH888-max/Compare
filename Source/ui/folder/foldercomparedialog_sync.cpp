#include "foldercomparedialog_internal.h"

using namespace foldercomparedialog_detail;

void FolderCompareDialog::initSyncPanel(bool standaloneStyle)
{
    syncDecisionTree_->setObjectName(QStringLiteral("folderSyncDecisions"));
    syncDecisionTree_->setColumnCount(3);
    syncDecisionTree_->setHeaderLabels({text("冲突文件"), text("状态"), text("裁决方式")});
    syncDecisionTree_->setRootIsDecorated(false);
    syncDecisionTree_->setMaximumHeight(130);
    syncDecisionTree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    syncDecisionTree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    syncDecisionTree_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    syncDecisionTree_->setVisible(false);

    QHBoxLayout* conflictBarLayout = new QHBoxLayout(syncConflictBar_);
    conflictBarLayout->setContentsMargins(0, 0, 0, 0);
    conflictBarLayout->setSpacing(6);
    QLabel* conflictHint = new QLabel(text("冲突逐项裁决："), syncConflictBar_);
    QPushButton* allLeftBtn = new QPushButton(text("冲突全用左侧 (A → B)"), syncConflictBar_);
    QPushButton* allRightBtn = new QPushButton(text("冲突全用右侧 (B → A)"), syncConflictBar_);
    QPushButton* allSkipBtn = new QPushButton(text("冲突全部跳过"), syncConflictBar_);
    conflictBarLayout->addWidget(conflictHint);
    conflictBarLayout->addWidget(allLeftBtn);
    conflictBarLayout->addWidget(allRightBtn);
    conflictBarLayout->addWidget(allSkipBtn);
    conflictBarLayout->addStretch();
    syncConflictBar_->setVisible(false);

    const auto applyConflictOverride = [this](foldersync::SyncAction action) {
        const auto mode = static_cast<foldersync::SyncMode>(syncOperationCombo_->currentIndex());
        const auto base = foldersync::buildOperationPlan(
            entries_, leftRoot_, rightRoot_, mode, syncToleranceMs(), {}, false,
            ignoreDstCheck_ && ignoreDstCheck_->isChecked());
        for (const auto& item : base.items) {
            if (item.defaultAction == foldersync::Conflict) {
                syncOverrides_.insert(item.relativePath.toCaseFolded(), action);
            }
        }
        updateSyncPreview();
    };
    connect(allLeftBtn, &QPushButton::clicked, this, [applyConflictOverride]() {
        applyConflictOverride(foldersync::CopyLeftToRight);
    });
    connect(allRightBtn, &QPushButton::clicked, this, [applyConflictOverride]() {
        applyConflictOverride(foldersync::CopyRightToLeft);
    });
    connect(allSkipBtn, &QPushButton::clicked, this, [applyConflictOverride]() {
        applyConflictOverride(foldersync::NoAction);
    });

    QGridLayout* syncPreviewLayout = new QGridLayout(syncPanel_);
    syncPreviewLayout->setContentsMargins(8, 6, 8, 6);
    syncPreviewLayout->setHorizontalSpacing(8);
    syncPreviewLayout->addWidget(new QLabel(text("操作"), this), 0, 0);
    syncPreviewLayout->addWidget(syncOperationCombo_, 0, 1);
    syncPreviewLayout->addWidget(syncAcceptButton_, 0, 2);
    syncPreviewLayout->addWidget(syncCancelPreviewButton_, 0, 3);
    syncPreviewLayout->addWidget(syncNowButton_, 0, 4);
    syncPreviewLayout->addWidget(syncSummaryLabel_, 1, 0, 1, 5);
    syncPreviewLayout->addWidget(syncBackupCheck_, 2, 0, 1, 5);
    syncPreviewLayout->addWidget(syncConflictBar_, 3, 0, 1, 5);
    syncPreviewLayout->addWidget(syncDecisionTree_, 4, 0, 1, 5);
    syncPreviewLayout->setColumnStretch(1, 1);
    if (standaloneStyle) {
        syncPanel_->setStyleSheet(QStringLiteral(
            "QWidget#folderSyncPreview { background: #eef5fb; border: 1px solid #a9bfd2; }"
            "QWidget#folderSyncPreview QLabel { color: #183247; background: transparent; }"));
    }
    syncPanel_->setVisible(false);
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
    syncPanel_->setVisible(false);
    syncPreviewPlan_ = folderoperation::Plan();
    syncPreviewAccepted_ = false;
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
    emit resultsReset();
}

void FolderCompareDialog::comparisonCanceled()
{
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
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("文件夹比较失败：") + error);
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void FolderCompareDialog::syncSuggested()
{
    if (busy() || entries_.isEmpty()) return;
    syncOverrides_.clear();
    syncPanel_->setVisible(true);
    syncPreviewAccepted_ = false;
    syncNowButton_->setEnabled(false);
    updateSyncPreview();
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("已生成文件夹同步预览。"));
}

void FolderCompareDialog::updateSyncPreview()
{
    model_->setSyncOverrides(syncOverrides_);
    if (statusSpine_) statusSpine_->update();
    const foldersync::SyncMode mode = static_cast<foldersync::SyncMode>(
        syncOperationCombo_->currentIndex());
    const foldersync::OperationPlan plan = foldersync::buildOperationPlan(
        entries_, leftRoot_, rightRoot_, mode, syncToleranceMs(), syncOverrides_, true,
        ignoreDstCheck_ && ignoreDstCheck_->isChecked());
    syncPreviewPlan_ = plan.plan;
    syncPreviewAccepted_ = false;
    syncNowButton_->setEnabled(false);

    const int prevScroll = syncDecisionTree_->verticalScrollBar()
        ? syncDecisionTree_->verticalScrollBar()->value() : 0;
    const QString prevCurrentKey = syncDecisionTree_->currentItem()
        ? syncDecisionTree_->currentItem()->text(0) : QString();
    syncDecisionTree_->clear();
    QTreeWidgetItem* restoreItem = nullptr;
    int conflictItemsCount = 0;
    for (const foldersync::SyncDecisionItem& item : plan.items) {
        if (item.defaultAction != foldersync::Conflict) continue;
        ++conflictItemsCount;
        auto* row = new QTreeWidgetItem(syncDecisionTree_);
        row->setText(0, item.relativePath);
        if (!prevCurrentKey.isEmpty() && item.relativePath == prevCurrentKey) {
            restoreItem = row;
        }
        row->setText(1, foldercompare::statusName(item.status));
        auto* combo = new QComboBox(syncDecisionTree_);
        combo->addItem(text("跳过"), static_cast<int>(foldersync::NoAction));
        combo->addItem(text("采用左侧 (A → B)"), static_cast<int>(foldersync::CopyLeftToRight));
        combo->addItem(text("采用右侧 (B → A)"), static_cast<int>(foldersync::CopyRightToLeft));
        const int targetVal = item.overridden
            ? static_cast<int>(item.effectiveAction)
            : static_cast<int>(foldersync::NoAction);
        const int idx = combo->findData(targetVal);
        combo->setCurrentIndex(idx >= 0 ? idx : 0);
        const QString key = item.relativePath.toCaseFolded();
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this, combo, key](int) {
            const auto chosen = static_cast<foldersync::SyncAction>(combo->currentData().toInt());
            syncOverrides_.insert(key, chosen);
            QMetaObject::invokeMethod(this, &FolderCompareDialog::updateSyncPreview, Qt::QueuedConnection);
        });
        syncDecisionTree_->setItemWidget(row, 2, combo);
    }
    syncConflictBar_->setVisible(conflictItemsCount > 0);
    syncDecisionTree_->setVisible(conflictItemsCount > 0);
    if (restoreItem) {
        syncDecisionTree_->setCurrentItem(restoreItem);
    }
    if (syncDecisionTree_->verticalScrollBar()) {
        syncDecisionTree_->verticalScrollBar()->setValue(prevScroll);
    }

    syncPreviewPlan_.backupBeforeOverwrite = syncBackupCheck_->isChecked();
    QString error;
    if (!syncPreviewPlan_.operations.isEmpty()
        && !folderoperation::preparePlan(&syncPreviewPlan_, &error)) {
        syncPreviewPlan_.operations.clear();
        syncAcceptButton_->setEnabled(false);
        syncSummaryLabel_->setText(error);
        return;
    }
    syncAcceptButton_->setEnabled(!syncPreviewPlan_.operations.isEmpty());
    syncSummaryLabel_->setText(
        text("预览：A → B %1 个，B → A %2 个，删除 A %3 个，删除 B %4 个；"
             "当前将执行 %5 个，待裁决冲突 %6 个、跳过 %7 个。"
             "复制会安全写入目标文件；删除仅尝试移入系统回收站。")
            .arg(plan.leftToRightCount)
            .arg(plan.rightToLeftCount)
            .arg(plan.deleteLeftCount)
            .arg(plan.deleteRightCount)
            .arg(syncPreviewPlan_.operations.size())
            .arg(plan.conflictCount)
            .arg(plan.skippedCount));
}

void FolderCompareDialog::acceptSyncPreview()
{
    if (syncPreviewPlan_.operations.isEmpty()) return;
    syncPreviewAccepted_ = true;
    syncNowButton_->setEnabled(true);
    syncSummaryLabel_->setText(syncSummaryLabel_->text() + text(" 预览已接受，可立即同步。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("已接受同步预览：%1 个文件。")
                                    .arg(syncPreviewPlan_.operations.size()));
}

void FolderCompareDialog::setSyncFocusedMode(bool enabled)
{
    syncFocusedMode_ = enabled;
    if (enabled) {
        setWindowTitle(text("文件夹同步"));
        syncBackupCheck_->setChecked(true);
        statusLabel_->setText(text("请选择左右两个文件夹，比对后自动打开同步预览与覆盖前版本备份。"));
    }
}

void FolderCompareDialog::cancelSyncPreview()
{
    syncPreviewPlan_ = folderoperation::Plan();
    syncPreviewAccepted_ = false;
    syncNowButton_->setEnabled(false);
    syncPanel_->setVisible(false);
    statusLabel_->setText(text("同步预览已取消，未修改任何文件。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("同步预览已取消。"));
}

void FolderCompareDialog::executeSyncPreview()
{
    if (!syncPreviewAccepted_ || syncPreviewPlan_.operations.isEmpty() || busy()) return;
    const folderoperation::Plan plan = syncPreviewPlan_;
    syncPanel_->setVisible(false);
    syncPreviewPlan_ = folderoperation::Plan();
    syncPreviewAccepted_ = false;
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("开始执行同步预览：%1 个文件。")
                                    .arg(plan.operations.size()));
    startOperationPlan(plan, QString(), false, true);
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
