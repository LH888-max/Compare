#include "textcomparer_internal.h"
#include "linediff.h"

#include <QHash>

#include <algorithm>

namespace textcompare {
namespace {

bool inlineCharactersEqual(QChar left,
                           QChar right,
                           const TextCompareOptions& options)
{
    if (options.ignoreWhitespace && left.isSpace() && right.isSpace()) return true;
    if (options.ignoreCase) {
        return QString(left).toCaseFolded() == QString(right).toCaseFolded();
    }
    return left == right;
}

bool containsVisibleDifference(const QString& value,
                               const TextCompareOptions& options)
{
    if (!options.ignoreWhitespace) return !value.isEmpty();
    for (QChar character : value) {
        if (!character.isSpace()) return true;
    }
    return false;
}

void appendInlineRange(QVector<InlineDifferenceRange>* ranges,
                       const QString& textValue,
                       int start,
                       int length,
                       const TextCompareOptions& options)
{
    if (length <= 0 || !containsVisibleDifference(textValue.mid(start, length), options)) {
        return;
    }
    InlineDifferenceRange range;
    range.start = start;
    range.length = length;
    ranges->append(range);
}

double lineSimilarity(const QByteArray& left, const QByteArray& right)
{
    if (left == right) return 1.0;
    if (left.isEmpty() || right.isEmpty()) return 0.0;
    const int nA = left.size();
    const int nB = right.size();
    if (nA < 2 || nB < 2) {
        return left.at(0) == right.at(0) ? 0.5 : 0.0;
    }
    const int capA = qMin(nA, 512);
    const int capB = qMin(nB, 512);
    QVector<quint16> bigramsA;
    QVector<quint16> bigramsB;
    bigramsA.reserve(capA - 1);
    bigramsB.reserve(capB - 1);
    for (int i = 0; i + 1 < capA; ++i) {
        bigramsA.append(static_cast<quint16>(
            (static_cast<quint8>(left.at(i)) << 8)
            | static_cast<quint8>(left.at(i + 1))));
    }
    for (int j = 0; j + 1 < capB; ++j) {
        bigramsB.append(static_cast<quint16>(
            (static_cast<quint8>(right.at(j)) << 8)
            | static_cast<quint8>(right.at(j + 1))));
    }
    std::sort(bigramsA.begin(), bigramsA.end());
    std::sort(bigramsB.begin(), bigramsB.end());
    int ia = 0;
    int ib = 0;
    int common = 0;
    while (ia < bigramsA.size() && ib < bigramsB.size()) {
        if (bigramsA.at(ia) == bigramsB.at(ib)) {
            ++common;
            ++ia;
            ++ib;
        } else if (bigramsA.at(ia) < bigramsB.at(ib)) {
            ++ia;
        } else {
            ++ib;
        }
    }
    return (2.0 * common) / static_cast<double>(bigramsA.size() + bigramsB.size());
}

} // namespace

namespace detail {

namespace {

QVector<QByteArray> extractNormalizedKeys(const QVector<TextSegment>& segs)
{
    QVector<QByteArray> keys;
    keys.reserve(segs.size());
    for (const TextSegment& seg : segs) {
        keys.append(seg.normalized);
    }
    return keys;
}

} // namespace

void myersMatches(const QVector<TextSegment>& segsA,
                  int a0,
                  int a1,
                  const QVector<TextSegment>& segsB,
                  int b0,
                  int b1,
                  int maxSteps,
                  const CancelCallback& shouldCancel,
                  bool* canceled,
                  QVector<AlignPair>* out)
{
    const QVector<QByteArray> keysA = extractNormalizedKeys(segsA);
    const QVector<QByteArray> keysB = extractNormalizedKeys(segsB);
    QVector<linediff::MatchPair> pairs;
    linediff::myersMatches(keysA, a0, a1, keysB, b0, b1, maxSteps, shouldCancel, canceled, &pairs);
    out->reserve(out->size() + pairs.size());
    for (const linediff::MatchPair& pair : pairs) {
        out->append({pair.a, pair.b});
    }
}

void patienceMatches(const QVector<TextSegment>& segsA,
                     int a0,
                     int a1,
                     const QVector<TextSegment>& segsB,
                     int b0,
                     int b1,
                     int maxSteps,
                     const CancelCallback& shouldCancel,
                     bool* canceled,
                     QVector<AlignPair>* out)
{
    const QVector<QByteArray> keysA = extractNormalizedKeys(segsA);
    const QVector<QByteArray> keysB = extractNormalizedKeys(segsB);
    QVector<linediff::MatchPair> pairs;
    linediff::patienceMatches(keysA, a0, a1, keysB, b0, b1, maxSteps, shouldCancel, canceled, &pairs);
    out->reserve(out->size() + pairs.size());
    for (const linediff::MatchPair& pair : pairs) {
        out->append({pair.a, pair.b});
    }
}

QVector<AlignPair> closenessPairs(const QVector<TextSegment>& segsA,
                                  int ga0,
                                  int ga1,
                                  const QVector<TextSegment>& segsB,
                                  int gb0,
                                  int gb1)
{
    const int lenA = ga1 - ga0;
    const int lenB = gb1 - gb0;
    QVector<AlignPair> pairs;
    if (lenA <= 0 || lenB <= 0
        || static_cast<qint64>(lenA) * static_cast<qint64>(lenB) > 4096) {
        return pairs;
    }
    constexpr double kThreshold = 0.45;
    const int cols = lenB + 1;
    QVector<double> dp((lenA + 1) * cols, 0.0);
    QVector<quint8> choice((lenA + 1) * cols, 0); // 1=pair, 2=skipA, 3=skipB
    for (int i = lenA - 1; i >= 0; --i) {
        for (int j = lenB - 1; j >= 0; --j) {
            const int idx = i * cols + j;
            const double skipA = dp.at((i + 1) * cols + j);
            const double skipB = dp.at(i * cols + j + 1);
            double best = skipA;
            quint8 pick = 2;
            if (skipB > best) {
                best = skipB;
                pick = 3;
            }
            const double sim = lineSimilarity(segsA.at(ga0 + i).normalized,
                                              segsB.at(gb0 + j).normalized);
            if (sim >= kThreshold) {
                const double take = sim + dp.at((i + 1) * cols + j + 1);
                if (take > best) {
                    best = take;
                    pick = 1;
                }
            }
            dp[idx] = best;
            choice[idx] = pick;
        }
    }
    int i = 0;
    int j = 0;
    while (i < lenA && j < lenB) {
        const quint8 pick = choice.at(i * cols + j);
        if (pick == 1) {
            pairs.append({ga0 + i, gb0 + j});
            ++i;
            ++j;
        } else if (pick == 2) {
            ++i;
        } else {
            ++j;
        }
    }
    return pairs;
}

void annotateMovedBlocks(QVector<TextDifference>* differences)
{
    if (!differences || differences->size() < 2) {
        return;
    }
    struct Run {
        int startIdx;
        int count;
        QString signature;
        quint64 firstLine;
        bool matched = false;
    };
    auto collectRuns = [&](DifferenceKind kind) {
        QVector<Run> runs;
        int i = 0;
        const int n = differences->size();
        while (i < n) {
            if (differences->at(i).kind != kind) {
                ++i;
                continue;
            }
            const int start = i;
            QStringList sigLines;
            quint64 prevLine = (kind == LeftOnly) ? differences->at(i).lineA
                                                  : differences->at(i).lineB;
            const quint64 firstLine = prevLine;
            while (i < n && differences->at(i).kind == kind) {
                const auto& d = differences->at(i);
                const quint64 curLine = (kind == LeftOnly) ? d.lineA : d.lineB;
                if (i > start && curLine != prevLine + 1) {
                    break;
                }
                prevLine = curLine;
                const QString t = ((kind == LeftOnly) ? d.textA : d.textB).trimmed();
                if (!t.isEmpty()) sigLines.append(t);
                ++i;
            }
            const int count = i - start;
            const QString sig = sigLines.join(QLatin1Char('\n'));
            if (!sig.isEmpty() && (sigLines.size() >= 2 || sig.size() >= 6)) {
                runs.append({start, count, sig, firstLine, false});
            }
        }
        return runs;
    };
    QVector<Run> leftRuns = collectRuns(LeftOnly);
    QVector<Run> rightRuns = collectRuns(RightOnly);
    QHash<QString, QVector<int>> rightBySig;
    for (int r = 0; r < rightRuns.size(); ++r) {
        rightBySig[rightRuns.at(r).signature].append(r);
    }
    for (Run& lr : leftRuns) {
        auto it = rightBySig.find(lr.signature);
        if (it == rightBySig.end()) continue;
        for (int rIdx : it.value()) {
            if (rightRuns[rIdx].matched) continue;
            lr.matched = true;
            rightRuns[rIdx].matched = true;
            for (int k = 0; k < lr.count; ++k) {
                (*differences)[lr.startIdx + k].moved = true;
                (*differences)[lr.startIdx + k].movedPairLine = rightRuns[rIdx].firstLine;
            }
            for (int k = 0; k < rightRuns[rIdx].count; ++k) {
                (*differences)[rightRuns[rIdx].startIdx + k].moved = true;
                (*differences)[rightRuns[rIdx].startIdx + k].movedPairLine = lr.firstLine;
            }
            break;
        }
    }
}

} // namespace detail

InlineDifference compareInlineText(const QString& textA,
                                   const QString& textB,
                                   const TextCompareOptions& options)
{
    InlineDifference result;
    int prefix = 0;
    while (prefix < textA.size() && prefix < textB.size()
           && inlineCharactersEqual(textA.at(prefix), textB.at(prefix), options)) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < textA.size() - prefix && suffix < textB.size() - prefix
           && inlineCharactersEqual(textA.at(textA.size() - suffix - 1),
                                    textB.at(textB.size() - suffix - 1), options)) {
        ++suffix;
    }
    const int lengthA = textA.size() - prefix - suffix;
    const int lengthB = textB.size() - prefix - suffix;
    if (lengthA == 0 && lengthB == 0) return result;

