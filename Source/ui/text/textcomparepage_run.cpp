#include "textcomparepage.h"
#include "externalconverterdialog.h"
#include "structuredtreepanel.h"
#include "textaligncontroller.h"
#include "textcomparetaskrunner.h"
#include "textcomparewidgets.h"
#include "texteditcontroller.h"
#include "textfindbar.h"
#include "textlexer.h"
#include "textminimapwidget.h"
#include "textpreviewedit.h"
#include "textstructuredbridge.h"
#include "textvirtualcoordinator.h"
#include "virtualtextpane.h"
#include "textvisualhighlighter.h"
#include "textwraplayout.h"

#include "apptheme_tokens.h"
#include "diffoverviewwidget.h"
#include "emptystateoverlay.h"
#include "responsivecommandbar.h"
#include "sessionrulesdialog.h"
#include "toastwidget.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableView>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <climits>

void TextComparePage::requestCancel()
{
    if (virtualView_) virtualView_->cancelStreamingFind();
    if (alignController_) alignController_->cancelAsyncRecompare();
    taskRunner_->requestCancel();
    if (isComparisonRunning()) { acts_.cancel->setEnabled(false); statusLabel_->setText(i18n::tr("正在取消文本比较...")); }
}

textcompare::TextCompareOptions TextComparePage::currentOptions() const
{
    textcompare::TextCompareOptions o;
    o.ignoreWhitespace = opts_.ignoreWhitespace->isChecked(); o.ignoreLeadWs = opts_.ignoreLeadWs->isChecked();
    o.ignoreInnerWs = opts_.ignoreInnerWs->isChecked(); o.ignoreTrailWs = opts_.ignoreTrailWs->isChecked();
    o.ignoreCase = opts_.ignoreCase->isChecked(); o.compareEol = opts_.compareEol->isChecked();
    o.ignoreComments = opts_.ignoreComments->isChecked();
    o.ignoreStrings = opts_.ignoreStrings->isChecked();
    o.ignoreNumbers = opts_.ignoreNumbers->isChecked();
    o.ignoreIdentifiers = opts_.ignoreIdentifiers->isChecked();
    o.ignorePreprocessor = opts_.ignorePreprocessor->isChecked();
    o.orphansImportant = opts_.orphansImportant->isChecked(); o.hideMinor = minorDifferencesButton_->isChecked();
    for (const QString& p : opts_.ignoreRegex->text().trimmed().split(QLatin1Char(';'), Qt::SkipEmptyParts)) if (!p.trimmed().isEmpty()) o.ignorePatterns.append(p.trimmed());
    for (const QString& p : opts_.replacementRules->text().trimmed().split(QLatin1Char(';'), Qt::SkipEmptyParts)) if (!p.trimmed().isEmpty()) o.replacementRules.append(p.trimmed());
    o.detectMovedBlocks = opts_.detectMoved->isChecked();
    o.structuredFormat = static_cast<textcompare::StructuredFormat>(opts_.structuredFormat->currentData().toInt());
    o.alignMode = static_cast<textcompare::AlignMode>(opts_.alignMode->currentData().toInt());
    o.skewTolerance = comparedOptions_.skewTolerance; o.useCloseness = opts_.closeness->isChecked(); o.neverAlignDiffs = opts_.neverAlign->isChecked();
    o.maxDifferences = comparedOptions_.maxDifferences; o.stopAfterMaxDifferences = comparedOptions_.stopAfterMaxDifferences;
    o.lookaheadLines = comparedOptions_.lookaheadLines; o.maxSegmentBytes = comparedOptions_.maxSegmentBytes;
    const QString lp = inputPath(false).trimmed(), rp = inputPath(true).trimmed();
    o.languageHintPath = textlexer::detectLanguage(lp) != textlexer::Language::Plain ? lp : rp;
    o.leftEncodingOverride = edit_->encodingOverride(false); o.rightEncodingOverride = edit_->encodingOverride(true); o.manualAlignments = edit_->manualAlignments();
    return o;
}

