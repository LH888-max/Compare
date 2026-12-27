#include "foldercomparer_internal.h"
#include "archivecomparer.h"
#include "folderpathfilter.h"
#include "folderscancache.h"
#include "folderwinfs.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <numeric>
#include <thread>
#include <vector>

namespace foldercompare {

namespace {


size_t nextPowerOfTwo(size_t n)
{
    size_t p = 16;
    while (p < n) p <<= 1;
    return p;
}

void applyItemSideToEntry(detail::ScannedItem& item,
                          const QVector<detail::ScannedItemExtra>& extras,
                          bool left,
                          int entryIdx,
                          FolderEntry& dst,
                          quint8& flags,
                          QHash<int, detail::RarePairInfo>& rare)
{
    const bool isDir = (item.flags & detail::ScanIsDirectory) != 0;
    const bool isVirt = (item.flags & detail::ScanIsVirtual) != 0;
    const bool hasCrc = (item.flags & detail::ScanHasCrc) != 0;
    const bool linkBroken = (item.flags & detail::ScanLinkBroken) != 0;
    const bool readErr = (item.flags & detail::ScanReadError) != 0;
    const detail::ScannedItemExtra* ex = (item.extraIdx >= 0 && item.extraIdx < extras.size())
        ? &extras.at(item.extraIdx) : nullptr;

    if (isDir) dst.isDirectory = true;
    if (left) {
        flags |= detail::PairHasLeft;
        if (isVirt) flags |= detail::PairLeftVirtual;
        dst.relativePath = std::move(item.relativePath);
        dst.leftSize = item.size;
        dst.leftModifiedMs = item.modifiedMs;
        dst.leftAttributes = item.attributes;
        dst.leftLinkKind = item.linkKind;
        if (ex) {
            if (isVirt) dst.leftPath = ex->virtualPath;
            if (!ex->linkTarget.isEmpty() || linkBroken || ex->hardLinkCount > 1) {
                FolderEntryExtra& eex = dst.ensureExtra();
                eex.leftLinkTarget = ex->linkTarget;
                eex.leftLinkBroken = linkBroken;
                eex.leftHardLinkCount = ex->hardLinkCount;
            }
            if (hasCrc || readErr || ex->volumeSerial != 0) {
                detail::RarePairInfo& ri = rare[entryIdx];
                ri.hasLeftCrc = hasCrc;
                ri.leftCrc32 = ex->crc32;
                ri.leftReadError = readErr;
                ri.leftReadErrorDetail = ex->readErrorDetail;
                ri.leftVolumeSerial = ex->volumeSerial;
                ri.leftFileIndex = ex->fileIndex;
                flags |= detail::PairHasRare;
            }
        }
    } else {
        flags |= detail::PairHasRight;
        if (isVirt) flags |= detail::PairRightVirtual;
        if (dst.relativePath.isEmpty()) dst.relativePath = std::move(item.relativePath);
        dst.rightSize = item.size;
        dst.rightModifiedMs = item.modifiedMs;
        dst.rightAttributes = item.attributes;
        dst.rightLinkKind = item.linkKind;
        if (ex) {
            if (isVirt) dst.rightPath = ex->virtualPath;
            if (!ex->linkTarget.isEmpty() || linkBroken || ex->hardLinkCount > 1) {
                FolderEntryExtra& eex = dst.ensureExtra();
                eex.rightLinkTarget = ex->linkTarget;
                eex.rightLinkBroken = linkBroken;
                eex.rightHardLinkCount = ex->hardLinkCount;
            }
            if (hasCrc || readErr || ex->volumeSerial != 0) {
                detail::RarePairInfo& ri = rare[entryIdx];
                ri.hasRightCrc = hasCrc;
                ri.rightCrc32 = ex->crc32;
                ri.rightReadError = readErr;
                ri.rightReadErrorDetail = ex->readErrorDetail;
                ri.rightVolumeSerial = ex->volumeSerial;
                ri.rightFileIndex = ex->fileIndex;
                flags |= detail::PairHasRare;
            }
        }
    }
}

} // namespace

namespace detail {

void pairScannedBatches(ScannedBatch* leftBatch,
                        ScannedBatch* rightBatch,
                        PairedWorkspace* ws,
                        bool ignoreFolderStructure)
{
    if (!ws) return;
    ws->entries.clear();
    ws->flags.clear();
    ws->rare.clear();

    const int leftCount = leftBatch ? leftBatch->items.size() : 0;
    const int rightCount = rightBatch ? rightBatch->items.size() : 0;
    if (leftCount == 0 && rightCount == 0) return;

    if (ignoreFolderStructure) {
        const auto flatKeyFor = [](const QString& relPath) {
            const QString norm = QDir::fromNativeSeparators(relPath);
            const int slash = norm.lastIndexOf(QLatin1Char('/'));
            const QString fileName = slash >= 0 ? norm.mid(slash + 1) : norm;
            return fileName.toCaseFolded();
        };
        const auto sortByRelPath = [](QVector<ScannedItem>& items) {
            std::sort(items.begin(), items.end(), [](const ScannedItem& a, const ScannedItem& b) {
                const int cmp = QString::compare(a.relativePath, b.relativePath, Qt::CaseInsensitive);
                return cmp != 0 ? (cmp < 0) : (a.relativePath < b.relativePath);
            });
        };
        if (leftBatch && leftBatch->items.size() > 1) sortByRelPath(leftBatch->items);
        if (rightBatch && rightBatch->items.size() > 1) sortByRelPath(rightBatch->items);

        QHash<QString, QVector<int>> leftSlots;
        QHash<QString, int> exactRelToIdx;
        ws->entries.reserve(leftCount);
        ws->flags.reserve(leftCount);
        if (leftBatch) {
            for (ScannedItem& item : leftBatch->items) {
                if ((item.flags & ScanIsDirectory) != 0) continue;
                const QString key = flatKeyFor(item.relativePath);
                const int targetIdx = ws->entries.size();
                ws->entries.append(FolderEntry());
                ws->flags.append(0u);
                applyItemSideToEntry(item, leftBatch->extras, true, targetIdx,
                                     ws->entries[targetIdx], ws->flags[targetIdx], ws->rare);
                leftSlots[key].append(targetIdx);
                exactRelToIdx.insert(QDir::fromNativeSeparators(ws->entries[targetIdx].relativePath).toCaseFolded(),
                                     targetIdx);
            }
            leftBatch->clear();
        }
        if (rightBatch && !rightBatch->items.isEmpty()) {
            std::vector<bool> leftMatched(static_cast<size_t>(ws->entries.size()), false);
            std::vector<int> rightTarget(static_cast<size_t>(rightBatch->items.size()), -1);
            // Pass 1: deterministically match identical relativePath entries first.
            for (int ri = 0; ri < rightBatch->items.size(); ++ri) {
                const ScannedItem& item = rightBatch->items.at(ri);
                if ((item.flags & ScanIsDirectory) != 0) continue;
                const QString relKey = QDir::fromNativeSeparators(item.relativePath).toCaseFolded();
                const auto exactIt = exactRelToIdx.constFind(relKey);
                if (exactIt != exactRelToIdx.constEnd()) {
                    const int idx = exactIt.value();
                    if (!leftMatched[static_cast<size_t>(idx)]) {
                        leftMatched[static_cast<size_t>(idx)] = true;
                        rightTarget[static_cast<size_t>(ri)] = idx;
                    }
                }
            }
            // Pass 2: cross-directory pairing in deterministic sorted relativePath order.
            for (int ri = 0; ri < rightBatch->items.size(); ++ri) {
                ScannedItem& item = rightBatch->items[ri];
                if ((item.flags & ScanIsDirectory) != 0) continue;
                int targetIdx = rightTarget[static_cast<size_t>(ri)];
                if (targetIdx < 0) {
                    const QString key = flatKeyFor(item.relativePath);
                    const auto it = leftSlots.constFind(key);
                    if (it != leftSlots.constEnd()) {
                        for (int candIdx : it.value()) {
                            if (!leftMatched[static_cast<size_t>(candIdx)]) {
                                leftMatched[static_cast<size_t>(candIdx)] = true;
                                targetIdx = candIdx;
                                break;
                            }
                        }
                    }
                }
                const bool pairedExisting = (targetIdx >= 0);
                const QString rightRel = item.relativePath;
                if (!pairedExisting) {
                    targetIdx = ws->entries.size();
                    ws->entries.append(FolderEntry());
                    ws->flags.append(0u);
                }
                applyItemSideToEntry(item, rightBatch->extras, false, targetIdx,
                                     ws->entries[targetIdx], ws->flags[targetIdx], ws->rare);
                if (pairedExisting
                    && QString::compare(ws->entries[targetIdx].relativePath, rightRel, Qt::CaseInsensitive) != 0) {
                    ws->entries[targetIdx].rightRelativePath = rightRel;
                }
            }
            rightBatch->clear();
        }
        return;
    }

    const size_t tableCap = nextPowerOfTwo(static_cast<size_t>(qMax(16, leftCount * 2)));
    const size_t mask = tableCap - 1u;
    std::vector<int> buckets(tableCap, -1);
    std::vector<quint64> entryHashes;
    entryHashes.reserve(static_cast<size_t>(leftCount));

    // Pre-size entries tightly to leftCount (we exact-grow once before right-only appends).
    ws->entries.reserve(leftCount);
    ws->flags.reserve(leftCount);

    if (leftBatch) {
        for (ScannedItem& item : leftBatch->items) {
            const bool isDir = (item.flags & ScanIsDirectory) != 0;
            const quint64 h = winfs::hashRelativeKey(item.relativePath, isDir);
            size_t pos = static_cast<size_t>(h) & mask;
            int foundIdx = -1;
            while (buckets[pos] >= 0) {
                const int idx = buckets[pos];
                if (entryHashes[static_cast<size_t>(idx)] == h
                    && winfs::equalRelativeKey(ws->entries[idx].relativePath, ws->entries[idx].isDirectory,
                                               item.relativePath, isDir)) {
                    foundIdx = idx;
                    break;
                }
                pos = (pos + 1u) & mask;
            }
            int targetIdx = foundIdx;
            if (targetIdx < 0) {
                targetIdx = ws->entries.size();
                ws->entries.append(FolderEntry());
                ws->flags.append(0u);
                entryHashes.push_back(h);
                buckets[pos] = targetIdx;
            }
            applyItemSideToEntry(item, leftBatch->extras, true, targetIdx,
                                 ws->entries[targetIdx], ws->flags[targetIdx], ws->rare);
        }
        leftBatch->clear();
    }

    if (rightBatch && !rightBatch->items.isEmpty()) {
        const int leftUniqueCount = ws->entries.size();
        // Exact right-only count pass avoids over-reserving QVector<FolderEntry>
        std::vector<int> matchIndices(static_cast<size_t>(rightBatch->items.size()), -1);
        int rightOnlyCount = 0;
        for (int r = 0; r < rightBatch->items.size(); ++r) {
            const ScannedItem& item = rightBatch->items.at(r);
            int foundIdx = -1;
            if (leftUniqueCount > 0) {
                const bool isDir = (item.flags & ScanIsDirectory) != 0;
                const quint64 h = winfs::hashRelativeKey(item.relativePath, isDir);
                size_t pos = static_cast<size_t>(h) & mask;
                while (buckets[pos] >= 0) {
                    const int idx = buckets[pos];
                    if (entryHashes[static_cast<size_t>(idx)] == h
                        && winfs::equalRelativeKey(ws->entries[idx].relativePath, ws->entries[idx].isDirectory,
                                                   item.relativePath, isDir)) {
                        foundIdx = idx;
                        break;
                    }
                    pos = (pos + 1u) & mask;
                }
            }
            matchIndices[static_cast<size_t>(r)] = foundIdx;
            if (foundIdx < 0) ++rightOnlyCount;
        }
        std::vector<int>().swap(buckets);
        std::vector<quint64>().swap(entryHashes);

        if (rightOnlyCount > 0) {
            ws->entries.reserve(leftUniqueCount + rightOnlyCount);
            ws->flags.reserve(leftUniqueCount + rightOnlyCount);
        }
        for (int r = 0; r < rightBatch->items.size(); ++r) {
            ScannedItem& item = rightBatch->items[r];
            int targetIdx = matchIndices[static_cast<size_t>(r)];
            if (targetIdx < 0) {
                targetIdx = ws->entries.size();
                ws->entries.append(FolderEntry());
                ws->flags.append(0u);
            }
            applyItemSideToEntry(item, rightBatch->extras, false, targetIdx,
                                 ws->entries[targetIdx], ws->flags[targetIdx], ws->rare);
        }
        std::vector<int>().swap(matchIndices);
        rightBatch->clear();
    } else {
        std::vector<int>().swap(buckets);
        std::vector<quint64>().swap(entryHashes);
    }

    // In-place O(1)-entry-memory cycle sort for deterministic order
    const int n = ws->entries.size();
    if (n <= 1) return;
    std::vector<int> order(static_cast<size_t>(n));
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        return winfs::lessRelativeKey(ws->entries.at(a).relativePath, ws->entries.at(a).isDirectory,
                                      ws->entries.at(b).relativePath, ws->entries.at(b).isDirectory);
    });

