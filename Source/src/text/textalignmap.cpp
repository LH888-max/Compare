#include "textalignmap.h"

#include <algorithm>

namespace textcompare {

QStringList TextAlignMap::splitLines(const QString& text)
{
    QString normalized = text;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return normalized.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
}

void TextAlignMap::clear()
{
    leftLines_.clear();
    rightLines_.clear();
    diffBlocksA_.clear();
    diffBlocksB_.clear();
    rowDiffIndex_.clear();
    rowMinor_.clear();
    valid_ = false;
    aligned_ = false;
}

QVector<quint64>& TextAlignMap::sideLinesRef(bool rightSide)
{
    return rightSide ? rightLines_ : leftLines_;
}

const QVector<quint64>& TextAlignMap::sideLinesConst(bool rightSide) const
{
    return rightSide ? rightLines_ : leftLines_;
}

void TextAlignMap::renumberSide(bool rightSide)
{
    QVector<quint64>& lines = sideLinesRef(rightSide);
    quint64 nextLine = 1;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i) != 0) {
            lines[i] = nextLine++;
        }
    }
}

void TextAlignMap::rebuildRowDiffMetadata(const QVector<TextDifference>& diffs)
{
    const int count = rowCount();
    rowDiffIndex_.fill(-1, count);
    rowMinor_.fill(false, count);
    const int diffCount = (std::min)(static_cast<int>(diffs.size()),
                                     (std::min)(static_cast<int>(diffBlocksA_.size()),
                                                static_cast<int>(diffBlocksB_.size())));
    for (int i = 0; i < diffCount; ++i) {
        const int rowA = diffBlocksA_.at(i);
        const int rowB = diffBlocksB_.at(i);
        const int visualRow = rowA >= 0 ? rowA : rowB;
        if (visualRow >= 0 && visualRow < count) {
            rowDiffIndex_[visualRow] = i;
            rowMinor_[visualRow] = diffs.at(i).minor;
        }
    }
}

void TextAlignMap::removeDoublePlaceholderRows()
{
    if (leftLines_.size() != rightLines_.size()) {
        return;
    }
    int writeIdx = 0;
    QVector<int> oldToNew(leftLines_.size(), -1);
    for (int i = 0; i < leftLines_.size(); ++i) {
        if (leftLines_.at(i) == 0 && rightLines_.at(i) == 0) {
            continue;
        }
        oldToNew[i] = writeIdx;
        if (writeIdx != i) {
            leftLines_[writeIdx] = leftLines_.at(i);
            rightLines_[writeIdx] = rightLines_.at(i);
            if (i < rowDiffIndex_.size() && writeIdx < rowDiffIndex_.size()) {
                rowDiffIndex_[writeIdx] = rowDiffIndex_.at(i);
                rowMinor_[writeIdx] = rowMinor_.at(i);
            }
        }
        ++writeIdx;
    }
    if (writeIdx == leftLines_.size()) {
        return;
    }
    leftLines_.resize(writeIdx);
    rightLines_.resize(writeIdx);
    if (rowDiffIndex_.size() > writeIdx) {
        rowDiffIndex_.resize(writeIdx);
        rowMinor_.resize(writeIdx);
    }
    const auto remapBlocks = [&oldToNew](QVector<int>& blocks) {
        for (int& b : blocks) {
            if (b >= 0 && b < oldToNew.size()) {
                b = oldToNew.at(b);
            }
        }
    };
    remapBlocks(diffBlocksA_);
    remapBlocks(diffBlocksB_);
}