void TextComparePage::applyPreferences()
{
    workflowux::refreshPagePreferences(this); structured_->applyThemePalette(); visual_->scheduleThemeRehighlight();
    if (leftReadOnlyButton_) workflowux::updateReadOnlyLockButton(leftReadOnlyButton_, i18n::tr("左侧文件"), leftReadOnlyButton_->isChecked());
    if (rightReadOnlyButton_) workflowux::updateReadOnlyLockButton(rightReadOnlyButton_, i18n::tr("右侧文件"), rightReadOnlyButton_->isChecked());
    if (previewDocumentsLoaded_) applyDifferenceHighlights(currentDifference_);
    if (virtualView_) { virtualView_->applyFont(apptheme::monoFont()); virtualView_->applyTheme(); }
    if (overview_) overview_->update();
    if (gutter_) gutter_->update();
}
bool TextComparePage::rejectBusyDrop() { if (!isComparisonRunning()) return false; setDropStatus(i18n::tr("文本比较正在运行，暂不能替换输入；请等待当前比较结束。")); return true; }
bool TextComparePage::handleDropPaths(const QStringList& paths, QWidget* target, const QPointF& position, std::optional<bool> forcedSide)
{
    if (rejectBusyDrop() || paths.isEmpty()) return true;
    if (forcedSide.has_value()) { if (QFileInfo(paths.constFirst()).isDir()) return false; setInputPath(*forcedSide, paths.constFirst()); if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare(); return true; }
    dropFiles(paths, target, position); return true;
}
void TextComparePage::dropFiles(const QStringList& paths, QWidget* target, const QPointF& position)
{
    QString err;
    if (!textsessioncodec::validateDropPaths(paths, edit_->inlineEditing() || (virtualView_ && virtualView_->isActive()), hasUnsavedChanges(), &err)) { if (!err.isEmpty()) setDropStatus(err); return; }
    if (edit_->inlineEditing()) leaveInline();
    const bool pair = paths.size() == 2;
    bool right = !inputPath(false).isEmpty() && inputPath(true).isEmpty();
    if (!pair && target && position.x() >= 0 && position.y() >= 0) if (const auto r = workflowux::resolveDropSide(this, target->mapToGlobal(position.toPoint()), {leftEdit_, leftButton_, leftPreview_}, {rightEdit_, rightButton_, rightPreview_})) right = *r;
    for (qsizetype i = 0; i < paths.size(); ++i) { const bool side = pair ? i == 1 : right; setInputPath(side, paths.at(i)); setInputOrigin(side, texttask::TextInputOrigin::FileDrop); }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

void TextComparePage::startCompare()
{
    if (isComparisonRunning()) return;
    leftPreview_->setEmptySide(false); rightPreview_->setEmptySide(false);
    if (edit_->inlineEditing()) {
        const bool hasBoundPaths = !pathText(leftEdit_).trimmed().isEmpty()
            || !pathText(rightEdit_).trimmed().isEmpty();
        if (!edit_->hasInlineChanges() && hasBoundPaths) leaveInline();
        else { runInlineRecompare(false, false, true); return; }
    } else if (hasUnsavedChanges() && !confirmDiscardInlineEdits(i18n::tr("重新比较"))) {
        return;
    }
    const QString lp = pathText(leftEdit_).trimmed(), rp = pathText(rightEdit_).trimmed();
    if (lp.isEmpty() || rp.isEmpty()) { statusLabel_->setText(i18n::tr("请选择左右两个文本文件后再开始比较。")); return; }
    edit_->maybeClearAlignForCompare(); syncAlign(); rememberCurrentPaths();
    const auto opts = currentOptions();
    advancedButton_->setChecked(false);
    const bool sameFiles = (lp == comparedLeftPath_ && rp == comparedRightPath_
                            && (previewDocumentsLoaded_ || (virtualView_ && virtualView_->isActive())));
    setProperty("bfcSameFileRecompare", sameFiles);
    setProperty("bfcSavedScroll", (sameFiles && leftPreview_->verticalScrollBar()) ? leftPreview_->verticalScrollBar()->value() : 0);
    comparedLeftPath_ = lp; comparedRightPath_ = rp; comparedOptions_ = opts;
    refreshEncodingLabels(); differencesFound_ = 0; maxDifferencesReached_ = false;
    model_->setRows({}); differenceBlockA_.clear(); differenceBlockB_.clear();
    visual_->setOverviewUsesPreviewLines(false);
    if (!sameFiles) {
        exitVirtualView();
        overview_->clearDifferences();
        if (leftMinimap_) leftMinimap_->clearDifferences();
        if (rightMinimap_) rightMinimap_->clearDifferences();
        gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    }
    taskRunner_->cancelLargeFileWindow(); visual_->invalidateInlineDiffCache();
    edit_->setInlineRecomparePending(false); comparisonAvailable_ = false; previewDocumentsLoaded_ = false;
    currentDifference_ = -1; differenceListButton_->setChecked(false);
    if (!sameFiles) {
        showDifferencePreview(-1);
    }
    progressBar_->setValue(0); statusIconLabel_->hide(); statusLabel_->setText(i18n::tr("正在流式比较文本..."));
    differencePositionLabel_->setText(i18n::tr("正在比较"));
    comparisonStateLabel_->setText(i18n::tr("扫描中")); editModeLabel_->setText(i18n::tr("只读")); loadTimeLabel_->setText(i18n::tr("用时 0.0 秒"));
    workflowux::setRetryState(startButton_, i18n::tr("重新比较"), false);
    setRunning(true);
    taskRunner_->startCompare(lp, rp, opts, edit_->encodingOverride(false), edit_->encodingOverride(true));
}

void TextComparePage::comparisonFailed(const QString& err) { visual_->updateTaskStopped(statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, false, err, taskRunner_->elapsedSeconds()); differencePositionLabel_->setText(i18n::tr("比较失败")); workflowux::setRetryState(startButton_, i18n::tr("重新比较"), true); }
void TextComparePage::handleTaskState(const QString& tid, const QString& sid, quint64 g, comparetask::TaskState st) { taskRunner_->handleTaskState(tid, sid, g, st); }
void TextComparePage::handleTaskProgress(const QString& tid, const QString& sid, quint64 g, const textcompare::TextProgress& p) { taskRunner_->handleTaskProgress(tid, sid, g, p); }
void TextComparePage::handleTaskResult(const texttask::TextTaskResult& result) { taskRunner_->handleTaskResult(result); }
void TextComparePage::handleComparisonCompleted(bool equal, bool maxDiffReached, quint64 diffFound,
                                                  const QVector<textcompare::TextDifference>& diffs, const QString& notice)
{
    differencesFound_ = diffFound; maxDifferencesReached_ = maxDiffReached; comparisonAvailable_ = true;
    model_->setRows(diffs);
    const qint64 ls = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size()), rs = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
    const bool canAutoLiveCandidate = !maxDiffReached
        && static_cast<quint64>(ls) + static_cast<quint64>(rs) <= 8ull * 1024ull * 1024ull;
    bool deferredAutoLive = false;
    previewDocumentsLoaded_ = loadPreviewDocuments(canAutoLiveCandidate, &deferredAutoLive);
    const bool useVirtualLarge = !previewDocumentsLoaded_
        && !textcompare::isDocumentTextPath(comparedLeftPath_)
        && !textcompare::isDocumentTextPath(comparedRightPath_)
        && QFileInfo::exists(comparedLeftPath_) && QFileInfo::exists(comparedRightPath_)
        && static_cast<quint64>(ls) + static_cast<quint64>(rs) > textsessioncodec::kMaximumPreviewBytes;
    if (useVirtualLarge && virtualView_ && paneStack_) {
        paneStack_->setCurrentIndex(1);
        virtualView_->activate(
            comparedLeftPath_, comparedRightPath_,
            edit_->encodingOverride(false), edit_->encodingOverride(true),
            &differences_, comparedOptions_, differences_.isEmpty() ? -1 : 0);
    } else if (virtualView_ && paneStack_) {
        virtualView_->deactivate();
        paneStack_->setCurrentIndex(0);
    }
    const bool autoLive = previewDocumentsLoaded_ && deferredAutoLive;
    if (autoLive) attachAutoLiveEdit(equal);
    visual_->updateOverviewFromDifferences(differences_, differenceBlockA_, differenceBlockB_, previewDocumentsLoaded_, comparedLeftPath_, comparedRightPath_);
    if (structured_->isTreeActive() && !structured_->hasDirtySide()) reloadStructuredTree();
    visual_->syncLineEndings(edit_->leftSnapshot(), edit_->rightSnapshot());
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    if (leftMinimap_) leftMinimap_->setDifferences(differences_, differenceBlockA_);
    if (rightMinimap_) rightMinimap_->setDifferences(differences_, differenceBlockB_);
    showDifferencePreview(differences_.isEmpty() ? -1 : 0);
    if (property("bfcSameFileRecompare").toBool()) {
        const int savedScroll = property("bfcSavedScroll").toInt();
        if (leftPreview_->verticalScrollBar() && savedScroll > 0) {
            leftPreview_->verticalScrollBar()->setValue(qMin(savedScroll, leftPreview_->verticalScrollBar()->maximum()));
        }
        setProperty("bfcSameFileRecompare", false);
    }
    applyPreviewFilter(previewFilter_); scheduleWrapHeightSync();
    progressBar_->setValue(maxDiffReached && comparedOptions_.stopAfterMaxDifferences ? progressBar_->value() : 1000);
    visual_->updateComparisonStatus(
        statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, editModeLabel_,
        equal, maxDiffReached, comparedOptions_.stopAfterMaxDifferences,
        textsessioncodec::differenceSectionCount(differences_, differenceBlockA_, differenceBlockB_),
        diffFound, diffs, taskRunner_->elapsedSeconds(), autoLive, notice);
    if (useVirtualLarge) {
        editModeLabel_->setText(i18n::tr("虚拟补丁编辑"));
    }
    applyPendingLineJump();
}

