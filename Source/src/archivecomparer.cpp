#include "archivecomparer.h"
#include "archivecomparer_internal.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QStandardPaths>
#include <QTimeZone>

#include <algorithm>
#include <cstring>
#include <limits>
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

QString archiveFormatName(const QString& path)
{
    const QString lower = QFileInfo(path).fileName().toLower();
    if (lower.isEmpty()) return QString();
    if (lower.endsWith(QLatin1String(".tar.gz")) || lower.endsWith(QLatin1String(".tgz"))) {
        return QStringLiteral("TAR.GZ");
    }
    if (lower.endsWith(QLatin1String(".tar.bz2")) || lower.endsWith(QLatin1String(".tbz2"))) {
        return QStringLiteral("TAR.BZ2");
    }
    if (lower.endsWith(QLatin1String(".tar.xz")) || lower.endsWith(QLatin1String(".txz"))) {
        return QStringLiteral("TAR.XZ");
    }
    if (lower.endsWith(QLatin1String(".tar.zst"))) {
        return QStringLiteral("TAR.ZST");
    }
    if (lower.endsWith(QLatin1String(".tar"))) return QStringLiteral("TAR");
    if (lower.endsWith(QLatin1String(".7z"))) return QStringLiteral("7z");
    if (lower.endsWith(QLatin1String(".rar"))) return QStringLiteral("RAR");
    const ArchiveKind kind = detectArchiveKind(path);
    if (kind == ArchiveKind::Zip) return QStringLiteral("ZIP");
    if (kind == ArchiveKind::Gzip) return QStringLiteral("GZ");
    if (kind == ArchiveKind::Tar) return QStringLiteral("TAR");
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
    QVector<ArchiveEntry> zipEntries;
    if (!listArchiveEntries(archivePath, &zipEntries, error)) {
        return false;
    }
    const QString targetNorm = QDir::fromNativeSeparators(entryPath);
    const ArchiveEntry* matched = nullptr;
    for (const ArchiveEntry& ze : zipEntries) {
        if (QDir::fromNativeSeparators(ze.path) == targetNorm) {
            matched = &ze;
            break;
        }
    }
    if (!matched) {
        if (error) *error = text("压缩包中未找到条目：") + entryPath;
        return false;
    }
    if (matched->directory) {
        if (error) *error = text("所选压缩包条目是目录，无法按文件内容打开。");
        return false;
    }
    if (isEntryEncrypted(*matched)) {
        if (error) {
            *error = text("压缩包条目已加密（受密码保护），当前仅支持查看目录与元数据，不支持直接提取内容。");
        }
        return false;
    }
    if (matched->uncompressedSize > maxBytes) {
        if (error) *error = text("压缩包条目超过 64 MiB 预览上限，无法展开比较。");
        return false;
    }
    if (matched->compressionMethod != 0 && matched->compressionMethod != 8) {
        if (error) *error = text("提取压缩包条目失败（不支持的压缩方式）。");
        return false;
    }
    QFile zipFile(archivePath);
    if (!zipFile.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开压缩包进行提取：") + archivePath;
        return false;
    }
    QByteArray plainBytes;
    if (!detail::readZipEntryData(zipFile, *matched, maxBytes, &plainBytes, error)) {
        return false;
    }
    if (!QDir().mkpath(QFileInfo(outputPath).absolutePath())) {
        if (error) *error = text("无法创建临时预览目录。");
        return false;
    }
    QString writeErr;
    if (!atomicwriter::writeBytes(outputPath, plainBytes, &writeErr)) {
        if (error) *error = text("写入临时预览文件失败：") + writeErr;
        return false;
    }
    return true;
}

