#include "archivewriter.h"

#include "archivecomparer.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QTemporaryDir>
#include <QTime>

#include <zlib.h>

#include <algorithm>
#include <limits>

namespace archivewriter {

namespace {

constexpr quint32 kSigLocalHeader = 0x04034b50u;
constexpr quint32 kSigCentralDir = 0x02014b50u;
constexpr quint32 kSigEndOfCentralDir = 0x06054b50u;
constexpr quint16 kFlagEncrypted = 0x0001u;
constexpr quint16 kFlagDataDescriptor = 0x0008u;
constexpr quint16 kFlagUtf8 = 0x0800u;
constexpr quint64 kMaxZip32Value = 0xFFFFFFFEull;

quint16 readLe16(const uchar* p)
{
    return static_cast<quint16>(p[0]) | (static_cast<quint16>(p[1]) << 8);
}

quint32 readLe32(const uchar* p)
{
    return static_cast<quint32>(p[0])
           | (static_cast<quint32>(p[1]) << 8)
           | (static_cast<quint32>(p[2]) << 16)
           | (static_cast<quint32>(p[3]) << 24);
}

void appendLe16(QByteArray* out, quint16 v)
{
    out->append(static_cast<char>(v & 0xFFu));
    out->append(static_cast<char>((v >> 8) & 0xFFu));
}

void appendLe32(QByteArray* out, quint32 v)
{
    out->append(static_cast<char>(v & 0xFFu));
    out->append(static_cast<char>((v >> 8) & 0xFFu));
    out->append(static_cast<char>((v >> 16) & 0xFFu));
    out->append(static_cast<char>((v >> 24) & 0xFFu));
}

quint32 dateTimeToDos(const QDateTime& dt)
{
    const QDateTime local = dt.isValid() ? dt.toLocalTime() : QDateTime::currentDateTime();
    const QDate d = local.date();
    const QTime t = local.time();
    const int year = std::clamp(d.year(), 1980, 2107) - 1980;
    const quint16 dosDate = static_cast<quint16>((year << 9) | (d.month() << 5) | d.day());
    const quint16 dosTime = static_cast<quint16>((t.hour() << 11) | (t.minute() << 5) | (t.second() / 2));
    return (static_cast<quint32>(dosDate) << 16) | dosTime;
}

bool deflateRaw(const QByteArray& input, QByteArray* compressedOut)
{
    if (!compressedOut) {
        return false;
    }
    compressedOut->clear();
    if (input.isEmpty()) {
        return true;
    }

    z_stream zs{};
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return false;
    }

    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.constData()));
    zs.avail_in = static_cast<uInt>(input.size());

    QByteArray chunk(65536, Qt::Uninitialized);
    int rc = Z_OK;
    while (rc == Z_OK) {
        zs.next_out = reinterpret_cast<Bytef*>(chunk.data());
        zs.avail_out = static_cast<uInt>(chunk.size());
        rc = deflate(&zs, Z_FINISH);
        const int produced = chunk.size() - static_cast<int>(zs.avail_out);
        if (produced > 0) {
            compressedOut->append(chunk.constData(), produced);
        }
    }
    deflateEnd(&zs);
    return rc == Z_STREAM_END;
}

struct RawCentralEntry {
    QString decodedPath;
    QByteArray rawNameBytes;
    QByteArray rawCommentBytes;
    quint16 versionMadeBy = 20;
    quint16 versionNeeded = 20;
    quint16 flags = 0;
    quint16 compressionMethod = 0;
    quint32 dosTimestamp = 0;
    quint32 crc32 = 0;
    quint32 compressedSize = 0;
    quint32 uncompressedSize = 0;
    quint16 internalAttr = 0;
    quint32 externalAttr = 0;
    quint64 localHeaderOffset = 0;
    bool directory = false;
};

struct OutputCentralRecord {
    QByteArray rawNameBytes;
    QByteArray rawCommentBytes;
    quint16 versionMadeBy = 20;
    quint16 versionNeeded = 20;
    quint16 flags = 0;
    quint16 compressionMethod = 0;
    quint32 dosTimestamp = 0;
    quint32 crc32 = 0;
    quint32 compressedSize = 0;
    quint32 uncompressedSize = 0;
    quint16 internalAttr = 0;
    quint32 externalAttr = 0;
    quint32 localHeaderOffset = 0;
};