void TextComparePage::applyPendingLineJump()
{
    if (pendingJumpLine1Based_ == 0) return;
    const quint64 targetLine = pendingJumpLine1Based_;
    const bool rightSide = pendingJumpRightSide_;
    pendingJumpLine1Based_ = 0;

    if (virtualView_ && virtualView_->isActive()) {
        if (auto* pane = rightSide ? virtualView_->rightPane() : virtualView_->leftPane()) {
            pane->scrollToLine(targetLine > 0 ? targetLine - 1 : 0, true);
            pane->setFocus();
        }
        return;
    }
    TextPreviewEdit* editor = rightSide ? rightPreview_ : leftPreview_;
    if (!editor || editor->document()->isEmpty()) {
        editor = rightSide ? leftPreview_ : rightPreview_;
    }
    if (!editor || editor->document()->isEmpty()) return;
    int blockNum = editor->blockForSourceLine(targetLine);
    if (blockNum < 0) {
        blockNum = qBound(0, static_cast<int>(targetLine > 0 ? targetLine - 1 : 0),
                          editor->document()->blockCount() - 1);
    }
    const QTextBlock blk = editor->document()->findBlockByNumber(blockNum);
    if (!blk.isValid()) return;
    QTextCursor cur(blk);
    editor->setTextCursor(cur);
    editor->centerCursor();
    editor->setFocus();
    syncCursorStatus(editor);
}

