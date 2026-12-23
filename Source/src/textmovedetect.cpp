#include "textmovedetect.h"
#include "linediff.h"

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>
#include <QVector>

#include <algorithm>
#include <cmath>

namespace textcompare {
namespace {

constexpr int kMaxAnnotatedDiffs = 100000;
constexpr int kMaxSeedOccurrences = 64;
constexpr int kMaxApproxRuns = 2048;
constexpr int kMinApproxNonEmptyLines = 3;
constexpr int kMinExactSingleLineChars = 16;
constexpr double kMinApproxSimilarity = 0.70;
constexpr double kMinPairLineSimilarity = 0.55;

struct DiffLineRef {
    int diffIdx = -1;
    int runId = -1;
    quint64 lineNumber = 0;
    QString norm;
    QByteArray normUtf8;
    bool nonEmpty = false;
    bool matched = false;
};

struct ExactCandidate {
    int leftStart = 0;
    int rightStart = 0;
    int len = 0;
    int nonEmptyCount = 0;
    int charCount = 0;
    quint64 lineDistance = 0;
};

struct ApproxRun {
    int startPos = 0;   // index into side lines vector
    int endPos = 0;     // exclusive
    int nonEmptyCount = 0;
    QVector<int> linePositions;
    QVector<QByteArray> normBytes;
    QSet<QString> features;
    bool matched = false;
};

struct ApproxCandidate {
    int leftRunIdx = -1;
    int rightRunIdx = -1;
    double score = 0.0;
    int weight = 0;
    QVector<QPair<int, int>> exactPairs;    // local indices in ApproxRun::linePositions
    QVector<QPair<int, int>> modifiedPairs; // local indices in ApproxRun::linePositions
};

QString normalizeMoveLine(const QString& raw, const TextCompareOptions& options)
{
    QString s = raw.trimmed();
    if (options.ignoreWhitespace) {
        QString compact;
        compact.reserve(s.size());
        for (const QChar ch : std::as_const(s)) {
            if (!ch.isSpace()) compact.append(ch);
        }
        s = compact;
    } else if (options.ignoreInnerWs) {
        QString collapsed;
        collapsed.reserve(s.size());
        bool prevWs = false;
        for (const QChar ch : std::as_const(s)) {
            if (ch.isSpace()) {
                if (!prevWs) {
                    collapsed.append(QLatin1Char(' '));
                    prevWs = true;
                }
            } else {
                collapsed.append(ch);
                prevWs = false;
            }
        }
        s = collapsed;
    }
    if (options.ignoreCase) {
        s = s.toLower();
    }
    return s;
}

bool isTrivialBoilerplate(const QString& norm)
{
    if (norm.size() <= 2) return true;
    static const QSet<QString> kBoilerplate = {
        QStringLiteral("{"),
        QStringLiteral("}"),
        QStringLiteral("};"),
        QStringLiteral(");"),
        QStringLiteral("else"),
        QStringLiteral("else {"),
        QStringLiteral("} else {"),
        QStringLiteral("break;"),
        QStringLiteral("continue;"),
        QStringLiteral("return;"),
        QStringLiteral("default:"),
        QStringLiteral("#endif"),
        QStringLiteral("end"),
        QStringLiteral("pass")
    };
    return kBoilerplate.contains(norm);
}

QVector<QString> tokenizeForSimilarity(const QString& s)
{
    QVector<QString> tokens;
    const int n = s.size();
    int i = 0;
    while (i < n) {
        const QChar ch = s.at(i);
        if (ch.isSpace()) {
            ++i;
            continue;
        }
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_')) {
            int j = i + 1;
            while (j < n && (s.at(j).isLetterOrNumber() || s.at(j) == QLatin1Char('_'))) {
                ++j;
            }
            tokens.append(s.mid(i, j - i));
            i = j;
        } else {
            tokens.append(s.mid(i, 1));
            ++i;
        }
    }
    return tokens;
}

double lineSimilarity(const QString& a, const QString& b)
{
    if (a == b) return 1.0;
    if (a.isEmpty() || b.isEmpty()) return 0.0;
    const QVector<QString> tokA = tokenizeForSimilarity(a);
    const QVector<QString> tokB = tokenizeForSimilarity(b);
    if (tokA.isEmpty() || tokB.isEmpty()) return 0.0;
    QHash<QString, int> freqA;
    for (const QString& t : tokA) {
        freqA[t] += 1;
    }
    int overlap = 0;
    for (const QString& t : tokB) {
        auto it = freqA.find(t);
        if (it != freqA.end() && it.value() > 0) {
            ++overlap;
            it.value() -= 1;
        }
    }
    return (2.0 * static_cast<double>(overlap))
        / static_cast<double>(tokA.size() + tokB.size());
}

void collectSideLines(const QVector<TextDifference>& differences,
                      DifferenceKind kind,
                      const TextCompareOptions& options,
                      QVector<DiffLineRef>* out)
{
    out->clear();
    const int limit = (std::min)(static_cast<int>(differences.size()), kMaxAnnotatedDiffs);
    int runId = -1;
    quint64 prevLine = 0;
    bool hasPrev = false;
    for (int i = 0; i < limit; ++i) {
        const TextDifference& d = differences.at(i);
        if (d.kind != kind) {
            hasPrev = false;
            continue;
        }
        const quint64 curLine = (kind == LeftOnly) ? d.lineA : d.lineB;
        if (!hasPrev || curLine != prevLine + 1) {
            ++runId;
        }
        prevLine = curLine;
        hasPrev = true;

        DiffLineRef ref;
        ref.diffIdx = i;
        ref.runId = runId;
        ref.lineNumber = curLine;
        ref.norm = normalizeMoveLine((kind == LeftOnly) ? d.textA : d.textB, options);
        ref.normUtf8 = ref.norm.toUtf8();
        ref.nonEmpty = !ref.norm.isEmpty();
        out->append(std::move(ref));
    }
}

void runExactSubBlockPhase(QVector<TextDifference>* differences,
                           QVector<DiffLineRef>* leftLines,
                           QVector<DiffLineRef>* rightLines,
                           int* nextBlockId,
                           const CancelCallback& shouldCancel)
{
    if (leftLines->isEmpty() || rightLines->isEmpty()) return;

    QHash<QString, QVector<int>> rightIndex;
    QHash<QString, int> leftFreq;
    rightIndex.reserve(rightLines->size());
    leftFreq.reserve(leftLines->size());

    for (int r = 0; r < rightLines->size(); ++r) {
        if (rightLines->at(r).nonEmpty) {
            rightIndex[rightLines->at(r).norm].append(r);
        }
    }
    for (int l = 0; l < leftLines->size(); ++l) {
        if (leftLines->at(l).nonEmpty) {
            leftFreq[leftLines->at(l).norm] += 1;
        }
    }

    QVector<ExactCandidate> candidates;
    QSet<quint64> seenStarts;
    int tick = 0;

    for (int l = 0; l < leftLines->size(); ++l) {
        if ((++tick & 255) == 0 && shouldCancel && shouldCancel()) return;
        const DiffLineRef& lr = leftLines->at(l);
        if (!lr.nonEmpty) continue;
        const auto it = rightIndex.constFind(lr.norm);
        if (it == rightIndex.constEnd()) continue;
        const QVector<int>& rPositions = it.value();
        if (rPositions.size() > kMaxSeedOccurrences) continue;

        for (const int r : rPositions) {
            // Skip non-minimal start when immediately preceded by matching lines in the same runs
            if (l > 0 && r > 0
                && leftLines->at(l - 1).runId == lr.runId
                && rightLines->at(r - 1).runId == rightLines->at(r).runId
                && leftLines->at(l - 1).norm == rightLines->at(r - 1).norm) {
                continue;
            }
            const quint64 key = (static_cast<quint64>(l) << 32) | static_cast<quint64>(r);
            if (seenStarts.contains(key)) continue;
            seenStarts.insert(key);

            int len = 0;
            int nonEmptyCount = 0;
            int charCount = 0;
            int nonBoilerplateCount = 0;
            const int lRun = lr.runId;
            const int rRun = rightLines->at(r).runId;
            while (l + len < leftLines->size() && r + len < rightLines->size()) {
                const DiffLineRef& cl = leftLines->at(l + len);
                const DiffLineRef& cr = rightLines->at(r + len);
                if (cl.runId != lRun || cr.runId != rRun) break;
                if (cl.norm != cr.norm) break;
                if (cl.nonEmpty) {
                    ++nonEmptyCount;
                    charCount += cl.norm.size();
                    if (!isTrivialBoilerplate(cl.norm)) {
                        ++nonBoilerplateCount;
                    }
                }
                ++len;
            }
            // Trim trailing empty lines so we don't swallow separating blanks
            while (len > 0 && !leftLines->at(l + len - 1).nonEmpty) {
                --len;
            }
            if (len <= 0 || nonEmptyCount <= 0) continue;

            const bool isUniqueSingle = (nonEmptyCount == 1
                                         && charCount >= kMinExactSingleLineChars
                                         && nonBoilerplateCount == 1
                                         && rPositions.size() == 1
                                         && leftFreq.value(lr.norm) == 1);
            const bool isMultiLine = (nonEmptyCount >= 2 && nonBoilerplateCount >= 1 && charCount >= 10);
            if (!isMultiLine && !isUniqueSingle) continue;

            ExactCandidate cand;
            cand.leftStart = l;
            cand.rightStart = r;
            cand.len = len;
            cand.nonEmptyCount = nonEmptyCount;
            cand.charCount = charCount;
            const quint64 lineL = leftLines->at(l).lineNumber;
            const quint64 lineR = rightLines->at(r).lineNumber;
            cand.lineDistance = (lineL >= lineR) ? (lineL - lineR) : (lineR - lineL);
            candidates.append(cand);
        }
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const ExactCandidate& a, const ExactCandidate& b) {
                  if (a.nonEmptyCount != b.nonEmptyCount) return a.nonEmptyCount > b.nonEmptyCount;
                  if (a.charCount != b.charCount) return a.charCount > b.charCount;
                  if (a.lineDistance != b.lineDistance) return a.lineDistance < b.lineDistance;
                  if (a.leftStart != b.leftStart) return a.leftStart < b.leftStart;
                  return a.rightStart < b.rightStart;
              });

