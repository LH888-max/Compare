#include "archivecomparer.h"
#include "archiveextract.h"
#include "archivereport.h"
#include "archivewriter.h"
#include "textcodec.h"

#include "archive.h"
#include "archive_entry.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QTemporaryDir>
#include <QtZlib/zlib.h>

#include <iostream>
#include <string>

namespace {

quint32 calcZipCrc32(const QByteArray& data)
{
    return static_cast<quint32>(::crc32(
        0u, reinterpret_cast<const Bytef*>(data.constData()),
        static_cast<uInt>(data.size())));
}

#ifdef crc32
#undef crc32
#endif

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

void append16(QByteArray* data, quint16 value)
{
    data->append(static_cast<char>(value & 0xffu));
    data->append(static_cast<char>((value >> 8) & 0xffu));
}

void append32(QByteArray* data, quint32 value)
{
    append16(data, static_cast<quint16>(value & 0xffffu));
    append16(data, static_cast<quint16>((value >> 16) & 0xffffu));
}

void append64(QByteArray* data, quint64 value)
{
    append32(data, static_cast<quint32>(value & 0xffffffffu));
    append32(data, static_cast<quint32>(value >> 32));
}

QByteArray zip64Archive(const QByteArray& entry)
{
    QByteArray archive = entry;
    const quint64 zip64EndOffset = static_cast<quint64>(archive.size());
    append32(&archive, 0x06064b50u);
    append64(&archive, 44);
    append16(&archive, 45);
    append16(&archive, 45);
    append32(&archive, 0);
    append32(&archive, 0);
    append64(&archive, 1);
    append64(&archive, 1);
    append64(&archive, static_cast<quint64>(entry.size()));
    append64(&archive, 0);
    append32(&archive, 0x07064b50u);
    append32(&archive, 0);
    append64(&archive, zip64EndOffset);
    append32(&archive, 1);
    append32(&archive, 0x06054b50u);
    append16(&archive, 0);
    append16(&archive, 0);
    append16(&archive, 0xffffu);
    append16(&archive, 0xffffu);
    append32(&archive, 0xffffffffu);
    append32(&archive, 0xffffffffu);
    append16(&archive, 0);
    return archive;
}

struct RealZipItem {
    QByteArray rawName;
    QByteArray payload;
    quint32 dosTimestamp = 0;
    quint16 flags = 0x0800u;
    bool zip64 = false;
};

QByteArray buildRealStoredZip(const QList<RealZipItem>& items, bool forceZip64Eocd = false)
{
    QByteArray body;
    QByteArray central;
    for (const RealZipItem& item : items) {
        const quint64 localOff = static_cast<quint64>(body.size());
        const quint64 sz = static_cast<quint64>(item.payload.size());
        const quint32 crc = calcZipCrc32(item.payload);
        QByteArray localExtra;
        QByteArray centralExtra;
        if (item.zip64) {
            append16(&localExtra, 0x0001u);
            append16(&localExtra, 16);
            append64(&localExtra, sz);
            append64(&localExtra, sz);
            append16(&centralExtra, 0x0001u);
            append16(&centralExtra, 24);
            append64(&centralExtra, sz);
            append64(&centralExtra, sz);
            append64(&centralExtra, localOff);
        }
        append32(&body, 0x04034b50u);
        append16(&body, item.zip64 ? 45 : 20);
        append16(&body, item.flags);
        append16(&body, 0);
        append16(&body, static_cast<quint16>(item.dosTimestamp & 0xffffu));
        append16(&body, static_cast<quint16>(item.dosTimestamp >> 16));
        append32(&body, crc);
        append32(&body, item.zip64 ? 0xffffffffu : static_cast<quint32>(sz));
        append32(&body, item.zip64 ? 0xffffffffu : static_cast<quint32>(sz));
        append16(&body, static_cast<quint16>(item.rawName.size()));
        append16(&body, static_cast<quint16>(localExtra.size()));
        body += item.rawName;
        body += localExtra;
        body += item.payload;

        append32(&central, 0x02014b50u);
        append16(&central, item.zip64 ? 45 : 20);
        append16(&central, item.zip64 ? 45 : 20);
        append16(&central, item.flags);
        append16(&central, 0);
        append16(&central, static_cast<quint16>(item.dosTimestamp & 0xffffu));
        append16(&central, static_cast<quint16>(item.dosTimestamp >> 16));
        append32(&central, crc);
        append32(&central, item.zip64 ? 0xffffffffu : static_cast<quint32>(sz));
        append32(&central, item.zip64 ? 0xffffffffu : static_cast<quint32>(sz));
        append16(&central, static_cast<quint16>(item.rawName.size()));
        append16(&central, static_cast<quint16>(centralExtra.size()));
        append16(&central, 0);
        append16(&central, 0);
        append16(&central, 0);
        append32(&central, 0);
        append32(&central, item.zip64 ? 0xffffffffu : static_cast<quint32>(localOff));
        central += item.rawName;
        central += centralExtra;
    }

    const quint64 cdOffset = static_cast<quint64>(body.size());
    const quint64 cdSize = static_cast<quint64>(central.size());
    QByteArray archive = body + central;
    if (forceZip64Eocd) {
        const quint64 z64EndOff = static_cast<quint64>(archive.size());
        append32(&archive, 0x06064b50u);
        append64(&archive, 44);
        append16(&archive, 45);
        append16(&archive, 45);
        append32(&archive, 0);
        append32(&archive, 0);
        append64(&archive, static_cast<quint64>(items.size()));
        append64(&archive, static_cast<quint64>(items.size()));
        append64(&archive, cdSize);
        append64(&archive, cdOffset);
        append32(&archive, 0x07064b50u);
        append32(&archive, 0);
        append64(&archive, z64EndOff);
        append32(&archive, 1);
        append32(&archive, 0x06054b50u);
        append16(&archive, 0);
        append16(&archive, 0);
        append16(&archive, 0xffffu);
        append16(&archive, 0xffffu);
        append32(&archive, 0xffffffffu);
        append32(&archive, 0xffffffffu);
        append16(&archive, 0);
    } else {
        append32(&archive, 0x06054b50u);
        append16(&archive, 0);
        append16(&archive, 0);
        append16(&archive, static_cast<quint16>(items.size()));
        append16(&archive, static_cast<quint16>(items.size()));
        append32(&archive, static_cast<quint32>(cdSize));
        append32(&archive, static_cast<quint32>(cdOffset));
        append16(&archive, 0);
    }
    return archive;
}

bool writeEncryptedZipFixture(const QString& path,
                              const QList<QPair<QString, QByteArray>>& items,
                              const QString& passphrase,
                              const char* encMode)
{
    struct archive* aw = archive_write_new();
    if (!aw) return false;
    bool ok = (archive_write_set_format_zip(aw) == ARCHIVE_OK)
        && (archive_write_set_format_option(aw, "zip", "hdrcharset", "UTF-8") == ARCHIVE_OK);
    if (ok && encMode && encMode[0] != '\0') {
        ok = (archive_write_set_format_option(aw, "zip", "encryption", encMode) == ARCHIVE_OK);
    }
    if (ok && !passphrase.isEmpty()) {
        const QByteArray pwdUtf8 = passphrase.toUtf8();
        ok = (archive_write_set_passphrase(aw, pwdUtf8.constData()) == ARCHIVE_OK);
    }
    const std::wstring wpath = QDir::toNativeSeparators(path).toStdWString();
    if (ok) {
        ok = (archive_write_open_filename_w(aw, wpath.c_str()) == ARCHIVE_OK);
    }
    for (const auto& item : items) {
        if (!ok) break;
        struct archive_entry* entry = archive_entry_new();
        const QByteArray nameUtf8 = item.first.toUtf8();
        archive_entry_set_pathname_utf8(entry, nameUtf8.constData());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, item.second.size());
        if (archive_write_header(aw, entry) != ARCHIVE_OK) {
            ok = false;
        } else if (!item.second.isEmpty()
                   && archive_write_data(aw, item.second.constData(),
                                         static_cast<size_t>(item.second.size()))
                       != item.second.size()) {
            ok = false;
        }
        archive_entry_free(entry);
    }
    if (archive_write_close(aw) != ARCHIVE_OK) ok = false;
    archive_write_free(aw);
    return ok;
}

