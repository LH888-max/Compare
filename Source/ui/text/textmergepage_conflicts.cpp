#include "textmergepage.h"
#include "textmergestatecontroller.h"
#include "textmergevisualcontroller.h"
#include "textcodec.h"
#include "textfindbar.h"
#include "textmergewidgets.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "diffoverviewwidget.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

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
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

inline QString text(const char* value) { return QString::fromUtf8(value); }

} // namespace

void TextMergePage::startMerge()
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
    options.anchors = state_->anchors();
    if (hasUnsavedChanges()) {
        int choice = QMessageBox::Cancel;
        TextMergeStateController::confirmUnsavedMerge(
            this, text("合并结果尚未保存"), text("重新合并会替换当前编辑结果。是否先保存？"), &choice);
        if (choice != QMessageBox::Discard && (choice != QMessageBox::Save || !saveResult())) return;
    }
    workflowux::setRetryState(mergeButton_, text("开始合并"), false);
    auto resultBox = std::make_shared<textmerge::TextMergeResult>();
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在读取并合并…"));
    taskHost_->start(
        [basePath, leftPath, rightPath, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = TextMergeStateController::runMergeWorker(
                basePath, leftPath, rightPath, options, canceled, report);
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
    statusLabel_->setText(text("正在取消三方合并..."));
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
    notifyDirty();
    visual_->rebuildSourceDiffTags(*state_);
    visual_->rebuildOutputSectionMetas(*state_);
    rebuildConflictTable();
    updateConflictControls();
    if (!state_->activeConflictIndices().isEmpty()) selectConflict(0);
    progressBar_->setValue(1000);
    saveButton_->setEnabled(true);
    saveAction_->setEnabled(true);
    statusLabel_->setText(clean
        ? text("自动合并完成，没有冲突；可自由编辑、点击左侧来源条切换采纳并保存结果。")
        : text("合并完成，存在 %1 个冲突；可导航采用基准/左/右/先左后右/先右后左，或点击来源条切换（支持 Ctrl+Z 撤销）。")
              .arg(state_->activeConflictIndices().size()));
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
    QPlainTextEdit* source = rightSide ? rightPreview_ : leftPreview_;
    if (!source) return false;
    QTextCursor srcCursor = source->textCursor();
    QString snippet = srcCursor.hasSelection()
        ? srcCursor.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'))
        : srcCursor.block().text();
    if (!srcCursor.hasSelection() && !snippet.isEmpty()) snippet.append(QLatin1Char('\n'));
    if (snippet.isEmpty()) {
        statusLabel_->setText(text("请先在左侧或右侧预览中选中内容或将光标置于目标行。"));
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

void TextMergePage::mergeCanceled() { statusLabel_->setText(text("合并已取消。")); }

void TextMergePage::mergeFailed(const QString& error)
{
    statusLabel_->setText(error);
    workflowux::setRetryState(mergeButton_, text("开始合并"), true);
    QMessageBox::critical(this, text("合并失败"), error);
}

void TextMergePage::jumpToConflict(int row, int)
{
    if (state_->conflictNavigationValid()) selectConflict(row);
}

void TextMergePage::previousConflict()
{
    const int n = state_->activeConflictIndices().size();
    if (!state_->conflictNavigationValid() || n == 0) return;
    selectConflict((state_->currentConflict() + n - 1) % n);
}

void TextMergePage::nextConflict()
{
    const int n = state_->activeConflictIndices().size();
    if (!state_->conflictNavigationValid() || n == 0) return;
    selectConflict((state_->currentConflict() + 1) % n);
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
    previousConflictButton_->setEnabled(enabled && count > 1);
    nextConflictButton_->setEnabled(enabled && count > 1);
    useBaseButton_->setEnabled(enabled && hasBase);
    useLeftButton_->setEnabled(enabled);
    useRightButton_->setEnabled(enabled);
    useBothButton_->setEnabled(enabled);
    useBothRightFirstButton_->setEnabled(enabled);
    adoptLeftSelectionButton_->setEnabled(!busy() && !leftPreview_->document()->isEmpty());
    adoptRightSelectionButton_->setEnabled(!busy() && !rightPreview_->document()->isEmpty());
    conflictActionsWidget_->setVisible(count > 0);
    conflictPositionLabel_->setText(count == 0
        ? text("冲突 0 / 0")
        : text("冲突 %1 / %2").arg(qBound(1, state_->currentConflict() + 1, count)).arg(count));
    conflictPositionLabel_->setToolTip(
        text("待解冲突 %1 / 共 %2").arg(count).arg(qMax(count, state_->conflicts().size())));
    visual_->updateMergeSummaryLabel(*state_);
    visual_->updateMergeOverview(*state_);
}

void TextMergePage::selectConflict(int index)
{
    const auto& active = state_->activeConflictIndices();
    if (!state_->conflictNavigationValid() || index < 0 || index >= active.size()) return;
    state_->setCurrentConflict(index);
    const MergeTrackedConflict& tc = state_->trackedConflicts().at(active.at(index));
    const int maxPos = qMax(0, outputEdit_->document()->characterCount() - 1);
    const int startPos = qBound(0, tc.startPos, maxPos);
    const int endPos = qBound(startPos, tc.endPos, maxPos);
    QTextCursor cursor(outputEdit_->document());
    cursor.setPosition(startPos);
    outputEdit_->setTextCursor(cursor);
    outputEdit_->centerCursor();
    outputEdit_->setActiveCharRange(startPos, endPos);
    visual_->highlightSourceConflict(*state_, tc.data, this);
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
                                  rulesButton_, mergeButton_, conflictActionsWidget_, conflictTable_}) {
        w->setEnabled(!running);
    }
    syncAnchorActions();
    cancelButton_->setEnabled(running);
    mergeAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    baseBrowseAction_->setEnabled(!running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    outputEdit_->setReadOnly(running);
    const bool canSave = !running && (!state_->originalMergedText().isNull() || outputEdit_->document()->isModified());
    saveButton_->setEnabled(canSave);
    saveAction_->setEnabled(canSave);
    emit busyChanged();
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
        preview->setPlainText(text("无法读取预览"));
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
    preview->setPlainText(text("正在后台加载预览…"));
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