void TextComparePage::handleLargeWindowLoaded(const textwindow::TextWindowSlice& leftSlice,
                                                const textwindow::TextWindowSlice& rightSlice, int highlightRow)
{
    if (previewDocumentsLoaded_) return;
    const bool prev = edit_->applyingInlineDocument(); edit_->setApplyingInlineDocument(true);
    const QString st = taskRunner_->applyLargeWindowSlices(leftSlice, rightSlice, highlightRow, leftPreview_, rightPreview_, overview_);
    edit_->setApplyingInlineDocument(prev);
    if (highlightRow >= 0 && highlightRow < differences_.size()) applyDifferenceHighlights(highlightRow, false);
    else { leftPreview_->setExtraSelections({}); rightPreview_->setExtraSelections({}); leftPreview_->setProperty("inlineHighlightedRowCount", 0); rightPreview_->setProperty("inlineHighlightedRowCount", 0); }
    statusLabel_->setText(st); scheduleWrapHeightSync();
}

void TextComparePage::setRunning(bool running)
{
    const bool wasEn = acts_.recompare && acts_.recompare->isEnabled();
    const bool allowNav = !running && !edit_->inlineRecomparePending() && !differences_.isEmpty();
    textcomparewidgets::applyRunningWidgetStates(
        running,
        opts_,
        {homeButton_, sessionsButton_, allFilterButton_, differencesFilterButton_, sameFilterButton_, contextFilterButton_, minorDifferencesButton_, advancedButton_, structuredTreeToggle_, minimapButton_, bookmarksButton_, copyButton_, previousDifferenceButton_, nextDifferenceButton_, swapButton_, startButton_, cancelButton_, exportButton_, editButton_, differenceListButton_},
        leftEdit_, rightEdit_, leftButton_, rightButton_,
        canPrint(), comparisonAvailable_, !differences_.isEmpty(), allowNav, previewDocumentsLoaded_,
        acts_.swap, acts_.recompare, acts_.cancel, acts_.filter, acts_.prevSection, acts_.nextSection,
        acts_.prevDiff, acts_.nextDiff, acts_.printPreview, acts_.exportPdf,
        acts_.pasteLeft, acts_.pasteRight, acts_.compareClip, acts_.exportPatch, acts_.applyPatch,
        acts_.rulePresets, rulePresetsButton_, encodingButton_, overview_, progressBar_);
    structured_->updateUi(structuredBadgeLabel_, exportNormalizedButton_, acts_.exportNormalized, running);
    setInlineDirty(); updateCopyActions(); syncBookmarks(); syncAlign();
    if (emptyOverlay_) {
        const bool isEmpty = !running && !comparisonAvailable_ && !previewDocumentsLoaded_
            && !edit_->inlineEditing()
            && !(virtualView_ && virtualView_->isActive())
            && leftPreview_->document()->isEmpty() && rightPreview_->document()->isEmpty();
        emptyOverlay_->setVisible(isEmpty);
    }
    if (wasEn != (acts_.recompare && acts_.recompare->isEnabled())) emit recompareAvailabilityChanged();
}

