#include "textaligncontroller.h"
#include "apptheme.h"
#include "asynctaskhost.h"
#include "textpreviewedit.h"

#include <QApplication>
#include <QBrush>
#include <QClipboard>
#include <QColor>
#include <QEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFormat>

#include <algorithm>
#include <memory>

namespace {

constexpr int kMaxFallbackSnapshots = 200;

QVector<quint64> buildLinearLines(int blockCount)
{
    QVector<quint64> lines;
    lines.reserve(blockCount);
    for (int i = 1; i <= blockCount; ++i) {
        lines.append(static_cast<quint64>(i));
    }
    return lines;
}

void pruneRedoMapEntries(QHash<int, QVector<quint64>>& map, int keepUpToStep)
{
    for (auto it = map.begin(); it != map.end();) {
        if (it.key() > keepUpToStep) {
            it = map.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace

TextAlignController::TextAlignController(TextPreviewEdit* leftPreview,
                                         TextPreviewEdit* rightPreview,
                                         QObject* parent)
    : QObject(parent),
      leftPreview_(leftPreview),
      rightPreview_(rightPreview),
      recompareHost_(new comparetask::AsyncTaskHost(this))
{
    if (leftPreview_) {
        leftPreview_->installEventFilter(this);
        if (leftPreview_->viewport()) {
            leftPreview_->viewport()->installEventFilter(this);
        }
        connect(leftPreview_->document(), &QTextDocument::contentsChange,
                this, [this](int pos, int removed, int added) {
            onDocumentContentsChange(false, pos, removed, added);
        });
        connect(leftPreview_, &QPlainTextEdit::cursorPositionChanged,
                this, [this]() { onCursorPositionChanged(false); });
    }
    if (rightPreview_) {
        rightPreview_->installEventFilter(this);
        if (rightPreview_->viewport()) {
            rightPreview_->viewport()->installEventFilter(this);
        }
        connect(rightPreview_->document(), &QTextDocument::contentsChange,
                this, [this](int pos, int removed, int added) {
            onDocumentContentsChange(true, pos, removed, added);
        });
        connect(rightPreview_, &QPlainTextEdit::cursorPositionChanged,
                this, [this]() { onCursorPositionChanged(true); });
    }
}

TextAlignController::~TextAlignController()
{
    cancelAndWait();
}

TextPreviewEdit* TextAlignController::editorFor(bool rightSide) const
{
    return rightSide ? rightPreview_ : leftPreview_;
}

void TextAlignController::setActive(bool active)
{
    active_ = active;
    if (!active_) {
        cancelAsyncRecompare();
    }
}

void TextAlignController::reset()
{
    cancelAsyncRecompare();
    alignMap_.clear();
    incrementalSession_.clear();
    for (int s = 0; s < 2; ++s) {
        history_[s] = SideHistory();
    }
}

void TextAlignController::syncIncrementalBaseline(const QString& realLeft,
                                                  const QString& realRight,
                                                  const textcompare::TextCompareOptions& options,
                                                  const textcompare::TextCompareResult& baseline)
{
    incrementalSession_.reset(realLeft, realRight, options, baseline);
}

bool TextAlignController::tryIncrementalRecompare(const QString& realLeft,
                                                  const QString& realRight,
                                                  const textcompare::TextCompareOptions& options,
                                                  textcompare::IncrementalUpdateResult* out)
{
    if (!out || !incrementalSession_.isValid()) return false;
    *out = incrementalSession_.updateFromTexts(realLeft, realRight, options);
    return out->applied && out->result.ok;
}

void TextAlignController::syncLinearFromEditors(bool resetHistory)
{
    if (!leftPreview_ || !rightPreview_) return;
    const int leftBlocks = leftPreview_->document()->blockCount();
    const int rightBlocks = rightPreview_->document()->blockCount();
    alignMap_.rebuildLinear(static_cast<quint64>(leftBlocks),
                            static_cast<quint64>(rightBlocks));
    leftPreview_->setSourceLines(alignMap_.sourceLines(false));
    rightPreview_->setSourceLines(alignMap_.sourceLines(true));
    if (resetHistory) {
        resetSideHistory(false, leftPreview_->toPlainText());
        resetSideHistory(true, rightPreview_->toPlainText());
    }
}

QString TextAlignController::realText(bool rightSide) const
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!editor) return QString();
    const QString visual = editor->toPlainText();
    if (!active_ || !alignMap_.isValid()
        || alignMap_.sideRowCount(rightSide) != editor->document()->blockCount()) {
        return visual;
    }
    return alignMap_.extractRealText(rightSide, visual);
}

int TextAlignController::visualRowForSourceLine(bool rightSide, quint64 sourceLine) const
{
    if (!alignMap_.isValid() || sourceLine == 0) return -1;
    return alignMap_.visualRowForSourceLine(rightSide, sourceLine);
}

QList<QTextEdit::ExtraSelection> TextAlignController::placeholderSelections(
    bool rightSide,
    bool dark) const
{
    QList<QTextEdit::ExtraSelection> result;
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!active_ || !editor || !alignMap_.isValid() || !alignMap_.isAligned()) {
        return result;
    }
    const QVector<quint64> lines = alignMap_.sourceLines(rightSide);
    const int blockCount = editor->document()->blockCount();
    const int limit = (std::min)(static_cast<int>(lines.size()), blockCount);
    const QBrush hatchBrush = apptheme::missingHatchBrush(dark);
    for (int b = 0; b < limit; ++b) {
        if (lines.at(b) != 0) continue;
        QTextEdit::ExtraSelection sel;
        sel.cursor = QTextCursor(editor->document()->findBlockByNumber(b));
        sel.format.setProperty(QTextFormat::FullWidthSelection, true);
        sel.format.setBackground(hatchBrush);
        result.append(sel);
    }
    return result;
}

void TextAlignController::resetSideHistory(bool rightSide, const QString& currentRealText)
{
    TextPreviewEdit* editor = editorFor(rightSide);
    SideHistory& h = history_[rightSide ? 1 : 0];
    h.undoStepLines.clear();
    const int steps = editor ? editor->document()->availableUndoSteps() : 0;
    h.undoStepLines.insert(steps, alignMap_.sourceLines(rightSide));
    h.lastUndoSteps = steps;
    h.lastRedoSteps = editor ? editor->document()->availableRedoSteps() : 0;
    h.realSnapshots.clear();
    h.realSnapshots.append(currentRealText);
    h.snapshotIndex = 0;
    h.savedSnapshotIndex = 0;
    h.lastStableReal = currentRealText;
    h.lastNavDirection = 0;
}

void TextAlignController::recordFallbackBeforeRebuild(bool rightSide,
                                                      const QString& currentRealText)
{
    SideHistory& h = history_[rightSide ? 1 : 0];
    if (h.realSnapshots.isEmpty()) {
        h.realSnapshots.append(h.lastStableReal);
        h.snapshotIndex = 0;
        h.savedSnapshotIndex = 0;
    }
    if (h.snapshotIndex + 1 < h.realSnapshots.size()) {
        h.realSnapshots.resize(h.snapshotIndex + 1);
    }
    if (h.realSnapshots.at(h.snapshotIndex) != h.lastStableReal) {
        h.realSnapshots.append(h.lastStableReal);
        h.snapshotIndex = h.realSnapshots.size() - 1;
    }
    if (h.realSnapshots.at(h.snapshotIndex) != currentRealText) {
        h.realSnapshots.append(currentRealText);
        h.snapshotIndex = h.realSnapshots.size() - 1;
    }
    while (h.realSnapshots.size() > kMaxFallbackSnapshots) {
        h.realSnapshots.removeFirst();
        if (h.snapshotIndex > 0) --h.snapshotIndex;
        if (h.savedSnapshotIndex > 0) --h.savedSnapshotIndex;
    }
}

void TextAlignController::rewriteSidePreservingCursor(bool rightSide,
                                                      const QString& displayText,
                                                      const QVector<quint64>& newSourceLines,
                                                      bool resetUndo,
                                                      bool keepModified)
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!editor) return;
    QTextDocument* doc = editor->document();
    const QTextCursor oldCur = editor->textCursor();
    const int oldBlock = oldCur.blockNumber();
    const int oldCol = oldCur.positionInBlock();
    const quint64 oldSourceLine = alignMap_.sourceLineAt(rightSide, oldBlock);
    const int oldVScroll = editor->verticalScrollBar() ? editor->verticalScrollBar()->value() : 0;
    const int oldHScroll = editor->horizontalScrollBar() ? editor->horizontalScrollBar()->value() : 0;

    suppressTracking_ = true;
    if (resetUndo) doc->setUndoRedoEnabled(false);
    editor->setPlainText(displayText);
    if (resetUndo) doc->setUndoRedoEnabled(true);
    doc->setModified(keepModified);
    alignMap_.setSideSourceLines(rightSide, newSourceLines);
    editor->setSourceLines(newSourceLines);

    int targetRow = oldSourceLine > 0
        ? alignMap_.visualRowForSourceLine(rightSide, oldSourceLine) : -1;
    if (targetRow < 0) {
        targetRow = alignMap_.nearestRealVisualRow(
            rightSide, qBound(0, oldBlock, (std::max)(0, doc->blockCount() - 1)), 0);
    }
    if (targetRow >= 0 && targetRow < doc->blockCount()) {
        const QTextBlock blk = doc->findBlockByNumber(targetRow);
        if (blk.isValid()) {
            QTextCursor restored(blk);
            restored.setPosition(blk.position() + qBound(0, oldCol, blk.text().size()));
            adjustingCursor_ = true;
            editor->setTextCursor(restored);
            adjustingCursor_ = false;
        }
    }
    if (editor->verticalScrollBar()) {
        editor->verticalScrollBar()->setValue(
            qBound(0, oldVScroll, editor->verticalScrollBar()->maximum()));
    }
    if (editor->horizontalScrollBar()) {
        editor->horizontalScrollBar()->setValue(
            qBound(0, oldHScroll, editor->horizontalScrollBar()->maximum()));
    }

    SideHistory& h = history_[rightSide ? 1 : 0];
    h.undoStepLines.clear();
    const int steps = doc->availableUndoSteps();
    h.undoStepLines.insert(steps, newSourceLines);
    h.lastUndoSteps = steps;
    h.lastRedoSteps = doc->availableRedoSteps();
    suppressTracking_ = false;
}