    for (const ExactCandidate& cand : std::as_const(candidates)) {
        if ((++tick & 255) == 0 && shouldCancel && shouldCancel()) return;
        // Trim any prefix/suffix already claimed by a higher-priority block
        int startOff = 0;
        int endOff = cand.len;
        while (startOff < endOff
               && (leftLines->at(cand.leftStart + startOff).matched
                   || rightLines->at(cand.rightStart + startOff).matched
                   || !leftLines->at(cand.leftStart + startOff).nonEmpty)) {
            ++startOff;
        }
        while (endOff > startOff
               && (leftLines->at(cand.leftStart + endOff - 1).matched
                   || rightLines->at(cand.rightStart + endOff - 1).matched
                   || !leftLines->at(cand.leftStart + endOff - 1).nonEmpty)) {
            --endOff;
        }
        if (endOff <= startOff) continue;

        bool clean = true;
        int remNonEmpty = 0;
        int remChars = 0;
        int remNonBoilerplate = 0;
        for (int k = startOff; k < endOff; ++k) {
            if (leftLines->at(cand.leftStart + k).matched
                || rightLines->at(cand.rightStart + k).matched) {
                clean = false;
                break;
            }
            const DiffLineRef& cl = leftLines->at(cand.leftStart + k);
            if (cl.nonEmpty) {
                ++remNonEmpty;
                remChars += cl.norm.size();
                if (!isTrivialBoilerplate(cl.norm)) ++remNonBoilerplate;
            }
        }
        if (!clean) continue;
        const bool okMulti = (remNonEmpty >= 2 && remNonBoilerplate >= 1 && remChars >= 10);
        const bool okSingle = (remNonEmpty == 1
                               && remChars >= kMinExactSingleLineChars
                               && remNonBoilerplate == 1
                               && startOff == 0 && endOff == cand.len);
        if (!okMulti && !okSingle) continue;

        const int blockId = (*nextBlockId)++;
        for (int k = startOff; k < endOff; ++k) {
            DiffLineRef& cl = (*leftLines)[cand.leftStart + k];
            DiffLineRef& cr = (*rightLines)[cand.rightStart + k];
            cl.matched = true;
            cr.matched = true;
            TextDifference& dL = (*differences)[cl.diffIdx];
            TextDifference& dR = (*differences)[cr.diffIdx];
            dL.moved = true;
            dL.movedModified = false;
            dL.movedBlockId = blockId;
            dL.movedPairLine = cr.lineNumber;
            dR.moved = true;
            dR.movedModified = false;
            dR.movedBlockId = blockId;
            dR.movedPairLine = cl.lineNumber;
        }
    }
}

