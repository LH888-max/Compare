#include "archiveextract.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString normalizeRootPrefix(const QString& dirPath)
{
    QString clean = QDir::cleanPath(QDir::fromNativeSeparators(dirPath));
    if (!clean.endsWith(QLatin1Char('/'))) {
        clean.append(QLatin1Char('/'));
    }
    return clean;
}

bool isInsideRoot(const QString& rootWithSlash, const QString& candidatePath)
{
    const QString cleanCandidate = QDir::cleanPath(QDir::fromNativeSeparators(candidatePath));
    const QString rootNoSlash = rootWithSlash.size() > 3 && rootWithSlash.endsWith(QLatin1Char('/'))
        ? rootWithSlash.left(rootWithSlash.size() - 1)
        : rootWithSlash;
    if (QString::compare(cleanCandidate, rootNoSlash, Qt::CaseInsensitive) == 0) {
        return true;
    }
    return cleanCandidate.startsWith(rootWithSlash, Qt::CaseInsensitive);
}

bool isIllegalSegmentChar(QChar ch)
{
    const ushort code = ch.unicode();
    if (code < 0x20) return true;
    return ch == QLatin1Char('<') || ch == QLatin1Char('>')
        || ch == QLatin1Char(':') || ch == QLatin1Char('"')
        || ch == QLatin1Char('|') || ch == QLatin1Char('?')
        || ch == QLatin1Char('*');
}

QString normalizeLookupPath(const QString& rawPath)
{
    QString p = QDir::fromNativeSeparators(rawPath.trimmed());
    while (p.startsWith(QLatin1Char('/'))) p.remove(0, 1);
    while (p.endsWith(QLatin1Char('/'))) p.chop(1);
    return p;
}

} // namespace