bool readExistingCentralDirectory(const QString& zipPath,
                                  QVector<RawCentralEntry>* outEntries,
                                  QString* error)
{
    outEntries->clear();
    QFile file(zipPath);
    if (!file.exists()) {
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("无法打开压缩包进行读取：") + file.errorString();
        }
        return false;
    }

    const qint64 fileSize = file.size();
    if (fileSize == 0) {
        return true;
    }
    if (fileSize < 22) {
        if (error) {
            *error = QStringLiteral("压缩包文件格式无效或已损坏（长度不足）。");
        }
        return false;
    }
    if (static_cast<quint64>(fileSize) > kMaxZip32Value) {
        if (error) {
            *error = QStringLiteral("暂不支持修改超过 4 GB 的 ZIP64 压缩包。");
        }
        return false;
    }

    const qint64 tailSize = std::min<qint64>(fileSize, 65535 + 22);
    if (!file.seek(fileSize - tailSize)) {
        if (error) *error = QStringLiteral("无法定位压缩包目录结尾记录。");
        return false;
    }
    const QByteArray tail = file.read(tailSize);
    int eocdPos = -1;
    for (int i = tail.size() - 22; i >= 0; --i) {
        if (readLe32(reinterpret_cast<const uchar*>(tail.constData() + i)) == kSigEndOfCentralDir) {
            const quint16 commentLen = readLe16(reinterpret_cast<const uchar*>(tail.constData() + i + 20));
            if (i + 22 + commentLen == tail.size()) {
                eocdPos = i;
                break;
            }
        }
    }
    if (eocdPos < 0) {
        if (error) *error = QStringLiteral("压缩包缺少有效的结束目录记录（EOCD）。");
        return false;
    }

    const uchar* eocd = reinterpret_cast<const uchar*>(tail.constData() + eocdPos);
    const quint16 totalEntries = readLe16(eocd + 10);
    const quint32 cdSize = readLe32(eocd + 12);
    const quint32 cdOffset = readLe32(eocd + 16);
    if (totalEntries == 0xFFFFu || cdSize == 0xFFFFFFFFu || cdOffset == 0xFFFFFFFFu) {
        if (error) *error = QStringLiteral("暂不支持修改 ZIP64 扩展格式压缩包。");
        return false;
    }
    if (static_cast<qint64>(cdOffset) + static_cast<qint64>(cdSize) > fileSize) {
        if (error) *error = QStringLiteral("压缩包中央目录越界，已中止修改。");
        return false;
    }
    if (!file.seek(cdOffset)) {
        if (error) *error = QStringLiteral("无法定位压缩包中央目录。");
        return false;
    }
    const QByteArray cdBytes = file.read(cdSize);
    if (cdBytes.size() != static_cast<int>(cdSize)) {
        if (error) *error = QStringLiteral("读取压缩包中央目录失败。");
        return false;
    }

    int cursor = 0;
    for (quint16 idx = 0; idx < totalEntries; ++idx) {
        if (cursor + 46 > cdBytes.size()) {
            if (error) *error = QStringLiteral("压缩包中央目录条目截断。");
            return false;
        }
        const uchar* hdr = reinterpret_cast<const uchar*>(cdBytes.constData() + cursor);
        if (readLe32(hdr) != kSigCentralDir) {
            if (error) *error = QStringLiteral("压缩包中央目录签名无效。");
            return false;
        }
        RawCentralEntry entry;
        entry.versionMadeBy = readLe16(hdr + 4);
        entry.versionNeeded = readLe16(hdr + 6);
        entry.flags = readLe16(hdr + 8);
        entry.compressionMethod = readLe16(hdr + 10);
        entry.dosTimestamp = (static_cast<quint32>(readLe16(hdr + 14)) << 16) | readLe16(hdr + 12);
        entry.crc32 = readLe32(hdr + 16);
        entry.compressedSize = readLe32(hdr + 20);
        entry.uncompressedSize = readLe32(hdr + 24);
        const quint16 nameLen = readLe16(hdr + 28);
        const quint16 extraLen = readLe16(hdr + 30);
        const quint16 commentLen = readLe16(hdr + 32);
        entry.internalAttr = readLe16(hdr + 36);
        entry.externalAttr = readLe32(hdr + 38);
        entry.localHeaderOffset = readLe32(hdr + 42);

        if ((entry.flags & kFlagEncrypted) != 0) {
            if (error) {
                *error = QStringLiteral("暂不支持修改加密压缩包，已取消写入以保护原文件。");
            }
            return false;
        }
        if (entry.compressedSize == 0xFFFFFFFFu || entry.uncompressedSize == 0xFFFFFFFFu
            || entry.localHeaderOffset == 0xFFFFFFFFu) {
            if (error) {
                *error = QStringLiteral("暂不支持修改包含 ZIP64 扩展条目的压缩包。");
            }
            return false;
        }
        if (cursor + 46 + nameLen + extraLen + commentLen > cdBytes.size()) {
            if (error) *error = QStringLiteral("压缩包中央目录长度异常。");
            return false;
        }
        entry.rawNameBytes = cdBytes.mid(cursor + 46, nameLen);
        entry.rawCommentBytes = cdBytes.mid(cursor + 46 + nameLen + extraLen, commentLen);
        entry.decodedPath = textcodec::decodeZipName(entry.rawNameBytes, entry.flags);
        entry.decodedPath.replace(QLatin1Char('\\'), QLatin1Char('/'));
        entry.directory = entry.decodedPath.endsWith(QLatin1Char('/'));
        outEntries->append(std::move(entry));
        cursor += 46 + nameLen + extraLen + commentLen;
    }
    return true;
}

