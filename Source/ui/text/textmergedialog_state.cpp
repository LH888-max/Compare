#include "textmergedialog.h"
#include "textcodec.h"
#include "textmergewidgets.h"
#include "textsyntax.h"

#include "asynctaskhost.h"
#include "apptheme.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QApplication>
#include <QCheckBox>
#include <QAction>
#include <QCloseEvent>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFormat>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include "textmergedialog_internal.h"

using namespace textmergedialog_detail;

bool TextMergeDialog::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

bool TextMergeDialog::canRecompare() const
{
    return !busy() && !leftEdit_->text().trimmed().isEmpty()
        && !rightEdit_->text().trimmed().isEmpty();
}

bool TextMergeDialog::triggerRecompare()
{
    if (!canRecompare()) return false;
    startMerge();
    return true;
}

bool TextMergeDialog::shouldAutoRunMerge() const
{
    if (busy() || hasUnsavedChanges()) return false;
    const QString left = leftEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    const QString base = baseEdit_->text().trimmed();
    if (left.isEmpty() || right.isEmpty()) return false;
    if (!QFileInfo(left).isFile() || !QFileInfo(right).isFile()) return false;
    if (!base.isEmpty() && !QFileInfo(base).isFile()) return false;
    return true;
}

void TextMergeDialog::scheduleAutoMerge()
{
    if (autoMergeScheduled_ || !shouldAutoRunMerge()) return;
    autoMergeScheduled_ = true;
    QTimer::singleShot(0, this, [this]() {
        autoMergeScheduled_ = false;
        if (shouldAutoRunMerge()) {
            startMerge();
        }
    });
}

void TextMergeDialog::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

QString TextMergeDialog::inputPath(int slot) const
{
    if (slot == 0) return baseEdit_->text().trimmed();
    if (slot == 1) return leftEdit_->text().trimmed();
    return rightEdit_->text().trimmed();
}

void TextMergeDialog::setInputPath(int slot, const QString& path)
{
    if (busy()) return;
    if (slot == 0) {
        baseEdit_->setText(path);
        loadSourcePreview(path, basePreview_);
    } else if (slot == 1) {
        leftEdit_->setText(path);
        loadSourcePreview(path, leftPreview_);
    } else {
        rightEdit_->setText(path);
        loadSourcePreview(path, rightPreview_);
    }
}

bool TextMergeDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("三方合并正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void TextMergeDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<int> TextMergeDialog::dropSlot(const QPoint& globalPos) const
{
    const QPoint local = mapFromGlobal(globalPos);
    if (!rect().contains(local) || width() <= 0) return std::nullopt;
    if (const QWidget* hit = childAt(local)) {
        const QList<QPair<int, QList<const QWidget*>>> slotsList = {
            {0, {basePathField_, basePreview_}},
            {1, {leftPathField_, leftPreview_}},
            {2, {rightPathField_, rightPreview_}}
        };
        for (const auto& entry : slotsList) {
            for (const QWidget* widget : entry.second) {
                if (widget && (widget == hit || widget->isAncestorOf(hit))) return entry.first;
            }
        }
        if (workflowux::isNeutralDropTarget(this, hit)
            || outputEdit_ == hit || outputEdit_->isAncestorOf(hit)
            || conflictTable_ == hit || conflictTable_->isAncestorOf(hit)
            || conflictActionsWidget_ == hit || conflictActionsWidget_->isAncestorOf(hit)) {
            return std::nullopt;
        }
    }
    const int third = qBound(0, local.x() * 3 / width(), 2);
    // Source splitter order is Left(1), Base(0), Right(2).
    if (third == 0) return 1;
    if (third == 1) return 0;
    return 2;
}

void TextMergeDialog::dropFiles(const QStringList& paths, std::optional<int> slot)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 3 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isFile();
        })) {
        setDropStatus(text("请拖入一个至三个本地文本文件。"));
        return;
    }
    if (paths.size() == 3) {
        setInputPath(1, paths.at(0));
        setInputPath(0, paths.at(1));
        setInputPath(2, paths.at(2));
        if (!outputEdit_->document()->isModified() && !choicesModified_) startMerge();
        return;
    }
    if (paths.size() == 2) {
        setInputPath(1, paths.at(0));
        setInputPath(2, paths.at(1));
        if (!outputEdit_->document()->isModified() && !choicesModified_) startMerge();
        return;
    }
    int targetSlot = slot.value_or(-1);
    if (targetSlot < 0) {
        if (inputPath(1).isEmpty()) targetSlot = 1;
        else if (inputPath(0).isEmpty()) targetSlot = 0;
        else targetSlot = 2;
    }
    setInputPath(targetSlot, paths.first());
    if (!inputPath(1).isEmpty() && !inputPath(2).isEmpty()
        && !outputEdit_->document()->isModified() && !choicesModified_) {
        startMerge();
    }
}

