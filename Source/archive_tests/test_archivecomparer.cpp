#include "archivecomparer.h"
#include "archivereport.h"
#include "textcodec.h"
#include "textcodec.h"

#include <QCoreApplication>
#include <QFile>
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

    if (failures == 0) {
        std::cout << "All archive comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
