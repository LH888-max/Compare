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

void appendScannedWithExtra(detail::ScannedBatch* batch,
                            detail::ScannedItem&& item,
                            detail::ScannedItemExtra&& extra,
                            bool hasExtra)
{
    if (hasExtra) {
        item.extraIdx = batch->extras.size();
        batch->extras.append(std::move(extra));
    }
    batch->items.append(std::move(item));
}

bool filterCachedItemsToBatch(const QVector<CachedScanItem>& cached,
                              const QString& rootPrefix,
                              const FolderCompareOptions& options,
                              const detail::CompiledPathFilter& filter,
                              detail::ScannedBatch* outBatch)
{
    outBatch->clear();
    outBatch->items.reserve(cached.size());
    for (const CachedScanItem& raw : cached) {
        if (!options.includeHidden && raw.isHidden && (options.compareSymlinks || !raw.linkBroken)) continue;
        if (isReparseLinkKind(raw.linkKind)) {
            if (options.compareSymlinks) {
                if (!filter.shouldInclude(raw.relativePath)) continue;
                detail::ScannedItem item;
                item.relativePath = raw.relativePath;
                item.size = raw.isDirectory ? 0 : (raw.rawSize >= 0 ? raw.rawSize : 0);
                item.modifiedMs = raw.rawModifiedMs >= 0 ? raw.rawModifiedMs : raw.modifiedMs;
                item.attributes = raw.attributes;
                item.linkKind = raw.linkKind;
                if (raw.linkBroken) item.flags |= detail::ScanLinkBroken;
                detail::ScannedItemExtra ex;
                ex.linkTarget = raw.linkTarget;
                appendScannedWithExtra(outBatch, std::move(item), std::move(ex), true);
                continue;
            }
            if (raw.linkBroken) {
                if (!filter.shouldInclude(raw.relativePath)) continue;
                detail::ScannedItem item;
                item.relativePath = raw.relativePath;
                item.attributes = raw.attributes;
                item.linkKind = raw.linkKind;
                item.flags = detail::ScanLinkBroken | detail::ScanReadError;
                detail::ScannedItemExtra ex;
                ex.linkTarget = raw.linkTarget;
                ex.readErrorDetail = QStringLiteral("悬空符号链接，目标不存在");
                appendScannedWithExtra(outBatch, std::move(item), std::move(ex), true);
                continue;
            }
            if (raw.isDirectory || !filter.shouldInclude(raw.relativePath)) continue;
            qint64 targetSize = raw.size;
            qint64 targetMs = raw.modifiedMs;
            if (targetSize <= 0) {
                (void)winfs::statFollowedTarget(rootPrefix + raw.relativePath, &targetSize, &targetMs);
            }
            detail::ScannedItem item;
            item.relativePath = raw.relativePath;
            item.size = targetSize;
            item.modifiedMs = targetMs;
            item.attributes = raw.attributes;
            item.linkKind = raw.linkKind;
            detail::ScannedItemExtra ex;
            ex.linkTarget = raw.linkTarget;
            appendScannedWithExtra(outBatch, std::move(item), std::move(ex), !raw.linkTarget.isEmpty());
            continue;
        }
        if (raw.isDirectory) {
            if (raw.readError) {
                detail::ScannedItem item;
                item.relativePath = raw.relativePath;
                item.attributes = raw.attributes;
                item.flags = detail::ScanIsDirectory | detail::ScanReadError;
                detail::ScannedItemExtra ex;
                ex.readErrorDetail = raw.readErrorDetail;
                appendScannedWithExtra(outBatch, std::move(item), std::move(ex), true);
                continue;
            }
            if (!options.compareEmptyDirs) continue;
            QString cleanRel = raw.relativePath;
            if (cleanRel.endsWith(QLatin1Char('/'))) cleanRel.chop(1);
            if (!filter.shouldInclude(cleanRel)) continue;
            detail::ScannedItem item;
            item.relativePath = raw.relativePath;
            item.attributes = raw.attributes;
            item.flags = detail::ScanIsDirectory;
            outBatch->items.append(std::move(item));
            continue;
        }
        if (!filter.shouldInclude(raw.relativePath)) continue;
        detail::ScannedItem item;
        item.relativePath = raw.relativePath;
        item.size = raw.size;
        item.modifiedMs = raw.modifiedMs;
        item.attributes = raw.attributes;
        item.linkKind = raw.linkKind;
        if (raw.isVirtual) item.flags |= detail::ScanIsVirtual;
        if (raw.hasCrc) item.flags |= detail::ScanHasCrc;
        if (raw.readError) item.flags |= detail::ScanReadError;
        const bool needExtra = raw.isVirtual || raw.hasCrc || raw.readError
            || raw.hardLinkCount > 1 || raw.volumeSerial != 0 || !raw.linkTarget.isEmpty();
        if (needExtra) {
            detail::ScannedItemExtra ex;
            ex.virtualPath = raw.virtualPath;
            ex.linkTarget = raw.linkTarget;
            ex.readErrorDetail = raw.readErrorDetail;
            ex.crc32 = raw.crc32;
            ex.volumeSerial = raw.volumeSerial;
            ex.fileIndex = raw.fileIndex;
            ex.hardLinkCount = raw.hardLinkCount;
            appendScannedWithExtra(outBatch, std::move(item), std::move(ex), true);
        } else {
            outBatch->items.append(std::move(item));
        }
    }
    return true;
}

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

