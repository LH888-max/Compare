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

void TextMergeDialog::setOutputPath(const QString& path)
{
    outputPath_ = path.trimmed();
    outputSnapshot_ = atomicwriter::FileSnapshot();
    if (!outputPath_.isEmpty()) {
        if (QFileInfo::exists(outputPath_)) {
            atomicwriter::captureSnapshot(outputPath_, &outputSnapshot_);
        }
        statusLabel_->setText(text("已绑定输出路径（Ctrl+S 直接保存）：")
                              + QDir::toNativeSeparators(outputPath_));
    }
}

bool TextMergeDialog::saveResult()
{
    const QString textToSave = outputEdit_->toPlainText();
    const QByteArray utf8Check = textToSave.toUtf8();
    if (hasConflictMarker(utf8Check)
        && QMessageBox::question(
               this, text("仍有冲突标记"),
               text("合并结果中仍有冲突标记。确定仍要保存吗？"),
               QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel)
            != QMessageBox::Save) {
        return false;
    }
    QString path = outputPath_;
    if (path.isEmpty()) {
        path = QFileDialog::getSaveFileName(this, text("保存合并结果"));
    } else {
        const QString parentDir = QFileInfo(path).absolutePath();
        if (!parentDir.isEmpty()) {
            QDir().mkpath(parentDir);
        }
    }
    if (path.isEmpty()) return false;
    const QByteArray encoded = textcodec::encodeText(
        textToSave, detectedEncoding_, detectedBom_, detectedLineEnding_);
    const QString absTarget = QFileInfo(path).absoluteFilePath();
    const atomicwriter::FileSnapshot* expectedSnap =
        (outputSnapshot_.valid && outputSnapshot_.path.compare(absTarget, Qt::CaseInsensitive) == 0)
            ? &outputSnapshot_
            : nullptr;
    atomicwriter::FileSnapshot refreshedSnap;
    QString error;
    if (!textmerge::saveMergedText(path, encoded, &error, expectedSnap, &refreshedSnap)) {
        QMessageBox::critical(this, text("保存失败"), error);
        return false;
    }
    outputSnapshot_ = refreshedSnap;
    outputEdit_->document()->setModified(false);
    originalMergedText_ = utf8Check;
    choicesModified_ = false;
    notifyDirty();
    statusLabel_->setText(text("已保存合并结果：") + path);
    emit mergedFileSaved(path);
    return true;
}

void TextMergeDialog::jumpToConflict(int row, int)
{
    if (!conflictNavigationValid_) return;
    selectConflict(row);
}

void TextMergeDialog::previousConflict()
{
    if (!conflictNavigationValid_ || activeConflictIndices_.isEmpty()) return;
    selectConflict((currentConflict_ + activeConflictIndices_.size() - 1)
                   % activeConflictIndices_.size());
}

void TextMergeDialog::nextConflict()
{
    if (!conflictNavigationValid_ || activeConflictIndices_.isEmpty()) return;
    selectConflict((currentConflict_ + 1) % activeConflictIndices_.size());
}

void TextMergeDialog::useBaseConflict()
{
    applyConflictChoice(UseBase);
}

void TextMergeDialog::useLeftConflict()
{
    applyConflictChoice(UseLeft);
}

void TextMergeDialog::useRightConflict()
{
    applyConflictChoice(UseRight);
}

void TextMergeDialog::useBothConflict()
{
    applyConflictChoice(UseBoth);
}