QJsonObject TextMergeDialog::sessionState() const
{
    return {{QStringLiteral("basePathEdit"), baseEdit_->text()},
            {QStringLiteral("leftPathEdit"), leftEdit_->text()},
            {QStringLiteral("rightPathEdit"), rightEdit_->text()},
            {QStringLiteral("mergeIgnoreWhitespace"), ignoreWhitespaceCheck_->isChecked()},
            {QStringLiteral("mergeIgnoreCase"), ignoreCaseCheck_->isChecked()},
            {QStringLiteral("mergeIgnoreComments"), ignoreCommentsCheck_->isChecked()},
            {QStringLiteral("mergeLookahead"), lookaheadSpin_->value()}};
}

bool TextMergeDialog::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = text("三方合并任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    anchors_.clear();
    anchorUndo_.clear();
    conflicts_.clear();
    trackedConflicts_.clear();
    activeConflictIndices_.clear();
    currentConflict_ = -1;
    conflictNavigationValid_ = false;
    sections_.clear();
    trackedSections_.clear();
    originalMergedText_.clear();
    choicesModified_ = false;
    mergeSummary_ = textmerge::TextMergeSummary();
    updatingOutput_ = true;
    outputEdit_->clear();
    outputEdit_->document()->setModified(false);
    outputEdit_->setOutputLineMetas({});
    updatingOutput_ = false;
    rebuildConflictTable();
    updateConflictControls();
    updateMergeSummaryLabel();
    notifyDirty();
    const QString base = state.value(QStringLiteral("basePathEdit")).toString();
    const QString left = state.value(QStringLiteral("leftPathEdit")).toString();
    const QString right = state.value(QStringLiteral("rightPathEdit")).toString();
    baseEdit_->setText(base);
    leftEdit_->setText(left);
    rightEdit_->setText(right);
    ignoreWhitespaceCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreWhitespace")).toBool());
    ignoreCaseCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreCase")).toBool());
    ignoreCommentsCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreComments")).toBool(false));
    lookaheadSpin_->setValue(state.value(QStringLiteral("mergeLookahead")).toInt(64));
    loadSourcePreview(base, basePreview_);
    loadSourcePreview(left, leftPreview_);
    loadSourcePreview(right, rightPreview_);
    updateAnchorMarks();
    syncAnchorActions();
    restoring_ = false;
    scheduleAutoMerge();
    return true;
}

