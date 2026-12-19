#include "archivecomparer_internal.h"
#include "textcodec.h"

#include <QFile>

#include <limits>

namespace archivecompare {
namespace detail {

namespace {

const quint32 kEndSignature = 0x06054b50u;
const quint32 kZip64EndSig = 0x06064b50u;
const quint32 kZip64LocatorSig = 0x07064b50u;
const quint32 kCentralSignature = 0x02014b50u;
// Keep metadata-only archive comparison bounded even when the central
// directory advertises a very large number of entries.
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
            // Extended Timestamp (UT): flags bit 0 indicates 4-byte Unix mtime (UTC)
            const unsigned char flags = static_cast<unsigned char>(extra.at(position));
            if ((flags & 0x01u) != 0) {
                const quint32 sec = little32(extra, position + 1);
                utMs = static_cast<qint64>(sec) * 1000ll;
            }
        } else if (id == 0x000au && size >= 16) {
            // NTFS extra field: 4-byte reserved, then TLV tags; tag 0x0001 has Mtime (8B)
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

} // namespace detail
} // namespace archivecompare
