#include "foldercomparer.h"
#include "archivecomparer.h"
#include "atomicdocumentwriter.h"
#include "textcomparer.h"

#include <QDir>
#include <QDirIterator>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QtZlib/zlib.h>

namespace {

inline uLong calcFileCrc32(uLong crc, const Bytef* buf, uInt len)
{
    return crc32(crc, buf, len);
}
#ifdef crc32
#undef crc32
#endif

constexpr qint64 kMaxSnapshotBytes = 64ll * 1024ll * 1024ll;
constexpr int kMaxSnapshotEntries = 500000;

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

struct FilePair {
    FilePair()
        : hasLeft(false),
          hasRight(false),
          isDirectory(false),
          leftVirtual(false),
          rightVirtual(false),
          hasLeftCrc(false),
          hasRightCrc(false),
          leftSize(-1),
          rightSize(-1),
          leftModifiedMs(-1),
          rightModifiedMs(-1),
          leftCrc32(0),
          rightCrc32(0)
    {
    }

    bool hasLeft;
    bool hasRight;
    bool isDirectory;
    bool leftVirtual;
    bool rightVirtual;
    bool hasLeftCrc;
    bool hasRightCrc;
    QString relativePath;
    QString leftPath;
    QString rightPath;
    qint64 leftSize;
    qint64 rightSize;
    qint64 leftModifiedMs;
    qint64 rightModifiedMs;
    quint32 leftCrc32;
    quint32 rightCrc32;
};

bool matchesAny(const QStringList& patterns, const QString& relativePath)
{
    const QString normalizedPath = QDir::fromNativeSeparators(relativePath);
    const QString fileName = QFileInfo(normalizedPath).fileName();
    const QStringList segments = normalizedPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (int i = 0; i < patterns.size(); ++i) {
        QString pattern = QDir::fromNativeSeparators(patterns.at(i).trimmed());
        if (pattern.isEmpty()) {
            continue;
        }
        const bool dirHint = pattern.endsWith(QLatin1Char('/'));
        while (pattern.endsWith(QLatin1Char('/')) && pattern.size() > 1) {
            pattern.chop(1);
        }
        if (QDir::match(pattern, normalizedPath) || QDir::match(pattern, fileName)) {
            return true;
        }
        if (!pattern.contains(QLatin1Char('/'))) {
            // Match directory segment names (e.g., "node_modules", ".git", "build", "dist")
            // across any ancestor directory in relativePath.
            for (const QString& seg : segments) {
                if (QDir::match(pattern, seg)) {
                    return true;
                }
            }
        } else if (dirHint) {
            if (normalizedPath.compare(pattern, Qt::CaseInsensitive) == 0
                || normalizedPath.startsWith(pattern + QLatin1Char('/'), Qt::CaseInsensitive)) {
                return true;
            }
        }
    }
    return false;
}

bool shouldExcludeDirectory(const foldercompare::FolderCompareOptions& options,
                            const QString& relativeDir)
{
    if (options.excludePatterns.isEmpty() || relativeDir.isEmpty()) {
        return false;
    }
    return matchesAny(options.excludePatterns, relativeDir)
        || matchesAny(options.excludePatterns, relativeDir + QLatin1Char('/'));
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
    QDir::Filters entryFilters = QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot;
    if (options.includeHidden) {
        entryFilters |= QDir::Hidden;
    }
    QVector<QString> pendingDirs;
    pendingDirs.append(rootPath);
    while (!pendingDirs.isEmpty()) {
        if (shouldCancel && shouldCancel()) {
            result->canceled = true;
            return false;
        }
        const QString currentDirPath = pendingDirs.takeLast();
        const QDir currentDir(currentDirPath);
        const QFileInfoList children = currentDir.entryInfoList(
            entryFilters, QDir::DirsFirst | QDir::Name);
        if (children.isEmpty()) {
            if (options.compareEmptyDirs && currentDirPath != rootPath) {
                const QString cleanRelDir = QDir::cleanPath(root.relativeFilePath(currentDirPath));
                if (shouldInclude(options, cleanRelDir)) {
                    const QString relDir = cleanRelDir + QLatin1Char('/');
                    const QString key = QStringLiteral("dir:") + relDir.toCaseFolded();
                    FilePair& pair = (*pairs)[key];
                    pair.isDirectory = true;
                    if (pair.relativePath.isEmpty()) {
                        pair.relativePath = relDir;
                    }
                    if (left) {
                        pair.hasLeft = true;
                        pair.leftPath = currentDirPath;
                        pair.relativePath = relDir;
                    } else {
                        pair.hasRight = true;
                        pair.rightPath = currentDirPath;
                    }
                    ++result->progress.filesProcessed;
                    if (onProgress) {
                        onProgress(result->progress);
                    }
                }
            }
            continue;
        }

        for (const QFileInfo& info : children) {
            if (shouldCancel && shouldCancel()) {
                result->canceled = true;
                return false;
            }
            const QString absolutePath = info.absoluteFilePath();
            const QString relativePath = QDir::cleanPath(root.relativeFilePath(absolutePath));
            if (info.isDir()) {
                if (info.isSymLink() || info.isSymbolicLink() || info.isJunction()) {
                    continue;
                }
                if (shouldExcludeDirectory(options, relativePath)) {
                    // Prune entire excluded subtree (e.g. node_modules, .git) without descending.
                    continue;
                }
                pendingDirs.append(absolutePath);
                continue;
            }
            if (options.expandArchives && archivecompare::isSupportedArchivePath(absolutePath)) {
                QVector<archivecompare::ArchiveEntry> archEntries;
                QString archError;
                bool archCanceled = false;
                if (archivecompare::listArchiveEntries(absolutePath, &archEntries, &archError,
                                                       shouldCancel, &archCanceled)) {
                    const qint64 fallbackMs = info.lastModified().toMSecsSinceEpoch();
                    for (const archivecompare::ArchiveEntry& ae : archEntries) {
                        if (ae.directory) {
                            continue;
                        }
                        const QString cleanInner = QDir::cleanPath(QDir::fromNativeSeparators(ae.path));
                        if (!isSafeRelativePath(cleanInner)) {
                            continue;
                        }
                        const QString virtualRel = relativePath + QLatin1Char('/') + cleanInner;
                        if (!shouldInclude(options, virtualRel)) {
                            continue;
                        }
                        const QString key = virtualRel.toCaseFolded();
                        FilePair& pair = (*pairs)[key];
                        if (pair.relativePath.isEmpty()) {
                            pair.relativePath = virtualRel;
                        }
                        const qint64 entryMs = ae.dosTimestamp != 0
                            ? archivecompare::dosTimestampToMs(ae.dosTimestamp)
                            : fallbackMs;
                        const QString virtualPath = absolutePath + QLatin1Char('!') + cleanInner;
                        if (left) {
                            pair.hasLeft = true;
                            pair.leftVirtual = true;
                            pair.leftPath = virtualPath;
                            pair.leftSize = static_cast<qint64>(ae.uncompressedSize);
                            pair.leftModifiedMs = entryMs >= 0 ? entryMs : fallbackMs;
                            pair.hasLeftCrc = (ae.crc32 != 0 || ae.uncompressedSize == 0);
                            pair.leftCrc32 = ae.crc32;
                            pair.relativePath = virtualRel;
                        } else {
                            pair.hasRight = true;
                            pair.rightVirtual = true;
                            pair.rightPath = virtualPath;
                            pair.rightSize = static_cast<qint64>(ae.uncompressedSize);
                            pair.rightModifiedMs = entryMs >= 0 ? entryMs : fallbackMs;
                            pair.hasRightCrc = (ae.crc32 != 0 || ae.uncompressedSize == 0);
                            pair.rightCrc32 = ae.crc32;
                        }
                        ++result->progress.filesProcessed;
                        if (onProgress) {
                            onProgress(result->progress);
                        }
                    }
                    continue;
                }
                if (archCanceled) {
                    result->canceled = true;
                    return false;
                }
            }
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
    }
    return true;
}

bool addSnapshotEntries(const QString& snapshotPath,
                        bool left,
                        const foldercompare::FolderCompareOptions& options,
                        QMap<QString, FilePair>* pairs,
                        foldercompare::FolderCompareResult* result,
                        foldercompare::CancelCallback shouldCancel,
                        foldercompare::ProgressCallback onProgress)
{
    QVector<foldercompare::SnapshotEntry> entries;
    QString err;
    if (!foldercompare::loadFolderSnapshot(snapshotPath, &entries, &err)) {
        result->error = err;
        return false;
    }
    for (const foldercompare::SnapshotEntry& se : entries) {
        if (shouldCancel && shouldCancel()) {
            result->canceled = true;
            return false;
        }
        if (se.isDirectory) {
            if (!options.compareEmptyDirs) {
                continue;
            }
            const QString cleanRel = QDir::cleanPath(QDir::fromNativeSeparators(se.relativePath));
            if (!shouldInclude(options, cleanRel)) {
                continue;
            }
            const QString relDir = cleanRel.endsWith(QLatin1Char('/')) ? cleanRel : (cleanRel + QLatin1Char('/'));
            const QString key = QStringLiteral("dir:") + relDir.toCaseFolded();
            FilePair& pair = (*pairs)[key];
            pair.isDirectory = true;
            if (pair.relativePath.isEmpty()) {
                pair.relativePath = relDir;
            }
            if (left) {
                pair.hasLeft = true;
                pair.leftVirtual = true;
                pair.leftPath = snapshotPath + QLatin1Char('#') + relDir;
                pair.relativePath = relDir;
            } else {
                pair.hasRight = true;
                pair.rightVirtual = true;
                pair.rightPath = snapshotPath + QLatin1Char('#') + relDir;
            }
            continue;
        }
        const QString cleanRel = QDir::cleanPath(QDir::fromNativeSeparators(se.relativePath));
        if (!shouldInclude(options, cleanRel)) {
            continue;
        }
        const QString key = cleanRel.toCaseFolded();
        FilePair& pair = (*pairs)[key];
        if (pair.relativePath.isEmpty()) {
            pair.relativePath = cleanRel;
        }
        if (left) {
            pair.hasLeft = true;
            pair.leftVirtual = true;
            pair.hasLeftCrc = true;
            pair.leftCrc32 = se.crc32;
            pair.leftPath = snapshotPath + QLatin1Char('#') + cleanRel;
            pair.leftSize = se.size;
            pair.leftModifiedMs = se.modifiedMs;
            pair.relativePath = cleanRel;
        } else {
            pair.hasRight = true;
            pair.rightVirtual = true;
            pair.hasRightCrc = true;
            pair.rightCrc32 = se.crc32;
            pair.rightPath = snapshotPath + QLatin1Char('#') + cleanRel;
            pair.rightSize = se.size;
            pair.rightModifiedMs = se.modifiedMs;
        }
        ++result->progress.filesProcessed;
        if (onProgress) {
            onProgress(result->progress);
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
                                                  foldercompare::FolderProgress* progress,
                                                  QString* detail,
                                                  foldercompare::CancelCallback shouldCancel,
                                                  foldercompare::ProgressCallback onProgress,
                                                  bool* canceled)
{
    if (looksBinaryFile(pair.leftPath) || looksBinaryFile(pair.rightPath)) {
        if (pair.leftSize != pair.rightSize) {
            *detail = QString::fromUtf8("文件大小不同");
            return foldercompare::Different;
        }
        return compareContents(pair, options.blockSize, progress, detail,
                               shouldCancel, onProgress, canceled);
    }
    textcompare::TextCompareOptions textOpts;
    textOpts.ignoreWhitespace = options.rulesIgnoreWhitespace;
    textOpts.ignoreCase = options.rulesIgnoreCase;
    textOpts.compareEol = !options.rulesIgnoreEol;
    textOpts.ignoreComments = options.rulesIgnoreComments;
    if (options.rulesStructuredNormalize) textOpts.structuredFormat = textcompare::StructuredFormat::Auto;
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
        progress->bytesCompared += static_cast<quint64>(pair.leftSize);
        if (onProgress) {
            onProgress(*progress);
        }
    }
    if (!res.equal) {
        *detail = QString::fromUtf8("文件内容不同（规则比对）");
        return foldercompare::Different;
    }
    *detail = QString::fromUtf8("按文本规则相同");
    return foldercompare::Equal;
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
        if (dstDiff <= qMax(toleranceMs, 2000ll)) {
            return 0;
        }
    }
    return delta;
}

foldercompare::EntryStatus classifyNewerStatus(qint64 leftMs,
                                               qint64 rightMs,
                                               qint64 toleranceMs,
                                               bool ignoreDstHour,
                                               bool timestampOnly)
{
    const qint64 delta = effectiveTimeDeltaMs(leftMs, rightMs, toleranceMs, ignoreDstHour);
    const qint64 threshold = timestampOnly ? toleranceMs : qMax(toleranceMs, 2000ll);
    if (delta > threshold) {
        return foldercompare::LeftNewer;
    }
    if (delta < -threshold) {
        return foldercompare::RightNewer;
    }
    return foldercompare::Different;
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
      compareEmptyDirs(false),
      ignoreDstHour(false),
      compareRules(false),
      rulesIgnoreWhitespace(true),
      rulesIgnoreCase(false),
      rulesIgnoreEol(true),
      rulesIgnoreComments(false),
      expandArchives(false)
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
    case LeftNewer:
        return QString::fromUtf8("左侧较新");
    case RightNewer:
        return QString::fromUtf8("右侧较新");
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

bool isSnapshotPath(const QString& path)
{
    if (!path.toLower().endsWith(QLatin1String(".bfcsnap"))) {
        return false;
    }
    const QFileInfo info(path);
    return info.exists() && info.isFile();
}

bool computeFileCrc32(const QString& filePath,
                      quint32* crcOut,
                      QString* error,
                      CancelCallback shouldCancel)
{
    if (!crcOut) {
        if (error) *error = QString::fromUtf8("CRC32 输出指针为空。");
        return false;
    }
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QString::fromUtf8("无法读取文件以计算校验和：%1").arg(filePath);
        return false;
    }
    uLong crc = calcFileCrc32(0L, Z_NULL, 0);
    QByteArray buffer(64 * 1024, Qt::Uninitialized);
    while (!file.atEnd()) {
        if (shouldCancel && shouldCancel()) {
            if (error) *error = QString::fromUtf8("已取消计算校验和。");
            return false;
        }
        const qint64 readLen = file.read(buffer.data(), buffer.size());
        if (readLen < 0) {
            if (error) *error = QString::fromUtf8("读取文件失败：%1").arg(filePath);
            return false;
        }
        if (readLen == 0) {
            break;
        }
        crc = calcFileCrc32(crc,
                            reinterpret_cast<const Bytef*>(buffer.constData()),
                            static_cast<uInt>(readLen));
    }
    *crcOut = static_cast<quint32>(crc);
    return true;
}

bool saveFolderSnapshot(const QString& rootDir,
                        const QString& snapshotPath,
                        const FolderCompareOptions& options,
                        QString* error,
                        CancelCallback shouldCancel)
{
    const QFileInfo rootInfo(rootDir);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        if (error) *error = QString::fromUtf8("目录不存在，无法生成快照：%1").arg(rootDir);
        return false;
    }
    if (snapshotPath.isEmpty()) {
        if (error) *error = QString::fromUtf8("快照保存路径为空。");
        return false;
    }
    const QDir root(rootDir);
    QDir::Filters fileFilters = QDir::Files | QDir::NoDotAndDotDot;
    if (options.includeHidden) {
        fileFilters |= QDir::Hidden;
    }
    QJsonArray arr;
    QDirIterator it(rootDir, fileFilters, QDirIterator::Subdirectories);
    int count = 0;
    while (it.hasNext()) {
        if (shouldCancel && shouldCancel()) {
            if (error) *error = QString::fromUtf8("已取消生成目录快照。");
            return false;
        }
        if (count >= kMaxSnapshotEntries) {
            if (error) *error = QString::fromUtf8("目录条目超过快照安全上限（500000 项）。");
            return false;
        }
        const QString absPath = it.next();
        const QFileInfo info = it.fileInfo();
        const QString rel = QDir::cleanPath(root.relativeFilePath(absPath));
        if (!shouldInclude(options, rel)) {
            continue;
        }
        quint32 crc = 0;
        QString crcErr;
        if (!computeFileCrc32(absPath, &crc, &crcErr, shouldCancel)) {
            if (error) *error = crcErr;
            return false;
        }
        QJsonObject obj;
        obj.insert(QStringLiteral("relativePath"), rel);
        obj.insert(QStringLiteral("size"), QString::number(info.size()));
        obj.insert(QStringLiteral("modifiedMs"), QString::number(info.lastModified().toMSecsSinceEpoch()));
        obj.insert(QStringLiteral("crc32"), QString::number(crc));
        obj.insert(QStringLiteral("isDirectory"), false);
        arr.append(obj);
        ++count;
    }
    if (options.compareEmptyDirs) {
        QDir::Filters dirFilters = QDir::Dirs | QDir::NoDotAndDotDot;
        QDir::Filters childFilters = QDir::AllEntries | QDir::NoDotAndDotDot;
        if (options.includeHidden) {
            dirFilters |= QDir::Hidden;
            childFilters |= QDir::Hidden;
        }
        QDirIterator dirIt(rootDir, dirFilters, QDirIterator::Subdirectories);
        while (dirIt.hasNext()) {
            if (shouldCancel && shouldCancel()) {
                if (error) *error = QString::fromUtf8("已取消生成目录快照。");
                return false;
            }
            const QString absDir = dirIt.next();
            if (!QDir(absDir).entryList(childFilters).isEmpty()) {
                continue;
            }
            const QString relDir = QDir::cleanPath(root.relativeFilePath(absDir));
            if (!shouldInclude(options, relDir)) {
                continue;
            }
            QJsonObject obj;
            obj.insert(QStringLiteral("relativePath"), relDir + QLatin1Char('/'));
            obj.insert(QStringLiteral("size"), QStringLiteral("0"));
            obj.insert(QStringLiteral("modifiedMs"), QStringLiteral("-1"));
            obj.insert(QStringLiteral("crc32"), QStringLiteral("0"));
            obj.insert(QStringLiteral("isDirectory"), true);
            arr.append(obj);
        }
    }

    QJsonObject docObj;
    docObj.insert(QStringLiteral("format"), QStringLiteral("compare-folder-snapshot"));
    docObj.insert(QStringLiteral("version"), 1);
    docObj.insert(QStringLiteral("createdUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    docObj.insert(QStringLiteral("rootPath"), rootInfo.absoluteFilePath());
    docObj.insert(QStringLiteral("entries"), arr);

    const QByteArray payload = QJsonDocument(docObj).toJson(QJsonDocument::Compact);
    if (!QDir().mkpath(QFileInfo(snapshotPath).absolutePath())) {
        if (error) *error = QString::fromUtf8("无法创建快照保存目录：%1").arg(QFileInfo(snapshotPath).absolutePath());
        return false;
    }
    QString writeErr;
    if (!atomicwriter::writeBytes(snapshotPath, payload, &writeErr)) {
        if (error) *error = QString::fromUtf8("无法保存快照文件：%1（%2）").arg(snapshotPath, writeErr);
        return false;
    }
    return true;
}

bool loadFolderSnapshot(const QString& snapshotPath,
                        QVector<SnapshotEntry>* entries,
                        QString* error)
{
    if (!entries) {
        if (error) *error = QString::fromUtf8("快照条目输出目标为空。");
        return false;
    }
    entries->clear();
    const QFileInfo info(snapshotPath);
    if (!info.exists() || !info.isFile()) {
        if (error) *error = QString::fromUtf8("目录快照文件不存在：%1").arg(snapshotPath);
        return false;
    }
    if (info.size() <= 0 || info.size() > kMaxSnapshotBytes) {
        if (error) *error = QString::fromUtf8("目录快照文件为空或超过 64 MiB 安全上限：%1").arg(snapshotPath);
        return false;
    }
    QFile file(snapshotPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QString::fromUtf8("无法打开目录快照文件：%1").arg(snapshotPath);
        return false;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QString::fromUtf8("目录快照格式无效：%1").arg(parseErr.errorString());
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1String("compare-folder-snapshot")
        || root.value(QStringLiteral("version")).toInt() != 1
        || !root.value(QStringLiteral("entries")).isArray()) {
        if (error) *error = QString::fromUtf8("不支持的目录快照格式或版本。");
        return false;
    }
    const QJsonArray arr = root.value(QStringLiteral("entries")).toArray();
    if (arr.size() > kMaxSnapshotEntries) {
        if (error) *error = QString::fromUtf8("目录快照条目超过安全上限。");
        return false;
    }
    entries->reserve(arr.size());
    for (const QJsonValue& val : arr) {
        const QJsonObject item = val.toObject();
        const QString rel = item.value(QStringLiteral("relativePath")).toString();
        if (!isSafeRelativePath(rel)) {
            if (error) *error = QString::fromUtf8("目录快照包含非法相对路径：%1").arg(rel);
            return false;
        }
        SnapshotEntry se;
        se.relativePath = rel;
        bool okSize = false;
        se.size = item.value(QStringLiteral("size")).toString().toLongLong(&okSize);
        if (!okSize || se.size < 0) se.size = 0;
        bool okMs = false;
        se.modifiedMs = item.value(QStringLiteral("modifiedMs")).toString().toLongLong(&okMs);
        if (!okMs) se.modifiedMs = -1;
        bool okCrc = false;
        se.crc32 = item.value(QStringLiteral("crc32")).toString().toUInt(&okCrc);
        if (!okCrc) se.crc32 = 0;
        se.isDirectory = item.value(QStringLiteral("isDirectory")).toBool(false);
        entries->append(se);
    }
    return true;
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

    QMap<QString, FilePair> pairs;
    const bool leftOk = leftIsSnap
        ? addSnapshotEntries(leftRoot, true, options, &pairs, &result, shouldCancel, onProgress)
        : addFiles(leftRoot, true, options, &pairs, &result, shouldCancel, onProgress);
    if (!leftOk) {
        return result;
    }
    const bool rightOk = rightIsSnap
        ? addSnapshotEntries(rightRoot, false, options, &pairs, &result, shouldCancel, onProgress)
        : addFiles(rightRoot, false, options, &pairs, &result, shouldCancel, onProgress);
    if (!rightOk) {
        return result;
    }

    result.progress.enumerating = false;
    result.progress.filesTotal = static_cast<quint64>(pairs.size());
    result.progress.filesProcessed = 0;
    for (QMap<QString, FilePair>::const_iterator it = pairs.constBegin();
         it != pairs.constEnd();
         ++it) {
        const FilePair& pair = it.value();
        if (options.compareContent && pair.hasLeft && pair.hasRight && pair.leftSize >= 0
            && (pair.leftSize == pair.rightSize || options.compareRules)) {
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
                if (!pair.rightVirtual) {
                    entry.relativePath = QDir::cleanPath(QDir(rightRoot).relativeFilePath(pair.rightPath))
                        + QLatin1Char('/');
                }
            } else {
                entry.status = Equal;
            }
        } else if (!pair.hasRight) {
            entry.status = LeftOnly;
        } else if (!pair.hasLeft) {
            entry.status = RightOnly;
            if (!pair.rightVirtual) {
                entry.relativePath = QDir(rightRoot).relativeFilePath(pair.rightPath);
            }
        } else if (pair.leftSize < 0 || pair.rightSize < 0) {
            entry.status = ReadError;
            entry.detail = QString::fromUtf8("无法读取文件大小");
        } else if (pair.leftSize != pair.rightSize
                   && !(options.compareContent && options.compareRules && !pair.leftVirtual && !pair.rightVirtual)) {
            const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
            entry.status = classifyNewerStatus(pair.leftModifiedMs, pair.rightModifiedMs,
                                               toleranceMs, options.ignoreDstHour, false);
            entry.detail = QString::fromUtf8("文件大小不同");
        } else if (!options.compareContent) {
            entry.status = Equal;
            entry.detail = QString::fromUtf8("文件大小相同");
        } else if (pair.leftVirtual || pair.rightVirtual) {
            quint32 lCrc = pair.leftCrc32;
            quint32 rCrc = pair.rightCrc32;
            bool lHaveCrc = pair.hasLeftCrc;
            bool rHaveCrc = pair.hasRightCrc;
            QString crcErr;
            if (!lHaveCrc && !pair.leftVirtual) {
                if (computeFileCrc32(pair.leftPath, &lCrc, &crcErr, shouldCancel)) {
                    lHaveCrc = true;
                } else if (shouldCancel && shouldCancel()) {
                    result.canceled = true;
                    return result;
                } else {
                    entry.status = ReadError;
                    entry.detail = crcErr;
                }
            }
            if (entry.status != ReadError && !rHaveCrc && !pair.rightVirtual) {
                if (computeFileCrc32(pair.rightPath, &rCrc, &crcErr, shouldCancel)) {
                    rHaveCrc = true;
                } else if (shouldCancel && shouldCancel()) {
                    result.canceled = true;
                    return result;
                } else {
                    entry.status = ReadError;
                    entry.detail = crcErr;
                }
            }
            if (entry.status != ReadError) {
                if (lHaveCrc && rHaveCrc) {
                    if (lCrc == rCrc) {
                        entry.status = Equal;
                        entry.detail = QString::fromUtf8("CRC32 校验一致（%1）")
                            .arg(QString::number(lCrc, 16).toUpper().rightJustified(8, QLatin1Char('0')));
                    } else {
                        const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
                        entry.status = classifyNewerStatus(pair.leftModifiedMs, pair.rightModifiedMs,
                                                           toleranceMs, options.ignoreDstHour, false);
                        entry.detail = QString::fromUtf8("CRC32 校验不同（左 %1 / 右 %2）")
                            .arg(QString::number(lCrc, 16).toUpper().rightJustified(8, QLatin1Char('0')),
                                 QString::number(rCrc, 16).toUpper().rightJustified(8, QLatin1Char('0')));
                    }
                } else {
                    entry.status = Equal;
                    entry.detail = QString::fromUtf8("归档条目大小相同");
                }
            }
        } else {
            bool canceled = false;
            entry.status = options.compareRules
                ? compareContentsByRules(pair, options, &result.progress, &entry.detail,
                                         shouldCancel, onProgress, &canceled)
                : compareContents(pair, options.blockSize, &result.progress, &entry.detail,
                                  shouldCancel, onProgress, &canceled);
            if (canceled) {
                result.canceled = true;
                return result;
            }
            if (entry.status == Different) {
                const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
                entry.status = classifyNewerStatus(pair.leftModifiedMs, pair.rightModifiedMs,
                                                   toleranceMs, options.ignoreDstHour, false);
            }
        }

        if (!pair.isDirectory && entry.status == Equal && options.compareModifiedTimes) {
            const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
            const qint64 effectiveDelta = effectiveTimeDeltaMs(
                pair.leftModifiedMs, pair.rightModifiedMs, toleranceMs, options.ignoreDstHour);
            const qint64 absDelta = qAbs(effectiveDelta);
            if (absDelta > toleranceMs) {
                entry.status = classifyNewerStatus(pair.leftModifiedMs, pair.rightModifiedMs,
                                                   toleranceMs, options.ignoreDstHour, true);
                entry.detail = options.compareContent
                    ? QString::fromUtf8("内容相同，修改时间不同（相差 %1 秒）")
                          .arg(absDelta / 1000.0, 0, 'f', 3)
                    : QString::fromUtf8("修改时间不同（相差 %1 秒）")
                          .arg(absDelta / 1000.0, 0, 'f', 3);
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