bool TextComparePage::loadPreviewDocuments(bool deferPopulateIfEditable, bool* deferredForAutoLive)
{
    if (deferredForAutoLive) *deferredForAutoLive = false;
    edit_->setPreviewReadOnlyFallback(false);
    visual_->setSyntaxPaths(comparedLeftPath_, comparedRightPath_);
    visual_->setRulerFormats(textsessioncodec::rulerFormatText(pathText(leftEdit_).trimmed(), edit_->encodingOverride(false)),
                             textsessioncodec::rulerFormatText(pathText(rightEdit_).trimmed(), edit_->encodingOverride(true)));
    differenceBlockA_.fill(-1, differences_.size()); differenceBlockB_.fill(-1, differences_.size());
    TextCompareTaskRunner::PreparedPreview prepared;
    if (taskRunner_->takePreparedPreview(&prepared)) {
        edit_->leftSnapshot() = std::move(prepared.leftSnap);
        edit_->rightSnapshot() = std::move(prepared.rightSnap);
        edit_->setPreviewReadOnlyFallback(prepared.readOnlyFallback);
        structured_->applyPreprocessed(prepared.activeFormat, prepared.normalizedLeft, prepared.normalizedRight);
        structured_->updateUi(structuredBadgeLabel_, exportNormalizedButton_, acts_.exportNormalized, isComparisonRunning());
        const bool shouldDeferAutoLive = deferPopulateIfEditable
            && !edit_->previewReadOnlyFallback()
            && structured_->activeFormat() == textcompare::StructuredFormat::None;
        if (shouldDeferAutoLive) {
            if (deferredForAutoLive) *deferredForAutoLive = true;
            visual_->invalidateInlineDiffCache();
            return true;
        }
        if (prepared.hasAligned) {
            visual_->applyPrecomputedAlignedPreview(
                prepared.displayLeft, prepared.displayRight,
                prepared.aligned, prepared.diffBlockA, prepared.diffBlockB,
                differences_, &differenceBlockA_, &differenceBlockB_);
        } else {
            const bool disableAlignedPlaceholders = maxDifferencesReached_
                || comparedOptions_.alignMode == textcompare::AlignMode::Unsorted;
            visual_->populateAlignedPreview(
                prepared.displayLeft, prepared.displayRight, differences_,
                disableAlignedPlaceholders, &differenceBlockA_, &differenceBlockB_);
        }
        return true;
    }
    const QFileInfo li(comparedLeftPath_), ri(comparedRightPath_);
    if (!li.exists() || !ri.exists() || li.size() < 0 || ri.size() < 0
        || static_cast<quint64>(li.size()) + static_cast<quint64>(ri.size()) > textsessioncodec::kMaximumPreviewBytes) {
        leftPreview_->setSourceLines({1}); rightPreview_->setSourceLines({1}); return false;
    }
    textedit::TextDocumentSnapshot left, right;
    if (!edit_->loadPreviewSide(comparedLeftPath_, edit_->encodingOverride(false), &left)
        || !edit_->loadPreviewSide(comparedRightPath_, edit_->encodingOverride(true), &right)) return false;
    edit_->leftSnapshot() = left; edit_->rightSnapshot() = right;
    structured_->preprocessPair(comparedLeftPath_, comparedRightPath_, comparedOptions_.structuredFormat, &left.text, &right.text);
    bool lT = false, rT = false;
    const QString dL = textsessioncodec::truncateLongLinesForPreview(left.text, &lT);
    const QString dR = textsessioncodec::truncateLongLinesForPreview(right.text, &rT);
    if (lT || rT) edit_->setPreviewReadOnlyFallback(true);
    structured_->updateUi(structuredBadgeLabel_, exportNormalizedButton_, acts_.exportNormalized, isComparisonRunning());
    const bool shouldDeferAutoLive = deferPopulateIfEditable
        && !edit_->previewReadOnlyFallback()
        && structured_->activeFormat() == textcompare::StructuredFormat::None;
    if (shouldDeferAutoLive) {
        if (deferredForAutoLive) *deferredForAutoLive = true;
        visual_->invalidateInlineDiffCache();
        return true;
    }
    const bool disableAlignedPlaceholders = maxDifferencesReached_
        || comparedOptions_.alignMode == textcompare::AlignMode::Unsorted;
    visual_->populateAlignedPreview(dL, dR, differences_, disableAlignedPlaceholders, &differenceBlockA_, &differenceBlockB_);
    return true;
}