TextAlignController::RecompareOutput TextAlignController::applyCompareResult(
    const textcompare::TextCompareResult& result,
    bool allowPlaceholders,
    bool forceRebuildDocs,
    bool resetUndo)
{
    RecompareOutput out;
    if (!leftPreview_ || !rightPreview_) return out;

    const QString realLeft = realText(false);
    const QString realRight = realText(true);

    textcompare::TextAlignMap freshMap;
    QString freshDispLeft;
    QString freshDispRight;
    bool builtAligned = false;
    if (allowPlaceholders && !result.maxDifferencesReached) {
        builtAligned = freshMap.buildDisplayTexts(
            realLeft, realRight, result.differences, &freshDispLeft, &freshDispRight);
    }
    if (!builtAligned) {
        freshDispLeft = realLeft;
        freshDispRight = realRight;
        const QStringList leftSplit = textcompare::TextAlignMap::splitLines(realLeft);
        const QStringList rightSplit = textcompare::TextAlignMap::splitLines(realRight);
        freshMap.rebuildLinear(static_cast<quint64>(leftSplit.size()),
                               static_cast<quint64>(rightSplit.size()),
                               result.differences);
    }

    const auto syncOneSide = [&](bool rightSide,
                                 const QString& curReal,
                                 const QString& freshDisp) {
        TextPreviewEdit* editor = editorFor(rightSide);
        QTextDocument* doc = editor->document();
        const QVector<quint64> freshLines = freshMap.sourceLines(rightSide);
        const bool sameLayout = alignMap_.isValid()
            && alignMap_.sideRowCount(rightSide) == doc->blockCount()
            && alignMap_.hasSameSideLayout(rightSide, freshMap);

        if (!forceRebuildDocs && sameLayout) {
            editor->setSourceLines(freshLines);
            SideHistory& h = history_[rightSide ? 1 : 0];
            h.undoStepLines.insert(doc->availableUndoSteps(), freshLines);
            h.lastUndoSteps = doc->availableUndoSteps();
            h.lastRedoSteps = doc->availableRedoSteps();
            h.lastStableReal = curReal;
            return;
        }

        const bool isClean = !doc->isModified() && doc->availableUndoSteps() == 0;
        if (forceRebuildDocs) {
            const bool keepMod = resetUndo ? false : doc->isModified();
            if (!resetUndo && keepMod) {
                recordFallbackBeforeRebuild(rightSide, curReal);
                rewriteSidePreservingCursor(rightSide, freshDisp, freshLines, true, true);
                history_[rightSide ? 1 : 0].lastStableReal = curReal;
            } else {
                rewriteSidePreservingCursor(rightSide, freshDisp, freshLines, resetUndo, keepMod);
                if (resetUndo) {
                    resetSideHistory(rightSide, curReal);
                } else {
                    history_[rightSide ? 1 : 0].lastStableReal = curReal;
                }
            }
            return;
        }

        if (isClean) {
            rewriteSidePreservingCursor(rightSide, freshDisp, freshLines, true, false);
            history_[rightSide ? 1 : 0].lastStableReal = curReal;
            return;
        }

        recordFallbackBeforeRebuild(rightSide, curReal);
        rewriteSidePreservingCursor(rightSide, freshDisp, freshLines, true, true);
        history_[rightSide ? 1 : 0].lastStableReal = curReal;
    };

    syncOneSide(false, realLeft, freshDispLeft);
    syncOneSide(true, realRight, freshDispRight);

    alignMap_ = freshMap;
    leftPreview_->setSourceLines(alignMap_.sourceLines(false));
    rightPreview_->setSourceLines(alignMap_.sourceLines(true));

    out.diffBlocksA = alignMap_.differenceVisualRows(false);
    out.diffBlocksB = alignMap_.differenceVisualRows(true);
    out.aligned = alignMap_.isAligned();
    return out;
}

