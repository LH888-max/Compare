#include "tablecomparer_internal.h"

#include "xxhash.h"

#include <QHash>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tablecompare {
namespace detail {
namespace {

constexpr int kChunkMaxRows = 50000;
constexpr int kSimilarityWindow = 64;
constexpr int kMaxInvertedCols = 3;
constexpr int kMaxBucketEntries = 8;
constexpr int kMaxCandidatesPerRow = 96;
constexpr int kMaxPairwiseChecks = 200000;
constexpr int kMaxComparableCols = 256;

qint64 estimateRecordBytes(const TableRecord& rec)
{
    qint64 bytes = 256 + rec.matchKey.size()
        + static_cast<qint64>(rec.key.size() + rec.preview.size()) * 2;
    for (const QByteArray& f : rec.fields) {
        bytes += 32 + f.size();
    }
    return bytes;
}

quint64 computeRowFingerprint(const TableRecord& rec, const TableCompareOptions& options)
{
    XXH64_state_t* state = XXH64_createState();
    if (!state) {
        return 0;
    }
    XXH64_reset(state, 0x9E3779B97F4A7C15ULL);
    int lastNonEmpty = -1;
    for (int c = rec.fields.size() - 1; c >= 0; --c) {
        if (!isIgnoredColumn(c, options) && !rec.fields.at(c).isEmpty()) {
            lastNonEmpty = c;
            break;
        }
    }
    for (int c = 0; c <= lastNonEmpty; ++c) {
        if (isIgnoredColumn(c, options)) {
            continue;
        }
        const QByteArray& f = rec.fields.at(c);
        const quint32 colIdx = static_cast<quint32>(c);
        const quint32 len = static_cast<quint32>(f.size());
        XXH64_update(state, &colIdx, sizeof(colIdx));
        XXH64_update(state, &len, sizeof(len));
        if (len > 0) {
            XXH64_update(state, f.constData(), static_cast<size_t>(len));
        }
    }
    const quint64 hash = XXH64_digest(state);
    XXH64_freeState(state);
    return hash;
}

quint64 hashColumnCell(int col, const QByteArray& field)
{
    XXH64_state_t* state = XXH64_createState();
    if (!state) {
        return 0;
    }
    XXH64_reset(state, 0xBF58476D1CE4E5B9ULL ^ static_cast<quint64>(col));
    if (!field.isEmpty()) {
        XXH64_update(state, field.constData(), static_cast<size_t>(field.size()));
    }
    const quint64 hash = XXH64_digest(state);
    XXH64_freeState(state);
    return hash;
}

struct SimilarityScore {
    double jaccard = 0.0;
    int importantHits = 0;
    int matchedCols = 0;
    int activeCols = 0;
};

SimilarityScore computeRowSimilarity(const TableRecord& left,
                                     const TableRecord& right,
                                     const TableCompareOptions& options)
{
    SimilarityScore out;
    const int maxCols = qMin(kMaxComparableCols, qMax(left.fields.size(), right.fields.size()));
    for (int c = 0; c < maxCols; ++c) {
        if (isIgnoredColumn(c, options)) {
            continue;
        }
        const QByteArray lVal = c < left.fields.size() ? left.fields.at(c) : QByteArray();
        const QByteArray rVal = c < right.fields.size() ? right.fields.at(c) : QByteArray();
        const bool lNonEmpty = !lVal.isEmpty();
        const bool rNonEmpty = !rVal.isEmpty();
        if (!lNonEmpty && !rNonEmpty) {
            continue;
        }
        ++out.activeCols;
        if (lNonEmpty && rNonEmpty && fieldsEquivalent(lVal, rVal, c, options)) {
            ++out.matchedCols;
            if (!isUnimportantColumn(c, options)) {
                ++out.importantHits;
            }
        }
    }
    out.jaccard = out.activeCols > 0
        ? static_cast<double>(out.matchedCols) / static_cast<double>(out.activeCols)
        : 0.0;
    return out;
}

bool passesSimilarityThreshold(const SimilarityScore& score)
{
    if (score.matchedCols <= 0 || score.activeCols <= 0) {
        return false;
    }
    const double minThreshold = score.activeCols <= 2 ? 0.5 : 0.4;
    return score.jaccard + 1e-9 >= minThreshold;
}

struct CandidatePair {
    int pL = 0;
    int pR = 0;
    double score = 0.0;
    int importantHits = 0;
    quint64 rowDistance = 0;
};

struct EmitItem {
    enum Kind { MatchEqual, MatchModified, OnlyLeft, OnlyRight } kind = MatchEqual;
    int leftIdx = -1;
    int rightIdx = -1;
    quint64 sortPrimary = 0;
    quint64 sortSecondary = 0;
};

bool loadChunk(DelimitedRecordReader* reader,
               const TableCompareOptions& options,
               const QVector<int>& columnOrder,
               qint64 memoryBudgetBytes,
               CancelCallback shouldCancel,
               const std::function<void()>& updateProgress,
               QVector<TableRecord>* outRecords,
               QString* error,
               bool* canceled)
{
    outRecords->clear();
    qint64 usedBytes = 0;
    const QVector<int> noKeys;
    while (outRecords->size() < kChunkMaxRows && usedBytes < memoryBudgetBytes && !reader->atEnd()) {
        if ((outRecords->size() & 255) == 0 && shouldCancel && shouldCancel()) {
            *canceled = true;
            return false;
        }
        TableRecord record;
        if (!readRecord(reader, options, columnOrder, noKeys, &record, error)) {
            break;
        }
        usedBytes += estimateRecordBytes(record);
        outRecords->append(std::move(record));
        if ((outRecords->size() & 1023) == 0) {
            updateProgress();
        }
    }
    if (reader->canceled()) {
        *canceled = true;
        return false;
    }
    if (reader->failed()) {
        *error = reader->error();
        return false;
    }
    return error->isEmpty();
}

bool alignAndEmitChunk(
    const QVector<TableRecord>& leftRows,
    const QVector<TableRecord>& rightRows,
    const TableCompareOptions& options,
    CancelCallback shouldCancel,
    const std::function<void()>& updateProgress,
    const std::function<void(DifferenceKind, const TableRecord*, const TableRecord*)>& appendDifference,
    const std::function<void(const TableRecord*, const TableRecord*)>& appendEqual,
    const std::function<bool()>& shouldStop,
    bool* canceled)
{
    const int nL = leftRows.size();
    const int nR = rightRows.size();
    std::vector<int> leftPartner(static_cast<std::size_t>(nL), -1);
    std::vector<uint8_t> rightUsed(static_cast<std::size_t>(nR), 0);

    // Phase 1: Exact normalized row fingerprint (xxHash64) matching.
    QHash<quint64, QVector<int>> rightBuckets;
    rightBuckets.reserve(nR);
    for (int j = 0; j < nR; ++j) {
        if ((j & 255) == 0 && shouldCancel && shouldCancel()) {
            *canceled = true;
            return false;
        }
        const quint64 fp = computeRowFingerprint(rightRows.at(j), options);
        rightBuckets[fp].append(j);
    }

    for (int i = 0; i < nL; ++i) {
        if ((i & 255) == 0 && shouldCancel && shouldCancel()) {
            *canceled = true;
            return false;
        }
        const quint64 fp = computeRowFingerprint(leftRows.at(i), options);
        const auto it = rightBuckets.constFind(fp);
        if (it == rightBuckets.constEnd()) {
            continue;
        }
        const QVector<int>& bucket = it.value();
        for (int j : bucket) {
            if (rightUsed[static_cast<std::size_t>(j)]) {
                continue;
            }
            if (fieldsEqual(leftRows.at(i).fields, rightRows.at(j).fields, options)) {
                leftPartner[static_cast<std::size_t>(i)] = j;
                rightUsed[static_cast<std::size_t>(j)] = 1;
                break;
            }
        }
    }
    updateProgress();

    // Collect remaining unmatched rows in original row order.
    QVector<int> unmatchedL;
    QVector<int> unmatchedR;
    unmatchedL.reserve(nL);
    unmatchedR.reserve(nR);
    for (int i = 0; i < nL; ++i) {
        if (leftPartner[static_cast<std::size_t>(i)] < 0) {
            unmatchedL.append(i);
        }
    }
    for (int j = 0; j < nR; ++j) {
        if (!rightUsed[static_cast<std::size_t>(j)]) {
            unmatchedR.append(j);
        }
    }

    // Phase 2: Bounded-window + selective cell index similarity pairing on unmatched rows.
    const int uL = unmatchedL.size();
    const int uR = unmatchedR.size();
    if (uL > 0 && uR > 0) {
        const int dynamicWindow = uL > 2048
            ? qMax(8, qMin(kSimilarityWindow, kMaxPairwiseChecks / (uL * 2)))
            : kSimilarityWindow;

        // Build a bounded inverted index on up to kMaxInvertedCols non-ignored columns
        // so moved modified rows outside the local window can still be paired in O(1).
        QVector<int> indexCols;
        int maxFieldCols = 0;
        for (int pR = 0; pR < qMin(uR, 128); ++pR) {
            maxFieldCols = qMax(maxFieldCols, rightRows.at(unmatchedR.at(pR)).fields.size());
        }
        for (int c = 0; c < maxFieldCols && indexCols.size() < kMaxInvertedCols; ++c) {
            if (!isIgnoredColumn(c, options)) {
                indexCols.append(c);
            }
        }

        QHash<quint64, QVector<int>> cellIndex;
        if (!indexCols.isEmpty() && uR <= 16384) {
            cellIndex.reserve(uR * indexCols.size());
            for (int pR = 0; pR < uR; ++pR) {
                if ((pR & 255) == 0 && shouldCancel && shouldCancel()) {
                    *canceled = true;
                    return false;
                }
                const TableRecord& rec = rightRows.at(unmatchedR.at(pR));
                for (int c : indexCols) {
                    if (c < rec.fields.size() && !rec.fields.at(c).isEmpty()) {
                        const quint64 key = hashColumnCell(c, rec.fields.at(c));
                        auto& list = cellIndex[key];
                        if (list.size() <= kMaxBucketEntries) {
                            list.append(pR);
                        }
                    }
                }
            }
        }

        QVector<CandidatePair> candidates;
        candidates.reserve(qMin(uL * 2, 100000));
        int pairwiseChecks = 0;
        std::vector<int> seenStamp(static_cast<std::size_t>(uR), 0);
        int currentStamp = 0;
        QVector<int> probeList;
        probeList.reserve(kMaxCandidatesPerRow);

        for (int pL = 0; pL < uL && pairwiseChecks < kMaxPairwiseChecks; ++pL) {
            if ((pL & 63) == 0 && shouldCancel && shouldCancel()) {
                *canceled = true;
                return false;
            }
            const int li = unmatchedL.at(pL);
            const TableRecord& lRec = leftRows.at(li);
            ++currentStamp;
            probeList.clear();

            const int center = static_cast<int>(
                (static_cast<qint64>(pL) * static_cast<qint64>(uR)) / static_cast<qint64>(uL));
            const int lo = qMax(0, center - dynamicWindow);
            const int hi = qMin(uR - 1, center + dynamicWindow);
            for (int pR = lo; pR <= hi && probeList.size() < kMaxCandidatesPerRow; ++pR) {
                seenStamp[static_cast<std::size_t>(pR)] = currentStamp;
                probeList.append(pR);
            }

            if (!cellIndex.isEmpty() && probeList.size() < kMaxCandidatesPerRow) {
                for (int c : indexCols) {
                    if (c >= lRec.fields.size() || lRec.fields.at(c).isEmpty()) {
                        continue;
                    }
                    const auto it = cellIndex.constFind(hashColumnCell(c, lRec.fields.at(c)));
                    if (it == cellIndex.constEnd() || it.value().size() > kMaxBucketEntries) {
                        continue;
                    }
                    for (int pR : it.value()) {
                        if (probeList.size() >= kMaxCandidatesPerRow) break;
                        if (seenStamp[static_cast<std::size_t>(pR)] != currentStamp) {
                            seenStamp[static_cast<std::size_t>(pR)] = currentStamp;
                            probeList.append(pR);
                        }
                    }
                }
            }

            CandidatePair best1;
            CandidatePair best2;
            bool has1 = false;
            bool has2 = false;
            for (int pR : probeList) {
                if (++pairwiseChecks > kMaxPairwiseChecks) {
                    break;
                }
                const int rj = unmatchedR.at(pR);
                const TableRecord& rRec = rightRows.at(rj);
                const SimilarityScore sim = computeRowSimilarity(lRec, rRec, options);
                if (!passesSimilarityThreshold(sim)) {
                    continue;
                }
                const quint64 dist = lRec.rowNumber >= rRec.rowNumber
                    ? (lRec.rowNumber - rRec.rowNumber)
                    : (rRec.rowNumber - lRec.rowNumber);
                const CandidatePair cand{pL, pR, sim.jaccard, sim.importantHits, dist};
                const auto better = [](const CandidatePair& a, const CandidatePair& b) {
                    if (std::abs(a.score - b.score) > 1e-9) return a.score > b.score;
                    if (a.importantHits != b.importantHits) return a.importantHits > b.importantHits;
                    return a.rowDistance < b.rowDistance;
                };
                if (!has1 || better(cand, best1)) {
                    best2 = best1;
                    has2 = has1;
                    best1 = cand;
                    has1 = true;
                } else if (!has2 || better(cand, best2)) {
                    best2 = cand;
                    has2 = true;
                }
            }
            if (has1) candidates.append(best1);
            if (has2) candidates.append(best2);
        }

        std::sort(candidates.begin(), candidates.end(),
                  [](const CandidatePair& a, const CandidatePair& b) {
                      if (std::abs(a.score - b.score) > 1e-9) return a.score > b.score;
                      if (a.importantHits != b.importantHits) return a.importantHits > b.importantHits;
                      if (a.rowDistance != b.rowDistance) return a.rowDistance < b.rowDistance;
                      if (a.pL != b.pL) return a.pL < b.pL;
                      return a.pR < b.pR;
                  });

        std::vector<uint8_t> uLUsed(static_cast<std::size_t>(uL), 0);
        std::vector<uint8_t> uRUsed(static_cast<std::size_t>(uR), 0);
        for (const CandidatePair& cand : std::as_const(candidates)) {
            if (uLUsed[static_cast<std::size_t>(cand.pL)] || uRUsed[static_cast<std::size_t>(cand.pR)]) {
                continue;
            }
            uLUsed[static_cast<std::size_t>(cand.pL)] = 1;
            uRUsed[static_cast<std::size_t>(cand.pR)] = 1;
            const int li = unmatchedL.at(cand.pL);
            const int rj = unmatchedR.at(cand.pR);
            leftPartner[static_cast<std::size_t>(li)] = rj;
            rightUsed[static_cast<std::size_t>(rj)] = 1;
        }
    }

    // Phase 3: Collect and emit in stable row order.
    QVector<EmitItem> items;
    items.reserve(nL + nR);
    for (int i = 0; i < nL; ++i) {
        const int j = leftPartner[static_cast<std::size_t>(i)];
        if (j >= 0) {
            const bool eq = fieldsEqual(leftRows.at(i).fields, rightRows.at(j).fields, options);
            items.append({eq ? EmitItem::MatchEqual : EmitItem::MatchModified,
                          i, j, leftRows.at(i).rowNumber, rightRows.at(j).rowNumber});
        } else {
            items.append({EmitItem::OnlyLeft, i, -1, leftRows.at(i).rowNumber, 0});
        }
    }
    for (int j = 0; j < nR; ++j) {
        if (!rightUsed[static_cast<std::size_t>(j)]) {
            items.append({EmitItem::OnlyRight, -1, j, rightRows.at(j).rowNumber, rightRows.at(j).rowNumber});
        }
    }

    std::stable_sort(items.begin(), items.end(), [](const EmitItem& a, const EmitItem& b) {
        if (a.sortPrimary != b.sortPrimary) return a.sortPrimary < b.sortPrimary;
        if (a.sortSecondary != b.sortSecondary) return a.sortSecondary < b.sortSecondary;
        return static_cast<int>(a.kind) < static_cast<int>(b.kind);
    });

    for (int idx = 0; idx < items.size(); ++idx) {
        if (shouldStop()) {
            break;
        }
        if ((idx & 255) == 0 && shouldCancel && shouldCancel()) {
            *canceled = true;
            return false;
        }
        const EmitItem& item = items.at(idx);
        switch (item.kind) {
        case EmitItem::MatchEqual:
            appendEqual(&leftRows.at(item.leftIdx), &rightRows.at(item.rightIdx));
            break;
        case EmitItem::MatchModified:
            appendDifference(Modified, &leftRows.at(item.leftIdx), &rightRows.at(item.rightIdx));
            break;
        case EmitItem::OnlyLeft:
            appendDifference(LeftOnly, &leftRows.at(item.leftIdx), nullptr);
            break;
        case EmitItem::OnlyRight:
            appendDifference(RightOnly, nullptr, &rightRows.at(item.rightIdx));
            break;
        }
    }
    updateProgress();
    return true;
}

} // namespace

bool compareUnsortedTables(
    DelimitedRecordReader* readerA,
    DelimitedRecordReader* readerB,
    const TableCompareOptions& options,
    const QVector<int>& rightColumnOrder,
    CancelCallback shouldCancel,
    const std::function<void()>& updateProgress,
    const std::function<void(DifferenceKind, const TableRecord*, const TableRecord*)>& appendDifference,
    const std::function<void(const TableRecord*, const TableRecord*)>& appendEqual,
    const std::function<bool()>& shouldStop,
    QString* error,
    bool* canceled)
{
    const qint64 perSideMemory = qMax<qint64>(4ll * 1024ll * 1024ll, options.sortMemoryBytes / 2);
    QVector<TableRecord> leftChunk;
    QVector<TableRecord> rightChunk;
    while (!shouldStop()) {
        if (shouldCancel && shouldCancel()) {
            *canceled = true;
            return false;
        }
        if (!loadChunk(readerA, options, QVector<int>(), perSideMemory, shouldCancel,
                       updateProgress, &leftChunk, error, canceled)) {
            return false;
        }
        if (!loadChunk(readerB, options, rightColumnOrder, perSideMemory, shouldCancel,
                       updateProgress, &rightChunk, error, canceled)) {
            return false;
        }
        if (leftChunk.isEmpty() && rightChunk.isEmpty()) {
            break;
        }
        if (!alignAndEmitChunk(leftChunk, rightChunk, options, shouldCancel, updateProgress,
                               appendDifference, appendEqual, shouldStop, canceled)) {
            return false;
        }
    }
    return true;
}

} // namespace detail
} // namespace tablecompare