QByteArray buildEncrypted7zFixture()
{
    // Valid 7z SignatureHeader + 16-byte dummy encrypted stream + kEncodedHeader with _7Z_CRYPTO_AES_256_SHA_256 (0x06F10701)
    const QByteArray payload(16, '\x5a');
    QByteArray nextHeader;
    nextHeader.append(char(0x17)); // kEncodedHeader
    nextHeader.append(char(0x06)); // kPackInfo
    nextHeader.append(char(0x00)); // packPos = 0
    nextHeader.append(char(0x01)); // numPackStreams = 1
    nextHeader.append(char(0x09)); // kSize
    nextHeader.append(char(0x10)); // packSize = 16
    nextHeader.append(char(0x00)); // kEnd (PackInfo)
    nextHeader.append(char(0x07)); // kUnPackInfo
    nextHeader.append(char(0x0b)); // kFolder
    nextHeader.append(char(0x01)); // numFolders = 1
    nextHeader.append(char(0x00)); // external = 0
    nextHeader.append(char(0x01)); // numCoders = 1
    nextHeader.append(char(0x04)); // codecIdSize = 4, simple coder, no props
    nextHeader.append("\x06\xf1\x07\x01", 4); // _7Z_CRYPTO_AES_256_SHA_256
    nextHeader.append(char(0x0c)); // kCodersUnPackSize
    nextHeader.append(char(0x10)); // unpackSize = 16
    nextHeader.append(char(0x00)); // kEnd (UnPackInfo)
    nextHeader.append(char(0x00)); // kEnd (EncodedHeader)

    QByteArray startHdr;
    append64(&startHdr, static_cast<quint64>(payload.size()));
    append64(&startHdr, static_cast<quint64>(nextHeader.size()));
    append32(&startHdr, calcZipCrc32(nextHeader));

    QByteArray out;
    out.append("\x37\x7a\xbc\xaf\x27\x1c", 6);
    out.append(char(0x00));
    out.append(char(0x04));
    append32(&out, calcZipCrc32(startHdr));
    out += startHdr;
    out += payload;
    out += nextHeader;
    return out;
}

QByteArray buildEncryptedRar4Fixture()
{
    QByteArray out;
    out.append("\x52\x61\x72\x21\x1a\x07\x00", 7); // RAR_SIGNATURE
    QByteArray mainHdr;
    mainHdr.append(char(0x73)); // MAIN_HEAD
    append16(&mainHdr, 0x0080u); // MHD_PASSWORD
    append16(&mainHdr, 13u);     // header size
    append16(&mainHdr, 0u);      // reserved1
    append32(&mainHdr, 0u);      // reserved2
    const quint16 hdrCrc = static_cast<quint16>(calcZipCrc32(mainHdr) & 0xffffu);
    append16(&out, hdrCrc);
    out += mainHdr;
    return out;
}

