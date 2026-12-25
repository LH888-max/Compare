#include "archiveextract.h"
#include "archivecomparer_internal.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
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
    ArchiveAuthStatus listAuth = ArchiveAuthStatus::None;
    // List structure without decrypting every unrelated entry in the archive first;
    // actual decryption happens only on the matched target files during extractLibArchiveBatch.
    if (!listArchiveEntries(archivePath, &allEntries, &listErr, shouldCancel, &listCanceled,
                            QString(), PassphraseCallback(), &listAuth)) {
        result.canceled = listCanceled;
        result.authStatus = listAuth;
        result.error = listCanceled ? QString() : listErr;
        return result;
    }

    const QString lookup = normalizeLookupPath(entryOrPrefix);
    const QString prefixSlash = lookup.isEmpty() ? QString() : (lookup + QLatin1Char('/'));
    QVector<ArchiveEntry> matched;
    for (const ArchiveEntry& entry : allEntries) {
        const QString entryNorm = normalizeLookupPath(entry.path);
        if (entryNorm.isEmpty()) continue;
        const bool exactMatch = QString::compare(entryNorm, lookup, Qt::CaseInsensitive) == 0;
        const bool hit = lookup.isEmpty()
            || exactMatch
            || (isDirectoryPrefix && entryNorm.startsWith(prefixSlash, Qt::CaseInsensitive));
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

    const bool hasPasswordSource = !options.passphrase.isEmpty()
        || static_cast<bool>(options.passphraseCallback);
    const bool isZipArchive = detail::isZipArchivePathOrMagic(archivePath);
    QHash<QString, QString> targets;
    quint64 plannedBytes = 0;

    for (const ArchiveEntry& entry : matched) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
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
            ++progress.entriesProcessed;
            if (onProgress) onProgress(progress);
            continue;
        }

        if (isEntryEncrypted(entry)) {
            if (detail::isUnsupportedEncryptedArchiveFormat(archivePath)) {
                result.authStatus = ArchiveAuthStatus::UnsupportedEncryptedFormat;
                result.error = text("该 7z/RAR 归档已加密，请先使用解压软件输入密码解压后再进行比较。");
                return result;
            }
            if (!isZipArchive) {
                ++result.encryptedSkipped;
                ++progress.entriesProcessed;
                if (onProgress) onProgress(progress);
                continue;
            }
            if (!hasPasswordSource) {
                result.authStatus = ArchiveAuthStatus::PasswordRequired;
                result.error = text("压缩包条目已加密，需要输入密码才能提取内容：%1").arg(entry.path);
                return result;
            }
        }

        if (options.maxFileBytes > 0 && entry.uncompressedSize > options.maxFileBytes) {
            result.error = text("条目 %1 解压大小超过单文件安全上限（%2 字节）。")
                               .arg(entry.path).arg(options.maxFileBytes);
            return result;
        }
        if (options.maxTotalBytes > 0
            && (plannedBytes >= options.maxTotalBytes
                || entry.uncompressedSize > options.maxTotalBytes - plannedBytes)) {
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
        plannedBytes += entry.uncompressedSize;
        targets.insert(detail::normalizeTarPath(entry.path), outPath);
    }

    if (targets.isEmpty()) {
        result.ok = true;
        return result;
    }

    const auto recordExtracted = [&](const QString&, quint64 writtenBytes) {
        result.bytesExtracted += writtenBytes;
        ++result.filesExtracted;
        ++progress.entriesProcessed;
        if (onProgress) onProgress(progress);
    };

    QString extractErr;
    bool canceled = false;
    ArchiveAuthStatus extractAuth = ArchiveAuthStatus::None;
    if (!detail::extractLibArchiveBatch(archivePath,
                                        targets,
                                        options.maxFileBytes,
                                        options.maxTotalBytes,
                                        shouldCancel,
                                        recordExtracted,
                                        &extractErr,
                                        &canceled,
                                        options.passphrase,
                                        options.passphraseCallback,
                                        &extractAuth)) {
        result.canceled = canceled;
        result.authStatus = extractAuth;
        result.error = canceled ? QString() : extractErr;
        return result;
    }

    result.authStatus = extractAuth;
    result.ok = true;
    return result;
}

} // namespace archivecompare
