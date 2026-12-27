#include "foldercomparer.h"
#include "foldercomparer_internal.h"
#include "folderpaireval.h"
#include "folderpathfilter.h"
#include "folderscancache.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimeZone>

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

using foldercompare::detail::PairedWorkspace;
using foldercompare::detail::ScannedBatch;

namespace {

int resolveWorkerCount(int configured)
{
    if (configured > 0) {
        return qBound(1, configured, 16);
    }
    const unsigned hw = std::thread::hardware_concurrency();
    return qBound(2, static_cast<int>(hw == 0 ? 4u : hw), 8);
}

QString normalizedRootPrefix(const QString& rootPath)
{
    QString clean = QDir::fromNativeSeparators(QDir::cleanPath(QFileInfo(rootPath).absoluteFilePath()));
    if (!clean.endsWith(QLatin1Char('/'))) {
        clean.append(QLatin1Char('/'));
    }
    return clean;
}

} // namespace

namespace foldercompare {

FolderEntry::FolderEntry()
    : leftSize(-1),
      rightSize(-1),
      leftModifiedMs(-1),
      rightModifiedMs(-1),
      status(Equal),
      isDirectory(false)
{
}

FolderEntryExtra& FolderEntry::ensureExtra()
{
    if (!extra) {
        extra = std::make_shared<FolderEntryExtra>();
    }
    return *extra;
}

QString FolderEntry::leftLinkTarget() const { return extra ? extra->leftLinkTarget : QString(); }
QString FolderEntry::rightLinkTarget() const { return extra ? extra->rightLinkTarget : QString(); }
QString FolderEntry::leftVersion() const { return extra ? extra->leftVersion : QString(); }
QString FolderEntry::rightVersion() const { return extra ? extra->rightVersion : QString(); }
quint32 FolderEntry::leftHardLinkCount() const { return extra ? extra->leftHardLinkCount : 1u; }
quint32 FolderEntry::rightHardLinkCount() const { return extra ? extra->rightHardLinkCount : 1u; }
bool FolderEntry::leftLinkBroken() const { return extra ? extra->leftLinkBroken : false; }
bool FolderEntry::rightLinkBroken() const { return extra ? extra->rightLinkBroken : false; }

FolderProgress::FolderProgress()
    : enumerating(true),
      filesTotal(0),
      filesProcessed(0),
      bytesTotal(0),
      bytesCompared(0)
{
}

qint64 effectiveTimeDeltaMs(qint64 leftMs,
                            qint64 rightMs,
                            qint64 toleranceMs,
                            bool ignoreDstHour)
{
    if (leftMs < 0 || rightMs < 0) return 0;
    const qint64 delta = leftMs - rightMs;
    if (ignoreDstHour) {
        const qint64 absDelta = qAbs(delta);
        const qint64 dstDiff = qAbs(absDelta - 3600000ll);
        if (dstDiff <= qMax<qint64>(0, toleranceMs)) return 0;
    }
    return delta;
}

FolderCompareOptions::FolderCompareOptions()
    : compareContent(false),
      compareModifiedTimes(true),
      modifiedTimeToleranceSeconds(2),
      blockSize(8ll * 1024ll * 1024ll),
      includeHidden(true),
      compareEmptyDirs(false),
      ignoreDstHour(true),
      compareRules(false),
      rulesIgnoreWhitespace(true),
      rulesIgnoreCase(false),
      rulesIgnoreEol(true),
      rulesIgnoreComments(false),
      rulesStructuredNormalize(true),
      expandArchives(false),
      maxThreads(0)
{
    includePatterns << QStringLiteral("*");
}

FolderCompareResult::FolderCompareResult()
    : ok(false),
      canceled(false)
{
}

QString statusName(EntryStatus status)
{
    switch (status) {
    case Equal: return QStringLiteral("相同");
    case Different: return QStringLiteral("不同");
    case LeftOnly: return QStringLiteral("仅左侧");
    case RightOnly: return QStringLiteral("仅右侧");
    case ReadError: return QStringLiteral("读取错误");
    case LeftNewer: return QStringLiteral("左侧较新");
    case RightNewer: return QStringLiteral("右侧较新");
    }
    return QString();
}

QString formatAttributes(quint32 attributes)
{
    QString out;
    if ((attributes & AttrReadOnly) != 0u) out.append(QLatin1Char('R'));
    if ((attributes & AttrHidden) != 0u) out.append(QLatin1Char('H'));
    if ((attributes & AttrSystem) != 0u) out.append(QLatin1Char('S'));
    if ((attributes & AttrArchive) != 0u) out.append(QLatin1Char('A'));
    return out.isEmpty() ? QStringLiteral("-") : out;
}

QString linkKindName(LinkKind kind)
{
    switch (kind) {
    case LinkKind::None: return QStringLiteral("普通文件");
    case LinkKind::FileSymlink: return QStringLiteral("文件符号链接");
    case LinkKind::DirectorySymlink: return QStringLiteral("目录符号链接");
    case LinkKind::DirectoryJunction: return QStringLiteral("目录联接");
    case LinkKind::HardLink: return QStringLiteral("硬链接");
    }
    return QString();
}

bool matchesMetadataFilter(const FolderCompareOptions& options,
                           qint64 size,
                           qint64 modifiedMs,
                           quint32 attributes,
                           bool isVirtual)
{
    if (options.minFileSizeBytes >= 0 && (size < 0 || size < options.minFileSizeBytes)) return false;
    if (options.maxFileSizeBytes >= 0 && (size < 0 || size > options.maxFileSizeBytes)) return false;
    if (options.minModifiedMs >= 0 && (modifiedMs < 0 || modifiedMs < options.minModifiedMs)) return false;
    if (options.maxModifiedMs >= 0 && (modifiedMs < 0 || modifiedMs > options.maxModifiedMs)) return false;
    if (options.attributeFilter.isActive() && (isVirtual || !options.attributeFilter.matches(attributes))) {
        return false;
    }
    return true;
}

bool touchFile(const QString& path, qint64 modifiedMs, QString* error)
{
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        if (error) *error = QStringLiteral("文件不存在：%1").arg(path);
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) {
        if (error) *error = QStringLiteral("无法打开文件修改时间：%1（%2）").arg(path, file.errorString());
        return false;
    }
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(modifiedMs, QTimeZone::UTC);
    if (!file.setFileTime(dt, QFileDevice::FileModificationTime)) {
        if (error) *error = QStringLiteral("设置修改时间失败：%1（%2）").arg(path, file.errorString());
        return false;
    }
    file.close();
    return true;
}