void coalesceAndExtendMovedBlocks(QVector<TextDifference>* differences,
                                  QVector<DiffLineRef>* leftLines,
                                  QVector<DiffLineRef>* rightLines)
{
    struct MatchedSpan {
        int blockId = 0;
        int lStart = 0;
        int lEnd = 0; // exclusive
        int rStart = 0;
        int rEnd = 0; // exclusive
        int lRun = -1;
        int rRun = -1;
    };

    QHash<quint64, int> rightLineToPos;
    rightLineToPos.reserve(rightLines->size());
    for (int r = 0; r < rightLines->size(); ++r) {
        rightLineToPos.insert(rightLines->at(r).lineNumber, r);
    }

    // Collect matched spans ordered by left index
    QVector<MatchedSpan> spans;
    int i = 0;
    while (i < leftLines->size()) {
        const DiffLineRef& lr = leftLines->at(i);
        if (!lr.matched) {
            ++i;
            continue;
        }
        const TextDifference& dStart = differences->at(lr.diffIdx);
        const int bid = dStart.movedBlockId;
        const int rStart = rightLineToPos.value(dStart.movedPairLine, -1);
        if (bid <= 0 || rStart < 0) {
            ++i;
            continue;
        }
        int j = i + 1;
        int rEnd = rStart + 1;
        while (j < leftLines->size() && leftLines->at(j).matched
               && leftLines->at(j).runId == lr.runId) {
            const TextDifference& dj = differences->at(leftLines->at(j).diffIdx);
            if (dj.movedBlockId != bid) break;
            const int rp = rightLineToPos.value(dj.movedPairLine, -1);
            if (rp >= rEnd) rEnd = rp + 1;
            ++j;
        }
        spans.append(MatchedSpan{bid, i, j, rStart, rEnd, lr.runId, rightLines->at(rStart).runId});
        i = j;
    }

    // (A) Bridge small gaps between consecutive co-directional moved spans in the same runs
    constexpr int kMaxBridgeGap = 4;
    for (int s = 0; s + 1 < spans.size(); ++s) {
        MatchedSpan& a = spans[s];
        MatchedSpan& b = spans[s + 1];
        if (a.lRun != b.lRun || a.rRun != b.rRun) continue;
        const int gapL = b.lStart - a.lEnd;
        const int gapR = b.rStart - a.rEnd;
        if (gapL < 0 || gapR < 0 || gapL > kMaxBridgeGap || gapR > kMaxBridgeGap) continue;
        if (gapL == 0 && gapR == 0) continue;

        bool gapClean = true;
        for (int p = a.lEnd; p < b.lStart; ++p) {
            if (leftLines->at(p).matched || leftLines->at(p).runId != a.lRun) {
                gapClean = false;
                break;
            }
        }
        for (int p = a.rEnd; gapClean && p < b.rStart; ++p) {
            if (rightLines->at(p).matched || rightLines->at(p).runId != a.rRun) {
                gapClean = false;
                break;
            }
        }
        if (!gapClean) continue;

        const int mergedId = a.blockId;
        const int paired = (std::min)(gapL, gapR);
        for (int k = 0; k < paired; ++k) {
            DiffLineRef& cl = (*leftLines)[a.lEnd + k];
            DiffLineRef& cr = (*rightLines)[a.rEnd + k];
            cl.matched = true;
            cr.matched = true;
            TextDifference& dL = (*differences)[cl.diffIdx];
            TextDifference& dR = (*differences)[cr.diffIdx];
            dL.moved = true;
            dL.movedModified = true;
            dL.movedBlockId = mergedId;
            dL.movedPairLine = cr.lineNumber;
            dR.moved = true;
            dR.movedModified = true;
            dR.movedBlockId = mergedId;
            dR.movedPairLine = cl.lineNumber;
        }
        const quint64 rightAnchor = rightLines->at(b.rStart).lineNumber;
        for (int k = paired; k < gapL; ++k) {
            DiffLineRef& cl = (*leftLines)[a.lEnd + k];
            cl.matched = true;
            TextDifference& dL = (*differences)[cl.diffIdx];
            dL.moved = true;
            dL.movedModified = false;
            dL.movedBlockId = mergedId;
            dL.movedPairLine = rightAnchor;
        }
        const quint64 leftAnchor = leftLines->at(b.lStart).lineNumber;
        for (int k = paired; k < gapR; ++k) {
            DiffLineRef& cr = (*rightLines)[a.rEnd + k];
            cr.matched = true;
            TextDifference& dR = (*differences)[cr.diffIdx];
            dR.moved = true;
            dR.movedModified = false;
            dR.movedBlockId = mergedId;
            dR.movedPairLine = leftAnchor;
        }

        // Unify b's blockId into a's blockId
        for (int p = b.lStart; p < b.lEnd; ++p) {
            (*differences)[leftLines->at(p).diffIdx].movedBlockId = mergedId;
        }
        for (int p = b.rStart; p < b.rEnd; ++p) {
            (*differences)[rightLines->at(p).diffIdx].movedBlockId = mergedId;
        }
        b.blockId = mergedId;
        b.lStart = a.lStart;
        b.rStart = a.rStart;
    }

    // (B) Absorb immediately adjacent edited boundary lines (e.g. renamed function signature)
    for (MatchedSpan& sp : spans) {
        while (sp.lStart > 0 && sp.rStart > 0) {
            DiffLineRef& cl = (*leftLines)[sp.lStart - 1];
            DiffLineRef& cr = (*rightLines)[sp.rStart - 1];
            if (cl.matched || cr.matched || cl.runId != sp.lRun || cr.runId != sp.rRun) break;
            if (!cl.nonEmpty || !cr.nonEmpty) break;
            if (lineSimilarity(cl.norm, cr.norm) < kMinPairLineSimilarity) break;
            cl.matched = true;
            cr.matched = true;
            TextDifference& dL = (*differences)[cl.diffIdx];
            TextDifference& dR = (*differences)[cr.diffIdx];
            dL.moved = true;
            dL.movedModified = true;
            dL.movedBlockId = sp.blockId;
            dL.movedPairLine = cr.lineNumber;
            dR.moved = true;
            dR.movedModified = true;
            dR.movedBlockId = sp.blockId;
            dR.movedPairLine = cl.lineNumber;
            --sp.lStart;
            --sp.rStart;
        }
        while (sp.lEnd < leftLines->size() && sp.rEnd < rightLines->size()) {
            DiffLineRef& cl = (*leftLines)[sp.lEnd];
            DiffLineRef& cr = (*rightLines)[sp.rEnd];
            if (cl.matched || cr.matched || cl.runId != sp.lRun || cr.runId != sp.rRun) break;
            if (!cl.nonEmpty || !cr.nonEmpty) break;
            if (lineSimilarity(cl.norm, cr.norm) < kMinPairLineSimilarity) break;
            cl.matched = true;
            cr.matched = true;
            TextDifference& dL = (*differences)[cl.diffIdx];
            TextDifference& dR = (*differences)[cr.diffIdx];
            dL.moved = true;
            dL.movedModified = true;
            dL.movedBlockId = sp.blockId;
            dL.movedPairLine = cr.lineNumber;
            dR.moved = true;
            dR.movedModified = true;
            dR.movedBlockId = sp.blockId;
            dR.movedPairLine = cl.lineNumber;
            ++sp.lEnd;
            ++sp.rEnd;
        }
    }
}