void TextAlignController::requestAsyncRecompare(
    const QString& realLeft,
    const QString& realRight,
    const textcompare::TextCompareOptions& options,
    const std::function<void(const textcompare::TextCompareResult&)>& onDone)
{
    const quint64 gen = ++recompareGen_;
    if (recompareHost_->isRunning()) {
        pendingAsync_ = true;
        pendingLeft_ = realLeft;
        pendingRight_ = realRight;
        pendingOptions_ = options;
        pendingCallback_ = onDone;
        recompareHost_->requestCancel();
        return;
    }
    pendingAsync_ = false;
    launchAsyncWorker(gen, realLeft, realRight, options, onDone);
}

void TextAlignController::launchAsyncWorker(
    quint64 generation,
    const QString& realLeft,
    const QString& realRight,
    const textcompare::TextCompareOptions& options,
    const std::function<void(const textcompare::TextCompareResult&)>& onDone)
{
    auto box = std::make_shared<textcompare::TextCompareResult>();
    recompareHost_->start(
        [realLeft, realRight, options, box](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *box = textcompare::compareTextContents(
                realLeft, realRight, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome outcome;
            outcome.ok = box->ok;
            outcome.canceled = box->canceled;
            outcome.error = box->error;
            return outcome;
        },
        [this, generation, box, onDone](const comparetask::AsyncTaskOutcome&) {
            if (pendingAsync_) {
                const QString nextL = pendingLeft_;
                const QString nextR = pendingRight_;
                const textcompare::TextCompareOptions nextOpts = pendingOptions_;
                const auto nextCb = pendingCallback_;
                pendingAsync_ = false;
                pendingLeft_.clear();
                pendingRight_.clear();
                pendingCallback_ = {};
                if (active_) {
                    launchAsyncWorker(recompareGen_, nextL, nextR, nextOpts, nextCb);
                }
                return;
            }
            if (!active_ || generation != recompareGen_ || box->canceled) {
                return;
            }
            if (onDone) {
                onDone(*box);
            }
        });
}

void TextAlignController::cancelAsyncRecompare()
{
    ++recompareGen_;
    pendingAsync_ = false;
    pendingLeft_.clear();
    pendingRight_.clear();
    pendingCallback_ = {};
    if (recompareHost_ && recompareHost_->isRunning()) {
        recompareHost_->requestCancel();
    }
}

void TextAlignController::cancelAndWait()
{
    cancelAsyncRecompare();
    if (recompareHost_) {
        recompareHost_->cancelAndWait();
    }
}

bool TextAlignController::isAsyncRecomparing() const
{
    return recompareHost_ && recompareHost_->isRunning();
}

void TextAlignController::markSideSaved(bool rightSide)
{
    SideHistory& h = history_[rightSide ? 1 : 0];
    h.savedSnapshotIndex = h.snapshotIndex;
    h.lastStableReal = realText(rightSide);
}

void TextAlignController::swapSides(bool leftWasModified, bool rightWasModified)
{
    if (!leftPreview_ || !rightPreview_) return;
    cancelAsyncRecompare();
    incrementalSession_.clear();
    const QString leftReal = realText(false);
    const QString rightReal = realText(true);
    suppressTracking_ = true;
    leftPreview_->document()->setUndoRedoEnabled(false);
    rightPreview_->document()->setUndoRedoEnabled(false);
    leftPreview_->setPlainText(rightReal);
    rightPreview_->setPlainText(leftReal);
    leftPreview_->document()->setUndoRedoEnabled(true);
    rightPreview_->document()->setUndoRedoEnabled(true);
    leftPreview_->document()->setModified(rightWasModified);
    rightPreview_->document()->setModified(leftWasModified);
    alignMap_.rebuildLinear(static_cast<quint64>(leftPreview_->document()->blockCount()),
                            static_cast<quint64>(rightPreview_->document()->blockCount()));
    leftPreview_->setSourceLines(alignMap_.sourceLines(false));
    rightPreview_->setSourceLines(alignMap_.sourceLines(true));
    resetSideHistory(false, rightReal);
    resetSideHistory(true, leftReal);
    if (rightWasModified) history_[0].savedSnapshotIndex = -1;
    if (leftWasModified) history_[1].savedSnapshotIndex = -1;
    suppressTracking_ = false;
}

bool TextAlignController::canUndo(bool rightSide) const
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!active_ || !editor) return false;
    const SideHistory& h = history_[rightSide ? 1 : 0];
    return editor->document()->isUndoAvailable() || h.snapshotIndex > 0;
}