bool writeLocalHeaderAndData(QIODevice& out,
                             const OutputCentralRecord& rec,
                             const QByteArray& compressedData,
                             QString* error)
{
    QByteArray localHdr;
    localHdr.reserve(30 + rec.rawNameBytes.size());
    appendLe32(&localHdr, kSigLocalHeader);
    appendLe16(&localHdr, rec.versionNeeded);
    appendLe16(&localHdr, rec.flags);
    appendLe16(&localHdr, rec.compressionMethod);
    appendLe16(&localHdr, static_cast<quint16>(rec.dosTimestamp & 0xFFFFu));
    appendLe16(&localHdr, static_cast<quint16>((rec.dosTimestamp >> 16) & 0xFFFFu));
    appendLe32(&localHdr, rec.crc32);
    appendLe32(&localHdr, rec.compressedSize);
    appendLe32(&localHdr, rec.uncompressedSize);
    appendLe16(&localHdr, static_cast<quint16>(rec.rawNameBytes.size()));
    appendLe16(&localHdr, 0);
    localHdr.append(rec.rawNameBytes);

    if (out.write(localHdr) != localHdr.size()
        || (!compressedData.isEmpty() && out.write(compressedData) != compressedData.size())) {
        if (error) *error = QStringLiteral("写入压缩包条目数据时发生磁盘错误。");
        return false;
    }
    return true;
}

