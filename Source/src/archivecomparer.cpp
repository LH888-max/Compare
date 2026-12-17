#include "archivecomparer.h"
#include "archivecomparer_internal.h"
#include "atomicdocumentwriter.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QIODevice>
#include <QTimeZone>
#include <private/qzipreader_p.h>

#include <algorithm>
#include <utility>

using archivecompare::detail::ArchiveKind;
using archivecompare::detail::FileStream;
using archivecompare::detail::GzipStream;
using archivecompare::detail::PrefixedStream;
using archivecompare::detail::TarPipeStream;
using archivecompare::detail::detectArchiveKind;
using archivecompare::detail::extractTarStreamEntry;
using archivecompare::detail::isValidTarHeader;
using archivecompare::detail::kStreamChunk;
using archivecompare::detail::normalizeTarPath;
using archivecompare::detail::readExact;
using archivecompare::detail::readGzipArchiveEntries;
using archivecompare::detail::readGzipOriginalName;
using archivecompare::detail::readTarStreamEntries;
using archivecompare::detail::readZipEntries;
using archivecompare::detail::text;

namespace {

bool readEntries(const QString& path,
                 const QString& phase,
                 QVector<archivecompare::ArchiveEntry>* entries,
                 QString* error,
                 archivecompare::CancelCallback shouldCancel,
                 archivecompare::ProgressCallback onProgress,
                 bool* canceled)
{
    const ArchiveKind kind = detectArchiveKind(path);
    if (kind == ArchiveKind::Zip) {
        return readZipEntries(path, phase, entries, error, shouldCancel, onProgress, canceled);
    }
    if (kind == ArchiveKind::Tar) {
        FileStream fs(path);
        if (!fs.open(error)) return false;
        return readTarStreamEntries(fs, phase, entries, error, shouldCancel, onProgress, canceled);
    }
    if (kind == ArchiveKind::Gzip) {
        return readGzipArchiveEntries(path, phase, entries, error, shouldCancel, onProgress, canceled);
    }
    TarPipeStream pipe(path);
    if (!pipe.start(error)) return false;
    return readTarStreamEntries(pipe, phase, entries, error, shouldCancel, onProgress, canceled);
}

bool entryEqual(const archivecompare::ArchiveEntry& left,
                const archivecompare::ArchiveEntry& right,
                const archivecompare::ArchiveCompareOptions& options)
{
    bool timeEqual = true;
    if (options.compareTimestamps) {
        const qint64 leftMs = left.modifiedMs >= 0
            ? left.modifiedMs
            : archivecompare::dosTimestampToMs(left.dosTimestamp);
        const qint64 rightMs = right.modifiedMs >= 0
            ? right.modifiedMs
            : archivecompare::dosTimestampToMs(right.dosTimestamp);
        if (leftMs >= 0 || rightMs >= 0) {
            timeEqual = (leftMs == rightMs);
        } else {
            timeEqual = (left.dosTimestamp == right.dosTimestamp);
        }
    }
    return left.directory == right.directory
        && left.uncompressedSize == right.uncompressedSize
        && left.crc32 == right.crc32
        && timeEqual;
}

} // namespace

