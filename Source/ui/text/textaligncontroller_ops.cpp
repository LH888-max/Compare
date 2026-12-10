#include "textcomparedialog_internal.h"

#include <QKeyEvent>

namespace {

QString opsText(const char* value)
{
    return QString::fromUtf8(value);
}

QVector<quint64> makeLinearSourceLines(int blockCount)
{
    QVector<quint64> lines;
    lines.reserve(blockCount);
    for (int i = 1; i <= blockCount; ++i) {
        lines.append(static_cast<quint64>(i));
    }
    return lines;
}

void pruneRedoSteps(QHash<int, QVector<quint64>>& map, int keepUpToStep)
{
    for (auto it = map.begin(); it != map.end();) {
        if (it.key() > keepUpToStep) {
            it = map.erase(it);
        } else {
            ++it;
        }
    }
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
        if (updated.size() != newCount) updated = makeLinearSourceLines(newCount);
        alignMap_.setSideSourceLines(targetSide, updated);
        target->setSourceLines(alignMap_.sourceLines(targetSide));

        const int afterSteps = tgtDoc->availableUndoSteps();
        pruneRedoSteps(hist.undoStepLines, afterSteps);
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
    alignMap_.setSideSourceLines(targetSide, makeLinearSourceLines(tgtDoc->blockCount()));
    target->setSourceLines(alignMap_.sourceLines(targetSide));
    SideHistory& hist = history_[targetSide ? 1 : 0];
    const int steps = tgtDoc->availableUndoSteps();
    pruneRedoSteps(hist.undoStepLines, steps);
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
    if (lines.size() != newCount) lines = makeLinearSourceLines(newCount);
    alignMap_.setSideSourceLines(targetSide, lines);
    target->setSourceLines(alignMap_.sourceLines(targetSide));
    const int afterSteps = tgtDoc->availableUndoSteps();
    pruneRedoSteps(hist.undoStepLines, afterSteps);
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