void TextComparePage::showDifferencePreview(int row, bool moveCursor)
{
    const bool virtualActive = virtualView_ && virtualView_->isActive();
    if (row < 0 || row >= differences_.size()) {
        currentDifference_ = -1;
        if (virtualActive) {
            virtualView_->showDifference(-1);
        } else if (!previewDocumentsLoaded_) {
            if (comparisonAvailable_ && QFileInfo::exists(comparedLeftPath_) && QFileInfo::exists(comparedRightPath_))
                taskRunner_->requestLargeFileWindow(comparedLeftPath_, comparedRightPath_, edit_->encodingOverride(false), edit_->encodingOverride(true), 0, 0, 1, 1, -1);
            else { leftPreview_->clear(); rightPreview_->clear(); }
        } else {
            const bool dark = apptheme::isAppDarkPalette();
            leftPreview_->setExtraSelections(edit_->inlineEditing() ? alignController_->placeholderSelections(false, dark) : QList<QTextEdit::ExtraSelection>());
            rightPreview_->setExtraSelections(edit_->inlineEditing() ? alignController_->placeholderSelections(true, dark) : QList<QTextEdit::ExtraSelection>());
        }
        differencePositionLabel_->setText(!comparisonAvailable_ ? (isComparisonRunning() ? i18n::tr("正在比较") : i18n::tr("尚未比较")) : (differences_.isEmpty() ? i18n::tr("没有差异") : i18n::tr("请选择差异")));
        differenceDetailLabel_->hide(); setLineDetails(-1); overview_->setSelectedIndex(-1); gutter_->setCurrentRow(-1); updateCopyActions(); return;
    }
    if (currentDifference_ != row) visual_->setCurrentInlineIndex(0);
    currentDifference_ = row;
    const auto& d = differences_.at(row);
    differencePositionLabel_->setText(i18n::tr("差异 %1 / %2 · A 行 %3 · B 行 %4").arg(row + 1).arg(differences_.size()).arg(textsessioncodec::lineText(d.lineA), textsessioncodec::lineText(d.lineB)));
    overview_->setSelectedIndex(row); gutter_->setCurrentRow(row); setLineDetails(row);
    if (virtualActive) {
        virtualView_->showDifference(row);
        updateCopyActions();
        return;
    }
    if (previewDocumentsLoaded_) { applyDifferenceHighlights(row, moveCursor); visual_->updateOverviewViewport(true); updateCopyActions(); return; }
    taskRunner_->setLargeWindowTargetBlocks(0, 0);
    leftPreview_->setPlainText(d.textA); rightPreview_->setPlainText(d.textB);
    leftPreview_->setSourceLines({d.lineA}); rightPreview_->setSourceLines({d.lineB});
    applyDifferenceHighlights(row, moveCursor); updateCopyActions();
    taskRunner_->requestLargeFileWindow(comparedLeftPath_, comparedRightPath_, edit_->encodingOverride(false), edit_->encodingOverride(true), d.lineA != 0 ? d.offsetA : d.offsetB, d.lineB != 0 ? d.offsetB : d.offsetA, d.lineA, d.lineB, row);
}