    const quint64 matrixCells = static_cast<quint64>(lengthA + 1)
        * static_cast<quint64>(lengthB + 1);
    const quint64 maximumMatrixCells = 1000000;
    if (matrixCells > maximumMatrixCells) {
        result.boundedFallback = true;
        appendInlineRange(&result.rangesA, textA, prefix, lengthA, options);
        appendInlineRange(&result.rangesB, textB, prefix, lengthB, options);
        return result;
    }

    QVector<int> lengths(static_cast<int>(matrixCells), 0);
    const int columns = lengthB + 1;
    for (int i = lengthA - 1; i >= 0; --i) {
        for (int j = lengthB - 1; j >= 0; --j) {
            const int index = i * columns + j;
            if (inlineCharactersEqual(textA.at(prefix + i), textB.at(prefix + j), options)) {
                lengths[index] = lengths[(i + 1) * columns + j + 1] + 1;
            } else {
                lengths[index] = qMax(lengths[(i + 1) * columns + j],
                                      lengths[i * columns + j + 1]);
            }
        }
    }

    int i = 0;
    int j = 0;
    int runA = -1;
    int runB = -1;
    const auto flush = [&]() {
        if (runA >= 0) {
            appendInlineRange(&result.rangesA, textA, prefix + runA, i - runA, options);
        }
        if (runB >= 0) {
            appendInlineRange(&result.rangesB, textB, prefix + runB, j - runB, options);
        }
        runA = -1;
        runB = -1;
    };
    while (i < lengthA || j < lengthB) {
        if (i < lengthA && j < lengthB
            && inlineCharactersEqual(textA.at(prefix + i), textB.at(prefix + j), options)) {
            flush();
            ++i;
            ++j;
        } else if (j >= lengthB
                   || (i < lengthA
                       && lengths[(i + 1) * columns + j]
                           >= lengths[i * columns + j + 1])) {
            if (runA < 0) runA = i;
            ++i;
        } else {
            if (runB < 0) runB = j;
            ++j;
        }
    }
    flush();
    return result;
}

