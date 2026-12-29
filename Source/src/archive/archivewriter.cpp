#include "archivewriter.h"
#include "archivewriter_internal.h"

#include "archivecomparer.h"
#include "atomicdocumentwriter.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QSet>
#include <QTemporaryDir>
#include <QTime>

#include <zlib.h>

#include <algorithm>
#include <limits>

namespace archivewriter {

using detail::OutputCentralRecord;
using detail::RawCentralEntry;
using detail::appendLe16;
using detail::appendLe32;
using detail::buildZip64LocalExtra;
using detail::kFlagDataDescriptor;
using detail::kFlagUtf8;
using detail::kSigLocalHeader;
using detail::kZip32Max;
using detail::readLe16;
using detail::readLe32;
using detail::readZipCentralDirectory;
using detail::writeCentralDirectoryAndEocd;

namespace {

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

bool writeLocalHeaderAndData(QIODevice& out,
                             const OutputCentralRecord& rec,
                             const QByteArray& compressedData,
                             QString* error)
{
    const QByteArray extra = buildZip64LocalExtra(rec.uncompressedSize, rec.compressedSize);
    const quint16 verNeeded = extra.isEmpty() ? rec.versionNeeded : std::max<quint16>(rec.versionNeeded, 45);
    QByteArray localHdr;
    localHdr.reserve(30 + rec.rawNameBytes.size() + extra.size());
    appendLe32(&localHdr, kSigLocalHeader);
    appendLe16(&localHdr, verNeeded);
    appendLe16(&localHdr, rec.flags);
    appendLe16(&localHdr, rec.compressionMethod);
    appendLe16(&localHdr, static_cast<quint16>(rec.dosTimestamp & 0xFFFFu));
    appendLe16(&localHdr, static_cast<quint16>((rec.dosTimestamp >> 16) & 0xFFFFu));
    appendLe32(&localHdr, rec.crc32Val);
    appendLe32(&localHdr, extra.isEmpty() ? static_cast<quint32>(rec.compressedSize) : 0xFFFFFFFFu);
    appendLe32(&localHdr, extra.isEmpty() ? static_cast<quint32>(rec.uncompressedSize) : 0xFFFFFFFFu);
    appendLe16(&localHdr, static_cast<quint16>(rec.rawNameBytes.size()));
    appendLe16(&localHdr, static_cast<quint16>(extra.size()));
    localHdr.append(rec.rawNameBytes);
    localHdr.append(extra);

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

    const quint64 newOffset = static_cast<quint64>(out.pos());
    OutputCentralRecord rec;
    rec.rawNameBytes = srcEntry.rawNameBytes;
    rec.rawCommentBytes = srcEntry.rawCommentBytes;
    rec.versionMadeBy = srcEntry.versionMadeBy;
    rec.versionNeeded = srcEntry.versionNeeded;
    rec.flags = static_cast<quint16>(srcEntry.flags & ~kFlagDataDescriptor);
    rec.compressionMethod = srcEntry.compressionMethod;
    rec.dosTimestamp = srcEntry.dosTimestamp;
    rec.crc32Val = srcEntry.crc32Val;
    rec.compressedSize = srcEntry.compressedSize;
    rec.uncompressedSize = srcEntry.uncompressedSize;
    rec.internalAttr = srcEntry.internalAttr;
    rec.externalAttr = srcEntry.externalAttr;
    rec.localHeaderOffset = newOffset;

    const QByteArray extra = buildZip64LocalExtra(rec.uncompressedSize, rec.compressedSize);
    const quint16 verNeeded = extra.isEmpty() ? rec.versionNeeded : std::max<quint16>(rec.versionNeeded, 45);
    QByteArray localHdr;
    localHdr.reserve(30 + rec.rawNameBytes.size() + extra.size());
    appendLe32(&localHdr, kSigLocalHeader);
    appendLe16(&localHdr, verNeeded);
    appendLe16(&localHdr, rec.flags);
    appendLe16(&localHdr, rec.compressionMethod);
    appendLe16(&localHdr, static_cast<quint16>(rec.dosTimestamp & 0xFFFFu));
    appendLe16(&localHdr, static_cast<quint16>((rec.dosTimestamp >> 16) & 0xFFFFu));
    appendLe32(&localHdr, rec.crc32Val);
    appendLe32(&localHdr, extra.isEmpty() ? static_cast<quint32>(rec.compressedSize) : 0xFFFFFFFFu);
    appendLe32(&localHdr, extra.isEmpty() ? static_cast<quint32>(rec.uncompressedSize) : 0xFFFFFFFFu);
    appendLe16(&localHdr, static_cast<quint16>(rec.rawNameBytes.size()));
    appendLe16(&localHdr, static_cast<quint16>(extra.size()));
    localHdr.append(rec.rawNameBytes);
    localHdr.append(extra);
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
    for (const QChar ch : p) {
        const ushort u = ch.unicode();
        if (u < 0x20u || ch == QLatin1Char('*') || ch == QLatin1Char('?')
            || ch == QLatin1Char('"') || ch == QLatin1Char('<')
            || ch == QLatin1Char('>') || ch == QLatin1Char('|')) {
            if (error) *error = QStringLiteral("压缩包条目路径包含控制字符或 Windows 非法路径字符。");
            return false;
        }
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
        if (seg.endsWith(QLatin1Char(' ')) || seg.endsWith(QLatin1Char('.'))) {
            if (error) *error = QStringLiteral("压缩包目录或文件名段不能以空格或点号结尾：") + seg;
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

bool validateDirectoryConflicts(const QVector<QString>& normalizedPaths, QString* error)
{
    QSet<QString> filePaths;
    QSet<QString> dirPrefixes;
    filePaths.reserve(normalizedPaths.size());
    dirPrefixes.reserve(normalizedPaths.size());
    for (const QString& path : normalizedPaths) {
        const bool isDir = path.endsWith(QLatin1Char('/'));
        const QString trimmed = isDir ? path.left(path.size() - 1) : path;
        if (trimmed.isEmpty()) continue;
        const QString lower = trimmed.toLower();
        if (isDir) {
            dirPrefixes.insert(lower);
        } else {
            filePaths.insert(lower);
        }
        qsizetype slash = lower.indexOf(QLatin1Char('/'));
        while (slash > 0) {
            dirPrefixes.insert(lower.left(slash));
            slash = lower.indexOf(QLatin1Char('/'), slash + 1);
        }
    }
    for (const QString& fp : std::as_const(filePaths)) {
        if (dirPrefixes.contains(fp)) {
            if (error) {
                *error = QStringLiteral("压缩包中间目录与同名文件存在路径冲突：") + fp;
            }
            return false;
        }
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
    if (zipExists && !readZipCentralDirectory(zipPath, &existingEntries, error)) {
        return false;
    }

    // Validate final archive tree has no file-vs-intermediate-directory path conflicts
    {
        QVector<QString> finalPaths;
        finalPaths.reserve(existingEntries.size() + puts.size());
        for (const RawCentralEntry& existing : existingEntries) {
            const QString lowerPath = existing.decodedPath.toLower();
            if (putIndexByLower.contains(lowerPath)) continue;
            bool deleted = false;
            for (const PreparedDelete& del : deletes) {
                if (matchesDeleteRule(existing.decodedPath, del.normalizedPath, del.dirPrefix)) {
                    deleted = true;
                    break;
                }
            }
            if (!deleted) finalPaths.append(existing.decodedPath);
        }
        for (const PreparedPut& put : puts) {
            finalPaths.append(put.normalizedPath);
        }
        if (!validateDirectoryConflicts(finalPaths, error)) {
            return false;
        }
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
            const quint64 offset = static_cast<quint64>(out.pos());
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
            rec.crc32Val = crc;
            rec.compressedSize = static_cast<quint64>(compressed.size());
            rec.uncompressedSize = static_cast<quint64>(put.rawPayload.size());
            rec.externalAttr = put.normalizedPath.endsWith(QLatin1Char('/'))
                                   ? ((0040755u << 16) | 0x10u)
                                   : ((0100644u << 16) | 0x20u);
            rec.localHeaderOffset = offset;

            if (!writeLocalHeaderAndData(out, rec, compressed, writerErr)) {
                return false;
            }
            centralRecords.append(std::move(rec));
        }

        // 3. Write Central Directory + EOCD (auto-upgrades to ZIP64 when >65534 entries or >4 GiB)
        if (!writeCentralDirectoryAndEocd(out, centralRecords, writerErr)) {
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