bool TextMergeDialog::addAnchor(bool rightSide,
                                quint64 baseLine,
                                quint64 sideLine,
                                QString* error)
{
    if (busy()) {
        if (error) *error = text("合并任务正在运行，请等待结束后再添加手工对齐。");
        return false;
    }
    const bool twoWay = baseEdit_->text().trimmed().isEmpty();
    const quint64 firstMax = static_cast<quint64>(
        effectiveDocumentLineCount((twoWay ? leftPreview_ : basePreview_)->document()));
    const MergeCodeEdit* secondEdit = twoWay ? rightPreview_ : (rightSide ? rightPreview_ : leftPreview_);
    const quint64 secondMax = static_cast<quint64>(
        effectiveDocumentLineCount(secondEdit->document()));
    if (baseLine == 0 || sideLine == 0
        || (firstMax > 0 && baseLine > firstMax)
        || (secondMax > 0 && sideLine > secondMax)) {
        if (error) *error = text("手工对齐行号超出当前预览范围。");
        return false;
    }
    for (const textmerge::MergeAnchor& existing : anchors_) {
        if (!twoWay && existing.rightSide != rightSide) continue;
        if (existing.baseLine == baseLine || existing.sideLine == sideLine) {
            if (error) *error = text("该行已存在手工对齐锚点，请先撤销或清空后重设。");
            return false;
        }
        if ((existing.baseLine < baseLine && existing.sideLine > sideLine)
            || (existing.baseLine > baseLine && existing.sideLine < sideLine)) {
            if (error) *error = text("新的手工对齐锚点与已有锚点交叉冲突，已拒绝。");
            return false;
        }
    }
    anchorUndo_.append(anchors_);
    textmerge::MergeAnchor anchor;
    anchor.rightSide = twoWay ? true : rightSide;
    anchor.baseLine = baseLine;
    anchor.sideLine = sideLine;
    anchors_.append(anchor);
    updateAnchorMarks();
    syncAnchorActions();
    if (twoWay) {
        statusLabel_->setText(
            text("已锚定左侧第 %1 行 ↔ 右侧第 %2 行（当前共 %3 处手工对齐），点击“开始合并”重算。")
                .arg(baseLine).arg(sideLine).arg(anchors_.size()));
    } else {
        const QString sideLabel = rightSide ? text("右侧") : text("左侧");
        statusLabel_->setText(
            text("已锚定%1第 %2 行 ↔ 基准第 %3 行（当前共 %4 处手工对齐），点击“开始合并”重算。")
                .arg(sideLabel).arg(sideLine).arg(baseLine).arg(anchors_.size()));
    }
    return true;
}

bool TextMergeDialog::pinCurrentLine(bool rightSide)
{
    const bool twoWay = baseEdit_->text().trimmed().isEmpty();
    const quint64 firstLine = static_cast<quint64>(
        (twoWay ? leftPreview_ : basePreview_)->textCursor().blockNumber() + 1);
    const MergeCodeEdit* secondEdit = twoWay ? rightPreview_ : (rightSide ? rightPreview_ : leftPreview_);
    const quint64 secondLine = static_cast<quint64>(secondEdit->textCursor().blockNumber() + 1);
    QString err;
    if (!addAnchor(twoWay ? true : rightSide, firstLine, secondLine, &err)) {
        statusLabel_->setText(err);
        return false;
    }
    return true;
}

void TextMergeDialog::undoAnchor()
{
    if (busy() || anchorUndo_.isEmpty()) return;
    anchors_ = anchorUndo_.takeLast();
    updateAnchorMarks();
    syncAnchorActions();
    statusLabel_->setText(text("已撤销上一步手工对齐，剩余 %1 处锚点。").arg(anchors_.size()));
}

void TextMergeDialog::clearAnchors()
{
    if (busy()) return;
    if (!anchors_.isEmpty()) {
        anchorUndo_.append(anchors_);
        anchors_.clear();
    }
    updateAnchorMarks();
    syncAnchorActions();
    statusLabel_->setText(text("已清空全部三方合并手工对齐锚点。"));
}

void TextMergeDialog::updateAnchorMarks()
{
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    QVector<int> baseLines0;
    QVector<int> leftLines0;
    QVector<int> rightLines0;
    for (const textmerge::MergeAnchor& a : anchors_) {
        if (hasBase) {
            if (a.baseLine > 0) baseLines0.append(static_cast<int>(a.baseLine - 1));
            if (a.sideLine > 0) {
                if (a.rightSide) rightLines0.append(static_cast<int>(a.sideLine - 1));
                else leftLines0.append(static_cast<int>(a.sideLine - 1));
            }
        } else {
            if (a.baseLine > 0) leftLines0.append(static_cast<int>(a.baseLine - 1));
            if (a.sideLine > 0) rightLines0.append(static_cast<int>(a.sideLine - 1));
        }
    }
    const auto applyRange = [&](MergeCodeEdit* ed, quint64 start1, quint64 end1) {
        if (hasSourceConflictHighlight_ && start1 > 0) {
            const int s0 = static_cast<int>(start1 - 1);
            const int e0 = (end1 >= start1) ? static_cast<int>(end1 - 1) : s0;
            ed->setActiveHighlightRange(s0, e0);
        } else {
            ed->clearActiveHighlight();
        }
    };
    basePreview_->setAnchorLines(baseLines0);
    leftPreview_->setAnchorLines(leftLines0);
    rightPreview_->setAnchorLines(rightLines0);
    applyRange(basePreview_,
               hasBase ? highlightedConflict_.baseStartLine : 0,
               hasBase ? highlightedConflict_.baseEndLine : 0);
    applyRange(leftPreview_,
               highlightedConflict_.leftStartLine > 0 ? highlightedConflict_.leftStartLine : highlightedConflict_.baseStartLine,
               highlightedConflict_.leftStartLine > 0 ? highlightedConflict_.leftEndLine : highlightedConflict_.baseEndLine);
    applyRange(rightPreview_,
               highlightedConflict_.rightStartLine > 0 ? highlightedConflict_.rightStartLine : highlightedConflict_.baseStartLine,
               highlightedConflict_.rightStartLine > 0 ? highlightedConflict_.rightEndLine : highlightedConflict_.baseEndLine);
    setProperty("mergeAnchorCount", anchors_.size());
}

