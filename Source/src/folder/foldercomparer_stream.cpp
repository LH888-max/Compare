#include "foldercomparer_internal.h"
#include "folderpaireval.h"
#include "folderpathfilter.h"
#include "folderscancache.h"
#include "folderwinfs.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace foldercompare {
namespace detail {

namespace {

constexpr qint64 kStreamThrottleMs = 33;
constexpr int kStreamBatchSize = 64;

struct PendingDirPair {
    QString relPrefix;
    QString leftAbs;
    QString rightAbs;
    bool leftInheritedHidden = false;
    bool rightInheritedHidden = false;
    quint32 leftAttributes = AttrNone;
    quint32 rightAttributes = AttrNone;
};

QString joinRelPath(const QString& prefix, const QString& name)
{
    if (prefix.isEmpty()) return name;
    QString out;
    out.reserve(prefix.size() + 1 + name.size());
    out.append(prefix);
    out.append(QLatin1Char('/'));
    out.append(name);
    return out;
}

QString joinAbsPath(const QString& dirAbs, const QString& name)
{
    QString out;
    out.reserve(dirAbs.size() + 1 + name.size());
    out.append(dirAbs);
    if (!dirAbs.endsWith(QLatin1Char('/'))) out.append(QLatin1Char('/'));
    out.append(name);
    return out;
}

QString childMatchKey(const QString& name)
{
#ifdef Q_OS_WIN
    return name.toCaseFolded();
#else
    return name;
#endif
}

struct PreparedSideItem {
    QString name;
    QString relativePath;
    qint64 size = -1;
    qint64 modifiedMs = -1;
    quint32 attributes = AttrNone;
    LinkKind linkKind = LinkKind::None;
    QString linkTarget;
    QString readErrorDetail;
    quint32 volumeSerial = 0;
    quint64 fileIndex = 0;
    quint32 hardLinkCount = 1;
    bool linkBroken = false;
    bool readError = false;
    bool isDirectory = false;
};

bool prepareSideFileOrLink(const winfs::RawDirEntry& raw,
                           const QString& absDir,
                           const QString& relPrefix,
                           bool entryHidden,
                           const FolderCompareOptions& options,
                           const CompiledPathFilter& filter,
                           QVector<CachedScanItem>* localCache,
                           PreparedSideItem* outItem)
{
    const QString relativePath = joinRelPath(relPrefix, raw.name);
    const bool isLink = raw.isReparsePoint && isReparseLinkKind(raw.linkKind);

    if (isLink) {
        const QString absPath = joinAbsPath(absDir, raw.name);
        winfs::LinkMetadata linkMeta;
        (void)winfs::inspectReparsePoint(absPath, raw.linkKind, &linkMeta);
        const LinkKind resolvedKind = linkMeta.kind != LinkKind::None ? linkMeta.kind : raw.linkKind;

        qint64 targetSize = raw.size;
        qint64 targetMs = raw.modifiedMs;
        if (!linkMeta.broken && !raw.isDirectory) {
            (void)winfs::statFollowedTarget(absPath, &targetSize, &targetMs);
        }

        if (localCache) {
            CachedScanItem ci;
            ci.relativePath = relativePath;
            ci.size = targetSize;
            ci.modifiedMs = targetMs;
            ci.rawSize = raw.isDirectory ? 0 : raw.size;
            ci.rawModifiedMs = raw.modifiedMs;
            ci.attributes = raw.attributes;
            ci.linkKind = resolvedKind;
            ci.linkTarget = linkMeta.target;
            ci.linkBroken = linkMeta.broken;
            ci.isDirectory = raw.isDirectory;
            ci.isHidden = entryHidden;
            localCache->append(std::move(ci));
        }

        if (options.compareSymlinks) {
            if ((!options.includeHidden && entryHidden) || !filter.shouldInclude(relativePath)) {
                return false;
            }
            outItem->name = raw.name;
            outItem->relativePath = relativePath;
            outItem->size = raw.isDirectory ? 0 : raw.size;
            outItem->modifiedMs = raw.modifiedMs;
            outItem->attributes = raw.attributes;
            outItem->linkKind = resolvedKind;
            outItem->linkTarget = std::move(linkMeta.target);
            outItem->linkBroken = linkMeta.broken;
            outItem->isDirectory = false;
            return true;
        }
        if (linkMeta.broken) {
            if (!filter.shouldInclude(relativePath)) return false;
            outItem->name = raw.name;
            outItem->relativePath = relativePath;
            outItem->attributes = raw.attributes;
            outItem->linkKind = resolvedKind;
            outItem->linkTarget = std::move(linkMeta.target);
            outItem->linkBroken = true;
            outItem->readError = true;
            outItem->readErrorDetail = QStringLiteral("悬空符号链接，目标不存在");
            outItem->isDirectory = false;
            return true;
        }
        if (raw.isDirectory || (!options.includeHidden && entryHidden)
            || !filter.shouldInclude(relativePath)) {
            return false;
        }
        outItem->name = raw.name;
        outItem->relativePath = relativePath;
        outItem->size = targetSize;
        outItem->modifiedMs = targetMs;
        outItem->attributes = raw.attributes;
        outItem->linkKind = resolvedKind;
        outItem->linkTarget = std::move(linkMeta.target);
        outItem->isDirectory = false;
        return true;
    }

    winfs::LinkMetadata hlMeta;
    if (options.compareSymlinks) {
        (void)winfs::inspectHardLinkInfo(joinAbsPath(absDir, raw.name), &hlMeta);
    }
    if (localCache) {
        CachedScanItem ci;
        ci.relativePath = relativePath;
        ci.size = raw.size;
        ci.modifiedMs = raw.modifiedMs;
        ci.attributes = raw.attributes;
        ci.linkKind = hlMeta.kind;
        ci.volumeSerial = hlMeta.volumeSerial;
        ci.fileIndex = hlMeta.fileIndex;
        ci.hardLinkCount = hlMeta.hardLinkCount;
        ci.isHidden = entryHidden;
        localCache->append(std::move(ci));
    }
    if ((!options.includeHidden && entryHidden) || !filter.shouldInclude(relativePath)) {
        return false;
    }
    outItem->name = raw.name;
    outItem->relativePath = relativePath;
    outItem->size = raw.size;
    outItem->modifiedMs = raw.modifiedMs;
    outItem->attributes = raw.attributes;
    outItem->linkKind = hlMeta.kind;
    outItem->volumeSerial = hlMeta.volumeSerial;
    outItem->fileIndex = hlMeta.fileIndex;
    outItem->hardLinkCount = hlMeta.hardLinkCount;
    outItem->isDirectory = false;
    return true;
}

bool passesMetadataFilter(const FolderCompareOptions& options,
                          const FolderEntry& entry,
                          quint8 pairFlags)
{
    if (options.minFileSizeBytes < 0 && options.maxFileSizeBytes < 0
        && options.minModifiedMs < 0 && options.maxModifiedMs < 0
        && !options.attributeFilter.isActive()) {
        return true;
    }
    if (entry.isDirectory) return true;
    const bool hasLeft = (pairFlags & PairHasLeft) != 0;
    const bool hasRight = (pairFlags & PairHasRight) != 0;
    const bool leftOk = hasLeft && matchesMetadataFilter(
        options, entry.leftSize, entry.leftModifiedMs, entry.leftAttributes, false);
    const bool rightOk = hasRight && matchesMetadataFilter(
        options, entry.rightSize, entry.rightModifiedMs, entry.rightAttributes, false);
    return leftOk || rightOk;
}

void applyPreparedSide(const PreparedSideItem& item,
                       bool left,
                       FolderEntry* entry,
                       quint8* pairFlags,
                       RarePairInfo* rare,
                       bool* hasRare)
{
    if (item.isDirectory) entry->isDirectory = true;
    if (left) {
        *pairFlags |= PairHasLeft;
        entry->relativePath = item.relativePath;
        entry->leftSize = item.size;
        entry->leftModifiedMs = item.modifiedMs;
        entry->leftAttributes = item.attributes;
        entry->leftLinkKind = item.linkKind;
        if (!item.linkTarget.isEmpty() || item.linkBroken || item.hardLinkCount > 1) {
            FolderEntryExtra& ex = entry->ensureExtra();
            ex.leftLinkTarget = item.linkTarget;
            ex.leftLinkBroken = item.linkBroken;
            ex.leftHardLinkCount = item.hardLinkCount;
        }
        if (item.readError || item.volumeSerial != 0) {
            rare->leftReadError = item.readError;
            rare->leftReadErrorDetail = item.readErrorDetail;
            rare->leftVolumeSerial = item.volumeSerial;
            rare->leftFileIndex = item.fileIndex;
            *hasRare = true;
            *pairFlags |= PairHasRare;
        }
    } else {
        *pairFlags |= PairHasRight;
        if (entry->relativePath.isEmpty()) entry->relativePath = item.relativePath;
        entry->rightSize = item.size;
        entry->rightModifiedMs = item.modifiedMs;
        entry->rightAttributes = item.attributes;
        entry->rightLinkKind = item.linkKind;
        if (!item.linkTarget.isEmpty() || item.linkBroken || item.hardLinkCount > 1) {
            FolderEntryExtra& ex = entry->ensureExtra();
            ex.rightLinkTarget = item.linkTarget;
            ex.rightLinkBroken = item.linkBroken;
            ex.rightHardLinkCount = item.hardLinkCount;
        }
        if (item.readError || item.volumeSerial != 0) {
            rare->rightReadError = item.readError;
            rare->rightReadErrorDetail = item.readErrorDetail;
            rare->rightVolumeSerial = item.volumeSerial;
            rare->rightFileIndex = item.fileIndex;
            *hasRare = true;
            *pairFlags |= PairHasRare;
        }
    }
}

} // namespace

bool compareFoldersStreaming(const QString& leftRoot,
                             const QString& rightRoot,
                             const FolderCompareOptions& options,
                             int workerCount,
                             CancelCallback shouldCancel,
                             ProgressCallback onProgress,
                             EntryBatchCallback onBatch,
                             FolderCompareResult* result)
{
    if (!result) return false;
    const CompiledPathFilter filter(options);
    const QStringList prunedExcludes = filter.prunedExcludeList(options);
    const QString cleanLeft = QDir::fromNativeSeparators(
        QDir::cleanPath(QFileInfo(leftRoot).absoluteFilePath()));
    const QString cleanRight = QDir::fromNativeSeparators(
        QDir::cleanPath(QFileInfo(rightRoot).absoluteFilePath()));
    const QString leftRootPrefix = cleanLeft.endsWith(QLatin1Char('/'))
        ? cleanLeft : (cleanLeft + QLatin1Char('/'));
    const QString rightRootPrefix = cleanRight.endsWith(QLatin1Char('/'))
        ? cleanRight : (cleanRight + QLatin1Char('/'));

    const bool populateCache = static_cast<bool>(options.scanCache);
    const int threads = qBound(1, workerCount, 8);

    std::mutex queueMutex;
    std::condition_variable queueCv;
    std::deque<PendingDirPair> pendingDirs;
    pendingDirs.push_back(PendingDirPair{
        QString(), cleanLeft, cleanRight, false, false, AttrNone, AttrNone});
    int activeWorkers = 0;

    std::atomic<bool> canceled{false};
    std::atomic<quint64> filesProcessed{0};
    std::atomic<quint64> bytesCompared{0};
    std::atomic<qint64> lastProgressMs{0};

    std::mutex callbackMutex;
    QVector<FolderEntry> pendingBatch;
    if (onBatch) pendingBatch.reserve(kStreamBatchSize);
    const auto startTime = std::chrono::steady_clock::now();
    auto lastBatchTime = startTime;

    const auto checkCanceled = [&]() -> bool {
        if (canceled.load(std::memory_order_relaxed)) return true;
        if (shouldCancel && shouldCancel()) {
            {
                std::lock_guard<std::mutex> lock(queueMutex);
                canceled.store(true, std::memory_order_release);
            }
            queueCv.notify_all();
            return true;
        }
        return false;
    };

    const auto maybeReportProgress = [&]() {
        if (!onProgress) return;
        const qint64 nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - startTime).count();
        qint64 prev = lastProgressMs.load(std::memory_order_relaxed);
        if (nowMs - prev < kStreamThrottleMs) return;
        if (!lastProgressMs.compare_exchange_strong(prev, nowMs, std::memory_order_relaxed)) return;
        std::lock_guard<std::mutex> lock(callbackMutex);
        if (canceled.load(std::memory_order_acquire)) return;
        FolderProgress p;
        p.enumerating = true;
        p.filesTotal = 0;
        p.filesProcessed = filesProcessed.load(std::memory_order_relaxed);
        p.bytesTotal = 0;
        p.bytesCompared = bytesCompared.load(std::memory_order_relaxed);
        onProgress(p);
    };