bool TextAlignController::canRedo(bool rightSide) const
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!active_ || !editor) return false;
    const SideHistory& h = history_[rightSide ? 1 : 0];
    return editor->document()->isRedoAvailable()
        || (h.snapshotIndex >= 0 && h.snapshotIndex + 1 < h.realSnapshots.size());
}

void TextAlignController::applyFallbackSnapshot(bool rightSide,
                                                const QString& targetRealText,
                                                bool modified)
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!editor) return;
    const QVector<quint64> linear = buildLinearLines(
        textcompare::TextAlignMap::splitLines(targetRealText).size());
    rewriteSidePreservingCursor(rightSide, targetRealText, linear, true, modified);
    history_[rightSide ? 1 : 0].lastStableReal = targetRealText;
}

bool TextAlignController::undo(bool rightSide)
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!active_ || !editor) return false;
    QTextDocument* doc = editor->document();
    SideHistory& h = history_[rightSide ? 1 : 0];
    if (doc->isUndoAvailable()) {
        inUndoRedo_ = true;
        editor->undo();
        if (doc->availableUndoSteps() == 0 && h.snapshotIndex != h.savedSnapshotIndex) {
            doc->setModified(true);
        }
        inUndoRedo_ = false;
        emit undoRedoApplied(rightSide);
        return true;
    }
    if (h.snapshotIndex > 0) {
        inUndoRedo_ = true;
        --h.snapshotIndex;
        const bool stillDirty = (h.snapshotIndex != h.savedSnapshotIndex);
        applyFallbackSnapshot(rightSide, h.realSnapshots.at(h.snapshotIndex), stillDirty);
        inUndoRedo_ = false;
        emit undoRedoApplied(rightSide);
        return true;
    }
    return false;
}

bool TextAlignController::redo(bool rightSide)
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!active_ || !editor) return false;
    QTextDocument* doc = editor->document();
    SideHistory& h = history_[rightSide ? 1 : 0];
    if (doc->isRedoAvailable()) {
        inUndoRedo_ = true;
        editor->redo();
        inUndoRedo_ = false;
        emit undoRedoApplied(rightSide);
        return true;
    }
    if (h.snapshotIndex >= 0 && h.snapshotIndex + 1 < h.realSnapshots.size()) {
        inUndoRedo_ = true;
        ++h.snapshotIndex;
        const bool stillDirty = (h.snapshotIndex != h.savedSnapshotIndex);
        applyFallbackSnapshot(rightSide, h.realSnapshots.at(h.snapshotIndex), stillDirty);
        inUndoRedo_ = false;
        emit undoRedoApplied(rightSide);
        return true;
    }
    return false;
}