QVector<ApproxRun> collectUnmatchedRuns(const QVector<DiffLineRef>& lines)
{
    QVector<ApproxRun> runs;
    const int n = lines.size();
    int i = 0;
    while (i < n && runs.size() < kMaxApproxRuns) {
        if (lines.at(i).matched) {
            ++i;
            continue;
        }
        const int runId = lines.at(i).runId;
        const int start = i;
        int nonEmpty = 0;
        int nonBoilerplate = 0;
        while (i < n && !lines.at(i).matched && lines.at(i).runId == runId) {
            if (lines.at(i).nonEmpty) {
                ++nonEmpty;
                if (!isTrivialBoilerplate(lines.at(i).norm)) ++nonBoilerplate;
            }
            ++i;
        }
        int s = start;
        int e = i;
        while (s < e && !lines.at(s).nonEmpty) ++s;
        while (e > s && !lines.at(e - 1).nonEmpty) --e;
        if (nonEmpty < kMinApproxNonEmptyLines || nonBoilerplate < 2) continue;

        ApproxRun run;
        run.startPos = s;
        run.endPos = e;
        run.nonEmptyCount = nonEmpty;
        run.linePositions.reserve(e - s);
        run.normBytes.reserve(e - s);
        for (int p = s; p < e; ++p) {
            run.linePositions.append(p);
            run.normBytes.append(lines.at(p).normUtf8);
            if (lines.at(p).nonEmpty && !isTrivialBoilerplate(lines.at(p).norm)) {
                run.features.insert(lines.at(p).norm);
                const QVector<QString> toks = tokenizeForSimilarity(lines.at(p).norm);
                for (const QString& t : toks) {
                    if (t.size() >= 3) {
                        run.features.insert(QStringLiteral("t:") + t);
                    }
                }
            }
        }
        if (!run.features.isEmpty()) {
            runs.append(std::move(run));
        }
    }
    return runs;
}