bool isSafeRelativePath(const QString& rel)
{
    if (rel.isEmpty()) return false;
    const QString norm = QDir::fromNativeSeparators(rel);
    if (norm.startsWith(QLatin1Char('/')) || QFileInfo(norm).isAbsolute()) return false;
    const QStringList parts = norm.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& p : parts) {
        if (p == QLatin1String("..")) return false;
    }
    return !parts.isEmpty();
}

bool shouldInclude(const FolderCompareOptions& options, const QString& relativePath)
{
    return shouldIncludePath(options, relativePath);
}

bool enumerateSideParallel(const QString& rootPath,
                           const FolderCompareOptions& options,
                           int workerCount,
                           ScannedBatch* outBatch,
                           std::atomic<quint64>* discoveredCount,
                           std::mutex* progressMutex,
                           FolderProgress* sharedProgress,
                           CancelCallback shouldCancel,
                           ProgressCallback onProgress,
                           bool* canceledOut)
{
    if (outBatch) outBatch->clear();
    if (canceledOut) *canceledOut = false;

    const CompiledPathFilter filter(options);
    const QStringList prunedExcludes = filter.prunedExcludeList(options);
    const QString cleanRoot = QDir::fromNativeSeparators(
        QDir::cleanPath(QFileInfo(rootPath).absoluteFilePath()));
    const QString rootPrefix = cleanRoot.endsWith(QLatin1Char('/'))
        ? cleanRoot : (cleanRoot + QLatin1Char('/'));

    if (options.scanCache && !options.bypassScanCache) {
        QVector<CachedScanItem> cachedRaw;
        if (options.scanCache->lookup(cleanRoot, options.expandArchives,
                                      options.compareSymlinks, prunedExcludes, &cachedRaw)) {
            if (shouldCancel && shouldCancel()) {
                if (canceledOut) *canceledOut = true;
                return false;
            }
            if (outBatch) {
                filterCachedItemsToBatch(cachedRaw, rootPrefix, options, filter, outBatch);
                if (discoveredCount) {
                    discoveredCount->fetch_add(static_cast<quint64>(outBatch->items.size()),
                                               std::memory_order_relaxed);
                }
            }
            return true;
        }
    }

    const bool populateCache = static_cast<bool>(options.scanCache);
    const int threads = qBound(1, workerCount, 4);

    struct PendingDir {
        QString absPath;
        QString relPrefix;
        bool inheritedHidden = false;
        quint32 attributes = AttrNone;
    };

    std::mutex queueMutex;
    std::condition_variable queueCv;
    QVector<PendingDir> pendingDirs;
    pendingDirs.append(PendingDir{cleanRoot, QString(), false, AttrNone});
    int activeWorkers = 0;
    std::atomic<bool> canceled{false};
    std::atomic<qint64> lastReportMs{0};
    const auto startTime = std::chrono::steady_clock::now();

    const auto reportProgressThrottled = [&]() {
        if (!onProgress || !progressMutex || !sharedProgress) return;
        const qint64 nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - startTime).count();
        qint64 prev = lastReportMs.load(std::memory_order_relaxed);
        if (nowMs - prev < 40) return;
        if (!lastReportMs.compare_exchange_strong(prev, nowMs, std::memory_order_relaxed)) return;
        std::lock_guard<std::mutex> lock(*progressMutex);
        sharedProgress->enumerating = true;
        const quint64 latest = discoveredCount->load(std::memory_order_relaxed);
        if (latest > sharedProgress->filesProcessed) sharedProgress->filesProcessed = latest;
        onProgress(*sharedProgress);
    };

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

    std::vector<ScannedBatch> perThreadBatches(static_cast<size_t>(threads));
    std::vector<QVector<CachedScanItem>> perThreadCache(
        populateCache ? static_cast<size_t>(threads) : size_t(0));

    const auto workerFn = [&](int tid) {
        ScannedBatch& localBatch = perThreadBatches[static_cast<size_t>(tid)];
        QVector<CachedScanItem>* localCache = populateCache
            ? &perThreadCache[static_cast<size_t>(tid)] : nullptr;
        QVector<winfs::RawDirEntry> rawChildren;
        QVector<PendingDir> localSubdirs;

        while (true) {
            PendingDir curDir;
            {
                std::unique_lock<std::mutex> lock(queueMutex);
                queueCv.wait(lock, [&]() {
                    return canceled.load(std::memory_order_acquire)
                        || !pendingDirs.isEmpty() || activeWorkers == 0;
                });
                if (canceled.load(std::memory_order_acquire) || pendingDirs.isEmpty()) return;
                curDir = pendingDirs.takeLast();
                ++activeWorkers;
            }

            if (checkCanceled()) {
                std::lock_guard<std::mutex> lock(queueMutex);
                --activeWorkers;
                queueCv.notify_all();
                return;
            }

            bool accessDenied = false;
            const bool enumOk = winfs::enumerateDirectory(curDir.absPath, &rawChildren, &accessDenied);
            localSubdirs.clear();

            if (!enumOk && accessDenied && !curDir.relPrefix.isEmpty()) {
                const QString relWithSlash = curDir.relPrefix + QLatin1Char('/');
                if (localCache) {
                    CachedScanItem ci;
                    ci.relativePath = relWithSlash;
                    ci.attributes = curDir.attributes;
                    ci.isDirectory = true;
                    ci.isHidden = curDir.inheritedHidden;
                    ci.readError = true;
                    ci.readErrorDetail = QStringLiteral("目录不可读或无访问权限");
                    localCache->append(std::move(ci));
                } else {
                    ScannedItem item;
                    item.relativePath = relWithSlash;
                    item.attributes = curDir.attributes;
                    item.flags = ScanIsDirectory | ScanReadError;
                    ScannedItemExtra ex;
                    ex.readErrorDetail = QStringLiteral("目录不可读或无访问权限");
                    appendScannedWithExtra(&localBatch, std::move(item), std::move(ex), true);
                }
            } else if (enumOk && rawChildren.isEmpty()) {
                if (!curDir.relPrefix.isEmpty()) {
                    const QString relWithSlash = curDir.relPrefix + QLatin1Char('/');
                    if (localCache) {
                        CachedScanItem ci;
                        ci.relativePath = relWithSlash;
                        ci.attributes = curDir.attributes;
                        ci.isDirectory = true;
                        ci.isHidden = curDir.inheritedHidden;
                        localCache->append(std::move(ci));
                        discoveredCount->fetch_add(1, std::memory_order_relaxed);
                        reportProgressThrottled();
                    } else if (options.compareEmptyDirs && filter.shouldInclude(curDir.relPrefix)) {
                        ScannedItem item;
                        item.relativePath = relWithSlash;
                        item.attributes = curDir.attributes;
                        item.flags = ScanIsDirectory;
                        localBatch.items.append(std::move(item));
                        discoveredCount->fetch_add(1, std::memory_order_relaxed);
                        reportProgressThrottled();
                    }
                }
            } else if (enumOk) {
                int entryCounter = 0;
                int visibleChildren = 0;
                for (const winfs::RawDirEntry& raw : rawChildren) {
                    if ((++entryCounter & 63) == 0 && checkCanceled()) break;
                    const bool entryHidden = curDir.inheritedHidden || raw.isHidden;
                    const bool isLink = raw.isReparsePoint && isReparseLinkKind(raw.linkKind);

                    if (!populateCache && !options.includeHidden && entryHidden && !isLink) continue;
                    ++visibleChildren;

                    QString relativePath;
                    if (curDir.relPrefix.isEmpty()) {
                        relativePath = raw.name;
                    } else {
                        relativePath.reserve(curDir.relPrefix.size() + 1 + raw.name.size());
                        relativePath.append(curDir.relPrefix);
                        relativePath.append(QLatin1Char('/'));
                        relativePath.append(raw.name);
                    }

                    QString absPath;
                    const auto ensureAbsPath = [&]() -> const QString& {
                        if (absPath.isEmpty()) {
                            absPath.reserve(curDir.absPath.size() + 1 + raw.name.size());
                            absPath.append(curDir.absPath);
                            if (!curDir.absPath.endsWith(QLatin1Char('/'))) absPath.append(QLatin1Char('/'));
                            absPath.append(raw.name);
                        }
                        return absPath;
                    };

                    if (isLink) {
                        winfs::LinkMetadata linkMeta;
                        (void)winfs::inspectReparsePoint(ensureAbsPath(), raw.linkKind, &linkMeta);
                        const LinkKind resolvedKind = linkMeta.kind != LinkKind::None
                            ? linkMeta.kind : raw.linkKind;
                        if (localCache) {
                            qint64 linkSize = raw.size;
                            qint64 linkMtime = raw.modifiedMs;
                            if (!linkMeta.broken && !raw.isDirectory) {
                                (void)winfs::statFollowedTarget(ensureAbsPath(), &linkSize, &linkMtime);
                            }
                            CachedScanItem ci;
                            ci.relativePath = relativePath;
                            ci.size = linkSize;
                            ci.modifiedMs = linkMtime;
                            ci.rawSize = raw.isDirectory ? 0 : raw.size;
                            ci.rawModifiedMs = raw.modifiedMs;
                            ci.attributes = raw.attributes;
                            ci.linkKind = resolvedKind;
                            ci.linkTarget = linkMeta.target;
                            ci.linkBroken = linkMeta.broken;
                            ci.isDirectory = raw.isDirectory;
                            ci.isHidden = entryHidden;
                            localCache->append(std::move(ci));
                            discoveredCount->fetch_add(1, std::memory_order_relaxed);
                            reportProgressThrottled();
                            continue;
                        }
                        if (options.compareSymlinks) {
                            if ((!options.includeHidden && entryHidden) || !filter.shouldInclude(relativePath)) {
                                continue;
                            }
                            ScannedItem item;
                            item.relativePath = std::move(relativePath);
                            item.size = raw.isDirectory ? 0 : raw.size;
                            item.modifiedMs = raw.modifiedMs;
                            item.attributes = raw.attributes;
                            item.linkKind = resolvedKind;
                            if (linkMeta.broken) item.flags |= ScanLinkBroken;
                            ScannedItemExtra ex;
                            ex.linkTarget = std::move(linkMeta.target);
                            appendScannedWithExtra(&localBatch, std::move(item), std::move(ex), true);
                            discoveredCount->fetch_add(1, std::memory_order_relaxed);
                            reportProgressThrottled();
                            continue;
                        }
                        if (linkMeta.broken) {
                            if (!filter.shouldInclude(relativePath)) continue;
                            ScannedItem item;
                            item.relativePath = std::move(relativePath);
                            item.attributes = raw.attributes;
                            item.linkKind = resolvedKind;
                            item.flags = ScanLinkBroken | ScanReadError;
                            ScannedItemExtra ex;
                            ex.linkTarget = std::move(linkMeta.target);
                            ex.readErrorDetail = QStringLiteral("悬空符号链接，目标不存在");
                            appendScannedWithExtra(&localBatch, std::move(item), std::move(ex), true);
                            discoveredCount->fetch_add(1, std::memory_order_relaxed);
                            reportProgressThrottled();
                            continue;
                        }
                        if (raw.isDirectory || (!options.includeHidden && entryHidden)
                            || !filter.shouldInclude(relativePath)) {
                            continue;
                        }
                        qint64 targetSize = raw.size;
                        qint64 targetMs = raw.modifiedMs;
                        (void)winfs::statFollowedTarget(ensureAbsPath(), &targetSize, &targetMs);
                        ScannedItem item;
                        item.relativePath = std::move(relativePath);
                        item.size = targetSize;
                        item.modifiedMs = targetMs;
                        item.attributes = raw.attributes;
                        item.linkKind = resolvedKind;
                        ScannedItemExtra ex;
                        ex.linkTarget = std::move(linkMeta.target);
                        appendScannedWithExtra(&localBatch, std::move(item), std::move(ex), !ex.linkTarget.isEmpty());
                        discoveredCount->fetch_add(1, std::memory_order_relaxed);
                        reportProgressThrottled();
                        continue;
                    }

                    if (raw.isDirectory) {
                        if (filter.shouldPruneDir(relativePath)) continue;
                        if (!raw.isReadable) {
                            const QString relWithSlash = relativePath + QLatin1Char('/');
                            if (localCache) {
                                CachedScanItem ci;
                                ci.relativePath = relWithSlash;
                                ci.attributes = raw.attributes;
                                ci.isDirectory = true;
                                ci.isHidden = entryHidden;
                                ci.readError = true;
                                ci.readErrorDetail = QStringLiteral("目录不可读或无访问权限");
                                localCache->append(std::move(ci));
                            } else {
                                ScannedItem item;
                                item.relativePath = relWithSlash;
                                item.attributes = raw.attributes;
                                item.flags = ScanIsDirectory | ScanReadError;
                                ScannedItemExtra ex;
                                ex.readErrorDetail = QStringLiteral("目录不可读或无访问权限");
                                appendScannedWithExtra(&localBatch, std::move(item), std::move(ex), true);
                            }
                            continue;
                        }
                        localSubdirs.append(PendingDir{ensureAbsPath(), std::move(relativePath), entryHidden, raw.attributes});
                        continue;
                    }

                    if (options.expandArchives && archivecompare::isSupportedArchivePath(ensureAbsPath())) {
                        if (!populateCache && !filter.excludeSet.rules.isEmpty()
                            && filter.excludeSet.matches(relativePath)) {
                            continue;
                        }
                        QVector<archivecompare::ArchiveEntry> archEntries;
                        QString archError;
                        bool archCanceled = false;
                        if (archivecompare::listArchiveEntries(ensureAbsPath(), &archEntries, &archError,
                                                               shouldCancel, &archCanceled)) {
                            const qint64 fallbackMs = raw.modifiedMs;
                            for (const archivecompare::ArchiveEntry& ae : archEntries) {
                                if (ae.directory) continue;
                                const QString cleanInner = QDir::cleanPath(QDir::fromNativeSeparators(ae.path));
                                if (!isSafeRelativePath(cleanInner)) continue;
                                const QString virtualRel = relativePath + QLatin1Char('/') + cleanInner;
                                if (!populateCache && !filter.shouldInclude(virtualRel)) continue;
                                const qint64 entryMs = ae.modifiedMs >= 0
                                    ? ae.modifiedMs
                                    : (ae.dosTimestamp != 0
                                           ? archivecompare::dosTimestampToMs(ae.dosTimestamp)
                                           : fallbackMs);
                                if (localCache) {
                                    CachedScanItem ci;
                                    ci.relativePath = virtualRel;
                                    ci.virtualPath = ensureAbsPath() + QLatin1Char('!') + cleanInner;
                                    ci.size = static_cast<qint64>(ae.uncompressedSize);
                                    ci.modifiedMs = entryMs >= 0 ? entryMs : fallbackMs;
                                    ci.hasCrc = (ae.crc32 != 0 || ae.uncompressedSize == 0);
                                    ci.crc32 = ae.crc32;
                                    ci.isVirtual = true;
                                    ci.isHidden = entryHidden;
                                    localCache->append(std::move(ci));
                                } else {
                                    ScannedItem item;
                                    item.relativePath = virtualRel;
                                    item.size = static_cast<qint64>(ae.uncompressedSize);
                                    item.modifiedMs = entryMs >= 0 ? entryMs : fallbackMs;
                                    item.flags = ScanIsVirtual | ((ae.crc32 != 0 || ae.uncompressedSize == 0) ? ScanHasCrc : 0);
                                    ScannedItemExtra ex;
                                    ex.virtualPath = ensureAbsPath() + QLatin1Char('!') + cleanInner;
                                    ex.crc32 = ae.crc32;
                                    appendScannedWithExtra(&localBatch, std::move(item), std::move(ex), true);
                                }
                                discoveredCount->fetch_add(1, std::memory_order_relaxed);
                                reportProgressThrottled();
                            }
                            continue;
                        }
                        if (archCanceled) {
                            canceled.store(true, std::memory_order_release);
                            break;
                        }
                    }

                    if (!populateCache && !filter.shouldInclude(relativePath)) continue;

                    winfs::LinkMetadata hlMeta;
                    if (options.compareSymlinks) {
                        (void)winfs::inspectHardLinkInfo(ensureAbsPath(), &hlMeta);
                    }

                    if (localCache) {
                        CachedScanItem ci;
                        ci.relativePath = std::move(relativePath);
                        ci.size = raw.size;
                        ci.modifiedMs = raw.modifiedMs;
                        ci.attributes = raw.attributes;
                        ci.linkKind = hlMeta.kind;
                        ci.volumeSerial = hlMeta.volumeSerial;
                        ci.fileIndex = hlMeta.fileIndex;
                        ci.hardLinkCount = hlMeta.hardLinkCount;
                        ci.isHidden = entryHidden;
                        localCache->append(std::move(ci));
                    } else {
                        ScannedItem item;
                        item.relativePath = std::move(relativePath);
                        item.size = raw.size;
                        item.modifiedMs = raw.modifiedMs;
                        item.attributes = raw.attributes;
                        item.linkKind = hlMeta.kind;
                        if (hlMeta.hardLinkCount > 1 || hlMeta.volumeSerial != 0) {
                            ScannedItemExtra ex;
                            ex.volumeSerial = hlMeta.volumeSerial;
                            ex.fileIndex = hlMeta.fileIndex;
                            ex.hardLinkCount = hlMeta.hardLinkCount;
                            appendScannedWithExtra(&localBatch, std::move(item), std::move(ex), true);
                        } else {
                            localBatch.items.append(std::move(item));
                        }
                    }
                    discoveredCount->fetch_add(1, std::memory_order_relaxed);
                    reportProgressThrottled();
                }

                if (!populateCache && visibleChildren == 0 && !curDir.relPrefix.isEmpty()
                    && options.compareEmptyDirs && filter.shouldInclude(curDir.relPrefix)) {
                    ScannedItem item;
                    item.relativePath = curDir.relPrefix + QLatin1Char('/');
                    item.attributes = curDir.attributes;
                    item.flags = ScanIsDirectory;
                    localBatch.items.append(std::move(item));
                    discoveredCount->fetch_add(1, std::memory_order_relaxed);
                    reportProgressThrottled();
                }
            }

            {
                std::lock_guard<std::mutex> lock(queueMutex);
                if (!canceled.load(std::memory_order_acquire)) {
                    for (PendingDir& sd : localSubdirs) pendingDirs.append(std::move(sd));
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
        if (canceledOut) *canceledOut = true;
        return false;
    }

    if (populateCache) {
        int totalCached = 0;
        for (const QVector<CachedScanItem>& vec : perThreadCache) totalCached += vec.size();
        QVector<CachedScanItem> allCached;
        allCached.reserve(totalCached);
        for (QVector<CachedScanItem>& vec : perThreadCache) {
            for (CachedScanItem& ci : vec) allCached.append(std::move(ci));
            QVector<CachedScanItem>().swap(vec);
        }
        if (outBatch) filterCachedItemsToBatch(allCached, rootPrefix, options, filter, outBatch);
        options.scanCache->store(cleanRoot, options.expandArchives,
                                 options.compareSymlinks, prunedExcludes, std::move(allCached));
        return true;
    }

    if (outBatch) {
        int totalItems = 0;
        int totalExtras = 0;
        for (const ScannedBatch& tb : perThreadBatches) {
            totalItems += tb.items.size();
            totalExtras += tb.extras.size();
        }
        outBatch->items.reserve(totalItems);
        if (totalExtras > 0) outBatch->extras.reserve(totalExtras);
        for (ScannedBatch& tb : perThreadBatches) {
            const int extraOffset = outBatch->extras.size();
            for (ScannedItemExtra& ex : tb.extras) outBatch->extras.append(std::move(ex));
            for (ScannedItem& item : tb.items) {
                if (item.extraIdx >= 0) item.extraIdx += extraOffset;
                outBatch->items.append(std::move(item));
            }
            tb.clear();
        }
    }
    return true;
}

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
