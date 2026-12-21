#include "foldercomparer.h"
#include "foldercomparer_internal.h"
#include "textcomparer.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

using foldercompare::detail::FilePair;
using foldercompare::detail::ScannedItem;

namespace {

int resolveWorkerCount(int configured)
{
    if (configured > 0) {
        return qBound(1, configured, 16);
    }
    const unsigned hw = std::thread::hardware_concurrency();
    return qBound(2, static_cast<int>(hw == 0 ? 4u : hw), 8);
}

foldercompare::EntryStatus compareContents(const FilePair& pair,
                                           qint64 blockSize,
                                           std::atomic<quint64>* bytesCompared,
                                           QString* detail,
                                           const foldercompare::CancelCallback& shouldCancel,
                                           const std::function<void()>& reportProgress,
                                           bool* canceled)
{
    QFile left(pair.leftPath);
    QFile right(pair.rightPath);
    if (!left.open(QIODevice::ReadOnly) || !right.open(QIODevice::ReadOnly)) {
        *detail = QString::fromUtf8("无法打开一个或两个文件");
        return foldercompare::ReadError;
    }

    const qint64 chunkSize = blockSize > 0 ? blockSize : 8ll * 1024ll * 1024ll;
    qint64 remaining = pair.leftSize;
    while (remaining > 0) {
        if (shouldCancel && shouldCancel()) {
            *canceled = true;
            return foldercompare::ReadError;
        }
        const qint64 want = qMin(remaining, chunkSize);
        const QByteArray leftData = left.read(want);
        const QByteArray rightData = right.read(want);
        if (leftData.size() != want || rightData.size() != want) {
            *detail = QString::fromUtf8("读取失败或比较期间文件发生变化");
            return foldercompare::ReadError;
        }
        bytesCompared->fetch_add(static_cast<quint64>(want), std::memory_order_relaxed);
        if (reportProgress) reportProgress();
        if (leftData != rightData) {
            *detail = QString::fromUtf8("文件内容不同");
            return foldercompare::Different;
        }
        remaining -= want;
    }
    if (!left.atEnd() || !right.atEnd()) {
        *detail = QString::fromUtf8("读取失败或比较期间文件发生变化");
        return foldercompare::ReadError;
    }
    return foldercompare::Equal;
}

bool looksBinaryFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray sample = file.read(8192);
    if (sample.size() >= 2) {
        const unsigned char b0 = static_cast<unsigned char>(sample.at(0));
        const unsigned char b1 = static_cast<unsigned char>(sample.at(1));
        if ((b0 == 0xFF && b1 == 0xFE) || (b0 == 0xFE && b1 == 0xFF)) {
            return false; // UTF-16 BOM text
        }
    }
    return sample.contains('\0');
}

foldercompare::EntryStatus compareContentsByRules(const FilePair& pair,
                                                  const foldercompare::FolderCompareOptions& options,
                                                  std::atomic<quint64>* bytesCompared,
                                                  QString* detail,
                                                  const foldercompare::CancelCallback& shouldCancel,
                                                  const std::function<void()>& reportProgress,
                                                  bool* canceled)
{
    if (looksBinaryFile(pair.leftPath) || looksBinaryFile(pair.rightPath)) {
        if (pair.leftSize != pair.rightSize) {
            *detail = QString::fromUtf8("文件大小不同");
            return foldercompare::Different;
        }
        return compareContents(pair, options.blockSize, bytesCompared, detail,
                               shouldCancel, reportProgress, canceled);
    }
    textcompare::TextCompareOptions textOpts;
    textOpts.hideMinor = true;
    textOpts.ignoreWhitespace = options.rulesIgnoreWhitespace;
    textOpts.ignoreCase = options.rulesIgnoreCase;
    textOpts.compareEol = !options.rulesIgnoreEol;
    textOpts.ignoreComments = options.rulesIgnoreComments;
    if (options.rulesStructuredNormalize) {
        textOpts.structuredFormat = textcompare::StructuredFormat::Auto;
    }
    textOpts.ignorePatterns = options.rulesIgnorePatterns;
    textOpts.maxDifferences = 1;
    textOpts.stopAfterMaxDifferences = true;
    const textcompare::TextCompareResult res = textcompare::compareTextFiles(
        pair.leftPath, pair.rightPath, textOpts, shouldCancel);
    if (res.canceled) {
        *canceled = true;
        return foldercompare::ReadError;
    }
    if (!res.ok) {
        *detail = res.error.isEmpty() ? QString::fromUtf8("文本规则比较失败") : res.error;
        return foldercompare::ReadError;
    }
    if (pair.leftSize > 0) {
        bytesCompared->fetch_add(static_cast<quint64>(pair.leftSize), std::memory_order_relaxed);
        if (reportProgress) reportProgress();
    }
    if (!res.equal) {
        *detail = QString::fromUtf8("文件内容不同（规则比对）");
        return foldercompare::Different;
    }
    *detail = QString::fromUtf8("按文本规则相同");
    return foldercompare::Equal;
}