bool streamPassthroughEntry(QFile& sourceZip,
                            const RawCentralEntry& srcEntry,
                            QIODevice& out,
                            OutputCentralRecord* outRec,
                            QString* error)
{
    if (!sourceZip.seek(static_cast<qint64>(srcEntry.localHeaderOffset))) {
        if (error) *error = QStringLiteral("无法定位原压缩包条目位置：") + srcEntry.decodedPath;
        return false;
    }
    const QByteArray fixedLocal = sourceZip.read(30);
    if (fixedLocal.size() != 30
        || readLe32(reinterpret_cast<const uchar*>(fixedLocal.constData())) != kSigLocalHeader) {
        if (error) *error = QStringLiteral("原压缩包本地条目头无效：") + srcEntry.decodedPath;
        return false;
    }
    const quint16 localNameLen = readLe16(reinterpret_cast<const uchar*>(fixedLocal.constData() + 26));
    const quint16 localExtraLen = readLe16(reinterpret_cast<const uchar*>(fixedLocal.constData() + 28));
    if (!sourceZip.seek(static_cast<qint64>(srcEntry.localHeaderOffset) + 30 + localNameLen + localExtraLen)) {
        if (error) *error = QStringLiteral("无法跳过原压缩包本地头：") + srcEntry.decodedPath;
        return false;
    }

    const qint64 newOffset = out.pos();
    if (static_cast<quint64>(newOffset) > kMaxZip32Value) {
        if (error) *error = QStringLiteral("写入后压缩包体积超过 ZIP32 上限（4 GB）。");
        return false;
    }

    OutputCentralRecord rec;
    rec.rawNameBytes = srcEntry.rawNameBytes;
    rec.rawCommentBytes = srcEntry.rawCommentBytes;
    rec.versionMadeBy = srcEntry.versionMadeBy;
    rec.versionNeeded = srcEntry.versionNeeded;
    rec.flags = static_cast<quint16>(srcEntry.flags & ~kFlagDataDescriptor);
    rec.compressionMethod = srcEntry.compressionMethod;
    rec.dosTimestamp = srcEntry.dosTimestamp;
    rec.crc32 = srcEntry.crc32;
    rec.compressedSize = srcEntry.compressedSize;
    rec.uncompressedSize = srcEntry.uncompressedSize;
    rec.internalAttr = srcEntry.internalAttr;
    rec.externalAttr = srcEntry.externalAttr;
    rec.localHeaderOffset = static_cast<quint32>(newOffset);

    QByteArray localHdr;
    localHdr.reserve(30 + rec.rawNameBytes.size());
    appendLe32(&localHdr, kSigLocalHeader);
    appendLe16(&localHdr, rec.versionNeeded);
    appendLe16(&localHdr, rec.flags);
    appendLe16(&localHdr, rec.compressionMethod);
    appendLe16(&localHdr, static_cast<quint16>(rec.dosTimestamp & 0xFFFFu));
    appendLe16(&localHdr, static_cast<quint16>((rec.dosTimestamp >> 16) & 0xFFFFu));
    appendLe32(&localHdr, rec.crc32);
    appendLe32(&localHdr, rec.compressedSize);
    appendLe32(&localHdr, rec.uncompressedSize);
    appendLe16(&localHdr, static_cast<quint16>(rec.rawNameBytes.size()));
    appendLe16(&localHdr, 0);
    localHdr.append(rec.rawNameBytes);
    if (out.write(localHdr) != localHdr.size()) {
        if (error) *error = QStringLiteral("写入透传条目头失败。");
        return false;
    }

    quint64 remaining = srcEntry.compressedSize;
    QByteArray buf(128 * 1024, Qt::Uninitialized);
    while (remaining > 0) {
        const qint64 want = static_cast<qint64>(std::min<quint64>(remaining, static_cast<quint64>(buf.size())));
        const qint64 got = sourceZip.read(buf.data(), want);
        if (got <= 0) {
            if (error) *error = QStringLiteral("读取原压缩包条目数据中断：") + srcEntry.decodedPath;
            return false;
        }
        if (out.write(buf.constData(), got) != got) {
            if (error) *error = QStringLiteral("写入透传条目数据失败。");
            return false;
        }
        remaining -= static_cast<quint64>(got);
    }

    *outRec = std::move(rec);
    return true;
}

bool matchesDeleteRule(const QString& entryPath, const QString& deleteTarget, bool dirPrefix)
{
    if (entryPath.compare(deleteTarget, Qt::CaseInsensitive) == 0) {
        return true;
    }
    if (dirPrefix) {
        QString prefix = deleteTarget;
        if (!prefix.endsWith(QLatin1Char('/'))) {
            prefix.append(QLatin1Char('/'));
        }
        return entryPath.startsWith(prefix, Qt::CaseInsensitive);
    }
    return false;
}

} // namespace

namespace detail {
bool isTarArchivePath(const QString& archivePath);
bool modifyTarArchive(const QString& archivePath,
                      const QVector<WriteOperation>& operations,
                      QString* error);
} // namespace detail