void TextMergeDialog::rebuildConflictTable()
{
    conflictTable_->setRowCount(activeConflictIndices_.size());
    for (int row = 0; row < activeConflictIndices_.size(); ++row) {
        const TrackedConflict& tc = trackedConflicts_.at(activeConflictIndices_.at(row));
        const int startLine = tc.startCursor.blockNumber() + 1;
        const int endPos = qMax(tc.startCursor.position(), tc.endCursor.position() - 1);
        const int endLine = outputEdit_->document()->findBlock(endPos).blockNumber() + 1;
        conflictTable_->setItem(row, 0, new QTableWidgetItem(QString::number(row + 1)));
        conflictTable_->setItem(row, 1, new QTableWidgetItem(
            QStringLiteral("%1-%2").arg(tc.data.baseStartLine).arg(tc.data.baseEndLine)));
        conflictTable_->setItem(row, 2, new QTableWidgetItem(
            text("第 %1-%2 行").arg(startLine).arg(qMax(startLine, endLine))));
    }
    conflictTable_->setVisible(!activeConflictIndices_.isEmpty());
}

void TextMergeDialog::updateConflictControls()
{
    const int count = activeConflictIndices_.size();
    const bool enabled = conflictNavigationValid_ && count > 0;
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    previousConflictButton_->setEnabled(enabled && count > 1);
    nextConflictButton_->setEnabled(enabled && count > 1);
    useBaseButton_->setEnabled(enabled && hasBase);
    useLeftButton_->setEnabled(enabled);
    useRightButton_->setEnabled(enabled);
    useBothButton_->setEnabled(enabled);
    adoptLeftSelectionButton_->setEnabled(!busy() && !leftPreview_->toPlainText().isEmpty());
    adoptRightSelectionButton_->setEnabled(!busy() && !rightPreview_->toPlainText().isEmpty());
    conflictActionsWidget_->setVisible(count > 0);
    conflictPositionLabel_->setText(count == 0
        ? text("冲突 0 / 0")
        : text("冲突 %1 / %2").arg(qBound(1, currentConflict_ + 1, count)).arg(count));
}

void TextMergeDialog::highlightSourceConflict(const textmerge::TextMergeConflict& conflict)
{
    hasSourceConflictHighlight_ = true;
    highlightedConflict_ = conflict;
    updateAnchorMarks();

    const auto scrollToLine = [](QPlainTextEdit* editor, quint64 line1Based) {
        if (!editor || line1Based == 0 || editor->document()->blockCount() <= 0) return;
        const int blkNum = qBound(0, static_cast<int>(line1Based - 1),
                                  editor->document()->blockCount() - 1);
        QTextCursor c(editor->document()->findBlockByNumber(blkNum));
        editor->setTextCursor(c);
        editor->centerCursor();
    };
    if (!baseEdit_->text().trimmed().isEmpty()) {
        scrollToLine(basePreview_, conflict.baseStartLine);
    }
    scrollToLine(leftPreview_, conflict.leftStartLine > 0 ? conflict.leftStartLine : conflict.baseStartLine);
    scrollToLine(rightPreview_, conflict.rightStartLine > 0 ? conflict.rightStartLine : conflict.baseStartLine);
}

void TextMergeDialog::clearSourceConflictHighlights()
{
    if (!hasSourceConflictHighlight_) return;
    hasSourceConflictHighlight_ = false;
    updateAnchorMarks();
}

void TextMergeDialog::selectConflict(int index)
{
    if (!conflictNavigationValid_ || index < 0 || index >= activeConflictIndices_.size()) return;
    currentConflict_ = index;
    const TrackedConflict& tc = trackedConflicts_.at(activeConflictIndices_.at(index));
    const int startPos = tc.startCursor.position();
    const int endPos = tc.endCursor.position();
    QTextCursor cursor(outputEdit_->document());
    cursor.setPosition(qMin(startPos, qMax(0, outputEdit_->document()->characterCount() - 1)));
    outputEdit_->setTextCursor(cursor);
    outputEdit_->centerCursor();
    QTextEdit::ExtraSelection selection;
    selection.cursor = cursor;
    selection.cursor.setPosition(
        qMin(endPos, qMax(0, outputEdit_->document()->characterCount() - 1)),
        QTextCursor::KeepAnchor);
    const bool darkOutput = outputEdit_->palette().color(QPalette::Base).lightnessF() < 0.5;
    selection.format.setBackground(darkOutput ? QColor(74, 58, 22) : QColor(254, 243, 199));
    selection.format.setForeground(darkOutput ? QColor(248, 250, 252) : QColor(30, 41, 59));
    outputEdit_->setExtraSelections(QList<QTextEdit::ExtraSelection>() << selection);
    highlightSourceConflict(tc.data);
    conflictTable_->selectRow(index);
    updateConflictControls();
    outputEdit_->setFocus();
}

