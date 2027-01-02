#include "textmergepage.h"
#include "structuredmergepanel.h"
#include "textcomparer.h"
#include "textrulepresets.h"
#include "textmergestatecontroller.h"
#include "textmergevisualcontroller.h"
#include "textcodec.h"
#include "textdetailbar.h"
#include "textfindbar.h"
#include "textmergewidgets.h"

#include "apptheme_tokens.h"
#include "asynctaskhost.h"
#include "diffoverviewwidget.h"
#include "responsivecommandbar.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QPointer>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableView>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>


void TextMergePage::startMerge()
{
    autoMergeScheduled_ = false;
    if (busy()) return;
    const QString basePath = baseEdit_->text().trimmed();
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        statusLabel_->setText(i18n::tr("请至少选择左侧和右侧文本文件（基准留空将按两方合并）。"));
        return;
    }
    textmerge::TextMergeOptions options;
    options.ignoreWhitespace = ignoreWhitespaceCheck_->isChecked();
    options.ignoreCase = ignoreCaseCheck_->isChecked();
    options.ignoreComments = ignoreCommentsCheck_->isChecked();
    if (ignoreRegexEdit_) options.ignorePatterns = textcompare::splitIgnorePatternString(ignoreRegexEdit_->text());
    if (replacementRulesEdit_) options.replacementRules = textcompare::splitIgnorePatternString(replacementRulesEdit_->text());
    options.anchors = state_->anchors();
    if (hasUnsavedChanges()) {
        int choice = QMessageBox::Cancel;
        TextMergeStateController::confirmUnsavedMerge(
            this, i18n::tr("合并结果尚未保存"), i18n::tr("重新合并会替换当前编辑结果。是否先保存？"), &choice);
        if (choice != QMessageBox::Discard && (choice != QMessageBox::Save || !saveResult())) return;
    }
    workflowux::setRetryState(mergeButton_, i18n::tr("开始合并"), false);
    auto resultBox = std::make_shared<textmerge::TextMergeResult>();
    progressBar_->setValue(0);
    statusLabel_->setText(i18n::tr("正在读取并合并…"));
    taskHost_->start(
        [basePath, leftPath, rightPath, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = TextMergeStateController::runMergeWorker(
                basePath, leftPath, rightPath, options, canceled, report);
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? i18n::tr("无法完成三方文本合并。") : resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            setRunning(false);
            if (out.canceled || resultBox->canceled) mergeCanceled();
            else if (!out.ok || !resultBox->ok) mergeFailed(out.error);
            else {
                state_->setMergeMetadata(resultBox->detectedEncoding, resultBox->detectedBom,
                                         resultBox->detectedLineEnding, resultBox->sections,
                                         resultBox->summary);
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

void TextMergePage::cancelMerge()
{
    if (!busy()) return;
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(i18n::tr("正在取消三方合并..."));
}

void TextMergePage::mergeCompleted(bool clean,
                                     const QByteArray& mergedText,
                                     const QVector<textmerge::TextMergeConflict>& conflicts)
{
    if (outputEditSyncTimer_) outputEditSyncTimer_->stop();
    state_->setUpdatingOutput(true);
    outputEdit_->clearActiveHighlight();
    outputEdit_->clearSearchHighlight();
    visual_->clearSourceConflictHighlights(*state_, this);
    visual_->clearProvenanceHighlights(this);
    const QString langPath = !baseEdit_->text().trimmed().isEmpty()
        ? baseEdit_->text().trimmed()
        : (!leftEdit_->text().trimmed().isEmpty() ? leftEdit_->text().trimmed() : rightEdit_->text().trimmed());
    visual_->setOutputSyntaxPath(langPath, mergedText.size());
    outputEdit_->setPlainText(QString::fromUtf8(mergedText));
    outputEdit_->document()->clearUndoRedoStacks();
    state_->applyMergeCompleted(mergedText, conflicts, outputEdit_->document());
    visual_->resetFindAnchor();
    state_->setUpdatingOutput(false);
    outputEdit_->document()->setModified(false);
    boundOutputUnsaved_ = !state_->outputPath().isEmpty();
    notifyDirty();
    visual_->rebuildSourceDiffTags(*state_);
    visual_->rebuildOutputSectionMetas(*state_);
    currentDiffIndex_ = -1;
    rebuildConflictTable();
    updateConflictControls();
    if (!state_->activeConflictIndices().isEmpty()) selectConflict(0);
    progressBar_->setValue(1000);
    saveButton_->setEnabled(!isSlotReadOnly(2));
    saveAction_->setEnabled(!isSlotReadOnly(2));
    updateStructuredTreeAvailability();
    const bool structuredCandidate = structuredTreeButton_ && structuredTreeButton_->isEnabled();
    if (isStructuredTreeMode()) {
        setStructuredTreeMode(true);
        return;
    }
    statusLabel_->setText(clean
        ? i18n::tr("自动合并完成，没有冲突；可自由编辑、点击左侧来源条切换采纳并保存结果。")
        : (structuredCandidate
            ? i18n::tr("合并完成，存在 %1 个冲突；支持节点级合并——可点击“结构化树”按语义自动消解键序/数组冲突。")
                  .arg(state_->activeConflictIndices().size())
            : i18n::tr("合并完成，存在 %1 个冲突；可导航采用基准/左/右/先左后右/先右后左，或点击来源条切换（支持 Ctrl+Z 撤销）。")
                  .arg(state_->activeConflictIndices().size())));
}

void TextMergePage::startTwoWayMerge(const QString& leftPath, const QString& rightPath)
{
    setInputPath(0, QString());
    setInputPath(1, leftPath);
    setInputPath(2, rightPath);
    startMerge();
}

bool TextMergePage::adoptSelectionFrom(bool rightSide)
{
    if (busy()) return false;
    if (isSlotReadOnly(2)) {
        statusLabel_->setText(i18n::tr("合并结果区已设为只读锁定，无法写入。请先解除输出只读锁。"));
        return false;
    }
    QPlainTextEdit* source = rightSide ? rightPreview_ : leftPreview_;
    if (!source) return false;
    QTextCursor srcCursor = source->textCursor();
    QString snippet = srcCursor.hasSelection()
        ? srcCursor.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'))
        : srcCursor.block().text();
    if (!srcCursor.hasSelection() && !snippet.isEmpty()) snippet.append(QLatin1Char('\n'));
    if (snippet.isEmpty()) {
        statusLabel_->setText(i18n::tr("请先在左侧或右侧预览中选中内容或将光标置于目标行。"));
        return false;
    }
    const MergeApplyResult res = state_->adoptSnippet(outputEdit_->document(), outputEdit_->textCursor(), snippet, rightSide);
    if (!res.applied) return false;
    outputEdit_->setTextCursor(res.updatedCursor);
    if (res.wasActiveConflict) {
        syncUiAfterOutputEdit();
        notifyDirty();
    } else {
        outputEdit_->setFocus();
    }
    statusLabel_->setText(res.statusMessage);
    return true;
}

void TextMergePage::mergeCanceled() { statusLabel_->setText(i18n::tr("合并已取消。")); }

void TextMergePage::mergeFailed(const QString& error)
{
    statusLabel_->setText(error);
    workflowux::setRetryState(mergeButton_, i18n::tr("开始合并"), true);
    QMessageBox::critical(this, i18n::tr("合并失败"), error);
}

void TextMergePage::jumpToConflict(int row, int)
{
    if (state_->conflictNavigationValid()) selectConflict(row);
}

void TextMergePage::previousConflict()
{
    if (isStructuredTreeMode() && structuredMergePanel_) {
        structuredMergePanel_->stepConflict(-1);
        return;
    }
    const int n = state_->activeConflictIndices().size();
    if (!state_->conflictNavigationValid() || n == 0) return;
    selectConflict((state_->currentConflict() + n - 1) % n);
}

void TextMergePage::nextConflict()
{
    if (isStructuredTreeMode() && structuredMergePanel_) {
        structuredMergePanel_->stepConflict(1);
        return;
    }
    const int n = state_->activeConflictIndices().size();
    if (!state_->conflictNavigationValid() || n == 0) return;
    selectConflict((state_->currentConflict() + 1) % n);
}

QVector<int> TextMergePage::differenceSectionIndices() const
{
    QVector<int> indices;
    const auto& tracked = state_->trackedSections();
    indices.reserve(tracked.size());
    for (int i = 0; i < tracked.size(); ++i) {
        if (tracked.at(i).data.source != textmerge::SectionSource::Common) {
            indices.append(i);
        }
    }
    return indices;
}

void TextMergePage::previousDifference()
{
    if (isStructuredTreeMode() && structuredMergePanel_) {
        structuredMergePanel_->stepConflict(-1);
        return;
    }
    const QVector<int> diffs = differenceSectionIndices();
    if (diffs.isEmpty()) return;
    const int n = diffs.size();
    const int nextIdx = (currentDiffIndex_ < 0 || currentDiffIndex_ >= n)
        ? (n - 1)
        : ((currentDiffIndex_ + n - 1) % n);
    selectDifference(nextIdx);
}

void TextMergePage::nextDifference()
{
    if (isStructuredTreeMode() && structuredMergePanel_) {
        structuredMergePanel_->stepConflict(1);
        return;
    }
    const QVector<int> diffs = differenceSectionIndices();
    if (diffs.isEmpty()) return;
    const int n = diffs.size();
    const int nextIdx = (currentDiffIndex_ < 0 || currentDiffIndex_ >= n)
        ? 0
        : ((currentDiffIndex_ + 1) % n);
    selectDifference(nextIdx);
}

void TextMergePage::selectDifference(int diffOrderIndex)
{
    const QVector<int> diffs = differenceSectionIndices();
    if (diffOrderIndex < 0 || diffOrderIndex >= diffs.size()) return;
    currentDiffIndex_ = diffOrderIndex;
    const MergeTrackedSection& ts = state_->trackedSections().at(diffs.at(diffOrderIndex));
    if (ts.data.conflictIndex >= 0) {
        const auto& active = state_->activeConflictIndices();
        const int activePos = active.indexOf(ts.data.conflictIndex);
        if (activePos >= 0) {
            selectConflict(activePos);
            return;
        }
    }
    const int maxPos = qMax(0, outputEdit_->document()->characterCount() - 1);
    const int startPos = qBound(0, ts.startPos, maxPos);
    const int endPos = qBound(startPos, ts.endPos, maxPos);
    QTextCursor cursor(outputEdit_->document());
    cursor.setPosition(startPos);
    outputEdit_->setTextCursor(cursor);
    outputEdit_->centerCursor();
    outputEdit_->setActiveCharRange(startPos, endPos);
    visual_->scrollSourcesToSection(ts.data);
    visual_->refreshDiffGutters(diffs.at(diffOrderIndex));
    if (mergeOverview_) mergeOverview_->setSelectedIndex(diffOrderIndex);
    updateConflictControls();
    QString kindLabel = i18n::tr("差异");
    switch (ts.data.source) {
    case textmerge::SectionSource::Left: kindLabel = i18n::tr("左侧自动采纳"); break;
    case textmerge::SectionSource::Right: kindLabel = i18n::tr("右侧自动采纳"); break;
    case textmerge::SectionSource::BothSame: kindLabel = i18n::tr("两侧一致修改"); break;
    case textmerge::SectionSource::AutoMerged: kindLabel = i18n::tr("自动行内合并"); break;
    case textmerge::SectionSource::Conflict: kindLabel = i18n::tr("已解决冲突区"); break;
    default: break;
    }
    const int lineNum = outputEdit_->document()->findBlock(startPos).blockNumber() + 1;
    statusLabel_->setText(i18n::tr("差异 %1 / %2：%3（输出第 %4 行）")
                              .arg(diffOrderIndex + 1).arg(diffs.size()).arg(kindLabel).arg(lineNum));
    updateMergeDetailBar();
    outputEdit_->setFocus();
}

bool TextMergePage::isStructuredTreeMode() const
{
    return mergeViewStack_ && mergeViewStack_->currentIndex() == 1;
}

void TextMergePage::updateStructuredTreeAvailability()
{
    if (!structuredTreeButton_ || !structuredTreeAction_) return;
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    const QString basePath = baseEdit_->text().trimmed();
    textcompare::StructuredFormat fmt = textcompare::detectStructuredFormat(leftPath);
    if (fmt == textcompare::StructuredFormat::None) fmt = textcompare::detectStructuredFormat(rightPath);
    if (fmt == textcompare::StructuredFormat::None) fmt = textcompare::detectStructuredFormat(basePath);
    const bool hasInputs = !leftPath.isEmpty() && !rightPath.isEmpty();
    const bool supported = !busy() && hasInputs && (fmt != textcompare::StructuredFormat::None);
    structuredTreeButton_->setEnabled(supported || isStructuredTreeMode());
    structuredTreeAction_->setEnabled(supported || isStructuredTreeMode());
}

bool TextMergePage::setStructuredTreeMode(bool enabled)
{
    if (!mergeViewStack_ || !structuredMergePanel_) return false;
    auto syncToggles = [this](bool checked) {
        if (structuredTreeButton_ && structuredTreeButton_->isChecked() != checked) {
            QSignalBlocker b(structuredTreeButton_);
            structuredTreeButton_->setChecked(checked);
        }
        if (structuredTreeAction_ && structuredTreeAction_->isChecked() != checked) {
            QSignalBlocker b(structuredTreeAction_);
            structuredTreeAction_->setChecked(checked);
        }
    };

    if (!enabled) {
        mergeViewStack_->setCurrentIndex(0);
        syncToggles(false);
        updateConflictControls();
        updateStructuredTreeAvailability();
        return true;
    }

    const QString basePath = baseEdit_->text().trimmed();
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        syncToggles(false);
        statusLabel_->setText(i18n::tr("请先选择左侧和右侧结构化配置文件后再进入结构化树合并视图。"));
        return false;
    }

    if (outputEdit_ && outputEdit_->document()->isModified() && !isStructuredTreeMode()) {
        const auto ans = QMessageBox::question(
            this,
            i18n::tr("切换至结构化树合并"),
            i18n::tr("当前纯文本合并输出有未保存的手工修改。进入结构化树合并将按源文件重新生成语义树并覆盖纯文本输出，是否继续？"),
            QMessageBox::Yes | QMessageBox::Cancel,
            QMessageBox::Cancel);
        if (ans != QMessageBox::Yes) {
            syncToggles(false);
            return false;
        }
    }

    const bool ok = structuredMergePanel_->loadFiles(basePath, leftPath, rightPath, textcompare::StructuredFormat::Auto);
    mergeViewStack_->setCurrentIndex(1);
    syncToggles(true);
    conflictActionsWidget_->hide();
    if (conflictTablePanel_) conflictTablePanel_->hide();
    saveButton_->setEnabled(!isSlotReadOnly(2) && (ok || saveButton_->isEnabled()));
    saveAction_->setEnabled(!isSlotReadOnly(2) && (ok || saveAction_->isEnabled()));
    if (ok) {
        const auto& res = structuredMergePanel_->mergeResult();
        state_->setMergeMetadata(res.detectedEncoding, res.detectedBom, res.detectedLineEnding, {}, {});
        state_->applyMergeCompleted(res.mergedText.toUtf8(), {}, outputEdit_->document());
        visual_->rebuildOutputSectionMetas(*state_);
        rebuildConflictTable();
        const int autoCnt = res.autoLeftCount + res.autoRightCount + res.autoBothSameCount;
        statusLabel_->setText(res.conflictCount == 0
            ? i18n::tr("树级三方结构化语义合并完成：自动合并 %1 处，0 处冲突；可直接保存。")
                  .arg(autoCnt)
            : i18n::tr("树级三方结构化语义合并：自动合并 %1 处，剩余 %2 处真实语义冲突（可逐节点采纳并保存）。")
                  .arg(autoCnt).arg(res.conflictCount));
    }
    updateStructuredTreeAvailability();
    return ok;
}

void TextMergePage::syncStructuredTreeMergedText(const QString& mergedText, int remainingConflicts)
{
    Q_UNUSED(remainingConflicts);
    if (!outputEdit_) return;
    if (isSlotReadOnly(2)) {
        statusLabel_->setText(i18n::tr("合并结果区已设为只读锁定，无法写入。请先解除输出只读锁。"));
        return;
    }
    if (outputEditSyncTimer_) outputEditSyncTimer_->stop();
    state_->setUpdatingOutput(true);
    outputEdit_->setPlainText(mergedText);
    state_->applyMergeCompleted(mergedText.toUtf8(), {}, outputEdit_->document());
    outputEdit_->document()->setModified(true);
    state_->setUpdatingOutput(false);
    visual_->rebuildOutputSectionMetas(*state_);
    rebuildConflictTable();
    saveButton_->setEnabled(!isSlotReadOnly(2));
    saveAction_->setEnabled(!isSlotReadOnly(2));
    notifyDirty();
}

void TextMergePage::useBaseConflict() { applyConflictChoice(MergeConflictChoice::UseBase); }
void TextMergePage::useLeftConflict() { applyConflictChoice(MergeConflictChoice::UseLeft); }
void TextMergePage::useRightConflict() { applyConflictChoice(MergeConflictChoice::UseRight); }
void TextMergePage::useBothConflict() { applyConflictChoice(MergeConflictChoice::UseBoth); }
void TextMergePage::useBothRightFirstConflict() { applyConflictChoice(MergeConflictChoice::UseBothRightFirst); }

void TextMergePage::rebuildConflictTable()
{
    visual_->rebuildConflictTable(conflictTable_, conflictModel_, *state_);
}

void TextMergePage::updateConflictControls()
{
    const int count = state_->activeConflictIndices().size();
    const bool enabled = state_->conflictNavigationValid() && count > 0;
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    const int diffCount = differenceSectionIndices().size();
    if (currentDiffIndex_ >= diffCount) currentDiffIndex_ = diffCount > 0 ? (diffCount - 1) : -1;
    if (previousDiffButton_) previousDiffButton_->setEnabled(!busy() && diffCount > 0);
    if (nextDiffButton_) nextDiffButton_->setEnabled(!busy() && diffCount > 0);
    if (diffPositionLabel_) {
        diffPositionLabel_->setText(diffCount == 0
            ? i18n::tr("差异 0 / 0")
            : (currentDiffIndex_ >= 0
                   ? i18n::tr("差异 %1 / %2").arg(currentDiffIndex_ + 1).arg(diffCount)
                   : i18n::tr("差异 %1 处").arg(diffCount)));
    }
    const bool outWritable = !isSlotReadOnly(2);
    previousConflictButton_->setEnabled(enabled && count > 1);
    nextConflictButton_->setEnabled(enabled && count > 1);
    useBaseButton_->setEnabled(enabled && hasBase && outWritable);
    useLeftButton_->setEnabled(enabled && outWritable);
    useRightButton_->setEnabled(enabled && outWritable);
    useBothButton_->setEnabled(enabled && outWritable);
    useBothRightFirstButton_->setEnabled(enabled && outWritable);
    adoptLeftSelectionButton_->setEnabled(!busy() && outWritable && !leftPreview_->document()->isEmpty());
    adoptRightSelectionButton_->setEnabled(!busy() && outWritable && !rightPreview_->document()->isEmpty());
    conflictActionsWidget_->setVisible(count > 0);
    conflictPositionLabel_->setText(count == 0
        ? i18n::tr("冲突 0 / 0")
        : i18n::tr("冲突 %1 / %2").arg(qBound(1, state_->currentConflict() + 1, count)).arg(count));
    conflictPositionLabel_->setToolTip(
        i18n::tr("待解冲突 %1 / 共 %2").arg(count).arg(qMax(count, state_->conflicts().size())));
    visual_->updateMergeSummaryLabel(*state_);
    visual_->updateMergeOverview(*state_);
}

void TextMergePage::selectConflict(int index)
{
    const auto& active = state_->activeConflictIndices();
    if (!state_->conflictNavigationValid() || index < 0 || index >= active.size()) return;
    state_->setCurrentConflict(index);
    const int activeConfIdx = active.at(index);
    const QVector<int> diffs = differenceSectionIndices();
    for (int d = 0; d < diffs.size(); ++d) {
        if (state_->trackedSections().at(diffs.at(d)).data.conflictIndex == activeConfIdx) {
            currentDiffIndex_ = d;
            break;
        }
    }
    const MergeTrackedConflict& tc = state_->trackedConflicts().at(activeConfIdx);
    const int maxPos = qMax(0, outputEdit_->document()->characterCount() - 1);
    const int startPos = qBound(0, tc.startPos, maxPos);
    const int endPos = qBound(startPos, tc.endPos, maxPos);
    QTextCursor cursor(outputEdit_->document());
    cursor.setPosition(startPos);
    outputEdit_->setTextCursor(cursor);
    outputEdit_->centerCursor();
    outputEdit_->setActiveCharRange(startPos, endPos);
    visual_->highlightSourceConflict(*state_, tc.data, this);
    int conflictSecIdx = -1;
    for (int i = 0; i < state_->trackedSections().size(); ++i) {
        if (state_->trackedSections().at(i).data.conflictIndex == activeConfIdx) {
            conflictSecIdx = i;
            break;
        }
    }
    visual_->refreshDiffGutters(conflictSecIdx);
    conflictTable_->selectRow(index);
    updateConflictControls();
    outputEdit_->setFocus();
}

void TextMergePage::syncUiAfterOutputEdit()
{
    if (outputEditSyncTimer_) outputEditSyncTimer_->stop();
    state_->syncConflictsAfterEdit(outputEdit_->document());
    state_->syncSectionsAfterEdit(outputEdit_->document());
    const auto& active = state_->activeConflictIndices();
    if (active.isEmpty()) {
        outputEdit_->clearActiveHighlight();
        visual_->clearSourceConflictHighlights(*state_, this);
    } else if (state_->currentConflict() >= 0 && state_->currentConflict() < active.size()) {
        const auto& cur = state_->trackedConflicts().at(active.at(state_->currentConflict()));
        outputEdit_->setActiveCharRange(cur.startPos, cur.endPos);
    }
    visual_->rebuildOutputSectionMetas(*state_);
    visual_->updateMergeSummaryLabel(*state_);
    rebuildConflictTable();
    if (state_->currentConflict() >= 0 && conflictModel_
        && state_->currentConflict() < conflictModel_->rowCount()) {
        conflictTable_->selectRow(state_->currentConflict());
    }
    updateConflictControls();
}

void TextMergePage::applyConflictChoice(MergeConflictChoice choice)
{
    if (isSlotReadOnly(2)) {
        statusLabel_->setText(i18n::tr("合并结果区已设为只读锁定，无法写入。请先解除输出只读锁。"));
        return;
    }
    const MergeApplyResult res = state_->applyConflictChoice(outputEdit_->document(), !baseEdit_->text().trimmed().isEmpty(), choice);
    if (!res.applied) { syncUiAfterOutputEdit(); return; }
    outputEdit_->setTextCursor(res.updatedCursor); syncUiAfterOutputEdit(); notifyDirty();
    if (res.allResolved) { outputEdit_->clearActiveHighlight(); visual_->clearSourceConflictHighlights(*state_, this); }
    else if (res.needsReselect) selectConflict(state_->currentConflict());
    statusLabel_->setText(res.statusMessage);
}

bool TextMergePage::applySectionChoice(int sectionIndex, MergeConflictChoice choice)
{
    if (busy()) return false;
    if (isSlotReadOnly(2)) {
        statusLabel_->setText(i18n::tr("合并结果区已设为只读锁定，无法写入。请先解除输出只读锁。"));
        return false;
    }
    const MergeApplyResult res = state_->applySectionChoice(outputEdit_->document(), !baseEdit_->text().trimmed().isEmpty(), sectionIndex, choice);
    if (!res.applied) return false;
    outputEdit_->setTextCursor(res.updatedCursor); syncUiAfterOutputEdit(); notifyDirty();
    if (res.allResolved) { outputEdit_->clearActiveHighlight(); visual_->clearSourceConflictHighlights(*state_, this); }
    else if (res.needsReselect) selectConflict(state_->currentConflict());
    statusLabel_->setText(res.statusMessage);
    return true;
}

void TextMergePage::handleOutputGutterClick(int blockNumber, int column)
{
    if (busy() || blockNumber < 0) return;
    const int secIdx = outputEdit_->sectionIndexAtBlock(blockNumber);
    if (secIdx < 0 || secIdx >= state_->trackedSections().size()) return;
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    if (column == 1 && !hasBase) return;
    applySectionChoice(secIdx, state_->resolveGutterClickChoice(secIdx, column, hasBase));
}

void TextMergePage::showOutputGutterMenu(int blockNumber, const QPoint& globalPos)
{
    if (busy() || blockNumber < 0) return;
    const int secIdx = outputEdit_->sectionIndexAtBlock(blockNumber);
    if (secIdx < 0 || secIdx >= state_->trackedSections().size()) return;
    const QString note = state_->trackedSections().at(secIdx).data.resolutionNote;
    visual_->showOutputGutterMenu(this, secIdx, globalPos,
                                  [this](int idx, MergeConflictChoice c) { applySectionChoice(idx, c); }, note);
}

void TextMergePage::setRunning(bool running)
{
    for (QWidget* w : QWidgetList{baseEdit_, leftEdit_, rightEdit_, baseButton_, leftButton_, rightButton_,
                                  ignoreWhitespaceCheck_, ignoreCaseCheck_, ignoreCommentsCheck_,
                                  ignoreRegexEdit_, replacementRulesEdit_,
                                  rulesButton_, mergeButton_, conflictActionsWidget_, conflictTable_}) {
        if (w) w->setEnabled(!running);
    }
    if (previousDiffButton_) previousDiffButton_->setEnabled(!running && !differenceSectionIndices().isEmpty());
    if (nextDiffButton_) nextDiffButton_->setEnabled(!running && !differenceSectionIndices().isEmpty());
    syncAnchorActions();
    workflowux::bindReloadCancelSlot(mergeButton_, cancelButton_, running);
    mergeAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    baseBrowseAction_->setEnabled(!running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    outputEdit_->setReadOnly(running || isSlotReadOnly(2));
    applyReadOnlyLockStates();
    const bool canSave = !running && !isSlotReadOnly(2) && (!state_->originalMergedText().isNull() || outputEdit_->document()->isModified());
    saveButton_->setEnabled(canSave);
    saveAction_->setEnabled(canSave);
    applyReadOnlyLockStates();
    updateStructuredTreeAvailability();
    updateMergeDetailBar();
    emit busyChanged();
}

void TextMergePage::setSlotReadOnly(int slot, bool readOnly)
{
    QToolButton* btn = (slot == 0) ? leftReadOnlyButton_
        : ((slot == 1) ? rightReadOnlyButton_ : outputReadOnlyButton_);
    if (btn && btn->isChecked() != readOnly) {
        btn->setChecked(readOnly);
    } else {
        applyReadOnlyLockStates();
    }
}

bool TextMergePage::isSlotReadOnly(int slot) const
{
    QToolButton* btn = (slot == 0) ? leftReadOnlyButton_
        : ((slot == 1) ? rightReadOnlyButton_ : outputReadOnlyButton_);
    return btn && btn->isChecked();
}

void TextMergePage::applyReadOnlyLockStates()
{
    const bool running = busy();
    const bool leftLocked = isSlotReadOnly(0);
    const bool rightLocked = isSlotReadOnly(1);
    const bool outLocked = isSlotReadOnly(2);
    if (leftEdit_) leftEdit_->setReadOnly(running || leftLocked);
    if (leftButton_) leftButton_->setEnabled(!running && !leftLocked);
    if (leftBrowseAction_) leftBrowseAction_->setEnabled(!running && !leftLocked);
    if (rightEdit_) rightEdit_->setReadOnly(running || rightLocked);
    if (rightButton_) rightButton_->setEnabled(!running && !rightLocked);
    if (rightBrowseAction_) rightBrowseAction_->setEnabled(!running && !rightLocked);
    if (outputEdit_) outputEdit_->setReadOnly(running || outLocked);
    for (QPushButton* btn : {useBaseButton_, useLeftButton_, useRightButton_,
                             useBothButton_, useBothRightFirstButton_,
                             adoptLeftSelectionButton_, adoptRightSelectionButton_}) {
        if (btn && outLocked) btn->setEnabled(false);
    }
    if (outLocked) {
        if (saveButton_) saveButton_->setEnabled(false);
        if (saveAction_) saveAction_->setEnabled(false);
    } else if (!running) {
        const bool canSave = !state_->originalMergedText().isNull() || outputEdit_->document()->isModified();
        if (saveButton_) saveButton_->setEnabled(canSave);
        if (saveAction_) saveAction_->setEnabled(canSave);
        updateConflictControls();
    }
}

void TextMergePage::updateMergeDetailBar()
{
    if (!detailBar_ || !leftPreview_ || !rightPreview_) return;
    if (!detailContainer_ || !detailContainer_->isVisible() || isStructuredTreeMode()) {
        return;
    }
    const int leftDocLines = leftPreview_->document()->blockCount();
    const int rightDocLines = rightPreview_->document()->blockCount();
    if (leftPreview_->document()->isEmpty() && rightPreview_->document()->isEmpty()) {
        detailBar_->clearDetails();
        return;
    }

    int leftBlock = -1;
    int rightBlock = -1;
    const auto& sections = state_->trackedSections();

    const auto mapFromSection = [&](const MergeTrackedSection& sec, int relLine) {
        if (sec.data.leftStartLine > 0 && sec.data.leftLineCount > 0) {
            if (static_cast<quint64>(relLine) < sec.data.leftLineCount) {
                leftBlock = static_cast<int>(sec.data.leftStartLine - 1) + relLine;
            }
        }
        if (sec.data.rightStartLine > 0 && sec.data.rightLineCount > 0) {
            if (static_cast<quint64>(relLine) < sec.data.rightLineCount) {
                rightBlock = static_cast<int>(sec.data.rightStartLine - 1) + relLine;
            }
        }
    };

    if (leftPreview_->hasFocus() && !sections.isEmpty()) {
        const quint64 line1 = static_cast<quint64>(leftPreview_->textCursor().blockNumber() + 1);
        for (const auto& sec : sections) {
            if (sec.data.leftStartLine > 0 && sec.data.leftLineCount > 0
                && line1 >= sec.data.leftStartLine
                && line1 < sec.data.leftStartLine + sec.data.leftLineCount) {
                mapFromSection(sec, static_cast<int>(line1 - sec.data.leftStartLine));
                break;
            }
        }
        if (leftBlock < 0) leftBlock = leftPreview_->textCursor().blockNumber();
    } else if (rightPreview_->hasFocus() && !sections.isEmpty()) {
        const quint64 line1 = static_cast<quint64>(rightPreview_->textCursor().blockNumber() + 1);
        for (const auto& sec : sections) {
            if (sec.data.rightStartLine > 0 && sec.data.rightLineCount > 0
                && line1 >= sec.data.rightStartLine
                && line1 < sec.data.rightStartLine + sec.data.rightLineCount) {
                mapFromSection(sec, static_cast<int>(line1 - sec.data.rightStartLine));
                break;
            }
        }
        if (rightBlock < 0) rightBlock = rightPreview_->textCursor().blockNumber();
    } else if (outputEdit_ && !sections.isEmpty()) {
        const int outBlock = outputEdit_->textCursor().blockNumber();
        const int secIdx = outputEdit_->trackedSectionIndexAtBlock(outBlock);
        if (secIdx >= 0 && secIdx < sections.size()) {
            const auto& sec = sections.at(secIdx);
            const int outSecStart = outputEdit_->document()->findBlock(sec.startPos).blockNumber();
            mapFromSection(sec, qMax(0, outBlock - outSecStart));
        }
    }

    if (leftBlock < 0 && rightBlock < 0) {
        leftBlock = leftPreview_->textCursor().blockNumber();
        rightBlock = rightPreview_->textCursor().blockNumber();
    }

    const bool validL = (leftBlock >= 0 && leftBlock < leftDocLines && !leftPreview_->document()->isEmpty());
    const bool validR = (rightBlock >= 0 && rightBlock < rightDocLines && !rightPreview_->document()->isEmpty());
    const QString textL = validL ? leftPreview_->document()->findBlockByNumber(leftBlock).text() : QString();
    const QString textR = validR ? rightPreview_->document()->findBlockByNumber(rightBlock).text() : QString();
    textcompare::TextCompareOptions opts;
    opts.ignoreWhitespace = ignoreWhitespaceCheck_ && ignoreWhitespaceCheck_->isChecked();
    opts.ignoreCase = ignoreCaseCheck_ && ignoreCaseCheck_->isChecked();
    detailBar_->setLinePair(validL ? static_cast<quint64>(leftBlock + 1) : 0,
                            validR ? static_cast<quint64>(rightBlock + 1) : 0,
                            textL, textR, opts, false, -1);
}

void TextMergePage::loadSourcePreview(const QString& path, MergeCodeEdit* preview)
{
    const int slot = (preview == basePreview_) ? 0 : (preview == leftPreview_ ? 1 : (preview == rightPreview_ ? 2 : -1));
    quint64 gen = 0;
    if (slot >= 0) {
        gen = ++previewGen_[slot];
        pendingPreviewPaths_[slot].clear();
    }
    preview->clear();
    preview->setLineDiffTags({});
    preview->clearActiveHighlight();
    preview->clearSearchHighlight();
    if (path.trimmed().isEmpty()) {
        if (slot >= 0 && previewHosts_[slot] && previewHosts_[slot]->isRunning()) {
            previewHosts_[slot]->requestCancel();
        }
        visual_->setSourceSyntaxPath(slot, QString(), 0);
        return;
    }
    QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        if (slot >= 0 && previewHosts_[slot] && previewHosts_[slot]->isRunning()) {
            previewHosts_[slot]->requestCancel();
        }
        visual_->setSourceSyntaxPath(slot, QString(), 0);
        preview->setPlainText(i18n::tr("无法读取预览"));
        return;
    }
    constexpr qint64 kAsyncPreviewThresholdBytes = 64ll * 1024ll;
    visual_->setSourceSyntaxPath(slot, path, info.size());
    if (info.size() <= kAsyncPreviewThresholdBytes || slot < 0 || !previewHosts_[slot]) {
        if (slot >= 0 && previewHosts_[slot] && previewHosts_[slot]->isRunning()) {
            previewHosts_[slot]->requestCancel();
        }
        bool ok = false;
        preview->setPlainText(TextMergeStateController::decodeSourcePreviewFile(path, &ok));
        return;
    }
    preview->setPlainText(i18n::tr("正在后台加载预览…"));
    if (previewHosts_[slot]->isRunning()) {
        pendingPreviewPaths_[slot] = path;
        previewHosts_[slot]->requestCancel();
        return;
    }
    launchSourcePreviewWorker(slot, gen, path, preview);
}

void TextMergePage::launchSourcePreviewWorker(int slot, quint64 gen, const QString& path, MergeCodeEdit* preview)
{
    if (slot < 0 || slot >= 3 || !previewHosts_[slot] || !preview) return;
    auto contentBox = std::make_shared<QString>();
    QPointer<TextMergePage> self(this);
    QPointer<MergeCodeEdit> previewPtr(preview);
    previewHosts_[slot]->start(
        [path, contentBox](const std::atomic_bool& canceled,
                           const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            if (canceled.load(std::memory_order_acquire)) { out.canceled = true; return out; }
            bool ok = false;
            *contentBox = TextMergeStateController::decodeSourcePreviewFile(path, &ok);
            out.ok = ok;
            out.canceled = canceled.load(std::memory_order_acquire);
            return out;
        },
        [self, slot, gen, previewPtr, path, contentBox](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (!self->pendingPreviewPaths_[slot].isEmpty()) {
                const QString nextPath = self->pendingPreviewPaths_[slot];
                self->pendingPreviewPaths_[slot].clear();
                self->launchSourcePreviewWorker(slot, self->previewGen_[slot], nextPath, previewPtr);
                return;
            }
            if (out.canceled || gen != self->previewGen_[slot] || !previewPtr) return;
            const QString currentPath = (previewPtr == self->basePreview_) ? self->baseEdit_->text().trimmed()
                : (previewPtr == self->leftPreview_ ? self->leftEdit_->text().trimmed() : self->rightEdit_->text().trimmed());
            if (currentPath != path.trimmed()) return;
            previewPtr->setPlainText(*contentBox);
            self->visual_->rebuildSourceDiffTags(*self->state_);
            self->visual_->updateAnchorMarks(*self->state_, self);
        });
}

void TextMergePage::updatePathLayout()
{
    if (!pathLayout_ || !basePathField_ || !leftPathField_ || !rightPathField_) return;
    if (!pathFieldsPlaced_) {
        pathLayout_->addWidget(leftPathField_, 0, 0);
        pathLayout_->addWidget(basePathField_, 0, 1);
        pathLayout_->addWidget(rightPathField_, 0, 2);
        pathFieldsPlaced_ = true;
    }
    textmergewidgets::updatePathGridStretch(pathLayout_, sourceSplitter_);
}

bool TextMergePage::canPrint() const { return visual_->canPrint(); }
void TextMergePage::printPreview() { visual_->printPreview(this); }
void TextMergePage::promptExportPdf() { visual_->promptExportPdf(this); }
bool TextMergePage::exportPdfReport(const QString& path, QString* error) const
{
    return visual_->exportPdfReport(*state_, path, error);
}
