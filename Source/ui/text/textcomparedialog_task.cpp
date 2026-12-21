#include "textcomparedialog_internal.h"

using namespace textcomparedialog_detail;

void TextCompareDialog::saveInlineWithFormat(bool rightSide)
{
    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_) return;
    }
    textedit::TextDocumentSnapshot* snapshot = rightSide ? &inlineRightSnapshot_ : &inlineLeftSnapshot_;
    TextPreviewEdit* editor = rightSide ? rightPreview_ : leftPreview_;
    const QString sideName = rightSide ? text("右侧") : text("左侧");

    QDialog dlg(this);
    dlg.setWindowTitle(text("保存%1文本（编码与换行格式）").arg(sideName));
    auto* lay = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout;
    auto* pathEdit = new QLineEdit(snapshot->path, &dlg);
    auto* browseBtn = new QPushButton(text("浏览..."), &dlg);
    auto* pathRow = new QHBoxLayout;
    pathRow->addWidget(pathEdit, 1);
    pathRow->addWidget(browseBtn);
    connect(browseBtn, &QPushButton::clicked, &dlg, [&dlg, pathEdit, sideName]() {
        const QString p = QFileDialog::getSaveFileName(
            &dlg, text("选择%1保存路径").arg(sideName), pathEdit->text());
        if (!p.isEmpty()) pathEdit->setText(p);
    });

    auto* encCombo = new QComboBox(&dlg);
    encCombo->addItem(text("UTF-8（无 BOM）"), static_cast<int>(textcodec::Encoding::Utf8));
    encCombo->addItem(text("UTF-8（带 BOM）"), static_cast<int>(textcodec::Encoding::Utf8Bom));
    encCombo->addItem(text("UTF-16 LE"), static_cast<int>(textcodec::Encoding::Utf16Le));
    encCombo->addItem(text("UTF-16 BE"), static_cast<int>(textcodec::Encoding::Utf16Be));
    encCombo->addItem(text("GB18030"), static_cast<int>(textcodec::Encoding::Gb18030));
    const int curEncIdx = encCombo->findData(static_cast<int>(snapshot->encoding));
    if (curEncIdx >= 0) encCombo->setCurrentIndex(curEncIdx);

    auto* eolCombo = new QComboBox(&dlg);
    eolCombo->addItem(text("CRLF (Windows \\r\\n)"), QByteArray("\r\n"));
    eolCombo->addItem(text("LF (Unix \\n)"), QByteArray("\n"));
    eolCombo->setCurrentIndex(snapshot->lineEnding == "\n" ? 1 : 0);

    form->addRow(text("目标文件"), pathRow);
    form->addRow(text("字符编码"), encCombo);
    form->addRow(text("换行格式"), eolCombo);
    lay->addLayout(form);

    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto* okBtn = new QPushButton(text("保存"), &dlg);
    auto* cancelBtn = new QPushButton(text("取消"), &dlg);
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    btnRow->addWidget(okBtn);
    btnRow->addWidget(cancelBtn);
    lay->addLayout(btnRow);

    if (dlg.exec() != QDialog::Accepted) return;
    const QString targetPath = pathEdit->text().trimmed();
    if (targetPath.isEmpty()) return;

    const auto chosenEnc = static_cast<textcodec::Encoding>(encCombo->currentData().toInt());
    snapshot->encoding = chosenEnc;
    snapshot->hasBom = (chosenEnc == textcodec::Encoding::Utf8Bom
                        || chosenEnc == textcodec::Encoding::Utf16Le
                        || chosenEnc == textcodec::Encoding::Utf16Be);
    snapshot->utf8Bom = (chosenEnc == textcodec::Encoding::Utf8Bom);
    snapshot->lineEnding = eolCombo->currentData().toByteArray();

    if (!saveInlineTo(rightSide, targetPath)) {
        QMessageBox::critical(this, text("保存失败"), statusLabel_->text());
    }
}

