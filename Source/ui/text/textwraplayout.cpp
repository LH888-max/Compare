#include "textwraplayout.h"

#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextDocument>
#include <QTextLayout>

#include <algorithm>

SyncedWrapLayout::SyncedWrapLayout(QTextDocument* document)
    : QPlainTextDocumentLayout(document)
{
}

void SyncedWrapLayout::setWrapSyncEnabled(bool enabled)
{
    if (wrapSyncEnabled_ == enabled && extraLines_.isEmpty() && prefixVisualLines_.isEmpty()) {
        return;
    }
    wrapSyncEnabled_ = enabled;
    if (!enabled) {
        extraLines_.clear();
        prefixVisualLines_.clear();
        totalVisualLines_ = 0;
    }
    requestUpdate();
    emit documentSizeChanged(documentSize());
}

void SyncedWrapLayout::setExtraLines(const QVector<int>& extraLines,
                                     const QVector<int>& prefixVisualLines)
{
    const int nextTotal = prefixVisualLines.isEmpty() ? 0 : prefixVisualLines.last();
    if (extraLines_ == extraLines && prefixVisualLines_ == prefixVisualLines
        && totalVisualLines_ == nextTotal) {
        return;
    }
    extraLines_ = extraLines;
    prefixVisualLines_ = prefixVisualLines;
    totalVisualLines_ = nextTotal;
    requestUpdate();
    emit documentSizeChanged(documentSize());
}

QSizeF SyncedWrapLayout::documentSize() const
{
    QSizeF sz = QPlainTextDocumentLayout::documentSize();
    if (wrapSyncEnabled_ && totalVisualLines_ > 0) {
        sz.setHeight(static_cast<qreal>(totalVisualLines_));
    }
    return sz;
}

int SyncedWrapLayout::visualLineForBlock(int blockNumber) const
{
    if (blockNumber <= 0) return 0;
    if (!prefixVisualLines_.isEmpty()) {
        const int idx = (std::min)(blockNumber, static_cast<int>(prefixVisualLines_.size()) - 1);
        return prefixVisualLines_.at(idx);
    }
    return -1;
}

int SyncedWrapLayout::blockForVisualLine(int visualLine, int* subLineOut) const
{
    if (prefixVisualLines_.size() < 2 || visualLine <= 0) {
        if (subLineOut) *subLineOut = 0;
        return 0;
    }
    auto it = std::upper_bound(prefixVisualLines_.cbegin(), prefixVisualLines_.cend(), visualLine);
    int blk = static_cast<int>(it - prefixVisualLines_.cbegin()) - 1;
    const int maxBlk = static_cast<int>(prefixVisualLines_.size()) - 2;
    blk = qBound(0, blk, (std::max)(0, maxBlk));
    if (subLineOut) {
        *subLineOut = (std::max)(0, visualLine - prefixVisualLines_.at(blk));
    }
    return blk;
}

int SyncedWrapLayout::extraLinesForBlock(int blockNumber) const
{
    if (!wrapSyncEnabled_ || blockNumber < 0 || blockNumber >= extraLines_.size()) {
        return 0;
    }
    return extraLines_.at(blockNumber);
}

QRectF SyncedWrapLayout::blockBoundingRect(const QTextBlock& block) const
{
    QRectF rect = QPlainTextDocumentLayout::blockBoundingRect(block);
    if (!wrapSyncEnabled_ || !block.isValid() || !block.isVisible()) {
        return rect;
    }
    const int extra = extraLinesForBlock(block.blockNumber());
    if (extra > 0 && rect.height() > 0.0) {
        const int naturalLines = (block.layout() && block.layout()->lineCount() > 0)
            ? block.layout()->lineCount()
            : 1;
        const qreal singleLineH = rect.height() / static_cast<qreal>(naturalLines);
        rect.setHeight(rect.height() + static_cast<qreal>(extra) * singleLineH);
    }
    return rect;
}

