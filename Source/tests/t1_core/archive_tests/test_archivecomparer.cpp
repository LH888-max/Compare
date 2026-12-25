#include "archivecomparer.h"
#include "archiveextract.h"
#include "archivereport.h"
#include "archivewriter.h"
#include "textcodec.h"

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

#include <iostream>

namespace {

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

QByteArray centralEntry(const QString& path,
                        quint32 crc32,
                        quint64 size,
                        quint32 dosTimestamp,
                        bool zip64)
{
    const QByteArray name = path.toUtf8();
    QByteArray extra;
    if (zip64) {
        append16(&extra, 0x0001u);
        append16(&extra, 24);
        append64(&extra, size);
        append64(&extra, size);
        append64(&extra, 0);
    }
    QByteArray entry;
    append32(&entry, 0x02014b50u);
    append16(&entry, zip64 ? 45 : 20);
    append16(&entry, zip64 ? 45 : 20);
    append16(&entry, 0x0800u);
    append16(&entry, 0);
    append16(&entry, static_cast<quint16>(dosTimestamp & 0xffffu));
    append16(&entry, static_cast<quint16>(dosTimestamp >> 16));
    append32(&entry, crc32);
    append32(&entry, zip64 ? 0xffffffffu : static_cast<quint32>(size));
    append32(&entry, zip64 ? 0xffffffffu : static_cast<quint32>(size));
    append16(&entry, static_cast<quint16>(name.size()));
    append16(&entry, static_cast<quint16>(extra.size()));
    append16(&entry, 0);
    append16(&entry, 0);
    append16(&entry, 0);
    append32(&entry, 0);
    append32(&entry, zip64 ? 0xffffffffu : 0);
    entry += name;
    entry += extra;
    return entry;
}

QByteArray classicArchive(const QList<QByteArray>& entries)
{
    QByteArray central;
    for (int i = 0; i < entries.size(); ++i) {
        central += entries.at(i);
    }
    QByteArray archive = central;
    append32(&archive, 0x06054b50u);
    append16(&archive, 0);
    append16(&archive, 0);
    append16(&archive, static_cast<quint16>(entries.size()));
    append16(&archive, static_cast<quint16>(entries.size()));
    append32(&archive, static_cast<quint32>(central.size()));
    append32(&archive, 0);
    append16(&archive, 0);
    return archive;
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
    const QByteArray leftArchive = classicArchive(QList<QByteArray>()
        << centralEntry(QString::fromUtf8("目录/相同.txt"), 1, 10, timeA, false)
        << centralEntry(QStringLiteral("changed.bin"), 2, 20, timeA, false)
        << centralEntry(QStringLiteral("left-only.bin"), 3, 30, timeA, false));
    const QByteArray rightArchive = classicArchive(QList<QByteArray>()
        << centralEntry(QString::fromUtf8("目录/相同.txt"), 1, 10, timeB, false)
        << centralEntry(QStringLiteral("changed.bin"), 4, 20, timeA, false)
        << centralEntry(QStringLiteral("right-only.bin"), 5, 40, timeA, false));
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

    const quint64 largeSize = 5ull * 1024ull * 1024ull * 1024ull;
    const QByteArray zip64 = zip64Archive(
        centralEntry(QStringLiteral("large.bin"), 0x12345678u, largeSize, timeA, true));
    failures += !require(writeFile(leftPath, zip64) && writeFile(rightPath, zip64),
                         "ZIP64 fixtures should be written");
    result = archivecompare::compareArchives(leftPath, rightPath);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().status == archivecompare::Equal
                         && result.differences.first().left.uncompressedSize == largeSize,
                         "ZIP64 size and directory fields should retain values above 4GB");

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

    // V5.4-2: Non-UTF-8 flag (0x0000) GB18030 Chinese ZIP entry name should decode cleanly
    {
        const QString chinesePath = QString::fromUtf8("中文目录/测试说明.txt");
        const QByteArray gbName = textcodec::encodeText(
            chinesePath, textcodec::Encoding::Gb18030, false, QByteArray("\n"));
        QByteArray gbEntry;
        append32(&gbEntry, 0x02014b50u);
        append16(&gbEntry, 20);
        append16(&gbEntry, 20);
        append16(&gbEntry, 0x0000u); // No UTF-8 flag (classic Windows GBK ZIP)
        append16(&gbEntry, 0);
        append16(&gbEntry, 0);
        append16(&gbEntry, 0);
        append32(&gbEntry, 0x12345678u);
        append32(&gbEntry, 10);
        append32(&gbEntry, 10);
        append16(&gbEntry, static_cast<quint16>(gbName.size()));
        append16(&gbEntry, 0);
        append16(&gbEntry, 0);
        append16(&gbEntry, 0);
        append16(&gbEntry, 0);
        append32(&gbEntry, 0);
        append32(&gbEntry, 0);
        gbEntry += gbName;

        const QByteArray utf8Entry = centralEntry(chinesePath, 0x12345678u, 10, 0, false);
        failures += !require(writeFile(leftPath, classicArchive({gbEntry}))
                             && writeFile(rightPath, classicArchive({utf8Entry})),
                             "GB18030 and UTF-8 Chinese ZIP fixtures should be written");
        const auto zipEncRes = archivecompare::compareArchives(leftPath, rightPath);
        failures += !require(zipEncRes.ok && zipEncRes.differences.size() == 1
                                 && zipEncRes.differences.first().status == archivecompare::Equal
                                 && zipEncRes.differences.first().left.path == chinesePath
                                 && zipEncRes.differences.first().right.path == chinesePath,
                             "non-UTF-8 flag GB18030 ZIP entry name should decode as Chinese and match UTF-8 entry");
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

    // V5.9-4: Encrypted ZIP entry flag detection
    {
        const QString encPath = directory.filePath(QStringLiteral("encrypted.zip"));
        QByteArray encEntry;
        const QByteArray nameBytes = QByteArray("secret/data.txt");
        append32(&encEntry, 0x02014b50u);
        append16(&encEntry, 20);
        append16(&encEntry, 20);
        append16(&encEntry, 0x0801u); // UTF-8 + Encrypted (bit 0)
        append16(&encEntry, 0);
        append16(&encEntry, 0);
        append16(&encEntry, 0);
        append32(&encEntry, 0x11223344u);
        append32(&encEntry, 12);
        append32(&encEntry, 12);
        append16(&encEntry, static_cast<quint16>(nameBytes.size()));
        append16(&encEntry, 0);
        append16(&encEntry, 0);
        append16(&encEntry, 0);
        append16(&encEntry, 0);
        append32(&encEntry, 0);
        append32(&encEntry, 0);
        encEntry += nameBytes;
        failures += !require(writeFile(encPath, classicArchive({encEntry})),
                             "encrypted ZIP fixture should be written");
        const auto encRes = archivecompare::compareArchives(encPath, encPath);
        failures += !require(encRes.ok && encRes.differences.size() == 1
                                 && archivecompare::isEntryEncrypted(encRes.differences.first().left),
                             "encrypted ZIP entry should be detected via general purpose flag bit 0");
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

    if (failures == 0) {
        std::cout << "All archive comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
