#ifndef TEXTWRAPLAYOUT_H
#define TEXTWRAPLAYOUT_H

#include <QPlainTextDocumentLayout>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QVector>

#include <algorithm>

class SyncedWrapLayout : public QPlainTextDocumentLayout {
public:
    explicit SyncedWrapLayout(QTextDocument* document)
        : QPlainTextDocumentLayout(document)
    {
    }

    void setWrapSyncEnabled(bool enabled)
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

    void setExtraLines(const QVector<int>& extraLines, const QVector<int>& prefixVisualLines)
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

    QSizeF documentSize() const override
    {
        QSizeF sz = QPlainTextDocumentLayout::documentSize();
        if (wrapSyncEnabled_ && totalVisualLines_ > 0) {
            sz.setHeight(static_cast<qreal>(totalVisualLines_));
        }
        return sz;
    }

    int visualLineForBlock(int blockNumber) const
    {
        if (blockNumber <= 0) return 0;
        if (!prefixVisualLines_.isEmpty()) {
            const int idx = (std::min)(blockNumber, static_cast<int>(prefixVisualLines_.size()) - 1);
            return prefixVisualLines_.at(idx);
        }
        return -1;
    }

    int blockForVisualLine(int visualLine, int* subLineOut = nullptr) const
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

    int extraLinesForBlock(int blockNumber) const
    {
        if (!wrapSyncEnabled_ || blockNumber < 0 || blockNumber >= extraLines_.size()) {
            return 0;
        }
        return extraLines_.at(blockNumber);
    }

    QRectF blockBoundingRect(const QTextBlock& block) const override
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

private:
    QVector<int> extraLines_;
    QVector<int> prefixVisualLines_;
    int totalVisualLines_ = 0;
    bool wrapSyncEnabled_ = false;
};

namespace textwrap {

inline int wrappedLineCountForBlock(QPlainTextEdit* editor,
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

inline void synchronizeWrappedPair(QPlainTextEdit* left,
                                   QPlainTextEdit* right,
                                   bool wrapEnabled)
{
    if (!left || !right) return;
    auto* leftLayout = dynamic_cast<SyncedWrapLayout*>(left->document()->documentLayout());
    auto* rightLayout = dynamic_cast<SyncedWrapLayout*>(right->document()->documentLayout());
    if (!leftLayout || !rightLayout) return;

    if (!wrapEnabled) {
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

    QTextBlock bL = left->document()->firstBlock();
    QTextBlock bR = right->document()->firstBlock();
    int accL = 0;
    int accR = 0;
    for (int i = 0; i < limit && bL.isValid() && bR.isValid(); ++i) {
        prefixLeft[i] = accL;
        prefixRight[i] = accR;
        if (bL.isVisible() && bR.isVisible()) {
            const int linesL = wrappedLineCountForBlock(left, bL, leftW, avgW);
            const int linesR = wrappedLineCountForBlock(right, bR, rightW, avgW);
            const int target = (std::max)(linesL, linesR);
            extraLeft[i] = (std::max)(0, target - linesL);
            extraRight[i] = (std::max)(0, target - linesR);
            // Keep QTextBlock::lineCount() aligned with padded height so verticalScrollBar()->maximum()
            // and firstVisibleBlock() match identically on both panes down to the last block.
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

inline int scrollValueForBlock(const QPlainTextEdit* editor, int targetBlock)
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

#endif // TEXTWRAPLAYOUT_H
