#include "linediff.h"

#include <QHash>

#include <algorithm>

namespace linediff {
namespace {

constexpr int kMaxRecursionDepth = 2048;

bool findUniqueAnchors(const QVector<QByteArray>& seqA,
                       int a0,
                       int a1,
                       const QVector<QByteArray>& seqB,
                       int b0,
                       int b1,
                       QVector<MatchPair>* anchorsOut)
{
    anchorsOut->clear();
    QHash<QByteArray, int> posA;
    posA.reserve(a1 - a0);
    for (int i = a0; i < a1; ++i) {
        const QByteArray& key = seqA.at(i);
        auto it = posA.find(key);
        if (it == posA.end()) posA.insert(key, i);
        else it.value() = -1;
    }
    QHash<QByteArray, int> posB;
    posB.reserve(b1 - b0);
    for (int j = b0; j < b1; ++j) {
        const QByteArray& key = seqB.at(j);
        if (!posA.contains(key)) continue;
        auto it = posB.find(key);
        if (it == posB.end()) posB.insert(key, j);
        else it.value() = -1;
    }
    QVector<MatchPair> uniques;
    for (int i = a0; i < a1; ++i) {
        const QByteArray& key = seqA.at(i);
        if (posA.value(key, -1) != i) continue;
        const int j = posB.value(key, -1);
        if (j >= b0) uniques.append({i, j});
    }
    if (uniques.isEmpty()) return false;

    QVector<int> tails;
    QVector<int> prev(uniques.size(), -1);
    tails.reserve(uniques.size());
    for (int idx = 0; idx < uniques.size(); ++idx) {
        const int targetB = uniques.at(idx).b;
        int lo = 0;
        int hi = tails.size();
        while (lo < hi) {
            const int mid = lo + (hi - lo) / 2;
            if (uniques.at(tails.at(mid)).b < targetB) lo = mid + 1;
            else hi = mid;
        }
        if (lo > 0) prev[idx] = tails.at(lo - 1);
        if (lo == tails.size()) tails.append(idx);
        else tails[lo] = idx;
    }
    anchorsOut->reserve(tails.size());
    for (int cur = tails.last(); cur >= 0; cur = prev.at(cur)) {
        anchorsOut->append(uniques.at(cur));
    }
    std::reverse(anchorsOut->begin(), anchorsOut->end());
    return !anchorsOut->isEmpty();
}

void myersMatchesImpl(const QVector<QByteArray>& seqA,
                      int a0,
                      int a1,
                      const QVector<QByteArray>& seqB,
                      int b0,
                      int b1,
                      int maxSteps,
                      int depth,
                      bool allowAnchorFallback,
                      const CancelCallback& shouldCancel,
                      bool* canceled,
                      QVector<MatchPair>* out)
{
    if (*canceled) return;
    while (a0 < a1 && b0 < b1 && seqA.at(a0) == seqB.at(b0)) {
        out->append({a0, b0});
        ++a0;
        ++b0;
    }
    QVector<MatchPair> suffix;
    while (a0 < a1 && b0 < b1 && seqA.at(a1 - 1) == seqB.at(b1 - 1)) {
        suffix.append({a1 - 1, b1 - 1});
        --a1;
        --b1;
    }
    const auto flushSuffix = [&]() {
        for (int i = suffix.size() - 1; i >= 0; --i) {
            out->append(suffix.at(i));
        }
    };
    if (a0 >= a1 || b0 >= b1 || depth >= kMaxRecursionDepth) {
        flushSuffix();
        return;
    }
    if (shouldCancel && shouldCancel()) {
        *canceled = true;
        return;
    }

    const int n = a1 - a0;
    const int m = b1 - b0;
    const int delta = n - m;
    const bool odd = (delta & 1) != 0;
    const int maxD = qMin((n + m + 1) / 2, qMax(1, maxSteps));

    // When the length gap alone exceeds Myers' step budget, split via unique anchors first
    // so large insertions/deletions (e.g. >8k lines) never collapse to zero matches.
    if (allowAnchorFallback && qAbs(delta) > 2 * maxD) {
        QVector<MatchPair> anchors;
        if (findUniqueAnchors(seqA, a0, a1, seqB, b0, b1, &anchors)) {
            int curA = a0;
            int curB = b0;
            for (const MatchPair& anchor : anchors) {
                myersMatchesImpl(seqA, curA, anchor.a, seqB, curB, anchor.b,
                                 maxSteps, depth + 1, true, shouldCancel, canceled, out);
                if (*canceled) return;
                out->append(anchor);
                curA = anchor.a + 1;
                curB = anchor.b + 1;
            }
            myersMatchesImpl(seqA, curA, a1, seqB, curB, b1,
                             maxSteps, depth + 1, true, shouldCancel, canceled, out);
            if (*canceled) return;
            flushSuffix();
            return;
        }
    }
    const int offset = maxD + 1;
    QVector<int> vf(2 * maxD + 3, 0);
    QVector<int> vb(2 * maxD + 3, 0);

    bool found = false;
    int snakeA0 = a0;
    int snakeB0 = b0;
    int snakeA1 = a0;
    int snakeB1 = b0;

    for (int d = 0; d <= maxD && !found; ++d) {
        if ((d & 63) == 0 && shouldCancel && shouldCancel()) {
            *canceled = true;
            return;
        }
        // Forward frontier
        for (int k = -d; k <= d; k += 2) {
            int x = 0;
            if (k == -d || (k != d && vf.at(offset + k - 1) < vf.at(offset + k + 1))) {
                x = vf.at(offset + k + 1);
            } else {
                x = vf.at(offset + k - 1) + 1;
            }
            int y = x - k;
            const int xStart = x;
            const int yStart = y;
            while (x >= 0 && y >= 0 && x < n && y < m && seqA.at(a0 + x) == seqB.at(b0 + y)) {
                ++x;
                ++y;
            }
            vf[offset + k] = x;
            if (odd) {
                const int c = delta - k;
                if (c >= -(d - 1) && c <= (d - 1)
                    && vf.at(offset + k) + vb.at(offset + c) >= n) {
                    snakeA0 = qBound(a0, a0 + xStart, a1);
                    snakeB0 = qBound(b0, b0 + yStart, b1);
                    snakeA1 = qBound(snakeA0, a0 + x, a1);
                    snakeB1 = qBound(snakeB0, b0 + y, b1);
                    found = true;
                    break;
                }
            }
        }
        if (found) break;

        // Backward frontier
        for (int c = -d; c <= d; c += 2) {
            int rx = 0;
            if (c == -d || (c != d && vb.at(offset + c - 1) < vb.at(offset + c + 1))) {
                rx = vb.at(offset + c + 1);
            } else {
                rx = vb.at(offset + c - 1) + 1;
            }
            int ry = rx - c;
            const int rxStart = rx;
            const int ryStart = ry;
            while (rx >= 0 && ry >= 0 && rx < n && ry < m
                   && seqA.at(a1 - 1 - rx) == seqB.at(b1 - 1 - ry)) {
                ++rx;
                ++ry;
            }
            vb[offset + c] = rx;
            if (!odd) {
                const int k = delta - c;
                if (k >= -d && k <= d
                    && vf.at(offset + k) + vb.at(offset + c) >= n) {
                    snakeA0 = qBound(a0, a0 + (n - rx), a1);
                    snakeB0 = qBound(b0, b0 + (m - ry), b1);
                    snakeA1 = qBound(snakeA0, a0 + (n - rxStart), a1);
                    snakeB1 = qBound(snakeB0, b0 + (m - ryStart), b1);
                    found = true;
                    break;
                }
            }
        }
    }

    if (found) {
        const bool leftShrink = (snakeA0 - a0) + (snakeB0 - b0) < n + m;
        const bool rightShrink = (a1 - snakeA1) + (b1 - snakeB1) < n + m;
        if (leftShrink) {
            myersMatchesImpl(seqA, a0, snakeA0, seqB, b0, snakeB0,
                             maxSteps, depth + 1, allowAnchorFallback, shouldCancel, canceled, out);
            if (*canceled) return;
        }
        for (int i = snakeA0, j = snakeB0; i < snakeA1 && j < snakeB1; ++i, ++j) {
            if (seqA.at(i) == seqB.at(j)) {
                out->append({i, j});
            }
        }
        if (rightShrink) {
            myersMatchesImpl(seqA, snakeA1, a1, seqB, snakeB1, b1,
                             maxSteps, depth + 1, allowAnchorFallback, shouldCancel, canceled, out);
            if (*canceled) return;
        }
    } else if (allowAnchorFallback) {
        QVector<MatchPair> anchors;
        if (findUniqueAnchors(seqA, a0, a1, seqB, b0, b1, &anchors)) {
            int curA = a0;
            int curB = b0;
            for (const MatchPair& anchor : anchors) {
                myersMatchesImpl(seqA, curA, anchor.a, seqB, curB, anchor.b,
                                 maxSteps, depth + 1, true, shouldCancel, canceled, out);
                if (*canceled) return;
                out->append(anchor);
                curA = anchor.a + 1;
                curB = anchor.b + 1;
            }
            myersMatchesImpl(seqA, curA, a1, seqB, curB, b1,
                             maxSteps, depth + 1, true, shouldCancel, canceled, out);
            if (*canceled) return;
        }
    }
    flushSuffix();
}

void patienceMatchesImpl(const QVector<QByteArray>& seqA,
                         int a0,
                         int a1,
                         const QVector<QByteArray>& seqB,
                         int b0,
                         int b1,
                         int maxSteps,
                         int depth,
                         const CancelCallback& shouldCancel,
                         bool* canceled,
                         QVector<MatchPair>* out)
{
    if (*canceled) return;
    while (a0 < a1 && b0 < b1 && seqA.at(a0) == seqB.at(b0)) {
        out->append({a0, b0});
        ++a0;
        ++b0;
    }
    QVector<MatchPair> suffix;
    while (a0 < a1 && b0 < b1 && seqA.at(a1 - 1) == seqB.at(b1 - 1)) {
        suffix.append({a1 - 1, b1 - 1});
        --a1;
        --b1;
    }
    const auto flushSuffix = [&]() {
        for (int i = suffix.size() - 1; i >= 0; --i) {
            out->append(suffix.at(i));
        }
    };
    if (a0 >= a1 || b0 >= b1) {
        flushSuffix();
        return;
    }
    if (depth >= kMaxRecursionDepth) {
        myersMatchesImpl(seqA, a0, a1, seqB, b0, b1, maxSteps, 0, false, shouldCancel, canceled, out);
        if (*canceled) return;
        flushSuffix();
        return;
    }
    if (shouldCancel && shouldCancel()) {
        *canceled = true;
        return;
    }

    QHash<QByteArray, int> posA;
    posA.reserve(a1 - a0);
    for (int i = a0; i < a1; ++i) {
        const QByteArray& key = seqA.at(i);
        auto it = posA.find(key);
        if (it == posA.end()) {
            posA.insert(key, i);
        } else {
            it.value() = -1;
        }
    }

    QHash<QByteArray, int> posB;
    posB.reserve(b1 - b0);
    for (int j = b0; j < b1; ++j) {
        const QByteArray& key = seqB.at(j);
        if (!posA.contains(key)) continue;
        auto it = posB.find(key);
        if (it == posB.end()) {
            posB.insert(key, j);
        } else {
            it.value() = -1;
        }
    }

    QVector<MatchPair> uniques;
    for (int i = a0; i < a1; ++i) {
        const QByteArray& key = seqA.at(i);
        if (posA.value(key, -1) != i) continue;
        const int j = posB.value(key, -1);
        if (j >= b0) {
            uniques.append({i, j});
        }
    }

    if (uniques.isEmpty()) {
        myersMatchesImpl(seqA, a0, a1, seqB, b0, b1, maxSteps, 0, false, shouldCancel, canceled, out);
        if (*canceled) return;
        flushSuffix();
        return;
    }

    QVector<int> tails;
    QVector<int> prev(uniques.size(), -1);
    tails.reserve(uniques.size());
    for (int idx = 0; idx < uniques.size(); ++idx) {
        const int targetB = uniques.at(idx).b;
        int lo = 0;
        int hi = tails.size();
        while (lo < hi) {
            const int mid = lo + (hi - lo) / 2;
            if (uniques.at(tails.at(mid)).b < targetB) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (lo > 0) prev[idx] = tails.at(lo - 1);
        if (lo == tails.size()) {
            tails.append(idx);
        } else {
            tails[lo] = idx;
        }
    }

    QVector<MatchPair> anchors;
    anchors.reserve(tails.size());
    for (int cur = tails.last(); cur >= 0; cur = prev.at(cur)) {
        anchors.append(uniques.at(cur));
    }
    std::reverse(anchors.begin(), anchors.end());

    int curA = a0;
    int curB = b0;
    for (const MatchPair& anchor : anchors) {
        patienceMatchesImpl(seqA, curA, anchor.a, seqB, curB, anchor.b,
                            maxSteps, depth + 1, shouldCancel, canceled, out);
        if (*canceled) return;
        out->append(anchor);
        curA = anchor.a + 1;
        curB = anchor.b + 1;
    }
    patienceMatchesImpl(seqA, curA, a1, seqB, curB, b1,
                        maxSteps, depth + 1, shouldCancel, canceled, out);
    if (*canceled) return;
    flushSuffix();
}

} // namespace

void myersMatches(const QVector<QByteArray>& seqA,
                  int a0,
                  int a1,
                  const QVector<QByteArray>& seqB,
                  int b0,
                  int b1,
                  int maxSteps,
                  const CancelCallback& shouldCancel,
                  bool* canceled,
                  QVector<MatchPair>* out)
{
    if (!canceled || !out) return;
    myersMatchesImpl(seqA, a0, a1, seqB, b0, b1, maxSteps, 0, true, shouldCancel, canceled, out);
}

void patienceMatches(const QVector<QByteArray>& seqA,
                     int a0,
                     int a1,
                     const QVector<QByteArray>& seqB,
                     int b0,
                     int b1,
                     int maxSteps,
                     const CancelCallback& shouldCancel,
                     bool* canceled,
                     QVector<MatchPair>* out)
{
    if (!canceled || !out) return;
    patienceMatchesImpl(seqA, a0, a1, seqB, b0, b1, maxSteps, 0, shouldCancel, canceled, out);
}

} // namespace linediff