foldercompare::EntryStatus classifyNewerStatus(qint64 leftMs,
                                               qint64 rightMs,
                                               qint64 toleranceMs,
                                               bool ignoreDstHour,
                                               bool)
{
    const qint64 clampedTol = qMax<qint64>(0, toleranceMs);
    const qint64 delta = foldercompare::effectiveTimeDeltaMs(
        leftMs, rightMs, clampedTol, ignoreDstHour);
    if (delta > clampedTol) {
        return foldercompare::LeftNewer;
    }
    if (delta < -clampedTol) {
        return foldercompare::RightNewer;
    }
    return foldercompare::Different;
}

foldercompare::FolderEntry evaluatePair(const FilePair& pair,
                                        const QString& rightRoot,
                                        const foldercompare::FolderCompareOptions& options,
                                        std::atomic<quint64>* bytesCompared,
                                        const foldercompare::CancelCallback& shouldCancel,
                                        const std::function<void()>& reportProgress,
                                        bool* canceledOut)
{
    foldercompare::FolderEntry entry;
    entry.relativePath = pair.relativePath;
    entry.rightRelativePath = pair.rightRelativePath;
    entry.leftPath = pair.leftPath;
    entry.rightPath = pair.rightPath;
    entry.leftSize = pair.leftSize;
    entry.rightSize = pair.rightSize;
    entry.leftModifiedMs = pair.leftModifiedMs;
    entry.rightModifiedMs = pair.rightModifiedMs;
    entry.isDirectory = pair.isDirectory;

    if (pair.leftReadError || pair.rightReadError) {
        entry.status = foldercompare::ReadError;
        if (pair.leftReadError && pair.rightReadError
            && pair.leftReadErrorDetail != pair.rightReadErrorDetail) {
            entry.detail = QString::fromUtf8("左：%1；右：%2")
                .arg(pair.leftReadErrorDetail, pair.rightReadErrorDetail);
        } else {
            entry.detail = pair.leftReadError ? pair.leftReadErrorDetail : pair.rightReadErrorDetail;
        }
        return entry;
    }
    const bool needContent = options.compareContent || options.compareRules;
    if (pair.isDirectory) {
        entry.detail = QString::fromUtf8("空目录");
        if (!pair.hasRight) {
            entry.status = foldercompare::LeftOnly;
        } else if (!pair.hasLeft) {
            entry.status = foldercompare::RightOnly;
            if (!pair.rightVirtual) {
                entry.relativePath = QDir::cleanPath(QDir(rightRoot).relativeFilePath(pair.rightPath))
                    + QLatin1Char('/');
            }
        } else {
            entry.status = foldercompare::Equal;
        }
    } else if (!pair.hasRight) {
        entry.status = foldercompare::LeftOnly;
    } else if (!pair.hasLeft) {
        entry.status = foldercompare::RightOnly;
        if (!pair.rightVirtual) {
            entry.relativePath = QDir(rightRoot).relativeFilePath(pair.rightPath);
        }
    } else if (pair.leftSize < 0 || pair.rightSize < 0) {
        entry.status = foldercompare::ReadError;
        entry.detail = QString::fromUtf8("无法读取文件大小");
    } else if (pair.leftSize != pair.rightSize
               && !(options.compareRules && !pair.leftVirtual && !pair.rightVirtual)) {
        if (options.compareModifiedTimes) {
            const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
            entry.status = classifyNewerStatus(pair.leftModifiedMs, pair.rightModifiedMs,
                                               toleranceMs, options.ignoreDstHour, false);
        } else {
            entry.status = foldercompare::Different;
        }
        entry.detail = QString::fromUtf8("文件大小不同");
    } else if (!needContent) {
        entry.status = foldercompare::Equal;
        entry.detail = options.compareModifiedTimes
            ? QString::fromUtf8("大小和修改时间相同")
            : QString::fromUtf8("文件大小相同");
    } else if (pair.leftVirtual || pair.rightVirtual) {
        quint32 lCrc = pair.leftCrc32;
        quint32 rCrc = pair.rightCrc32;
        bool lHaveCrc = pair.hasLeftCrc;
        bool rHaveCrc = pair.hasRightCrc;
        QString crcErr;
        if (!lHaveCrc && !pair.leftVirtual) {
            if (foldercompare::computeFileCrc32(pair.leftPath, &lCrc, &crcErr, shouldCancel)) {
                lHaveCrc = true;
            } else if (shouldCancel && shouldCancel()) {
                *canceledOut = true;
                return entry;
            } else {
                entry.status = foldercompare::ReadError;
                entry.detail = crcErr;
            }
        }
        if (entry.status != foldercompare::ReadError && !rHaveCrc && !pair.rightVirtual) {
            if (foldercompare::computeFileCrc32(pair.rightPath, &rCrc, &crcErr, shouldCancel)) {
                rHaveCrc = true;
            } else if (shouldCancel && shouldCancel()) {
                *canceledOut = true;
                return entry;
            } else {
                entry.status = foldercompare::ReadError;
                entry.detail = crcErr;
            }
        }
        if (entry.status != foldercompare::ReadError) {
            if (lHaveCrc && rHaveCrc) {
                if (lCrc == rCrc) {
                    entry.status = foldercompare::Equal;
                    entry.detail = QString::fromUtf8("CRC32 校验一致（%1）")
                        .arg(QString::number(lCrc, 16).toUpper().rightJustified(8, QLatin1Char('0')));
                } else {
                    if (options.compareModifiedTimes) {
                        const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
                        entry.status = classifyNewerStatus(pair.leftModifiedMs, pair.rightModifiedMs,
                                                           toleranceMs, options.ignoreDstHour, false);
                    } else {
                        entry.status = foldercompare::Different;
                    }
                    entry.detail = QString::fromUtf8("CRC32 校验不同（左 %1 / 右 %2）")
                        .arg(QString::number(lCrc, 16).toUpper().rightJustified(8, QLatin1Char('0')),
                             QString::number(rCrc, 16).toUpper().rightJustified(8, QLatin1Char('0')));
                }
            } else {
                entry.status = foldercompare::Equal;
                entry.detail = QString::fromUtf8("归档条目大小相同");
            }
        }
    } else {
        bool canceled = false;
        entry.status = options.compareRules
            ? compareContentsByRules(pair, options, bytesCompared, &entry.detail,
                                     shouldCancel, reportProgress, &canceled)
            : compareContents(pair, options.blockSize, bytesCompared, &entry.detail,
                              shouldCancel, reportProgress, &canceled);
        if (canceled) {
            *canceledOut = true;
            return entry;
        }
        if (entry.status == foldercompare::Different && options.compareModifiedTimes) {
            const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
            entry.status = classifyNewerStatus(pair.leftModifiedMs, pair.rightModifiedMs,
                                               toleranceMs, options.ignoreDstHour, false);
            if (entry.status == foldercompare::Different
                && pair.leftModifiedMs >= 0 && pair.rightModifiedMs >= 0) {
                entry.detail = options.compareRules
                    ? QString::fromUtf8("文件内容不同（规则比对，同秒/容差内）")
                    : QString::fromUtf8("文件内容不同（同秒/容差内）");
            }
        }
    }

    if (!pair.isDirectory && entry.status == foldercompare::Equal && options.compareModifiedTimes) {
        const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
        const qint64 effectiveDelta = foldercompare::effectiveTimeDeltaMs(
            pair.leftModifiedMs, pair.rightModifiedMs, toleranceMs, options.ignoreDstHour);
        const qint64 absDelta = qAbs(effectiveDelta);
        if (absDelta > toleranceMs) {
            entry.status = classifyNewerStatus(pair.leftModifiedMs, pair.rightModifiedMs,
                                               toleranceMs, options.ignoreDstHour, true);
            entry.detail = needContent
                ? QString::fromUtf8("内容相同，修改时间不同（相差 %1 秒）")
                      .arg(absDelta / 1000.0, 0, 'f', 3)
                : QString::fromUtf8("修改时间不同（相差 %1 秒）")
                      .arg(absDelta / 1000.0, 0, 'f', 3);
        }
    }
    if (pair.alignedOverride && !pair.rightRelativePath.isEmpty()) {
        const QString rightTag = QString::fromUtf8("对齐覆盖（右：%1）")
                                     .arg(QFileInfo(pair.rightRelativePath).fileName());
        entry.detail = entry.detail.isEmpty()
            ? rightTag
            : (entry.detail + QString::fromUtf8(" · ") + rightTag);
    }
    return entry;
}