bool TextAlignMap::rebuild(quint64 leftLines,
                           quint64 rightLines,
                           const QVector<TextDifference>& diffs)
{
    clear();
    const quint64 reserveCount = (std::max)(leftLines, rightLines)
        + static_cast<quint64>(diffs.size());
    const int cappedReserve = static_cast<int>(
        (std::min)(reserveCount, quint64(1000000)));
    leftLines_.reserve(cappedReserve);
    rightLines_.reserve(cappedReserve);
    diffBlocksA_.reserve(diffs.size());
    diffBlocksB_.reserve(diffs.size());
    rowDiffIndex_.reserve(cappedReserve);
    rowMinor_.reserve(cappedReserve);

    quint64 indexA = 0;
    quint64 indexB = 0;

    const auto appendPair = [&](quint64 lineA, quint64 lineB, int diffIdx, bool minor) {
        leftLines_.append(lineA);
        rightLines_.append(lineB);
        rowDiffIndex_.append(diffIdx);
        rowMinor_.append(minor);
    };

    for (int i = 0; i < diffs.size(); ++i) {
        const TextDifference& diff = diffs.at(i);
        const quint64 lineA = diff.lineA != 0 ? diff.lineA : diff.insertionLineA;
        const quint64 lineB = diff.lineB != 0 ? diff.lineB : diff.insertionLineB;
        const quint64 targetA = lineA == 0 ? indexA : (lineA - 1);
        const quint64 targetB = lineB == 0 ? indexB : (lineB - 1);
        if (targetA < indexA || targetB < indexB
            || targetA > leftLines || targetB > rightLines) {
            clear();
            return false;
        }
        while (indexA < targetA && indexB < targetB) {
            appendPair(indexA + 1, indexB + 1, -1, false);
            ++indexA;
            ++indexB;
        }
        while (indexA < targetA) {
            appendPair(indexA + 1, 0, -1, false);
            ++indexA;
        }
        while (indexB < targetB) {
            appendPair(0, indexB + 1, -1, false);
            ++indexB;
        }

        const int visualRow = static_cast<int>(leftLines_.size());
        if (diff.kind == Modified) {
            if (indexA >= leftLines || indexB >= rightLines) {
                clear();
                return false;
            }
            appendPair(indexA + 1, indexB + 1, i, diff.minor);
            ++indexA;
            ++indexB;
        } else if (diff.kind == LeftOnly) {
            if (indexA >= leftLines) {
                clear();
                return false;
            }
            appendPair(indexA + 1, 0, i, diff.minor);
            ++indexA;
        } else {
            if (indexB >= rightLines) {
                clear();
                return false;
            }
            appendPair(0, indexB + 1, i, diff.minor);
            ++indexB;
        }
        diffBlocksA_.append(visualRow);
        diffBlocksB_.append(visualRow);
    }

    while (indexA < leftLines || indexB < rightLines) {
        const bool hasA = indexA < leftLines;
        const bool hasB = indexB < rightLines;
        appendPair(hasA ? (indexA + 1) : 0,
                   hasB ? (indexB + 1) : 0,
                   -1,
                   false);
        if (hasA) ++indexA;
        if (hasB) ++indexB;
    }

    valid_ = (leftLines_.size() == rightLines_.size())
        && (diffBlocksA_.size() == diffs.size())
        && (diffBlocksB_.size() == diffs.size());
    aligned_ = valid_;
    return valid_;
}

void TextAlignMap::rebuildLinear(quint64 leftLines,
                                 quint64 rightLines,
                                 const QVector<TextDifference>& diffs)
{
    clear();
    const int countA = static_cast<int>((std::min)(leftLines, quint64(INT_MAX)));
    const int countB = static_cast<int>((std::min)(rightLines, quint64(INT_MAX)));
    leftLines_.reserve(countA);
    rightLines_.reserve(countB);
    for (int i = 1; i <= countA; ++i) {
        leftLines_.append(static_cast<quint64>(i));
    }
    for (int i = 1; i <= countB; ++i) {
        rightLines_.append(static_cast<quint64>(i));
    }
    diffBlocksA_.resize(diffs.size());
    diffBlocksB_.resize(diffs.size());
    for (int i = 0; i < diffs.size(); ++i) {
        const TextDifference& d = diffs.at(i);
        const quint64 lineA = d.lineA != 0 ? d.lineA : d.insertionLineA;
        const quint64 lineB = d.lineB != 0 ? d.lineB : d.insertionLineB;
        diffBlocksA_[i] = lineA == 0 ? -1 : static_cast<int>(lineA - 1);
        diffBlocksB_[i] = lineB == 0 ? -1 : static_cast<int>(lineB - 1);
    }
    rebuildRowDiffMetadata(diffs);
    valid_ = true;
    aligned_ = false;
}