namespace archivecompare {

ArchiveEntry::ArchiveEntry()
    : compressedSize(0),
      uncompressedSize(0),
      localHeaderOffset(0),
      crc32(0),
      dosTimestamp(0),
      modifiedMs(-1),
      compressionMethod(0),
      flags(0),
      directory(false)
{
}

ArchiveDifference::ArchiveDifference()
    : status(Equal),
      hasLeft(false),
      hasRight(false)
{
}

ArchiveCompareOptions::ArchiveCompareOptions()
    : compareTimestamps(false)
{
}

ArchiveProgress::ArchiveProgress()
    : entriesTotal(0),
      entriesProcessed(0)
{
}

ArchiveCompareResult::ArchiveCompareResult()
    : ok(false),
      canceled(false)
{
}

QString statusName(DifferenceStatus status)
{
    switch (status) {
    case Equal:
        return text("相同");
    case Different:
        return text("不同");
    case LeftOnly:
        return text("仅左侧");
    case RightOnly:
        return text("仅右侧");
    }
    return QString();
}

QString compressionMethodName(quint16 method)
{
    switch (method) {
    case 0: return QStringLiteral("Store");
    case 1: return QStringLiteral("Shrink");
    case 6: return QStringLiteral("Implode");
    case 8: return QStringLiteral("Deflate");
    case 9: return QStringLiteral("Deflate64");
    case 12: return QStringLiteral("BZip2");
    case 14: return QStringLiteral("LZMA");
    case 20:
    case 93: return QStringLiteral("Zstd");
    case 95: return QStringLiteral("XZ");
    case 98: return QStringLiteral("PPMd");
    case 99: return QStringLiteral("AES");
    default: return text("方法 #%1").arg(method);
    }
}

bool isSupportedArchivePath(const QString& path)
{
    const QString lower = path.toLower();
    return lower.endsWith(QLatin1String(".zip"))
        || lower.endsWith(QLatin1String(".tar"))
        || lower.endsWith(QLatin1String(".tgz"))
        || lower.endsWith(QLatin1String(".tar.gz"))
        || lower.endsWith(QLatin1String(".gz"))
        || lower.endsWith(QLatin1String(".7z"))
        || lower.endsWith(QLatin1String(".rar"));
}

bool isEntryEncrypted(const ArchiveEntry& entry)
{
    return (entry.flags & 0x0001u) != 0;
}

qint64 dosTimestampToMs(quint32 dosTimestamp)
{
    if (dosTimestamp == 0) {
        return -1;
    }
    const quint16 dosDate = static_cast<quint16>((dosTimestamp >> 16) & 0xffffu);
    const quint16 dosTime = static_cast<quint16>(dosTimestamp & 0xffffu);
    const int year = 1980 + ((dosDate >> 9) & 0x7f);
    const int month = (dosDate >> 5) & 0x0f;
    const int day = dosDate & 0x1f;
    const int hour = (dosTime >> 11) & 0x1f;
    const int minute = (dosTime >> 5) & 0x3f;
    const int second = (dosTime & 0x1f) * 2;
    const QDate date(year, month, day);
    const QTime time(hour, minute, second);
    if (!date.isValid() || !time.isValid()) {
        return -1;
    }
    // ZIP DOS timestamps are stored in local wall-clock time per APPNOTE.TXT.
    return QDateTime(date, time, QTimeZone::systemTimeZone()).toMSecsSinceEpoch();
}

bool listArchiveEntries(const QString& archivePath,
                        QVector<ArchiveEntry>* entries,
                        QString* error,
                        CancelCallback shouldCancel,
                        bool* canceled)
{
    if (!entries) {
        if (error) *error = text("归档条目输出目标为空。");
        return false;
    }
    entries->clear();
    bool localCanceled = false;
    QString localError;
    const bool ok = readEntries(archivePath,
                                text("读取归档条目"),
                                entries,
                                &localError,
                                shouldCancel,
                                ProgressCallback(),
                                &localCanceled);
    if (canceled) *canceled = localCanceled;
    if (!ok) {
        if (error) *error = localError;
        return false;
    }
    return true;
}

ArchiveCompareResult compareArchives(const QString& leftPath,
                                     const QString& rightPath,
                                     const ArchiveCompareOptions& options,
                                     CancelCallback shouldCancel,
                                     ProgressCallback onProgress)
{
    ArchiveCompareResult result;
    const QFileInfo leftInfo(leftPath);
    const QFileInfo rightInfo(rightPath);
    if (!leftInfo.exists() || !leftInfo.isFile()
        || !rightInfo.exists() || !rightInfo.isFile()) {
        result.error = text("左侧或右侧压缩包文件不存在。");
        return result;
    }

    QVector<ArchiveEntry> left;
    QVector<ArchiveEntry> right;
    bool canceled = false;
    if (!readEntries(leftPath,
                     text("读取左侧目录"),
                     &left,
                     &result.error,
                     shouldCancel,
                     onProgress,
                     &canceled)
        || !readEntries(rightPath,
                        text("读取右侧目录"),
                        &right,
                        &result.error,
                        shouldCancel,
                        onProgress,
                        &canceled)) {
        result.canceled = canceled;
        return result;
    }
    std::stable_sort(left.begin(), left.end(), [](const ArchiveEntry& a, const ArchiveEntry& b) {
        return a.path < b.path;
    });
    std::stable_sort(right.begin(), right.end(), [](const ArchiveEntry& a, const ArchiveEntry& b) {
        return a.path < b.path;
    });

    ArchiveProgress progress;
    progress.phase = text("合并比较");
    progress.entriesTotal = static_cast<quint64>(left.size())
        + static_cast<quint64>(right.size());
    int leftIndex = 0;
    int rightIndex = 0;
    while (leftIndex < left.size() || rightIndex < right.size()) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        ArchiveDifference difference;
        if (rightIndex >= right.size()
            || (leftIndex < left.size()
                && left.at(leftIndex).path < right.at(rightIndex).path)) {
            difference.status = LeftOnly;
            difference.hasLeft = true;
            difference.left = left.at(leftIndex++);
        } else if (leftIndex >= left.size()
                   || right.at(rightIndex).path < left.at(leftIndex).path) {
            difference.status = RightOnly;
            difference.hasRight = true;
            difference.right = right.at(rightIndex++);
        } else {
            difference.hasLeft = true;
            difference.hasRight = true;
            difference.left = left.at(leftIndex++);
            difference.right = right.at(rightIndex++);
            difference.status = entryEqual(difference.left, difference.right, options)
                ? Equal
                : Different;
        }
        result.differences.append(difference);
        progress.entriesProcessed = static_cast<quint64>(leftIndex)
            + static_cast<quint64>(rightIndex);
        if (onProgress) {
            onProgress(progress);
        }
    }
    result.ok = true;
    return result;
}

