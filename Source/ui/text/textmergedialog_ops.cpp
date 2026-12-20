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

void TextMergeDialog::useBothRightFirstConflict()
{
    applyConflictChoice(UseBothRightFirst);
}

void TextMergeDialog::rebuildConflictTable()
{
    conflictTable_->setRowCount(activeConflictIndices_.size());
    QTextDocument* doc = outputEdit_->document();
    const int maxPos = qMax(0, doc->characterCount() - 1);
    for (int row = 0; row < activeConflictIndices_.size(); ++row) {
        const TrackedConflict& tc = trackedConflicts_.at(activeConflictIndices_.at(row));
        const int s = qBound(0, tc.startPos, maxPos);
        const int e = qBound(s, tc.endPos, maxPos);
        const int startLine = doc->findBlock(s).blockNumber() + 1;
        const int endPos = qMax(s, e - 1);
        const int endLine = doc->findBlock(endPos).blockNumber() + 1;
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
    useBothRightFirstButton_->setEnabled(enabled);
    adoptLeftSelectionButton_->setEnabled(!busy() && !leftPreview_->toPlainText().isEmpty());
    adoptRightSelectionButton_->setEnabled(!busy() && !rightPreview_->toPlainText().isEmpty());
    conflictActionsWidget_->setVisible(count > 0);
    const int totalConflicts = conflicts_.size();
    conflictPositionLabel_->setText(count == 0
        ? text("冲突 0 / 0")
        : text("冲突 %1 / %2")
              .arg(qBound(1, currentConflict_ + 1, count))
              .arg(count));
    conflictPositionLabel_->setToolTip(
        text("待解冲突 %1 / 共 %2").arg(count).arg(qMax(count, totalConflicts)));
    updateMergeSummaryLabel();
    updateMergeOverview();
}

void TextMergeDialog::highlightSourceConflict(const textmerge::TextMergeConflict& conflict)
{
    hasSourceConflictHighlight_ = true;
    highlightedConflict_ = conflict;
    updateAnchorMarks();

    const bool prevSync = syncingSourceScroll_;
    syncingSourceScroll_ = true;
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
    syncingSourceScroll_ = prevSync;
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
    const int maxPos = qMax(0, outputEdit_->document()->characterCount() - 1);
    const int startPos = qBound(0, tc.startPos, maxPos);
    const int endPos = qBound(startPos, tc.endPos, maxPos);
    QTextCursor cursor(outputEdit_->document());
    cursor.setPosition(startPos);
    outputEdit_->setTextCursor(cursor);
    outputEdit_->centerCursor();
    outputEdit_->setActiveCharRange(startPos, endPos);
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
    for (int s = 0; s < trackedSections_.size(); ++s) {
        if (trackedSections_.at(s).data.conflictIndex == idx) {
            TrackedConflict& tc = trackedConflicts_[idx];
            if (tc.startPos >= tc.endPos
                || !rangeContainsConflictMarkers(outputEdit_->document(), tc.startPos, tc.endPos)) {
                syncConflictsAfterEdit();
                syncSectionsAfterEdit();
                return;
            }
            trackedSections_[s].startPos = tc.startPos;
            trackedSections_[s].endPos = tc.endPos;
            applySectionChoice(s, choice);
            return;
        }
    }

    TrackedConflict& tc = trackedConflicts_[idx];
    const int startPos = tc.startPos;
    const int endPos = tc.endPos;
    if (startPos >= endPos
        || !rangeContainsConflictMarkers(outputEdit_->document(), startPos, endPos)) {
        syncConflictsAfterEdit();
        syncSectionsAfterEdit();
        return;
    }

    const QByteArray replacement = buildChoiceReplacement(
        tc.data.baseText, tc.data.leftText, tc.data.rightText, choice);
    const QString replacementText = normalizeNewlinesToLf(replacement);

    QTextCursor edit(outputEdit_->document());
    edit.beginEditBlock();
    edit.setPosition(startPos);
    edit.setPosition(endPos, QTextCursor::KeepAnchor);
    edit.insertText(replacementText);
    edit.endEditBlock();
    outputEdit_->setTextCursor(edit);
    choicesModified_ = true;
    syncConflictsAfterEdit();
    syncSectionsAfterEdit();
    notifyDirty();
    if (activeConflictIndices_.isEmpty()) {
        outputEdit_->clearActiveHighlight();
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
    const int maxPos = qMax(0, doc->characterCount() - 1);
    QVector<QPair<int, int> > ownedRanges;
    activeConflictIndices_.clear();

    for (int i = 0; i < trackedConflicts_.size(); ++i) {
        TrackedConflict& tc = trackedConflicts_[i];
        const int s = qBound(0, tc.startPos, maxPos);
        const int e = qBound(s, tc.endPos, maxPos);
        if (tc.active && s < e && rangeContainsConflictMarkers(doc, s, e)) {
            tc.startPos = s;
            tc.endPos = e;
            ownedRanges.append(qMakePair(s, e));
            activeConflictIndices_.append(i);
        } else {
            tc.active = false;
        }
    }

    // Re-attach conflict blocks restored via Ctrl+Z undo using exact body + nearest-offset matching.
    const QVector<QPair<int, int> > docMarkers = scanConflictMarkerRanges(doc);
    if (docMarkers.size() > ownedRanges.size()) {
        const auto normForCompare = [](const QByteArray& raw) -> QString {
            QString s = normalizeNewlinesToLf(raw);
            if (!s.isEmpty() && !s.endsWith(QLatin1Char('\n'))) s.append(QLatin1Char('\n'));
            return s;
        };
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
            QString parsedLeft, parsedBase, parsedRight;
            bool hasBaseMarker = false;
            if (!parseConflictMarkerBlock(blockText, &parsedLeft, &parsedBase, &parsedRight, &hasBaseMarker)) {
                continue;
            }
            int bestMatch = -1;
            int bestDist = (std::numeric_limits<int>::max)();
            for (int i = 0; i < trackedConflicts_.size(); ++i) {
                if (trackedConflicts_.at(i).active) continue;
                const auto& data = trackedConflicts_.at(i).data;
                if (parsedLeft != normForCompare(data.leftText)
                    || parsedRight != normForCompare(data.rightText)) {
                    continue;
                }
                if (hasBaseMarker && parsedBase != normForCompare(data.baseText)) {
                    continue;
                }
                const int dist = qAbs(trackedConflicts_.at(i).startPos - range.first);
                if (dist < bestDist) {
                    bestDist = dist;
                    bestMatch = i;
                }
            }
            if (bestMatch >= 0) {
                TrackedConflict& tc = trackedConflicts_[bestMatch];
                tc.startPos = range.first;
                tc.endPos = range.second;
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
        outputEdit_->clearActiveHighlight();
        clearSourceConflictHighlights();
    } else {
        if (currentConflict_ < 0 || currentConflict_ >= activeConflictIndices_.size()) {
            currentConflict_ = activeConflictIndices_.size() - 1;
        }
        const TrackedConflict& cur = trackedConflicts_.at(activeConflictIndices_.at(currentConflict_));
        outputEdit_->setActiveCharRange(cur.startPos, cur.endPos);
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

void TextMergeDialog::loadSourcePreview(const QString& path, MergeCodeEdit* preview)
{
    int slot = -1;
    TextSyntaxHighlighter* syntax = nullptr;
    if (preview == basePreview_) { slot = 0; syntax = baseSyntax_; }
    else if (preview == leftPreview_) { slot = 1; syntax = leftSyntax_; }
    else if (preview == rightPreview_) { slot = 2; syntax = rightSyntax_; }

    if (slot >= 0 && previewHosts_[slot] && previewHosts_[slot]->isRunning()) {
        previewHosts_[slot]->cancelAndWait();
    }
    preview->clear();
    preview->setLineDiffTags({});
    preview->clearActiveHighlight();
    preview->clearSearchHighlight();
    if (path.trimmed().isEmpty()) {
        if (syntax) syntax->setFilePath(QString());
        return;
    }
    QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        if (syntax) syntax->setFilePath(QString());
        preview->setPlainText(text("无法读取预览"));
        return;
    }

    constexpr qint64 kMaxSourcePreviewBytes = static_cast<qint64>(textmerge::kDefaultMaxInputBytes);
    constexpr qint64 kSyntaxHighlightLimitBytes = 2ll * 1024ll * 1024ll;
    constexpr qint64 kAsyncPreviewThresholdBytes = 4ll * 1024ll * 1024ll;
    const qint64 fileSize = info.size();
    if (syntax) {
        syntax->setFilePath(fileSize <= kSyntaxHighlightLimitBytes ? path : QString());
    }

    const auto decodePayload = [kMaxSourcePreviewBytes](const QString& filePath, bool* ok) -> QString {
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly)) {
            if (ok) *ok = false;
            return text("无法读取预览");
        }
        QByteArray bytes = file.read(kMaxSourcePreviewBytes + 1);
        const bool truncated = bytes.size() > kMaxSourcePreviewBytes;
        if (truncated) bytes.truncate(kMaxSourcePreviewBytes);
        QString content;
        textcodec::Encoding enc = textcodec::Encoding::Utf8;
        bool hasBom = false;
        if (!truncated && textcodec::decodeBytes(bytes, &content, &enc, &hasBom)) {
            // Full multi-encoding decode without 1 MiB truncation.
        } else {
            content = textcodec::decodePreview(bytes, truncated);
        }
        if (truncated) {
            content += text("\n\n—— 文件超过 64 MiB，仅预览前 64 MiB ——");
        }
        if (ok) *ok = true;
        return content;
    };

    if (fileSize <= kAsyncPreviewThresholdBytes || slot < 0 || !previewHosts_[slot]) {
        bool ok = false;
        preview->setPlainText(decodePayload(path, &ok));
        return;
    }

    preview->setPlainText(text("正在后台加载预览…"));
    auto contentBox = std::make_shared<QString>();
    previewHosts_[slot]->start(
        [path, decodePayload, contentBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            if (canceled.load(std::memory_order_acquire)) {
                out.canceled = true;
                return out;
            }
            bool ok = false;
            *contentBox = decodePayload(path, &ok);
            out.ok = ok;
            out.canceled = canceled.load(std::memory_order_acquire);
            return out;
        },
        [this, preview, path, contentBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled) return;
            const QString currentPath = (preview == basePreview_) ? baseEdit_->text().trimmed()
                : ((preview == leftPreview_) ? leftEdit_->text().trimmed() : rightEdit_->text().trimmed());
            if (currentPath != path.trimmed()) return;
            preview->setPlainText(*contentBox);
            rebuildSourceDiffTags();
            updateAnchorMarks();
        });
}

void TextMergeDialog::updatePathLayout()
{
    if (!pathLayout_ || !basePathField_ || !leftPathField_ || !rightPathField_) return;
    if (!pathFieldsPlaced_) {
        pathLayout_->addWidget(leftPathField_, 0, 0);
        pathLayout_->addWidget(basePathField_, 0, 1);
        pathLayout_->addWidget(rightPathField_, 0, 2);
        pathFieldsPlaced_ = true;
    }
    int s0 = 1, s1 = 1, s2 = 1;
    if (sourceSplitter_ && sourceSplitter_->sizes().size() == 3) {
        const QList<int> sizes = sourceSplitter_->sizes();
        if (sizes.at(0) > 0 && sizes.at(1) > 0 && sizes.at(2) > 0) {
            s0 = sizes.at(0);
            s1 = sizes.at(1);
            s2 = sizes.at(2);
        }
    }
    pathLayout_->setColumnStretch(0, s0);
    pathLayout_->setColumnStretch(1, s1);
    pathLayout_->setColumnStretch(2, s2);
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