void TextMergeDialog::applyConflictChoice(ConflictChoice choice)
{
    if (!conflictNavigationValid_ || currentConflict_ < 0
        || currentConflict_ >= activeConflictIndices_.size()) return;
    const int idx = activeConflictIndices_.at(currentConflict_);
    TrackedConflict& tc = trackedConflicts_[idx];
    const int startPos = tc.startCursor.position();
    const int endPos = tc.endCursor.position();
    if (startPos >= endPos
        || !rangeContainsConflictMarkers(outputEdit_->document(), startPos, endPos)) {
        syncConflictsAfterEdit();
        return;
    }

    QByteArray replacement;
    if (choice == UseBase) replacement = tc.data.baseText;
    else if (choice == UseLeft) replacement = tc.data.leftText;
    else if (choice == UseRight) replacement = tc.data.rightText;
    else {
        replacement = tc.data.leftText;
        if (!replacement.isEmpty() && !tc.data.rightText.isEmpty()
            && !replacement.endsWith('\n') && !replacement.endsWith('\r')) {
            replacement += detectedLineEnding_;
        }
        replacement += tc.data.rightText;
    }
    const QString replacementText = normalizeNewlinesToLf(replacement);

    updatingOutput_ = true;
    QTextCursor edit(outputEdit_->document());
    edit.beginEditBlock();
    edit.setPosition(startPos);
    edit.setPosition(endPos, QTextCursor::KeepAnchor);
    edit.insertText(replacementText);
    edit.endEditBlock();
    outputEdit_->setTextCursor(edit);
    updatingOutput_ = false;
    choicesModified_ = true;
    syncConflictsAfterEdit();
    notifyDirty();
    if (activeConflictIndices_.isEmpty()) {
        outputEdit_->setExtraSelections(QList<QTextEdit::ExtraSelection>());
        clearSourceConflictHighlights();
        statusLabel_->setText(text("所有冲突均已处理（Ctrl+Z 可撤销）；可检查结果并保存。"));
    } else {
        selectConflict(currentConflict_);
        statusLabel_->setText(text("已采用当前选择，剩余 %1 个冲突（Ctrl+Z 可撤销）。")
                                  .arg(activeConflictIndices_.size()));
    }
}