void TextAlignController::onDocumentContentsChange(bool rightSide,
                                                   int pos,
                                                   int charsRemoved,
                                                   int charsAdded)
{
    Q_UNUSED(charsRemoved);
    if (!active_ || suppressTracking_) return;
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!editor) return;
    QTextDocument* doc = editor->document();
    SideHistory& h = history_[rightSide ? 1 : 0];
    const int newBlocks = doc->blockCount();
    const int curSteps = doc->availableUndoSteps();
    const int curRedo = doc->availableRedoSteps();
    if (charsRemoved == charsAdded && curSteps == h.lastUndoSteps && curRedo == h.lastRedoSteps
        && alignMap_.isValid() && alignMap_.sideRowCount(rightSide) == newBlocks) {
        return;
    }

    const bool isUndo = (curSteps < h.lastUndoSteps);
    const bool isRedo = (curSteps > h.lastUndoSteps && curRedo < h.lastRedoSteps);
    if ((isUndo || isRedo) && h.undoStepLines.contains(curSteps)
        && h.undoStepLines.value(curSteps).size() == newBlocks) {
        const QVector<quint64> oldLinesUndo = alignMap_.sourceLines(rightSide);
        quint64 oldRealUndo = 0;
        for (quint64 ln : oldLinesUndo) if (ln > oldRealUndo) oldRealUndo = ln;
        const int clampedUndoPos = qBound(0, pos, (std::max)(0, doc->characterCount() - 1));
        const QTextBlock undoBlk = doc->findBlock(clampedUndoPos);
        const int undoBlockNum = undoBlk.blockNumber();
        const int undoCol = clampedUndoPos - undoBlk.position();
        const QVector<quint64> restored = h.undoStepLines.value(curSteps);
        quint64 newRealUndo = 0;
        for (quint64 ln : restored) if (ln > newRealUndo) newRealUndo = ln;
        quint64 anchorUndo = alignMap_.sourceLineAt(rightSide, undoBlockNum);
        if (anchorUndo == 0) {
            const int nearest = alignMap_.nearestRealVisualRow(rightSide, undoBlockNum, 1);
            if (nearest >= 0) anchorUndo = alignMap_.sourceLineAt(rightSide, nearest);
        }
        if (anchorUndo == 0) anchorUndo = oldRealUndo + 1;
        else if (undoCol > 0) ++anchorUndo;
        alignMap_.setSideSourceLines(rightSide, restored);
        editor->setSourceLines(restored);
        h.lastUndoSteps = curSteps;
        h.lastRedoSteps = curRedo;
        const int undoRealDelta = static_cast<int>(newRealUndo) - static_cast<int>(oldRealUndo);
        if (undoRealDelta != 0) {
            emit sourceLinesEdited(rightSide, anchorUndo, undoRealDelta);
        }
        return;
    }

    if (!alignMap_.isValid()) {
        alignMap_.rebuildLinear(static_cast<quint64>(leftPreview_->document()->blockCount()),
                                static_cast<quint64>(rightPreview_->document()->blockCount()));
    }
    const int oldBlocks = alignMap_.sideRowCount(rightSide);
    const QVector<quint64> oldLines = alignMap_.sourceLines(rightSide);
    quint64 oldRealCount = 0;
    for (quint64 ln : oldLines) if (ln > oldRealCount) oldRealCount = ln;
    const int delta = newBlocks - oldBlocks;
    const int clampedPos = qBound(0, pos, (std::max)(0, doc->characterCount() - 1));
    const QTextBlock editBlkObj = doc->findBlock(clampedPos);
    const int editBlock = editBlkObj.blockNumber();
    const int editCol = clampedPos - editBlkObj.position();
    quint64 anchorLine = alignMap_.sourceLineAt(rightSide, editBlock);
    if (anchorLine == 0) {
        const int nearest = alignMap_.nearestRealVisualRow(rightSide, editBlock, 1);
        if (nearest >= 0) anchorLine = alignMap_.sourceLineAt(rightSide, nearest);
    }
    if (anchorLine == 0) anchorLine = oldRealCount + 1;
    else if (editCol > 0) ++anchorLine;
    if (delta != 0) {
        alignMap_.applyVisualBlockDelta(rightSide, editBlock, delta);
    }
    if (charsAdded > 0 && alignMap_.isPlaceholder(rightSide, editBlock)) {
        const QTextBlock blk = doc->findBlockByNumber(editBlock);
        if (blk.isValid() && !blk.text().isEmpty()) {
            alignMap_.materializePlaceholders(rightSide, editBlock, editBlock);
        }
    }
    if (alignMap_.sideRowCount(rightSide) != newBlocks) {
        alignMap_.setSideSourceLines(rightSide, buildLinearLines(newBlocks));
    }
    const QVector<quint64> newLines = alignMap_.sourceLines(rightSide);
    quint64 newRealCount = 0;
    for (quint64 ln : newLines) if (ln > newRealCount) newRealCount = ln;
    editor->setSourceLines(newLines);
    const int realDelta = static_cast<int>(newRealCount) - static_cast<int>(oldRealCount);
    if (realDelta != 0) {
        emit sourceLinesEdited(rightSide, anchorLine, realDelta);
    }

    pruneRedoMapEntries(h.undoStepLines, curSteps);
    h.undoStepLines.insert(curSteps, alignMap_.sourceLines(rightSide));
    h.lastUndoSteps = curSteps;
    h.lastRedoSteps = curRedo;
}

namespace {

QString opsText(const char* value)
{
    return QString::fromUtf8(value);
}

void replaceBlockRange(QTextDocument* doc,
                       int startBlock,
                       int endBlock,
                       const QStringList& replacementLines,
                       QTextCursor* outCursor)
{
    const int totalBlocks = doc->blockCount();
    const QTextBlock sb = doc->findBlockByNumber(startBlock);
    const QTextBlock eb = doc->findBlockByNumber(endBlock);
    QTextCursor cur(doc);
    cur.beginEditBlock();
    cur.setPosition(sb.position());
    if (replacementLines.isEmpty()) {
        if (endBlock + 1 < totalBlocks) {
            cur.setPosition(doc->findBlockByNumber(endBlock + 1).position(),
                            QTextCursor::KeepAnchor);
        } else if (startBlock > 0) {
            const QTextBlock prev = doc->findBlockByNumber(startBlock - 1);
            cur.setPosition(prev.position() + prev.length() - 1);
            cur.setPosition(eb.position() + eb.length() - 1, QTextCursor::KeepAnchor);
        } else {
            cur.setPosition(eb.position() + eb.length() - 1, QTextCursor::KeepAnchor);
        }
        cur.removeSelectedText();
    } else {
        cur.setPosition(eb.position() + eb.length() - 1, QTextCursor::KeepAnchor);
        cur.insertText(replacementLines.join(QLatin1Char('\n')));
    }
    cur.endEditBlock();
    if (outCursor) *outCursor = cur;
}

} // namespace

