#include "archiveextract.h"
#include "archivecomparer_internal.h"
#include "atomicdocumentwriter.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QStringList>
#include <private/qzipreader_p.h>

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

quint64 effectiveByteCap(quint64 maxFileBytes,
                         quint64 maxTotalBytes,
                         quint64 alreadyWritten,
                         bool* exhaustedOut)
{
    if (exhaustedOut) *exhaustedOut = false;
    if (maxTotalBytes > 0) {
        if (alreadyWritten >= maxTotalBytes) {
            if (exhaustedOut) *exhaustedOut = true;
            return 0;
        }
        const quint64 rem = maxTotalBytes - alreadyWritten;
        return maxFileBytes > 0 ? qMin(maxFileBytes, rem) : rem;
    }
    return maxFileBytes;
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

    QVector<QPair<QString, QString>> filePlan;
    QHash<QString, QString> tarTargets;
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
        } else if (isEntryEncrypted(entry)) {
            ++result.encryptedSkipped;
            ++progress.entriesProcessed;
            if (onProgress) onProgress(progress);
        } else {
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
            filePlan.append(qMakePair(entry.path, outPath));
            tarTargets.insert(detail::normalizeTarPath(entry.path), outPath);
        }
    }

    if (filePlan.isEmpty()) {
        result.ok = true;
        return result;
    }

    const auto recordExtracted = [&](const QString&, quint64 writtenBytes) {
        result.bytesExtracted += writtenBytes;
        ++result.filesExtracted;
        ++progress.entriesProcessed;
        if (onProgress) onProgress(progress);
    };

    const detail::ArchiveKind kind = detail::detectArchiveKind(archivePath);
    QString extractErr;
    bool canceled = false;

    if (kind == detail::ArchiveKind::Tar) {
        detail::FileStream fs(archivePath);
        if (!fs.open(&extractErr)) {
            result.error = extractErr;
            return result;
        }
        if (!detail::extractTarStreamBatch(fs, tarTargets, options.maxFileBytes,
                                           options.maxTotalBytes, shouldCancel,
                                           recordExtracted, &extractErr, &canceled)) {
            result.canceled = canceled;
            result.error = canceled ? QString() : extractErr;
            return result;
        }
        result.ok = true;
        return result;
    }

    if (kind == detail::ArchiveKind::External) {
        // Single tar.exe invocation streaming all requested entries in one pass (O(N), never O(N^2))
        detail::TarPipeStream pipe(archivePath);
        if (!pipe.start(&extractErr)) {
            result.error = extractErr;
            return result;
        }
        if (!detail::extractTarStreamBatch(pipe, tarTargets, options.maxFileBytes,
                                           options.maxTotalBytes, shouldCancel,
                                           recordExtracted, &extractErr, &canceled)) {
            result.canceled = canceled;
            result.error = canceled ? QString() : extractErr;
            return result;
        }
        result.ok = true;
        return result;
    }

    if (kind == detail::ArchiveKind::Gzip) {
        detail::GzipStream gz(archivePath);
        if (!gz.open(&extractErr)) {
            result.error = extractErr;
            return result;
        }
        QByteArray head(512, Qt::Uninitialized);
        qint64 headGot = 0;
        if (!detail::readExact(gz, head.data(), 512, shouldCancel, &canceled, &extractErr, &headGot)) {
            result.canceled = canceled;
            result.error = canceled ? QString() : extractErr;
            return result;
        }
        head.resize(static_cast<int>(headGot));
        if (headGot == 512 && detail::isValidTarHeader(head.constData())) {
            detail::PrefixedStream prefixed(std::move(head), &gz);
            if (!detail::extractTarStreamBatch(prefixed, tarTargets, options.maxFileBytes,
                                               options.maxTotalBytes, shouldCancel,
                                               recordExtracted, &extractErr, &canceled)) {
                result.canceled = canceled;
                result.error = canceled ? QString() : extractErr;
                return result;
            }
            result.ok = true;
            return result;
        }
        // Single-file .gz stream fallback
        const QString singleOut = filePlan.first().second;
        quint64 written = 0;
        bool capExhausted = false;
        const quint64 cap = effectiveByteCap(options.maxFileBytes, options.maxTotalBytes, 0, &capExhausted);
        if (capExhausted) {
            result.error = text("累计解压体积超过总体积安全上限（%1 字节）。").arg(options.maxTotalBytes);
            return result;
        }
        const bool ok = atomicwriter::writeStream(
            singleOut,
            [&gz, &head, headGot, cap, &written, &shouldCancel, &canceled](QIODevice& out, QString* streamErr) {
                if (headGot > 0) {
                    if (cap > 0 && static_cast<quint64>(headGot) > cap) {
                        if (streamErr) *streamErr = text("压缩包条目超过安全上限。");
                        return false;
                    }
                    if (out.write(head) != headGot) {
                        if (streamErr) *streamErr = text("写入提取文件失败。");
                        return false;
                    }
                    written += static_cast<quint64>(headGot);
                }
                QByteArray ioBuf(static_cast<int>(detail::kStreamChunk), Qt::Uninitialized);
                while (true) {
                    const qint64 n = gz.read(ioBuf.data(), ioBuf.size(), shouldCancel, &canceled, streamErr);
                    if (n < 0) return false;
                    if (n == 0) break;
                    if (cap > 0 && (written >= cap || static_cast<quint64>(n) > cap - written)) {
                        if (streamErr) *streamErr = text("压缩包条目超过安全上限。");
                        return false;
                    }
                    if (out.write(ioBuf.constData(), n) != n) {
                        if (streamErr) *streamErr = text("写入提取文件失败。");
                        return false;
                    }
                    written += static_cast<quint64>(n);
                }
                return true;
            },
            nullptr,
            &extractErr);
        if (!ok) {
            result.canceled = canceled;
            result.error = canceled ? QString() : extractErr;
            return result;
        }
        recordExtracted(filePlan.first().first, written);
        result.ok = true;
        return result;
    }

    // ZIP: open QZipReader once for the entire batch
    QZipReader reader(archivePath, QIODevice::ReadOnly);
    if (!reader.exists() || !reader.isReadable()) {
        result.error = text("无法打开压缩包进行提取：") + archivePath;
        return result;
    }
    QHash<QString, QString> normToZipKey;
    const QList<QZipReader::FileInfo> infos = reader.fileInfoList();
    normToZipKey.reserve(infos.size());
    for (const QZipReader::FileInfo& info : infos) {
        if (!info.isDir) {
            normToZipKey.insert(QDir::fromNativeSeparators(info.filePath), info.filePath);
        }
    }

    for (const auto& pair : filePlan) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        const QString targetNorm = QDir::fromNativeSeparators(pair.first);
        const QString zipKey = normToZipKey.value(targetNorm);
        if (zipKey.isEmpty()) {
            // Fallback to single-entry extractor (handles GBK-encoded ZIP names via fallback path)
            bool capExhausted = false;
            const quint64 remainingCap = effectiveByteCap(
                options.maxFileBytes, options.maxTotalBytes, result.bytesExtracted, &capExhausted);
            if (capExhausted) {
                result.error = text("累计解压体积超过总体积安全上限（%1 字节）。")
                                   .arg(options.maxTotalBytes);
                return result;
            }
            if (!extractEntry(archivePath, pair.first, pair.second, remainingCap, &extractErr)) {
                result.error = extractErr;
                return result;
            }
            const qint64 sz = QFileInfo(pair.second).size();
            recordExtracted(pair.first, sz > 0 ? static_cast<quint64>(sz) : 0ull);
            continue;
        }
        const QByteArray payload = reader.fileData(zipKey);
        const quint64 sz = static_cast<quint64>(payload.size());
        if (options.maxFileBytes > 0 && sz > options.maxFileBytes) {
            result.error = text("条目 %1 解压大小超过单文件安全上限（%2 字节）。")
                               .arg(pair.first).arg(options.maxFileBytes);
            return result;
        }
        if (options.maxTotalBytes > 0
            && (result.bytesExtracted >= options.maxTotalBytes
                || sz > options.maxTotalBytes - result.bytesExtracted)) {
            result.error = text("累计解压体积超过总体积安全上限（%1 字节）。")
                               .arg(options.maxTotalBytes);
            return result;
        }
        if (!atomicwriter::writeBytes(pair.second, payload, &extractErr)) {
            result.error = extractErr;
            return result;
        }
        recordExtracted(pair.first, sz);
    }

    result.ok = true;
    return result;
}

} // namespace archivecompare
