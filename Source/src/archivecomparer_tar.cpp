#include "archivecomparer_internal.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimeZone>

#include <cstring>
#include <limits>
#include <utility>

namespace archivecompare {
namespace detail {

namespace {

quint32 unixToDosTime(qint64 secs)
{
    if (secs <= 0) return 0;
    const QDateTime dt = QDateTime::fromSecsSinceEpoch(secs, QTimeZone::systemTimeZone());
    if (!dt.isValid()) return 0;
    const QDate d = dt.date();
    const QTime t = dt.time();
    if (d.year() < 1980 || d.year() > 2107) return 0;
    const quint16 dosDate = static_cast<quint16>(((d.year() - 1980) << 9) | (d.month() << 5) | d.day());
    const quint16 dosTime = static_cast<quint16>((t.hour() << 11) | (t.minute() << 5) | (t.second() / 2));
    return (static_cast<quint32>(dosDate) << 16) | dosTime;
}

bool isZeroBlock(const char* block)
{
    for (int i = 0; i < 512; ++i) {
        if (block[i] != 0) return false;
    }
    return true;
}

bool parseTarOctal(const char* field, int len, quint64* out)
{
    if (!out || len <= 0) return false;
    if ((static_cast<unsigned char>(field[0]) & 0x80u) != 0) {
        if (static_cast<unsigned char>(field[0]) != 0x80u) {
            return false;
        }
        quint64 val = 0;
        for (int i = 1; i < len; ++i) {
            const unsigned char byte = static_cast<unsigned char>(field[i]);
            if (val > ((std::numeric_limits<quint64>::max)() >> 8)) {
                return false;
            }
            val = (val << 8) | byte;
        }
        *out = val;
        return true;
    }
    int i = 0;
    while (i < len && (field[i] == ' ' || field[i] == '\0')) ++i;
    quint64 val = 0;
    bool hasDigit = false;
    while (i < len && field[i] >= '0' && field[i] <= '7') {
        hasDigit = true;
        val = (val << 3) | static_cast<quint64>(field[i] - '0');
        ++i;
    }
    if (!hasDigit) {
        *out = 0;
        return true;
    }
    *out = val;
    return true;
}

void parsePaxRecords(const QByteArray& payload,
                     QString* pathOut,
                     quint64* sizeOut,
                     bool* hasSize,
                     qint64* mtimeOut,
                     bool* hasMtime)
{
    int pos = 0;
    const int total = payload.size();
    while (pos < total) {
        const int sp = payload.indexOf(' ', pos);
        if (sp <= pos) break;
        bool ok = false;
        const int recLen = payload.mid(pos, sp - pos).toInt(&ok);
        if (!ok || recLen <= 0 || pos + recLen > total) break;
        const QByteArray body = payload.mid(sp + 1, pos + recLen - (sp + 1));
        QByteArray trimmed = body;
        if (trimmed.endsWith('\n')) trimmed.chop(1);
        const int eq = trimmed.indexOf('=');
        if (eq > 0) {
            const QByteArray key = trimmed.left(eq);
            const QByteArray val = trimmed.mid(eq + 1);
            if (key == "path") {
                *pathOut = QString::fromUtf8(val);
            } else if (key == "size") {
                bool sizeOk = false;
                const quint64 v = val.toULongLong(&sizeOk);
                if (sizeOk) { *sizeOut = v; *hasSize = true; }
            } else if (key == "mtime") {
                const int dot = val.indexOf('.');
                const QByteArray secPart = dot >= 0 ? val.left(dot) : val;
                bool mOk = false;
                const qint64 sec = secPart.toLongLong(&mOk);
                if (mOk) { *mtimeOut = sec; *hasMtime = true; }
            }
        }
        pos += recLen;
    }
}

} // namespace

bool isValidTarHeader(const char* block)
{
    if (isZeroBlock(block)) return false;
    quint64 stored = 0;
    bool hasDigit = false;
    for (int i = 148; i < 156; ++i) {
        if (block[i] >= '0' && block[i] <= '7') {
            hasDigit = true;
            stored = (stored << 3) | static_cast<quint64>(block[i] - '0');
        }
    }
    if (!hasDigit) return false;
    quint64 unsignedSum = 0;
    qint64 signedSum = 0;
    for (int i = 0; i < 512; ++i) {
        const unsigned char u = (i >= 148 && i < 156) ? ' ' : static_cast<unsigned char>(block[i]);
        const signed char s = (i >= 148 && i < 156) ? ' ' : static_cast<signed char>(block[i]);
        unsignedSum += u;
        signedSum += s;
    }
    return stored == unsignedSum || (signedSum >= 0 && stored == static_cast<quint64>(signedSum));
}

ArchiveKind detectArchiveKind(const QString& path)
{
    QFile file(path);
    QByteArray head;
    if (file.open(QIODevice::ReadOnly)) {
        head = file.read(512);
    }
    if (head.size() >= 4) {
        const unsigned char b0 = static_cast<unsigned char>(head[0]);
        const unsigned char b1 = static_cast<unsigned char>(head[1]);
        const unsigned char b2 = static_cast<unsigned char>(head[2]);
        const unsigned char b3 = static_cast<unsigned char>(head[3]);
        if (b0 == 0x50 && b1 == 0x4b && ((b2 == 0x03 && b3 == 0x04)
            || (b2 == 0x05 && b3 == 0x06) || (b2 == 0x07 && b3 == 0x08))) {
            return ArchiveKind::Zip;
        }
        if (b0 == 0x1f && b1 == 0x8b) {
            return ArchiveKind::Gzip;
        }
        if (head.size() >= 6 && b0 == 0x37 && b1 == 0x7a && b2 == 0xbc && b3 == 0xaf
            && static_cast<unsigned char>(head[4]) == 0x27
            && static_cast<unsigned char>(head[5]) == 0x1c) {
            return ArchiveKind::External;
        }
        if (head.size() >= 6 && head.startsWith("Rar!\x1a\x07")) {
            return ArchiveKind::External;
        }
    }
    const QString lower = QFileInfo(path).fileName().toLower();
    if (lower.endsWith(QLatin1String(".7z")) || lower.endsWith(QLatin1String(".rar"))
        || lower.endsWith(QLatin1String(".tar.bz2")) || lower.endsWith(QLatin1String(".tbz2"))
        || lower.endsWith(QLatin1String(".tar.xz")) || lower.endsWith(QLatin1String(".txz"))
        || lower.endsWith(QLatin1String(".tar.zst"))) {
        return ArchiveKind::External;
    }
    if (lower.endsWith(QLatin1String(".tar.gz")) || lower.endsWith(QLatin1String(".tgz"))
        || lower.endsWith(QLatin1String(".gz"))) {
        return ArchiveKind::Gzip;
    }
    if (lower.endsWith(QLatin1String(".tar"))
        || (head.size() == 512 && isValidTarHeader(head.constData()))) {
        return ArchiveKind::Tar;
    }
    return ArchiveKind::Zip;
}

QString readGzipOriginalName(const QString& path)
{
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray head = file.read(1024);
        if (head.size() >= 10 && static_cast<unsigned char>(head[0]) == 0x1f
            && static_cast<unsigned char>(head[1]) == 0x8b) {
            const unsigned char flg = static_cast<unsigned char>(head[3]);
            int pos = 10;
            if ((flg & 0x04u) != 0 && pos + 2 <= head.size()) {
                const int xlen = static_cast<unsigned char>(head[pos])
                    | (static_cast<unsigned char>(head[pos + 1]) << 8);
                pos += 2 + xlen;
            }
            if ((flg & 0x08u) != 0 && pos < head.size()) {
                const int nul = head.indexOf('\0', pos);
                if (nul > pos) {
                    const QString name = textcodec::decodeZipName(head.mid(pos, nul - pos), 0).trimmed();
                    if (!name.isEmpty()) return QFileInfo(name).fileName();
                }
            }
        }
    }
    QString base = QFileInfo(path).fileName();
    if (base.endsWith(QLatin1String(".gz"), Qt::CaseInsensitive) && base.size() > 3) {
        base.chop(3);
    }
    return base;
}

QString normalizeTarPath(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (path.startsWith(QLatin1String("./"))) {
        path.remove(0, 2);
    }
    while (path.startsWith(QLatin1Char('/'))) {
        path.remove(0, 1);
    }
    return path;
}

bool readTarStreamEntries(ByteStream& stream,
                          const QString& phase,
                          QVector<ArchiveEntry>* entries,
                          QString* error,
                          CancelCallback shouldCancel,
                          ProgressCallback onProgress,
                          bool* canceled)
{
    char header[512];
    QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
    QString nextLongPath;
    QString nextPaxPath;
    quint64 nextPaxSize = 0;
    bool hasPaxSize = false;
    qint64 nextPaxMtime = 0;
    bool hasPaxMtime = false;
    bool sawAnyBlock = false;
    quint64 count = 0;

    ArchiveProgress progress;
    progress.phase = phase;

    while (true) {
        qint64 got = 0;
        if (!readExact(stream, header, 512, shouldCancel, canceled, error, &got)) {
            return false;
        }
        if (got == 0) break;
        if (got < 512) {
            if (!sawAnyBlock) {
                *error = text("归档内容为空或头部不足 512 字节。");
                return false;
            }
            break;
        }
        if (isZeroBlock(header)) {
            break;
        }
        if (!isValidTarHeader(header)) {
            *error = text("归档 TAR 头校验失败，文件可能已损坏。");
            return false;
        }
        sawAnyBlock = true;

        quint64 size = 0;
        quint64 mtime = 0;
        if (!parseTarOctal(header + 124, 12, &size)) {
            *error = text("TAR 条目大小超出有效范围。");
            return false;
        }
        parseTarOctal(header + 136, 12, &mtime);
        if (size > (std::numeric_limits<quint64>::max)() - 511ull) {
            *error = text("TAR 条目大小超出有效范围。");
            return false;
        }
        const char typeFlag = header[156];
        const quint64 paddedSize = ((size + 511ull) / 512ull) * 512ull;

        if (typeFlag == 'L' || typeFlag == 'x' || typeFlag == 'g') {
            if (size > 4ull * 1024ull * 1024ull) {
                *error = text("归档扩展元数据头超过 4 MiB 安全上限。");
                return false;
            }
            QByteArray meta(static_cast<int>(size), Qt::Uninitialized);
            qint64 metaGot = 0;
            if (size > 0 && (!readExact(stream, meta.data(), static_cast<qint64>(size),
                                        shouldCancel, canceled, error, &metaGot)
                             || static_cast<quint64>(metaGot) != size)) {
                if (error->isEmpty()) *error = text("归档扩展元数据被截断。");
                return false;
            }
            const qint64 pad = static_cast<qint64>(paddedSize - size);
            if (pad > 0) {
                char padBuf[512];
                qint64 padGot = 0;
                if (!readExact(stream, padBuf, pad, shouldCancel, canceled, error, &padGot)) {
                    return false;
                }
            }
            if (typeFlag == 'L') {
                while (meta.endsWith('\0')) meta.chop(1);
                nextLongPath = textcodec::decodeZipName(meta, 0);
            } else if (typeFlag == 'x') {
                parsePaxRecords(meta, &nextPaxPath, &nextPaxSize, &hasPaxSize,
                                &nextPaxMtime, &hasPaxMtime);
            }
            continue;
        }

        if (hasPaxSize) size = nextPaxSize;
        if (hasPaxMtime) mtime = static_cast<quint64>(qMax<qint64>(0, nextPaxMtime));
        if (size > (std::numeric_limits<quint64>::max)() - 511ull) {
            *error = text("TAR 条目大小超出有效范围。");
            return false;
        }
        const quint64 effectivePadded = ((size + 511ull) / 512ull) * 512ull;

        QString entryPath;
        if (!nextPaxPath.isEmpty()) {
            entryPath = nextPaxPath;
        } else if (!nextLongPath.isEmpty()) {
            entryPath = nextLongPath;
        } else {
            const int nameLen = static_cast<int>(strnlen(header, 100));
            const QByteArray rawName(header, nameLen);
            QByteArray fullRaw = rawName;
            if (std::memcmp(header + 257, "ustar", 5) == 0) {
                const int prefLen = static_cast<int>(strnlen(header + 345, 155));
                if (prefLen > 0) {
                    fullRaw = QByteArray(header + 345, prefLen) + '/' + rawName;
                }
            }
            entryPath = textcodec::decodeZipName(fullRaw, 0);
        }
        nextLongPath.clear();
        nextPaxPath.clear();
        hasPaxSize = false;
        hasPaxMtime = false;

        entryPath = normalizeTarPath(entryPath);
        const bool isDir = (typeFlag == '5') || entryPath.endsWith(QLatin1Char('/'));
        if (isDir && !entryPath.isEmpty() && !entryPath.endsWith(QLatin1Char('/'))) {
            entryPath.append(QLatin1Char('/'));
        }

        uLong crc = calcCrc32(0L, Z_NULL, 0);
        quint64 remaining = size;
        while (remaining > 0) {
            const qint64 want = static_cast<qint64>(qMin<quint64>(remaining, static_cast<quint64>(ioBuf.size())));
            qint64 chunkGot = 0;
            if (!readExact(stream, ioBuf.data(), want, shouldCancel, canceled, error, &chunkGot)
                || chunkGot != want) {
                if (error->isEmpty() && (!canceled || !*canceled)) {
                    *error = text("归档条目数据不完整或已被截断。");
                }
                return false;
            }
            crc = calcCrc32(crc, reinterpret_cast<const Bytef*>(ioBuf.constData()),
                            static_cast<uInt>(chunkGot));
            remaining -= static_cast<quint64>(chunkGot);
        }
        const qint64 pad = static_cast<qint64>(effectivePadded - size);
        if (pad > 0) {
            char padBuf[512];
            qint64 padGot = 0;
            if (!readExact(stream, padBuf, pad, shouldCancel, canceled, error, &padGot)) {
                return false;
            }
        }

        if (entryPath.isEmpty() || typeFlag == 'V' || typeFlag == 'K') {
            continue;
        }
        ++count;
        if (count > kMaxEntries) {
            *error = text("归档条目数量超过 1000000 项读取上限。");
            return false;
        }

        ArchiveEntry entry;
        entry.path = entryPath;
        entry.uncompressedSize = isDir ? 0 : size;
        entry.compressedSize = entry.uncompressedSize;
        entry.crc32 = isDir ? 0 : static_cast<quint32>(crc);
        entry.dosTimestamp = unixToDosTime(static_cast<qint64>(mtime));
        entry.modifiedMs = mtime > 0 ? static_cast<qint64>(mtime) * 1000ll : -1;
        entry.directory = isDir;
        entries->append(entry);

        progress.entriesProcessed = count;
        progress.entriesTotal = count;
        if (onProgress) onProgress(progress);
    }

    if (!stream.finish(error)) return false;
    return true;
}

bool extractTarStreamBatch(ByteStream& stream,
                           const QHash<QString, QString>& targetPathToOutPath,
                           quint64 maxFileBytes,
                           quint64 maxTotalBytes,
                           CancelCallback shouldCancel,
                           const std::function<void(const QString&, quint64)>& onFileExtracted,
                           QString* error,
                           bool* canceled)
{
    if (targetPathToOutPath.isEmpty()) return true;
    QHash<QString, QString> remaining;
    remaining.reserve(targetPathToOutPath.size());
    for (auto it = targetPathToOutPath.constBegin(); it != targetPathToOutPath.constEnd(); ++it) {
        remaining.insert(normalizeTarPath(it.key()), it.value());
    }

    char header[512];
    QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
    QString nextLongPath;
    QString nextPaxPath;
    quint64 nextPaxSize = 0;
    bool hasPaxSize = false;
    qint64 nextPaxMtime = 0;
    bool hasPaxMtime = false;
    quint64 totalWritten = 0;

    while (!remaining.isEmpty()) {
        if (shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return false;
        }
        qint64 got = 0;
        if (!readExact(stream, header, 512, shouldCancel, canceled, error, &got)) {
            return false;
        }
        if (got < 512 || isZeroBlock(header)) break;
        if (!isValidTarHeader(header)) {
            if (error) *error = text("归档 TAR 头校验失败，无法提取条目。");
            return false;
        }
        quint64 size = 0;
        if (!parseTarOctal(header + 124, 12, &size)
            || size > (std::numeric_limits<quint64>::max)() - 511ull) {
            if (error) *error = text("归档 TAR 条目大小字段无效或超出上限。");
            return false;
        }
        const char typeFlag = header[156];
        const quint64 paddedSize = ((size + 511ull) / 512ull) * 512ull;

        if (typeFlag == 'L' || typeFlag == 'x' || typeFlag == 'g') {
            if (size > 4ull * 1024ull * 1024ull) {
                if (error) *error = text("归档扩展元数据头超过安全上限。");
                return false;
            }
            QByteArray meta(static_cast<int>(size), Qt::Uninitialized);
            qint64 metaGot = 0;
            if (size > 0 && (!readExact(stream, meta.data(), static_cast<qint64>(size),
                                        shouldCancel, canceled, error, &metaGot)
                             || static_cast<quint64>(metaGot) != size)) {
                return false;
            }
            const qint64 pad = static_cast<qint64>(paddedSize - size);
            if (pad > 0) {
                char padBuf[512];
                qint64 padGot = 0;
                if (!readExact(stream, padBuf, pad, shouldCancel, canceled, error, &padGot)) return false;
            }
            if (typeFlag == 'L') {
                while (meta.endsWith('\0')) meta.chop(1);
                nextLongPath = textcodec::decodeZipName(meta, 0);
            } else if (typeFlag == 'x') {
                parsePaxRecords(meta, &nextPaxPath, &nextPaxSize, &hasPaxSize,
                                &nextPaxMtime, &hasPaxMtime);
            }
            continue;
        }

        if (hasPaxSize) size = nextPaxSize;
        if (size > (std::numeric_limits<quint64>::max)() - 511ull) {
            if (error) *error = text("归档 TAR/PAX 条目大小超出安全上限。");
            return false;
        }
        const quint64 effectivePadded = ((size + 511ull) / 512ull) * 512ull;

        QString entryPath;
        if (!nextPaxPath.isEmpty()) {
            entryPath = nextPaxPath;
        } else if (!nextLongPath.isEmpty()) {
            entryPath = nextLongPath;
        } else {
            const int nameLen = static_cast<int>(strnlen(header, 100));
            QByteArray fullRaw(header, nameLen);
            if (std::memcmp(header + 257, "ustar", 5) == 0) {
                const int prefLen = static_cast<int>(strnlen(header + 345, 155));
                if (prefLen > 0) fullRaw = QByteArray(header + 345, prefLen) + '/' + fullRaw;
            }
            entryPath = textcodec::decodeZipName(fullRaw, 0);
        }
        nextLongPath.clear();
        nextPaxPath.clear();
        hasPaxSize = false;
        hasPaxMtime = false;

        entryPath = normalizeTarPath(entryPath);
        const bool isDir = (typeFlag == '5') || entryPath.endsWith(QLatin1Char('/'));

        auto hitIt = remaining.find(entryPath);
        if (hitIt != remaining.end()) {
            const QString outputPath = hitIt.value();
            if (isDir) {
                if (error) *error = text("所选压缩包条目是目录，无法按文件内容打开。");
                return false;
            }
            if (maxFileBytes > 0 && size > maxFileBytes) {
                if (error) *error = text("压缩包条目超过安全上限，无法提取。");
                return false;
            }
            if (maxTotalBytes > 0
                && (totalWritten >= maxTotalBytes || size > maxTotalBytes - totalWritten)) {
                if (error) *error = text("累计解压体积超过总体积安全上限。");
                return false;
            }
            if (!QDir().mkpath(QFileInfo(outputPath).absolutePath())) {
                if (error) *error = text("无法创建提取目标目录。");
                return false;
            }
            QString writeErr;
            const bool ok = atomicwriter::writeStream(
                outputPath,
                [&stream, &ioBuf, size, &shouldCancel, canceled](QIODevice& out, QString* streamErr) {
                    quint64 rem = size;
                    while (rem > 0) {
                        const qint64 want = static_cast<qint64>(qMin<quint64>(rem, static_cast<quint64>(ioBuf.size())));
                        qint64 chunkGot = 0;
                        if (!readExact(stream, ioBuf.data(), want, shouldCancel, canceled, streamErr, &chunkGot)
                            || chunkGot != want) {
                            if (streamErr && streamErr->isEmpty()) *streamErr = text("提取归档条目时数据中断。");
                            return false;
                        }
                        if (out.write(ioBuf.constData(), chunkGot) != chunkGot) {
                            if (streamErr) *streamErr = text("写入提取文件失败。");
                            return false;
                        }
                        rem -= static_cast<quint64>(chunkGot);
                    }
                    return true;
                },
                nullptr,
                &writeErr);
            if (!ok) {
                if (error) *error = writeErr;
                return false;
            }
            const quint64 padRem = effectivePadded - size;
            if (padRem > 0) {
                qint64 padGot = 0;
                if (!readExact(stream, ioBuf.data(), static_cast<qint64>(padRem),
                               shouldCancel, canceled, error, &padGot)
                    || padGot != static_cast<qint64>(padRem)) {
                    return false;
                }
            }
            totalWritten += size;
            remaining.erase(hitIt);
            if (onFileExtracted) {
                onFileExtracted(entryPath, size);
            }
            continue;
        }

        quint64 skip = effectivePadded;
        while (skip > 0) {
            const qint64 want = static_cast<qint64>(qMin<quint64>(skip, static_cast<quint64>(ioBuf.size())));
            qint64 chunkGot = 0;
            if (!readExact(stream, ioBuf.data(), want, shouldCancel, canceled, error, &chunkGot)
                || chunkGot != want) {
                return false;
            }
            skip -= static_cast<quint64>(chunkGot);
        }
    }

    if (!remaining.isEmpty()) {
        if (error && error->isEmpty()) {
            *error = text("压缩包中未找到条目：") + remaining.constBegin().key();
        }
        return false;
    }
    return true;
}

bool extractTarStreamEntry(ByteStream& stream,
                           const QString& targetPath,
                           const QString& outputPath,
                           quint64 maxBytes,
                           QString* error)
{
    QHash<QString, QString> single;
    single.insert(targetPath, outputPath);
    return extractTarStreamBatch(stream, single, maxBytes, maxBytes, {}, {}, error, nullptr);
}

bool readGzipArchiveEntries(const QString& path,
                            const QString& phase,
                            QVector<ArchiveEntry>* entries,
                            QString* error,
                            CancelCallback shouldCancel,
                            ProgressCallback onProgress,
                            bool* canceled)
{
    GzipStream gz(path);
    if (!gz.open(error)) return false;

    QByteArray head(512, Qt::Uninitialized);
    qint64 headGot = 0;
    if (!readExact(gz, head.data(), 512, shouldCancel, canceled, error, &headGot)) {
        return false;
    }
    head.resize(static_cast<int>(headGot));

    if (headGot == 512 && isValidTarHeader(head.constData())) {
        PrefixedStream prefixed(std::move(head), &gz);
        return readTarStreamEntries(prefixed, phase, entries, error, shouldCancel, onProgress, canceled);
    }

    uLong crc = calcCrc32(0L, Z_NULL, 0);
    quint64 totalSize = 0;
    if (headGot > 0) {
        crc = calcCrc32(crc, reinterpret_cast<const Bytef*>(head.constData()), static_cast<uInt>(headGot));
        totalSize += static_cast<quint64>(headGot);
    }
    QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
    while (true) {
        const qint64 n = gz.read(ioBuf.data(), ioBuf.size(), shouldCancel, canceled, error);
        if (n < 0) return false;
        if (n == 0) break;
        crc = calcCrc32(crc, reinterpret_cast<const Bytef*>(ioBuf.constData()), static_cast<uInt>(n));
        totalSize += static_cast<quint64>(n);
    }
    ArchiveEntry entry;
    entry.path = readGzipOriginalName(path);
    entry.uncompressedSize = totalSize;
    entry.compressedSize = static_cast<quint64>(qMax<qint64>(0, QFileInfo(path).size()));
    entry.crc32 = static_cast<quint32>(crc);
    const qint64 fileModifiedMs = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    entry.dosTimestamp = unixToDosTime(fileModifiedMs / 1000ll);
    entry.modifiedMs = fileModifiedMs;
    entry.directory = false;
    entries->append(entry);
    if (onProgress) {
        ArchiveProgress p;
        p.phase = phase;
        p.entriesTotal = 1;
        p.entriesProcessed = 1;
        onProgress(p);
    }
    return true;
}

} // namespace detail
} // namespace archivecompare
