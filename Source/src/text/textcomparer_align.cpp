#include "textcomparer_internal.h"

#include <utility>

namespace textcompare {
namespace detail {

void compareSegmentRange(const QVector<TextSegment>& left,
                         int a0,
                         int a1,
                         const QVector<TextSegment>& right,
                         int b0,
                         int b1,
                         const QVector<bool>* isolatedA,
                         const QVector<bool>* isolatedB,
                         const TextCompareOptions& options,
                         const CancelCallback& shouldCancel,
                         const std::function<bool()>& shouldStopEarly,
                         bool* canceled,
                         const DifferenceEmitter& emitDiff)
{
    if (canceled) *canceled = false;
    if (a0 >= a1 && b0 >= b1) return;

    const auto isIsoA = [&](int idx) {
        return isolatedA && idx >= 0 && idx < isolatedA->size() && isolatedA->at(idx);
    };
    const auto isIsoB = [&](int idx) {
        return isolatedB && idx >= 0 && idx < isolatedB->size() && isolatedB->at(idx);
    };

    const auto emitPlainGap = [&](int ga0, int ga1, int gb0, int gb1,
                                  quint64 nextLineA, quint64 nextLineB) {
        if (options.neverAlignDiffs) {
            const quint64 gapStartB = gb0 < right.size() ? right.at(gb0).lineNumber : nextLineB;
            for (int i = ga0; i < ga1; ++i) emitDiff(LeftOnly, &left.at(i), 0, 0, gapStartB, false);
            for (int j = gb0; j < gb1; ++j) emitDiff(RightOnly, 0, &right.at(j), nextLineA, 0, false);
            return;
        }
        const int lenA = ga1 - ga0;
        const int lenB = gb1 - gb0;
        const int paired = qMin(lenA, lenB);
        for (int k = 0; k < paired; ++k) emitDiff(Modified, &left.at(ga0 + k), &right.at(gb0 + k), 0, 0, false);
        for (int k = paired; k < lenA; ++k) emitDiff(LeftOnly, &left.at(ga0 + k), 0, 0, nextLineB, false);
        for (int k = paired; k < lenB; ++k) emitDiff(RightOnly, 0, &right.at(gb0 + k), nextLineA, 0, false);
    };

    const auto emitFreeGap = [&](int ga0, int ga1, int gb0, int gb1) {
        if (ga0 >= ga1 && gb0 >= gb1) return;
        const quint64 nextLineA = ga1 < left.size() ? left.at(ga1).lineNumber : 0;
        const quint64 nextLineB = gb1 < right.size() ? right.at(gb1).lineNumber : 0;
        const int lenA = ga1 - ga0;
        const int lenB = gb1 - gb0;
        if (!options.neverAlignDiffs
            && options.alignMode == AlignMode::Standard
            && options.useCloseness
            && lenA > 0 && lenB > 0
            && (lenA > 1 || lenB > 1)
            && static_cast<qint64>(lenA) * static_cast<qint64>(lenB) <= 4096) {
            const QVector<AlignPair> close = closenessPairs(left, ga0, ga1, right, gb0, gb1);
            if (!close.isEmpty()) {
                int subA = ga0;
                int subB = gb0;
                for (const AlignPair& pair : close) {
                    const quint64 subNextA = left.at(pair.a).lineNumber;
                    const quint64 subNextB = right.at(pair.b).lineNumber;
                    emitPlainGap(subA, pair.a, subB, pair.b, subNextA, subNextB);
                    emitDiff(Modified, &left.at(pair.a), &right.at(pair.b), 0, 0, false);
                    subA = pair.a + 1;
                    subB = pair.b + 1;
                }
                emitPlainGap(subA, ga1, subB, gb1, nextLineA, nextLineB);
                return;
            }
        }
        emitPlainGap(ga0, ga1, gb0, gb1, nextLineA, nextLineB);
    };

    bool hasIsoInRange = false;
    if (isolatedA) {
        for (int i = a0; i < a1; ++i) { if (isIsoA(i)) { hasIsoInRange = true; break; } }
    }
    if (!hasIsoInRange && isolatedB) {
        for (int j = b0; j < b1; ++j) { if (isIsoB(j)) { hasIsoInRange = true; break; } }
    }

    const auto emitGap = [&](int ga0, int ga1, int gb0, int gb1) {
        if (!hasIsoInRange) {
            emitFreeGap(ga0, ga1, gb0, gb1);
            return;
        }
        int pa = ga0;
        int pb = gb0;
        while (pa < ga1 || pb < gb1) {
            if (pb < gb1 && isIsoB(pb)) {
                const quint64 insA = pa < left.size() ? left.at(pa).lineNumber : 0;
                while (pb < gb1 && isIsoB(pb)) {
                    emitDiff(RightOnly, 0, &right.at(pb), insA, 0, false);
                    ++pb;
                }
                continue;
            }
            if (pa < ga1 && isIsoA(pa)) {
                const quint64 insB = pb < right.size() ? right.at(pb).lineNumber : 0;
                while (pa < ga1 && isIsoA(pa)) {
                    emitDiff(LeftOnly, &left.at(pa), 0, 0, insB, false);
                    ++pa;
                }
                continue;
            }
            int na = pa;
            while (na < ga1 && !isIsoA(na)) ++na;
            int nb = pb;
            while (nb < gb1 && !isIsoB(nb)) ++nb;
            emitFreeGap(pa, na, pb, nb);
            pa = na;
            pb = nb;
        }
    };

    const int maxSteps = qBound(256, options.skewTolerance * 2, 100000);
    QVector<AlignPair> matches;
    bool localCanceled = false;
    if (!hasIsoInRange) {
        if (options.alignMode == AlignMode::Patience) {
            patienceMatches(left, a0, a1, right, b0, b1, maxSteps, shouldCancel, &localCanceled, &matches);
        } else if (options.alignMode == AlignMode::Standard) {
            histogramMatches(left, a0, a1, right, b0, b1, maxSteps, shouldCancel, &localCanceled, &matches);
        } else {
            myersMatches(left, a0, a1, right, b0, b1, maxSteps, shouldCancel, &localCanceled, &matches);
        }
    } else {
        QVector<TextSegment> filtA;
        QVector<int> mapA;
        filtA.reserve(a1 - a0);
        mapA.reserve(a1 - a0);
        for (int i = a0; i < a1; ++i) {
            if (!isIsoA(i)) { filtA.append(left.at(i)); mapA.append(i); }
        }
        QVector<TextSegment> filtB;
        QVector<int> mapB;
        filtB.reserve(b1 - b0);
        mapB.reserve(b1 - b0);
        for (int j = b0; j < b1; ++j) {
            if (!isIsoB(j)) { filtB.append(right.at(j)); mapB.append(j); }
        }
        QVector<AlignPair> filtMatches;
        if (options.alignMode == AlignMode::Patience) {
            patienceMatches(filtA, 0, filtA.size(), filtB, 0, filtB.size(), maxSteps, shouldCancel, &localCanceled, &filtMatches);
        } else if (options.alignMode == AlignMode::Standard) {
            histogramMatches(filtA, 0, filtA.size(), filtB, 0, filtB.size(), maxSteps, shouldCancel, &localCanceled, &filtMatches);
        } else {
            myersMatches(filtA, 0, filtA.size(), filtB, 0, filtB.size(), maxSteps, shouldCancel, &localCanceled, &filtMatches);
        }
        matches.reserve(filtMatches.size());
        for (const AlignPair& m : std::as_const(filtMatches)) {
            matches.append(AlignPair{ mapA.at(m.a), mapB.at(m.b) });
        }
    }
    if (localCanceled) {
        if (canceled) *canceled = true;
        return;
    }

    int curA = a0;
    int curB = b0;
    for (const AlignPair& m : std::as_const(matches)) {
        emitGap(curA, m.a, curB, m.b);
        if (!options.hideMinor && rawSegmentsDiffer(left.at(m.a), right.at(m.b), options)) {
            emitDiff(Modified, &left.at(m.a), &right.at(m.b), 0, 0, true);
        }
        if (shouldStopEarly && shouldStopEarly()) return;
        curA = m.a + 1;
        curB = m.b + 1;
    }
    emitGap(curA, a1, curB, b1);
}

} // namespace detail

} // namespace textcompare