bool isWritableArchivePath(const QString& archivePath)
{
    const QString lower = archivePath.trimmed().toLower();
    return lower.endsWith(QStringLiteral(".zip")) || detail::isTarArchivePath(lower);
}

bool validateEntryPath(const QString& rawPath, QString* normalizedOut, QString* error)
{
    QString p = rawPath.trimmed();
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (p.startsWith(QLatin1Char('/'))) {
        p.remove(0, 1);
    }
    if (p.isEmpty()) {
        if (error) *error = QStringLiteral("压缩包条目路径不能为空。");
        return false;
    }
    if (p.contains(QLatin1Char(':')) || p.contains(QChar(0))) {
        if (error) *error = QStringLiteral("压缩包条目路径包含非法字符或驱动器盘符。");
        return false;
    }
    const QStringList parts = p.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        if (error) *error = QStringLiteral("压缩包条目路径无效。");
        return false;
    }
    for (const QString& seg : parts) {
        if (seg == QLatin1String("..") || seg == QLatin1String(".")) {
            if (error) *error = QStringLiteral("出于安全限制，拒绝包含“..”或“.”的压缩包路径。");
            return false;
        }
    }
    QString clean = parts.join(QLatin1Char('/'));
    if (p.endsWith(QLatin1Char('/'))) {
        clean.append(QLatin1Char('/'));
    }
    if (normalizedOut) {
        *normalizedOut = clean;
    }
    return true;
}