void TextMergeDialog::syncAnchorActions()
{
    const bool enabled = !busy();
    pinLeftAction_->setEnabled(enabled);
    pinRightAction_->setEnabled(enabled);
    undoAlignAction_->setEnabled(enabled && !anchorUndo_.isEmpty());
    clearAlignAction_->setEnabled(enabled && !anchors_.isEmpty());
}

bool TextMergeDialog::hasUnsavedChanges() const
{
    return outputEdit_->document()->isModified() || choicesModified_;
}

void TextMergeDialog::notifyDirty()
{
    const bool dirty = hasUnsavedChanges();
    if (dirty == lastDirty_) return;
    lastDirty_ = dirty;
    emit dirtyChanged(dirty);
}

void TextMergeDialog::closeEvent(QCloseEvent* event)
{
    const auto cancelAllHosts = [this]() {
        if (taskHost_) taskHost_->requestCancel();
        for (int i = 0; i < 3; ++i) {
            if (previewHosts_[i]) previewHosts_[i]->requestCancel();
        }
    };
    if (!isWindow() || !hasUnsavedChanges()) {
        cancelAllHosts();
        QDialog::closeEvent(event);
        return;
    }
    QMessageBox prompt(QMessageBox::Question, text("合并结果尚未保存"),
                       text("当前合并结果仍有未保存修改。关闭前是否先保存？"),
                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    prompt.button(QMessageBox::Save)->setText(text("保存"));
    prompt.button(QMessageBox::Discard)->setText(text("放弃修改"));
    prompt.button(QMessageBox::Cancel)->setText(text("取消"));
    prompt.setDefaultButton(QMessageBox::Cancel);
    const int choice = prompt.exec();
    if (choice == QMessageBox::Cancel
        || (choice == QMessageBox::Save && !saveResult())) {
        event->ignore();
        return;
    }
    cancelAllHosts();
    event->accept();
}

void TextMergeDialog::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);
    if (isWindow() && shell_ && shell_->layout()) {
        const bool compact = height() < 640;
        shell_->layout()->setContentsMargins(8, compact ? 0 : 2, 8, compact ? 0 : 2);
        shell_->layout()->setSpacing(compact ? 0 : 4);
        if (statusBar_) {
            const int statusHeight = compact ? qMax(24, statusBar_->sizeHint().height()) : 28;
            statusBar_->setMinimumHeight(statusHeight);
        }
    }
    updatePathLayout();
}

void TextMergeDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event && event->type() == QEvent::PaletteChange) {
        if (baseSyntax_) baseSyntax_->rehighlight();
        if (leftSyntax_) leftSyntax_->rehighlight();
        if (rightSyntax_) rightSyntax_->rehighlight();
        if (outputSyntax_) outputSyntax_->rehighlight();
        for (MergeCodeEdit* ed : {basePreview_, leftPreview_, rightPreview_, outputEdit_}) {
            if (ed) {
                ed->refreshViewportHighlights();
                if (ed->gutterWidget()) ed->gutterWidget()->update();
            }
        }
        if (conflictNavigationValid_ && currentConflict_ >= 0
            && currentConflict_ < activeConflictIndices_.size()) {
            selectConflict(currentConflict_);
        }
    }
}