void TextCompareDialog::goToLinePrompt()
{
    TextPreviewEdit* target = focusedPreview();
    if (!target) target = leftPreview_;
    const quint64 maxSrc = target->maximumSourceLine();
    const int maxLines = static_cast<int>(qBound(
        quint64(1),
        maxSrc > 0 ? maxSrc : static_cast<quint64>(qMax(1, target->document()->blockCount())),
        quint64(INT_MAX)));
    const quint64 curSrc = target->sourceLineAt(target->textCursor().blockNumber());
    const int curLine = qBound(1,
        curSrc > 0 ? static_cast<int>(qMin(curSrc, quint64(maxLines)))
                   : qBound(1, target->textCursor().blockNumber() + 1, maxLines),
        maxLines);
    bool ok = false;
    const int chosen = QInputDialog::getInt(
        this, text("跳转到行"),
        text("请输入目标文件行号（1 – %1）：").arg(maxLines),
        curLine, 1, maxLines, 1, &ok);
    if (!ok) return;
    int targetBlock = target->blockForSourceLine(static_cast<quint64>(chosen));
    if (targetBlock < 0) {
        if (!previewDocumentsLoaded_) {
            statusLabel_->setText(text("第 %1 行位于当前大文件预览窗口之外，请在左侧概览条点击跳转。").arg(chosen));
            return;
        }
        targetBlock = qBound(0, chosen - 1, qMax(0, target->document()->blockCount() - 1));
    }
    const QTextBlock block = target->document()->findBlockByNumber(targetBlock);
    if (block.isValid()) {
        target->setTextCursor(QTextCursor(block));
        target->centerCursor();
        TextPreviewEdit* peer = (target == leftPreview_) ? rightPreview_ : leftPreview_;
        const QTextBlock peerBlock = peer->document()->findBlockByNumber(
            qBound(0, targetBlock, qMax(0, peer->document()->blockCount() - 1)));
        if (peerBlock.isValid()) {
            peer->setTextCursor(QTextCursor(peerBlock));
            peer->centerCursor();
        }
    }
}

void TextCompareDialog::updateCopyActions()
{
    const QPair<int, int> section = currentDifferenceSection();
    const bool hasSection = section.first >= 0 && section.second > 0;
    const bool enabled = hasSection && comparisonAvailable_ && previewDocumentsLoaded_
        && !maxDifferencesReached_ && !isComparisonRunning() && !inlineRecomparePending_;
    QString reason;
    if (!hasSection) {
        reason = text("选择一处差异后复制当前连续差异段");
    } else if (maxDifferencesReached_) {
        reason = text("当前结果只保留了部分差异，不能安全复制差异段");
    } else if (!previewDocumentsLoaded_) {
        reason = text("当前文本未建立完整预览，不能安全复制差异段");
    } else if (inlineEditing_) {
        reason = text("当前连续差异段包含 %1 行；单击即可就地采纳（Ctrl+Z 撤销）").arg(section.second);
    } else {
        reason = text("当前连续差异段包含 %1 行；将在主窗格编辑并可保存").arg(section.second);
    }
    copyButton_->setEnabled(enabled);
    copyButton_->setToolTip(reason);
    copyButton_->setAccessibleDescription(reason);
    copyToRightAction_->setEnabled(enabled);
    copyToRightAction_->setToolTip(reason);
    copyToLeftAction_->setEnabled(enabled);
    copyToLeftAction_->setToolTip(reason);

    QVector<TextPreviewEdit::CopyMarker> leftMarkers;
    QVector<TextPreviewEdit::CopyMarker> rightMarkers;
    if (comparisonAvailable_ && previewDocumentsLoaded_) {
        int row = 0;
        while (row < differences_.size()) {
            int last = row;
            while (last + 1 < differences_.size()
                   && differenceBlockA_.value(last + 1, -1) == differenceBlockA_.value(last, -1) + 1
                   && differenceBlockB_.value(last + 1, -1) == differenceBlockB_.value(last, -1) + 1) {
                ++last;
            }
            const int sectionLength = last - row + 1;
            const QString markerReason = maxDifferencesReached_
                ? text("当前结果只保留了部分差异，不能安全复制差异段")
                : (inlineEditing_
                       ? text("此连续差异段包含 %1 行；单击即可就地采纳").arg(sectionLength)
                       : text("此连续差异段包含 %1 行；单击即可在主窗格采纳").arg(sectionLength));
            const bool markerEnabled = !maxDifferencesReached_ && !isComparisonRunning() && !inlineRecomparePending_;
            leftMarkers.append({differenceBlockA_.value(row, -1), row, markerEnabled,
                                text("将此差异段复制到右侧。") + markerReason});
            rightMarkers.append({differenceBlockB_.value(row, -1), row, markerEnabled,
                                 text("将此差异段复制到左侧。") + markerReason});
            row = last + 1;
        }
    }
    leftPreview_->setCopyActions(leftMarkers);
    rightPreview_->setCopyActions(rightMarkers);
}