bool modifyArchive(const QString& zipPath,
                   const QVector<WriteOperation>& operations,
                   QString* error)
{
    if (zipPath.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("目标压缩包路径不能为空。");
        return false;
    }
    if (detail::isTarArchivePath(zipPath)) {
        return detail::modifyTarArchive(zipPath, operations, error);
    }
    if (operations.isEmpty()) {
        return true;
    }

    struct PreparedPut {
        QString normalizedPath;
        QByteArray rawPayload;
        QDateTime modifiedUtc;
    };
    struct PreparedDelete {
        QString normalizedPath;
        bool dirPrefix = false;
    };

    QVector<PreparedPut> puts;
    QVector<PreparedDelete> deletes;
    QHash<QString, int> putIndexByLower;

    for (const WriteOperation& op : operations) {
        QString normPath;
        if (!validateEntryPath(op.entryPath, &normPath, error)) {
            return false;
        }
        if (op.kind == WriteOperation::DeletePath) {
            deletes.append({normPath, op.deleteDirectoryPrefix || normPath.endsWith(QLatin1Char('/'))});
            continue;
        }
        PreparedPut put;
        put.normalizedPath = normPath;
        if (op.kind == WriteOperation::PutFile) {
            QFileInfo srcInfo(op.localSourcePath);
            if (!srcInfo.exists() || !srcInfo.isFile()) {
                if (error) *error = QStringLiteral("待写入的本地源文件不存在：") + op.localSourcePath;
                return false;
            }
            constexpr qint64 kMaxArchiveWriteEntryBytes = 256ll * 1024ll * 1024ll;
            QString readErr;
            if (!atomicwriter::readBoundedFile(op.localSourcePath, kMaxArchiveWriteEntryBytes,
                                               &put.rawPayload, &readErr)) {
                if (error) *error = QStringLiteral("无法读取本地源文件：") + readErr;
                return false;
            }
            put.modifiedUtc = op.modifiedUtc.isValid() ? op.modifiedUtc : srcInfo.lastModified().toUTC();
        } else {
            put.rawPayload = op.payload;
            put.modifiedUtc = op.modifiedUtc.isValid() ? op.modifiedUtc : QDateTime::currentDateTimeUtc();
        }
        const QString key = normPath.toLower();
        if (putIndexByLower.contains(key)) {
            puts[putIndexByLower.value(key)] = std::move(put);
        } else {
            putIndexByLower.insert(key, puts.size());
            puts.append(std::move(put));
        }
    }

    const bool zipExists = QFileInfo::exists(zipPath);
    atomicwriter::FileSnapshot snapshot;
    if (zipExists) {
        if (!atomicwriter::captureSnapshot(zipPath, &snapshot, error)) {
            return false;
        }
    }

    QVector<RawCentralEntry> existingEntries;
    if (zipExists && !readExistingCentralDirectory(zipPath, &existingEntries, error)) {
        return false;
    }

    QFile sourceFile(zipPath);
    if (zipExists && !existingEntries.isEmpty() && !sourceFile.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法打开原压缩包进行流式复制：") + sourceFile.errorString();
        return false;
    }

    const atomicwriter::StreamWriter writer = [&](QIODevice& out, QString* writerErr) -> bool {
        QVector<OutputCentralRecord> centralRecords;
        centralRecords.reserve(existingEntries.size() + puts.size());

        // 1. Passthrough untouched entries with zero recompression
        for (const RawCentralEntry& existing : existingEntries) {
            const QString lowerPath = existing.decodedPath.toLower();
            if (putIndexByLower.contains(lowerPath)) {
                continue;
            }
            bool deleted = false;
            for (const PreparedDelete& del : deletes) {
                if (matchesDeleteRule(existing.decodedPath, del.normalizedPath, del.dirPrefix)) {
                    deleted = true;
                    break;
                }
            }
            if (deleted) {
                continue;
            }
            OutputCentralRecord rec;
            if (!streamPassthroughEntry(sourceFile, existing, out, &rec, writerErr)) {
                return false;
            }
            centralRecords.append(std::move(rec));
        }

        // 2. Write new / replaced entries
        for (const PreparedPut& put : puts) {
            const qint64 offset = out.pos();
            if (static_cast<quint64>(offset) > kMaxZip32Value) {
                if (writerErr) *writerErr = QStringLiteral("写入后压缩包体积超过 ZIP32 上限（4 GB）。");
                return false;
            }
            QByteArray compressed;
            quint16 method = 0;
            if (!put.rawPayload.isEmpty() && deflateRaw(put.rawPayload, &compressed)
                && compressed.size() < put.rawPayload.size()) {
                method = 8;
            } else {
                compressed = put.rawPayload;
                method = 0;
            }
            const quint32 crc = put.rawPayload.isEmpty()
                                    ? 0u
                                    : static_cast<quint32>(::crc32(
                                          0L,
                                          reinterpret_cast<const Bytef*>(put.rawPayload.constData()),
                                          static_cast<uInt>(put.rawPayload.size())));

            OutputCentralRecord rec;
            rec.rawNameBytes = put.normalizedPath.toUtf8();
            rec.versionMadeBy = 0x0314u;
            rec.versionNeeded = 20;
            rec.flags = kFlagUtf8;
            rec.compressionMethod = method;
            rec.dosTimestamp = dateTimeToDos(put.modifiedUtc);
            rec.crc32 = crc;
            rec.compressedSize = static_cast<quint32>(compressed.size());
            rec.uncompressedSize = static_cast<quint32>(put.rawPayload.size());
            rec.externalAttr = put.normalizedPath.endsWith(QLatin1Char('/'))
                                   ? ((0040755u << 16) | 0x10u)
                                   : ((0100644u << 16) | 0x20u);
            rec.localHeaderOffset = static_cast<quint32>(offset);

            if (!writeLocalHeaderAndData(out, rec, compressed, writerErr)) {
                return false;
            }
            centralRecords.append(std::move(rec));
        }

        if (centralRecords.size() >= 0xFFFF) {
            if (writerErr) *writerErr = QStringLiteral("压缩包条目数超过 ZIP32 上限（65534）。");
            return false;
        }

        // 3. Write Central Directory
        const qint64 cdOffset = out.pos();
        if (static_cast<quint64>(cdOffset) > kMaxZip32Value) {
            if (writerErr) *writerErr = QStringLiteral("中央目录偏移超出 ZIP32 上限。");
            return false;
        }
        for (const OutputCentralRecord& rec : centralRecords) {
            QByteArray cd;
            cd.reserve(46 + rec.rawNameBytes.size() + rec.rawCommentBytes.size());
            appendLe32(&cd, kSigCentralDir);
            appendLe16(&cd, rec.versionMadeBy);
            appendLe16(&cd, rec.versionNeeded);
            appendLe16(&cd, rec.flags);
            appendLe16(&cd, rec.compressionMethod);
            appendLe16(&cd, static_cast<quint16>(rec.dosTimestamp & 0xFFFFu));
            appendLe16(&cd, static_cast<quint16>((rec.dosTimestamp >> 16) & 0xFFFFu));
            appendLe32(&cd, rec.crc32);
            appendLe32(&cd, rec.compressedSize);
            appendLe32(&cd, rec.uncompressedSize);
            appendLe16(&cd, static_cast<quint16>(rec.rawNameBytes.size()));
            appendLe16(&cd, 0);
            appendLe16(&cd, static_cast<quint16>(rec.rawCommentBytes.size()));
            appendLe16(&cd, 0);
            appendLe16(&cd, rec.internalAttr);
            appendLe32(&cd, rec.externalAttr);
            appendLe32(&cd, rec.localHeaderOffset);
            cd.append(rec.rawNameBytes);
            cd.append(rec.rawCommentBytes);
            if (out.write(cd) != cd.size()) {
                if (writerErr) *writerErr = QStringLiteral("写入压缩包中央目录失败。");
                return false;
            }
        }
        const qint64 cdSize = out.pos() - cdOffset;

        // 4. Write End of Central Directory (EOCD)
        QByteArray eocd;
        eocd.reserve(22);
        appendLe32(&eocd, kSigEndOfCentralDir);
        appendLe16(&eocd, 0);
        appendLe16(&eocd, 0);
        appendLe16(&eocd, static_cast<quint16>(centralRecords.size()));
        appendLe16(&eocd, static_cast<quint16>(centralRecords.size()));
        appendLe32(&eocd, static_cast<quint32>(cdSize));
        appendLe32(&eocd, static_cast<quint32>(cdOffset));
        appendLe16(&eocd, 0);
        if (out.write(eocd) != eocd.size()) {
            if (writerErr) *writerErr = QStringLiteral("写入压缩包结束记录失败。");
            return false;
        }
        // Release Windows read handle before atomicwriter commits temp file over zipPath
        if (sourceFile.isOpen()) {
            sourceFile.close();
        }
        return true;
    };

    const bool ok = atomicwriter::writeStream(
        zipPath, writer, zipExists ? &snapshot : nullptr, error);
    if (sourceFile.isOpen()) {
        sourceFile.close();
    }
    return ok;
}