bool TextAlignMap::buildDisplayTexts(const QString& rawLeft,
                                     const QString& rawRight,
                                     const QVector<TextDifference>& diffs,
                                     QString* alignedLeftOut,
                                     QString* alignedRightOut)
{
    const QStringList srcA = splitLines(rawLeft);
    const QStringList srcB = splitLines(rawRight);
    if (!rebuild(static_cast<quint64>(srcA.size()),
                 static_cast<quint64>(srcB.size()),
                 diffs)) {
        return false;
    }
    QStringList dispA;
    QStringList dispB;
    dispA.reserve(leftLines_.size());
    dispB.reserve(rightLines_.size());
    for (int i = 0; i < leftLines_.size(); ++i) {
        const quint64 lnA = leftLines_.at(i);
        const quint64 lnB = rightLines_.at(i);
        dispA.append(lnA > 0 && lnA <= static_cast<quint64>(srcA.size())
                         ? srcA.at(static_cast<int>(lnA - 1))
                         : QString());
        dispB.append(lnB > 0 && lnB <= static_cast<quint64>(srcB.size())
                         ? srcB.at(static_cast<int>(lnB - 1))
                         : QString());
    }
    if (alignedLeftOut) *alignedLeftOut = dispA.join(QLatin1Char('\n'));
    if (alignedRightOut) *alignedRightOut = dispB.join(QLatin1Char('\n'));
    return true;
}

int TextAlignMap::rowCount() const
{
    return static_cast<int>((std::max)(leftLines_.size(), rightLines_.size()));
}

int TextAlignMap::sideRowCount(bool rightSide) const
{
    return static_cast<int>(sideLinesConst(rightSide).size());
}

AlignedRow TextAlignMap::rowAt(int visualRow) const
{
    AlignedRow row;
    if (visualRow < 0) return row;
    if (visualRow < leftLines_.size()) row.leftSourceLine = leftLines_.at(visualRow);
    if (visualRow < rightLines_.size()) row.rightSourceLine = rightLines_.at(visualRow);
    if (visualRow < rowDiffIndex_.size()) row.diffIndex = rowDiffIndex_.at(visualRow);
    if (visualRow < rowMinor_.size()) row.minor = rowMinor_.at(visualRow);
    return row;
}

bool TextAlignMap::isPlaceholder(bool rightSide, int visualRow) const
{
    const QVector<quint64>& lines = sideLinesConst(rightSide);
    return visualRow >= 0 && visualRow < lines.size() && lines.at(visualRow) == 0;
}

quint64 TextAlignMap::sourceLineAt(bool rightSide, int visualRow) const
{
    const QVector<quint64>& lines = sideLinesConst(rightSide);
    if (visualRow >= 0 && visualRow < lines.size()) {
        return lines.at(visualRow);
    }
    return 0;
}

int TextAlignMap::visualRowForSourceLine(bool rightSide, quint64 sourceLine) const
{
    if (sourceLine == 0) return -1;
    const QVector<quint64>& lines = sideLinesConst(rightSide);
    // Source lines are strictly increasing among non-zero entries; scan or binary search
    // over non-zero entries. Linear scan is cache-friendly and fast for < 2M lines.
    for (int i = 0; i < lines.size(); ++i) {
        const quint64 v = lines.at(i);
        if (v == sourceLine) return i;
        if (v > sourceLine) return -1;
    }
    return -1;
}