void TextCompareDialog::startCompare()
{
    if (isComparisonRunning()) {
        return;
    }
    leftPreview_->setEmptySide(false);
    rightPreview_->setEmptySide(false);
    if (inlineEditing_) {
        if (!hasInlineChanges()) {
            leaveInline();
        } else {
            recompareInlineText();
            return;
        }
    }
    const QString leftPath = pathText(leftEdit_).trimmed();
    const QString rightPath = pathText(rightEdit_).trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        statusLabel_->setText(text("请选择左右两个文本文件后再开始比较。"));
        return;
    }

    maybeClearAlignForCompare();
    rememberCurrentPaths();

    const textcompare::TextCompareOptions options = currentOptions();
    advancedButton_->setChecked(false);
    advancedWidget_->hide();
    comparedLeftPath_ = leftPath;
    comparedRightPath_ = rightPath;
    refreshEncodingLabels();
    comparedOptions_ = options;
    differencesFound_ = 0;
    maxDifferencesReached_ = false;
    model_->setRows({});
    differenceBlockA_.clear();
    differenceBlockB_.clear();
    overviewUsesPreviewLines_ = false;
    overview_->clearDifferences();
    overview_->setProperty("textOverviewLineBased", false);
    overview_->setProperty("textOverviewUnitCount", QVariant::fromValue(quint64(0)));
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    cancelLargeFileWindow();
    invalidateInlineDiffCache();
    inlineRecomparePending_ = false;
    largeWindowTargetBlockA_ = -1;
    largeWindowTargetBlockB_ = -1;
    comparisonAvailable_ = false;
    previewDocumentsLoaded_ = false;
    currentDifference_ = -1;
    differenceListButton_->setChecked(false);
    showDifferencePreview(-1);
    progressBar_->setValue(0);
    statusIconLabel_->hide();
    statusIconLabel_->clear();
    statusIconLabel_->setToolTip(QString());
    statusIconLabel_->setAccessibleDescription(QString());
    statusLabel_->setText(text("正在流式比较文本..."));
    differencePositionLabel_->setText(text("正在比较"));
    comparisonStateLabel_->setText(text("扫描中"));
    editModeLabel_->setText(text("只读"));
    loadTimeLabel_->setText(text("用时 0.0 秒"));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    setRunning(true);

    compareTimer_.start();
    texttask::TextTaskRequest request;
    request.taskId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    request.sessionId = taskSessionId_.isEmpty()
        ? QStringLiteral("standalone-text-session") : taskSessionId_;
    request.generation = ++taskGeneration_;
    request.leftPath = leftPath;
    request.rightPath = rightPath;
    request.options = options;
    currentTaskSessionId_ = request.sessionId;
    currentTaskId_ = request.taskId;
    activeTaskRequest_ = request;
    taskResultHandled_ = false;
    updateTaskState(comparetask::TaskState::Created);

    auto resultBox = std::make_shared<texttask::TextTaskResult>();
    resultBox->taskId = request.taskId;
    resultBox->sessionId = request.sessionId;
    resultBox->generation = request.generation;
    compareTaskHost_->start(
        [this, request, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *resultBox = texttask::executeTask(
                request,
                canceled,
                [this, request](comparetask::TaskState state) {
                    if (state != comparetask::TaskState::Queued
                        && state != comparetask::TaskState::Running) {
                        return;
                    }
                    QMetaObject::invokeMethod(
                        this,
                        [this, request, state]() {
                            handleTaskState(request.taskId, request.sessionId, request.generation,
                                            state);
                        },
                        Qt::QueuedConnection);
                },
                [this, request, &canceled](const textcompare::TextProgress& progress) {
                    if (canceled.load(std::memory_order_acquire)) return;
                    QMetaObject::invokeMethod(
                        this,
                        [this, request, progress]() {
                            handleTaskProgress(request.taskId, request.sessionId,
                                               request.generation, progress);
                        },
                        Qt::QueuedConnection);
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->comparison.ok;
            out.canceled = resultBox->comparison.canceled;
            out.error = resultBox->comparison.error;
            return out;
        },
        [this, request, resultBox](const comparetask::AsyncTaskOutcome&) {
            handleTaskState(request.taskId, request.sessionId, request.generation,
                            resultBox->taskSummary.state);
            handleTaskResult(*resultBox);
            if (!taskResultHandled_ && taskState_ == comparetask::TaskState::CancelRequested) {
                taskResultHandled_ = true;
                updateTaskState(comparetask::TaskState::Canceled);
                comparisonCanceled();
            }
            setRunning(false);
        });
}

void TextCompareDialog::handleTaskState(const QString& taskId,
                                        const QString& sessionId,
                                        quint64 generation,
                                        comparetask::TaskState state)
{
    if (taskResultHandled_ || taskId != currentTaskId_
        || sessionId != currentTaskSessionId_
        || generation != taskGeneration_) {
        return;
    }
    if (taskState_ == comparetask::TaskState::CancelRequested
        && (state == comparetask::TaskState::Queued || state == comparetask::TaskState::Running)) {
        return;
    }
    updateTaskState(state);
}

void TextCompareDialog::handleTaskProgress(const QString& taskId,
                                           const QString& sessionId,
                                           quint64 generation,
                                           const textcompare::TextProgress& progress)
{
    if (taskResultHandled_ || taskState_ == comparetask::TaskState::CancelRequested
        || taskId != currentTaskId_
        || sessionId != currentTaskSessionId_
        || generation != taskGeneration_) {
        return;
    }
    updateProgress(progress);
}

void TextCompareDialog::cancelCompare()
{
    requestCancel();
}

void TextCompareDialog::requestCancel()
{
    cancelLargeFileWindow();
    if (alignController_) alignController_->cancelAsyncRecompare();
    if (!isComparisonRunning()) {
        return;
    }
    if (taskState_ == comparetask::TaskState::Completed
        || taskState_ == comparetask::TaskState::Failed
        || taskState_ == comparetask::TaskState::Canceled) {
        return;
    }
    compareTaskHost_->requestCancel();
    updateTaskState(comparetask::TaskState::CancelRequested);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消文本比较..."));
}

void TextCompareDialog::updateTaskState(comparetask::TaskState state)
{
    if (taskState_ == state && state != comparetask::TaskState::Created) {
        return;
    }
    taskState_ = state;
    emit taskStateChanged(currentTaskId_,
                          currentTaskSessionId_,
                          taskGeneration_,
                          state);
}

void TextCompareDialog::updateProgress(const textcompare::TextProgress& progress)
{
    const quint64 total = progress.sizeA + progress.sizeB;
    const quint64 completed = progress.bytesReadA + progress.bytesReadB;
    progressBar_->setValue(total == 0
                               ? 1000
                               : static_cast<int>((completed * 1000ull) / total));
    statusLabel_->setText(text("已读取 %1 / %2 字节，发现 %3 处差异")
                              .arg(completed)
                              .arg(total)
                              .arg(progress.differencesFound));
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
}

void TextCompareDialog::handleTaskResult(const texttask::TextTaskResult& taskResult)
{
    if (taskResultHandled_) {
        return;
    }
    if (currentTaskId_.isEmpty() || taskResult.taskId != currentTaskId_) {
        return;
    }
    if (taskResult.sessionId != currentTaskSessionId_) {
        return;
    }
    if (taskResult.generation != taskGeneration_) {
        return;
    }
    taskResultHandled_ = true;
    if (taskState_ == comparetask::TaskState::CancelRequested
        && taskResult.taskSummary.state != comparetask::TaskState::Canceled) {
        updateTaskState(comparetask::TaskState::Canceled);
        comparisonCanceled();
        return;
    }
    updateTaskState(taskResult.taskSummary.state);
    const textcompare::TextCompareResult& result = taskResult.comparison;
    if (result.canceled) {
        comparisonCanceled();
    } else if (!result.ok) {
        const QString error = result.error.isEmpty()
            ? taskResult.taskSummary.error : result.error;
        comparisonFailed(error.isEmpty() ? QStringLiteral("任务失败") : error);
    } else {
        comparisonCompleted(result.equal,
                            result.maxDifferencesReached,
                            result.progress.differencesFound,
                            result.differences);
        if (!result.notice.isEmpty()) {
            const QString tip = statusLabel_->toolTip().isEmpty()
                ? result.notice
                : (statusLabel_->toolTip() + QLatin1String("\n") + result.notice);
            statusLabel_->setToolTip(tip);
            comparisonStateLabel_->setText(comparisonStateLabel_->text() + text(" · ") + result.notice);
            comparisonStateLabel_->setToolTip(tip);
        }
    }
}

void TextCompareDialog::comparisonCompleted(
    bool equal,
    bool maxDifferencesReached,
    quint64 differencesFound,
    const QVector<textcompare::TextDifference>& differences)
{
    updateTaskState(comparetask::TaskState::Completed);
    differencesFound_ = differencesFound;
    maxDifferencesReached_ = maxDifferencesReached;
    comparisonAvailable_ = true;
    model_->setRows(differences);
    previewDocumentsLoaded_ = loadPreviewDocuments();
    QVector<bincompare::DifferenceRange> overviewRanges;
    overviewRanges.reserve(differences_.size());
    const qint64 leftSize = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size());
    const qint64 rightSize = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
    overviewUsesPreviewLines_ = previewDocumentsLoaded_;
    quint64 overviewUnits = static_cast<quint64>((std::max)(leftSize, rightSize));
    if (overviewUsesPreviewLines_) {
        overviewUnits = static_cast<quint64>((std::max)(
            leftPreview_->document()->blockCount(),
            rightPreview_->document()->blockCount()));
    }
    for (int i = 0; i < differences_.size(); ++i) {
        const textcompare::TextDifference& difference = differences_.at(i);
        bincompare::DifferenceRange range;
        if (overviewUsesPreviewLines_) {
            const int block = differenceBlockA_.value(i, -1) >= 0
                ? differenceBlockA_.at(i)
                : differenceBlockB_.value(i, -1);
            const quint64 logicalLine = block >= 0 ? static_cast<quint64>(block) : 0;
            range.offsetA = logicalLine;
            range.offsetB = logicalLine;
            range.lengthA = 1;
            range.lengthB = 1;
            range.length = 1;
        } else {
            range.offsetA = difference.lineA != 0 ? difference.offsetA : difference.offsetB;
            range.offsetB = difference.lineB != 0 ? difference.offsetB : difference.offsetA;
            range.lengthA = static_cast<quint64>(difference.textA.toUtf8().size());
            range.lengthB = static_cast<quint64>(difference.textB.toUtf8().size());
            range.length = (std::max)(quint64(1), (std::max)(range.lengthA, range.lengthB));
        }
        overviewRanges.append(range);
    }
    overview_->setProperty("textOverviewLineBased", overviewUsesPreviewLines_);
    overview_->setProperty("textOverviewUnitCount", QVariant::fromValue(overviewUnits));
    overview_->setDifferences(overviewRanges, bincompare::CompareOptions(), overviewUnits);
    const bool autoLiveEdit = previewDocumentsLoaded_ && !previewReadOnlyFallback_
        && !maxDifferencesReached
        && activeStructuredFormat_ == textcompare::StructuredFormat::None
        && manualAlignments_.isEmpty()
        && static_cast<quint64>(leftSize) + static_cast<quint64>(rightSize)
            <= 8ull * 1024ull * 1024ull;
    if (autoLiveEdit) {
        attachAutoLiveEdit(equal);
    }
    if (isStructuredTreeActive()) {
        if (!structuredTreePanel_->hasDirtySide(false) && !structuredTreePanel_->hasDirtySide(true)) {
            reloadStructuredTree();
        } else {
            statusLabel_->setText(text("树形语义视图存在未保存修改，已保留当前合并状态。"));
        }
    }
    syncLineEndingsToPreviews();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    showDifferencePreview(differences_.isEmpty() ? -1 : 0);
    applyPreviewFilter(previewFilter_);
    scheduleWrapHeightSync();
    progressBar_->setValue(maxDifferencesReached && comparedOptions_.stopAfterMaxDifferences
                               ? progressBar_->value()
                               : 1000);
    const int sectionCount = differenceSectionCount(
        differences_, differenceBlockA_, differenceBlockB_);
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
    editModeLabel_->setText(autoLiveEdit ? text("实时编辑") : text("只读"));
    if (equal) {
        statusIconLabel_->hide();
        statusIconLabel_->clear();
        statusLabel_->setText(text("0 个差异段"));
        comparisonStateLabel_->setText(text("相同"));
        statusLabel_->setToolTip(text("比较结论：左右文本内容相同。"));
    } else if (maxDifferencesReached && comparedOptions_.stopAfterMaxDifferences) {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        statusLabel_->setText(text("%1+ 个差异段").arg(sectionCount));
        comparisonStateLabel_->setText(text("扫描提前停止"));
        statusLabel_->setToolTip(text("比较结论：左右文本存在差异。扫描提前停止，至少发现并保留前 %1 处；后续内容尚未扫描。")
                                     .arg(differences.size()));
    } else if (maxDifferencesReached) {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        statusLabel_->setText(text("%1+ 个差异段").arg(sectionCount));
        comparisonStateLabel_->setText(text("差异 · 显示前 %1").arg(differences.size()));
        statusLabel_->setToolTip(text("比较结论：左右文本存在差异。已完整扫描，共发现 %1 处；当前保留前 %2 处，可在高级规则中调整上限或导出当前结果。")
                                     .arg(differencesFound)
                                     .arg(differences.size()));
    } else {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        int minorCount = 0;
        for (const textcompare::TextDifference& d : differences) {
            if (d.minor) ++minorCount;
        }
        const int importantCount = differences.size() - minorCount;
        statusLabel_->setText(text("%1 个差异段").arg(sectionCount));
        if (minorCount > 0) {
            comparisonStateLabel_->setText(
                importantCount == 0 ? text("仅次要差异") : text("差异"));
            statusLabel_->setToolTip(
                text("比较结论：共发现 %1 处差异（重要 %2 处，不重要 %3 处）；点击工具栏“次要”可一键忽略或显示不重要差异。")
                    .arg(differencesFound).arg(importantCount).arg(minorCount));
        } else {
            comparisonStateLabel_->setText(text("差异"));
            statusLabel_->setToolTip(text("比较结论：左右文本存在差异，共发现 %1 处；F7/F8 可定位上一差异区段或下一差异区段。")
                                         .arg(differencesFound));
        }
    }
    statusIconLabel_->setToolTip(statusLabel_->toolTip());
    statusIconLabel_->setAccessibleDescription(statusLabel_->toolTip());
    statusLabel_->setAccessibleDescription(statusLabel_->toolTip());
    for (QLabel* label : {comparisonStateLabel_, editModeLabel_, loadTimeLabel_}) {
        label->setToolTip(statusLabel_->toolTip());
        label->setAccessibleDescription(statusLabel_->toolTip());
    }
}