bool TextAlignController::adoptHunk(int firstDiffRow,
                                    int lastDiffRow,
                                    const QVector<textcompare::TextDifference>& diffs,
                                    const QVector<int>& diffBlocksA,
                                    const QVector<int>& diffBlocksB,
                                    bool leftToRight)
{
    if (!leftPreview_ || !rightPreview_
        || firstDiffRow < 0 || lastDiffRow < firstDiffRow || lastDiffRow >= diffs.size()) {
        return false;
    }

    const bool targetSide = leftToRight;
    TextPreviewEdit* source = editorFor(!targetSide);
    TextPreviewEdit* target = editorFor(targetSide);
    QTextDocument* srcDoc = source->document();
    QTextDocument* tgtDoc = target->document();
    const int tgtBlockCount = tgtDoc->blockCount();

    if (alignMap_.isValid() && alignMap_.isAligned()
        && alignMap_.sideRowCount(false) == leftPreview_->document()->blockCount()
        && alignMap_.sideRowCount(true) == rightPreview_->document()->blockCount()) {
        const QVector<int>& srcBlocks = targetSide ? diffBlocksA : diffBlocksB;
        const QVector<int>& tgtBlocks = targetSide ? diffBlocksB : diffBlocksA;
        int vFirst = -1;
        int vLast = -1;
        QStringList srcLines;
        for (int i = firstDiffRow; i <= lastDiffRow; ++i) {
            const int sb = srcBlocks.value(i, -1);
            const int tb = tgtBlocks.value(i, -1);
            if (tb >= 0) {
                if (vFirst < 0) vFirst = tb;
                vLast = tb;
            }
            if (sb >= 0 && sb < srcDoc->blockCount() && !alignMap_.isPlaceholder(!targetSide, sb)) {
                srcLines.append(srcDoc->findBlockByNumber(sb).text());
            }
        }
        if (vFirst < 0 || vLast < vFirst || vLast >= tgtBlockCount) {
            return false;
        }

        const int sectionRows = vLast - vFirst + 1;
        SideHistory& hist = history_[targetSide ? 1 : 0];
        hist.undoStepLines.insert(tgtDoc->availableUndoSteps(), alignMap_.sourceLines(targetSide));

        suppressTracking_ = true;
        QTextCursor cur;
        replaceBlockRange(tgtDoc, vFirst, vLast, srcLines, &cur);

        QVector<quint64> updated = alignMap_.sourceLines(targetSide);
        const int newCount = tgtDoc->blockCount();
        if (srcLines.isEmpty()) {
            const int removed = tgtBlockCount - newCount;
            if (removed > 0 && vFirst < updated.size()) {
                updated.remove(vFirst, (std::min)(removed, static_cast<int>(updated.size()) - vFirst));
            } else if (newCount == 1 && updated.size() == 1) {
                updated[0] = 1;
            }
        } else if (srcLines.size() == sectionRows) {
            for (int r = vFirst; r <= vLast && r < updated.size(); ++r) updated[r] = 1;
        } else if (vFirst <= updated.size()) {
            updated.remove(vFirst, (std::min)(sectionRows, static_cast<int>(updated.size()) - vFirst));
            updated.insert(vFirst, srcLines.size(), 1);
        }
        if (updated.size() != newCount) updated = buildLinearLines(newCount);
        alignMap_.setSideSourceLines(targetSide, updated);
        target->setSourceLines(alignMap_.sourceLines(targetSide));

        const int afterSteps = tgtDoc->availableUndoSteps();
        pruneRedoMapEntries(hist.undoStepLines, afterSteps);
        hist.undoStepLines.insert(afterSteps, alignMap_.sourceLines(targetSide));
        hist.lastUndoSteps = afterSteps;
        hist.lastRedoSteps = tgtDoc->availableRedoSteps();
        adjustingCursor_ = true;
        target->setTextCursor(cur);
        adjustingCursor_ = false;
        suppressTracking_ = false;
        return true;
    }

    // Fallback unaligned path (e.g. Unaligned mode or maxDifferencesReached)
    QVector<quint64> srcLineNums;
    QStringList fallbackSrcLines;
    quint64 tgtStart = 0;
    quint64 tgtEnd = 0;
    quint64 srcStart = 0;
    quint64 explicitInsertAt = 0;
    for (int i = firstDiffRow; i <= lastDiffRow; ++i) {
        const textcompare::TextDifference& d = diffs.at(i);
        const quint64 sLine = leftToRight ? d.lineA : d.lineB;
        const quint64 tLine = leftToRight ? d.lineB : d.lineA;
        const quint64 insLine = leftToRight ? d.insertionLineB : d.insertionLineA;
        if (sLine > 0) {
            if (srcStart == 0) srcStart = sLine;
            srcLineNums.append(sLine);
            fallbackSrcLines.append(leftToRight ? d.textA : d.textB);
        }
        if (tLine > 0) {
            if (tgtStart == 0) tgtStart = tLine;
            tgtEnd = tLine;
        }
        if (explicitInsertAt == 0 && insLine > 0) explicitInsertAt = insLine;
    }
    quint64 insertAt = tgtStart;
    if (insertAt == 0) {
        if (explicitInsertAt > 0) {
            insertAt = explicitInsertAt;
        } else {
            for (int i = firstDiffRow - 1; i >= 0; --i) {
                const quint64 prevT = leftToRight ? diffs.at(i).lineB : diffs.at(i).lineA;
                if (prevT > 0) { insertAt = prevT + 1; break; }
            }
            if (insertAt == 0) insertAt = (std::max)(quint64(1), srcStart);
        }
    }

    QStringList srcLines;
    srcLines.reserve(srcLineNums.size());
    const int srcBlockCount = srcDoc->blockCount();
    for (int i = 0; i < srcLineNums.size(); ++i) {
        const quint64 ln = srcLineNums.at(i);
        if (ln >= 1 && ln <= static_cast<quint64>(srcBlockCount)) {
            srcLines.append(srcDoc->findBlockByNumber(static_cast<int>(ln - 1)).text());
        } else {
            srcLines.append(fallbackSrcLines.at(i));
        }
    }

    suppressTracking_ = true;
    QTextCursor cur(tgtDoc);
    if (tgtStart > 0 && tgtEnd >= tgtStart) {
        const int sIdx = qBound(0, static_cast<int>(tgtStart - 1), tgtBlockCount - 1);
        const int eIdx = qBound(sIdx, static_cast<int>(tgtEnd - 1), tgtBlockCount - 1);
        replaceBlockRange(tgtDoc, sIdx, eIdx, srcLines, &cur);
    } else if (!srcLines.isEmpty()) {
        cur.beginEditBlock();
        const int insIdx = qBound(0, static_cast<int>(insertAt - 1), tgtBlockCount);
        if (insIdx < tgtBlockCount) {
            cur.setPosition(tgtDoc->findBlockByNumber(insIdx).position());
            cur.insertText(srcLines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
        } else {
            cur.movePosition(QTextCursor::End);
            if (!tgtDoc->isEmpty() && !tgtDoc->toPlainText().endsWith(QLatin1Char('\n'))) {
                cur.insertText(QStringLiteral("\n"));
            }
            cur.insertText(srcLines.join(QLatin1Char('\n')));
        }
        cur.endEditBlock();
    }
    alignMap_.setSideSourceLines(targetSide, buildLinearLines(tgtDoc->blockCount()));
    target->setSourceLines(alignMap_.sourceLines(targetSide));
    SideHistory& hist = history_[targetSide ? 1 : 0];
    const int steps = tgtDoc->availableUndoSteps();
    pruneRedoMapEntries(hist.undoStepLines, steps);
    hist.undoStepLines.insert(steps, alignMap_.sourceLines(targetSide));
    hist.lastUndoSteps = steps;
    hist.lastRedoSteps = tgtDoc->availableRedoSteps();
    target->setTextCursor(cur);
    suppressTracking_ = false;
    return true;
}

int TextAlignController::copySelectedLines(bool leftToRight)
{
    const bool targetSide = leftToRight;
    TextPreviewEdit* source = editorFor(!targetSide);
    TextPreviewEdit* target = editorFor(targetSide);
    if (!source || !target) return -1;

    const QTextCursor srcCur = source->textCursor();
    const int selStart = srcCur.selectionStart();
    const int selEnd = srcCur.selectionEnd();
    const int startBlock = source->document()->findBlock(selStart).blockNumber();
    int endBlock = source->document()->findBlock(selEnd).blockNumber();
    if (selEnd > selStart && endBlock > startBlock
        && source->document()->findBlockByNumber(endBlock).position() == selEnd) {
        --endBlock;
    }
    if (startBlock < 0 || endBlock < startBlock) return -1;

    QStringList chosenLines;
    for (int b = startBlock; b <= endBlock; ++b) {
        if (source->sourceLineAt(b) > 0) {
            chosenLines.append(source->document()->findBlockByNumber(b).text());
        }
    }
    QTextDocument* tgtDoc = target->document();
    const int tgtCount = tgtDoc->blockCount();
    if (startBlock >= tgtCount && chosenLines.isEmpty()) return -1;

    const int tgtStart = qBound(0, startBlock, tgtCount - 1);
    const int tgtEnd = qBound(tgtStart, endBlock, tgtCount - 1);
    const int span = tgtEnd - tgtStart + 1;

    SideHistory& hist = history_[targetSide ? 1 : 0];
    hist.undoStepLines.insert(tgtDoc->availableUndoSteps(), alignMap_.sourceLines(targetSide));

    suppressTracking_ = true;
    QTextCursor cur;
    replaceBlockRange(tgtDoc, tgtStart, tgtEnd, chosenLines, &cur);

    QVector<quint64> lines = alignMap_.sourceLines(targetSide);
    const int newCount = tgtDoc->blockCount();
    if (chosenLines.isEmpty()) {
        const int removed = tgtCount - newCount;
        if (removed > 0 && tgtStart < lines.size()) {
            lines.remove(tgtStart, (std::min)(removed, static_cast<int>(lines.size()) - tgtStart));
        }
    } else if (chosenLines.size() == span && tgtEnd < lines.size()) {
        for (int r = tgtStart; r <= tgtEnd; ++r) lines[r] = 1;
    } else if (tgtStart <= lines.size()) {
        lines.remove(tgtStart, (std::min)(span, static_cast<int>(lines.size()) - tgtStart));
        lines.insert(tgtStart, chosenLines.size(), 1);
    }
    if (lines.size() != newCount) lines = buildLinearLines(newCount);
    alignMap_.setSideSourceLines(targetSide, lines);
    target->setSourceLines(alignMap_.sourceLines(targetSide));
    const int afterSteps = tgtDoc->availableUndoSteps();
    pruneRedoMapEntries(hist.undoStepLines, afterSteps);
    hist.undoStepLines.insert(afterSteps, alignMap_.sourceLines(targetSide));
    hist.lastUndoSteps = afterSteps;
    hist.lastRedoSteps = tgtDoc->availableRedoSteps();
    target->setTextCursor(cur);
    suppressTracking_ = false;
    return chosenLines.size();
}

void TextAlignController::onCursorPositionChanged(bool rightSide)
{
    if (!active_ || suppressTracking_ || adjustingCursor_) return;
    ensureCursorOffPlaceholder(rightSide, history_[rightSide ? 1 : 0].lastNavDirection);
    history_[rightSide ? 1 : 0].lastNavDirection = 0;
}

void TextAlignController::ensureCursorOffPlaceholder(bool rightSide, int preferredDirection)
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!editor || !alignMap_.isValid() || !alignMap_.isAligned()) return;
    QTextCursor cur = editor->textCursor();
    if (cur.hasSelection()) return;
    const int blockNum = cur.blockNumber();
    if (!alignMap_.isPlaceholder(rightSide, blockNum)) return;

    const int targetRow = alignMap_.nearestRealVisualRow(rightSide, blockNum, preferredDirection);
    if (targetRow < 0 || targetRow == blockNum || targetRow >= editor->document()->blockCount()) {
        return;
    }
    const QTextBlock targetBlock = editor->document()->findBlockByNumber(targetRow);
    if (!targetBlock.isValid()) return;
    QTextCursor moved(targetBlock);
    if (preferredDirection < 0) {
        moved.movePosition(QTextCursor::EndOfBlock);
    } else {
        const int col = qBound(0, cur.positionInBlock(), targetBlock.text().size());
        moved.setPosition(targetBlock.position() + col);
    }
    adjustingCursor_ = true;
    editor->setTextCursor(moved);
    adjustingCursor_ = false;
}