namespace detail {

namespace {

QString findSystemTarExecutable()
{
#ifdef Q_OS_WIN
    const QString sysTar = QStringLiteral("C:/Windows/System32/tar.exe");
    if (QFileInfo::exists(sysTar)) return sysTar;
#endif
    return QStandardPaths::findExecutable(QStringLiteral("tar"));
}

const quint32 kEndSignature = 0x06054b50u;
const quint32 kZip64EndSig = 0x06064b50u;
const quint32 kZip64LocatorSig = 0x07064b50u;
const quint32 kCentralSignature = 0x02014b50u;
const quint64 kMaxDirectoryBytes = 256ull * 1024ull * 1024ull;

quint16 little16(const QByteArray& data, int offset)
{
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(data.constData() + offset);
    return static_cast<quint16>(bytes[0])
        | (static_cast<quint16>(bytes[1]) << 8);
}

quint32 little32(const QByteArray& data, int offset)
{
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(data.constData() + offset);
    return static_cast<quint32>(bytes[0])
        | (static_cast<quint32>(bytes[1]) << 8)
        | (static_cast<quint32>(bytes[2]) << 16)
        | (static_cast<quint32>(bytes[3]) << 24);
}

quint64 little64(const QByteArray& data, int offset)
{
    return static_cast<quint64>(little32(data, offset))
        | (static_cast<quint64>(little32(data, offset + 4)) << 32);
}

bool readAt(QFile* file, quint64 offset, qint64 size, QByteArray* data)
{
    if (offset > static_cast<quint64>((std::numeric_limits<qint64>::max)())
        || size < 0
        || !file->seek(static_cast<qint64>(offset))) {
        return false;
    }
    *data = file->read(size);
    return data->size() == size;
}

struct DirectoryInfo {
    quint64 entryCount;
    quint64 directorySize;
    quint64 directoryOffset;
};

bool findDirectory(QFile* file, DirectoryInfo* info, QString* error)
{
    const qint64 fileSize = file->size();
    if (fileSize < 22) {
        *error = text("ZIP 文件太小，缺少中央目录结束记录。");
        return false;
    }
    const qint64 tailSize = qMin<qint64>(fileSize, 65535ll + 22ll);
    QByteArray tail;
    if (!readAt(file, static_cast<quint64>(fileSize - tailSize), tailSize, &tail)) {
        *error = text("无法读取 ZIP 文件尾部。");
        return false;
    }

    int endIndex = -1;
    for (int index = tail.size() - 22; index >= 0; --index) {
        if (little32(tail, index) != kEndSignature) {
            continue;
        }
        const int commentLength = little16(tail, index + 20);
        if (index + 22 + commentLength == tail.size()) {
            endIndex = index;
            break;
        }
    }
    if (endIndex < 0) {
        *error = text("找不到 ZIP 中央目录结束记录。");
        return false;
    }
    const quint64 endOffset = static_cast<quint64>(fileSize - tailSize + endIndex);
    const quint16 diskNumber = little16(tail, endIndex + 4);
    const quint16 directoryDisk = little16(tail, endIndex + 6);
    const quint16 entriesOnDisk = little16(tail, endIndex + 8);
    const quint16 entryCount = little16(tail, endIndex + 10);
    const quint32 directorySize = little32(tail, endIndex + 12);
    const quint32 directoryOffset = little32(tail, endIndex + 16);
    if (diskNumber != 0 || directoryDisk != 0 || entriesOnDisk != entryCount) {
        *error = text("暂不支持跨卷 ZIP 文件。");
        return false;
    }

    const bool needsZip64 = entryCount == 0xffffu
        || directorySize == 0xffffffffu
        || directoryOffset == 0xffffffffu;
    if (!needsZip64) {
        info->entryCount = entryCount;
        info->directorySize = directorySize;
        info->directoryOffset = directoryOffset;
    } else {
        if (endOffset < 20) {
            *error = text("ZIP64 文件缺少定位记录。");
            return false;
        }
        QByteArray locator;
        if (!readAt(file, endOffset - 20, 20, &locator)
            || little32(locator, 0) != kZip64LocatorSig) {
            *error = text("ZIP64 定位记录无效。");
            return false;
        }
        if (little32(locator, 4) != 0 || little32(locator, 16) != 1) {
            *error = text("暂不支持跨卷 ZIP64 文件。");
            return false;
        }
        const quint64 zip64EndOffset = little64(locator, 8);
        QByteArray zip64End;
        if (!readAt(file, zip64EndOffset, 56, &zip64End)
            || little32(zip64End, 0) != kZip64EndSig
            || little64(zip64End, 4) < 44) {
            *error = text("ZIP64 中央目录结束记录无效。");
            return false;
        }
        if (little32(zip64End, 16) != 0 || little32(zip64End, 20) != 0
            || little64(zip64End, 24) != little64(zip64End, 32)) {
            *error = text("暂不支持跨卷 ZIP64 文件。");
            return false;
        }
        info->entryCount = little64(zip64End, 32);
        info->directorySize = little64(zip64End, 40);
        info->directoryOffset = little64(zip64End, 48);
    }

    const quint64 archiveSize = static_cast<quint64>(fileSize);
    if (info->entryCount > kMaxEntries) {
        *error = text("ZIP 中央目录条目数量超过 1000000 项读取上限。");
        return false;
    }
    if (info->directorySize > kMaxDirectoryBytes) {
        *error = text("ZIP 中央目录超过 256 MiB 读取上限。");
        return false;
    }
    if (info->directoryOffset > archiveSize
        || info->directorySize > archiveSize - info->directoryOffset
        || info->entryCount > static_cast<quint64>((std::numeric_limits<int>::max)())) {
        *error = text("ZIP 中央目录范围或条目数量无效。");
        return false;
    }
    return true;
}

bool readZip64Extra(const QByteArray& extra,
                    bool needUncompressed,
                    bool needCompressed,
                    bool needOffset,
                    bool needDisk,
                    quint64* uncompressed,
                    quint64* compressed,
                    quint64* offset,
                    QString* error)
{
    int position = 0;
    while (position + 4 <= extra.size()) {
        const quint16 identifier = little16(extra, position);
        const int size = little16(extra, position + 2);
        position += 4;
        if (size > extra.size() - position) {
            break;
        }
        if (identifier == 0x0001u) {
            int cursor = position;
            const int end = position + size;
            const auto take64 = [&](quint64* value) -> bool {
                if (cursor + 8 > end) {
                    return false;
                }
                *value = little64(extra, cursor);
                cursor += 8;
                return true;
            };
            if ((needUncompressed && !take64(uncompressed))
                || (needCompressed && !take64(compressed))
                || (needOffset && !take64(offset))) {
                *error = text("ZIP64 扩展字段长度不足。");
                return false;
            }
            if (needDisk) {
                if (cursor + 4 > end || little32(extra, cursor) != 0) {
                    *error = text("暂不支持跨卷 ZIP64 条目。");
                    return false;
                }
            }
            return true;
        }
        position += size;
    }
    if (needUncompressed || needCompressed || needOffset || needDisk) {
        *error = text("ZIP64 条目缺少必需的扩展字段。");
        return false;
    }
    return true;
}

qint64 readExtraTimestampMs(const QByteArray& extra)
{
    int position = 0;
    qint64 utMs = -1;
    qint64 ntfsMs = -1;
    while (position + 4 <= extra.size()) {
        const quint16 id = little16(extra, position);
        const int size = little16(extra, position + 2);
        position += 4;
        if (size > extra.size() - position) break;
        if (id == 0x5455u && size >= 5) {
            const unsigned char flags = static_cast<unsigned char>(extra.at(position));
            if ((flags & 0x01u) != 0) {
                const quint32 sec = little32(extra, position + 1);
                utMs = static_cast<qint64>(sec) * 1000ll;
            }
        } else if (id == 0x000au && size >= 16) {
            int cur = position + 4;
            const int end = position + size;
            while (cur + 4 <= end) {
                const quint16 tag = little16(extra, cur);
                const int tagSize = little16(extra, cur + 2);
                cur += 4;
                if (tagSize > end - cur) break;
                if (tag == 0x0001u && tagSize >= 8) {
                    const quint64 ft = little64(extra, cur);
                    constexpr quint64 kEpochDiff100ns = 116444736000000000ull;
                    if (ft >= kEpochDiff100ns) {
                        ntfsMs = static_cast<qint64>((ft - kEpochDiff100ns) / 10000ull);
                    }
                    break;
                }
                cur += tagSize;
            }
        }
        position += size;
    }
    return ntfsMs >= 0 ? ntfsMs : utMs;
}

QString decodePath(const QByteArray& bytes, quint16 flags)
{
    return textcodec::decodeZipName(bytes, flags);
}

} // namespace

bool readExact(ByteStream& stream, char* dst, qint64 len,
               CancelCallback shouldCancel,
               bool* canceled, QString* error, qint64* gotOut)
{
    qint64 got = 0;
    while (got < len) {
        const qint64 n = stream.read(dst + got, len - got, shouldCancel, canceled, error);
        if (n < 0) return false;
        if (n == 0) break;
        got += n;
    }
    if (gotOut) *gotOut = got;
    return true;
}

FileStream::FileStream(const QString& path)
    : file_(path)
{
}

bool FileStream::open(QString* error)
{
    if (!file_.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开归档文件：") + file_.fileName();
        return false;
    }
    return true;
}

qint64 FileStream::read(char* dst, qint64 maxLen,
                        CancelCallback shouldCancel,
                        bool* canceled, QString* error)
{
    if (shouldCancel && shouldCancel()) {
        if (canceled) *canceled = true;
        return -1;
    }
    const qint64 n = file_.read(dst, maxLen);
    if (n < 0) {
        if (error) *error = text("读取归档文件失败：") + file_.errorString();
        return -1;
    }
    return n;
}

GzipStream::GzipStream(const QString& path)
    : file_(path)
{
}

GzipStream::~GzipStream()
{
    if (initialized_) inflateEnd(&zs_);
}

bool GzipStream::open(QString* error)
{
    if (!file_.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开 GZIP 归档：") + file_.fileName();
        return false;
    }
    std::memset(&zs_, 0, sizeof(zs_));
    if (inflateInit2(&zs_, 16 + MAX_WBITS) != Z_OK) {
        if (error) *error = text("无法初始化 GZIP 解压器。");
        return false;
    }
    initialized_ = true;
    inBuf_.resize(static_cast<int>(kStreamChunk));
    return true;
}

qint64 GzipStream::read(char* dst, qint64 maxLen,
                        CancelCallback shouldCancel,
                        bool* canceled, QString* error)
{
    if (eof_) return 0;
    zs_.next_out = reinterpret_cast<Bytef*>(dst);
    zs_.avail_out = static_cast<uInt>(qMin<qint64>(maxLen, 1024 * 1024));
    while (zs_.avail_out > 0) {
        if (shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return -1;
        }
        if (zs_.avail_in == 0) {
            const qint64 r = file_.read(inBuf_.data(), inBuf_.size());
            if (r < 0) {
                if (error) *error = text("读取 GZIP 文件失败：") + file_.errorString();
                return -1;
            }
            if (r == 0) {
                if (error) *error = text("GZIP 归档数据截断或格式损坏。");
                return -1;
            }
            zs_.next_in = reinterpret_cast<Bytef*>(inBuf_.data());
            zs_.avail_in = static_cast<uInt>(r);
        }
        const uInt before = zs_.avail_out;
        const int rc = inflate(&zs_, Z_NO_FLUSH);
        if (rc == Z_STREAM_END) {
            if (zs_.avail_in < 2 && !file_.atEnd()) {
                const uInt carry = zs_.avail_in;
                if (carry > 0) {
                    std::memmove(inBuf_.data(), zs_.next_in, carry);
                }
                const qint64 r = file_.read(inBuf_.data() + carry, inBuf_.size() - static_cast<int>(carry));
                if (r > 0) {
                    zs_.next_in = reinterpret_cast<Bytef*>(inBuf_.data());
                    zs_.avail_in = carry + static_cast<uInt>(r);
                }
            }
            if (zs_.avail_in >= 2 && zs_.next_in[0] == 0x1f && zs_.next_in[1] == 0x8b) {
                if (inflateReset(&zs_) != Z_OK) {
                    if (error) *error = text("重置多段 GZIP 解压状态失败。");
                    return -1;
                }
                continue;
            }
            eof_ = true;
            break;
        }
        if (rc != Z_OK && rc != Z_BUF_ERROR) {
            if (error) *error = text("GZIP 归档已损坏或不是有效的 GZIP 流。");
            return -1;
        }
        if (zs_.avail_out < before) {
            break;
        }
    }
    return static_cast<qint64>(reinterpret_cast<char*>(zs_.next_out) - dst);
}

PrefixedStream::PrefixedStream(QByteArray prefix, ByteStream* inner)
    : prefix_(std::move(prefix)), inner_(inner)
{
}

qint64 PrefixedStream::read(char* dst, qint64 maxLen,
                            CancelCallback shouldCancel,
                            bool* canceled, QString* error)
{
    if (pos_ < prefix_.size()) {
        const qint64 n = qMin<qint64>(maxLen, prefix_.size() - pos_);
        std::memcpy(dst, prefix_.constData() + pos_, static_cast<std::size_t>(n));
        pos_ += n;
        return n;
    }
    return inner_->read(dst, maxLen, shouldCancel, canceled, error);
}

bool PrefixedStream::finish(QString* error)
{
    return inner_->finish(error);
}

TarPipeStream::TarPipeStream(const QString& archivePath)
    : archivePath_(archivePath)
{
}

TarPipeStream::~TarPipeStream()
{
    if (proc_.state() != QProcess::NotRunning) {
        proc_.kill();
        proc_.waitForFinished(1000);
    }
}

bool TarPipeStream::start(QString* error)
{
    const QString tarExe = findSystemTarExecutable();
    if (tarExe.isEmpty()) {
        if (error) *error = text("未找到系统 tar 归档组件，无法读取 7z / RAR 归档。");
        return false;
    }
    const QString nativePath = QDir::toNativeSeparators(archivePath_);
    proc_.setProgram(tarExe);
    proc_.setArguments({
        QStringLiteral("-cf"), QStringLiteral("-"),
        QStringLiteral("--format=pax"),
        QStringLiteral("@") + nativePath
    });
    proc_.start(QIODevice::ReadOnly);
    if (!proc_.waitForStarted(5000)) {
        if (error) *error = text("无法启动系统归档组件读取：") + archivePath_;
        return false;
    }
    return true;
}

qint64 TarPipeStream::read(char* dst, qint64 maxLen,
                           CancelCallback shouldCancel,
                           bool* canceled, QString* error)
{
    while (true) {
        if (shouldCancel && shouldCancel()) {
            proc_.kill();
            proc_.waitForFinished(1000);
            if (canceled) *canceled = true;
            return -1;
        }
        if (proc_.bytesAvailable() > 0) {
            return proc_.read(dst, maxLen);
        }
        if (proc_.state() == QProcess::NotRunning) {
            if (proc_.bytesAvailable() > 0) {
                return proc_.read(dst, maxLen);
            }
            if (!finishedChecked_) {
                finishedChecked_ = true;
                if (proc_.exitStatus() != QProcess::NormalExit || proc_.exitCode() != 0) {
                    const QByteArray rawErr = proc_.readAllStandardError();
                    const QString detail = textcodec::decodeZipName(rawErr, 0).trimmed();
                    if (error) {
                        *error = text("无法读取归档（可能已损坏、已加密或当前系统归档组件不支持该格式）：")
                            + (detail.isEmpty() ? archivePath_ : detail);
                    }
                    return -1;
                }
            }
            return 0;
        }
        proc_.waitForReadyRead(50);
    }
}

bool TarPipeStream::finish(QString* error)
{
    if (proc_.state() != QProcess::NotRunning) {
        proc_.waitForFinished(3000);
    }
    if (!finishedChecked_) {
        finishedChecked_ = true;
        if (proc_.state() == QProcess::NotRunning
            && (proc_.exitStatus() != QProcess::NormalExit || proc_.exitCode() != 0)) {
            const QByteArray rawErr = proc_.readAllStandardError();
            const QString detail = textcodec::decodeZipName(rawErr, 0).trimmed();
            if (error) {
                *error = text("无法读取归档（可能已损坏、已加密或当前系统归档组件不支持该格式）：")
                    + (detail.isEmpty() ? archivePath_ : detail);
            }
            return false;
        }
    }
    return true;
}

bool readZipEntries(const QString& path,
                    const QString& phase,
                    QVector<ArchiveEntry>* entries,
                    QString* error,
                    CancelCallback shouldCancel,
                    ProgressCallback onProgress,
                    bool* canceled)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = text("无法打开 ZIP 文件：") + path;
        return false;
    }
    DirectoryInfo directory;
    if (!findDirectory(&file, &directory, error)) {
        return false;
    }
    quint64 position = directory.directoryOffset;
    const quint64 directoryEnd = directory.directoryOffset + directory.directorySize;
    ArchiveProgress progress;
    progress.phase = phase;
    progress.entriesTotal = directory.entryCount;
    for (quint64 index = 0; index < directory.entryCount; ++index) {
        if (shouldCancel && shouldCancel()) {
            *canceled = true;
            return false;
        }
        if (position > directoryEnd || directoryEnd - position < 46) {
            *error = text("ZIP 中央目录条目超出声明范围。");
            return false;
        }
        QByteArray fixed;
        if (!readAt(&file, position, 46, &fixed)
            || little32(fixed, 0) != kCentralSignature) {
            *error = text("ZIP 中央目录条目无效。");
            return false;
        }
        const quint16 nameLength = little16(fixed, 28);
        const quint16 extraLength = little16(fixed, 30);
        const quint16 commentLength = little16(fixed, 32);
        QByteArray variable;
        const qint64 variableSize = static_cast<qint64>(nameLength)
            + extraLength + commentLength;
        if (static_cast<quint64>(variableSize) > directoryEnd - position - 46) {
            *error = text("ZIP 中央目录可变字段超出声明范围。");
            return false;
        }
        if (!readAt(&file, position + 46, variableSize, &variable)) {
            *error = text("ZIP 中央目录可变字段读取失败。");
            return false;
        }

        ArchiveEntry entry;
        entry.flags = little16(fixed, 8);
        entry.compressionMethod = little16(fixed, 10);
        entry.dosTimestamp = (static_cast<quint32>(little16(fixed, 14)) << 16)
            | little16(fixed, 12);
        entry.crc32 = little32(fixed, 16);
        const quint32 compressed32 = little32(fixed, 20);
        const quint32 uncompressed32 = little32(fixed, 24);
        const quint16 diskStart = little16(fixed, 34);
        const quint32 offset32 = little32(fixed, 42);
        entry.compressedSize = compressed32;
        entry.uncompressedSize = uncompressed32;
        entry.localHeaderOffset = offset32;
        const QByteArray nameBytes = variable.left(nameLength);
        const QByteArray extra = variable.mid(nameLength, extraLength);
        if (!readZip64Extra(extra,
                            uncompressed32 == 0xffffffffu,
                            compressed32 == 0xffffffffu,
                            offset32 == 0xffffffffu,
                            diskStart == 0xffffu,
                            &entry.uncompressedSize,
                            &entry.compressedSize,
                            &entry.localHeaderOffset,
                            error)) {
            return false;
        }
        if (diskStart != 0 && diskStart != 0xffffu) {
            *error = text("暂不支持跨卷 ZIP 条目。");
            return false;
        }
        entry.path = decodePath(nameBytes, entry.flags);
        entry.path.replace(QLatin1Char('\\'), QLatin1Char('/'));
        entry.directory = entry.path.endsWith(QLatin1Char('/'));
        const qint64 extraMs = readExtraTimestampMs(extra);
        entry.modifiedMs = extraMs >= 0 ? extraMs : dosTimestampToMs(entry.dosTimestamp);
        entries->append(entry);
        position += 46 + static_cast<quint64>(variableSize);
        progress.entriesProcessed = index + 1;
        if (onProgress) {
            onProgress(progress);
        }
    }
    if (position > directory.directoryOffset + directory.directorySize) {
        *error = text("ZIP 中央目录条目超出声明范围。");
        return false;
    }
    return true;
}

