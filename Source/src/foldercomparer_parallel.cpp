#include "foldercomparer_internal.h"
#include "archivecomparer.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <thread>
#include <vector>

namespace foldercompare {

namespace {

QString parentDirOf(const QString& normalizedRel)
{
    const int slash = normalizedRel.lastIndexOf(QLatin1Char('/'));
    return slash > 0 ? normalizedRel.left(slash) : QString();
}

void finalizeSummaryStatus(DirectorySummary* s)
{
    if (!s) return;
    if (s->readErrorCount > 0) {
        s->status = ReadError;
        return;
    }
    const bool anyLeft = s->leftFileCount > 0 || s->hasLeftEmptyDir;
    const bool anyRight = s->rightFileCount > 0 || s->hasRightEmptyDir;
    if (anyLeft && !anyRight) {
        s->status = LeftOnly;
        return;
    }
    if (anyRight && !anyLeft) {
        s->status = RightOnly;
        return;
    }
    if (s->diffCount == 0 && s->leftOnlyCount == 0 && s->rightOnlyCount == 0
        && s->leftNewerCount == 0 && s->rightNewerCount == 0) {
        s->status = Equal;
        return;
    }
    if ((s->leftNewerCount > 0 || s->leftOnlyCount > 0)
        && s->rightNewerCount == 0 && s->rightOnlyCount == 0 && s->diffCount == 0) {
        s->status = LeftNewer;
        return;
    }
    if ((s->rightNewerCount > 0 || s->rightOnlyCount > 0)
        && s->leftNewerCount == 0 && s->leftOnlyCount == 0 && s->diffCount == 0) {
        s->status = RightNewer;
        return;
    }
    s->status = Different;
}

void accumulateEntry(const FolderEntry& entry, QHash<QString, DirectorySummary>* out)
{
    QString norm = QDir::fromNativeSeparators(entry.relativePath);
    while (norm.startsWith(QLatin1Char('/'))) norm.remove(0, 1);
    while (norm.endsWith(QLatin1Char('/'))) norm.chop(1);
    if (norm.isEmpty()) return;

    QString dir = parentDirOf(norm);
    while (!dir.isEmpty()) {
        DirectorySummary& s = (*out)[dir];
        if (entry.isDirectory) {
            if (!entry.leftPath.isEmpty()) s.hasLeftEmptyDir = true;
            if (!entry.rightPath.isEmpty()) s.hasRightEmptyDir = true;
        } else {
            if (!entry.leftPath.isEmpty()) {
                ++s.leftFileCount;
                if (entry.leftSize >= 0) s.leftTotalBytes += entry.leftSize;
                if (entry.leftModifiedMs > s.leftNewestMs) s.leftNewestMs = entry.leftModifiedMs;
            }
            if (!entry.rightPath.isEmpty()) {
                ++s.rightFileCount;
                if (entry.rightSize >= 0) s.rightTotalBytes += entry.rightSize;
                if (entry.rightModifiedMs > s.rightNewestMs) s.rightNewestMs = entry.rightModifiedMs;
            }
        }
        switch (entry.status) {
        case Equal: ++s.equalCount; break;
        case Different: ++s.diffCount; break;
        case LeftOnly: ++s.leftOnlyCount; break;
        case RightOnly: ++s.rightOnlyCount; break;
        case LeftNewer: ++s.leftNewerCount; break;
        case RightNewer: ++s.rightNewerCount; break;
        case ReadError: ++s.readErrorCount; break;
        }
        dir = parentDirOf(dir);
    }
}

} // namespace

namespace {

QRegularExpression globPatternToRegex(const QString& pattern)
{
    QString rx;
    rx.reserve(pattern.size() * 2 + 8);
    rx.append(QLatin1Char('^'));
    for (int i = 0; i < pattern.size(); ++i) {
        const QChar ch = pattern.at(i);
        if (ch == QLatin1Char('*')) {
            if (i + 1 < pattern.size() && pattern.at(i + 1) == QLatin1Char('*')) {
                if (i + 2 < pattern.size() && pattern.at(i + 2) == QLatin1Char('/')) {
                    rx.append(QStringLiteral("(?:.*/)?"));
                    i += 2;
                } else {
                    rx.append(QStringLiteral(".*"));
                    ++i;
                }
            } else {
                rx.append(QStringLiteral("[^/]*"));
            }
        } else if (ch == QLatin1Char('?')) {
            rx.append(QStringLiteral("[^/]"));
        } else {
            rx.append(QRegularExpression::escape(QString(ch)));
        }
    }
    rx.append(QLatin1Char('$'));
    return QRegularExpression(rx, QRegularExpression::CaseInsensitiveOption);
}

bool matchSingleGitignoreRule(QString rule,
                              const QString& normalizedPath,
                              bool pathIsDir,
                              const QString& fileName,
                              const QStringList& segments)
{
    const bool anchored = rule.startsWith(QLatin1Char('/'));
    if (anchored) {
        rule.remove(0, 1);
    }
    const bool dirOnly = rule.endsWith(QLatin1Char('/'));
    while (rule.endsWith(QLatin1Char('/')) && rule.size() > 1) {
        rule.chop(1);
    }
    if (rule.isEmpty()) return false;

    const bool hasSlash = rule.contains(QLatin1Char('/'));
    const QString cleanPath = pathIsDir && normalizedPath.endsWith(QLatin1Char('/'))
        ? normalizedPath.left(normalizedPath.size() - 1)
        : normalizedPath;

    if (dirOnly) {
        if (anchored || hasSlash) {
            const QRegularExpression re = globPatternToRegex(rule);
            if (pathIsDir && re.match(cleanPath).hasMatch()) {
                return true;
            }
            // Match any ancestor directory prefix for files inside the directory
            QString prefix;
            const int dirSegCount = pathIsDir ? segments.size() : qMax(0, segments.size() - 1);
            for (int s = 0; s < dirSegCount; ++s) {
                if (!prefix.isEmpty()) prefix.append(QLatin1Char('/'));
                prefix.append(segments.at(s));
                if (re.match(prefix).hasMatch()) {
                    return true;
                }
            }
            return false;
        }
        const QRegularExpression segRe = globPatternToRegex(rule);
        const int dirSegCount = pathIsDir ? segments.size() : qMax(0, segments.size() - 1);
        for (int s = 0; s < dirSegCount; ++s) {
            if (segRe.match(segments.at(s)).hasMatch()) {
                return true;
            }
        }
        return false;
    }

    if (anchored || hasSlash) {
        const QRegularExpression re = globPatternToRegex(rule);
        if (re.match(cleanPath).hasMatch()) {
            return true;
        }
        if (!pathIsDir) {
            // Also check ancestor directory prefixes (e.g., "a/b" excludes "a/b/c.txt")
            QString prefix;
            for (int s = 0; s + 1 < segments.size(); ++s) {
                if (!prefix.isEmpty()) prefix.append(QLatin1Char('/'));
                prefix.append(segments.at(s));
                if (re.match(prefix).hasMatch()) {
                    return true;
                }
            }
        }
        return false;
    }

    // Bare pattern without slash: matches basename or any path segment (standard .gitignore + BC5)
    const QRegularExpression segRe = globPatternToRegex(rule);
    if (segRe.match(fileName).hasMatch() || segRe.match(cleanPath).hasMatch()) {
        return true;
    }
    for (const QString& seg : segments) {
        if (segRe.match(seg).hasMatch()) {
            return true;
        }
    }
    return false;
}

bool hasNegationPattern(const QStringList& patterns)
{
    for (const QString& raw : patterns) {
        const QString trimmed = raw.trimmed();
        if (trimmed.startsWith(QLatin1Char('!')) && trimmed.size() > 1) {
            return true;
        }
    }
    return false;
}

} // namespace

bool matchesPatterns(const QStringList& patterns, const QString& relativePath)
{
    const QString normalizedPath = QDir::fromNativeSeparators(relativePath);
    const bool pathIsDir = normalizedPath.endsWith(QLatin1Char('/'));
    const QString cleanPath = pathIsDir ? normalizedPath.left(normalizedPath.size() - 1) : normalizedPath;
    const QString fileName = QFileInfo(cleanPath).fileName();
    const QStringList segments = cleanPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    bool matched = false;
    for (int i = 0; i < patterns.size(); ++i) {
        QString pattern = QDir::fromNativeSeparators(patterns.at(i).trimmed());
        if (pattern.isEmpty() || pattern.startsWith(QLatin1Char('#'))) {
            continue;
        }
        bool negated = false;
        if (pattern.startsWith(QLatin1Char('!'))) {
            negated = true;
            pattern.remove(0, 1);
            if (pattern.isEmpty()) continue;
        } else if (pattern.startsWith(QStringLiteral("\\#")) || pattern.startsWith(QStringLiteral("\\!"))) {
            pattern.remove(0, 1);
        }
        if (matchSingleGitignoreRule(pattern, normalizedPath, pathIsDir, fileName, segments)) {
            matched = !negated;
        }
    }
    return matched;
}

bool isInternalBackupPath(const QString& relativePath)
{
    if (relativePath.isEmpty()) return false;
    const QString norm = QDir::fromNativeSeparators(relativePath);
    const QStringList parts = norm.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        if (part.compare(QStringLiteral(".compare_backup"), Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

bool shouldExcludeDirectory(const FolderCompareOptions& options, const QString& relativeDir)
{
    if (relativeDir.isEmpty()) {
        return false;
    }
    if (isInternalBackupPath(relativeDir)) {
        return true;
    }
    if (options.excludePatterns.isEmpty()) {
        return false;
    }
    if (hasNegationPattern(options.excludePatterns)) {
        // When negation rules exist (e.g. "build/" + "!build/keep.txt"), do not prune
        // directories early so re-included descendants can still be discovered.
        return false;
    }
    return matchesPatterns(options.excludePatterns, relativeDir)
        || matchesPatterns(options.excludePatterns, relativeDir + QLatin1Char('/'));
}

bool shouldIncludePath(const FolderCompareOptions& options, const QString& relativePath)
{
    if (isInternalBackupPath(relativePath)) {
        return false;
    }
    const bool included = options.includePatterns.isEmpty()
        || matchesPatterns(options.includePatterns, relativePath);
    return included && !matchesPatterns(options.excludePatterns, relativePath);
}

QHash<QString, DirectorySummary> summarizeDirectories(const QVector<FolderEntry>& entries)
{
    QHash<QString, DirectorySummary> out;
    for (const FolderEntry& entry : entries) {
        accumulateEntry(entry, &out);
    }
    for (auto it = out.begin(); it != out.end(); ++it) {
        finalizeSummaryStatus(&it.value());
    }
    return out;
}

QHash<QString, DirectorySummary> summarizeDirectoriesSubset(const QVector<FolderEntry>& entries,
                                                            const QVector<int>& indices)
{
    QHash<QString, DirectorySummary> out;
    for (int idx : indices) {
        if (idx >= 0 && idx < entries.size()) {
            accumulateEntry(entries.at(idx), &out);
        }
    }
    for (auto it = out.begin(); it != out.end(); ++it) {
        finalizeSummaryStatus(&it.value());
    }
    return out;
}

namespace detail {

bool isSafeRelativePath(const QString& rel)
{
    if (rel.isEmpty()) {
        return false;
    }
    const QString norm = QDir::fromNativeSeparators(rel);
    if (norm.startsWith(QLatin1Char('/')) || QFileInfo(norm).isAbsolute()) {
        return false;
    }
    const QStringList parts = norm.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& p : parts) {
        if (p == QLatin1String("..")) {
            return false;
        }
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
                           QVector<ScannedItem>* outItems,
                           std::atomic<quint64>* discoveredCount,
                           std::mutex* progressMutex,
                           FolderProgress* sharedProgress,
                           CancelCallback shouldCancel,
                           ProgressCallback onProgress,
                           bool* canceledOut)
{
    if (outItems) outItems->clear();
    if (canceledOut) *canceledOut = false;

    const int threads = qBound(1, workerCount, 4);
    const QDir rootDir(rootPath);
    QDir::Filters entryFilters = QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::System;
    if (options.includeHidden) {
        entryFilters |= QDir::Hidden;
    }

    std::mutex queueMutex;
    std::condition_variable queueCv;
    QVector<QString> pendingDirs;
    pendingDirs.append(rootPath);
    int activeWorkers = 0;
    std::atomic<bool> canceled{false};
    std::atomic<qint64> lastReportMs{0};
    const auto startTime = std::chrono::steady_clock::now();

    const auto reportProgressThrottled = [&](quint64) {
        if (!onProgress || !progressMutex || !sharedProgress) return;
        const qint64 nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - startTime).count();
        qint64 prev = lastReportMs.load(std::memory_order_relaxed);
        if (nowMs - prev < 40) return;
        if (!lastReportMs.compare_exchange_strong(prev, nowMs, std::memory_order_relaxed)) {
            return;
        }
        std::lock_guard<std::mutex> lock(*progressMutex);
        sharedProgress->enumerating = true;
        const quint64 latest = discoveredCount->load(std::memory_order_relaxed);
        if (latest > sharedProgress->filesProcessed) {
            sharedProgress->filesProcessed = latest;
        }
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

    std::vector<QVector<ScannedItem>> perThreadItems(static_cast<size_t>(threads));

    const auto workerFn = [&](int tid) {
        QVector<ScannedItem>& localItems = perThreadItems[static_cast<size_t>(tid)];
        QVector<QString> localSubdirs;
        while (true) {
            QString currentDirPath;
            {
                std::unique_lock<std::mutex> lock(queueMutex);
                queueCv.wait(lock, [&]() {
                    return canceled.load(std::memory_order_acquire)
                        || !pendingDirs.isEmpty()
                        || activeWorkers == 0;
                });
                if (canceled.load(std::memory_order_acquire)) return;
                if (pendingDirs.isEmpty()) return;
                currentDirPath = pendingDirs.takeLast();
                ++activeWorkers;
            }

            if (checkCanceled()) {
                std::lock_guard<std::mutex> lock(queueMutex);
                --activeWorkers;
                queueCv.notify_all();
                return;
            }

            const QDir currentDir(currentDirPath);
            const QFileInfoList children = currentDir.entryInfoList(
                entryFilters, QDir::DirsFirst | QDir::Name);
            localSubdirs.clear();

            if (children.isEmpty()) {
                if (options.compareEmptyDirs && currentDirPath != rootPath) {
                    const QString cleanRelDir = QDir::cleanPath(rootDir.relativeFilePath(currentDirPath));
                    if (shouldIncludePath(options, cleanRelDir)) {
                        const QString relDir = cleanRelDir + QLatin1Char('/');
                        ScannedItem item;
                        item.key = QStringLiteral("dir:") + relDir.toCaseFolded();
                        item.relativePath = relDir;
                        item.path = currentDirPath;
                        item.isDirectory = true;
                        localItems.append(std::move(item));
                        const quint64 count = discoveredCount->fetch_add(1, std::memory_order_relaxed) + 1;
                        reportProgressThrottled(count);
                    }
                }
            } else {
                for (const QFileInfo& info : children) {
                    if (checkCanceled()) break;
                    const QString absolutePath = info.absoluteFilePath();
                    const QString relativePath = QDir::cleanPath(rootDir.relativeFilePath(absolutePath));
                    const bool isBrokenLink = (info.isSymbolicLink() || info.isJunction()) && !info.exists();
                    if (!options.includeHidden && !isBrokenLink && info.isHidden()) {
                        continue;
                    }
                    if (isBrokenLink) {
                        if (!shouldIncludePath(options, relativePath)) {
                            continue;
                        }
                        ScannedItem item;
                        item.key = relativePath.toCaseFolded();
                        item.relativePath = relativePath;
                        item.path = absolutePath;
                        item.readError = true;
                        item.readErrorDetail = QString::fromUtf8("悬空符号链接，目标不存在");
                        localItems.append(std::move(item));
                        const quint64 count = discoveredCount->fetch_add(1, std::memory_order_relaxed) + 1;
                        reportProgressThrottled(count);
                        continue;
                    }
                    if (info.isDir()) {
                        if (info.isSymLink() || info.isSymbolicLink() || info.isJunction()) {
                            continue;
                        }
                        if (shouldExcludeDirectory(options, relativePath)) {
                            continue;
                        }
                        if (!info.isReadable()) {
                            ScannedItem item;
                            item.key = QStringLiteral("dir:") + relativePath.toCaseFolded();
                            item.relativePath = relativePath + QLatin1Char('/');
                            item.path = absolutePath;
                            item.isDirectory = true;
                            item.readError = true;
                            item.readErrorDetail = QString::fromUtf8("目录不可读或无访问权限");
                            localItems.append(std::move(item));
                            continue;
                        }
                        localSubdirs.append(absolutePath);
                        continue;
                    }
                    if (options.expandArchives && archivecompare::isSupportedArchivePath(absolutePath)) {
                        if (matchesPatterns(options.excludePatterns, relativePath)) {
                            continue;
                        }
                        QVector<archivecompare::ArchiveEntry> archEntries;
                        QString archError;
                        bool archCanceled = false;
                        if (archivecompare::listArchiveEntries(absolutePath, &archEntries, &archError,
                                                               shouldCancel, &archCanceled)) {
                            const qint64 fallbackMs = info.lastModified().toMSecsSinceEpoch();
                            for (const archivecompare::ArchiveEntry& ae : archEntries) {
                                if (ae.directory) continue;
                                const QString cleanInner = QDir::cleanPath(QDir::fromNativeSeparators(ae.path));
                                if (!isSafeRelativePath(cleanInner)) continue;
                                const QString virtualRel = relativePath + QLatin1Char('/') + cleanInner;
                                if (!shouldIncludePath(options, virtualRel)) continue;
                                const qint64 entryMs = ae.modifiedMs >= 0
                                    ? ae.modifiedMs
                                    : (ae.dosTimestamp != 0
                                           ? archivecompare::dosTimestampToMs(ae.dosTimestamp)
                                           : fallbackMs);
                                ScannedItem item;
                                item.key = virtualRel.toCaseFolded();
                                item.relativePath = virtualRel;
                                item.path = absolutePath + QLatin1Char('!') + cleanInner;
                                item.size = static_cast<qint64>(ae.uncompressedSize);
                                item.modifiedMs = entryMs >= 0 ? entryMs : fallbackMs;
                                item.hasCrc = (ae.crc32 != 0 || ae.uncompressedSize == 0);
                                item.crc32 = ae.crc32;
                                item.isVirtual = true;
                                localItems.append(std::move(item));
                                const quint64 count = discoveredCount->fetch_add(1, std::memory_order_relaxed) + 1;
                                reportProgressThrottled(count);
                            }
                            continue;
                        }
                        if (archCanceled) {
                            canceled.store(true, std::memory_order_release);
                            break;
                        }
                    }
                    if (!shouldIncludePath(options, relativePath)) {
                        continue;
                    }
                    ScannedItem item;
                    item.key = relativePath.toCaseFolded();
                    item.relativePath = relativePath;
                    item.path = absolutePath;
                    item.size = info.size();
                    item.modifiedMs = info.lastModified().toMSecsSinceEpoch();
                    localItems.append(std::move(item));
                    const quint64 count = discoveredCount->fetch_add(1, std::memory_order_relaxed) + 1;
                    reportProgressThrottled(count);
                }
            }

            {
                std::lock_guard<std::mutex> lock(queueMutex);
                if (!canceled.load(std::memory_order_acquire)) {
                    for (const QString& sd : localSubdirs) {
                        pendingDirs.append(sd);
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
        std::vector<std::thread> pool;
        pool.reserve(static_cast<size_t>(threads));
        for (int t = 0; t < threads; ++t) {
            pool.emplace_back(workerFn, t);
        }
        for (std::thread& th : pool) {
            th.join();
        }
    }

    if (canceled.load(std::memory_order_acquire)) {
        if (canceledOut) *canceledOut = true;
        return false;
    }

    if (outItems) {
        int totalSize = 0;
        for (const QVector<ScannedItem>& vec : perThreadItems) {
            totalSize += vec.size();
        }
        outItems->reserve(totalSize);
        for (QVector<ScannedItem>& vec : perThreadItems) {
            for (ScannedItem& item : vec) {
                outItems->append(std::move(item));
            }
        }
    }
    return true;
}

void mergeScannedItems(const QVector<ScannedItem>& items,
                       bool left,
                       QMap<QString, FilePair>* pairs)
{
    if (!pairs) return;
    for (const ScannedItem& item : items) {
        FilePair& pair = (*pairs)[item.key];
        if (item.isDirectory) {
            pair.isDirectory = true;
        }
        if (pair.relativePath.isEmpty()) {
            pair.relativePath = item.relativePath;
        }
        if (left) {
            pair.hasLeft = true;
            pair.leftVirtual = item.isVirtual;
            pair.leftPath = item.path;
            pair.leftSize = item.size;
            pair.leftModifiedMs = item.modifiedMs;
            pair.hasLeftCrc = item.hasCrc;
            pair.leftCrc32 = item.crc32;
            pair.leftReadError = item.readError;
            pair.leftReadErrorDetail = item.readErrorDetail;
            pair.relativePath = item.relativePath;
        } else {
            pair.hasRight = true;
            pair.rightVirtual = item.isVirtual;
            pair.rightPath = item.path;
            pair.rightSize = item.size;
            pair.rightModifiedMs = item.modifiedMs;
            pair.hasRightCrc = item.hasCrc;
            pair.rightCrc32 = item.crc32;
            pair.rightReadError = item.readError;
            pair.rightReadErrorDetail = item.readErrorDetail;
        }
    }
}

} // namespace detail
} // namespace foldercompare