void applyAlignmentOverrides(const foldercompare::AlignmentOverrideMatcher& matcher,
                             QMap<QString, FilePair>* pairs)
{
    if (!pairs || matcher.isEmpty()) return;
    QStringList leftOnlyKeys;
    for (auto it = pairs->constBegin(); it != pairs->constEnd(); ++it) {
        const FilePair& p = it.value();
        if (p.hasLeft && !p.hasRight && !p.isDirectory) {
            leftOnlyKeys.append(it.key());
        }
    }
    for (const QString& leftKey : leftOnlyKeys) {
        auto leftIt = pairs->find(leftKey);
        if (leftIt == pairs->end() || leftIt->hasRight) continue;
        const QString mappedRight = matcher.mapLeftPath(leftIt->relativePath);
        if (mappedRight.isEmpty()) continue;
        const QString rightKey = mappedRight.toCaseFolded();
        auto rightIt = pairs->find(rightKey);
        if (rightIt == pairs->end() || rightIt->hasLeft || !rightIt->hasRight || rightIt->isDirectory) {
            continue;
        }
        FilePair& dst = leftIt.value();
        const FilePair src = rightIt.value();
        dst.hasRight = true;
        dst.rightVirtual = src.rightVirtual;
        dst.rightPath = src.rightPath;
        dst.rightSize = src.rightSize;
        dst.rightModifiedMs = src.rightModifiedMs;
        dst.hasRightCrc = src.hasRightCrc;
        dst.rightCrc32 = src.rightCrc32;
        dst.rightReadError = src.rightReadError;
        dst.rightReadErrorDetail = src.rightReadErrorDetail;
        dst.rightRelativePath = src.relativePath;
        dst.alignedOverride = true;
        pairs->erase(rightIt);
    }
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
    if (leftMs < 0 || rightMs < 0) {
        return 0;
    }
    const qint64 delta = leftMs - rightMs;
    if (ignoreDstHour) {
        const qint64 absDelta = qAbs(delta);
        const qint64 dstDiff = qAbs(absDelta - 3600000ll);
        if (dstDiff <= qMax<qint64>(0, toleranceMs)) {
            return 0;
        }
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
      ignoreDstHour(false),
      compareRules(false),
      rulesIgnoreWhitespace(true),
      rulesIgnoreCase(false),
      rulesIgnoreEol(true),
      rulesIgnoreComments(false),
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
    case Equal: return QString::fromUtf8("相同");
    case Different: return QString::fromUtf8("不同");
    case LeftOnly: return QString::fromUtf8("仅左侧");
    case RightOnly: return QString::fromUtf8("仅右侧");
    case ReadError: return QString::fromUtf8("读取错误");
    case LeftNewer: return QString::fromUtf8("左侧较新");
    case RightNewer: return QString::fromUtf8("右侧较新");
    }
    return QString();
}

