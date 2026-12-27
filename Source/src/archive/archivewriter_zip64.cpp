#include "archivewriter_internal.h"

#include "textcodec.h"

#include <algorithm>

namespace archivewriter {
namespace detail {

namespace {

bool parseZip64ExtraField(const uchar* extra,
                          int extraLen,
                          bool needUncomp,
                          bool needComp,
                          bool needOffset,
                          quint64* uncompressedSize,
                          quint64* compressedSize,
                          quint64* localHeaderOffset)
{
    int pos = 0;
    while (pos + 4 <= extraLen) {
        const quint16 headerId = readLe16(extra + pos);
        const quint16 dataSize = readLe16(extra + pos + 2);
        pos += 4;
        if (pos + dataSize > extraLen) {
            return false;
        }
        if (headerId == kExtraHeaderZip64) {
            int sub = 0;
            if (needUncomp) {
                if (sub + 8 > dataSize) return false;
                *uncompressedSize = readLe64(extra + pos + sub);
                sub += 8;
            }
            if (needComp) {
                if (sub + 8 > dataSize) return false;
                *compressedSize = readLe64(extra + pos + sub);
                sub += 8;
            }
            if (needOffset) {
                if (sub + 8 > dataSize) return false;
                *localHeaderOffset = readLe64(extra + pos + sub);
                sub += 8;
            }
            return true;
        }
        pos += dataSize;
    }
    return false;
}

} // namespace

bool readZipCentralDirectory(const QString& zipPath,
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

    const qint64 tailSize = std::min<qint64>(fileSize, 65535 + 22);
    const qint64 tailStart = fileSize - tailSize;
    if (!file.seek(tailStart)) {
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
    quint64 totalEntries = readLe16(eocd + 10);
    quint64 cdSize = readLe32(eocd + 12);
    quint64 cdOffset = readLe32(eocd + 16);

    const qint64 eocdAbsPos = tailStart + eocdPos;
    const bool needsZip64Eocd = (totalEntries == 0xFFFFu
                                 || cdSize == 0xFFFFFFFFu
                                 || cdOffset == 0xFFFFFFFFu);
    if (needsZip64Eocd) {
        if (eocdAbsPos < 20) {
            if (error) *error = QStringLiteral("ZIP64 压缩包缺少定位器记录，已中止修改。");
            return false;
        }
        if (!file.seek(eocdAbsPos - 20)) {
            if (error) *error = QStringLiteral("无法定位 ZIP64 结束记录定位器。");
            return false;
        }
        const QByteArray locator = file.read(20);
        if (locator.size() != 20
            || readLe32(reinterpret_cast<const uchar*>(locator.constData())) != kSigZip64Locator) {
            if (error) *error = QStringLiteral("ZIP64 结束记录定位器签名无效。");
            return false;
        }
        const quint64 zip64EocdOffset = readLe64(reinterpret_cast<const uchar*>(locator.constData() + 8));
        if (fileSize < 56 || zip64EocdOffset > static_cast<quint64>(fileSize) - 56) {
            if (error) *error = QStringLiteral("ZIP64 结束记录偏移越界。");
            return false;
        }
        if (!file.seek(static_cast<qint64>(zip64EocdOffset))) {
            if (error) *error = QStringLiteral("无法定位 ZIP64 结束记录。");
            return false;
        }
        const QByteArray z64Eocd = file.read(56);
        if (z64Eocd.size() != 56
            || readLe32(reinterpret_cast<const uchar*>(z64Eocd.constData())) != kSigZip64Eocd) {
            if (error) *error = QStringLiteral("ZIP64 结束记录签名无效。");
            return false;
        }
        const uchar* z = reinterpret_cast<const uchar*>(z64Eocd.constData());
        totalEntries = readLe64(z + 32);
        cdSize = readLe64(z + 40);
        cdOffset = readLe64(z + 48);
    }

    constexpr quint64 kMaxCentralDirBytes = 256ull * 1024ull * 1024ull;
    if (cdSize > kMaxCentralDirBytes) {
        if (error) *error = QStringLiteral("压缩包中央目录超过 256 MiB 安全上限，已中止修改。");
        return false;
    }
    if (cdOffset > static_cast<quint64>(fileSize)
        || cdSize > static_cast<quint64>(fileSize) - cdOffset) {
        if (error) *error = QStringLiteral("压缩包中央目录越界，已中止修改。");
        return false;
    }
    if (!file.seek(static_cast<qint64>(cdOffset))) {
        if (error) *error = QStringLiteral("无法定位压缩包中央目录。");
        return false;
    }
    const QByteArray cdBytes = file.read(static_cast<qint64>(cdSize));
    if (static_cast<quint64>(cdBytes.size()) != cdSize) {
        if (error) *error = QStringLiteral("读取压缩包中央目录失败。");
        return false;
    }

    outEntries->reserve(static_cast<qsizetype>(std::min<quint64>(totalEntries, 262144ull)));
    qsizetype cursor = 0;
    for (quint64 idx = 0; idx < totalEntries; ++idx) {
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
        entry.crc32Val = readLe32(hdr + 16);
        const quint32 comp32 = readLe32(hdr + 20);
        const quint32 uncomp32 = readLe32(hdr + 24);
        const quint16 nameLen = readLe16(hdr + 28);
        const quint16 extraLen = readLe16(hdr + 30);
        const quint16 commentLen = readLe16(hdr + 32);
        entry.internalAttr = readLe16(hdr + 36);
        entry.externalAttr = readLe32(hdr + 38);
        const quint32 offset32 = readLe32(hdr + 42);

        entry.compressedSize = comp32;
        entry.uncompressedSize = uncomp32;
        entry.localHeaderOffset = offset32;

        if ((entry.flags & kFlagEncrypted) != 0) {
            if (error) {
                *error = QStringLiteral("暂不支持修改加密压缩包，已取消写入以保护原文件。");
            }
            return false;
        }
        if (cursor + 46 + nameLen + extraLen + commentLen > cdBytes.size()) {
            if (error) *error = QStringLiteral("压缩包中央目录长度异常。");
            return false;
        }

        const bool needUncomp64 = (uncomp32 == 0xFFFFFFFFu);
        const bool needComp64 = (comp32 == 0xFFFFFFFFu);
        const bool needOffset64 = (offset32 == 0xFFFFFFFFu);
        if (needUncomp64 || needComp64 || needOffset64) {
            const uchar* extraPtr = reinterpret_cast<const uchar*>(cdBytes.constData() + cursor + 46 + nameLen);
            if (!parseZip64ExtraField(extraPtr, extraLen,
                                      needUncomp64, needComp64, needOffset64,
                                      &entry.uncompressedSize,
                                      &entry.compressedSize,
                                      &entry.localHeaderOffset)) {
                if (error) *error = QStringLiteral("ZIP64 条目扩展字段损坏或缺失，已中止修改。");
                return false;
            }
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

QByteArray buildZip64LocalExtra(quint64 uncompressedSize, quint64 compressedSize)
{
    if (uncompressedSize < kZip32Max && compressedSize < kZip32Max) {
        return {};
    }
    QByteArray extra;
    extra.reserve(20);
    appendLe16(&extra, kExtraHeaderZip64);
    appendLe16(&extra, 16);
    appendLe64(&extra, uncompressedSize);
    appendLe64(&extra, compressedSize);
    return extra;
}

QByteArray buildZip64CentralExtra(quint64 uncompressedSize,
                                  quint64 compressedSize,
                                  quint64 localHeaderOffset)
{
    const bool needUncomp = uncompressedSize >= kZip32Max;
    const bool needComp = compressedSize >= kZip32Max;
    const bool needOff = localHeaderOffset >= kZip32Max;
    if (!needUncomp && !needComp && !needOff) {
        return {};
    }
    const quint16 payloadBytes = static_cast<quint16>((needUncomp ? 8 : 0) + (needComp ? 8 : 0) + (needOff ? 8 : 0));
    QByteArray extra;
    extra.reserve(4 + payloadBytes);
    appendLe16(&extra, kExtraHeaderZip64);
    appendLe16(&extra, payloadBytes);
    if (needUncomp) appendLe64(&extra, uncompressedSize);
    if (needComp) appendLe64(&extra, compressedSize);
    if (needOff) appendLe64(&extra, localHeaderOffset);
    return extra;
}

bool writeCentralDirectoryAndEocd(QIODevice& out,
                                  const QVector<OutputCentralRecord>& centralRecords,
                                  QString* error)
{
    const quint64 cdOffset = static_cast<quint64>(out.pos());
    for (const OutputCentralRecord& rec : centralRecords) {
        const QByteArray extra = buildZip64CentralExtra(
            rec.uncompressedSize, rec.compressedSize, rec.localHeaderOffset);
        const quint16 verNeeded = extra.isEmpty() ? rec.versionNeeded : std::max<quint16>(rec.versionNeeded, 45);
        QByteArray cd;
        cd.reserve(46 + rec.rawNameBytes.size() + extra.size() + rec.rawCommentBytes.size());
        appendLe32(&cd, kSigCentralDir);
        appendLe16(&cd, rec.versionMadeBy);
        appendLe16(&cd, verNeeded);
        appendLe16(&cd, rec.flags);
        appendLe16(&cd, rec.compressionMethod);
        appendLe16(&cd, static_cast<quint16>(rec.dosTimestamp & 0xFFFFu));
        appendLe16(&cd, static_cast<quint16>((rec.dosTimestamp >> 16) & 0xFFFFu));
        appendLe32(&cd, rec.crc32Val);
        appendLe32(&cd, rec.compressedSize >= kZip32Max ? 0xFFFFFFFFu : static_cast<quint32>(rec.compressedSize));
        appendLe32(&cd, rec.uncompressedSize >= kZip32Max ? 0xFFFFFFFFu : static_cast<quint32>(rec.uncompressedSize));
        appendLe16(&cd, static_cast<quint16>(rec.rawNameBytes.size()));
        appendLe16(&cd, static_cast<quint16>(extra.size()));
        appendLe16(&cd, static_cast<quint16>(rec.rawCommentBytes.size()));
        appendLe16(&cd, 0);
        appendLe16(&cd, rec.internalAttr);
        appendLe32(&cd, rec.externalAttr);
        appendLe32(&cd, rec.localHeaderOffset >= kZip32Max ? 0xFFFFFFFFu : static_cast<quint32>(rec.localHeaderOffset));
        cd.append(rec.rawNameBytes);
        cd.append(extra);
        cd.append(rec.rawCommentBytes);
        if (out.write(cd) != cd.size()) {
            if (error) *error = QStringLiteral("写入压缩包中央目录失败。");
            return false;
        }
    }
    const quint64 cdSize = static_cast<quint64>(out.pos()) - cdOffset;
    const quint64 count = static_cast<quint64>(centralRecords.size());

    const bool needZip64Eocd = (count >= 0xFFFFull || cdSize >= kZip32Max || cdOffset >= kZip32Max);
    if (needZip64Eocd) {
        const quint64 zip64EocdOffset = static_cast<quint64>(out.pos());
        QByteArray z64;
        z64.reserve(56 + 20);
        // ZIP64 End of Central Directory Record (56 bytes)
        appendLe32(&z64, kSigZip64Eocd);
        appendLe64(&z64, 44);
        appendLe16(&z64, 45);
        appendLe16(&z64, 45);
        appendLe32(&z64, 0);
        appendLe32(&z64, 0);
        appendLe64(&z64, count);
        appendLe64(&z64, count);
        appendLe64(&z64, cdSize);
        appendLe64(&z64, cdOffset);
        // ZIP64 End of Central Directory Locator (20 bytes)
        appendLe32(&z64, kSigZip64Locator);
        appendLe32(&z64, 0);
        appendLe64(&z64, zip64EocdOffset);
        appendLe32(&z64, 1);
        if (out.write(z64) != z64.size()) {
            if (error) *error = QStringLiteral("写入 ZIP64 结束记录失败。");
            return false;
        }
    }

    QByteArray eocd;
    eocd.reserve(22);
    appendLe32(&eocd, kSigEndOfCentralDir);
    appendLe16(&eocd, 0);
    appendLe16(&eocd, 0);
    appendLe16(&eocd, count >= 0xFFFFull ? 0xFFFFu : static_cast<quint16>(count));
    appendLe16(&eocd, count >= 0xFFFFull ? 0xFFFFu : static_cast<quint16>(count));
    appendLe32(&eocd, cdSize >= kZip32Max ? 0xFFFFFFFFu : static_cast<quint32>(cdSize));
    appendLe32(&eocd, cdOffset >= kZip32Max ? 0xFFFFFFFFu : static_cast<quint32>(cdOffset));
    appendLe16(&eocd, 0);
    if (out.write(eocd) != eocd.size()) {
        if (error) *error = QStringLiteral("写入压缩包结束记录失败。");
        return false;
    }
    return true;
}

} // namespace detail
} // namespace archivewriter