bool setFileReadOnly(const QString& path, bool readOnly, QString* error)
{
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        if (error) *error = QStringLiteral("文件不存在：%1").arg(path);
        return false;
    }
    QFile file(path);
    QFileDevice::Permissions perms = file.permissions();
    const QFileDevice::Permissions writeMask =
        QFileDevice::WriteOwner | QFileDevice::WriteUser
        | QFileDevice::WriteGroup | QFileDevice::WriteOther;
    if (readOnly) {
        perms &= ~writeMask;
    } else {
        perms |= (QFileDevice::WriteOwner | QFileDevice::WriteUser);
    }
    if (!file.setPermissions(perms)) {
        if (error) *error = QStringLiteral("设置只读属性失败：%1（%2）").arg(path, file.errorString());
        return false;
    }
    return true;
}

FolderCompareResult compareFolders(const QString& leftRoot,
                                   const QString& rightRoot,
                                   const FolderCompareOptions& options,
                                   CancelCallback shouldCancel,
                                   ProgressCallback onProgress,
                                   EntryBatchCallback onBatch)
{
    FolderCompareResult result;
    const QFileInfo leftInfo(leftRoot);
    const QFileInfo rightInfo(rightRoot);
    const bool leftIsSnap = isSnapshotPath(leftRoot);
    const bool rightIsSnap = isSnapshotPath(rightRoot);
    if ((!leftIsSnap && (!leftInfo.exists() || !leftInfo.isDir()))
        || (!rightIsSnap && (!rightInfo.exists() || !rightInfo.isDir()))) {
        result.error = QStringLiteral("左侧或右侧文件夹（或 .bfcsnap 快照）不存在。");
        return result;
    }
    if (options.blockSize <= 0) {
        result.error = QStringLiteral("文件夹比较块大小必须大于 0。");
        return result;
    }
    if (options.modifiedTimeToleranceSeconds < 0
        || options.modifiedTimeToleranceSeconds > 315360000ll) {
        result.error = QStringLiteral("修改时间容差必须在 0 到 315360000 秒之间。");
        return result;
    }
    if (options.minFileSizeBytes >= 0 && options.maxFileSizeBytes >= 0
        && options.minFileSizeBytes > options.maxFileSizeBytes) {
        result.error = QStringLiteral("文件大小过滤范围无效：最小值不能大于最大值。");
        return result;
    }
    if (options.minModifiedMs >= 0 && options.maxModifiedMs >= 0
        && options.minModifiedMs > options.maxModifiedMs) {
        result.error = QStringLiteral("修改日期过滤范围无效：起始时间不能晚于结束时间。");
        return result;
    }
    if (shouldCancel && shouldCancel()) {
        result.canceled = true;
        return result;
    }

    AlignmentOverrideMatcher alignMatcher;
    if (!options.alignmentOverrides.isEmpty()) {
        QString alignErr;
        if (!alignMatcher.compile(options.alignmentOverrides, &alignErr)) {
            result.error = alignErr;
            return result;
        }
    }

    const int workers = resolveWorkerCount(options.maxThreads);
    const int sideThreads = qMax(1, workers / 2);

    // Progressive co-traversal scan ("边扫边看" + low peak memory without duplicate scan batches)
    // Used for standard local directory pairs when scanCache isn't already populated for both sides.
    if (!leftIsSnap && !rightIsSnap && !options.ignoreFolderStructure
        && alignMatcher.isEmpty() && !options.expandArchives) {
        bool useCachedBatchPath = false;
        if (options.scanCache && !options.bypassScanCache) {
            const detail::CompiledPathFilter filter(options);
            const QStringList prunedExcludes = filter.prunedExcludeList(options);
            const QString cleanLeft = QDir::fromNativeSeparators(
                QDir::cleanPath(QFileInfo(leftRoot).absoluteFilePath()));
            const QString cleanRight = QDir::fromNativeSeparators(
                QDir::cleanPath(QFileInfo(rightRoot).absoluteFilePath()));
            const bool hitL = options.scanCache->hasCached(
                cleanLeft, options.expandArchives, options.compareSymlinks, prunedExcludes);
            const bool hitR = options.scanCache->hasCached(
                cleanRight, options.expandArchives, options.compareSymlinks, prunedExcludes);
            useCachedBatchPath = hitL && hitR;
            if (!useCachedBatchPath) {
                if (!hitL) {
                    (void)options.scanCache->lookup(
                        cleanLeft, options.expandArchives, options.compareSymlinks, prunedExcludes, nullptr);
                }
                if (!hitR) {
                    (void)options.scanCache->lookup(
                        cleanRight, options.expandArchives, options.compareSymlinks, prunedExcludes, nullptr);
                }
            }
        }
        if (!useCachedBatchPath) {
            detail::compareFoldersStreaming(
                leftRoot, rightRoot, options, workers,
                shouldCancel, onProgress, onBatch, &result);
            return result;
        }
    }

    std::atomic<quint64> discoveredCount{0};
    std::mutex progressMutex;
    FolderProgress sharedProgress;
    PairedWorkspace workspace;

    {
        ScannedBatch leftBatch;
        ScannedBatch rightBatch;

        if (!leftIsSnap && !rightIsSnap) {
            bool leftCanceled = false, rightCanceled = false;
            bool leftOk = false, rightOk = false;

            if (workers <= 1) {
                leftOk = detail::enumerateSideParallel(
                    leftRoot, options, 1, &leftBatch, &discoveredCount,
                    &progressMutex, &sharedProgress, shouldCancel, onProgress, &leftCanceled);
                if (leftOk && !leftCanceled) {
                    rightOk = detail::enumerateSideParallel(
                        rightRoot, options, 1, &rightBatch, &discoveredCount,
                        &progressMutex, &sharedProgress, shouldCancel, onProgress, &rightCanceled);
                }
            } else {
                std::jthread rightThread([&]() {
                    rightOk = detail::enumerateSideParallel(
                        rightRoot, options, sideThreads, &rightBatch, &discoveredCount,
                        &progressMutex, &sharedProgress, shouldCancel, onProgress, &rightCanceled);
                });
                leftOk = detail::enumerateSideParallel(
                    leftRoot, options, sideThreads, &leftBatch, &discoveredCount,
                    &progressMutex, &sharedProgress, shouldCancel, onProgress, &leftCanceled);
            }
            if (leftCanceled || rightCanceled || !leftOk || !rightOk) {
                result.canceled = true;
                return result;
            }
        } else {
            if (leftIsSnap) {
                if (!detail::addSnapshotEntries(leftRoot, true, options, &leftBatch, &result,
                                                shouldCancel, onProgress)) {
                    return result;
                }
            } else {
                bool leftCanceled = false;
                if (!detail::enumerateSideParallel(
                        leftRoot, options, workers, &leftBatch, &discoveredCount,
                        &progressMutex, &sharedProgress, shouldCancel, onProgress, &leftCanceled)) {
                    result.canceled = true;
                    return result;
                }
            }
            if (rightIsSnap) {
                if (!detail::addSnapshotEntries(rightRoot, false, options, &rightBatch, &result,
                                                shouldCancel, onProgress)) {
                    return result;
                }
            } else {
                bool rightCanceled = false;
                if (!detail::enumerateSideParallel(
                        rightRoot, options, workers, &rightBatch, &discoveredCount,
                        &progressMutex, &sharedProgress, shouldCancel, onProgress, &rightCanceled)) {
                    result.canceled = true;
                    return result;
                }
            }
        }

        detail::pairScannedBatches(&leftBatch, &rightBatch, &workspace, options.ignoreFolderStructure);
    }

    if (!alignMatcher.isEmpty()) {
        detail::applyAlignmentOverrides(alignMatcher, &workspace);
    }
    detail::filterWorkspaceByMetadata(options, &workspace);

    quint64 totalBytes = 0;
    const int entryCount = workspace.entries.size();
    for (int i = 0; i < entryCount; ++i) {
        const quint8 f = workspace.flags.at(i);
        const FolderEntry& e = workspace.entries.at(i);
        if (options.compareContent && (f & detail::PairHasLeft) && (f & detail::PairHasRight)
            && e.leftSize >= 0 && (e.leftSize == e.rightSize || options.compareRules)) {
            totalBytes += static_cast<quint64>(e.leftSize);
        }
    }

    result.progress.enumerating = false;
    result.progress.filesTotal = static_cast<quint64>(entryCount);
    result.progress.filesProcessed = 0;
    result.progress.bytesTotal = totalBytes;
    result.progress.bytesCompared = 0;
    if (onProgress) onProgress(result.progress);

    if (entryCount == 0) {
        result.ok = true;
        return result;
    }

    const QString leftRootPrefix = leftIsSnap ? QString() : normalizedRootPrefix(leftRoot);
    const QString rightRootPrefix = rightIsSnap ? QString() : normalizedRootPrefix(rightRoot);

    std::atomic<int> nextIndex{0};
    std::atomic<quint64> filesProcessed{0};
    std::atomic<quint64> bytesCompared{0};
    std::atomic<bool> anyCanceled{false};
    std::atomic<qint64> lastProgressMs{0};
    std::mutex callbackMutex;
    QVector<FolderEntry> pendingBatch;
    pendingBatch.reserve(64);
    auto lastBatchTime = std::chrono::steady_clock::now();
    const auto startTime = lastBatchTime;

    const auto maybeReportProgress = [&]() {
        if (!onProgress) return;
        const qint64 nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - startTime).count();
        qint64 prev = lastProgressMs.load(std::memory_order_relaxed);
        if (nowMs - prev < 33) return;
        if (!lastProgressMs.compare_exchange_strong(prev, nowMs, std::memory_order_relaxed)) return;
        std::lock_guard<std::mutex> lock(callbackMutex);
        if (anyCanceled.load(std::memory_order_acquire)) return;
        FolderProgress p;
        p.enumerating = false;
        p.filesTotal = static_cast<quint64>(entryCount);
        p.filesProcessed = filesProcessed.load(std::memory_order_relaxed);
        p.bytesTotal = totalBytes;
        p.bytesCompared = bytesCompared.load(std::memory_order_relaxed);
        onProgress(p);
    };

    const auto pushBatchEntry = [&](const FolderEntry& entry) {
        if (!onBatch) return;
        std::lock_guard<std::mutex> lock(callbackMutex);
        if (anyCanceled.load(std::memory_order_acquire)) return;
        pendingBatch.append(entry);
        const auto now = std::chrono::steady_clock::now();
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - lastBatchTime).count();
        if (pendingBatch.size() >= 64 || elapsedMs >= 33) {
            QVector<FolderEntry> flush;
            flush.swap(pendingBatch);
            pendingBatch.reserve(64);
            lastBatchTime = now;
            onBatch(flush);
        }
    };

    const int compareThreads = qBound(1, qMin(workers, entryCount), 8);
    const int claimChunk = options.compareContent ? 8 : 64;

    const auto compareWorker = [&]() {
        while (!anyCanceled.load(std::memory_order_acquire)) {
            const int start = nextIndex.fetch_add(claimChunk, std::memory_order_relaxed);
            if (start >= entryCount) return;
            const int end = qMin(start + claimChunk, entryCount);
            for (int i = start; i < end; ++i) {
                if (anyCanceled.load(std::memory_order_acquire)
                    || (shouldCancel && shouldCancel())) {
                    anyCanceled.store(true, std::memory_order_release);
                    return;
                }
                const quint8 pf = workspace.flags.at(i);
                const detail::RarePairInfo* rarePtr = nullptr;
                if ((pf & detail::PairHasRare) != 0) {
                    const auto it = workspace.rare.constFind(i);
                    if (it != workspace.rare.constEnd()) rarePtr = &it.value();
                }
                bool itemCanceled = false;
                detail::evaluateEntryInPlace(
                    workspace.entries[i], pf, rarePtr, leftRootPrefix, rightRootPrefix,
                    options, &bytesCompared, shouldCancel, maybeReportProgress, &itemCanceled);
                if (itemCanceled) {
                    anyCanceled.store(true, std::memory_order_release);
                    return;
                }
                if (onBatch) pushBatchEntry(workspace.entries.at(i));
                filesProcessed.fetch_add(1, std::memory_order_relaxed);
                maybeReportProgress();
            }
        }
    };

    if (compareThreads <= 1) {
        compareWorker();
    } else {
        std::vector<std::jthread> pool;
        pool.reserve(static_cast<size_t>(compareThreads));
        for (int t = 0; t < compareThreads; ++t) pool.emplace_back(compareWorker);
    }

    QVector<quint8>().swap(workspace.flags);
    workspace.rare.clear();

    if (anyCanceled.load(std::memory_order_acquire)) {
        result.canceled = true;
        return result;
    }

    if (onBatch && !pendingBatch.isEmpty()) {
        onBatch(pendingBatch);
        pendingBatch.clear();
    }

    result.entries = std::move(workspace.entries);
    result.progress.filesProcessed = static_cast<quint64>(entryCount);
    result.progress.bytesCompared = bytesCompared.load(std::memory_order_relaxed);
    if (onProgress) onProgress(result.progress);

    result.readErrorCount = 0;
    result.firstReadError.clear();
    for (const FolderEntry& entry : std::as_const(result.entries)) {
        if (entry.status == ReadError) {
            ++result.readErrorCount;
            if (result.firstReadError.isEmpty()) {
                result.firstReadError = QStringLiteral("读取文件失败：%1（%2）")
                    .arg(entry.relativePath, entry.detail);
            }
        }
    }
    result.ok = true;
    return result;
}

} // namespace foldercompare