bool touchFile(const QString& path, qint64 modifiedMs, QString* error)
{
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        if (error) *error = QString::fromUtf8("文件不存在：%1").arg(path);
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) {
        if (error) *error = QString::fromUtf8("无法打开文件修改时间：%1（%2）").arg(path, file.errorString());
        return false;
    }
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(modifiedMs, Qt::UTC);
    if (!file.setFileTime(dt, QFileDevice::FileModificationTime)) {
        if (error) *error = QString::fromUtf8("设置修改时间失败：%1（%2）").arg(path, file.errorString());
        return false;
    }
    file.close();
    return true;
}

bool setFileReadOnly(const QString& path, bool readOnly, QString* error)
{
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        if (error) *error = QString::fromUtf8("文件不存在：%1").arg(path);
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
        if (error) *error = QString::fromUtf8("设置只读属性失败：%1（%2）").arg(path, file.errorString());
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
        result.error = QString::fromUtf8("左侧或右侧文件夹（或 .bfcsnap 快照）不存在。");
        return result;
    }
    if (options.blockSize <= 0) {
        result.error = QString::fromUtf8("文件夹比较块大小必须大于 0。");
        return result;
    }
    if (options.modifiedTimeToleranceSeconds < 0
        || options.modifiedTimeToleranceSeconds > 315360000ll) {
        result.error = QString::fromUtf8("修改时间容差必须在 0 到 315360000 秒之间。");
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

    std::atomic<quint64> discoveredCount{0};
    std::mutex progressMutex;
    FolderProgress sharedProgress;
    QMap<QString, FilePair> pairs;

    if (!leftIsSnap && !rightIsSnap) {
        QVector<ScannedItem> leftItems;
        QVector<ScannedItem> rightItems;
        bool leftCanceled = false;
        bool rightCanceled = false;
        bool leftOk = false;
        bool rightOk = false;

        if (workers <= 1) {
            leftOk = detail::enumerateSideParallel(
                leftRoot, options, 1, &leftItems, &discoveredCount,
                &progressMutex, &sharedProgress, shouldCancel, onProgress, &leftCanceled);
            if (leftOk && !leftCanceled) {
                rightOk = detail::enumerateSideParallel(
                    rightRoot, options, 1, &rightItems, &discoveredCount,
                    &progressMutex, &sharedProgress, shouldCancel, onProgress, &rightCanceled);
            }
        } else {
            std::thread rightThread([&]() {
                rightOk = detail::enumerateSideParallel(
                    rightRoot, options, sideThreads, &rightItems, &discoveredCount,
                    &progressMutex, &sharedProgress, shouldCancel, onProgress, &rightCanceled);
            });
            leftOk = detail::enumerateSideParallel(
                leftRoot, options, sideThreads, &leftItems, &discoveredCount,
                &progressMutex, &sharedProgress, shouldCancel, onProgress, &leftCanceled);
            rightThread.join();
        }

        if (leftCanceled || rightCanceled || !leftOk || !rightOk) {
            result.canceled = true;
            return result;
        }
        detail::mergeScannedItems(leftItems, true, &pairs);
        detail::mergeScannedItems(rightItems, false, &pairs);
    } else {
        if (leftIsSnap) {
            if (!detail::addSnapshotEntries(leftRoot, true, options, &pairs, &result,
                                            shouldCancel, onProgress)) {
                return result;
            }
        } else {
            QVector<ScannedItem> leftItems;
            bool leftCanceled = false;
            if (!detail::enumerateSideParallel(
                    leftRoot, options, workers, &leftItems, &discoveredCount,
                    &progressMutex, &sharedProgress, shouldCancel, onProgress, &leftCanceled)) {
                result.canceled = true;
                return result;
            }
            detail::mergeScannedItems(leftItems, true, &pairs);
        }
        if (rightIsSnap) {
            if (!detail::addSnapshotEntries(rightRoot, false, options, &pairs, &result,
                                            shouldCancel, onProgress)) {
                return result;
            }
        } else {
            QVector<ScannedItem> rightItems;
            bool rightCanceled = false;
            if (!detail::enumerateSideParallel(
                    rightRoot, options, workers, &rightItems, &discoveredCount,
                    &progressMutex, &sharedProgress, shouldCancel, onProgress, &rightCanceled)) {
                result.canceled = true;
                return result;
            }
            detail::mergeScannedItems(rightItems, false, &pairs);
        }
    }

    if (!alignMatcher.isEmpty()) {
        applyAlignmentOverrides(alignMatcher, &pairs);
    }

    QVector<FilePair> pairList;
    pairList.reserve(pairs.size());
    quint64 totalBytes = 0;
    for (auto it = pairs.constBegin(); it != pairs.constEnd(); ++it) {
        const FilePair& pair = it.value();
        if (options.compareContent && pair.hasLeft && pair.hasRight && pair.leftSize >= 0
            && (pair.leftSize == pair.rightSize || options.compareRules)) {
            totalBytes += static_cast<quint64>(pair.leftSize);
        }
        pairList.append(pair);
    }

    result.progress.enumerating = false;
    result.progress.filesTotal = static_cast<quint64>(pairList.size());
    result.progress.filesProcessed = 0;
    result.progress.bytesTotal = totalBytes;
    result.progress.bytesCompared = 0;
    if (onProgress) {
        onProgress(result.progress);
    }

    const int pairCount = pairList.size();
    result.entries.resize(pairCount);
    if (pairCount == 0) {
        result.ok = true;
        return result;
    }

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
        if (nowMs - prev < 40) return;
        if (!lastProgressMs.compare_exchange_strong(prev, nowMs, std::memory_order_relaxed)) {
            return;
        }
        std::lock_guard<std::mutex> lock(callbackMutex);
        if (anyCanceled.load(std::memory_order_acquire)) return;
        FolderProgress p;
        p.enumerating = false;
        p.filesTotal = static_cast<quint64>(pairCount);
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
        if (pendingBatch.size() >= 64 || elapsedMs >= 50) {
            QVector<FolderEntry> flush;
            flush.swap(pendingBatch);
            pendingBatch.reserve(64);
            lastBatchTime = now;
            onBatch(flush);
        }
    };

    const int compareThreads = qBound(1, qMin(workers, pairCount), 8);
    const int claimChunk = options.compareContent ? 1 : 16;

    const auto compareWorker = [&]() {
        while (!anyCanceled.load(std::memory_order_acquire)) {
            const int start = nextIndex.fetch_add(claimChunk, std::memory_order_relaxed);
            if (start >= pairCount) return;
            const int end = qMin(start + claimChunk, pairCount);
            for (int i = start; i < end; ++i) {
                if (anyCanceled.load(std::memory_order_acquire)
                    || (shouldCancel && shouldCancel())) {
                    anyCanceled.store(true, std::memory_order_release);
                    return;
                }
                bool itemCanceled = false;
                FolderEntry entry = evaluatePair(
                    pairList.at(i), rightRoot, options, &bytesCompared,
                    shouldCancel, maybeReportProgress, &itemCanceled);
                if (itemCanceled) {
                    anyCanceled.store(true, std::memory_order_release);
                    return;
                }
                result.entries[i] = entry;
                filesProcessed.fetch_add(1, std::memory_order_relaxed);
                pushBatchEntry(entry);
                maybeReportProgress();
            }
        }
    };

    if (compareThreads <= 1) {
        compareWorker();
    } else {
        std::vector<std::thread> pool;
        pool.reserve(static_cast<size_t>(compareThreads));
        for (int t = 0; t < compareThreads; ++t) {
            pool.emplace_back(compareWorker);
        }
        for (std::thread& th : pool) {
            th.join();
        }
    }

    if (anyCanceled.load(std::memory_order_acquire)) {
        result.canceled = true;
        result.entries.clear();
        return result;
    }

    if (onBatch && !pendingBatch.isEmpty()) {
        onBatch(pendingBatch);
        pendingBatch.clear();
    }

    result.progress.filesProcessed = static_cast<quint64>(pairCount);
    result.progress.bytesCompared = bytesCompared.load(std::memory_order_relaxed);
    if (onProgress) {
        onProgress(result.progress);
    }

    result.readErrorCount = 0;
    result.firstReadError.clear();
    for (const FolderEntry& entry : result.entries) {
        if (entry.status == ReadError) {
            ++result.readErrorCount;
            if (result.firstReadError.isEmpty()) {
                result.firstReadError = QString::fromUtf8("读取文件失败：%1（%2）")
                    .arg(entry.relativePath, entry.detail);
            }
        }
    }
    result.ok = true;
    return result;
}

} // namespace foldercompare
