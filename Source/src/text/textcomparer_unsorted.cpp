#include "textcomparer_internal.h"
#include "linediff.h"

#include <QHash>
#include <QVector>

#include <utility>

namespace textcompare {
namespace detail {
namespace {

struct RightQueueBucket {
    QByteArray key;
    QVector<int> indices;
    int head = 0;
};

QByteArray rawMatchKey(const TextSegment& seg, const TextCompareOptions& options)
{
    if (!options.compareEol || seg.rawEol.isEmpty()) {
        return seg.rawBody;
    }
    QByteArray key;
    key.reserve(seg.rawBody.size() + 1 + seg.rawEol.size());
    key.append(seg.rawBody);
    key.append('\0');
    key.append(seg.rawEol);
    return key;
}

void pushBucket(QHash<quint64, QVector<RightQueueBucket>>& map,
                const QByteArray& key,
                int rightIndex)
{
    const quint64 h = linediff::hashLine64(key);
    QVector<RightQueueBucket>& chain = map[h];
    for (RightQueueBucket& b : chain) {
        if (b.key == key) {
            b.indices.append(rightIndex);
            return;
        }
    }
    RightQueueBucket created;
    created.key = key;
    created.indices.append(rightIndex);
    chain.append(std::move(created));
}

int popUnusedFromBucket(QHash<quint64, QVector<RightQueueBucket>>& map,
                        const QByteArray& key,
                        const QVector<bool>& rightUsed)
{
    const quint64 h = linediff::hashLine64(key);
    auto it = map.find(h);
    if (it == map.end()) return -1;
    QVector<RightQueueBucket>& chain = it.value();
    for (RightQueueBucket& b : chain) {
        if (b.key != key) continue;
        while (b.head < b.indices.size()) {
            const int idx = b.indices.at(b.head++);
            if (!rightUsed.at(idx)) return idx;
        }
        return -1;
    }
    return -1;
}

} // namespace

void compareUnsortedSegments(const QVector<TextSegment>& left,
                             const QVector<TextSegment>& right,
                             const TextCompareOptions& options,
                             const CancelCallback& shouldCancel,
                             const std::function<bool()>& shouldStopEarly,
                             bool* canceled,
                             const DifferenceEmitter& emitDiff)
{
    if (canceled) *canceled = false;
    const int leftCount = left.size();
    const int rightCount = right.size();
    if (leftCount == 0 && rightCount == 0) return;

    QVector<int> leftMatchedRight(leftCount, -1);
    QVector<bool> leftMinorPair(leftCount, false);
    QVector<bool> rightUsed(rightCount, false);

    // Pass 1: Pair exact raw-identical lines first (xxHash64 + exact collision check)
    // so identical lines are never falsely flagged as minor diffs when an exact match exists.
    QHash<quint64, QVector<RightQueueBucket>> exactBuckets;
    exactBuckets.reserve(rightCount);
    for (int j = 0; j < rightCount; ++j) {
        if ((j & 1023) == 0 && shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return;
        }
        pushBucket(exactBuckets, rawMatchKey(right.at(j), options), j);
    }

    int unmatchedLeftCount = 0;
    for (int i = 0; i < leftCount; ++i) {
        if ((i & 1023) == 0 && shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return;
        }
        const QByteArray key = rawMatchKey(left.at(i), options);
        const int j = popUnusedFromBucket(exactBuckets, key, rightUsed);
        if (j >= 0 && left.at(i).normalized == right.at(j).normalized) {
            leftMatchedRight[i] = j;
            rightUsed[j] = true;
        } else {
            ++unmatchedLeftCount;
        }
    }
    exactBuckets.clear();

    // Pass 2: Pair remaining unmatched lines by normalized fingerprint (multiset exact multiplicity)
    if (unmatchedLeftCount > 0) {
        QHash<quint64, QVector<RightQueueBucket>> normBuckets;
        normBuckets.reserve(rightCount);
        for (int j = 0; j < rightCount; ++j) {
            if ((j & 1023) == 0 && shouldCancel && shouldCancel()) {
                if (canceled) *canceled = true;
                return;
            }
            if (!rightUsed.at(j)) {
                pushBucket(normBuckets, right.at(j).normalized, j);
            }
        }

        for (int i = 0; i < leftCount; ++i) {
            if ((i & 1023) == 0 && shouldCancel && shouldCancel()) {
                if (canceled) *canceled = true;
                return;
            }
            if (leftMatchedRight.at(i) >= 0) continue;
            const int j = popUnusedFromBucket(normBuckets, left.at(i).normalized, rightUsed);
            if (j >= 0) {
                leftMatchedRight[i] = j;
                rightUsed[j] = true;
                if (rawSegmentsDiffer(left.at(i), right.at(j), options)) {
                    leftMinorPair[i] = true;
                }
            }
        }
    }

    // Pass 3: Emit differences deterministically (Left minor/unmatched in lineA order, then Right unmatched in lineB order)
    for (int i = 0; i < leftCount; ++i) {
        if ((i & 1023) == 0 && shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return;
        }
        const int pairedJ = leftMatchedRight.at(i);
        if (pairedJ < 0) {
            emitDiff(LeftOnly, &left.at(i), nullptr, 0, 0, false);
            if (shouldStopEarly && shouldStopEarly()) return;
        } else if (leftMinorPair.at(i) && !options.hideMinor) {
            emitDiff(Modified, &left.at(i), &right.at(pairedJ), 0, 0, true);
            if (shouldStopEarly && shouldStopEarly()) return;
        }
    }

    for (int j = 0; j < rightCount; ++j) {
        if ((j & 1023) == 0 && shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return;
        }
        if (!rightUsed.at(j)) {
            emitDiff(RightOnly, nullptr, &right.at(j), 0, 0, false);
            if (shouldStopEarly && shouldStopEarly()) return;
        }
    }
}

} // namespace detail
} // namespace textcompare