void TextMergeDialog::browseBase()
{
    const QString path = QFileDialog::getOpenFileName(this, text("选择基准文本"), baseEdit_->text());
    if (!path.isEmpty()) {
        baseEdit_->setText(path);
        loadSourcePreview(path, basePreview_);
        if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()
            && !outputEdit_->document()->isModified() && !choicesModified_) {
            startMerge();
        }
    }
}

void TextMergeDialog::browseLeft()
{
    const QString path = QFileDialog::getOpenFileName(this, text("选择左侧文本"), leftEdit_->text());
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        loadSourcePreview(path, leftPreview_);
        if (!rightEdit_->text().trimmed().isEmpty()
            && !outputEdit_->document()->isModified() && !choicesModified_) {
            startMerge();
        }
    }
}

void TextMergeDialog::browseRight()
{
    const QString path = QFileDialog::getOpenFileName(this, text("选择右侧文本"), rightEdit_->text());
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        loadSourcePreview(path, rightPreview_);
        if (!leftEdit_->text().trimmed().isEmpty()
            && !outputEdit_->document()->isModified() && !choicesModified_) {
            startMerge();
        }
    }
}

void TextMergeDialog::startMerge()
{
    autoMergeScheduled_ = false;
    if (busy()) return;
    const QString basePath = baseEdit_->text().trimmed();
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        statusLabel_->setText(text("请至少选择左侧和右侧文本文件（基准留空将按两方合并）。"));
        return;
    }
    textmerge::TextMergeOptions options;
    options.ignoreWhitespace = ignoreWhitespaceCheck_->isChecked();
    options.ignoreCase = ignoreCaseCheck_->isChecked();
    options.ignoreComments = ignoreCommentsCheck_->isChecked();
    options.lookaheadLines = lookaheadSpin_->value();
    options.anchors = anchors_;
    if (outputEdit_->document()->isModified() || choicesModified_) {
        QMessageBox prompt(QMessageBox::Question, text("合并结果尚未保存"),
                           text("重新合并会替换当前编辑结果。是否先保存？"),
                           QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
        prompt.button(QMessageBox::Save)->setText(text("保存"));
        prompt.button(QMessageBox::Discard)->setText(text("放弃修改"));
        prompt.button(QMessageBox::Cancel)->setText(text("取消"));
        prompt.setDefaultButton(QMessageBox::Cancel);
        const int choice = prompt.exec();
        if (choice != QMessageBox::Discard && (choice != QMessageBox::Save || !saveResult())) {
            return;
        }
    }
    workflowux::setRetryState(mergeButton_, text("开始合并"), false);
    auto resultBox = std::make_shared<textmerge::TextMergeResult>();
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在读取并合并…"));
    taskHost_->start(
        [basePath, leftPath, rightPath, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = textmerge::mergeTextFiles(
                basePath, leftPath, rightPath, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const textmerge::TextMergeProgress& progress) {
                    const int pct = progress.totalInputBytes == 0 ? 1000
                        : static_cast<int>(qMin<quint64>(1000, progress.inputBytesRead * 1000 / progress.totalInputBytes));
                    report(pct, 1000,
                           text("已读取 %1 / %2 字节，已发现 %3 个冲突。")
                               .arg(QString::number(progress.inputBytesRead))
                               .arg(QString::number(progress.totalInputBytes))
                               .arg(QString::number(progress.conflictsFound)));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("无法完成三方文本合并。") : resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            setRunning(false);
            if (out.canceled || resultBox->canceled) mergeCanceled();
            else if (!out.ok || !resultBox->ok) mergeFailed(out.error);
            else {
                detectedEncoding_ = resultBox->detectedEncoding;
                detectedBom_ = resultBox->detectedBom;
                detectedLineEnding_ = resultBox->detectedLineEnding.isEmpty()
                    ? QByteArray("\n") : resultBox->detectedLineEnding;
                sections_ = resultBox->sections;
                mergeSummary_ = resultBox->summary;
                mergeCompleted(resultBox->clean, resultBox->mergedText, resultBox->conflicts);
            }
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

void TextMergeDialog::cancelMerge()
{
    if (!busy()) return;
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消三方合并..."));
}

void TextMergeDialog::updateProgress(quint64 totalInputBytes,
                                     quint64 inputBytesRead,
                                     quint64 conflictsFound)
{
    const int value = totalInputBytes == 0 ? 1000
        : static_cast<int>(qMin<quint64>(1000, inputBytesRead * 1000 / totalInputBytes));
    progressBar_->setValue(value);
    statusLabel_->setText(text("已读取 %1 / %2 字节，已发现 %3 个冲突。")
        .arg(QString::number(inputBytesRead))
        .arg(QString::number(totalInputBytes))
        .arg(QString::number(conflictsFound)));
}

void TextMergeDialog::mergeCompleted(
    bool clean,
    const QByteArray& mergedText,
    const QVector<textmerge::TextMergeConflict>& conflicts)
{
    originalMergedText_ = mergedText.isNull() ? QByteArray("") : mergedText;
    choicesModified_ = false;
    conflicts_ = conflicts;
    trackedConflicts_.clear();
    trackedSections_.clear();
    activeConflictIndices_.clear();
    currentConflict_ = conflicts.isEmpty() ? -1 : 0;
    conflictNavigationValid_ = !conflicts.isEmpty();
    updatingOutput_ = true;
    outputEdit_->clearActiveHighlight();
    outputEdit_->clearSearchHighlight();
    clearSourceConflictHighlights();
    constexpr int kOutputSyntaxLimitBytes = 2 * 1024 * 1024;
    if (outputSyntax_) {
        const QString langPath = !baseEdit_->text().trimmed().isEmpty()
            ? baseEdit_->text().trimmed()
            : (!leftEdit_->text().trimmed().isEmpty()
                ? leftEdit_->text().trimmed() : rightEdit_->text().trimmed());
        outputSyntax_->setFilePath(originalMergedText_.size() <= kOutputSyntaxLimitBytes ? langPath : QString());
    }
    outputEdit_->setPlainText(QString::fromUtf8(mergedText));
    outputEdit_->document()->clearUndoRedoStacks();

    const int maxPos = qMax(0, outputEdit_->document()->characterCount() - 1);
    // Linear O(N) byte-offset -> QTextDocument character position converter
    int scanByte = 0;
    int scanChar = 0;
    const auto advanceToByte = [&](int targetByte) -> int {
        const int clamped = qBound(0, targetByte, originalMergedText_.size());
        if (clamped < scanByte) {
            scanByte = 0;
            scanChar = 0;
        }
        if (clamped > scanByte) {
            scanChar += normalizeNewlinesToLf(
                originalMergedText_.mid(scanByte, clamped - scanByte)).size();
            scanByte = clamped;
        }
        return qMin(scanChar, maxPos);
    };

    trackedConflicts_.reserve(conflicts.size());
    for (int i = 0; i < conflicts.size(); ++i) {
        const textmerge::TextMergeConflict& conflict = conflicts.at(i);
        const int charStart = advanceToByte(static_cast<int>(qMin<quint64>(
            conflict.outputOffset, static_cast<quint64>(originalMergedText_.size()))));
        const int charEnd = advanceToByte(static_cast<int>(qMin<quint64>(
            conflict.outputOffset + conflict.outputLength,
            static_cast<quint64>(originalMergedText_.size()))));
        TrackedConflict tc;
        tc.data = conflict;
        tc.startPos = charStart;
        tc.endPos = charEnd;
        tc.active = rangeContainsConflictMarkers(outputEdit_->document(), charStart, charEnd);
        if (tc.active) activeConflictIndices_.append(i);
        trackedConflicts_.append(tc);
    }

    scanByte = 0;
    scanChar = 0;
    trackedSections_.reserve(sections_.size());
    for (const auto& sec : sections_) {
        const int charStart = advanceToByte(static_cast<int>(qMin<quint64>(
            sec.outputOffset, static_cast<quint64>(originalMergedText_.size()))));
        const int charEnd = advanceToByte(static_cast<int>(qMin<quint64>(
            sec.outputOffset + sec.outputLength,
            static_cast<quint64>(originalMergedText_.size()))));
        TrackedSection ts;
        ts.data = sec;
        ts.startPos = charStart;
        ts.endPos = charEnd;
        trackedSections_.append(ts);
    }

    lastFindPane_ = nullptr;
    lastFindStart_ = -1;
    lastFindEnd_ = -1;
    updatingOutput_ = false;
    outputEdit_->document()->setModified(false);
    notifyDirty();
    conflictNavigationValid_ = !activeConflictIndices_.isEmpty();
    currentConflict_ = activeConflictIndices_.isEmpty() ? -1 : 0;
    rebuildSourceDiffTags();
    rebuildOutputSectionMetas();
    rebuildConflictTable();
    updateConflictControls();
    if (!activeConflictIndices_.isEmpty()) selectConflict(0);
    progressBar_->setValue(1000);
    saveButton_->setEnabled(true);
    saveAction_->setEnabled(true);
    statusLabel_->setText(clean
        ? text("自动合并完成，没有冲突；可自由编辑、点击左侧来源条切换采纳并保存结果。")
        : text("合并完成，存在 %1 个冲突；可导航采用基准/左/右/先左后右/先右后左，或点击来源条切换（支持 Ctrl+Z 撤销）。")
              .arg(activeConflictIndices_.size()));
}

void TextMergeDialog::startTwoWayMerge(const QString& leftPath, const QString& rightPath)
{
    setInputPath(0, QString());
    setInputPath(1, leftPath);
    setInputPath(2, rightPath);
    startMerge();
}

bool TextMergeDialog::adoptSelectionFrom(bool rightSide)
{
    if (busy()) return false;
    QPlainTextEdit* source = rightSide ? rightPreview_ : leftPreview_;
    if (!source) return false;
    QTextCursor srcCursor = source->textCursor();
    QString snippet;
    if (srcCursor.hasSelection()) {
        snippet = srcCursor.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    } else {
        snippet = srcCursor.block().text();
        if (!snippet.isEmpty()) snippet.append(QLatin1Char('\n'));
    }
    if (snippet.isEmpty()) {
        statusLabel_->setText(text("请先在左侧或右侧预览中选中内容或将光标置于目标行。"));
        return false;
    }
    const QString sideLabel = rightSide ? text("右侧") : text("左侧");
    if (conflictNavigationValid_ && currentConflict_ >= 0
        && currentConflict_ < activeConflictIndices_.size()
        && !outputEdit_->textCursor().hasSelection()) {
        const int idx = activeConflictIndices_.at(currentConflict_);
        TrackedConflict& tc = trackedConflicts_[idx];
        const int startPos = tc.startPos;
        const int endPos = tc.endPos;
        if (startPos < endPos && rangeContainsConflictMarkers(outputEdit_->document(), startPos, endPos)) {
            QTextCursor edit(outputEdit_->document());
            edit.beginEditBlock();
            edit.setPosition(startPos);
            edit.setPosition(endPos, QTextCursor::KeepAnchor);
            edit.insertText(snippet);
            edit.endEditBlock();
            outputEdit_->setTextCursor(edit);
            choicesModified_ = true;
            syncConflictsAfterEdit();
            syncSectionsAfterEdit();
            notifyDirty();
            if (activeConflictIndices_.isEmpty()) {
                statusLabel_->setText(text("已采用%1选区解决全部冲突（Ctrl+Z 可撤销）；可检查结果并保存。").arg(sideLabel));
            } else {
                statusLabel_->setText(text("已采用%1选区，剩余 %2 个冲突（Ctrl+Z 可撤销）。")
                                          .arg(sideLabel)
                                          .arg(activeConflictIndices_.size()));
            }
            return true;
        }
    }
    QTextCursor outCursor = outputEdit_->textCursor();
    outCursor.beginEditBlock();
    outCursor.insertText(snippet);
    outCursor.endEditBlock();
    outputEdit_->setTextCursor(outCursor);
    outputEdit_->setFocus();
    statusLabel_->setText(text("已将%1选区插入合并结果光标处。").arg(sideLabel));
    return true;
}

void TextMergeDialog::mergeCanceled()
{
    statusLabel_->setText(text("合并已取消。"));
}

void TextMergeDialog::mergeFailed(const QString& error)
{
    statusLabel_->setText(error);
    workflowux::setRetryState(mergeButton_, text("开始合并"), true);
    QMessageBox::critical(this, text("合并失败"), error);
}