QVector<quint64> TextAlignMap::sourceLines(bool rightSide) const
{
    return sideLinesConst(rightSide);
}

void TextAlignMap::setSideSourceLines(bool rightSide, const QVector<quint64>& lines)
{
    sideLinesRef(rightSide) = lines;
    valid_ = true;
}

QVector<int> TextAlignMap::differenceVisualRows(bool rightSide) const
{
    return rightSide ? diffBlocksB_ : diffBlocksA_;
}

void TextAlignMap::setDifferenceVisualRows(const QVector<int>& blocksA,
                                           const QVector<int>& blocksB,
                                           const QVector<TextDifference>& diffs)
{
    diffBlocksA_ = blocksA;
    diffBlocksB_ = blocksB;
    rebuildRowDiffMetadata(diffs);
}

int TextAlignMap::nearestRealVisualRow(bool rightSide,
                                       int visualRow,
                                       int preferredDirection) const
{
    const QVector<quint64>& lines = sideLinesConst(rightSide);
    const int count = static_cast<int>(lines.size());
    if (count == 0) return -1;
    const int clamped = qBound(0, visualRow, count - 1);
    if (lines.at(clamped) != 0) return clamped;

    const auto searchDown = [&](int from) -> int {
        for (int i = from + 1; i < count; ++i) {
            if (lines.at(i) != 0) return i;
        }
        return -1;
    };
    const auto searchUp = [&](int from) -> int {
        for (int i = from - 1; i >= 0; --i) {
            if (lines.at(i) != 0) return i;
        }
        return -1;
    };

    if (preferredDirection > 0) {
        const int down = searchDown(clamped);
        return down >= 0 ? down : searchUp(clamped);
    }
    if (preferredDirection < 0) {
        const int up = searchUp(clamped);
        return up >= 0 ? up : searchDown(clamped);
    }
    const int up = searchUp(clamped);
    const int down = searchDown(clamped);
    if (up < 0) return down;
    if (down < 0) return up;
    return (clamped - up <= down - clamped) ? up : down;
}

bool TextAlignMap::hasRealLinesInRange(bool rightSide,
                                       int startVisualRow,
                                       int endVisualRow) const
{
    const QVector<quint64>& lines = sideLinesConst(rightSide);
    const int lo = (std::max)(0, startVisualRow);
    const int hi = (std::min)(static_cast<int>(lines.size()) - 1, endVisualRow);
    for (int i = lo; i <= hi; ++i) {
        if (lines.at(i) != 0) return true;
    }
    return false;
}

bool TextAlignMap::hasPlaceholderInRange(bool rightSide,
                                         int startVisualRow,
                                         int endVisualRow) const
{
    const QVector<quint64>& lines = sideLinesConst(rightSide);
    const int lo = (std::max)(0, startVisualRow);
    const int hi = (std::min)(static_cast<int>(lines.size()) - 1, endVisualRow);
    for (int i = lo; i <= hi; ++i) {
        if (lines.at(i) == 0) return true;
    }
    return false;
}

void TextAlignMap::insertGap(bool rightSide, int visualRow, int count)
{
    if (count <= 0 || visualRow < 0) return;
    QVector<quint64>& lines = sideLinesRef(rightSide);
    QVector<int>& blocks = rightSide ? diffBlocksB_ : diffBlocksA_;
    const int idx = (std::min)(visualRow, static_cast<int>(lines.size()));
    lines.insert(idx, count, 0);
    for (int& block : blocks) {
        if (block >= idx) block += count;
    }
}