bool readZipEntryData(QFile& zipFile,
                      const ArchiveEntry& entry,
                      quint64 maxBytes,
                      QByteArray* plainBytesOut,
                      QString* error)
{
    if (!plainBytesOut) {
        if (error) *error = text("解压输出缓冲区为空。");
        return false;
    }
    plainBytesOut->clear();
    if (entry.directory) {
        if (error) *error = text("所选压缩包条目是目录，无法按文件内容读取。");
        return false;
    }
    if (isEntryEncrypted(entry)) {
        if (error) {
            *error = text("压缩包条目已加密（受密码保护），当前仅支持查看目录与元数据，不支持直接提取内容。");
        }
        return false;
    }
    if (maxBytes > 0 && entry.uncompressedSize > maxBytes) {
        if (error) *error = text("压缩包条目超过安全上限（%1 字节）。").arg(maxBytes);
        return false;
    }
    if (entry.compressionMethod != 0 && entry.compressionMethod != 8) {
        if (error) *error = text("提取压缩包条目失败（不支持的压缩方式）。");
        return false;
    }
    constexpr quint64 kMaxSignedOffset = static_cast<quint64>((std::numeric_limits<qint64>::max)());
    if (entry.localHeaderOffset > kMaxSignedOffset || !zipFile.seek(static_cast<qint64>(entry.localHeaderOffset))) {
        if (error) *error = text("无法定位压缩包条目本地头。");
        return false;
    }
    const QByteArray localHdr = zipFile.read(30);
    if (localHdr.size() != 30 || little32(localHdr, 0) != 0x04034b50u) {
        if (error) *error = text("压缩包本地条目头无效。");
        return false;
    }
    const quint16 nameLen = little16(localHdr, 26);
    const quint16 extraLen = little16(localHdr, 28);
    const quint64 dataOffset = entry.localHeaderOffset + 30ull + static_cast<quint64>(nameLen) + static_cast<quint64>(extraLen);
    if (dataOffset < entry.localHeaderOffset || dataOffset > kMaxSignedOffset
        || !zipFile.seek(static_cast<qint64>(dataOffset))) {
        if (error) *error = text("无法定位压缩包条目数据。");
        return false;
    }
    constexpr quint64 kMaxZlibIn = static_cast<quint64>((std::numeric_limits<uInt>::max)());
    const quint64 compCap = (maxBytes > 0 && maxBytes <= kMaxZlibIn - 1024ull * 1024ull)
        ? (maxBytes + 1024ull * 1024ull) : kMaxZlibIn;
    if (entry.compressedSize > kMaxSignedOffset || entry.compressedSize > compCap) {
        if (error) *error = text("压缩包条目数据大小超出安全上限。");
        return false;
    }
    const QByteArray compData = zipFile.read(static_cast<qint64>(entry.compressedSize));
    if (static_cast<quint64>(compData.size()) != entry.compressedSize) {
        if (error) *error = text("读取压缩包条目数据不完整。");
        return false;
    }
    if (entry.compressionMethod == 0) {
        if (maxBytes > 0 && static_cast<quint64>(compData.size()) > maxBytes) {
            if (error) *error = text("压缩包条目超过安全上限（%1 字节）。").arg(maxBytes);
            return false;
        }
        *plainBytesOut = compData;
    } else if (!(entry.uncompressedSize == 0 && compData.isEmpty())) {
        z_stream zs{};
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
            if (error) *error = text("初始化解压器失败。");
            return false;
        }
        zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(compData.constData()));
        zs.avail_in = static_cast<uInt>(compData.size());
        if (entry.uncompressedSize > 0 && entry.uncompressedSize <= 64ull * 1024ull * 1024ull) {
            plainBytesOut->reserve(static_cast<int>(entry.uncompressedSize));
        }
        QByteArray chunk(65536, Qt::Uninitialized);
        int rc = Z_OK;
        while (rc == Z_OK) {
            zs.next_out = reinterpret_cast<Bytef*>(chunk.data());
            zs.avail_out = static_cast<uInt>(chunk.size());
            rc = inflate(&zs, Z_NO_FLUSH);
            const int produced = chunk.size() - static_cast<int>(zs.avail_out);
            if (produced > 0) {
                const quint64 nextSize = static_cast<quint64>(plainBytesOut->size()) + static_cast<quint64>(produced);
                if (maxBytes > 0 && nextSize > maxBytes) {
                    inflateEnd(&zs);
                    plainBytesOut->clear();
                    if (error) *error = text("压缩包条目超过安全上限（%1 字节）。").arg(maxBytes);
                    return false;
                }
                plainBytesOut->append(chunk.constData(), produced);
            }
        }
        inflateEnd(&zs);
        if (rc != Z_STREAM_END) {
            plainBytesOut->clear();
            if (error) *error = text("提取压缩包条目失败（压缩流已损坏或不受支持）。");
            return false;
        }
    }
    if (entry.crc32 != 0 || !plainBytesOut->isEmpty()) {
        const quint32 actualCrc = static_cast<quint32>(calcCrc32(
            0u, reinterpret_cast<const Bytef*>(plainBytesOut->constData()),
            static_cast<uInt>(plainBytesOut->size())));
        if (actualCrc != entry.crc32) {
            plainBytesOut->clear();
            if (error) *error = text("提取压缩包条目失败（CRC32 校验不匹配，数据已损坏）。");
            return false;
        }
    }
    return true;
}

} // namespace detail

} // namespace archivecompare
