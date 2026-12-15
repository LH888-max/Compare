#include "textmergedialog.h"
#include "textcodec.h"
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
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include "textmergedialog_internal.h"

using namespace textmergedialog_detail;

bool TextMergeDialog::busy() const
{
    return taskHost_ && taskHost_->isRunning();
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
    const quint64 baseMax = static_cast<quint64>(basePreview_->document()->blockCount());
    const QPlainTextEdit* sideEdit = rightSide ? rightPreview_ : leftPreview_;
    const quint64 sideMax = static_cast<quint64>(sideEdit->document()->blockCount());
    if (baseLine == 0 || sideLine == 0
        || (baseMax > 0 && baseLine > baseMax)
        || (sideMax > 0 && sideLine > sideMax)) {
        if (error) *error = text("手工对齐行号超出当前预览范围。");
        return false;
    }
    for (const textmerge::MergeAnchor& existing : anchors_) {
        if (existing.rightSide != rightSide) continue;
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
    anchor.rightSide = rightSide;
    anchor.baseLine = baseLine;
    anchor.sideLine = sideLine;
    anchors_.append(anchor);
    updateAnchorMarks();
    syncAnchorActions();
    const QString sideLabel = rightSide ? text("右侧") : text("左侧");
    statusLabel_->setText(
        text("已锚定%1第 %2 行 ↔ 基准第 %3 行（当前共 %4 处手工对齐），点击“开始合并”重算。")
            .arg(sideLabel).arg(sideLine).arg(baseLine).arg(anchors_.size()));
    return true;
}

bool TextMergeDialog::pinCurrentLine(bool rightSide)
{
    const quint64 baseLine = static_cast<quint64>(basePreview_->textCursor().blockNumber() + 1);
    const QPlainTextEdit* sideEdit = rightSide ? rightPreview_ : leftPreview_;
    const quint64 sideLine = static_cast<quint64>(sideEdit->textCursor().blockNumber() + 1);
    QString err;
    if (!addAnchor(rightSide, baseLine, sideLine, &err)) {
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
    const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor anchorBg = dark ? QColor(20, 68, 82) : QColor(214, 244, 250);
    const QColor conflictBg = dark ? QColor(74, 58, 22) : QColor(254, 243, 199);
    const auto buildMarks = [&](QPlainTextEdit* editor,
                                const QVector<quint64>& anchorLines,
                                quint64 conflictStart,
                                quint64 conflictEnd) {
        QList<QTextEdit::ExtraSelection> selections;
        if (hasSourceConflictHighlight_ && conflictStart > 0) {
            const quint64 effectiveEnd = qMax(conflictStart, conflictEnd);
            for (quint64 ln = conflictStart; ln <= effectiveEnd; ++ln) {
                const QTextBlock block = editor->document()->findBlockByNumber(
                    static_cast<int>(ln - 1));
                if (!block.isValid()) break;
                QTextEdit::ExtraSelection sel;
                sel.cursor = QTextCursor(block);
                sel.format.setProperty(QTextFormat::FullWidthSelection, true);
                sel.format.setBackground(conflictBg);
                selections.append(sel);
            }
        }
        for (quint64 line : anchorLines) {
            if (line == 0) continue;
            const QTextBlock block = editor->document()->findBlockByNumber(
                static_cast<int>(line - 1));
            if (!block.isValid()) continue;
            QTextEdit::ExtraSelection sel;
            sel.cursor = QTextCursor(block);
            sel.format.setProperty(QTextFormat::FullWidthSelection, true);
            sel.format.setBackground(anchorBg);
            selections.append(sel);
        }
        editor->setExtraSelections(selections);
    };
    QVector<quint64> baseLines;
    QVector<quint64> leftLines;
    QVector<quint64> rightLines;
    for (const textmerge::MergeAnchor& a : anchors_) {
        baseLines.append(a.baseLine);
        if (a.rightSide) rightLines.append(a.sideLine);
        else leftLines.append(a.sideLine);
    }
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    buildMarks(basePreview_, baseLines,
               hasBase ? highlightedConflict_.baseStartLine : 0,
               hasBase ? highlightedConflict_.baseEndLine : 0);
    buildMarks(leftPreview_, leftLines,
               highlightedConflict_.leftStartLine > 0 ? highlightedConflict_.leftStartLine : highlightedConflict_.baseStartLine,
               highlightedConflict_.leftEndLine > 0 ? highlightedConflict_.leftEndLine : highlightedConflict_.baseEndLine);
    buildMarks(rightPreview_, rightLines,
               highlightedConflict_.rightStartLine > 0 ? highlightedConflict_.rightStartLine : highlightedConflict_.baseStartLine,
               highlightedConflict_.rightEndLine > 0 ? highlightedConflict_.rightEndLine : highlightedConflict_.baseEndLine);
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
    if (!isWindow() || !hasUnsavedChanges()) {
        if (taskHost_) taskHost_->requestCancel();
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
    if (taskHost_) taskHost_->requestCancel();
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
        if (conflictNavigationValid_ && currentConflict_ >= 0
            && currentConflict_ < conflicts_.size()) {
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
            detectedEncoding_ = resultBox->detectedEncoding;
            detectedBom_ = resultBox->detectedBom;
            detectedLineEnding_ = resultBox->detectedLineEnding.isEmpty()
                ? QByteArray("\n") : resultBox->detectedLineEnding;
            setRunning(false);
            if (out.canceled || resultBox->canceled) mergeCanceled();
            else if (!out.ok || !resultBox->ok) mergeFailed(out.error);
            else mergeCompleted(resultBox->clean, resultBox->mergedText, resultBox->conflicts);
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
    activeConflictIndices_.clear();
    currentConflict_ = conflicts.isEmpty() ? -1 : 0;
    conflictNavigationValid_ = !conflicts.isEmpty();
    updatingOutput_ = true;
    outputEdit_->setExtraSelections({});
    clearSourceConflictHighlights();
    if (outputSyntax_) {
        const QString langPath = !baseEdit_->text().trimmed().isEmpty()
            ? baseEdit_->text().trimmed()
            : (!leftEdit_->text().trimmed().isEmpty()
                ? leftEdit_->text().trimmed() : rightEdit_->text().trimmed());
        outputSyntax_->setFilePath(langPath);
    }
    outputEdit_->setPlainText(QString::fromUtf8(mergedText));
    outputEdit_->document()->clearUndoRedoStacks();

    const int maxPos = qMax(0, outputEdit_->document()->characterCount() - 1);
    trackedConflicts_.reserve(conflicts.size());
    for (int i = 0; i < conflicts.size(); ++i) {
        const textmerge::TextMergeConflict& conflict = conflicts.at(i);
        const int byteOffset = static_cast<int>(qMin<quint64>(
            conflict.outputOffset, static_cast<quint64>(originalMergedText_.size())));
        const int byteEnd = static_cast<int>(qMin<quint64>(
            conflict.outputOffset + conflict.outputLength,
            static_cast<quint64>(originalMergedText_.size())));
        const int charStart = qMin(normalizeNewlinesToLf(originalMergedText_.left(byteOffset)).size(), maxPos);
        const int charEnd = qMin(normalizeNewlinesToLf(originalMergedText_.left(byteEnd)).size(), maxPos);
        TrackedConflict tc;
        tc.data = conflict;
        tc.startCursor = QTextCursor(outputEdit_->document());
        tc.startCursor.setKeepPositionOnInsert(false);
        tc.startCursor.setPosition(charStart);
        tc.endCursor = QTextCursor(outputEdit_->document());
        tc.endCursor.setKeepPositionOnInsert(true);
        tc.endCursor.setPosition(charEnd);
        tc.active = rangeContainsConflictMarkers(outputEdit_->document(), charStart, charEnd);
        if (tc.active) activeConflictIndices_.append(i);
        trackedConflicts_.append(tc);
    }
    updatingOutput_ = false;
    outputEdit_->document()->setModified(false);
    notifyDirty();
    conflictNavigationValid_ = !activeConflictIndices_.isEmpty();
    currentConflict_ = activeConflictIndices_.isEmpty() ? -1 : 0;
    rebuildConflictTable();
    updateConflictControls();
    if (!activeConflictIndices_.isEmpty()) selectConflict(0);
    progressBar_->setValue(1000);
    saveButton_->setEnabled(true);
    saveAction_->setEnabled(true);
    statusLabel_->setText(clean
        ? text("自动合并完成，没有冲突；可自由编辑、采用选区并保存结果。")
        : text("合并完成，存在 %1 个冲突；可导航采用基准/左/右/两侧，支持手工编辑并保留 Ctrl+Z 撤销。")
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
        const int startPos = tc.startCursor.position();
        const int endPos = tc.endCursor.position();
        if (startPos < endPos && rangeContainsConflictMarkers(outputEdit_->document(), startPos, endPos)) {
            updatingOutput_ = true;
            QTextCursor edit(outputEdit_->document());
            edit.beginEditBlock();
            edit.setPosition(startPos);
            edit.setPosition(endPos, QTextCursor::KeepAnchor);
            edit.insertText(snippet);
            edit.endEditBlock();
            outputEdit_->setTextCursor(edit);
            updatingOutput_ = false;
            choicesModified_ = true;
            syncConflictsAfterEdit();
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