bool extractEntry(const QString& archivePath,
                  const QString& entryPath,
                  const QString& outputPath,
                  quint64 maxBytes,
                  QString* error)
{
    if (archivePath.isEmpty() || entryPath.isEmpty() || outputPath.isEmpty()) {
        if (error) *error = text("压缩包或条目路径为空。");
        return false;
    }
    const ArchiveKind kind = detectArchiveKind(archivePath);
    if (kind == ArchiveKind::Tar) {
        FileStream fs(archivePath);
        if (!fs.open(error)) return false;
        return extractTarStreamEntry(fs, entryPath, outputPath, maxBytes, error);
    }
    if (kind == ArchiveKind::Gzip) {
        GzipStream gz(archivePath);
        if (!gz.open(error)) return false;
        QByteArray head(512, Qt::Uninitialized);
        qint64 headGot = 0;
        if (!readExact(gz, head.data(), 512, {}, nullptr, error, &headGot)) return false;
        head.resize(static_cast<int>(headGot));
        if (headGot == 512 && isValidTarHeader(head.constData())) {
            PrefixedStream prefixed(std::move(head), &gz);
            return extractTarStreamEntry(prefixed, entryPath, outputPath, maxBytes, error);
        }
        const QString singleName = readGzipOriginalName(archivePath);
        if (normalizeTarPath(entryPath) != normalizeTarPath(singleName)) {
            if (error) *error = text("压缩包中未找到条目：") + entryPath;
            return false;
        }
        if (!QDir().mkpath(QFileInfo(outputPath).absolutePath())) {
            if (error) *error = text("无法创建临时预览目录。");
            return false;
        }
        QString writeErr;
        const bool ok = atomicwriter::writeStream(
            outputPath,
            [&gz, &head, headGot, maxBytes](QIODevice& out, QString* streamErr) {
                quint64 written = 0;
                if (headGot > 0) {
                    if (static_cast<quint64>(headGot) > maxBytes) {
                        if (streamErr) *streamErr = text("压缩包条目超过 64 MiB 预览上限，无法展开比较。");
                        return false;
                    }
                    if (out.write(head) != headGot) {
                        if (streamErr) *streamErr = text("写入临时预览文件失败。");
                        return false;
                    }
                    written += static_cast<quint64>(headGot);
                }
                QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
                while (true) {
                    const qint64 n = gz.read(ioBuf.data(), ioBuf.size(), {}, nullptr, streamErr);
                    if (n < 0) return false;
                    if (n == 0) break;
                    if (written + static_cast<quint64>(n) > maxBytes) {
                        if (streamErr) *streamErr = text("压缩包条目超过 64 MiB 预览上限，无法展开比较。");
                        return false;
                    }
                    if (out.write(ioBuf.constData(), n) != n) {
                        if (streamErr) *streamErr = text("写入临时预览文件失败。");
                        return false;
                    }
                    written += static_cast<quint64>(n);
                }
                return true;
            },
            nullptr,
            &writeErr);
        if (!ok) {
            if (error) *error = writeErr;
            return false;
        }
        return true;
    }
    if (kind == ArchiveKind::External) {
        TarPipeStream pipe(archivePath);
        if (!pipe.start(error)) return false;
        return extractTarStreamEntry(pipe, entryPath, outputPath, maxBytes, error);
    }
    QZipReader reader(archivePath, QIODevice::ReadOnly);
    if (!reader.exists() || !reader.isReadable()) {
        if (error) *error = text("无法打开压缩包进行提取：") + archivePath;
        return false;
    }
    const QString targetNorm = QDir::fromNativeSeparators(entryPath);
    QZipReader::FileInfo matched;
    bool found = false;
    const QList<QZipReader::FileInfo> infos = reader.fileInfoList();
    for (const QZipReader::FileInfo& info : infos) {
        if (QDir::fromNativeSeparators(info.filePath) == targetNorm) {
            matched = info;
            found = true;
            break;
        }
    }
    if (!found) {
        if (error) *error = text("压缩包中未找到条目：") + entryPath;
        return false;
    }
    if (matched.isDir) {
        if (error) *error = text("所选压缩包条目是目录，无法按文件内容打开。");
        return false;
    }
    if (matched.size < 0 || static_cast<quint64>(matched.size) > maxBytes) {
        if (error) *error = text("压缩包条目超过 64 MiB 预览上限，无法展开比较。");
        return false;
    }
    {
        QVector<ArchiveEntry> zipEntries;
        QString listErr;
        if (listArchiveEntries(archivePath, &zipEntries, &listErr)) {
            for (const ArchiveEntry& ze : zipEntries) {
                if (QDir::fromNativeSeparators(ze.path) == targetNorm && isEntryEncrypted(ze)) {
                    if (error) {
                        *error = text("压缩包条目已加密（受密码保护），当前仅支持查看目录与元数据，不支持直接提取内容。");
                    }
                    return false;
                }
            }
        }
    }
    const QByteArray bytes = reader.fileData(matched.filePath);
    if (matched.size > 0 && bytes.isEmpty()) {
        if (error) *error = text("提取压缩包条目失败（可能已加密或采用不支持的压缩方式）。");
        return false;
    }
    if (!QDir().mkpath(QFileInfo(outputPath).absolutePath())) {
        if (error) *error = text("无法创建临时预览目录。");
        return false;
    }
    QString writeErr;
    if (!atomicwriter::writeBytes(outputPath, bytes, &writeErr)) {
        if (error) *error = text("写入临时预览文件失败：") + writeErr;
        return false;
    }
    return true;
}

} // namespace archivecompare