void runApproxMovedPhase(QVector<TextDifference>* differences,
                         QVector<DiffLineRef>* leftLines,
                         QVector<DiffLineRef>* rightLines,
                         int* nextBlockId,
                         const CancelCallback& shouldCancel)
{
    QVector<ApproxRun> leftRuns = collectUnmatchedRuns(*leftLines);
    QVector<ApproxRun> rightRuns = collectUnmatchedRuns(*rightLines);
    if (leftRuns.isEmpty() || rightRuns.isEmpty()) return;

    QHash<QString, QVector<int>> featureToRight;
    for (int r = 0; r < rightRuns.size(); ++r) {
        for (const QString& f : std::as_const(rightRuns.at(r).features)) {
            QVector<int>& bucket = featureToRight[f];
            if (bucket.size() <= kMaxSeedOccurrences) {
                bucket.append(r);
            }
        }
    }

    QVector<ApproxCandidate> candidates;
    int tick = 0;

    for (int l = 0; l < leftRuns.size(); ++l) {
        if ((++tick & 63) == 0 && shouldCancel && shouldCancel()) return;
        const ApproxRun& lr = leftRuns.at(l);
        QHash<int, int> hitCounts;
        for (const QString& f : std::as_const(lr.features)) {
            const auto it = featureToRight.constFind(f);
            if (it == featureToRight.constEnd() || it.value().size() > kMaxSeedOccurrences) {
                continue;
            }
            for (const int r : it.value()) {
                hitCounts[r] += 1;
            }
        }

        // Evaluate top candidate right runs by shared feature hits
        QVector<QPair<int, int>> ranked;
        ranked.reserve(hitCounts.size());
        for (auto it = hitCounts.constBegin(); it != hitCounts.constEnd(); ++it) {
            ranked.append(qMakePair(it.value(), it.key()));
        }
        std::sort(ranked.begin(), ranked.end(),
                  [](const QPair<int, int>& a, const QPair<int, int>& b) {
                      return a.first != b.first ? a.first > b.first : a.second < b.second;
                  });
        const int evalLimit = (std::min)(static_cast<int>(ranked.size()), 8);
        for (int idx = 0; idx < evalLimit; ++idx) {
            const int r = ranked.at(idx).second;
            const ApproxRun& rr = rightRuns.at(r);
            const int minNonEmpty = (std::min)(lr.nonEmptyCount, rr.nonEmptyCount);
            const int maxNonEmpty = (std::max)(lr.nonEmptyCount, rr.nonEmptyCount);
            if (maxNonEmpty <= 0 || static_cast<double>(minNonEmpty) / maxNonEmpty < 0.50) {
                continue;
            }

            bool canceled = false;
            QVector<linediff::MatchPair> matches;
            linediff::myersMatches(lr.normBytes, 0, lr.normBytes.size(),
                                   rr.normBytes, 0, rr.normBytes.size(),
                                   2048, shouldCancel, &canceled, &matches);
            if (canceled) return;

            double matchedWeight = 0.0;
            int significantMatched = 0;
            QVector<QPair<int, int>> exactPairs;
            QVector<QPair<int, int>> modifiedPairs;

            auto scoreGap = [&](int a0, int a1, int b0, int b1) {
                const int paired = (std::min)(a1 - a0, b1 - b0);
                for (int k = 0; k < paired; ++k) {
                    const DiffLineRef& dl = leftLines->at(lr.linePositions.at(a0 + k));
                    const DiffLineRef& dr = rightLines->at(rr.linePositions.at(b0 + k));
                    if (!dl.nonEmpty || !dr.nonEmpty) continue;
                    const double sim = lineSimilarity(dl.norm, dr.norm);
                    if (sim >= kMinPairLineSimilarity) {
                        matchedWeight += sim;
                        modifiedPairs.append(qMakePair(a0 + k, b0 + k));
                        if (!isTrivialBoilerplate(dl.norm) || !isTrivialBoilerplate(dr.norm)) {
                            ++significantMatched;
                        }
                    }
                }
            };

            int curA = 0;
            int curB = 0;
            for (const linediff::MatchPair& m : std::as_const(matches)) {
                scoreGap(curA, m.a, curB, m.b);
                const DiffLineRef& dl = leftLines->at(lr.linePositions.at(m.a));
                if (dl.nonEmpty) {
                    matchedWeight += 1.0;
                    if (!isTrivialBoilerplate(dl.norm)) ++significantMatched;
                }
                exactPairs.append(qMakePair(m.a, m.b));
                curA = m.a + 1;
                curB = m.b + 1;
            }
            scoreGap(curA, lr.linePositions.size(), curB, rr.linePositions.size());

            const double score = matchedWeight / static_cast<double>(maxNonEmpty);
            if (score >= kMinApproxSimilarity && significantMatched >= 2) {
                ApproxCandidate cand;
                cand.leftRunIdx = l;
                cand.rightRunIdx = r;
                cand.score = score;
                cand.weight = maxNonEmpty;
                cand.exactPairs = std::move(exactPairs);
                cand.modifiedPairs = std::move(modifiedPairs);
                candidates.append(std::move(cand));
            }
        }
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const ApproxCandidate& a, const ApproxCandidate& b) {
                  const double wa = a.score * a.weight;
                  const double wb = b.score * b.weight;
                  if (std::fabs(wa - wb) > 1e-6) return wa > wb;
                  return a.score > b.score;
              });

    for (const ApproxCandidate& cand : std::as_const(candidates)) {
        ApproxRun& lr = leftRuns[cand.leftRunIdx];
        ApproxRun& rr = rightRuns[cand.rightRunIdx];
        if (lr.matched || rr.matched) continue;
        lr.matched = true;
        rr.matched = true;

        const int blockId = (*nextBlockId)++;
        QVector<quint64> pairForLeft(lr.linePositions.size(), 0);
        QVector<bool> modForLeft(lr.linePositions.size(), false);
        QVector<quint64> pairForRight(rr.linePositions.size(), 0);
        QVector<bool> modForRight(rr.linePositions.size(), false);

        for (const auto& p : cand.exactPairs) {
            const quint64 lineL = leftLines->at(lr.linePositions.at(p.first)).lineNumber;
            const quint64 lineR = rightLines->at(rr.linePositions.at(p.second)).lineNumber;
            pairForLeft[p.first] = lineR;
            modForLeft[p.first] = false;
            pairForRight[p.second] = lineL;
            modForRight[p.second] = false;
        }
        for (const auto& p : cand.modifiedPairs) {
            const quint64 lineL = leftLines->at(lr.linePositions.at(p.first)).lineNumber;
            const quint64 lineR = rightLines->at(rr.linePositions.at(p.second)).lineNumber;
            pairForLeft[p.first] = lineR;
            modForLeft[p.first] = true;
            pairForRight[p.second] = lineL;
            modForRight[p.second] = true;
        }

        const quint64 fallbackRight = rightLines->at(rr.linePositions.first()).lineNumber;
        const quint64 fallbackLeft = leftLines->at(lr.linePositions.first()).lineNumber;
        quint64 lastRightAnchor = fallbackRight;
        for (int i = 0; i < lr.linePositions.size(); ++i) {
            if (pairForLeft.at(i) > 0) {
                lastRightAnchor = pairForLeft.at(i);
            } else {
                pairForLeft[i] = lastRightAnchor;
            }
            DiffLineRef& ref = (*leftLines)[lr.linePositions.at(i)];
            ref.matched = true;
            TextDifference& d = (*differences)[ref.diffIdx];
            d.moved = true;
            d.movedModified = modForLeft.at(i);
            d.movedBlockId = blockId;
            d.movedPairLine = pairForLeft.at(i);
        }

        quint64 lastLeftAnchor = fallbackLeft;
        for (int j = 0; j < rr.linePositions.size(); ++j) {
            if (pairForRight.at(j) > 0) {
                lastLeftAnchor = pairForRight.at(j);
            } else {
                pairForRight[j] = lastLeftAnchor;
            }
            DiffLineRef& ref = (*rightLines)[rr.linePositions.at(j)];
            ref.matched = true;
            TextDifference& d = (*differences)[ref.diffIdx];
            d.moved = true;
            d.movedModified = modForRight.at(j);
            d.movedBlockId = blockId;
            d.movedPairLine = pairForRight.at(j);
        }
    }
}

} // namespace