namespace textwrap {

int wrappedLineCountForBlock(QPlainTextEdit* editor,
                             const QTextBlock& block,
                             qreal availableWidth,
                             qreal avgCharWidth)
{
    if (!block.isValid() || !block.isVisible()) {
        return 0;
    }
    if (auto* ptLayout = qobject_cast<QPlainTextDocumentLayout*>(
            editor ? editor->document()->documentLayout() : nullptr)) {
        ptLayout->ensureBlockLayout(block);
        if (QTextLayout* layout = block.layout()) {
            if (layout->lineCount() > 0) {
                return layout->lineCount();
            }
        }
    }
    if (availableWidth <= 8.0 || avgCharWidth <= 0.5) {
        return 1;
    }
    const int textLen = block.text().size();
    if (textLen <= 0) return 1;
    const int charsPerLine = (std::max)(1, static_cast<int>(availableWidth / avgCharWidth));
    return (std::max)(1, (textLen + charsPerLine - 1) / charsPerLine);
}

void synchronizeWrappedPair(QPlainTextEdit* left,
                            QPlainTextEdit* right,
                            bool wrapEnabled)
{
    if (!left || !right) return;
    auto* leftLayout = dynamic_cast<SyncedWrapLayout*>(left->document()->documentLayout());
    auto* rightLayout = dynamic_cast<SyncedWrapLayout*>(right->document()->documentLayout());
    if (!leftLayout || !rightLayout) return;

    if (!wrapEnabled) {
        if (!leftLayout->isWrapSyncEnabled() && !rightLayout->isWrapSyncEnabled()) {
            return;
        }
        for (QPlainTextEdit* ed : {left, right}) {
            QTextBlock blk = ed->document()->firstBlock();
            while (blk.isValid()) {
                blk.setLineCount(blk.isVisible() ? 1 : 0);
                blk = blk.next();
            }
        }
        leftLayout->setWrapSyncEnabled(false);
        rightLayout->setWrapSyncEnabled(false);
        left->viewport()->update();
        right->viewport()->update();
        return;
    }

    const int leftBlocks = left->document()->blockCount();
    const int rightBlocks = right->document()->blockCount();
    const int pairedCount = (std::min)(leftBlocks, rightBlocks);
    constexpr int kMaxSyncedBlocks = 20000;
    const int limit = (std::min)(pairedCount, kMaxSyncedBlocks);

    QVector<int> extraLeft(leftBlocks, 0);
    QVector<int> extraRight(rightBlocks, 0);
    QVector<int> prefixLeft(leftBlocks + 1, 0);
    QVector<int> prefixRight(rightBlocks + 1, 0);
    const qreal leftW = (std::max)(16.0, static_cast<qreal>(left->viewport()->width()) - 8.0);
    const qreal rightW = (std::max)(16.0, static_cast<qreal>(right->viewport()->width()) - 8.0);
    const qreal avgW = (std::max)(1.0, static_cast<qreal>(left->fontMetrics().horizontalAdvance(QLatin1Char('M'))));
    const int charsPerLineL = (std::max)(1, static_cast<int>(leftW / avgW));
    const int charsPerLineR = (std::max)(1, static_cast<int>(rightW / avgW));

    // Viewport-lazy wrap sync: shape exact QTextLayout only within the visible window + buffer
    // for large documents (>600 blocks), using fast O(1) width estimation outside the viewport.
    constexpr int kExactLayoutFullThreshold = 600;
    int exactStart = 0;
    int exactEnd = limit;
    if (limit > kExactLayoutFullThreshold) {
        int anchorBlock = 0;
        if (const QScrollBar* sb = left->verticalScrollBar()) {
            const int mapped = leftLayout->blockForVisualLine(sb->value());
            anchorBlock = (mapped >= 0) ? mapped : qBound(0, sb->value(), (std::max)(0, limit - 1));
        }
        const int lineH = (std::max)(1, left->fontMetrics().lineSpacing());
        const int visRows = (std::max)(24, left->viewport()->height() / lineH + 16);
        exactStart = (std::max)(0, anchorBlock - 64);
        exactEnd = (std::min)(limit, anchorBlock + visRows + 128);
    }
    const auto fastEstimateLines = [](const QTextBlock& blk, int charsPerLine) -> int {
        const int len = (std::max)(0, blk.length() - 1);
        return len <= charsPerLine ? 1 : (len + charsPerLine - 1) / charsPerLine;
    };

    QTextBlock bL = left->document()->firstBlock();
    QTextBlock bR = right->document()->firstBlock();
    int accL = 0;
    int accR = 0;
    for (int i = 0; i < limit && bL.isValid() && bR.isValid(); ++i) {
        prefixLeft[i] = accL;
        prefixRight[i] = accR;
        if (bL.isVisible() && bR.isVisible()) {
            const bool exact = (i >= exactStart && i < exactEnd);
            const int linesL = exact
                ? wrappedLineCountForBlock(left, bL, leftW, avgW)
                : fastEstimateLines(bL, charsPerLineL);
            const int linesR = exact
                ? wrappedLineCountForBlock(right, bR, rightW, avgW)
                : fastEstimateLines(bR, charsPerLineR);
            const int target = (std::max)(linesL, linesR);
            extraLeft[i] = (std::max)(0, target - linesL);
            extraRight[i] = (std::max)(0, target - linesR);
            bL.setLineCount(target);
            bR.setLineCount(target);
            accL += target;
            accR += target;
        }
        bL = bL.next();
        bR = bR.next();
    }
    for (int i = limit; i < leftBlocks && bL.isValid(); ++i, bL = bL.next()) {
        prefixLeft[i] = accL;
        if (bL.isVisible()) accL += (std::max)(1, bL.lineCount());
    }
    prefixLeft[leftBlocks] = accL;
    for (int i = limit; i < rightBlocks && bR.isValid(); ++i, bR = bR.next()) {
        prefixRight[i] = accR;
        if (bR.isVisible()) accR += (std::max)(1, bR.lineCount());
    }
    prefixRight[rightBlocks] = accR;

    leftLayout->setWrapSyncEnabled(true);
    rightLayout->setWrapSyncEnabled(true);
    leftLayout->setExtraLines(extraLeft, prefixLeft);
    rightLayout->setExtraLines(extraRight, prefixRight);
    left->document()->markContentsDirty(0, 0);
    right->document()->markContentsDirty(0, 0);
    left->viewport()->update();
    right->viewport()->update();
}

int scrollValueForBlock(const QPlainTextEdit* editor, int targetBlock)
{
    if (!editor || targetBlock <= 0) return 0;
    if (auto* synced = dynamic_cast<SyncedWrapLayout*>(editor->document()->documentLayout())) {
        const int cached = synced->visualLineForBlock(targetBlock);
        if (cached >= 0) {
            if (const QScrollBar* sb = editor->verticalScrollBar()) {
                return qBound(0, cached, sb->maximum());
            }
            return cached;
        }
    }
    int visualLine = 0;
    QTextBlock blk = editor->document()->firstBlock();
    int idx = 0;
    while (blk.isValid() && idx < targetBlock) {
        if (blk.isVisible()) {
            visualLine += (std::max)(1, blk.lineCount());
        }
        blk = blk.next();
        ++idx;
    }
    if (const QScrollBar* sb = editor->verticalScrollBar()) {
        return qBound(0, visualLine, sb->maximum());
    }
    return visualLine;
}

} // namespace textwrap