void TextCompareDialog::comparisonCanceled()
{
    updateTaskState(comparetask::TaskState::Canceled);
    statusIconLabel_->hide();
    statusIconLabel_->clear();
    statusLabel_->setText(text("文本比较已取消。"));
    comparisonStateLabel_->setText(text("已取消"));
    differencePositionLabel_->setText(text("已取消"));
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
}

void TextCompareDialog::comparisonFailed(const QString& error)
{
    updateTaskState(comparetask::TaskState::Failed);
    statusIconLabel_->hide();
    statusIconLabel_->clear();
    statusLabel_->setText(text("文本比较失败：") + error);
    comparisonStateLabel_->setText(text("失败"));
    differencePositionLabel_->setText(text("比较失败"));
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void TextCompareDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (!event) return;
    if (event->type() == QEvent::PaletteChange
        || event->type() == QEvent::StyleChange) {
        const bool prev = applyingInlineDocument_;
        applyingInlineDocument_ = true;
        if (leftSyntaxHighlighter_) leftSyntaxHighlighter_->rehighlight();
        if (rightSyntaxHighlighter_) rightSyntaxHighlighter_->rehighlight();
        applyingInlineDocument_ = prev;
    }
}

void TextCompareDialog::exportReport()
{
    if (!comparisonAvailable_) {
        return;
    }
    QString selectedFilter;
    const QString path = QFileDialog::getSaveFileName(this,
                                                      text("导出文本比较报告"),
                                                      text("text-comparison.html"),
                                                      text("HTML 差异报告 (*.html *.htm);;CSV 文件 (*.csv)"),
                                                      &selectedFilter);
    if (path.isEmpty()) {
        return;
    }
    const bool isCsv = path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive);
    const bool isHtml = !isCsv && (path.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)
        || path.endsWith(QStringLiteral(".htm"), Qt::CaseInsensitive)
        || selectedFilter.contains(QStringLiteral("HTML")));
    QString error;
    const bool saved = isHtml
        ? textcompare::saveTextReportHtml(path,
                                          comparedLeftPath_,
                                          comparedRightPath_,
                                          comparedOptions_,
                                          differencesFound_,
                                          maxDifferencesReached_,
                                          differences_,
                                          &error)
        : textcompare::saveTextReportCsv(path,
                                         comparedLeftPath_,
                                         comparedRightPath_,
                                         comparedOptions_,
                                         differencesFound_,
                                         maxDifferencesReached_,
                                         differences_,
                                         &error);
    if (!saved) {
        QMessageBox::critical(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("文本比较报告已导出：") + path);
}