namespace archivecompare {

QString sanitizeRelativeArchivePath(const QString& rawPath)
{
    QString norm = QDir::fromNativeSeparators(rawPath.trimmed());
    if (norm.isEmpty()) return QString();
    if (norm.startsWith(QLatin1String("//"))) return QString();
    while (norm.startsWith(QLatin1Char('/'))) norm.remove(0, 1);
    while (norm.endsWith(QLatin1Char('/'))) norm.chop(1);
    if (norm.isEmpty()) return QString();
    if (norm.size() >= 2 && norm.at(1) == QLatin1Char(':')) return QString();

    const QStringList segments = norm.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    QStringList safeSegments;
    safeSegments.reserve(segments.size());
    for (const QString& seg : segments) {
        if (seg.isEmpty() || seg == QLatin1String(".") || seg == QLatin1String("..")) {
            return QString();
        }
        for (QChar ch : seg) {
            if (isIllegalSegmentChar(ch)) {
                return QString();
            }
        }
        safeSegments.append(seg);
    }
    return safeSegments.join(QLatin1Char('/'));
}

ArchiveExtractResult extractSubtree(const QString& archivePath,
                                    const QString& entryOrPrefix,
                                    bool isDirectoryPrefix,
                                    const QString& targetRootDir,
                                    const ArchiveExtractOptions& options,
                                    CancelCallback shouldCancel,
                                    ProgressCallback onProgress)
{
    ArchiveExtractResult result;
    if (archivePath.trimmed().isEmpty()) {
        result.error = text("压缩包路径不能为空。");
        return result;
    }
    if (targetRootDir.trimmed().isEmpty()) {
        result.error = text("目标提取目录不能为空。");
        return result;
    }
    if (shouldCancel && shouldCancel()) {
        result.canceled = true;
        return result;
    }

    QVector<ArchiveEntry> allEntries;
    QString listErr;
    bool listCanceled = false;
    if (!listArchiveEntries(archivePath, &allEntries, &listErr, shouldCancel, &listCanceled)) {
        result.canceled = listCanceled;
        result.error = listCanceled ? QString() : listErr;
        return result;
    }

    const QString lookup = normalizeLookupPath(entryOrPrefix);
    const QString prefixSlash = lookup.isEmpty() ? QString() : (lookup + QLatin1Char('/'));
    QVector<ArchiveEntry> matched;
    for (const ArchiveEntry& entry : allEntries) {
        const QString entryNorm = normalizeLookupPath(entry.path);
        if (entryNorm.isEmpty()) continue;
        bool hit = false;
        if (lookup.isEmpty()) {
            hit = true;
        } else if (isDirectoryPrefix) {
            hit = (QString::compare(entryNorm, lookup, Qt::CaseInsensitive) == 0)
                || entryNorm.startsWith(prefixSlash, Qt::CaseInsensitive);
        } else {
            hit = (QString::compare(entryNorm, lookup, Qt::CaseInsensitive) == 0)
                || entryNorm.startsWith(prefixSlash, Qt::CaseInsensitive);
        }
        if (hit) matched.append(entry);
    }

    if (matched.isEmpty()) {
        result.error = text("压缩包中未找到可提取的匹配条目：%1").arg(entryOrPrefix);
        return result;
    }
    if (options.maxEntries > 0 && matched.size() > options.maxEntries) {
        result.error = text("待提取条目数（%1）超过安全上限（%2）。")
                           .arg(matched.size()).arg(options.maxEntries);
        return result;
    }

    QDir rootDir(targetRootDir);
    if (!rootDir.exists() && !QDir().mkpath(targetRootDir)) {
        result.error = text("无法创建提取目标目录：") + targetRootDir;
        return result;
    }
    const QString canonicalRoot = QFileInfo(targetRootDir).canonicalFilePath();
    const QString rootPrefix = normalizeRootPrefix(
        canonicalRoot.isEmpty() ? QFileInfo(targetRootDir).absoluteFilePath() : canonicalRoot);

    ArchiveProgress progress;
    progress.phase = text("提取压缩包条目");
    progress.entriesTotal = static_cast<quint64>(matched.size());
    for (int i = 0; i < matched.size(); ++i) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        const ArchiveEntry& entry = matched.at(i);
        const QString safeRel = sanitizeRelativeArchivePath(entry.path);
        if (safeRel.isEmpty()) {
            result.error = text("已拦截不安全的压缩包内部路径（疑似路径穿越或非法字符）：")
                + entry.path;
            return result;
        }
        const QString outPath = QDir::cleanPath(rootPrefix + safeRel);
        if (!isInsideRoot(rootPrefix, outPath)) {
            result.error = text("已拦截越界提取路径：") + entry.path;
            return result;
        }

        if (entry.directory) {
            if (!QDir().mkpath(outPath)) {
                result.error = text("无法创建目标子目录：") + outPath;
                return result;
            }
            ++result.dirsCreated;
        } else if (isEntryEncrypted(entry)) {
            ++result.encryptedSkipped;
        } else {
            if (options.maxFileBytes > 0 && entry.uncompressedSize > options.maxFileBytes) {
                result.error = text("条目 %1 解压大小超过单文件安全上限（%2 字节）。")
                                   .arg(entry.path).arg(options.maxFileBytes);
                return result;
            }
            if (options.maxTotalBytes > 0
                && result.bytesExtracted + entry.uncompressedSize > options.maxTotalBytes) {
                result.error = text("累计解压体积超过总体积安全上限（%1 字节）。")
                                   .arg(options.maxTotalBytes);
                return result;
            }
            if (!options.overwriteExisting && QFileInfo::exists(outPath)) {
                result.error = text("目标文件已存在且未允许覆盖：") + outPath;
                return result;
            }
            const QString parentDir = QFileInfo(outPath).absolutePath();
            if (!QDir().mkpath(parentDir)) {
                result.error = text("无法创建目标父目录：") + parentDir;
                return result;
            }
            QString extractErr;
            const quint64 remainingCap = options.maxTotalBytes > 0
                ? qMin(options.maxFileBytes, options.maxTotalBytes - result.bytesExtracted)
                : options.maxFileBytes;
            if (!extractEntry(archivePath, entry.path, outPath, remainingCap, &extractErr)) {
                result.error = extractErr;
                return result;
            }
            const qint64 written = QFileInfo(outPath).size();
            if (written > 0) {
                result.bytesExtracted += static_cast<quint64>(written);
            }
            ++result.filesExtracted;
        }

        progress.entriesProcessed = static_cast<quint64>(i + 1);
        if (onProgress) {
            onProgress(progress);
        }
    }

    result.ok = true;
    return result;
}

} // namespace archivecompare