bool TextAlignController::isRowProtected(bool rightSide, int blockNumber) const
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!editor) return false;
    if (alignMap_.isValid() && alignMap_.isPlaceholder(rightSide, blockNumber)) return true;
    if (editor->foldedCount(blockNumber) > 0) return true;
    const QTextBlock blk = editor->document()->findBlockByNumber(blockNumber);
    return blk.isValid() && !blk.isVisible();
}

bool TextAlignController::selectionTouchesProtected(bool rightSide,
                                                    const QTextCursor& cursor) const
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!editor) return false;
    QTextDocument* doc = editor->document();
    const int startPos = cursor.selectionStart();
    const int endPos = cursor.selectionEnd() > startPos ? cursor.selectionEnd() - 1 : startPos;
    const int startBlk = doc->findBlock(startPos).blockNumber();
    const int endBlk = doc->findBlock(endPos).blockNumber();
    for (int b = startBlk; b <= endBlk; ++b) {
        if (isRowProtected(rightSide, b)) return true;
    }
    return false;
}

void TextAlignController::copyRealSelectionToClipboard(bool rightSide)
{
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!editor) return;
    const QTextCursor cur = editor->textCursor();
    if (!cur.hasSelection()) return;
    QTextDocument* doc = editor->document();
    const int startPos = cur.selectionStart();
    const int endPos = cur.selectionEnd();
    const int startBlk = doc->findBlock(startPos).blockNumber();
    const int endBlk = doc->findBlock(endPos).blockNumber();
    QStringList parts;
    for (int b = startBlk; b <= endBlk; ++b) {
        if (alignMap_.isValid() && alignMap_.isPlaceholder(rightSide, b)) continue;
        const QTextBlock blk = doc->findBlockByNumber(b);
        if (!blk.isValid()) continue;
        const int from = (b == startBlk) ? (startPos - blk.position()) : 0;
        const int to = (b == endBlk) ? (endPos - blk.position()) : blk.text().size();
        const int clampedFrom = qBound(0, from, blk.text().size());
        const int clampedTo = qBound(clampedFrom, to, blk.text().size());
        parts.append(blk.text().mid(clampedFrom, clampedTo - clampedFrom));
    }
    if (QClipboard* clip = QApplication::clipboard()) {
        clip->setText(parts.join(QLatin1Char('\n')));
    }
}