    const auto pushBatchEntry = [&](const FolderEntry& entry) {
        if (!onBatch) return;
        std::lock_guard<std::mutex> lock(callbackMutex);
        if (canceled.load(std::memory_order_acquire)) return;
        pendingBatch.append(entry);
        const auto now = std::chrono::steady_clock::now();
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - lastBatchTime).count();
        if (pendingBatch.size() >= kStreamBatchSize || elapsedMs >= kStreamThrottleMs) {
            QVector<FolderEntry> flush;
            flush.swap(pendingBatch);
            pendingBatch.reserve(kStreamBatchSize);
            lastBatchTime = now;
            onBatch(flush);
        }
    };

    std::vector<QVector<FolderEntry>> perThreadEntries(static_cast<size_t>(threads));
    std::vector<QVector<CachedScanItem>> perThreadLeftCache(
        populateCache ? static_cast<size_t>(threads) : size_t(0));
    std::vector<QVector<CachedScanItem>> perThreadRightCache(
        populateCache ? static_cast<size_t>(threads) : size_t(0));

    const auto workerFn = [&](int tid) {
        QVector<FolderEntry>& localEntries = perThreadEntries[static_cast<size_t>(tid)];
        QVector<CachedScanItem>* leftCache = populateCache
            ? &perThreadLeftCache[static_cast<size_t>(tid)] : nullptr;
        QVector<CachedScanItem>* rightCache = populateCache
            ? &perThreadRightCache[static_cast<size_t>(tid)] : nullptr;

        QVector<winfs::RawDirEntry> rawLeft;
        QVector<winfs::RawDirEntry> rawRight;
        QVector<PreparedSideItem> leftFiles;
        QVector<PreparedSideItem> rightFiles;
        QHash<QString, int> leftFileMap;
        QHash<QString, int> leftDirMap;
        QVector<PendingDirPair> localSubdirs;

        const auto emitEntry = [&](FolderEntry&& entry, quint8 flags, const RarePairInfo* rarePtr) -> bool {
            if (!passesMetadataFilter(options, entry, flags)) return true;
            bool itemCanceled = false;
            evaluateEntryInPlace(entry, flags, rarePtr, leftRootPrefix, rightRootPrefix,
                                 options, &bytesCompared, shouldCancel, maybeReportProgress,
                                 &itemCanceled);
            if (itemCanceled) {
                {
                    std::lock_guard<std::mutex> lock(queueMutex);
                    canceled.store(true, std::memory_order_release);
                }
                queueCv.notify_all();
                return false;
            }
            if (onBatch) pushBatchEntry(entry);
            localEntries.append(std::move(entry));
            filesProcessed.fetch_add(1, std::memory_order_relaxed);
            maybeReportProgress();
            return true;
        };

        while (true) {
            PendingDirPair cur;
            {
                std::unique_lock<std::mutex> lock(queueMutex);
                queueCv.wait(lock, [&]() {
                    return canceled.load(std::memory_order_acquire)
                        || !pendingDirs.empty() || activeWorkers == 0;
                });
                if (canceled.load(std::memory_order_acquire) || pendingDirs.empty()) return;
                cur = std::move(pendingDirs.front());
                pendingDirs.pop_front();
                ++activeWorkers;
            }

            if (checkCanceled()) {
                std::lock_guard<std::mutex> lock(queueMutex);
                --activeWorkers;
                queueCv.notify_all();
                return;
            }

            rawLeft.clear();
            rawRight.clear();
            leftFiles.clear();
            rightFiles.clear();
            leftFileMap.clear();
            leftDirMap.clear();
            localSubdirs.clear();

            bool leftAccessDenied = false;
            bool rightAccessDenied = false;
            const bool leftEnumOk = !cur.leftAbs.isEmpty()
                && winfs::enumerateDirectory(cur.leftAbs, &rawLeft, &leftAccessDenied);
            const bool rightEnumOk = !cur.rightAbs.isEmpty()
                && winfs::enumerateDirectory(cur.rightAbs, &rawRight, &rightAccessDenied);

            bool leftDirErr = (!cur.leftAbs.isEmpty() && !leftEnumOk && leftAccessDenied && !cur.relPrefix.isEmpty());
            bool rightDirErr = (!cur.rightAbs.isEmpty() && !rightEnumOk && rightAccessDenied && !cur.relPrefix.isEmpty());
            if (leftDirErr && leftCache) {
                CachedScanItem ci;
                ci.relativePath = cur.relPrefix + QLatin1Char('/');
                ci.attributes = cur.leftAttributes;
                ci.isDirectory = true;
                ci.isHidden = cur.leftInheritedHidden;
                ci.readError = true;
                ci.readErrorDetail = QStringLiteral("目录不可读或无访问权限");
                leftCache->append(std::move(ci));
            }
            if (rightDirErr && rightCache) {
                CachedScanItem ci;
                ci.relativePath = cur.relPrefix + QLatin1Char('/');
                ci.attributes = cur.rightAttributes;
                ci.isDirectory = true;
                ci.isHidden = cur.rightInheritedHidden;
                ci.readError = true;
                ci.readErrorDetail = QStringLiteral("目录不可读或无访问权限");
                rightCache->append(std::move(ci));
            }
            if (leftDirErr || rightDirErr) {
                FolderEntry e;
                e.relativePath = cur.relPrefix + QLatin1Char('/');
                e.isDirectory = true;
                quint8 flags = 0;
                RarePairInfo rare;
                if (leftDirErr) {
                    flags |= PairHasLeft | PairHasRare;
                    e.leftAttributes = cur.leftAttributes;
                    rare.leftReadError = true;
                    rare.leftReadErrorDetail = QStringLiteral("目录不可读或无访问权限");
                }
                if (rightDirErr) {
                    flags |= PairHasRight | PairHasRare;
                    e.rightAttributes = cur.rightAttributes;
                    rare.rightReadError = true;
                    rare.rightReadErrorDetail = QStringLiteral("目录不可读或无访问权限");
                }
                (void)emitEntry(std::move(e), flags, &rare);
            }

            int leftVisibleChildren = 0;
            int rightVisibleChildren = 0;
            QHash<QString, FolderEntry> unreadableSubdirs;
            QHash<QString, quint8> unreadableSubdirFlags;
            QHash<QString, RarePairInfo> unreadableSubdirRare;

            const auto processSideRaw = [&](bool isLeft,
                                            const QVector<winfs::RawDirEntry>& rawList,
                                            const QString& dirAbs,
                                            bool inheritedHidden,
                                            QVector<CachedScanItem>* cacheOut,
                                            int* visibleChildrenOut) {
                int tick = 0;
                for (const winfs::RawDirEntry& raw : rawList) {
                    if ((++tick & 63) == 0 && checkCanceled()) return;
                    const bool entryHidden = inheritedHidden || raw.isHidden;
                    const bool isLink = raw.isReparsePoint && isReparseLinkKind(raw.linkKind);
                    if (!populateCache && !options.includeHidden && entryHidden && !isLink) continue;
                    if (options.includeHidden || !entryHidden || isLink) ++(*visibleChildrenOut);

                    if (!isLink && raw.isDirectory) {
                        const QString relPath = joinRelPath(cur.relPrefix, raw.name);
                        if (filter.shouldPruneDir(relPath)) continue;
                        if (!raw.isReadable) {
                            const QString relWithSlash = relPath + QLatin1Char('/');
                            if (cacheOut) {
                                CachedScanItem ci;
                                ci.relativePath = relWithSlash;
                                ci.attributes = raw.attributes;
                                ci.isDirectory = true;
                                ci.isHidden = entryHidden;
                                ci.readError = true;
                                ci.readErrorDetail = QStringLiteral("目录不可读或无访问权限");
                                cacheOut->append(std::move(ci));
                            }
                            const QString key = childMatchKey(raw.name);
                            FolderEntry& ue = unreadableSubdirs[key];
                            ue.relativePath = relWithSlash;
                            ue.isDirectory = true;
                            quint8& uf = unreadableSubdirFlags[key];
                            RarePairInfo& ur = unreadableSubdirRare[key];
                            uf |= PairHasRare;
                            if (isLeft) {
                                uf |= PairHasLeft;
                                ue.leftAttributes = raw.attributes;
                                ur.leftReadError = true;
                                ur.leftReadErrorDetail = QStringLiteral("目录不可读或无访问权限");
                            } else {
                                uf |= PairHasRight;
                                ue.rightAttributes = raw.attributes;
                                ur.rightReadError = true;
                                ur.rightReadErrorDetail = QStringLiteral("目录不可读或无访问权限");
                            }
                            continue;
                        }
                        const QString key = childMatchKey(raw.name);
                        const QString childAbs = joinAbsPath(dirAbs, raw.name);
                        if (isLeft) {
                            leftDirMap.insert(key, localSubdirs.size());
                            localSubdirs.append(PendingDirPair{
                                relPath, childAbs, QString(), entryHidden, false, raw.attributes, AttrNone});
                        } else {
                            const auto it = leftDirMap.constFind(key);
                            if (it != leftDirMap.constEnd()) {
                                PendingDirPair& sub = localSubdirs[it.value()];
                                sub.rightAbs = childAbs;
                                sub.rightInheritedHidden = entryHidden;
                                sub.rightAttributes = raw.attributes;
                            } else {
                                localSubdirs.append(PendingDirPair{
                                    relPath, QString(), childAbs, false, entryHidden, AttrNone, raw.attributes});
                            }
                        }
                        continue;
                    }

                    PreparedSideItem prepared;
                    if (!prepareSideFileOrLink(raw, dirAbs, cur.relPrefix, entryHidden,
                                               options, filter, cacheOut, &prepared)) {
                        continue;
                    }
                    if (isLeft) {
                        leftFileMap.insert(childMatchKey(raw.name), leftFiles.size());
                        leftFiles.append(std::move(prepared));
                    } else {
                        rightFiles.append(std::move(prepared));
                    }
                }
            };

            if (leftEnumOk) {
                processSideRaw(true, rawLeft, cur.leftAbs, cur.leftInheritedHidden,
                               leftCache, &leftVisibleChildren);
            }
            if (!canceled.load(std::memory_order_acquire) && rightEnumOk) {
                processSideRaw(false, rawRight, cur.rightAbs, cur.rightInheritedHidden,
                               rightCache, &rightVisibleChildren);
            }

            if (!canceled.load(std::memory_order_acquire)) {
                for (auto it = unreadableSubdirs.begin(); it != unreadableSubdirs.end(); ++it) {
                    const QString key = it.key();
                    if (!emitEntry(std::move(it.value()), unreadableSubdirFlags.value(key),
                                   &unreadableSubdirRare[key])) {
                        break;
                    }
                }
            }

            // Handle empty directories on left and/or right
            if (!canceled.load(std::memory_order_acquire) && !cur.relPrefix.isEmpty()) {
                const bool leftEmpty = leftEnumOk && rawLeft.isEmpty();
                const bool rightEmpty = rightEnumOk && rawRight.isEmpty();
                const bool leftVisEmpty = leftEnumOk && (leftVisibleChildren == 0);
                const bool rightVisEmpty = rightEnumOk && (rightVisibleChildren == 0);
                if (leftEmpty && leftCache) {
                    CachedScanItem ci;
                    ci.relativePath = cur.relPrefix + QLatin1Char('/');
                    ci.attributes = cur.leftAttributes;
                    ci.isDirectory = true;
                    ci.isHidden = cur.leftInheritedHidden;
                    leftCache->append(std::move(ci));
                }
                if (rightEmpty && rightCache) {
                    CachedScanItem ci;
                    ci.relativePath = cur.relPrefix + QLatin1Char('/');
                    ci.attributes = cur.rightAttributes;
                    ci.isDirectory = true;
                    ci.isHidden = cur.rightInheritedHidden;
                    rightCache->append(std::move(ci));
                }
                const bool emitLeftEmpty = options.compareEmptyDirs
                    && (populateCache ? leftEmpty : leftVisEmpty)
                    && (options.includeHidden || !cur.leftInheritedHidden);
                const bool emitRightEmpty = options.compareEmptyDirs
                    && (populateCache ? rightEmpty : rightVisEmpty)
                    && (options.includeHidden || !cur.rightInheritedHidden);
                if ((emitLeftEmpty || emitRightEmpty) && filter.shouldInclude(cur.relPrefix)) {
                    FolderEntry e;
                    e.relativePath = cur.relPrefix + QLatin1Char('/');
                    e.isDirectory = true;
                    quint8 flags = 0;
                    if (emitLeftEmpty) {
                        flags |= PairHasLeft;
                        e.leftAttributes = cur.leftAttributes;
                    }
                    if (emitRightEmpty) {
                        flags |= PairHasRight;
                        e.rightAttributes = cur.rightAttributes;
                    }
                    (void)emitEntry(std::move(e), flags, nullptr);
                }
            }

            // Pair and immediately evaluate files in this directory
            if (!canceled.load(std::memory_order_acquire)) {
                std::vector<bool> leftMatched(static_cast<size_t>(leftFiles.size()), false);
                for (const PreparedSideItem& rItem : std::as_const(rightFiles)) {
                    if (checkCanceled()) break;
                    FolderEntry entry;
                    quint8 flags = 0;
                    RarePairInfo rare;
                    bool hasRare = false;
                    const auto it = leftFileMap.constFind(childMatchKey(rItem.name));
                    if (it != leftFileMap.constEnd() && !leftMatched[static_cast<size_t>(it.value())]) {
                        const int li = it.value();
                        leftMatched[static_cast<size_t>(li)] = true;
                        applyPreparedSide(leftFiles.at(li), true, &entry, &flags, &rare, &hasRare);
                    }
                    applyPreparedSide(rItem, false, &entry, &flags, &rare, &hasRare);
                    if (!emitEntry(std::move(entry), flags, hasRare ? &rare : nullptr)) break;
                }
                for (int li = 0; li < leftFiles.size() && !canceled.load(std::memory_order_acquire); ++li) {
                    if (leftMatched[static_cast<size_t>(li)]) continue;
                    if (checkCanceled()) break;
                    FolderEntry entry;
                    quint8 flags = 0;
                    RarePairInfo rare;
                    bool hasRare = false;
                    applyPreparedSide(leftFiles.at(li), true, &entry, &flags, &rare, &hasRare);
                    if (!emitEntry(std::move(entry), flags, hasRare ? &rare : nullptr)) break;
                }
            }

            {
                std::lock_guard<std::mutex> lock(queueMutex);
                if (!canceled.load(std::memory_order_acquire)) {
                    for (PendingDirPair& sub : localSubdirs) {
                        pendingDirs.push_back(std::move(sub));
                    }
                }
                --activeWorkers;
                queueCv.notify_all();
            }
        }
    };

    if (threads <= 1) {
        workerFn(0);
    } else {
        std::vector<std::jthread> pool;
        pool.reserve(static_cast<size_t>(threads));
        for (int t = 0; t < threads; ++t) pool.emplace_back(workerFn, t);
    }

    if (canceled.load(std::memory_order_acquire)) {
        result->canceled = true;
        return false;
    }

    if (onBatch && !pendingBatch.isEmpty()) {
        onBatch(pendingBatch);
        pendingBatch.clear();
    }

    if (populateCache) {
        const auto commitSideCache = [&](const QString& root, std::vector<QVector<CachedScanItem>>& buckets) {
            int total = 0;
            for (const auto& vec : buckets) total += vec.size();
            QVector<CachedScanItem> merged;
            merged.reserve(total);
            for (auto& vec : buckets) {
                for (CachedScanItem& ci : vec) merged.append(std::move(ci));
                QVector<CachedScanItem>().swap(vec);
            }
            options.scanCache->store(root, options.expandArchives,
                                     options.compareSymlinks, prunedExcludes, std::move(merged));
        };
        commitSideCache(cleanLeft, perThreadLeftCache);
        commitSideCache(cleanRight, perThreadRightCache);
    }

    int totalEntries = 0;
    for (const auto& vec : perThreadEntries) totalEntries += vec.size();
    result->entries.clear();
    result->entries.reserve(totalEntries);
    for (auto& vec : perThreadEntries) {
        for (FolderEntry& e : vec) result->entries.append(std::move(e));
        QVector<FolderEntry>().swap(vec);
    }

    if (result->entries.size() > 1) {
        std::sort(result->entries.begin(), result->entries.end(),
                  [](const FolderEntry& a, const FolderEntry& b) {
                      return winfs::lessRelativeKey(a.relativePath, a.isDirectory,
                                                    b.relativePath, b.isDirectory);
                  });
    }

    result->progress.enumerating = false;
    result->progress.filesTotal = static_cast<quint64>(result->entries.size());
    result->progress.filesProcessed = static_cast<quint64>(result->entries.size());
    result->progress.bytesCompared = bytesCompared.load(std::memory_order_relaxed);
    result->progress.bytesTotal = result->progress.bytesCompared;
    if (onProgress) onProgress(result->progress);

    result->readErrorCount = 0;
    result->firstReadError.clear();
    for (const FolderEntry& entry : std::as_const(result->entries)) {
        if (entry.status == ReadError) {
            ++result->readErrorCount;
            if (result->firstReadError.isEmpty()) {
                result->firstReadError = QStringLiteral("读取文件失败：%1（%2）")
                    .arg(entry.relativePath, entry.detail);
            }
        }
    }
    result->ok = true;
    return true;
}

} // namespace detail
} // namespace foldercompare
