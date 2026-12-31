#include "textaligncontroller.h"
#include "apptheme_tokens.h"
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

} // namespace

QVector<quint64> TextAlignController::buildLinearLines(int blockCount)
{
    QVector<quint64> lines;
    lines.reserve(blockCount);
    for (int i = 1; i <= blockCount; ++i) {
        lines.append(static_cast<quint64>(i));
    }
    return lines;
}

void TextAlignController::pruneRedoMapEntries(QHash<int, QVector<quint64>>& map, int keepUpToStep)
{
    for (auto it = map.begin(); it != map.end();) {
        if (it.key() > keepUpToStep) {
            it = map.erase(it);
        } else {
            ++it;
        }
    }
}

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
    int visF = 0, visL = limit - 1;
    if (editor->visibleBlockRange(&visF, &visL)) {
        visF = (std::max)(0, visF - 24);
        visL = (std::min)(limit - 1, visL + 24);
    } else {
        visF = 0;
        visL = limit - 1;
    }
    const QBrush hatchBrush = apptheme::missingHatchBrush(dark);
    for (int b = visF; b <= visL; ++b) {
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
    constexpr qint64 kMaxFallbackSnapshotBytes = 64ll * 1024ll * 1024ll;
    auto totalSnapshotBytes = [&h]() -> qint64 {
        qint64 bytes = 0;
        for (const QString& snap : h.realSnapshots) {
            bytes += static_cast<qint64>(snap.size()) * 2;
        }
        return bytes;
    };
    while (h.realSnapshots.size() > 1
           && (h.realSnapshots.size() > kMaxFallbackSnapshots
               || totalSnapshotBytes() > kMaxFallbackSnapshotBytes)) {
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
    if (!leftPreview_ || !rightPreview_) return {};
    return applyCompareResultFromTexts(
        realText(false), realText(true), result, allowPlaceholders, forceRebuildDocs, resetUndo);
}

TextAlignController::RecompareOutput TextAlignController::applyCompareResultFromTexts(
    const QString& realLeftInput,
    const QString& realRightInput,
    const textcompare::TextCompareResult& result,
    bool allowPlaceholders,
    bool forceRebuildDocs,
    bool resetUndo)
{
    RecompareOutput out;
    if (!leftPreview_ || !rightPreview_) return out;

    const auto normalizeLf = [](const QString& s) -> QString {
        if (!s.contains(QLatin1Char('\r'))) return s;
        QString outText;
        outText.reserve(s.size());
        for (qsizetype i = 0; i < s.size(); ++i) {
            if (s.at(i) == QLatin1Char('\r')) {
                if (i + 1 < s.size() && s.at(i + 1) == QLatin1Char('\n')) ++i;
                outText.append(QLatin1Char('\n'));
            } else {
                outText.append(s.at(i));
            }
        }
        return outText;
    };
    const QString realLeft = normalizeLf(realLeftInput);
    const QString realRight = normalizeLf(realRightInput);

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