bool TextCompareDialog::canPrint() const
{
    return !isComparisonRunning() && comparisonAvailable_;
}

bool TextCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的文本比较结果。");
        return false;
    }
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        comparedLeftPath_, comparedRightPath_, comparedOptions_,
        differencesFound_, maxDifferencesReached_, differences_);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void TextCompareDialog::printPreview()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成文本比较再进行打印预览。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        comparedLeftPath_, comparedRightPath_, comparedOptions_,
        differencesFound_, maxDifferencesReached_, differences_);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    printbus::preview(this, job);
}

void TextCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成文本比较再导出 PDF。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        comparedLeftPath_, comparedRightPath_, comparedOptions_,
        differencesFound_, maxDifferencesReached_, differences_);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    QString savedPath;
    if (printbus::promptExportPdf(this, job, &savedPath)) {
        statusLabel_->setText(text("文本比较 PDF 已保存：") + savedPath);
    }
}

void TextCompareDialog::openSelectedOffset(int row, int column)
{
    Q_UNUSED(column);
    if (row < 0 || row >= differences_.size()) {
        return;
    }
    const textcompare::TextDifference& difference = differences_.at(row);
    quint64 offsetA = difference.offsetA;
    quint64 offsetB = difference.offsetB;
    const bool hasA = difference.lineA != 0;
    const bool hasB = difference.lineB != 0;
    if (!hasA) {
        offsetA = offsetB;
    }
    if (!hasB) {
        offsetB = offsetA;
    }
    emit openOffsetsRequested(comparedLeftPath_, comparedRightPath_, offsetA, offsetB);
}