bool addLocalFileToArchive(const QString& zipPath,
                           const QString& localFilePath,
                           const QString& archiveEntryPath,
                           QString* error)
{
    WriteOperation op;
    op.kind = WriteOperation::PutFile;
    op.localSourcePath = localFilePath;
    op.entryPath = archiveEntryPath.isEmpty() ? QFileInfo(localFilePath).fileName() : archiveEntryPath;
    return modifyArchive(zipPath, {op}, error);
}

bool deleteEntryFromArchive(const QString& zipPath,
                            const QString& entryPath,
                            bool isDirectory,
                            QString* error)
{
    WriteOperation op;
    op.kind = WriteOperation::DeletePath;
    op.entryPath = entryPath;
    op.deleteDirectoryPrefix = isDirectory;
    return modifyArchive(zipPath, {op}, error);
}

bool copyEntryBetweenArchives(const QString& sourceZipPath,
                              const QString& sourceEntryPath,
                              const QString& destZipPath,
                              const QString& destEntryPath,
                              QString* error)
{
    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        if (error) *error = QStringLiteral("无法创建临时解压目录。");
        return false;
    }
    const QString extracted = tempDir.filePath(QStringLiteral("entry.bin"));
    constexpr quint64 kMaxCopyBytes = 512ull * 1024ull * 1024ull;
    if (!archivecompare::extractEntry(sourceZipPath, sourceEntryPath, extracted, kMaxCopyBytes, error)) {
        return false;
    }
    const QString targetPath = destEntryPath.isEmpty() ? sourceEntryPath : destEntryPath;
    return addLocalFileToArchive(destZipPath, extracted, targetPath, error);
}

} // namespace archivewriter