    QHash<int, RarePairInfo> remappedRare;
    if (!ws->rare.isEmpty()) {
        for (int newPos = 0; newPos < n; ++newPos) {
            const int oldPos = order[static_cast<size_t>(newPos)];
            auto it = ws->rare.constFind(oldPos);
            if (it != ws->rare.constEnd()) {
                remappedRare.insert(newPos, it.value());
            }
        }
        ws->rare = std::move(remappedRare);
    }

    std::vector<bool> visited(static_cast<size_t>(n), false);
    for (int i = 0; i < n; ++i) {
        if (visited[static_cast<size_t>(i)] || order[static_cast<size_t>(i)] == i) continue;
        FolderEntry tmpEntry = std::move(ws->entries[i]);
        const quint8 tmpFlag = ws->flags[i];
        int cur = i;
        while (true) {
            visited[static_cast<size_t>(cur)] = true;
            const int next = order[static_cast<size_t>(cur)];
            if (next == i) {
                ws->entries[cur] = std::move(tmpEntry);
                ws->flags[cur] = tmpFlag;
                break;
            }
            ws->entries[cur] = std::move(ws->entries[next]);
            ws->flags[cur] = ws->flags[next];
            cur = next;
        }
    }
}

} // namespace detail
} // namespace foldercompare