void TextCompareDialog::setRunning(bool running)
{
    const bool wasRecompareEnabled = recompareAction_ && recompareAction_->isEnabled();
    const bool configurationEnabled = !running;
    leftEdit_->setEnabled(configurationEnabled);
    rightEdit_->setEnabled(configurationEnabled);
    leftButton_->setEnabled(configurationEnabled);
    rightButton_->setEnabled(configurationEnabled);
    ignoreWhitespaceCheck_->setEnabled(!running);
    ignoreLeadWsCheck_->setEnabled(!running);
    ignoreInnerWsCheck_->setEnabled(!running);
    ignoreTrailWsCheck_->setEnabled(!running);
    ignoreCaseCheck_->setEnabled(!running);
    compareEolCheck_->setEnabled(!running);
    ignoreCommentsCheck_->setEnabled(!running);
    orphansImportantCheck_->setEnabled(!running);
    ignoreRegexEdit_->setEnabled(!running);
    replacementRulesEdit_->setEnabled(!running);
    detectMovedCheck_->setEnabled(!running);
    structuredFormatCombo_->setEnabled(!running);
    const bool canExportNorm = !running && activeStructuredFormat_ != textcompare::StructuredFormat::None
        && (!normalizedLeftText_.isEmpty() || !normalizedRightText_.isEmpty());
    if (exportNormalizedButton_) exportNormalizedButton_->setEnabled(canExportNorm);
    if (exportNormalizedAction_) exportNormalizedAction_->setEnabled(canExportNorm);
    minorDifferencesButton_->setEnabled(!running);
    const auto alignMode = static_cast<textcompare::AlignMode>(
        alignModeCombo_->currentData().toInt());
    alignModeCombo_->setEnabled(!running);
    skewSpin_->setEnabled(!running && alignMode != textcompare::AlignMode::Unaligned);
    closenessCheck_->setEnabled(!running && alignMode == textcompare::AlignMode::Standard);
    neverAlignCheck_->setEnabled(!running);
    maxDifferencesSpin_->setEnabled(!running);
    stopAtMaxCheck_->setEnabled(!running);
    advancedButton_->setEnabled(!running);
    swapAction_->setEnabled(!running);
    if (pasteLeftAction_) pasteLeftAction_->setEnabled(!running);
    if (pasteRightAction_) pasteRightAction_->setEnabled(!running);
    if (compareClipAction_) compareClipAction_->setEnabled(!running);
    recompareAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    exportButton_->setEnabled(!running && comparisonAvailable_);
    if (printPreviewAction_) printPreviewAction_->setEnabled(canPrint());
    if (exportPdfAction_) exportPdfAction_->setEnabled(canPrint());
    editButton_->setEnabled(!running);
    previousSectionAction_->setEnabled(!running && !inlineRecomparePending_ && !differences_.isEmpty());
    nextSectionAction_->setEnabled(!running && !inlineRecomparePending_ && !differences_.isEmpty());
    previousDifferenceAction_->setEnabled(!running && !inlineRecomparePending_ && !differences_.isEmpty());
    nextDifferenceAction_->setEnabled(!running && !inlineRecomparePending_ && !differences_.isEmpty());
    differenceListButton_->setEnabled(!running && comparisonAvailable_ && !differences_.isEmpty());
    for (QAction* action : filterActions_) {
        action->setEnabled(!running && comparisonAvailable_);
    }
    overview_->setEnabled(!running && comparisonAvailable_
                          && (!differences_.isEmpty() || !previewDocumentsLoaded_));
    progressBar_->setVisible(running);
    setInlineDirty();
    updateCopyActions();
    syncBookmarks();
    syncAlign();
    syncV63RunningState(running);
    const bool isRecompareEnabled = recompareAction_ && recompareAction_->isEnabled();
    if (wasRecompareEnabled != isRecompareEnabled) {
        emit recompareAvailabilityChanged();
    }
}