void TextComparePage::applyDifferenceHighlights(int row, bool moveCursor)
{
    visual_->applyDifferenceHighlights(row, moveCursor, differences_, differenceBlockA_, differenceBlockB_, comparedOptions_, previewDocumentsLoaded_, edit_->inlineEditing(), isComparisonRunning(), taskRunner_->largeWindowTargetBlockA(), taskRunner_->largeWindowTargetBlockB(), alignController_, &navigatingDifference_);
}

void TextComparePage::applyPreviewFilter(int filter)
{
    previewFilter_ = filter; for (int i = 0; i < 4; ++i) acts_.filter[i]->setChecked(filter == i);
    bool app = edit_->applyingInlineDocument();
    visual_->applyPreviewFilter(filter, differences_, differenceBlockA_, differenceBlockB_, previewDocumentsLoaded_, currentDifference_, taskRunner_->largeWindowTargetBlockA(), taskRunner_->largeWindowTargetBlockB(), &app);
    edit_->setApplyingInlineDocument(app); scheduleWrapHeightSync(); refreshViewportHighlights();
}

void TextComparePage::setLineDetails(int row)
{
    visual_->setLineDetails(row, differences_, differenceBlockA_, differenceBlockB_, comparedOptions_, previewDocumentsLoaded_, edit_->inlineEditing(), isComparisonRunning());
}

QPair<int, int> TextComparePage::currentDifferenceSection() const { return textsessioncodec::sectionSpan(currentDifference_, differenceBlockA_, differenceBlockB_); }

void TextComparePage::updateCopyActions()
{
    const bool ll = isSideReadOnly(false), rl = isSideReadOnly(true);
    if (virtualView_ && virtualView_->isActive()) {
        const bool en = comparisonAvailable_ && virtualView_->isIndexReady() && currentDifference_ >= 0 && currentDifference_ < differences_.size() && !isComparisonRunning();
        copyButton_->setEnabled(en && (!ll || !rl)); acts_.copyToRight->setEnabled(en && !rl); acts_.copyToLeft->setEnabled(en && !ll);
        return;
    }
    const auto sec = currentDifferenceSection();
    const bool en = sec.first >= 0 && sec.second > 0 && comparisonAvailable_ && previewDocumentsLoaded_ && !maxDifferencesReached_ && !isComparisonRunning() && !edit_->inlineRecomparePending();
    copyButton_->setEnabled(en && (!ll || !rl)); acts_.copyToRight->setEnabled(en && !rl); acts_.copyToLeft->setEnabled(en && !ll);
    visual_->updateCopyActionTooltips(copyButton_, acts_.copyToRight, acts_.copyToLeft, sec.second, maxDifferencesReached_, previewDocumentsLoaded_, edit_->inlineEditing());
    visual_->updateCopyMarkers(differences_, differenceBlockA_, differenceBlockB_, comparisonAvailable_, previewDocumentsLoaded_, maxDifferencesReached_, isComparisonRunning(), edit_->inlineRecomparePending(), edit_->inlineEditing());
}

void TextComparePage::setInlineNavigationPending(bool pending)
{
    edit_->setInlineRecomparePending(pending);
    const bool allow = !pending && !isComparisonRunning() && !differences_.isEmpty();
    acts_.prevSection->setEnabled(allow); acts_.nextSection->setEnabled(allow);
    acts_.prevDiff->setEnabled(allow); acts_.nextDiff->setEnabled(allow);
    updateCopyActions();
}

void TextComparePage::recompareIfReady()
{
    if (isComparisonRunning() || edit_->applyingInlineDocument()) return;
    if (edit_->inlineEditing()) runInlineRecompare(false, false, true);
    else if (comparisonAvailable_) startCompare();
}