bool TextAlignController::eventFilter(QObject* watched, QEvent* event)
{
    if (!active_ || !event) return false;
    const bool isLeft = (watched == leftPreview_
                         || (leftPreview_ && watched == leftPreview_->viewport()));
    const bool isRight = (watched == rightPreview_
                          || (rightPreview_ && watched == rightPreview_->viewport()));
    if (!isLeft && !isRight) return false;
    const bool rightSide = isRight;
    TextPreviewEdit* editor = editorFor(rightSide);
    if (!editor) return false;

    if (event->type() == QEvent::MouseButtonPress) {
        history_[rightSide ? 1 : 0].lastNavDirection = 0;
        return false;
    }
    if (event->type() != QEvent::KeyPress) return false;

    auto* keyEvent = static_cast<QKeyEvent*>(event);
    const int key = keyEvent->key();

    if (keyEvent->matches(QKeySequence::Undo)) {
        undo(rightSide);
        return true;
    }
    if (keyEvent->matches(QKeySequence::Redo)) {
        redo(rightSide);
        return true;
    }

    if (key == Qt::Key_Up || key == Qt::Key_PageUp || key == Qt::Key_Left) {
        history_[rightSide ? 1 : 0].lastNavDirection = -1;
        return false;
    }
    if (key == Qt::Key_Down || key == Qt::Key_PageDown || key == Qt::Key_Right) {
        history_[rightSide ? 1 : 0].lastNavDirection = +1;
        return false;
    }

    const QTextCursor cur = editor->textCursor();
    if (keyEvent->matches(QKeySequence::Copy)) {
        if (cur.hasSelection() && selectionTouchesProtected(rightSide, cur)) {
            copyRealSelectionToClipboard(rightSide);
            return true;
        }
        return false;
    }
    if (keyEvent->matches(QKeySequence::Cut)) {
        if (cur.hasSelection() && selectionTouchesProtected(rightSide, cur)) {
            copyRealSelectionToClipboard(rightSide);
            emit statusHint(opsText("选区包含对齐占位行或折叠区域，无法直接剪切；已复制实际代码内容。"));
            return true;
        }
        return false;
    }
    if (keyEvent->matches(QKeySequence::Paste)) {
        if (selectionTouchesProtected(rightSide, cur)) {
            emit statusHint(opsText("对齐占位行与折叠摘要不可直接粘贴；请定位到实际代码行。"));
            return true;
        }
        return false;
    }

    if (key == Qt::Key_Backspace) {
        if (selectionTouchesProtected(rightSide, cur)) {
            emit statusHint(opsText("选区包含对齐占位行，无法跨占位行删除。"));
            return true;
        }
        if (!cur.hasSelection() && cur.positionInBlock() == 0 && cur.blockNumber() > 0
            && isRowProtected(rightSide, cur.blockNumber() - 1)) {
            emit statusHint(opsText("上方为对齐占位行或折叠区域，已阻止跨行退格合并。"));
            return true;
        }
        return false;
    }
    if (key == Qt::Key_Delete) {
        if (selectionTouchesProtected(rightSide, cur)) {
            emit statusHint(opsText("选区包含对齐占位行，无法跨占位行删除。"));
            return true;
        }
        if (!cur.hasSelection() && cur.atBlockEnd()
            && cur.blockNumber() + 1 < editor->document()->blockCount()
            && isRowProtected(rightSide, cur.blockNumber() + 1)) {
            emit statusHint(opsText("下方为对齐占位行或折叠区域，已阻止跨行删除合并。"));
            return true;
        }
        return false;
    }

    const Qt::KeyboardModifiers mods = keyEvent->modifiers();
    const bool isCommand = (mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) != 0;
    const bool isEditKey = key == Qt::Key_Return || key == Qt::Key_Enter
        || key == Qt::Key_Tab || key == Qt::Key_Backtab
        || (!isCommand && !keyEvent->text().isEmpty() && keyEvent->text().at(0).isPrint());
    if (isEditKey && selectionTouchesProtected(rightSide, cur)) {
        emit statusHint(opsText("对齐占位行仅供对齐显示，不可直接输入；请在实际代码行编辑或采纳差异。"));
        return true;
    }
    return false;
}
