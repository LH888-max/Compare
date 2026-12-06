#include "foldercomparer.h"

#include <QDir>
#include <QDirIterator>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QMap>

namespace {

struct FilePair {
    FilePair()
        : hasLeft(false),
          hasRight(false),
          isDirectory(false),
          leftSize(-1),
          rightSize(-1),
          leftModifiedMs(-1),
          rightModifiedMs(-1)
    {
    }

    bool hasLeft;
    bool hasRight;
    bool isDirectory;
    QString relativePath;
    QString leftPath;
    QString rightPath;
    qint64 leftSize;
    qint64 rightSize;
    qint64 leftModifiedMs;
    qint64 rightModifiedMs;
};

bool matchesAny(const QStringList& patterns, const QString& relativePath)
{
    const QString normalizedPath = QDir::fromNativeSeparators(relativePath);
    const QString fileName = QFileInfo(normalizedPath).fileName();
    for (int i = 0; i < patterns.size(); ++i) {
        const QString pattern = QDir::fromNativeSeparators(patterns.at(i).trimmed());
        if (!pattern.isEmpty()
            && (QDir::match(pattern, normalizedPath) || QDir::match(pattern, fileName))) {
            return true;
        }
    }
    return false;
}

bool shouldInclude(const foldercompare::FolderCompareOptions& options,
                   const QString& relativePath)
{
    const bool included = options.includePatterns.isEmpty()
        || matchesAny(options.includePatterns, relativePath);
    return included && !matchesAny(options.excludePatterns, relativePath);
}

bool addFiles(const QString& rootPath,
              bool left,
              const foldercompare::FolderCompareOptions& options,
              QMap<QString, FilePair>* pairs,
              foldercompare::FolderCompareResult* result,
              foldercompare::CancelCallback shouldCancel,
              foldercompare::ProgressCallback onProgress)
{
    const QDir root(rootPath);
    QDir::Filters fileFilters = QDir::Files | QDir::NoDotAndDotDot;
    if (options.includeHidden) {
        fileFilters |= QDir::Hidden;
    }
    QDirIterator iterator(rootPath,
                          fileFilters,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        if (shouldCancel && shouldCancel()) {
            result->canceled = true;
            return false;
        }

        const QString absolutePath = iterator.next();
        const QFileInfo info = iterator.fileInfo();
        const QString relativePath = QDir::cleanPath(root.relativeFilePath(absolutePath));
        if (!shouldInclude(options, relativePath)) {
            continue;
        }
        const QString key = relativePath.toCaseFolded();
        FilePair& pair = (*pairs)[key];
        if (pair.relativePath.isEmpty()) {
            pair.relativePath = relativePath;
        }
        if (left) {
            pair.hasLeft = true;
            pair.leftPath = absolutePath;
            pair.leftSize = info.size();
            pair.leftModifiedMs = info.lastModified().toMSecsSinceEpoch();
            pair.relativePath = relativePath;
        } else {
            pair.hasRight = true;
            pair.rightPath = absolutePath;
            pair.rightSize = info.size();
            pair.rightModifiedMs = info.lastModified().toMSecsSinceEpoch();
        }

        ++result->progress.filesProcessed;
        if (onProgress) {
            onProgress(result->progress);
        }
    }
    if (options.compareEmptyDirs) {
        QDir::Filters dirFilters = QDir::Dirs | QDir::NoDotAndDotDot;
        QDir::Filters childFilters = QDir::AllEntries | QDir::NoDotAndDotDot;
        if (options.includeHidden) {
            dirFilters |= QDir::Hidden;
            childFilters |= QDir::Hidden;
        }
        QDirIterator dirIt(rootPath, dirFilters, QDirIterator::Subdirectories);
        while (dirIt.hasNext()) {
            if (shouldCancel && shouldCancel()) {
                result->canceled = true;
                return false;
            }
            const QString absoluteDir = dirIt.next();
            const QDir subDir(absoluteDir);
            if (!subDir.entryList(childFilters).isEmpty()) {
                continue;
            }
            const QString cleanRelDir = QDir::cleanPath(root.relativeFilePath(absoluteDir));
            if (!shouldInclude(options, cleanRelDir)) {
                continue;
            }
            const QString relDir = cleanRelDir + QLatin1Char('/');
            const QString key = QStringLiteral("dir:") + relDir.toCaseFolded();
            FilePair& pair = (*pairs)[key];
            pair.isDirectory = true;
            if (pair.relativePath.isEmpty()) {
                pair.relativePath = relDir;
            }
            if (left) {
                pair.hasLeft = true;
                pair.leftPath = absoluteDir;
                pair.relativePath = relDir;
            } else {
                pair.hasRight = true;
                pair.rightPath = absoluteDir;
            }
            ++result->progress.filesProcessed;
            if (onProgress) {
                onProgress(result->progress);
            }
        }
    }
    return true;
}

foldercompare::EntryStatus compareContents(const FilePair& pair,
                                           qint64 blockSize,
                                           foldercompare::FolderProgress* progress,
                                           QString* detail,
                                           foldercompare::CancelCallback shouldCancel,
                                           foldercompare::ProgressCallback onProgress,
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
        progress->bytesCompared += static_cast<quint64>(want);
        if (onProgress) {
            onProgress(*progress);
        }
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

FolderCompareOptions::FolderCompareOptions()
    : compareContent(true),
      compareModifiedTimes(false),
      modifiedTimeToleranceSeconds(0),
      blockSize(8ll * 1024ll * 1024ll),
      includeHidden(true),
      compareEmptyDirs(false)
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
    case Equal:
        return QString::fromUtf8("相同");
    case Different:
        return QString::fromUtf8("不同");
    case LeftOnly:
        return QString::fromUtf8("仅左侧");
    case RightOnly:
        return QString::fromUtf8("仅右侧");
    case ReadError:
        return QString::fromUtf8("读取错误");
    }
    return QString();
}