QByteArray zip64Count(quint64 count)
{
    QByteArray archive;
    const quint64 zip64EndOffset = 0;
    append32(&archive, 0x06064b50u);
    append64(&archive, 44);
    append16(&archive, 45);
    append16(&archive, 45);
    append32(&archive, 0);
    append32(&archive, 0);
    append64(&archive, count);
    append64(&archive, count);
    append64(&archive, 0);
    append64(&archive, 0);
    append32(&archive, 0x07064b50u);
    append32(&archive, 0);
    append64(&archive, zip64EndOffset);
    append32(&archive, 1);
    append32(&archive, 0x06054b50u);
    append16(&archive, 0);
    append16(&archive, 0);
    append16(&archive, 0xffffu);
    append16(&archive, 0xffffu);
    append32(&archive, 0xffffffffu);
    append32(&archive, 0xffffffffu);
    append16(&archive, 0);
    return archive;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

int statusCount(const QVector<archivecompare::ArchiveDifference>& entries,
                archivecompare::DifferenceStatus status)
{
    int count = 0;
    for (int i = 0; i < entries.size(); ++i) {
        count += entries.at(i).status == status ? 1 : 0;
    }
    return count;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    const QString leftPath = directory.filePath(QStringLiteral("left.zip"));
    const QString rightPath = directory.filePath(QStringLiteral("right.zip"));
    const quint32 timeA = 0x50210000u;
    const quint32 timeB = 0x50210001u;
    const QByteArray leftArchive = buildRealStoredZip({
        {QString::fromUtf8("目录/相同.txt").toUtf8(), QByteArray("0123456789"), timeA},
        {QByteArray("changed.bin"), QByteArray("left-payload-0123456"), timeA},
        {QByteArray("left-only.bin"), QByteArray("left-only-payload-0123456789ab"), timeA},
    });
    const QByteArray rightArchive = buildRealStoredZip({
        {QString::fromUtf8("目录/相同.txt").toUtf8(), QByteArray("0123456789"), timeB},
        {QByteArray("changed.bin"), QByteArray("right-payload-abcdef"), timeA},
        {QByteArray("right-only.bin"), QByteArray("right-only-payload-0123456789abcdefghijk"), timeA},
    });
    if (!require(writeFile(leftPath, leftArchive) && writeFile(rightPath, rightArchive),
                 "classic ZIP fixtures should be written")) {
        return 1;
    }

    QVector<archivecompare::ArchiveProgress> progress;
    archivecompare::ArchiveCompareResult result = archivecompare::compareArchives(
        leftPath,
        rightPath,
        archivecompare::ArchiveCompareOptions(),
        archivecompare::CancelCallback(),
        [&progress](const archivecompare::ArchiveProgress& value) { progress.append(value); });
    int failures = 0;
    failures += !require(result.ok && !result.canceled && result.differences.size() == 4,
                         "classic ZIP directories should merge into four paths");
    failures += !require(statusCount(result.differences, archivecompare::Equal) == 1
                         && statusCount(result.differences, archivecompare::Different) == 1
                         && statusCount(result.differences, archivecompare::LeftOnly) == 1
                         && statusCount(result.differences, archivecompare::RightOnly) == 1,
                         "archive entries should classify equal, changed and one-sided paths");
    failures += !require(!progress.isEmpty()
                         && progress.last().phase == QString::fromUtf8("合并比较")
                         && progress.last().entriesProcessed == progress.last().entriesTotal,
                         "archive comparison should report parsing and merge progress");
    const QString reportPath = directory.filePath(QStringLiteral("archive-report.json"));
    QString reportError;
    failures += !require(archivecompare::saveArchiveReportJson(
                             reportPath, leftPath, rightPath, result, &reportError),
                         "archive JSON report should save atomically");
    QFile reportFile(reportPath);
    failures += !require(reportFile.open(QIODevice::ReadOnly),
                         "archive JSON report should be readable");
    const QJsonObject report = QJsonDocument::fromJson(reportFile.readAll()).object();
    failures += !require(report.value(QStringLiteral("status")).toString()
                             == QStringLiteral("different")
                         && report.value(QStringLiteral("leftArchive")).toString() == leftPath
                         && report.value(QStringLiteral("rightArchive")).toString() == rightPath
                         && report.value(QStringLiteral("entries")).toArray().size() == 4,
                         "archive JSON report should include inputs and every retained entry");

    archivecompare::ArchiveCompareOptions timestampOptions;
    timestampOptions.compareTimestamps = true;
    result = archivecompare::compareArchives(leftPath, rightPath, timestampOptions);
    failures += !require(result.ok
                         && statusCount(result.differences, archivecompare::Different) == 2,
                         "optional timestamp comparison should classify timestamp-only changes");

    // Real ZIP64 archive (PK\003\004 + 0x0001 ZIP64 extra + PK\006\006 + PK\006\007 + 0xffff/0xffffffff EOCD)
    const QByteArray zip64Payload("zip64-real-payload-verified-via-libarchive");
    const QByteArray zip64 = buildRealStoredZip({
        {QByteArray("large.bin"), zip64Payload, timeA, 0x0800u, true},
    }, true);
    failures += !require(writeFile(leftPath, zip64) && writeFile(rightPath, zip64),
                         "ZIP64 fixtures should be written");
    result = archivecompare::compareArchives(leftPath, rightPath);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().status == archivecompare::Equal
                         && result.differences.first().left.uncompressedSize == static_cast<quint64>(zip64Payload.size())
                         && result.differences.first().left.crc32 == calcZipCrc32(zip64Payload),
                         "real ZIP64 archive should decode through unified libarchive with exact size and CRC32");
    {
        QString z64Err;
        const QString z64Out = directory.filePath(QStringLiteral("z64_out.bin"));
        QFile z64File(z64Out);
        failures += !require(archivecompare::extractEntry(leftPath, QStringLiteral("large.bin"), z64Out, 1024 * 1024, &z64Err)
                                 && z64File.open(QIODevice::ReadOnly)
                                 && z64File.readAll() == zip64Payload,
                             "real ZIP64 entry should extract cleanly through unified libarchive");
    }

    result = archivecompare::compareArchives(
        leftPath, rightPath, archivecompare::ArchiveCompareOptions(), []() { return true; });
    failures += !require(result.canceled && !result.ok,
                         "archive directory parsing should support cancellation");
    failures += !require(writeFile(leftPath, QByteArray("not-a-zip")),
                         "malformed ZIP fixture should be written");
    result = archivecompare::compareArchives(leftPath, rightPath);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "malformed ZIP input should return a diagnostic");
    result = archivecompare::compareArchives(
        directory.filePath(QStringLiteral("missing.zip")), rightPath);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "missing ZIP input should return a diagnostic");

    const QString tooManyEntriesPath = directory.filePath(QStringLiteral("too-many.zip"));
    failures += !require(writeFile(tooManyEntriesPath,
                                   zip64Count(1000001ull)),
                         "over-limit ZIP fixture should be written");
    result = archivecompare::compareArchives(tooManyEntriesPath, rightPath);
    failures += !require(!result.ok && result.error.contains(QStringLiteral("条目数量")),
                         "ZIP entry count over the resource limit should be rejected");

    QByteArray tooManyEntries = zip64Archive(QByteArray());
    const quint64 excessiveCount = 1000001ull;
    for (int i = 0; i < 8; ++i) {
        const char value = static_cast<char>((excessiveCount >> (8 * i)) & 0xffu);
        tooManyEntries[24 + i] = value;
        tooManyEntries[32 + i] = value;
    }
    failures += !require(writeFile(leftPath, tooManyEntries),
                         "oversized ZIP64 directory fixture should be written");
    result = archivecompare::compareArchives(leftPath, rightPath);
    failures += !require(!result.ok
                         && result.error.contains(QString::fromUtf8("条目数量超过")),
                         "ZIP central-directory entry limit should reject oversized input");

    // V5.4-2: Non-UTF-8 flag (0x0000) GB18030 Chinese ZIP entry name should decode cleanly via unified libarchive
    {
        const QString chinesePath = QString::fromUtf8("中文目录/测试说明.txt");
        const QByteArray gbName = textcodec::encodeText(
            chinesePath, textcodec::Encoding::Gb18030, false, QByteArray("\n"));
        const QByteArray body("gb18030-body");
        const QByteArray gbZip = buildRealStoredZip({
            {gbName, body, timeA, 0x0000u, false},
        });
        const QByteArray utf8Zip = buildRealStoredZip({
            {chinesePath.toUtf8(), body, timeA, 0x0800u, false},
        });
        failures += !require(writeFile(leftPath, gbZip) && writeFile(rightPath, utf8Zip),
                             "GB18030 and UTF-8 Chinese ZIP fixtures should be written");
        const auto zipEncRes = archivecompare::compareArchives(leftPath, rightPath);
        failures += !require(zipEncRes.ok && zipEncRes.differences.size() == 1
                                 && zipEncRes.differences.first().status == archivecompare::Equal
                                 && zipEncRes.differences.first().left.path == chinesePath
                                 && zipEncRes.differences.first().right.path == chinesePath,
                             "non-UTF-8 flag GB18030 ZIP entry name should decode as Chinese and match UTF-8 entry");
        QString gbExtErr;
        const QString gbOut = directory.filePath(QStringLiteral("gb18030_out.txt"));
        QFile gbFile(gbOut);
        failures += !require(archivecompare::extractEntry(leftPath, chinesePath, gbOut, 1024 * 1024, &gbExtErr)
                                 && gbFile.open(QIODevice::ReadOnly)
                                 && gbFile.readAll() == body,
                             "extractEntry should extract non-UTF-8 GB18030 ZIP entry via libarchive");
    }

    // F2a-3: Multi-format read-only archive comparison (TAR, TAR.GZ, single GZ, 7z, cross-format, extractEntry).
    {
        const auto buildUstarTar = [](const QList<QPair<QString, QByteArray>>& files) {
            QByteArray tar;
            for (const auto& entry : files) {
                QByteArray header(512, '\0');
                const QByteArray name = entry.first.toUtf8();
                header.replace(0, qMin(name.size(), 99), name.left(99));
                header.replace(100, 8, QByteArray("0000644\0", 8));
                header.replace(108, 8, QByteArray("0000000\0", 8));
                header.replace(116, 8, QByteArray("0000000\0", 8));
                const QByteArray szOct = QByteArray::number(entry.second.size(), 8).rightJustified(11, '0') + '\0';
                header.replace(124, 12, szOct);
                header.replace(136, 12, QByteArray("14200000000\0", 12));
                header.replace(148, 8, QByteArray("        ", 8));
                header[156] = '0';
                header.replace(257, 6, QByteArray("ustar\0", 6));
                header.replace(263, 2, QByteArray("00", 2));
                quint32 sum = 0;
                for (int i = 0; i < 512; ++i) sum += static_cast<unsigned char>(header[i]);
                const QByteArray chk = QByteArray::number(sum, 8).rightJustified(6, '0') + '\0' + ' ';
                header.replace(148, 8, chk);
                tar += header;
                tar += entry.second;
                const int pad = (512 - (entry.second.size() % 512)) % 512;
                if (pad > 0) tar += QByteArray(pad, '\0');
            }
            tar += QByteArray(1024, '\0');
            return tar;
        };

        const QString cnFile = QString::fromUtf8("中文说明.txt");
        const QString leftTar = directory.filePath(QStringLiteral("left.tar"));
        const QString rightTar = directory.filePath(QStringLiteral("right.tar"));
        failures += !require(
            writeFile(leftTar, buildUstarTar({
                                   {QStringLiteral("sub/same.txt"), QByteArray("same-content-123")},
                                   {QStringLiteral("sub/diff.txt"), QByteArray("left-ver")},
                                   {cnFile, QByteArray("cn-body-left")},
                               }))
                && writeFile(rightTar, buildUstarTar({
                                           {QStringLiteral("sub/same.txt"), QByteArray("same-content-123")},
                                           {QStringLiteral("sub/diff.txt"), QByteArray("right-ver-mod")},
                                           {cnFile, QByteArray("cn-body-left")},
                                       })),
            "in-memory UTF-8 USTAR TAR fixtures should be written");

        const auto tarRes = archivecompare::compareArchives(leftTar, rightTar);
        failures += !require(tarRes.ok
                             && statusCount(tarRes.differences, archivecompare::Equal) == 2
                             && statusCount(tarRes.differences, archivecompare::Different) == 1,
                             "TAR comparison should match UTF-8 Chinese and detect content diff via CRC32");

        QString extErr;
        const QString outTar = directory.filePath(QStringLiteral("ext_tar.txt"));
        const QString outTarCn = directory.filePath(QStringLiteral("ext_tar_cn.txt"));
        QFile fTar(outTar), fTarCn(outTarCn);
        failures += !require(archivecompare::extractEntry(leftTar, QStringLiteral("sub/same.txt"), outTar, 1024 * 1024, &extErr)
                             && archivecompare::extractEntry(leftTar, cnFile, outTarCn, 1024 * 1024, &extErr)
                             && fTar.open(QIODevice::ReadOnly) && fTar.readAll() == "same-content-123"
                             && fTarCn.open(QIODevice::ReadOnly) && fTarCn.readAll() == "cn-body-left",
                             "extractEntry should extract ASCII and UTF-8 Chinese entries from TAR");

        // Single-file GZ stream ("hello\n" RFC 1952 gzip bytes).
        const QByteArray gzHello = QByteArray::fromHex("1f8b0800000000000003cb48cdc9c9e7020020303a3606000000");
        const QString gzPath = directory.filePath(QStringLiteral("log.txt.gz"));
        failures += !require(writeFile(gzPath, gzHello), "single GZ fixture should be written");
        const auto gzRes = archivecompare::compareArchives(gzPath, gzPath);
        failures += !require(gzRes.ok && gzRes.differences.size() == 1
                             && gzRes.differences.first().status == archivecompare::Equal
                             && gzRes.differences.first().left.path == QStringLiteral("log.txt")
                             && gzRes.differences.first().left.uncompressedSize == 6,
                             "single-file GZ comparison should resolve inner name and exact size");
        const QString outGz = directory.filePath(QStringLiteral("ext_gz.txt"));
        QFile fGz(outGz);
        failures += !require(archivecompare::extractEntry(gzPath, QStringLiteral("log.txt"), outGz, 1024 * 1024, &extErr)
                             && fGz.open(QIODevice::ReadOnly) && fGz.readAll() == "hello\n",
                             "extractEntry should extract single-file GZ payload");

        // Generate TAR.GZ archives in-process via static libarchive writer (zero external host tools)
        const QString leftTgz = directory.filePath(QStringLiteral("left.tar.gz"));
        const QString rightTgz = directory.filePath(QStringLiteral("right.tar.gz"));
        const QString left7z = directory.filePath(QStringLiteral("left.7z"));
        const QString right7z = directory.filePath(QStringLiteral("right.7z"));

        const QVector<archivewriter::WriteOperation> leftOps = {
            {archivewriter::WriteOperation::PutBytes, QStringLiteral("sub/same.txt"), QByteArray("same-content-123")},
            {archivewriter::WriteOperation::PutBytes, QStringLiteral("sub/diff.txt"), QByteArray("left-ver")}
        };
        const QVector<archivewriter::WriteOperation> rightOps = {
            {archivewriter::WriteOperation::PutBytes, QStringLiteral("sub/same.txt"), QByteArray("same-content-123")},
            {archivewriter::WriteOperation::PutBytes, QStringLiteral("sub/diff.txt"), QByteArray("right-ver-mod")}
        };
        QString writeErr;
        failures += !require(archivewriter::modifyArchive(leftTgz, leftOps, &writeErr)
                             && archivewriter::modifyArchive(rightTgz, rightOps, &writeErr),
                             "test TAR.GZ archives should be generated via static libarchive writer");

        const auto tgzRes = archivecompare::compareArchives(leftTgz, rightTgz);
        failures += !require(tgzRes.ok
                             && statusCount(tgzRes.differences, archivecompare::Equal) == 1
                             && statusCount(tgzRes.differences, archivecompare::Different) == 1,
                             "TAR.GZ streaming gunzip comparison should detect 1 equal and 1 diff");

        const QString outTgz = directory.filePath(QStringLiteral("ext_tgz.txt"));
        QFile fTgz(outTgz);
        failures += !require(archivecompare::extractEntry(leftTgz, QStringLiteral("sub/same.txt"), outTgz, 1024 * 1024, &extErr)
                             && fTgz.open(QIODevice::ReadOnly) && fTgz.readAll() == "same-content-123",
                             "extractEntry should extract TAR.GZ payload");

        // Embedded deterministic 2-file 7z fixtures (sub/same.txt & sub/diff.txt) decoded by static libarchive
        const QByteArray left7zBytes = QByteArray::fromHex(
            "377abcaf271c000479a6313d7d00000000000000210000000000000048902098"
            "6c6566742d76657273616d652d636f6e74656e742d3132330000813307ae3198"
            "b921b7a7ec70037dc55a6ef44e070c95840a12891278ad4d35e45acbaf0d550b"
            "d94d34839db4485feebfe35e2f1b3e63d863d8988657a36202ff1bfaf6b9e4fa"
            "382f0b1ebfe0b2804c1a5f7290d854c7dfb2397559a97a8b3e287c7000170618"
            "01096500070b01000123030101055d001000000c80860a0195e3bee10000");
        const QByteArray right7zBytes = QByteArray::fromHex(
            "377abcaf271c0004261d955680000000000000002100000000000000dc34dbc4"
            "72696768742d7665722d6d6f6473616d652d636f6e74656e742d313233000081"
            "3307ae31991de10f5731efcdc9eb2548b8f2c4a2e2dcea4789321cd4af48e451"
            "85a6ee2edb07782253fa07ec888dcda96366cf8a7c3f949aae36baf0b6710b27"
            "205e81668637548f793102360a7fd83b7871cc996a17524db7ea1ff3145aac00"
            "17061d01096300070b01000123030101055d001000000c80860a019512eb670000");
        failures += !require(writeFile(left7z, left7zBytes) && writeFile(right7z, right7zBytes),
                             "embedded 7z fixtures should be written");
        const auto sevenZRes = archivecompare::compareArchives(left7z, right7z);
        failures += !require(sevenZRes.ok
                             && statusCount(sevenZRes.differences, archivecompare::Equal) == 1
                             && statusCount(sevenZRes.differences, archivecompare::Different) == 1,
                             "7z static libarchive comparison should detect 1 equal and 1 diff");

        const auto crossRes = archivecompare::compareArchives(leftTgz, left7z);
        failures += !require(crossRes.ok
                             && crossRes.differences.size() == 2
                             && statusCount(crossRes.differences, archivecompare::Equal) == 2,
                             "cross-format TAR.GZ vs 7z with identical files must compare as Equal");

        const QString out7z = directory.filePath(QStringLiteral("ext_7z.txt"));
        QFile f7z(out7z);
        failures += !require(archivecompare::extractEntry(left7z, QStringLiteral("sub/diff.txt"), out7z, 1024 * 1024, &extErr)
                             && f7z.open(QIODevice::ReadOnly) && f7z.readAll() == "left-ver",
                             "extractEntry should extract 7z payload");

        // Corrupted .7z and .rar must return Chinese diagnostics.
        const QString bad7z = directory.filePath(QStringLiteral("corrupt.7z"));
        const QString badRar = directory.filePath(QStringLiteral("corrupt.rar"));
        failures += !require(writeFile(bad7z, QByteArray("7z\xbc\xaf\x27\x1c" "corrupt", 13))
                             && writeFile(badRar, QByteArray("Rar!\x1a\x07\x00" "corrupt", 14)),
                             "corrupt 7z/rar fixtures should be written");
        const auto bad7zRes = archivecompare::compareArchives(bad7z, leftTgz);
        const auto badRarRes = archivecompare::compareArchives(badRar, leftTgz);
        failures += !require(!bad7zRes.ok && bad7zRes.error.contains(QString::fromUtf8("无法读取归档"))
                             && !badRarRes.ok && badRarRes.error.contains(QString::fromUtf8("无法读取归档")),
                             "corrupted 7z and rar archives should return Chinese diagnostics");
    }

    // V5.9-4 & v7.8.0 Track D: Real encrypted ZIP (ZipCrypto, WinZip AES-128, WinZip AES-256)
    // + callback retries + wrong/missing password diagnostics + encrypted 7z/RAR guidance
    {
        const QString secretPwd = QStringLiteral("Compare@2026!");
        const QString wrongPwd = QStringLiteral("WrongPass999");
        const QString cnSecretName = QString::fromUtf8("机密/数据.txt");
        const QByteArray secretBodyA("top-secret-payload-alpha-2026");
        const QByteArray secretBodyB("top-secret-payload-beta-changed");

        const QString plainRefPath = directory.filePath(QStringLiteral("plain_ref.zip"));
        failures += !require(
            writeEncryptedZipFixture(plainRefPath, {{cnSecretName, secretBodyA}}, QString(), nullptr),
            "plain reference ZIP fixture should be written via libarchive");

        const struct {
            const char* mode;
            const char* fileTag;
        } modes[] = {
            {"traditional", "zipcrypto"},
            {"aes128", "aes128"},
            {"aes256", "aes256"},
        };

        for (const auto& m : modes) {
            const QString encZipA = directory.filePath(QStringLiteral("enc_%1_a.zip").arg(QString::fromLatin1(m.fileTag)));
            const QString encZipB = directory.filePath(QStringLiteral("enc_%1_b.zip").arg(QString::fromLatin1(m.fileTag)));
            failures += !require(
                writeEncryptedZipFixture(encZipA, {{cnSecretName, secretBodyA}}, secretPwd, m.mode)
                    && writeEncryptedZipFixture(encZipB, {{cnSecretName, secretBodyB}}, secretPwd, m.mode),
                "encrypted ZIP fixtures should be written via libarchive");

            // 1) No password: compareArchives exposes metadata + PasswordRequired status,
            //    and MUST NOT falsely report unverified encrypted entries as Equal.
            const auto noPwdCmp = archivecompare::compareArchives(encZipA, encZipA);
            failures += !require(noPwdCmp.ok && noPwdCmp.differences.size() == 1
                                     && archivecompare::isEntryEncrypted(noPwdCmp.differences.first().left)
                                     && noPwdCmp.differences.first().status == archivecompare::Different
                                     && !archivecompare::archiveResultEqual(noPwdCmp)
                                     && noPwdCmp.authStatus == archivecompare::ArchiveAuthStatus::PasswordRequired
                                     && noPwdCmp.leftNeedsPassword,
                                 "encrypted ZIP compare without passphrase must report PasswordRequired and never claim Equal");

            // 1b) Two different same-length encrypted payloads without password must report Different
            const QString encSameLenA = directory.filePath(QStringLiteral("enc_%1_sl_a.zip").arg(QString::fromLatin1(m.fileTag)));
            const QString encSameLenB = directory.filePath(QStringLiteral("enc_%1_sl_b.zip").arg(QString::fromLatin1(m.fileTag)));
            failures += !require(
                writeEncryptedZipFixture(encSameLenA, {{cnSecretName, QByteArray("SECRET_A")}}, secretPwd, m.mode)
                    && writeEncryptedZipFixture(encSameLenB, {{cnSecretName, QByteArray("SECRET_B")}}, secretPwd, m.mode),
                "same-length encrypted ZIP fixtures should be written");
            const auto noPwdDiffLen = archivecompare::compareArchives(encSameLenA, encSameLenB);
            failures += !require(noPwdDiffLen.ok && noPwdDiffLen.differences.size() == 1
                                     && noPwdDiffLen.differences.first().status == archivecompare::Different
                                     && !archivecompare::archiveResultEqual(noPwdDiffLen),
                                 "different same-length encrypted ZIPs without password must never falsely report Equal");

            QVector<archivecompare::ArchiveEntry> metaOnly;
            QString metaErr;
            failures += !require(archivecompare::listArchiveEntryMetadata(plainRefPath, &metaOnly, &metaErr)
                                     && metaOnly.size() == 1 && metaOnly.first().crc32 == 0,
                                 "listArchiveEntryMetadata should enumerate entries without full decompression");

            // 2) No password: extractEntry & extractSubtree return PasswordRequired and write nothing
            QString noPwdErr;
            archivecompare::ArchiveAuthStatus noPwdAuth = archivecompare::ArchiveAuthStatus::None;
            const QString noPwdOut = directory.filePath(QStringLiteral("nopwd_%1.txt").arg(QString::fromLatin1(m.fileTag)));
            failures += !require(
                !archivecompare::extractEntry(encZipA, cnSecretName, noPwdOut, 1024 * 1024, &noPwdErr,
                                              QString(), {}, &noPwdAuth)
                    && noPwdAuth == archivecompare::ArchiveAuthStatus::PasswordRequired
                    && noPwdErr.contains(QString::fromUtf8("密码"))
                    && !QFileInfo::exists(noPwdOut),
                "extractEntry on encrypted ZIP without password must return PasswordRequired");

            const QString noPwdSubDir = directory.filePath(QStringLiteral("nopwd_sub_%1").arg(QString::fromLatin1(m.fileTag)));
            const auto noPwdSubRes = archivecompare::extractSubtree(encZipA, QStringLiteral("机密"), true, noPwdSubDir);
            failures += !require(!noPwdSubRes.ok
                                     && noPwdSubRes.authStatus == archivecompare::ArchiveAuthStatus::PasswordRequired
                                     && noPwdSubRes.error.contains(QString::fromUtf8("密码")),
                                 "extractSubtree on encrypted ZIP without password must return PasswordRequired");

            // 3) Wrong password: compareArchives, extractEntry, extractSubtree return WrongPassword
            archivecompare::ArchiveCompareOptions wrongOpts;
            wrongOpts.leftPassphrase = wrongPwd;
            wrongOpts.rightPassphrase = wrongPwd;
            const auto wrongCmp = archivecompare::compareArchives(encZipA, encZipB, wrongOpts);
            failures += !require(!wrongCmp.ok
                                     && wrongCmp.authStatus == archivecompare::ArchiveAuthStatus::WrongPassword
                                     && wrongCmp.error.contains(QString::fromUtf8("密码错误")),
                                 "compareArchives with wrong password must return WrongPassword");

            QString wrongErr;
            archivecompare::ArchiveAuthStatus wrongAuth = archivecompare::ArchiveAuthStatus::None;
            const QString wrongOut = directory.filePath(QStringLiteral("wrong_%1.txt").arg(QString::fromLatin1(m.fileTag)));
            failures += !require(
                !archivecompare::extractEntry(encZipA, cnSecretName, wrongOut, 1024 * 1024, &wrongErr,
                                              wrongPwd, {}, &wrongAuth)
                    && wrongAuth == archivecompare::ArchiveAuthStatus::WrongPassword
                    && wrongErr.contains(QString::fromUtf8("密码错误"))
                    && !QFileInfo::exists(wrongOut),
                "extractEntry with wrong password must return WrongPassword and leave no output file");

            // 4) Correct password: compare encrypted vs plain (Equal!), encrypted vs modified (Different!), and extract exact bytes
            archivecompare::ArchiveCompareOptions okOpts;
            okOpts.leftPassphrase = secretPwd;
            const auto encVsPlain = archivecompare::compareArchives(encZipA, plainRefPath, okOpts);
            failures += !require(encVsPlain.ok && encVsPlain.differences.size() == 1
                                     && encVsPlain.differences.first().status == archivecompare::Equal
                                     && encVsPlain.authStatus == archivecompare::ArchiveAuthStatus::Unlocked
                                     && encVsPlain.differences.first().left.crc32 == calcZipCrc32(secretBodyA),
                                 "encrypted ZIP with correct password should match identical plain ZIP by decrypted CRC32");

            okOpts.rightPassphrase = secretPwd;
            const auto encVsDiff = archivecompare::compareArchives(encZipA, encZipB, okOpts);
            failures += !require(encVsDiff.ok && encVsDiff.differences.size() == 1
                                     && encVsDiff.differences.first().status == archivecompare::Different,
                                 "two encrypted ZIPs with different content should compare as Different when decrypted");

            QString okExtErr;
            archivecompare::ArchiveAuthStatus okExtAuth = archivecompare::ArchiveAuthStatus::None;
            const QString okOut = directory.filePath(QStringLiteral("ok_%1.txt").arg(QString::fromLatin1(m.fileTag)));
            QFile okFile(okOut);
            failures += !require(
                archivecompare::extractEntry(encZipA, cnSecretName, okOut, 1024 * 1024, &okExtErr,
                                             secretPwd, {}, &okExtAuth)
                    && okExtAuth == archivecompare::ArchiveAuthStatus::Unlocked
                    && okFile.open(QIODevice::ReadOnly)
                    && okFile.readAll() == secretBodyA,
                "extractEntry with correct password must decrypt exact bytes");

            // 5) Passphrase callback: attempt 1 returns wrong password, attempt 2 returns correct password
            int cbCalls = 0;
            QString cbErr;
            archivecompare::ArchiveAuthStatus cbAuth = archivecompare::ArchiveAuthStatus::None;
            const QString cbOut = directory.filePath(QStringLiteral("cb_%1.txt").arg(QString::fromLatin1(m.fileTag)));
            QFile cbFile(cbOut);
            auto cb = [&](const QString& archivePathArg, int attempt) -> QString {
                ++cbCalls;
                if (archivePathArg != encZipA) return QString();
                return attempt == 1 ? wrongPwd : secretPwd;
            };
            archivecompare::ArchiveExtractOptions subOpts;
            subOpts.passphraseCallback = cb;
            const QString subDir = directory.filePath(QStringLiteral("sub_%1").arg(QString::fromLatin1(m.fileTag)));
            const auto subRes = archivecompare::extractSubtree(encZipA, QString::fromUtf8("机密"), true, subDir, subOpts);
            QFile subOutFile(subDir + QStringLiteral("/") + cnSecretName);
            failures += !require(subRes.ok && subRes.filesExtracted == 1
                                     && subRes.authStatus == archivecompare::ArchiveAuthStatus::Unlocked
                                     && cbCalls >= 2
                                     && subOutFile.open(QIODevice::ReadOnly)
                                     && subOutFile.readAll() == secretBodyA,
                                 "extractSubtree passphrase callback should retry after wrong attempt and decrypt cleanly");

            // Also verify archivewriter continues rejecting writes to encrypted ZIPs
            QString modErr;
            failures += !require(
                !archivewriter::deleteEntryFromArchive(encZipA, cnSecretName, false, &modErr)
                    && modErr.contains(QString::fromUtf8("加密")),
                "archivewriter must continue rejecting modifications to encrypted ZIPs");
            Q_UNUSED(cbErr);
            Q_UNUSED(cbAuth);
            Q_UNUSED(cbOut);
            Q_UNUSED(cbFile);
        }

        // 6) Encrypted 7z and RAR must return exact friendly Chinese guidance without crashing
        const QString enc7zPath = directory.filePath(QStringLiteral("encrypted_hdr.7z"));
        const QString encRarPath = directory.filePath(QStringLiteral("encrypted_hdr.rar"));
        failures += !require(writeFile(enc7zPath, buildEncrypted7zFixture())
                                 && writeFile(encRarPath, buildEncryptedRar4Fixture()),
                             "encrypted 7z and RAR4 fixtures should be written");
        const QString expected7zRarMsg =
            QString::fromUtf8("该 7z/RAR 归档已加密，请先使用解压软件输入密码解压后再进行比较。");
        const auto res7zEnc = archivecompare::compareArchives(enc7zPath, plainRefPath);
        const auto resRarEnc = archivecompare::compareArchives(encRarPath, plainRefPath);
        failures += !require(!res7zEnc.ok
                                 && res7zEnc.authStatus == archivecompare::ArchiveAuthStatus::UnsupportedEncryptedFormat
                                 && res7zEnc.error == expected7zRarMsg,
                             "encrypted 7z archive must return UnsupportedEncryptedFormat and friendly Chinese guidance");
        failures += !require(!resRarEnc.ok
                                 && resRarEnc.authStatus == archivecompare::ArchiveAuthStatus::UnsupportedEncryptedFormat
                                 && resRarEnc.error == expected7zRarMsg,
                             "encrypted RAR archive must return UnsupportedEncryptedFormat and friendly Chinese guidance");
    }

    // v6.2.0-4b: Safe subtree extraction, path-traversal blocking, and total-byte cap
    {
        failures += !require(archivecompare::sanitizeRelativeArchivePath(QStringLiteral("../evil.txt")).isEmpty()
                                 && archivecompare::sanitizeRelativeArchivePath(QStringLiteral("a/../../b.txt")).isEmpty()
                                 && archivecompare::sanitizeRelativeArchivePath(QStringLiteral("C:/abs.txt")).isEmpty()
                                 && archivecompare::sanitizeRelativeArchivePath(QStringLiteral("//host/share/x")).isEmpty()
                                 && archivecompare::sanitizeRelativeArchivePath(QStringLiteral("sub/ok.txt"))
                                     == QStringLiteral("sub/ok.txt"),
                             "sanitizeRelativeArchivePath should reject traversal/absolute paths and keep safe paths");

        auto buildTar = [](const QVector<QPair<QString, QByteArray>>& items) {
            QByteArray tar;
            for (const auto& entry : items) {
                QByteArray header(512, '\0');
                const QByteArray name = entry.first.toUtf8();
                header.replace(0, qMin(name.size(), 99), name.left(99));
                header.replace(100, 8, QByteArray("0000644\0", 8));
                header.replace(108, 8, QByteArray("0000000\0", 8));
                header.replace(116, 8, QByteArray("0000000\0", 8));
                header.replace(124, 12, QByteArray::number(entry.second.size(), 8).rightJustified(11, '0') + '\0');
                header.replace(136, 12, QByteArray("14500000000\0", 12));
                header.replace(148, 8, QByteArray("        ", 8));
                header[156] = '0';
                header.replace(257, 6, QByteArray("ustar\0", 6));
                header.replace(263, 2, QByteArray("00", 2));
                quint32 sum = 0;
                for (int i = 0; i < 512; ++i) sum += static_cast<unsigned char>(header[i]);
                header.replace(148, 8, QByteArray::number(sum, 8).rightJustified(6, '0') + QByteArray("\0 ", 2));
                tar += header;
                tar += entry.second;
                const int pad = (512 - (entry.second.size() % 512)) % 512;
                if (pad > 0) tar += QByteArray(pad, '\0');
            }
            tar += QByteArray(1024, '\0');
            return tar;
        };

        const QString subtreeTar = directory.filePath(QStringLiteral("subtree.tar"));
        failures += !require(writeFile(subtreeTar, buildTar({
                                           {QStringLiteral("pkg/a.txt"), QByteArray("alpha-123")},
                                           {QStringLiteral("pkg/nested/b.txt"), QByteArray("beta-456")},
                                           {QStringLiteral("other/skip.txt"), QByteArray("skip-me")}
                                       })),
                             "subtree TAR fixture should be written");

        const QString outDir = directory.filePath(QStringLiteral("subtree_out"));
        const auto subRes = archivecompare::extractSubtree(
            subtreeTar, QStringLiteral("pkg"), true, outDir);
        QFile fA(outDir + QStringLiteral("/pkg/a.txt"));
        QFile fB(outDir + QStringLiteral("/pkg/nested/b.txt"));
        failures += !require(subRes.ok && subRes.filesExtracted == 2
                                 && fA.open(QIODevice::ReadOnly) && fA.readAll() == "alpha-123"
                                 && fB.open(QIODevice::ReadOnly) && fB.readAll() == "beta-456"
                                 && !QFileInfo::exists(outDir + QStringLiteral("/other/skip.txt")),
                             "extractSubtree should extract matching folder subtree cleanly without unrelated entries");

        archivecompare::ArchiveExtractOptions tinyCap;
        tinyCap.maxFileBytes = 0;
        tinyCap.maxTotalBytes = 10;
        const auto capRes = archivecompare::extractSubtree(
            subtreeTar, QStringLiteral("pkg"), true, directory.filePath(QStringLiteral("cap_out")), tinyCap);
        failures += !require(!capRes.ok && !capRes.error.isEmpty(),
                             "extractSubtree must enforce maxTotalBytes even when maxFileBytes is 0");

        // v6.5.0-1: isDirectoryPrefix=false must NOT match child entries under a directory with the same name
        const auto nonDirRes = archivecompare::extractSubtree(
            subtreeTar, QStringLiteral("pkg"), false, directory.filePath(QStringLiteral("nondir_out")));
        failures += !require(!nonDirRes.ok && nonDirRes.filesExtracted == 0,
                             "extractSubtree with isDirectoryPrefix=false must not silently match subtree children");

        const QString evilTar = directory.filePath(QStringLiteral("evil.tar"));
        failures += !require(writeFile(evilTar, buildTar({
                                           {QStringLiteral("../escape.txt"), QByteArray("pwn")}
                                       })),
                             "path traversal TAR fixture should be written");
        const QString safeBox = directory.filePath(QStringLiteral("safe_box/inner"));
        const auto evilRes = archivecompare::extractSubtree(evilTar, QString(), true, safeBox);
        failures += !require(!evilRes.ok && evilRes.error.contains(QString::fromUtf8("路径"))
                                 && !QFileInfo::exists(directory.filePath(QStringLiteral("safe_box/escape.txt"))),
                             "extractSubtree must reject path traversal entries and write nothing outside target");
    }

    // v6.6.0-2 Track 4B regressions: local DOS timestamp (no 8h UTC shift), compressionMethodName
    {
        const quint16 dosDate = static_cast<quint16>(((2024 - 1980) << 9) | (6 << 5) | 15);
        const quint16 dosTime = static_cast<quint16>((14 << 11) | (30 << 5) | (20 / 2));
        const quint32 dosTs = (static_cast<quint32>(dosDate) << 16) | dosTime;
        const qint64 localMs = archivecompare::dosTimestampToMs(dosTs);
        const QDateTime dt = QDateTime::fromMSecsSinceEpoch(localMs);
        failures += !require(localMs > 0
                                 && dt.date() == QDate(2024, 6, 15)
                                 && dt.time() == QTime(14, 30, 20),
                             "dosTimestampToMs should preserve local wall-clock time without UTC offset drift");
        failures += !require(archivecompare::compressionMethodName(0) == QStringLiteral("Store")
                                 && archivecompare::compressionMethodName(8) == QStringLiteral("Deflate")
                                 && archivecompare::compressionMethodName(14) == QStringLiteral("LZMA")
                                 && archivecompare::compressionMethodName(93) == QStringLiteral("Zstd"),
                             "compressionMethodName should translate numeric ZIP methods to human names");
    }

    // v7.2.0 audit regressions: ZIP CRC32 verification & forged oversized compressedSize rejection
    {
        auto buildStoredZip = [](const QByteArray& name, const QByteArray& payload,
                                 quint32 declaredCrc, quint32 declaredCompSize, quint32 declaredUncompSize) {
            QByteArray zip;
            append32(&zip, 0x04034b50u);
            append16(&zip, 20);
            append16(&zip, 0x0800u);
            append16(&zip, 0);
            append16(&zip, 0);
            append16(&zip, 0);
            append32(&zip, declaredCrc);
            append32(&zip, declaredCompSize);
            append32(&zip, declaredUncompSize);
            append16(&zip, static_cast<quint16>(name.size()));
            append16(&zip, 0);
            zip += name;
            zip += payload;
            const quint32 cdOffset = static_cast<quint32>(zip.size());
            QByteArray cd;
            append32(&cd, 0x02014b50u);
            append16(&cd, 20);
            append16(&cd, 20);
            append16(&cd, 0x0800u);
            append16(&cd, 0);
            append16(&cd, 0);
            append16(&cd, 0);
            append32(&cd, declaredCrc);
            append32(&cd, declaredCompSize);
            append32(&cd, declaredUncompSize);
            append16(&cd, static_cast<quint16>(name.size()));
            append16(&cd, 0);
            append16(&cd, 0);
            append16(&cd, 0);
            append16(&cd, 0);
            append32(&cd, 0);
            append32(&cd, 0);
            cd += name;
            zip += cd;
            append32(&zip, 0x06054b50u);
            append16(&zip, 0);
            append16(&zip, 0);
            append16(&zip, 1);
            append16(&zip, 1);
            append32(&zip, static_cast<quint32>(cd.size()));
            append32(&zip, cdOffset);
            append16(&zip, 0);
            return zip;
        };

        const QString badCrcZip = directory.filePath(QStringLiteral("bad_crc.zip"));
        const QString badCrcOut = directory.filePath(QStringLiteral("bad_crc_out.txt"));
        failures += !require(writeFile(badCrcZip, buildStoredZip("note.txt", "hello world", 0xdeadbeefu, 11, 11)),
                             "corrupted CRC32 ZIP fixture should be written");
        QString err;
        failures += !require(!archivecompare::extractEntry(badCrcZip, QStringLiteral("note.txt"), badCrcOut, 1024 * 1024, &err)
                                 && err.contains(QStringLiteral("CRC32"))
                                 && !QFileInfo::exists(badCrcOut),
                             "extractEntry must reject STORED ZIP entry with mismatched CRC32");

        const QString forgedCompZip = directory.filePath(QStringLiteral("forged_comp.zip"));
        const QString forgedCompOut = directory.filePath(QStringLiteral("forged_comp_out.txt"));
        failures += !require(writeFile(forgedCompZip, buildStoredZip("bomb.txt", "tiny", 0x12345678u, 50u * 1024u * 1024u, 4)),
                             "forged compressedSize ZIP fixture should be written");
        err.clear();
        failures += !require(!archivecompare::extractEntry(forgedCompZip, QStringLiteral("bomb.txt"), forgedCompOut, 1024 * 1024, &err)
                                 && err.contains(QString::fromUtf8("安全上限"))
                                 && !QFileInfo::exists(forgedCompOut),
                             "extractEntry must reject forged oversized compressedSize before reading");
    }

    // v7.7.1 P1-1D: Static libarchive format recognition (.tar.bz2/.tar.xz) & real 7z/RAR decoding
    {
        failures += !require(archivecompare::isSupportedArchivePath(QStringLiteral("release.tar.bz2"))
                                 && archivecompare::isSupportedArchivePath(QStringLiteral("release.tbz2"))
                                 && archivecompare::isSupportedArchivePath(QStringLiteral("release.tar.xz"))
                                 && archivecompare::isSupportedArchivePath(QStringLiteral("release.txz")),
                             "isSupportedArchivePath must recognize tar.bz2/tbz2/tar.xz/txz");

        QDir probeDir(QCoreApplication::applicationDirPath());
        QString realArchiveDir;
        for (int depth = 0; depth < 6; ++depth) {
            const QString candidate = probeDir.filePath(QStringLiteral("_real_samples/08_archive"));
            if (QFileInfo::exists(candidate)) {
                realArchiveDir = candidate;
                break;
            }
            if (!probeDir.cdUp()) break;
        }
        const QString real7z = realArchiveDir.isEmpty() ? QString() : realArchiveDir + QStringLiteral("/eng_bin_23mb.7z");
        const QString realRar = realArchiveDir.isEmpty() ? QString() : realArchiveDir + QStringLiteral("/fpga_golden_bit_9mb.rar");
        if (!real7z.isEmpty() && QFileInfo::exists(real7z)) {
            QVector<archivecompare::ArchiveEntry> entries7z;
            QString err7z;
            failures += !require(archivecompare::listArchiveEntries(real7z, &entries7z, &err7z)
                                     && !entries7z.isEmpty(),
                                 "static libarchive + liblzma must decode real LZMA/LZMA2 7z archive");
        }
        if (!realRar.isEmpty() && QFileInfo::exists(realRar)) {
            QVector<archivecompare::ArchiveEntry> entriesRar;
            QString errRar;
            failures += !require(archivecompare::listArchiveEntries(realRar, &entriesRar, &errRar)
                                     && !entriesRar.isEmpty(),
                                 "static libarchive must decode real RAR archive cleanly");
        }
    }

    // v9.0.0 Batch 1: Static libarchive ZSTD & LZ4 support (.tar.zst, .zst, .tar.lz4, .lz4, Zstd-ZIP method 93)
    {
        failures += !require(archivecompare::isSupportedArchivePath(QStringLiteral("pkg.tar.zst"))
                                 && archivecompare::isSupportedArchivePath(QStringLiteral("pkg.tzst"))
                                 && archivecompare::isSupportedArchivePath(QStringLiteral("log.txt.zst"))
                                 && archivecompare::isSupportedArchivePath(QStringLiteral("pkg.tar.lz4"))
                                 && archivecompare::isSupportedArchivePath(QStringLiteral("log.txt.lz4"))
                                 && archivecompare::archiveFormatName(QStringLiteral("pkg.tar.zst")) == QStringLiteral("TAR.ZST")
                                 && archivecompare::archiveFormatName(QStringLiteral("log.txt.zst")) == QStringLiteral("ZST")
                                 && archivecompare::archiveFormatName(QStringLiteral("pkg.tar.lz4")) == QStringLiteral("TAR.LZ4")
                                 && archivecompare::archiveFormatName(QStringLiteral("log.txt.lz4")) == QStringLiteral("LZ4"),
                             "ZSTD/LZ4 archive path recognition and format naming must be enabled");

        const auto writeTarFiltered = [](const QString& outPath,
                                         bool useZstd,
                                         const QVector<QPair<QString, QByteArray>>& items) -> bool {
            struct archive* a = archive_write_new();
            if (!a) return false;
            const int filterRc = useZstd ? archive_write_add_filter_zstd(a) : archive_write_add_filter_lz4(a);
            if (filterRc != ARCHIVE_OK
                || archive_write_set_format_pax_restricted(a) != ARCHIVE_OK
                || archive_write_open_filename_w(a, QDir::toNativeSeparators(outPath).toStdWString().c_str()) != ARCHIVE_OK) {
                archive_write_free(a);
                return false;
            }
            for (const auto& item : items) {
                struct archive_entry* e = archive_entry_new();
                archive_entry_set_pathname_utf8(e, item.first.toUtf8().constData());
                archive_entry_set_size(e, item.second.size());
                archive_entry_set_filetype(e, AE_IFREG);
                archive_entry_set_perm(e, 0644);
                const bool ok = (archive_write_header(a, e) == ARCHIVE_OK
                                 && archive_write_data(a, item.second.constData(), static_cast<size_t>(item.second.size()))
                                        == static_cast<la_ssize_t>(item.second.size()));
                archive_entry_free(e);
                if (!ok) {
                    archive_write_free(a);
                    return false;
                }
            }
            const bool closed = (archive_write_close(a) == ARCHIVE_OK);
            archive_write_free(a);
            return closed;
        };

        const auto writeRawFiltered = [](const QString& outPath,
                                         bool useZstd,
                                         const QByteArray& payload) -> bool {
            struct archive* a = archive_write_new();
            if (!a) return false;
            const int filterRc = useZstd ? archive_write_add_filter_zstd(a) : archive_write_add_filter_lz4(a);
            if (filterRc != ARCHIVE_OK
                || archive_write_set_format_raw(a) != ARCHIVE_OK
                || archive_write_open_filename_w(a, QDir::toNativeSeparators(outPath).toStdWString().c_str()) != ARCHIVE_OK) {
                archive_write_free(a);
                return false;
            }
            struct archive_entry* e = archive_entry_new();
            archive_entry_set_pathname(e, "data");
            archive_entry_set_size(e, payload.size());
            archive_entry_set_filetype(e, AE_IFREG);
            const bool ok = (archive_write_header(a, e) == ARCHIVE_OK
                             && archive_write_data(a, payload.constData(), static_cast<size_t>(payload.size()))
                                    == static_cast<la_ssize_t>(payload.size()));
            archive_entry_free(e);
            const bool closed = ok && (archive_write_close(a) == ARCHIVE_OK);
            archive_write_free(a);
            return closed;
        };

        const auto writeZstdZip = [](const QString& outPath,
                                     const QVector<QPair<QString, QByteArray>>& items) -> bool {
            struct archive* a = archive_write_new();
            if (!a) return false;
            if (archive_write_set_format_zip(a) != ARCHIVE_OK
                || archive_write_set_options(a, "zip:compression=zstd") != ARCHIVE_OK
                || archive_write_open_filename_w(a, QDir::toNativeSeparators(outPath).toStdWString().c_str()) != ARCHIVE_OK) {
                archive_write_free(a);
                return false;
            }
            for (const auto& item : items) {
                struct archive_entry* e = archive_entry_new();
                archive_entry_set_pathname_utf8(e, item.first.toUtf8().constData());
                archive_entry_set_size(e, item.second.size());
                archive_entry_set_filetype(e, AE_IFREG);
                archive_entry_set_perm(e, 0644);
                const bool ok = (archive_write_header(a, e) == ARCHIVE_OK
                                 && archive_write_data(a, item.second.constData(), static_cast<size_t>(item.second.size()))
                                        == static_cast<la_ssize_t>(item.second.size()));
                archive_entry_free(e);
                if (!ok) {
                    archive_write_free(a);
                    return false;
                }
            }
            const bool closed = (archive_write_close(a) == ARCHIVE_OK);
            archive_write_free(a);
            return closed;
        };

        // 1) .tar.zst compare & extract
        const QString zstTarA = directory.filePath(QStringLiteral("left.tar.zst"));
        const QString zstTarB = directory.filePath(QStringLiteral("right.tar.zst"));
        failures += !require(
            writeTarFiltered(zstTarA, true, {{QStringLiteral("same.txt"), "hello-zstd"}, {QStringLiteral("diff.txt"), "v1"}})
                && writeTarFiltered(zstTarB, true, {{QStringLiteral("same.txt"), "hello-zstd"}, {QStringLiteral("diff.txt"), "v2"}}),
            "write .tar.zst fixtures via static libarchive+zstd");
        const auto zstTarCmp = archivecompare::compareArchives(zstTarA, zstTarB);
        const QString zstTarOut = directory.filePath(QStringLiteral("out_tar_zst.txt"));
        QString zstErr;
        QFile zstOutF(zstTarOut);
        failures += !require(zstTarCmp.ok && zstTarCmp.differences.size() == 2
                                 && statusCount(zstTarCmp.differences, archivecompare::Equal) == 1
                                 && statusCount(zstTarCmp.differences, archivecompare::Different) == 1
                                 && archivecompare::extractEntry(zstTarA, QStringLiteral("same.txt"), zstTarOut, 1024 * 1024, &zstErr)
                                 && zstOutF.open(QIODevice::ReadOnly) && zstOutF.readAll() == "hello-zstd",
                             ".tar.zst comparison and extraction must work natively");

        // 2) single-file .zst compare & extract
        const QString rawZstA = directory.filePath(QStringLiteral("report.log.zst"));
        const QString rawZstB = directory.filePath(QStringLiteral("report.log.zst.b.zst"));
        const QString rawZstA2 = directory.filePath(QStringLiteral("sub_b/report.log.zst"));
        QDir().mkpath(directory.filePath(QStringLiteral("sub_b")));
        failures += !require(writeRawFiltered(rawZstA, true, "single-zstd-payload-A")
                                 && writeRawFiltered(rawZstA2, true, "single-zstd-payload-B"),
                             "write single-file .zst fixtures");
        Q_UNUSED(rawZstB);
        const auto rawZstCmp = archivecompare::compareArchives(rawZstA, rawZstA2);
        const QString rawZstOut = directory.filePath(QStringLiteral("out_raw_zst.txt"));
        QFile rawZstF(rawZstOut);
        failures += !require(rawZstCmp.ok && rawZstCmp.differences.size() == 1
                                 && rawZstCmp.differences.first().status == archivecompare::Different
                                 && rawZstCmp.differences.first().left.path == QStringLiteral("report.log")
                                 && archivecompare::extractEntry(rawZstA, QStringLiteral("report.log"), rawZstOut, 1024 * 1024, &zstErr)
                                 && rawZstF.open(QIODevice::ReadOnly) && rawZstF.readAll() == "single-zstd-payload-A",
                             "single-file .zst comparison and extraction must strip .zst suffix and decode payload");

        // 3) .tar.lz4 & single-file .lz4 compare & extract
        const QString lz4TarA = directory.filePath(QStringLiteral("left.tar.lz4"));
        const QString lz4TarB = directory.filePath(QStringLiteral("right.tar.lz4"));
        failures += !require(
            writeTarFiltered(lz4TarA, false, {{QStringLiteral("same.txt"), "hello-lz4"}, {QStringLiteral("diff.txt"), "L"}})
                && writeTarFiltered(lz4TarB, false, {{QStringLiteral("same.txt"), "hello-lz4"}, {QStringLiteral("diff.txt"), "R"}}),
            "write .tar.lz4 fixtures via static libarchive+lz4");
        const auto lz4TarCmp = archivecompare::compareArchives(lz4TarA, lz4TarB);
        const QString lz4TarOut = directory.filePath(QStringLiteral("out_tar_lz4.txt"));
        QFile lz4OutF(lz4TarOut);
        failures += !require(lz4TarCmp.ok && lz4TarCmp.differences.size() == 2
                                 && statusCount(lz4TarCmp.differences, archivecompare::Equal) == 1
                                 && statusCount(lz4TarCmp.differences, archivecompare::Different) == 1
                                 && archivecompare::extractEntry(lz4TarA, QStringLiteral("same.txt"), lz4TarOut, 1024 * 1024, &zstErr)
                                 && lz4OutF.open(QIODevice::ReadOnly) && lz4OutF.readAll() == "hello-lz4",
                             ".tar.lz4 comparison and extraction must work natively");

        const QString rawLz4A = directory.filePath(QStringLiteral("metrics.csv.lz4"));
        const QString rawLz4B = directory.filePath(QStringLiteral("sub_b/metrics.csv.lz4"));
        failures += !require(writeRawFiltered(rawLz4A, false, "k,v\na,1\n")
                                 && writeRawFiltered(rawLz4B, false, "k,v\na,1\n"),
                             "write single-file .lz4 fixtures");
        const auto rawLz4Cmp = archivecompare::compareArchives(rawLz4A, rawLz4B);
        failures += !require(rawLz4Cmp.ok && archivecompare::archiveResultEqual(rawLz4Cmp)
                                 && rawLz4Cmp.differences.size() == 1
                                 && rawLz4Cmp.differences.first().left.path == QStringLiteral("metrics.csv"),
                             "identical single-file .lz4 streams must compare as Equal");

        // 4) Zstd-compressed ZIP (method 93) compare & extract
        const QString zstdZipA = directory.filePath(QStringLiteral("zstd_a.zip"));
        const QString zstdZipB = directory.filePath(QStringLiteral("zstd_b.zip"));
        const QByteArray zipPayload(4096, 'Z');
        failures += !require(
            writeZstdZip(zstdZipA, {{QStringLiteral("big.txt"), zipPayload}})
                && writeZstdZip(zstdZipB, {{QStringLiteral("big.txt"), zipPayload + "!"}}),
            "write Zstd-compressed ZIP (method 93) fixtures");
        const auto zstdZipCmp = archivecompare::compareArchives(zstdZipA, zstdZipB);
        const QString zstdZipOut = directory.filePath(QStringLiteral("out_zstd_zip.txt"));
        QFile zstdZipF(zstdZipOut);
        failures += !require(zstdZipCmp.ok && zstdZipCmp.differences.size() == 1
                                 && zstdZipCmp.differences.first().status == archivecompare::Different
                                 && zstdZipCmp.differences.first().left.compressionMethod == 93
                                 && archivecompare::extractEntry(zstdZipA, QStringLiteral("big.txt"), zstdZipOut, 1024 * 1024, &zstErr)
                                 && zstdZipF.open(QIODevice::ReadOnly) && zstdZipF.readAll() == zipPayload,
                             "Zstd-compressed ZIP (method 93) must compare, report method 93, and extract accurately");
    }

    if (failures == 0) {
        std::cout << "All archive comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