InlineAlignment alignInlineText(const QString& textA,
                                const QString& textB,
                                const TextCompareOptions& options,
                                int maxColumns)
{
    InlineAlignment result;
    if (maxColumns <= 0) {
        result.truncated = !textA.isEmpty() || !textB.isEmpty();
        return result;
    }
    const int outputColumns = qMin(maxColumns, 256);
    int prefix = 0;
    while (prefix < textA.size() && prefix < textB.size()
           && inlineCharactersEqual(textA.at(prefix), textB.at(prefix), options)) {
        ++prefix;
    }
    const int contextBefore = qMin(prefix, qMax(1, outputColumns / 4));
    const int startA = prefix - contextBefore;
    const int startB = prefix - contextBefore;
    const QString sliceA = textA.mid(startA, outputColumns);
    const QString sliceB = textB.mid(startB, outputColumns);
    const int lengthA = sliceA.size();
    const int lengthB = sliceB.size();
    const int columns = lengthB + 1;
    QVector<int> lengths((lengthA + 1) * columns, 0);
    for (int i = lengthA - 1; i >= 0; --i) {
        for (int j = lengthB - 1; j >= 0; --j) {
            const int index = i * columns + j;
            if (inlineCharactersEqual(sliceA.at(i), sliceB.at(j), options)) {
                lengths[index] = lengths[(i + 1) * columns + j + 1] + 1;
            } else {
                lengths[index] = qMax(lengths[(i + 1) * columns + j],
                                      lengths[i * columns + j + 1]);
            }
        }
    }
    QString alignedA;
    QString alignedB;
    alignedA.reserve(lengthA + lengthB);
    alignedB.reserve(lengthA + lengthB);
    int i = 0;
    int j = 0;
    while (i < lengthA || j < lengthB) {
        if (i < lengthA && j < lengthB
            && inlineCharactersEqual(sliceA.at(i), sliceB.at(j), options)) {
            alignedA.append(sliceA.at(i++));
            alignedB.append(sliceB.at(j++));
        } else if (j >= lengthB
                   || (i < lengthA
                       && lengths[(i + 1) * columns + j]
                           >= lengths[i * columns + j + 1])) {
            alignedA.append(sliceA.at(i++));
            alignedB.append(QChar(0x00B7));
        } else {
            alignedA.append(QChar(0x00B7));
            alignedB.append(sliceB.at(j++));
        }
    }
    const bool leadingTruncated = startA > 0 || startB > 0;
    int available = outputColumns - (leadingTruncated ? 1 : 0);
    bool trailingTruncated = startA + lengthA < textA.size()
        || startB + lengthB < textB.size()
        || alignedA.size() > available;
    if (trailingTruncated) --available;
    available = qMax(0, available);
    const QString leading = leadingTruncated ? QString(QChar(0x2026)) : QString();
    const QString trailing = trailingTruncated ? QString(QChar(0x2026)) : QString();
    result.textA = leading + alignedA.left(available) + trailing;
    result.textB = leading + alignedB.left(available) + trailing;
    result.truncated = leadingTruncated || trailingTruncated;
    return result;
}

} // namespace textcompare