FolderCompareResult compareFolders(const QString& leftRoot,
                                   const QString& rightRoot,
                                   const FolderCompareOptions& options,
                                   CancelCallback shouldCancel,
                                   ProgressCallback onProgress)
{
    FolderCompareResult result;
    const QFileInfo leftInfo(leftRoot);
    const QFileInfo rightInfo(rightRoot);
    if (!leftInfo.exists() || !leftInfo.isDir()
        || !rightInfo.exists() || !rightInfo.isDir()) {
        result.error = QString::fromUtf8("左侧或右侧文件夹不存在。");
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

    QMap<QString, FilePair> pairs;
    if (!addFiles(leftRoot, true, options, &pairs, &result, shouldCancel, onProgress)
        || !addFiles(rightRoot, false, options, &pairs, &result, shouldCancel, onProgress)) {
        return result;
    }

    result.progress.enumerating = false;
    result.progress.filesTotal = static_cast<quint64>(pairs.size());
    result.progress.filesProcessed = 0;
    for (QMap<QString, FilePair>::const_iterator it = pairs.constBegin();
         it != pairs.constEnd();
         ++it) {
        const FilePair& pair = it.value();
        if (options.compareContent && pair.hasLeft && pair.hasRight
            && pair.leftSize >= 0 && pair.leftSize == pair.rightSize) {
            result.progress.bytesTotal += static_cast<quint64>(pair.leftSize);
        }
    }
    if (onProgress) {
        onProgress(result.progress);
    }

    for (QMap<QString, FilePair>::const_iterator it = pairs.constBegin();
         it != pairs.constEnd();
         ++it) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }

        const FilePair& pair = it.value();
        FolderEntry entry;
        entry.relativePath = pair.relativePath;
        entry.leftPath = pair.leftPath;
        entry.rightPath = pair.rightPath;
        entry.leftSize = pair.leftSize;
        entry.rightSize = pair.rightSize;
        entry.leftModifiedMs = pair.leftModifiedMs;
        entry.rightModifiedMs = pair.rightModifiedMs;
        entry.isDirectory = pair.isDirectory;

        if (pair.isDirectory) {
            entry.detail = QString::fromUtf8("空目录");
            if (!pair.hasRight) {
                entry.status = LeftOnly;
            } else if (!pair.hasLeft) {
                entry.status = RightOnly;
                entry.relativePath = QDir::cleanPath(QDir(rightRoot).relativeFilePath(pair.rightPath))
                    + QLatin1Char('/');
            } else {
                entry.status = Equal;
            }
        } else if (!pair.hasRight) {
            entry.status = LeftOnly;
        } else if (!pair.hasLeft) {
            entry.status = RightOnly;
            entry.relativePath = QDir(rightRoot).relativeFilePath(pair.rightPath);
        } else if (pair.leftSize < 0 || pair.rightSize < 0) {
            entry.status = ReadError;
            entry.detail = QString::fromUtf8("无法读取文件大小");
        } else if (pair.leftSize != pair.rightSize) {
            entry.status = Different;
            entry.detail = QString::fromUtf8("文件大小不同");
        } else if (!options.compareContent) {
            entry.status = Equal;
            entry.detail = QString::fromUtf8("文件大小相同");
        } else if (options.compareModifiedTimes) {
            const qint64 modifiedDifferenceMs = pair.leftModifiedMs >= pair.rightModifiedMs
                ? pair.leftModifiedMs - pair.rightModifiedMs
                : pair.rightModifiedMs - pair.leftModifiedMs;
            const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
            if (modifiedDifferenceMs > toleranceMs) {
                entry.status = Different;
                entry.detail = QString::fromUtf8("修改时间不同（相差 %1 秒）")
                                   .arg(modifiedDifferenceMs / 1000.0, 0, 'f', 3);
            } else {
                bool canceled = false;
                entry.status = compareContents(pair,
                                               options.blockSize,
                                               &result.progress,
                                               &entry.detail,
                                               shouldCancel,
                                               onProgress,
                                               &canceled);
                if (canceled) {
                    result.canceled = true;
                    return result;
                }
            }
        } else {
            bool canceled = false;
            entry.status = compareContents(pair,
                                           options.blockSize,
                                           &result.progress,
                                           &entry.detail,
                                           shouldCancel,
                                           onProgress,
                                           &canceled);
            if (canceled) {
                result.canceled = true;
                return result;
            }
        }

        if (!pair.isDirectory && entry.status == Equal && options.compareModifiedTimes) {
            const qint64 modifiedDifferenceMs = pair.leftModifiedMs >= pair.rightModifiedMs
                ? pair.leftModifiedMs - pair.rightModifiedMs
                : pair.rightModifiedMs - pair.leftModifiedMs;
            const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
            if (modifiedDifferenceMs > toleranceMs) {
                entry.status = Different;
                entry.detail = QString::fromUtf8("修改时间不同（相差 %1 秒）")
                                   .arg(modifiedDifferenceMs / 1000.0, 0, 'f', 3);
            }
        }

        if (entry.status == ReadError && result.error.isEmpty()) {
            result.error = QString::fromUtf8("读取文件失败：%1（%2）").arg(entry.relativePath, entry.detail);
        }
        result.entries.append(entry);
        ++result.progress.filesProcessed;
        if (onProgress) {
            onProgress(result.progress);
        }
    }

    result.ok = result.error.isEmpty();
    return result;
}

} // namespace foldercompare