void annotateMovedBlocks(QVector<TextDifference>* differences,
                         const TextCompareOptions& options,
                         const CancelCallback& shouldCancel)
{
    if (!differences || differences->isEmpty()) {
        return;
    }
    for (TextDifference& d : *differences) {
        d.moved = false;
        d.movedModified = false;
        d.movedBlockId = 0;
        d.movedPairLine = 0;
    }
    if (differences->size() < 2) {
        return;
    }

    QVector<DiffLineRef> leftLines;
    QVector<DiffLineRef> rightLines;
    collectSideLines(*differences, LeftOnly, options, &leftLines);
    collectSideLines(*differences, RightOnly, options, &rightLines);
    if (leftLines.isEmpty() || rightLines.isEmpty()) {
        return;
    }

    int nextBlockId = 1;
    runExactSubBlockPhase(differences, &leftLines, &rightLines, &nextBlockId, shouldCancel);
    if (shouldCancel && shouldCancel()) return;
    coalesceAndExtendMovedBlocks(differences, &leftLines, &rightLines);
    if (shouldCancel && shouldCancel()) return;
    runApproxMovedPhase(differences, &leftLines, &rightLines, &nextBlockId, shouldCancel);

    // Compact block IDs to 1..K in document order so UI never displays skipped numbers like #2
    QHash<int, int> compactId;
    int seq = 1;
    for (TextDifference& d : *differences) {
        if (!d.moved || d.movedBlockId <= 0) continue;
        auto it = compactId.constFind(d.movedBlockId);
        if (it == compactId.constEnd()) {
            compactId.insert(d.movedBlockId, seq);
            d.movedBlockId = seq++;
        } else {
            d.movedBlockId = it.value();
        }
    }
}

} // namespace textcompare