void TextMergeDialog::syncConflictsAfterEdit()
{
    QTextDocument* doc = outputEdit_->document();
    QVector<QPair<int, int> > ownedRanges;
    activeConflictIndices_.clear();

    for (int i = 0; i < trackedConflicts_.size(); ++i) {
        TrackedConflict& tc = trackedConflicts_[i];
        const int s = tc.startCursor.position();
        const int e = tc.endCursor.position();
        if (tc.active && s < e && rangeContainsConflictMarkers(doc, s, e)) {
            ownedRanges.append(qMakePair(s, e));
            activeConflictIndices_.append(i);
        } else {
            tc.active = false;
        }
    }

    // Re-attach any conflict block restored via Ctrl+Z undo.
    const QVector<QPair<int, int> > docMarkers = scanConflictMarkerRanges(doc);
    if (docMarkers.size() > ownedRanges.size()) {
        for (const auto& range : docMarkers) {
            bool alreadyOwned = false;
            for (const auto& owned : ownedRanges) {
                if (qAbs(owned.first - range.first) <= 1 && qAbs(owned.second - range.second) <= 1) {
                    alreadyOwned = true;
                    break;
                }
            }
            if (alreadyOwned) continue;
            QTextCursor c(doc);
            c.setPosition(range.first);
            c.setPosition(range.second, QTextCursor::KeepAnchor);
            const QString blockText = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
            int matched = -1;
            for (int i = 0; i < trackedConflicts_.size(); ++i) {
                if (trackedConflicts_.at(i).active) continue;
                const QString leftNeed = normalizeNewlinesToLf(trackedConflicts_.at(i).data.leftText).trimmed();
                const QString rightNeed = normalizeNewlinesToLf(trackedConflicts_.at(i).data.rightText).trimmed();
                if ((leftNeed.isEmpty() || blockText.contains(leftNeed))
                    && (rightNeed.isEmpty() || blockText.contains(rightNeed))) {
                    matched = i;
                    break;
                }
            }
            if (matched < 0) {
                for (int i = 0; i < trackedConflicts_.size(); ++i) {
                    if (!trackedConflicts_.at(i).active) {
                        matched = i;
                        break;
                    }
                }
            }
            if (matched >= 0) {
                TrackedConflict& tc = trackedConflicts_[matched];
                tc.startCursor = QTextCursor(doc);
                tc.startCursor.setKeepPositionOnInsert(false);
                tc.startCursor.setPosition(range.first);
                tc.endCursor = QTextCursor(doc);
                tc.endCursor.setKeepPositionOnInsert(true);
                tc.endCursor.setPosition(range.second);
                tc.active = true;
                ownedRanges.append(range);
            }
        }
        activeConflictIndices_.clear();
        for (int i = 0; i < trackedConflicts_.size(); ++i) {
            if (trackedConflicts_.at(i).active) activeConflictIndices_.append(i);
        }
    }

    conflictNavigationValid_ = !activeConflictIndices_.isEmpty();
    if (activeConflictIndices_.isEmpty()) {
        currentConflict_ = -1;
        outputEdit_->setExtraSelections({});
        clearSourceConflictHighlights();
    } else {
        if (currentConflict_ < 0 || currentConflict_ >= activeConflictIndices_.size()) {
            currentConflict_ = activeConflictIndices_.size() - 1;
        }
        const TrackedConflict& cur = trackedConflicts_.at(activeConflictIndices_.at(currentConflict_));
        QTextEdit::ExtraSelection selection;
        selection.cursor = QTextCursor(doc);
        selection.cursor.setPosition(cur.startCursor.position());
        selection.cursor.setPosition(cur.endCursor.position(), QTextCursor::KeepAnchor);
        const bool darkOutput = outputEdit_->palette().color(QPalette::Base).lightnessF() < 0.5;
        selection.format.setBackground(darkOutput ? QColor(74, 58, 22) : QColor(254, 243, 199));
        selection.format.setForeground(darkOutput ? QColor(248, 250, 252) : QColor(30, 41, 59));
        outputEdit_->setExtraSelections({selection});
    }
    rebuildConflictTable();
    if (currentConflict_ >= 0 && currentConflict_ < conflictTable_->rowCount()) {
        conflictTable_->selectRow(currentConflict_);
    }
    updateConflictControls();
}