void TextAlignMap::onSourceLinesEdited(bool rightSide, quint64 startLine, int lineDelta)
{
    if (lineDelta == 0) return;
    QVector<quint64>& edited = sideLinesRef(rightSide);
    QVector<quint64>& peer = sideLinesRef(!rightSide);
    const bool keepSymmetric = (edited.size() == peer.size());

    int visualRow = startLine > 0 ? visualRowForSourceLine(rightSide, startLine) : -1;
    if (visualRow < 0) {
        visualRow = static_cast<int>(edited.size());
    }

    if (lineDelta > 0) {
        const int insertAt = (std::min)(visualRow + 1, static_cast<int>(edited.size()));
        edited.insert(insertAt, lineDelta, 1);
        if (keepSymmetric) {
            peer.insert(insertAt, lineDelta, 0);
            if (rowDiffIndex_.size() >= insertAt) {
                rowDiffIndex_.insert(insertAt, lineDelta, -1);
                rowMinor_.insert(insertAt, lineDelta, false);
            }
            for (int& b : diffBlocksA_) {
                if (b >= insertAt) b += lineDelta;
            }
            for (int& b : diffBlocksB_) {
                if (b >= insertAt) b += lineDelta;
            }
        } else {
            QVector<int>& editedBlocks = rightSide ? diffBlocksB_ : diffBlocksA_;
            for (int& b : editedBlocks) {
                if (b >= insertAt) b += lineDelta;
            }
        }
        renumberSide(rightSide);
        return;
    }

    int remaining = -lineDelta;
    for (int i = visualRow; i < edited.size() && remaining > 0; ++i) {
        if (edited.at(i) != 0) {
            edited[i] = 0;
            --remaining;
            if (i < rowDiffIndex_.size()) {
                rowDiffIndex_[i] = -1;
                rowMinor_[i] = false;
            }
        }
    }
    if (keepSymmetric) {
        removeDoublePlaceholderRows();
    } else {
        // When not symmetric, drop zeroed rows at the edited range directly.
        QVector<quint64> compacted;
        compacted.reserve(edited.size());
        for (int i = 0; i < edited.size(); ++i) {
            if (edited.at(i) != 0 || i < visualRow) {
                compacted.append(edited.at(i));
            }
        }
        edited = compacted;
    }
    renumberSide(rightSide);
}

void TextAlignMap::applyVisualBlockDelta(bool rightSide, int startVisualRow, int blockDelta)
{
    if (blockDelta == 0) return;
    QVector<quint64>& lines = sideLinesRef(rightSide);
    if (blockDelta > 0) {
        const int insertAt = qBound(0, startVisualRow + 1, static_cast<int>(lines.size()));
        lines.insert(insertAt, blockDelta, 1);
        QVector<int>& blocks = rightSide ? diffBlocksB_ : diffBlocksA_;
        for (int& b : blocks) {
            if (b >= insertAt) b += blockDelta;
        }
    } else {
        const int removeCount = -blockDelta;
        if (lines.isEmpty()) return;
        // Qt QTextDocument merges blocks [startVisualRow .. startVisualRow + removeCount]
        // into startVisualRow, removing blocks startVisualRow + 1 .. startVisualRow + removeCount.
        int actualStart = qBound(0, startVisualRow + 1, static_cast<int>(lines.size()));
        if (actualStart + removeCount > lines.size()) {
            actualStart = (std::max)(0, static_cast<int>(lines.size()) - removeCount);
        }
        const int actualRemove = (std::min)(removeCount,
                                            static_cast<int>(lines.size()) - actualStart);
        lines.remove(actualStart, actualRemove);
        QVector<int>& blocks = rightSide ? diffBlocksB_ : diffBlocksA_;
        for (int& b : blocks) {
            if (b >= actualStart + actualRemove) {
                b -= actualRemove;
            } else if (b >= actualStart) {
                b = -1;
            }
        }
    }
    renumberSide(rightSide);
}

void TextAlignMap::materializePlaceholders(bool rightSide,
                                           int startVisualRow,
                                           int endVisualRow)
{
    QVector<quint64>& lines = sideLinesRef(rightSide);
    if (lines.isEmpty()) return;
    const int lo = (std::max)(0, startVisualRow);
    const int hi = (std::min)(static_cast<int>(lines.size()) - 1, endVisualRow);
    bool changed = false;
    for (int i = lo; i <= hi; ++i) {
        if (lines.at(i) == 0) {
            lines[i] = 1;
            changed = true;
        }
    }
    if (changed) {
        renumberSide(rightSide);
    }
}

