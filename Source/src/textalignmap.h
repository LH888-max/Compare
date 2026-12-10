#ifndef TEXTALIGNMAP_H
#define TEXTALIGNMAP_H

#include "textcomparer.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>

namespace textcompare {

struct AlignedRow {
    quint64 leftSourceLine = 0;   // 0 indicates a virtual placeholder row on the left
    quint64 rightSourceLine = 0;  // 0 indicates a virtual placeholder row on the right
    int diffIndex = -1;           // Index in TextCompareResult::differences, -1 if equal
    bool minor = false;
};

class TextAlignMap {
public:
    static QStringList splitLines(const QString& text);

    bool rebuild(quint64 leftLines,
                 quint64 rightLines,
                 const QVector<TextDifference>& diffs);

    void rebuildLinear(quint64 leftLines,
                       quint64 rightLines,
                       const QVector<TextDifference>& diffs = QVector<TextDifference>());

    bool buildDisplayTexts(const QString& rawLeft,
                           const QString& rawRight,
                           const QVector<TextDifference>& diffs,
                           QString* alignedLeftOut,
                           QString* alignedRightOut);

    void clear();

    bool isValid() const { return valid_; }
    bool isAligned() const { return aligned_; }

    int rowCount() const;
    int sideRowCount(bool rightSide) const;
    AlignedRow rowAt(int visualRow) const;

    bool isPlaceholder(bool rightSide, int visualRow) const;
    quint64 sourceLineAt(bool rightSide, int visualRow) const;
    int visualRowForSourceLine(bool rightSide, quint64 sourceLine) const;

    QVector<quint64> sourceLines(bool rightSide) const;
    void setSideSourceLines(bool rightSide, const QVector<quint64>& lines);

    QVector<int> differenceVisualRows(bool rightSide) const;
    void setDifferenceVisualRows(const QVector<int>& blocksA,
                                 const QVector<int>& blocksB,
                                 const QVector<TextDifference>& diffs);

    int nearestRealVisualRow(bool rightSide, int visualRow, int preferredDirection = 0) const;
    bool hasRealLinesInRange(bool rightSide, int startVisualRow, int endVisualRow) const;
    bool hasPlaceholderInRange(bool rightSide, int startVisualRow, int endVisualRow) const;

    void insertGap(bool rightSide, int visualRow, int count);

    // Local O(N) shift when source lines are inserted/deleted during live editing.
    void onSourceLinesEdited(bool rightSide, quint64 startLine, int lineDelta);

    // Synchronize one side's visual block list directly after QTextDocument block count delta.
    void applyVisualBlockDelta(bool rightSide, int startVisualRow, int blockDelta);

    // Convert placeholders in [startVisualRow, endVisualRow] into real lines and renumber.
    void materializePlaceholders(bool rightSide, int startVisualRow, int endVisualRow);

    // Convert real lines in [startVisualRow, endVisualRow] into placeholders and renumber.
    void dematerializeToPlaceholders(bool rightSide, int startVisualRow, int endVisualRow);

    // Strip all virtual placeholder rows and reconstruct exact real source text.
    QString extractRealText(bool rightSide, const QStringList& visualLines) const;
    QString extractRealText(bool rightSide, const QString& visualText) const;

    // True if the given side has identical visual row count and placeholder layout.
    bool hasSameSideLayout(bool rightSide, const TextAlignMap& other) const;

    // Remap diff visual rows using source line correspondence against current side lines.
    bool remapDifferencesBySourceLines(const QVector<TextDifference>& diffs);

private:
    QVector<quint64>& sideLinesRef(bool rightSide);
    const QVector<quint64>& sideLinesConst(bool rightSide) const;
    void renumberSide(bool rightSide);
    void rebuildRowDiffMetadata(const QVector<TextDifference>& diffs);
    void removeDoublePlaceholderRows();

    QVector<quint64> leftLines_;
    QVector<quint64> rightLines_;
    QVector<int> diffBlocksA_;
    QVector<int> diffBlocksB_;
    QVector<int> rowDiffIndex_;
    QVector<bool> rowMinor_;
    bool valid_ = false;
    bool aligned_ = false;
};

} // namespace textcompare

#endif // TEXTALIGNMAP_H