void TextMergeDialog::setRunning(bool running)
{
    baseEdit_->setEnabled(!running);
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    baseButton_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    ignoreWhitespaceCheck_->setEnabled(!running);
    ignoreCaseCheck_->setEnabled(!running);
    ignoreCommentsCheck_->setEnabled(!running);
    lookaheadSpin_->setEnabled(!running);
    syncAnchorActions();
    rulesButton_->setEnabled(!running);
    mergeButton_->setEnabled(!running);
    cancelButton_->setEnabled(running);
    mergeAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    baseBrowseAction_->setEnabled(!running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    outputEdit_->setReadOnly(running);
    conflictActionsWidget_->setEnabled(!running);
    conflictTable_->setEnabled(!running);
    saveButton_->setEnabled(!running
        && (!originalMergedText_.isNull() || outputEdit_->document()->isModified()));
    saveAction_->setEnabled(saveButton_->isEnabled());
    emit busyChanged();
}

void TextMergeDialog::loadSourcePreview(const QString& path, QPlainTextEdit* preview)
{
    if (preview == basePreview_ && baseSyntax_) baseSyntax_->setFilePath(path);
    else if (preview == leftPreview_ && leftSyntax_) leftSyntax_->setFilePath(path);
    else if (preview == rightPreview_ && rightSyntax_) rightSyntax_->setFilePath(path);
    preview->clear();
    if (path.trimmed().isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        preview->setPlainText(text("无法读取预览"));
        return;
    }
    const qint64 previewLimit = 1024ll * 1024ll;
    QByteArray bytes = file.read(previewLimit + 1);
    const bool truncated = bytes.size() > previewLimit;
    if (truncated) {
        bytes.truncate(previewLimit);
    }
    QString content = textcodec::decodePreview(bytes, truncated);
    if (truncated) {
        content += text("\n\n—— 预览仅显示前 1 MiB ——");
    }
    preview->setPlainText(content);
}

void TextMergeDialog::updatePathLayout()
{
    if (!pathLayout_ || !basePathField_) return;
    pathLayout_->removeWidget(basePathField_);
    pathLayout_->removeWidget(leftPathField_);
    pathLayout_->removeWidget(rightPathField_);
    if (width() >= 760) {
        pathLayout_->addWidget(basePathField_, 0, 0);
        pathLayout_->addWidget(leftPathField_, 0, 1);
        pathLayout_->addWidget(rightPathField_, 0, 2);
        pathLayout_->setColumnStretch(0, 1);
        pathLayout_->setColumnStretch(1, 1);
        pathLayout_->setColumnStretch(2, 1);
    } else {
        pathLayout_->addWidget(basePathField_, 0, 0, 1, 2);
        pathLayout_->addWidget(leftPathField_, 1, 0);
        pathLayout_->addWidget(rightPathField_, 1, 1);
        pathLayout_->setColumnStretch(0, 1);
        pathLayout_->setColumnStretch(1, 1);
        pathLayout_->setColumnStretch(2, 0);
    }
    pathLayout_->invalidate();
}

bool TextMergeDialog::canPrint() const
{
    return outputEdit_ && !outputEdit_->toPlainText().isEmpty();
}

bool TextMergeDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的三方合并结果。");
        return false;
    }
    QVector<QStringList> rows;
    const QStringList lines = outputEdit_->toPlainText().split(QLatin1Char('\n'));
    const int limit = qMin(lines.size(), 1500);
    for (int i = 0; i < limit; ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = text("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("基准文件"), baseEdit_->text()}, {text("左侧文件"), leftEdit_->text()},
         {text("右侧文件"), rightEdit_->text()}, {text("冲突数"), QString::number(conflicts_.size())}},
        {text("行号"), text("合并输出内容")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_TextMerge_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void TextMergeDialog::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("请先执行三方文本合并。"));
        return;
    }
    QVector<QStringList> rows;
    const QStringList lines = outputEdit_->toPlainText().split(QLatin1Char('\n'));
    for (int i = 0; i < qMin(lines.size(), 1500); ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = text("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("基准文件"), baseEdit_->text()}, {text("左侧文件"), leftEdit_->text()},
         {text("右侧文件"), rightEdit_->text()}},
        {text("行号"), text("合并输出内容")},
        rows);
    printbus::preview(this, job);
}

void TextMergeDialog::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("请先执行三方文本合并。"));
        return;
    }
    QVector<QStringList> rows;
    const QStringList lines = outputEdit_->toPlainText().split(QLatin1Char('\n'));
    for (int i = 0; i < qMin(lines.size(), 1500); ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = text("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("基准文件"), baseEdit_->text()}, {text("左侧文件"), leftEdit_->text()},
         {text("右侧文件"), rightEdit_->text()}},
        {text("行号"), text("合并输出内容")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_TextMerge_Report.pdf");
    printbus::promptExportPdf(this, job);
}
