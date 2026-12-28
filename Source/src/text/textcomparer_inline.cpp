#include "textcomparer_internal.h"
#include "linediff.h"

#include <QHash>

#include <algorithm>
#include <limits>
#include <utility>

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

void histogramMatches(const QVector<TextSegment>& segsA,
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
    linediff::histogramMatches(keysA, a0, a1, keysB, b0, b1, maxSteps, shouldCancel, canceled, &pairs);
    out->reserve(out->size() + pairs.size());
    for (const linediff::MatchPair& pair : pairs) {
        out->append({pair.a, pair.b});
    }
}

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

} // namespace detail

namespace {

struct InlineToken {
    int start = 0;
    int length = 0;
};

bool isAsciiWordChar(QChar ch)
{
    const ushort u = ch.unicode();
    return (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z')
        || (u >= '0' && u <= '9') || u == '_';
}

QVector<InlineToken> tokenizeInlineWords(const QString& text)
{
    QVector<InlineToken> tokens;
    const int n = text.size();
    tokens.reserve(n / 2 + 4);
    int i = 0;
    while (i < n) {
        const QChar ch = text.at(i);
        if (isAsciiWordChar(ch)) {
            int p = i + 1;
            while (p < n && isAsciiWordChar(text.at(p))) ++p;
            tokens.append(InlineToken{ i, p - i });
            i = p;
        } else if (ch.isSpace()) {
            int p = i + 1;
            while (p < n && text.at(p).isSpace()) ++p;
            tokens.append(InlineToken{ i, p - i });
            i = p;
        } else {
            tokens.append(InlineToken{ i, 1 });
            ++i;
        }
    }
    return tokens;
}

bool inlineTokensEqual(const QString& textA,
                       const InlineToken& tokA,
                       const QString& textB,
                       const InlineToken& tokB,
                       const TextCompareOptions& options)
{
    if (options.ignoreWhitespace && textA.at(tokA.start).isSpace() && textB.at(tokB.start).isSpace()) {
        return true;
    }
    if (tokA.length != tokB.length) return false;
    for (int k = 0; k < tokA.length; ++k) {
        if (!inlineCharactersEqual(textA.at(tokA.start + k), textB.at(tokB.start + k), options)) {
            return false;
        }
    }
    return true;
}

InlineDifference compareInlineWordTokens(const QString& textA,
                                         const QString& textB,
                                         const TextCompareOptions& options)
{
    InlineDifference result;
    const QVector<InlineToken> toksA = tokenizeInlineWords(textA);
    const QVector<InlineToken> toksB = tokenizeInlineWords(textB);
    int prefix = 0;
    while (prefix < toksA.size() && prefix < toksB.size()
           && inlineTokensEqual(textA, toksA.at(prefix), textB, toksB.at(prefix), options)) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < toksA.size() - prefix && suffix < toksB.size() - prefix
           && inlineTokensEqual(textA, toksA.at(toksA.size() - suffix - 1),
                                textB, toksB.at(toksB.size() - suffix - 1), options)) {
        ++suffix;
    }
    const int lenA = toksA.size() - prefix - suffix;
    const int lenB = toksB.size() - prefix - suffix;
    if (lenA == 0 && lenB == 0) return result;

    const quint64 matrixCells = static_cast<quint64>(lenA + 1) * static_cast<quint64>(lenB + 1);
    const quint64 maximumMatrixCells = 1000000;
    if (matrixCells > maximumMatrixCells) {
        result.boundedFallback = true;
        if (lenA > 0) {
            const int sA = toksA.at(prefix).start;
            const int eA = toksA.at(prefix + lenA - 1).start + toksA.at(prefix + lenA - 1).length;
            appendInlineRange(&result.rangesA, textA, sA, eA - sA, options);
        }
        if (lenB > 0) {
            const int sB = toksB.at(prefix).start;
            const int eB = toksB.at(prefix + lenB - 1).start + toksB.at(prefix + lenB - 1).length;
            appendInlineRange(&result.rangesB, textB, sB, eB - sB, options);
        }
        return result;
    }

    QVector<int> lengths(static_cast<int>(matrixCells), 0);
    const int cols = lenB + 1;
    for (int i = lenA - 1; i >= 0; --i) {
        for (int j = lenB - 1; j >= 0; --j) {
            const int idx = i * cols + j;
            if (inlineTokensEqual(textA, toksA.at(prefix + i), textB, toksB.at(prefix + j), options)) {
                lengths[idx] = lengths[(i + 1) * cols + j + 1] + 1;
            } else {
                lengths[idx] = qMax(lengths[(i + 1) * cols + j], lengths[i * cols + j + 1]);
            }
        }
    }

    int i = 0;
    int j = 0;
    int runA = -1;
    int runB = -1;
    const auto flush = [&]() {
        if (runA >= 0 && i > runA) {
            const int sA = toksA.at(prefix + runA).start;
            const int eA = toksA.at(prefix + i - 1).start + toksA.at(prefix + i - 1).length;
            appendInlineRange(&result.rangesA, textA, sA, eA - sA, options);
        }
        if (runB >= 0 && j > runB) {
            const int sB = toksB.at(prefix + runB).start;
            const int eB = toksB.at(prefix + j - 1).start + toksB.at(prefix + j - 1).length;
            appendInlineRange(&result.rangesB, textB, sB, eB - sB, options);
        }
        runA = -1;
        runB = -1;
    };
    while (i < lenA || j < lenB) {
        if (i < lenA && j < lenB
            && inlineTokensEqual(textA, toksA.at(prefix + i), textB, toksB.at(prefix + j), options)) {
            flush();
            ++i;
            ++j;
        } else if (j >= lenB
                   || (i < lenA && lengths[(i + 1) * cols + j] >= lengths[i * cols + j + 1])) {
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

bool hasOversizedWordToken(const QString& text)
{
    int run = 0;
    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        const bool isAsciiWord = (ch.unicode() < 128) && (ch.isLetterOrNumber() || ch == QLatin1Char('_'));
        if (isAsciiWord) {
            if (++run > 64) return true;
        } else {
            run = 0;
        }
    }
    return false;
}

} // namespace

InlineDifference compareInlineText(const QString& textA,
                                   const QString& textB,
                                   const TextCompareOptions& options)
{
    if (options.inlineDiffMode == InlineDiffMode::Word
        && !hasOversizedWordToken(textA)
        && !hasOversizedWordToken(textB)) {
        return compareInlineWordTokens(textA, textB, options);
    }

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