void TextAlignMap::dematerializeToPlaceholders(bool rightSide,
                                               int startVisualRow,
                                               int endVisualRow)
{
    QVector<quint64>& lines = sideLinesRef(rightSide);
    if (lines.isEmpty()) return;
    const int lo = (std::max)(0, startVisualRow);
    const int hi = (std::min)(static_cast<int>(lines.size()) - 1, endVisualRow);
    bool changed = false;
    for (int i = lo; i <= hi; ++i) {
        if (lines.at(i) != 0) {
            lines[i] = 0;
            changed = true;
        }
    }
    if (changed) {
        renumberSide(rightSide);
    }
}

QString TextAlignMap::extractRealText(bool rightSide, const QStringList& visualLines) const
{
    const QVector<quint64>& lines = sideLinesConst(rightSide);
    if (!valid_ || lines.isEmpty()) {
        return visualLines.join(QLatin1Char('\n'));
    }
    QStringList realLines;
    realLines.reserve(visualLines.size());
    for (int i = 0; i < visualLines.size(); ++i) {
        if (i < lines.size()) {
            if (lines.at(i) != 0) {
                realLines.append(visualLines.at(i));
            }
        } else {
            // Defensive: never silently drop newly appended trailing lines if map lagged.
            realLines.append(visualLines.at(i));
        }
    }
    return realLines.join(QLatin1Char('\n'));
}

QString TextAlignMap::extractRealText(bool rightSide, const QString& visualText) const
{
    return extractRealText(rightSide, splitLines(visualText));
}

bool TextAlignMap::hasSameSideLayout(bool rightSide, const TextAlignMap& other) const
{
    return sideLinesConst(rightSide) == other.sideLinesConst(rightSide);
}

bool TextAlignMap::remapDifferencesBySourceLines(const QVector<TextDifference>& diffs)
{
    QVector<int> blocksA(diffs.size(), -1);
    QVector<int> blocksB(diffs.size(), -1);
    for (int i = 0; i < diffs.size(); ++i) {
        const TextDifference& d = diffs.at(i);
        const quint64 lineA = d.lineA != 0 ? d.lineA : d.insertionLineA;
        const quint64 lineB = d.lineB != 0 ? d.lineB : d.insertionLineB;
        int vA = d.lineA != 0 ? visualRowForSourceLine(false, d.lineA) : -1;
        int vB = d.lineB != 0 ? visualRowForSourceLine(true, d.lineB) : -1;

        if (d.kind == LeftOnly && vA >= 0) {
            // If peer has a placeholder aligned at vA, snap vB to vA.
            if (vA < rightLines_.size() && rightLines_.at(vA) == 0) {
                vB = vA;
            } else if (lineB > 0) {
                vB = visualRowForSourceLine(true, lineB);
                if (vB < 0 && !rightLines_.isEmpty()) {
                    vB = static_cast<int>(rightLines_.size()) - 1;
                }
            }
        } else if (d.kind == RightOnly && vB >= 0) {
            if (vB < leftLines_.size() && leftLines_.at(vB) == 0) {
                vA = vB;
            } else if (lineA > 0) {
                vA = visualRowForSourceLine(false, lineA);
                if (vA < 0 && !leftLines_.isEmpty()) {
                    vA = static_cast<int>(leftLines_.size()) - 1;
                }
            }
        }
        blocksA[i] = vA;
        blocksB[i] = vB;
    }
    diffBlocksA_ = blocksA;
    diffBlocksB_ = blocksB;
    rebuildRowDiffMetadata(diffs);
    return true;
}

} // namespace textcompare