void TextComparePage::syncCursorStatus(TextPreviewEdit* editor)
{
    if (!editor || edit_->applyingInlineDocument() || navigatingDifference_) return;
    const QTextCursor c = editor->textCursor();
    visual_->setRulerCursor(editor == rightPreview_, editor->sourceLineAt(c.blockNumber()), c.positionInBlock() + 1);
    if (!previewDocumentsLoaded_) return;
    const auto& blks = (editor == rightPreview_) ? differenceBlockB_ : differenceBlockA_;
    for (int i = 0; i < blks.size(); ++i) if (blks.at(i) == c.blockNumber()) { if (currentDifference_ != i) { currentDifference_ = i; setLineDetails(i); } return; }
}

bool TextComparePage::addUnimportantLiteralRule(const QString& literal, bool triggerRecompare)
{
    if (isComparisonRunning() || !opts_.ignoreRegex) return false;
    if (literal.isEmpty() || literal.contains(QLatin1Char('\n')) || literal.contains(QLatin1Char('\r'))
        || literal.contains(QChar(0x2029))) {
        return false;
    }
    const QString escaped = QRegularExpression::escape(literal);
    QStringList rules;
    for (const QString& token : opts_.ignoreRegex->text().split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString trimmed = token.trimmed();
        if (!trimmed.isEmpty()) rules.append(trimmed);
    }
    bool exists = false;
    for (const QString& r : std::as_const(rules)) {
        if (r == escaped) {
            exists = true;
            break;
        }
    }
    if (!exists) {
        rules.append(escaped);
        opts_.ignoreRegex->setText(rules.join(QLatin1Char(';')));
    }
    emit sessionStateChanged();
    const QString clipped = literal.size() > 28
        ? literal.left(28) + QString(QChar(0x2026))
        : literal;
    const QString msg = i18n::tr("已将“%1”标为不重要差异（可在规则中随时移除）").arg(clipped);
    statusLabel_->setText(msg);
    ToastWidget::showToast(this, msg);
    if (triggerRecompare) recompareIfReady();
    return true;
}

bool TextComparePage::markSelectionAsUnimportant(bool rightSide)
{
    TextPreviewEdit* ed = rightSide ? rightPreview_ : leftPreview_;
    if (!ed) return false;
    const QString sel = ed->textCursor().selectedText();
    if (sel.isEmpty() || sel.contains(QChar(0x2029)) || sel.size() > 200) return false;
    return addUnimportantLiteralRule(sel, true);
}

void TextComparePage::populateEditorContextMenu(TextPreviewEdit* editor, QMenu* menu, int blk)
{
    if (!editor) return;
    const bool isR = (editor == rightPreview_);
    const bool canCopy = comparisonAvailable_ && previewDocumentsLoaded_ && !maxDifferencesReached_ && !edit_->inlineRecomparePending();
    const QString sel = editor->textCursor().selectedText();
    const bool hasAnySelection = !sel.isEmpty();
    const bool validSel = hasAnySelection && !sel.contains(QChar(0x2029)) && sel.size() <= 200;
    textcomparewidgets::populateEditorContextMenu(this, menu, isR, blk, canCopy, isR ? differenceBlockB_ : differenceBlockA_, differences_, acts_.alignWith, acts_.isolateLines,
        [this, isR](int i) { showDifferencePreview(i, false); applyCurrentSectionCopy(!isR); },
        [this](quint64 pl, bool tr) { if (previewFilter_ != 0) applyPreviewFilter(0); TextPreviewEdit* d = tr ? rightPreview_ : leftPreview_; if (const int tb = d ? d->blockForSourceLine(pl) : -1; tb >= 0) { d->setTextCursor(QTextCursor(d->document()->findBlockByNumber(tb))); d->centerCursor(); statusLabel_->setText(i18n::tr("已跳转到移动配对行：第 %1 行。").arg(pl)); } },
        [this](bool rep) { edit_->showFindBar(rep); },
        [this]() { QString st; edit_->goToLinePrompt(this, previewDocumentsLoaded_, &st); if (!st.isEmpty()) statusLabel_->setText(st); },
        validSel ? sel : QString(),
        validSel ? std::function<void()>([this, sel]() { addUnimportantLiteralRule(sel, true); }) : std::function<void()>{},
        hasAnySelection ? std::function<void()>([this]() { triggerCompareSelection(); }) : std::function<void()>{},
        acts_.toggleLineBookmark, acts_.nextBookmark, acts_.prevBookmark);
}

