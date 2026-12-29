#include "appversion.h"
#include "archivewriter.h"
#include "commandline.h"
#include "filecomparer.h"
#include "foldercomparer.h"
#include "formatregistry.h"
#include "workflowrouter.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QVector>

#include <iostream>
#include <filesystem>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
}

bool setModifiedTime(const QString& path, qint64 milliseconds)
{
    QFile file(path);
    return file.open(QIODevice::ReadWrite)
        && file.setFileTime(QDateTime::fromMSecsSinceEpoch(milliseconds, Qt::UTC),
                            QFileDevice::FileModificationTime);
}

bool copyFile(const QString& source, const QString& target)
{
    QFile::remove(target);
    return QFile::copy(source, target);
}

bool patchPeTimestamp(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite) || !file.seek(0x3c)) {
        return false;
    }
    const QByteArray offsetBytes = file.read(4);
    if (offsetBytes.size() != 4) {
        return false;
    }
    const quint32 peOffset = static_cast<unsigned char>(offsetBytes.at(0))
        | (static_cast<quint32>(static_cast<unsigned char>(offsetBytes.at(1))) << 8)
        | (static_cast<quint32>(static_cast<unsigned char>(offsetBytes.at(2))) << 16)
        | (static_cast<quint32>(static_cast<unsigned char>(offsetBytes.at(3))) << 24);
    if (!file.seek(static_cast<qint64>(peOffset) + 8)) {
        return false;
    }
    QByteArray timestamp = file.read(4);
    if (timestamp.size() != 4) {
        return false;
    }
    timestamp[0] = static_cast<char>(timestamp.at(0) ^ 1);
    return file.seek(static_cast<qint64>(peOffset) + 8)
        && file.write(timestamp) == timestamp.size();
}

int runCommand(const QStringList& arguments, QString* output, QString* errors)
{
    output->clear();
    errors->clear();
    QTextStream outputStream(output);
    QTextStream errorStream(errors);
    return commandline::run(arguments, &outputStream, &errorStream);
}

QJsonObject parseJson(const QString& output)
{
    return QJsonDocument::fromJson(output.trimmed().toUtf8()).object();
}

void append16(QByteArray* data, quint16 value)
{
    data->append(static_cast<char>(value & 0xffu));
    data->append(static_cast<char>((value >> 8) & 0xffu));
}

void append32(QByteArray* data, quint32 value)
{
    append16(data, static_cast<quint16>(value & 0xffffu));
    append16(data, static_cast<quint16>(value >> 16));
}

void appendBigEndian32(QByteArray* data, quint32 value)
{
    data->append(static_cast<char>((value >> 24) & 0xffu));
    data->append(static_cast<char>((value >> 16) & 0xffu));
    data->append(static_cast<char>((value >> 8) & 0xffu));
    data->append(static_cast<char>(value & 0xffu));
}

QByteArray mediaMp3(const QString& title)
{
    const QByteArray payload = QByteArray(1, '\3') + title.toUtf8();
    QByteArray frame("TIT2", 4);
    appendBigEndian32(&frame, payload.size());
    frame += QByteArray(2, '\0');
    frame += payload;
    QByteArray data("ID3\3\0\0", 6);
    data.append(static_cast<char>((frame.size() >> 21) & 0x7f));
    data.append(static_cast<char>((frame.size() >> 14) & 0x7f));
    data.append(static_cast<char>((frame.size() >> 7) & 0x7f));
    data.append(static_cast<char>(frame.size() & 0x7f));
    data += frame;
    data += QByteArray("audio");
    return data;
}

QByteArray mediaOpus(const QString& title)
{
    QByteArray head("OpusHead", 8);
    head.append('\1');
    head.append('\2');
    append16(&head, 312);
    append32(&head, 48000);
    head += QByteArray(3, '\0');
    QByteArray tags("OpusTags", 8);
    const QByteArray vendor("BinaryFileComparer tests");
    append32(&tags, vendor.size());
    tags += vendor;
    append32(&tags, 1);
    const QByteArray comment = QByteArray("TITLE=") + title.toUtf8();
    append32(&tags, comment.size());
    tags += comment;
    QByteArray page("OggS", 4);
    page += QByteArray(22, '\0');
    page[5] = '\2';
    page.append('\2');
    page.append(static_cast<char>(head.size()));
    page.append(static_cast<char>(tags.size()));
    page += head;
    page += tags;
    return page;
}

QByteArray mp4Atom(const QByteArray& type, const QByteArray& payload)
{
    QByteArray atom;
    appendBigEndian32(&atom, 8 + payload.size());
    atom += type;
    atom += payload;
    return atom;
}

QByteArray mediaMp4(const QString& title)
{
    QByteArray data;
    appendBigEndian32(&data, 1);
    appendBigEndian32(&data, 0);
    data += title.toUtf8();
    const QByteArray titleTag = mp4Atom(QByteArray::fromHex("a96e616d"),
                                       mp4Atom("data", data));
    QByteArray meta(4, '\0');
    meta += mp4Atom("ilst", titleTag);
    QByteArray ftyp("M4A ", 4);
    appendBigEndian32(&ftyp, 0);
    ftyp += QByteArray("M4A isom", 8);
    return mp4Atom("ftyp", ftyp) + mp4Atom("mdat", QByteArray(64, '\x5a'))
        + mp4Atom("moov", mp4Atom("udta", mp4Atom("meta", meta)));
}

quint32 ieeeCrc32Step(quint32 crc, unsigned char byte)
{
    crc ^= static_cast<quint32>(byte);
    for (int bit = 0; bit < 8; ++bit) {
        crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
    }
    return crc;
}

quint32 ieeeCrc32(const QByteArray& data)
{
    quint32 crc = 0xFFFFFFFFu;
    for (char ch : data) {
        crc = ieeeCrc32Step(crc, static_cast<unsigned char>(ch));
    }
    return crc ^ 0xFFFFFFFFu;
}

QByteArray zipCryptoEncrypt(const QByteArray& plain, quint32 plainCrc32, const QString& passphrase)
{
    quint32 k0 = 0x12345678u;
    quint32 k1 = 0x23456789u;
    quint32 k2 = 0x34567890u;
    const auto updateKeys = [&](unsigned char b) {
        k0 = ieeeCrc32Step(k0, b);
        k1 = (k1 + (k0 & 0xFFu)) * 134775813u + 1u;
        k2 = ieeeCrc32Step(k2, static_cast<unsigned char>((k1 >> 24) & 0xFFu));
    };
    const auto encByte = [&](unsigned char b) -> char {
        const quint16 temp = static_cast<quint16>((k2 & 0xFFFFu) | 2u);
        const unsigned char mask = static_cast<unsigned char>(((temp * (temp ^ 1u)) >> 8) & 0xFFu);
        const unsigned char out = static_cast<unsigned char>(b ^ mask);
        updateKeys(b);
        return static_cast<char>(out);
    };
    for (char ch : passphrase.toUtf8()) {
        updateKeys(static_cast<unsigned char>(ch));
    }
    QByteArray out;
    out.reserve(12 + plain.size());
    for (int i = 0; i < 11; ++i) {
        out.append(encByte(static_cast<unsigned char>(0x31 + i)));
    }
    out.append(encByte(static_cast<unsigned char>((plainCrc32 >> 24) & 0xFFu)));
    for (char ch : plain) {
        out.append(encByte(static_cast<unsigned char>(ch)));
    }
    return out;
}

QByteArray simpleZip(const QString& path,
                     const QByteArray& payload,
                     quint32 timestamp,
                     const QString& passphrase = QString())
{
    const QByteArray name = path.toUtf8();
    const quint32 crc = ieeeCrc32(payload);
    const bool encrypted = !passphrase.isEmpty();
    const QByteArray storedData = encrypted ? zipCryptoEncrypt(payload, crc, passphrase) : payload;
    const quint16 flags = static_cast<quint16>(0x0800u | (encrypted ? 0x0001u : 0x0000u));
    const quint16 dosTime = static_cast<quint16>(timestamp & 0xFFFFu);
    const quint16 dosDate = static_cast<quint16>((timestamp >> 16) & 0xFFFFu);

    QByteArray local;
    append32(&local, 0x04034b50u);
    append16(&local, 20);
    append16(&local, flags);
    append16(&local, 0);
    append16(&local, dosTime);
    append16(&local, dosDate);
    append32(&local, crc);
    append32(&local, static_cast<quint32>(storedData.size()));
    append32(&local, static_cast<quint32>(payload.size()));
    append16(&local, static_cast<quint16>(name.size()));
    append16(&local, 0);
    local += name;
    local += storedData;

    QByteArray central;
    append32(&central, 0x02014b50u);
    append16(&central, 20);
    append16(&central, 20);
    append16(&central, flags);
    append16(&central, 0);
    append16(&central, dosTime);
    append16(&central, dosDate);
    append32(&central, crc);
    append32(&central, static_cast<quint32>(storedData.size()));
    append32(&central, static_cast<quint32>(payload.size()));
    append16(&central, static_cast<quint16>(name.size()));
    append16(&central, 0);
    append16(&central, 0);
    append16(&central, 0);
    append16(&central, 0);
    append32(&central, 0);
    append32(&central, 0);
    central += name;

    QByteArray archive = local + central;
    append32(&archive, 0x06054b50u);
    append16(&archive, 0);
    append16(&archive, 0);
    append16(&archive, 1);
    append16(&archive, 1);
    append32(&archive, static_cast<quint32>(central.size()));
    append32(&archive, static_cast<quint32>(local.size()));
    append16(&archive, 0);
    return archive;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,
                       QSettings::UserScope,
                       directory.filePath(QStringLiteral("settings")));
    formatregistry::reset();
    const QString left = directory.filePath(QStringLiteral("left.bin"));
    const QString right = directory.filePath(QStringLiteral("right.bin"));
    int failures = 0;
    failures += !require(writeFile(left, QByteArray("0123456789"))
                         && writeFile(right, QByteArray("0123456789")),
                         "equal CLI fixtures should be written");

    QString output;
    QString errors;
    int exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--binary-compare") << left << right
                      << QStringLiteral("--buffer-mib") << QStringLiteral("1"),
        &output,
        &errors);
    QJsonObject json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("status")).toString() == QStringLiteral("equal")
                         && json.value(QStringLiteral("bytesCompared")).toString() == QStringLiteral("10")
                         && errors.isEmpty(),
                         "equal CLI comparison should return exit 0 and machine-readable JSON");

    const QString report = directory.filePath(QStringLiteral("report.csv"));
    const QString alias = directory.filePath("input-link.bin");
    std::error_code linkError;
    std::filesystem::create_hard_link(QFileInfo(left).filesystemAbsoluteFilePath(),
                                      QFileInfo(alias).filesystemAbsoluteFilePath(), linkError);
    failures += !require(!linkError, "create hard link to temporary input");
    for (const auto& target : {left, directory.filePath("./right.bin"), alias}) {
        exitCode = runCommand({"Compare", "--binary-compare", left, right, "--report", target},
                              &output, &errors);
        QFile original(target);
        failures += !require(exitCode == commandline::ErrorExit
                             && parseJson(output)["status"] == "error" && errors.contains(QStringLiteral("输入文件"))
                             && original.open(QIODevice::ReadOnly) && original.readAll() == "0123456789",
                             "refuse a report on either input or its hard link and preserve the bytes");
    }
    failures += !require(writeFile(right, QByteArray("012X45Y789")),
                         "different CLI fixture should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--binary-compare") << left << right
                      << QStringLiteral("--buffer-mib") << QStringLiteral("1")
                      << QStringLiteral("--all-differences")
                      << QStringLiteral("--report") << report,
        &output,
        &errors);
    json = parseJson(output);
    QFile reportFile(report);
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("status")).toString() == QStringLiteral("different")
                         && json.value(QStringLiteral("differencesRetained")).toInt() == 2
                         && reportFile.open(QIODevice::ReadOnly)
                         && reportFile.read(3) == QByteArray("\xEF\xBB\xBF", 3),
                         "different CLI comparison should return exit 1 and an atomic UTF-8 BOM report");

    QByteArray alignedBase;
    for (int i = 0; i < 512; ++i) {
        alignedBase += QByteArray::number(i).rightJustified(4, '0');
    }
    QByteArray insertedA = alignedBase;
    insertedA.insert(80, QByteArray::fromHex("EE"));
    failures += !require(writeFile(left, insertedA) && writeFile(right, alignedBase),
                         "A-side insertion fixtures should be written");
    bincompare::CompareOptions directOptions;
    directOptions.bufferSize = 64;
    directOptions.alignmentWindow = 128;
    directOptions.alignmentAnchorBytes = 16;
    bincompare::CompareResult directResult = bincompare::compareFiles(
        left.toUtf8().constData(), right.toUtf8().constData(), directOptions);
    failures += !require(directResult.ok && directResult.differences.size() == 1
                         && directResult.differences[0].offsetA == 80
                         && directResult.differences[0].offsetB == 80
                         && directResult.differences[0].length == 1
                         && directResult.differences[0].lengthA == 1
                         && directResult.differences[0].lengthB == 0,
                         "bounded alignment should classify an A-side insertion across a read block");

    QByteArray insertedB = alignedBase;
    insertedB.insert(143, QByteArray::fromHex("A1B2C3D4E5"));
    failures += !require(writeFile(left, alignedBase) && writeFile(right, insertedB),
                         "B-side insertion fixtures should be written");
    directResult = bincompare::compareFiles(
        left.toUtf8().constData(), right.toUtf8().constData(), directOptions);
    failures += !require(directResult.ok && directResult.differences.size() == 1
                         && directResult.differences[0].offsetA == 143
                         && directResult.differences[0].offsetB == 143
                         && directResult.differences[0].length == 5
                         && directResult.differences[0].lengthA == 0
                         && directResult.differences[0].lengthB == 5,
                         "bounded alignment should classify a multi-byte B-side insertion");

    directOptions.alignmentWindow = 2;
    directResult = bincompare::compareFiles(
        left.toUtf8().constData(), right.toUtf8().constData(), directOptions);
    failures += !require(directResult.ok && !directResult.differences.empty()
                         && directResult.differences[0].lengthA > 0
                         && directResult.differences[0].lengthB > 0,
                         "alignment outside the configured window should fall back safely");

    const QByteArray repeated(256, '\0');
    failures += !require(writeFile(left, repeated + QByteArray(1, '\0'))
                         && writeFile(right, repeated),
                         "repeated-byte fixtures should be written");
    directOptions.alignmentWindow = 128;
    directResult = bincompare::compareFiles(
        left.toUtf8().constData(), right.toUtf8().constData(), directOptions);
    failures += !require(directResult.ok && directResult.differences.size() == 1
                         && directResult.differences[0].offsetA == 256
                         && directResult.differences[0].lengthA == 1
                         && directResult.differences[0].lengthB == 0,
                         "repeated bytes should not cause an ambiguous false realignment");

    QByteArray periodicLeft(256 * 1024, 'A');
    QByteArray periodicRight = periodicLeft;
    for (int offset = 64; offset < periodicRight.size(); offset += 65) {
        periodicRight[offset] = 'B';
    }
    failures += !require(writeFile(left, periodicLeft) && writeFile(right, periodicRight),
                         "periodic binary fixtures should be written");
    directOptions.bufferSize = 64 * 1024 * 1024;
    directOptions.progressIntervalBytes = 64 * 1024 * 1024;
    directOptions.maxDifferences = 0;
    directOptions.stopAfterMaxDifferences = false;
    QElapsedTimer periodicTimer;
    periodicTimer.start();
    directResult = bincompare::compareFiles(
        left.toUtf8().constData(), right.toUtf8().constData(), directOptions);
    const qint64 periodicElapsedMs = periodicTimer.elapsed();
    failures += !require(directResult.ok && directResult.differences.size() > 1000
                         && periodicElapsedMs < 2000,
                         "periodic dense differences should stay on the bounded linear path");

    // v6.6.0-2: >8 edits followed by insertion must still re-align (no permanent fuse),
    // and adjacent "modify + insert" must re-align both sides cleanly.
    {
        QByteArray baseBin(160 * 1024, '\0');
        quint32 prng = 0x12345678u;
        for (int i = 0; i < baseBin.size(); ++i) {
            prng = prng * 1664525u + 1013904223u;
            baseBin[i] = static_cast<char>((prng >> 16) & 0xFFu);
        }
        QByteArray editedBin = baseBin;
        for (int k = 0; k < 12; ++k) {
            editedBin[256 + k * 512] = static_cast<char>(editedBin[256 + k * 512] ^ 0x5A);
        }
        // Adjacent modify (4 bytes) + insert (20 bytes) at 0x10000
        editedBin[0x10000] = static_cast<char>(editedBin[0x10000] ^ 0xFF);
        editedBin[0x10001] = static_cast<char>(editedBin[0x10001] ^ 0xFF);
        editedBin[0x10002] = static_cast<char>(editedBin[0x10002] ^ 0xFF);
        editedBin[0x10003] = static_cast<char>(editedBin[0x10003] ^ 0xFF);
        editedBin.insert(0x10004, QByteArray("INSERTED_PAYLOAD_20B", 20));
        failures += !require(writeFile(left, baseBin) && writeFile(right, editedBin),
                             "v6.6.0-2 binary realignment fixtures should be written");
        bincompare::CompareOptions alignOpts;
        alignOpts.maxDifferences = 2000;
        const bincompare::CompareResult alignRes = bincompare::compareFiles(
            left.toUtf8().constData(), right.toUtf8().constData(), alignOpts);
        failures += !require(alignRes.ok && alignRes.differences.size() == 13
                             && alignRes.differences.back().offsetA == 0x10000
                             && alignRes.differences.back().lengthA == 4
                             && alignRes.differences.back().lengthB == 24,
                             "binary alignment must survive >8 prior edits and re-align modify+insert");
    }

    QByteArray sparseLeft(4 * 65536, '\0');
    QByteArray sparseRight = sparseLeft;
    const int sparseOffsets[] = {17, 65536 + 23, 3 * 65536 + 7};
    for (int offset : sparseOffsets) {
        sparseRight[offset] = '\1';
    }
    failures += !require(writeFile(left, sparseLeft) && writeFile(right, sparseRight),
                         "sparse binary fixtures should be written");
    directOptions.bufferSize = 128 * 1024;
    directResult = bincompare::compareFiles(
        left.toUtf8().constData(), right.toUtf8().constData(), directOptions);
    failures += !require(directResult.ok && directResult.differences.size() == 3
                         && directResult.differences[0].offsetA == 17
                         && directResult.differences[0].length == 1
                         && directResult.differences[1].offsetA == 65536 + 23
                         && directResult.differences[1].length == 1
                         && directResult.differences[2].offsetA == 3 * 65536 + 7
                         && directResult.differences[2].length == 1,
                         "sparse differences across scan blocks should retain exact ranges");

    QVector<bincompare::CompareProgress> smallProgress;
    directOptions.bufferSize = 4 * 1024 * 1024;
    directOptions.progressIntervalBytes = 256 * 1024;
    directOptions.maxDifferences = 0;
    directOptions.stopAfterMaxDifferences = false;
    const QByteArray smallLeft(2 * 1024 * 1024, 'A');
    failures += !require(writeFile(left, smallLeft) && writeFile(right, smallLeft),
                         "small progress fixtures should be written");
    directResult = bincompare::compareFiles(
        left.toUtf8().constData(),
        right.toUtf8().constData(),
        directOptions,
        bincompare::CancelCallback(),
        [&smallProgress](const bincompare::CompareProgress& progress) {
            smallProgress.append(progress);
        });
    failures += !require(directResult.ok && smallProgress.size() > 1
                         && smallProgress.first().bytesCompared > 0
                         && smallProgress.first().bytesCompared < smallProgress.last().bytesCompared
                         && smallProgress.last().bytesCompared == directResult.totalBytes,
                         "binary compare should report incremental progress before small files finish");

    QVector<bincompare::CompareProgress> denseProgress;
    failures += !require(writeFile(left, QByteArray(2 * 1024 * 1024, 'A'))
                         && writeFile(right, QByteArray(2 * 1024 * 1024, 'B')),
                         "dense progress fixtures should be written");
    directResult = bincompare::compareFiles(
        left.toUtf8().constData(),
        right.toUtf8().constData(),
        directOptions,
        bincompare::CancelCallback(),
        [&denseProgress](const bincompare::CompareProgress& progress) {
            denseProgress.append(progress);
        });
    bool denseReportedBeforeFinish = false;
    for (const bincompare::CompareProgress& progress : denseProgress) {
        if (progress.bytesCompared > 0
            && progress.bytesCompared < directResult.totalBytes
            && progress.differencesFound > 0) {
            denseReportedBeforeFinish = true;
            break;
        }
    }
    failures += !require(directResult.ok && denseReportedBeforeFinish,
                         "dense binary differences should update bytes and difference count before completion");

    failures += !require(writeFile(left, insertedA) && writeFile(right, alignedBase),
                         "CLI alignment fixtures should be restored");
    reportFile.close();
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--binary-compare") << left << right
                      << QStringLiteral("--buffer-mib") << QStringLiteral("1")
                      << QStringLiteral("--report") << report,
        &output,
        &errors);
    json = parseJson(output);
    const QJsonObject insertionJson = json.value(QStringLiteral("differences"))
        .toArray().at(0).toObject();
    reportFile.setFileName(report);
    failures += !require(exitCode == commandline::DifferentExit
                         && insertionJson.value(QStringLiteral("length")).toString() == QStringLiteral("1")
                         && insertionJson.value(QStringLiteral("lengthA")).toString() == QStringLiteral("1")
                         && insertionJson.value(QStringLiteral("lengthB")).toString() == QStringLiteral("0")
                         && reportFile.open(QIODevice::ReadOnly)
                         && reportFile.readAll().contains(QByteArray("A ") + QByteArray::fromHex("E995BFE5BAA6")),
                         "binary JSON and CSV should retain length and add independent side lengths");

    failures += !require(writeFile(left, QByteArray("XXpayload"))
                         && writeFile(right, QByteArray("YYpayload")),
                         "offset CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--binary-compare") << left << right
                      << QStringLiteral("--start-a") << QStringLiteral("0x2")
                      << QStringLiteral("--start-b") << QStringLiteral("2")
                      << QStringLiteral("--length") << QStringLiteral("7")
                      << QStringLiteral("--buffer-mib") << QStringLiteral("1"),
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("bytesCompared")).toString() == QStringLiteral("7"),
                         "CLI should honor 64-bit decimal and hexadecimal range arguments");

    failures += !require(writeFile(left, QByteArray("aXaXaXaX"))
                         && writeFile(right, QByteArray("aYaYaYaY")),
                         "difference-limit CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--binary-compare") << left << right
                      << QStringLiteral("--buffer-mib") << QStringLiteral("1")
                      << QStringLiteral("--max-differences") << QStringLiteral("1"),
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("maxDifferencesReached")).toBool()
                         && json.value(QStringLiteral("differencesRetained")).toInt() == 1
                         && json.value(QStringLiteral("bytesCompared")).toString().toULongLong() < 8,
                         "CLI should stop exactly at the configured difference limit");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--binary-compare") << left << right
                      << QStringLiteral("--buffer-mib") << QStringLiteral("0"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit
                         && parseJson(output).value(QStringLiteral("status")).toString()
                             == QStringLiteral("error")
                         && !errors.isEmpty(),
                         "invalid CLI ranges should return exit 2 and a JSON diagnostic");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--binary-compare")
                      << directory.filePath(QStringLiteral("missing.bin")) << right,
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit
                         && parseJson(output).value(QStringLiteral("error")).isString(),
                         "missing CLI inputs should return exit 2");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--cli-help"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::EqualExit
                         && output.contains(QStringLiteral("--binary-compare")),
                         "CLI help should describe binary comparison arguments");

    const QString textLeft = directory.filePath(QString::fromUtf8("左侧文本.txt"));
    const QString textRight = directory.filePath(QString::fromUtf8("右侧文本.txt"));
    failures += !require(writeFile(textLeft, QByteArray("Alpha   beta\nline 2\n"))
                         && writeFile(textRight, QByteArray("alpha beta\nline 2\n")),
                         "Unicode-path text CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--text-compare") << textLeft << textRight
                      << QStringLiteral("--ignore-whitespace")
                      << QStringLiteral("--ignore-case")
                      << QStringLiteral("--progress"),
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("mode")).toString() == QStringLiteral("text")
                         && json.value(QStringLiteral("status")).toString() == QStringLiteral("equal")
                         && !errors.isEmpty(),
                         "text CLI should support Unicode paths, ignore rules and stderr progress");

    const QString textReport = directory.filePath(QStringLiteral("text-report.csv"));
    failures += !require(writeFile(textRight, QByteArray("Alpha beta\ninserted\nline changed\n")),
                         "different text CLI fixture should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--text-compare") << textLeft << textRight
                      << QStringLiteral("--ignore-whitespace")
                      << QStringLiteral("--max-differences") << QStringLiteral("10")
                      << QStringLiteral("--report") << textReport,
        &output,
        &errors);
    json = parseJson(output);
    QFile textReportFile(textReport);
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("mode")).toString() == QStringLiteral("text")
                         && json.value(QStringLiteral("differencesRetained")).toInt() >= 1
                         && textReportFile.open(QIODevice::ReadOnly)
                         && textReportFile.read(3) == QByteArray("\xEF\xBB\xBF", 3),
                         "different text CLI should return exit 1 and reuse the atomic text report");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--text-compare") << textLeft << textRight
                      << QStringLiteral("--all-differences"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit
                         && parseJson(output).value(QStringLiteral("status")).toString()
                             == QStringLiteral("error"),
                         "text CLI should reject unbounded all-difference retention");

    const QString mergeBase = directory.filePath(QString::fromUtf8("合并 基准.txt"));
    const QString mergeLeft = directory.filePath(QString::fromUtf8("合并 左侧.txt"));
    const QString mergeRight = directory.filePath(QString::fromUtf8("合并 右侧.txt"));
    const QString mergeOutput = directory.filePath(QString::fromUtf8("合并 结果.txt"));
    failures += !require(writeFile(mergeBase, QByteArray("one\ntwo\nthree\n"))
                         && writeFile(mergeLeft, QByteArray("one\nLEFT\nthree\n"))
                         && writeFile(mergeRight, QByteArray("one\ntwo\nRIGHT\n")),
                         "text merge CLI fixtures should be written");
    for (const QString& target : {mergeBase, mergeLeft, mergeRight}) {
        exitCode = runCommand({"Compare", "--text-merge", mergeBase, mergeLeft, mergeRight,
                               "--merge-output", target}, &output, &errors);
        failures += !require(exitCode == commandline::ErrorExit && errors.contains(QStringLiteral("独立")),
                             "merge output must be distinct from all three inputs");
    }
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--text-merge") << mergeBase << mergeLeft << mergeRight
                      << QStringLiteral("--merge-output") << mergeOutput
                      << QStringLiteral("--progress"),
        &output,
        &errors);
    json = parseJson(output);
    QFile cleanMergeFile(mergeOutput);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("mode")).toString() == QStringLiteral("text-merge")
                         && json.value(QStringLiteral("status")).toString() == QStringLiteral("clean")
                         && cleanMergeFile.open(QIODevice::ReadOnly)
                         && cleanMergeFile.readAll() == QByteArray("one\nLEFT\nRIGHT\n")
                         && !errors.isEmpty(),
                         "text merge CLI should atomically save a clean Unicode-path merge");
    cleanMergeFile.close();

    failures += !require(writeFile(mergeRight, QByteArray("one\nRIGHT\nthree\n")),
                         "conflicting text merge fixture should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--text-merge") << mergeBase << mergeLeft << mergeRight
                      << QStringLiteral("--merge-output") << mergeOutput,
        &output,
        &errors);
    json = parseJson(output);
    QFile conflictMergeFile(mergeOutput);
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("status")).toString() == QStringLiteral("conflicts")
                         && json.value(QStringLiteral("conflicts")).toArray().size() == 1
                         && conflictMergeFile.open(QIODevice::ReadOnly)
                         && conflictMergeFile.readAll().contains("<<<<<<< LEFT\n"),
                         "text merge CLI should save conflict markers and return exit 1");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--text-merge") << mergeBase << mergeLeft << mergeRight,
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit
                         && parseJson(output).value(QStringLiteral("error")).toString()
                                .contains(QStringLiteral("--merge-output")),
                         "text merge CLI should require an explicit output path");

    const QString tableLeft = directory.filePath(QString::fromUtf8("左侧 表格.csv"));
    const QString tableRight = directory.filePath(QString::fromUtf8("右侧 表格.csv"));
    failures += !require(writeFile(tableLeft, QByteArray("tenant,id,value\nB,2,b2\nA,2,a2\nA,1,a1\n"))
                         && writeFile(tableRight, QByteArray("tenant,id,value\nA,1,a1\nB,2,b2\nA,2,a2\n")),
                         "unordered table CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--table-compare") << tableLeft << tableRight
                      << QStringLiteral("--key-column") << QStringLiteral("0")
                      << QStringLiteral("--key-column") << QStringLiteral("1")
                      << QStringLiteral("--table-lookahead") << QStringLiteral("1"),
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("mode")).toString() == QStringLiteral("table"),
                         "unordered table CLI input should remain different without sorting");

    const QString tableReport = directory.filePath(QStringLiteral("table-report.csv"));
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--table-compare") << tableLeft << tableRight
                      << QStringLiteral("--key-column") << QStringLiteral("0")
                      << QStringLiteral("--key-column") << QStringLiteral("1")
                      << QStringLiteral("--sort-by-key")
                      << QStringLiteral("--sort-memory-mib") << QStringLiteral("1")
                      << QStringLiteral("--sort-temp") << directory.path()
                      << QStringLiteral("--report") << tableReport
                      << QStringLiteral("--progress"),
        &output,
        &errors);
    json = parseJson(output);
    QFile tableReportFile(tableReport);
    const bool tableReportOpened = tableReportFile.open(QIODevice::ReadOnly);
    const QByteArray tableReportBytes = tableReportOpened ? tableReportFile.readAll() : QByteArray();
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("status")).toString() == QStringLiteral("equal")
                         && json.value(QStringLiteral("differencesRetained")).toInt() == 0
                         && errors.contains(QStringLiteral("phase="))
                         && tableReportBytes.startsWith(QByteArray("\xEF\xBB\xBF", 3))
                         && QString::fromUtf8(tableReportBytes).contains(QString::fromUtf8("按关键列外部排序")),
                         "table CLI should externally sort by repeated keys and write report metadata");

    const QString htmlLeft = directory.filePath(QString::fromUtf8("左侧 表格.html"));
    const QString htmlRight = directory.filePath(QString::fromUtf8("右侧 表格.html"));
    const QByteArray htmlTable =
        "<html><body><table><tr><th>Name</th><th>Value</th></tr>"
        "<tr><td>A</td><td>1</td></tr></table></body></html>";
    failures += !require(writeFile(htmlLeft, htmlTable) && writeFile(htmlRight, htmlTable),
                         "HTML table CLI fixtures should be written");
    exitCode = runCommand(QStringList() << QStringLiteral("Compare.exe")
                                        << QStringLiteral("--table-compare")
                                        << htmlLeft << htmlRight,
                          &output, &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("mode")).toString() == QStringLiteral("table")
                         && json.value(QStringLiteral("status")).toString() == QStringLiteral("equal")
                         && json.value(QStringLiteral("equal")).toBool(),
                         "HTML table CLI should convert both inputs and return equal JSON");

    failures += !require(writeFile(htmlRight,
                                   QByteArray("<html><body><table><tr><th>Name</th><th>Value</th></tr>"
                                              "<tr><td>A</td><td>changed</td></tr></table></body></html>")),
                         "different HTML table CLI fixture should be written");
    exitCode = runCommand(QStringList() << QStringLiteral("Compare.exe")
                                        << QStringLiteral("--table-compare")
                                        << htmlLeft << htmlRight,
                          &output, &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("status")).toString() == QStringLiteral("different")
                         && json.value(QStringLiteral("differencesRetained")).toInt() == 1,
                         "HTML table CLI should preserve table differences in JSON");

    failures += !require(writeFile(tableLeft, QByteArray("Name,Value\nA,1\n")),
                         "CSV fixture matching HTML table should be written");
    exitCode = runCommand(QStringList() << QStringLiteral("Compare.exe")
                                        << QStringLiteral("--table-compare")
                                        << htmlLeft << tableLeft,
                          &output, &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("equal")).toBool(),
                         "table CLI should allow cross-format HTML and CSV comparison");

    const QString htmlReportPath = directory.filePath(QStringLiteral("table_diff.html"));
    exitCode = runCommand(QStringList() << QStringLiteral("Compare.exe")
                                        << QStringLiteral("--table-compare")
                                        << htmlLeft << htmlRight
                                        << QStringLiteral("--report") << htmlReportPath,
                          &output, &errors);
    failures += !require(exitCode == commandline::DifferentExit
                         && QFile::exists(htmlReportPath),
                         "table CLI should export HTML report when report path ends with .html");

    failures += !require(writeFile(tableLeft, QByteArray("id,name,amount,time,note\n1,Alice,10.00,2026-08-07T00:00:00,x\n"))
                         && writeFile(tableRight, QByteArray("name,id,time,amount,note\nalice,1,2026-08-07T00:00:30,10.05,y\n")),
                         "table rule CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--table-compare") << tableLeft << tableRight
                      << QStringLiteral("--align-columns-by-header")
                      << QStringLiteral("--ignore-case")
                      << QStringLiteral("--ignore-column") << QStringLiteral("4")
                      << QStringLiteral("--numeric-tolerance") << QStringLiteral("0.1")
                      << QStringLiteral("--datetime-tolerance-seconds") << QStringLiteral("60"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::EqualExit
                         && parseJson(output).value(QStringLiteral("equal")).toBool(),
                         "table CLI should expose header alignment, ignored columns and tolerances");

    failures += !require(writeFile(tableLeft, QByteArray("id,value\n1,left\n2,left\n3,left\n"))
                         && writeFile(tableRight, QByteArray("id,value\n1,right\n2,right\n3,right\n")),
                         "different table CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--table-compare") << tableLeft << tableRight
                      << QStringLiteral("--key-column") << QStringLiteral("0")
                      << QStringLiteral("--max-differences") << QStringLiteral("2"),
        &output,
        &errors);
    json = parseJson(output);
    const QJsonObject firstDifference = json.value(QStringLiteral("differences")).toArray().first().toObject();
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("maxDifferencesReached")).toBool()
                         && json.value(QStringLiteral("differencesRetained")).toInt() == 2
                         && firstDifference.value(QStringLiteral("rowA")).toString() == QStringLiteral("2")
                         && firstDifference.value(QStringLiteral("key")).toString() == QStringLiteral("1")
                         && firstDifference.value(QStringLiteral("changedColumns")).toArray().first().toInt() == 1,
                         "table CLI should report exact limits, rows, keys and changed columns");

    const QStringList invalidTableOptions = QStringList()
        << QStringLiteral("--delimiter") << QStringLiteral("colon");
    exitCode = runCommand(QStringList() << QStringLiteral("Compare.exe")
                                        << QStringLiteral("--table-compare") << tableLeft << tableRight
                                        << invalidTableOptions,
                              &output, &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "table CLI should reject an invalid delimiter");
    exitCode = runCommand(QStringList() << QStringLiteral("Compare.exe")
                                        << QStringLiteral("--table-compare") << tableLeft << tableRight
                                        << QStringLiteral("--sort-by-key"),
                              &output, &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "table CLI should reject sorting without a key");
    exitCode = runCommand(QStringList() << QStringLiteral("Compare.exe")
                                        << QStringLiteral("--table-compare") << tableLeft << tableRight
                                        << QStringLiteral("--key-column") << QStringLiteral("0")
                                        << QStringLiteral("--ignore-column") << QStringLiteral("0"),
                              &output, &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "table CLI should reject overlapping key and ignored columns");
    exitCode = runCommand(QStringList() << QStringLiteral("Compare.exe")
                                        << QStringLiteral("--table-compare") << tableLeft << tableRight
                                        << QStringLiteral("--key-column") << QStringLiteral("0")
                                        << QStringLiteral("--sort-by-key")
                                        << QStringLiteral("--sort-temp")
                                        << directory.filePath(QStringLiteral("missing-sort-root")),
                              &output, &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "table CLI should reject a missing sort directory");
    exitCode = runCommand(QStringList() << QStringLiteral("Compare.exe")
                                        << QStringLiteral("--table-compare") << tableLeft << tableRight
                                        << QStringLiteral("--numeric-tolerance") << QStringLiteral("nan"),
                              &output, &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "table CLI should reject non-finite numeric tolerances");
    exitCode = runCommand(QStringList() << QStringLiteral("Compare.exe")
                                        << QStringLiteral("--table-compare") << tableLeft << tableRight
                                        << QStringLiteral("--all-differences"),
                              &output, &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "table CLI should reject unbounded difference retention");

    const QString executableLeft = directory.filePath(QString::fromUtf8("左侧 程序.exe"));
    const QString executableRight = directory.filePath(QString::fromUtf8("右侧 程序.exe"));
    failures += !require(copyFile(QCoreApplication::applicationFilePath(), executableLeft)
                         && copyFile(QCoreApplication::applicationFilePath(), executableRight),
                         "executable CLI fixtures should be copied");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--executable-compare")
                      << executableLeft << executableRight
                      << QStringLiteral("--progress"),
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("mode")).toString()
                             == QStringLiteral("executable")
                         && json.value(QStringLiteral("status")).toString()
                             == QStringLiteral("equal")
                         && !json.value(QStringLiteral("leftFields")).toObject().isEmpty()
                         && errors.contains(QStringLiteral("files=2 total=2")),
                         "executable CLI should return metadata JSON and final progress");

    const QString executableReport = directory.filePath(QStringLiteral("executable-report.csv"));
    failures += !require(patchPeTimestamp(executableRight),
                         "executable CLI fixture timestamp should be patched");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--executable-compare")
                      << executableLeft << executableRight
                      << QStringLiteral("--report") << executableReport,
        &output,
        &errors);
    json = parseJson(output);
    QFile executableReportFile(executableReport);
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("differencesRetained")).toInt() >= 1
                         && json.value(QStringLiteral("differences")).toArray().first()
                                .toObject().value(QStringLiteral("field")).isString()
                         && executableReportFile.open(QIODevice::ReadOnly)
                         && executableReportFile.read(3) == QByteArray("\xEF\xBB\xBF", 3),
                         "executable CLI should report changed PE fields and write a BOM report");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--executable-compare")
                      << directory.filePath(QStringLiteral("missing.exe")) << executableRight,
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit
                         && parseJson(output).value(QStringLiteral("status")).toString()
                             == QStringLiteral("error"),
                         "executable CLI should return JSON diagnostics for missing input");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--binary-compare")
                      << QStringLiteral("--executable-compare")
                      << executableLeft << executableRight,
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "CLI should reject multiple comparison modes");

    const QString mediaLeft = directory.filePath(QString::fromUtf8("左侧 媒体.mp3"));
    const QString mediaRight = directory.filePath(QString::fromUtf8("右侧 媒体.mp3"));
    failures += !require(writeFile(mediaLeft, mediaMp3(QString::fromUtf8("同一标题")))
                         && writeFile(mediaRight, mediaMp3(QString::fromUtf8("同一标题"))),
                         "media CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--media-compare") << mediaLeft << mediaRight
                      << QStringLiteral("--progress"),
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("mode")).toString() == QStringLiteral("media")
                         && json.value(QStringLiteral("status")).toString() == QStringLiteral("equal")
                         && json.value(QStringLiteral("leftFormat")).toString() == QStringLiteral("MP3")
                         && json.value(QStringLiteral("metadataBytesRead")).toString().toULongLong() > 0
                         && errors.contains(QStringLiteral("files=2 total=2")),
                          "media CLI should emit bounded metadata JSON and final progress");
    const QString opusLeft = directory.filePath(QString::fromUtf8("左侧 标签.opus"));
    const QString opusRight = directory.filePath(QString::fromUtf8("右侧 标签.opus"));
    failures += !require(writeFile(opusLeft, mediaOpus(QString::fromUtf8("作品标题")))
                         && writeFile(opusRight, mediaOpus(QString::fromUtf8("作品标题"))),
                         "Opus CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--media-compare") << opusLeft << opusRight,
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("leftFormat")).toString()
                                == QStringLiteral("Ogg Opus")
                         && json.value(QStringLiteral("leftFields")).toObject()
                                .value(QStringLiteral("Opus/TITLE")).toString()
                                == QString::fromUtf8("作品标题"),
                         "media CLI should compare Unicode OpusTags");
    const QString mp4Left = directory.filePath(QString::fromUtf8("左侧 标签.m4a"));
    const QString mp4Right = directory.filePath(QString::fromUtf8("右侧 标签.m4a"));
    failures += !require(writeFile(mp4Left, mediaMp4(QString::fromUtf8("M4A 作品")))
                         && writeFile(mp4Right, mediaMp4(QString::fromUtf8("M4A 作品"))),
                         "MP4 CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--media-compare") << mp4Left << mp4Right,
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("leftFormat")).toString()
                                == QStringLiteral("MP4/M4A")
                         && json.value(QStringLiteral("leftFields")).toObject()
                                .value(QStringLiteral("MP4/Title")).toString()
                                == QString::fromUtf8("M4A 作品"),
                         "media CLI should compare Unicode MP4 ilst tags");
    failures += !require(writeFile(mediaRight, mediaMp3(QString::fromUtf8("另一标题"))),
                         "different media CLI fixture should be written");
    const QString mediaReport = directory.filePath(QStringLiteral("media-report.csv"));
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--media-compare") << mediaLeft << mediaRight
                      << QStringLiteral("--report") << mediaReport,
        &output,
        &errors);
    QFile mediaReportFile(mediaReport);
    failures += !require(exitCode == commandline::DifferentExit
                         && parseJson(output).value(QStringLiteral("differencesRetained")).toInt() == 1
                         && mediaReportFile.open(QIODevice::ReadOnly)
                         && mediaReportFile.read(3) == QByteArray("\xEF\xBB\xBF", 3),
                         "media CLI should report tag differences and write a BOM report");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--media-compare")
                      << directory.filePath(QStringLiteral("missing.mp3")) << mediaRight,
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit
                         && parseJson(output).value(QStringLiteral("status")).toString()
                              == QStringLiteral("error"),
                         "media CLI should return JSON diagnostics for missing input");

    const QString registryLeft = directory.filePath(QString::fromUtf8("左侧 注册表.reg"));
    const QString registryRight = directory.filePath(QString::fromUtf8("右侧 注册表.reg"));
    const QByteArray registryHeader("Windows Registry Editor Version 5.00\r\n\r\n");
    failures += !require(
        writeFile(registryLeft, registryHeader
                      + "[HKEY_CURRENT_USER\\Software\\CLI]\r\n\"Name\"=\"作品\"\r\n\"Count\"=dword:0000000a\r\n")
            && writeFile(registryRight, registryHeader
                      + "[hkcu\\software\\cli]\r\n\"count\"=dword:A\r\n\"name\"=\"作品\"\r\n"),
        "registry CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--registry-compare")
                      << registryLeft << registryRight
                      << QStringLiteral("--sort-memory-mib") << QStringLiteral("1")
                      << QStringLiteral("--sort-temp") << directory.path()
                      << QStringLiteral("--progress"),
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("mode")).toString()
                                == QStringLiteral("registry")
                         && json.value(QStringLiteral("status")).toString()
                                == QStringLiteral("equal")
                         && json.value(QStringLiteral("leftEntries")).toString()
                                == QStringLiteral("3")
                         && errors.contains(QStringLiteral("entries=")),
                         "registry CLI should external-sort semantic entries and report progress");
    failures += !require(writeFile(registryRight, registryHeader
                                           + "[HKEY_CURRENT_USER\\Software\\CLI]\r\n"
                                             "\"Name\"=\"另一作品\"\r\n"),
                         "different registry CLI fixture should be written");
    const QString registryReport = directory.filePath(QStringLiteral("registry-report.csv"));
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--registry-compare")
                      << registryLeft << registryRight
                      << QStringLiteral("--report") << registryReport,
        &output,
        &errors);
    QFile registryReportFile(registryReport);
    failures += !require(exitCode == commandline::DifferentExit
                         && parseJson(output).value(QStringLiteral("differencesRetained")).toInt() == 2
                         && registryReportFile.open(QIODevice::ReadOnly)
                         && registryReportFile.read(3) == QByteArray("\xEF\xBB\xBF", 3),
                         "registry CLI should report differences and write a BOM report");

    const QString folderLeft = directory.filePath(QString::fromUtf8("左侧 文件夹"));
    const QString folderRight = directory.filePath(QString::fromUtf8("右侧 文件夹"));
    failures += !require(QDir().mkpath(QDir(folderLeft).filePath(QStringLiteral("nested")))
                         && QDir().mkpath(QDir(folderRight).filePath(QStringLiteral("nested")))
                         && writeFile(QDir(folderLeft).filePath(QStringLiteral("same.bin")), QByteArray("same"))
                         && writeFile(QDir(folderRight).filePath(QStringLiteral("same.bin")), QByteArray("same"))
                         && writeFile(QDir(folderLeft).filePath(QStringLiteral("different.txt")), QByteArray("AAA"))
                         && writeFile(QDir(folderRight).filePath(QStringLiteral("different.txt")), QByteArray("BBB"))
                         && writeFile(QDir(folderLeft).filePath(QStringLiteral("nested/left-only.bin")), QByteArray("left"))
                         && writeFile(QDir(folderRight).filePath(QStringLiteral("nested/right-only.bin")), QByteArray("right")),
                         "folder CLI fixtures should be written");
    const QString member = QDir(folderLeft).filePath("same.bin");
    exitCode = runCommand({"Compare", "--folder-compare", folderLeft, folderRight, "--report", member},
                          &output, &errors);
    failures += !require(exitCode == commandline::ErrorExit && errors.contains(QStringLiteral("输入文件")),
                         "folder reports must not replace a compared member");
#ifdef Q_OS_WIN
    const HANDLE lock = CreateFileW(QFileInfo(member).filesystemAbsoluteFilePath().c_str(),
                                    GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    failures += !require(lock != INVALID_HANDLE_VALUE, "lock a temporary folder member");
    if (lock != INVALID_HANDLE_VALUE) {
        exitCode = runCommand({"Compare", "--folder-compare", folderLeft, folderRight}, &output, &errors);
        CloseHandle(lock);
        json = parseJson(output);
        failures += !require(exitCode == commandline::ErrorExit && json["status"] == "error"
                             && json["error"].toString().contains(QStringLiteral("读取文件失败"))
                             && json["entries"].toArray().size() == 4
                             && output.contains(QStringLiteral("读取错误"))
                             && output.contains(QStringLiteral("文件内容不同")),
                             "report an error and retain both unreadable and different entries");
    }
#endif
    const qint64 folderTimestampBase = QDateTime(QDate(2020, 1, 1),
                                                  QTime(0, 0), Qt::UTC)
        .toMSecsSinceEpoch();
    failures += !require(
        setModifiedTime(QDir(folderLeft).filePath(QStringLiteral("same.bin")),
                        folderTimestampBase)
            && setModifiedTime(QDir(folderRight).filePath(QStringLiteral("same.bin")),
                               folderTimestampBase + 6000),
        "folder CLI timestamp fixtures should be configured");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--folder-compare") << folderLeft << folderRight
                      << QStringLiteral("--include") << QStringLiteral("same.bin")
                      << QStringLiteral("--folder-block-mib") << QStringLiteral("1")
                      << QStringLiteral("--progress"),
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("mode")).toString() == QStringLiteral("folder")
                         && json.value(QStringLiteral("filesProcessed")).toString() == QStringLiteral("1")
                         && json.value(QStringLiteral("entriesRetained")).toInt() == 1
                         && errors.contains(QStringLiteral("files=1 total=1")),
                         "folder CLI should compare filtered content and report final progress");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--folder-compare") << folderLeft << folderRight
                      << QStringLiteral("--include") << QStringLiteral("same.bin")
                      << QStringLiteral("--compare-modified-time"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::DifferentExit
                         && !parseJson(output).value(QStringLiteral("equal")).toBool(),
                         "folder CLI should optionally detect timestamp-only differences");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--folder-compare") << folderLeft << folderRight
                      << QStringLiteral("--include") << QStringLiteral("same.bin")
                      << QStringLiteral("--compare-modified-time")
                      << QStringLiteral("--modified-time-tolerance-seconds")
                      << QStringLiteral("10"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::EqualExit
                         && parseJson(output).value(QStringLiteral("equal")).toBool(),
                         "folder CLI should apply inclusive timestamp tolerance");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--folder-compare") << folderLeft << folderRight
                      << QStringLiteral("--modified-time-tolerance-seconds")
                      << QStringLiteral("315360001"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "folder CLI should reject invalid timestamp tolerance");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--folder-compare") << folderLeft << folderRight
                      << QStringLiteral("--include") << QStringLiteral("*.txt")
                      << QStringLiteral("--size-only"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::EqualExit
                         && parseJson(output).value(QStringLiteral("equal")).toBool(),
                         "folder CLI size-only mode should skip same-size content differences");

    const QString folderReport = directory.filePath(QStringLiteral("folder-report.csv"));
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--folder-compare") << folderLeft << folderRight
                      << QStringLiteral("--include") << QStringLiteral("*.bin")
                      << QStringLiteral("--include") << QStringLiteral("*.txt")
                      << QStringLiteral("--exclude") << QStringLiteral("nested/right-only.bin")
                      << QStringLiteral("--report") << folderReport,
        &output,
        &errors);
    json = parseJson(output);
    QFile folderReportFile(folderReport);
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("entriesRetained")).toInt() == 3
                         && json.value(QStringLiteral("bytesCompared")).toString().toULongLong() >= 3
                         && folderReportFile.open(QIODevice::ReadOnly)
                         && folderReportFile.read(3) == QByteArray("\xEF\xBB\xBF", 3),
                         "folder CLI should expose repeated filters, differences and BOM reports");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--folder-compare") << folderLeft << folderRight
                      << QStringLiteral("--folder-block-mib") << QStringLiteral("0"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "folder CLI should reject invalid block sizes");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--folder-compare")
                      << directory.filePath(QStringLiteral("missing-folder")) << folderRight,
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit
                         && parseJson(output).value(QStringLiteral("status")).toString()
                             == QStringLiteral("error"),
                         "folder CLI should report missing roots as JSON errors");

    const QString imageLeft = directory.filePath(QString::fromUtf8("左侧 图像.png"));
    const QString imageRight = directory.filePath(QString::fromUtf8("右侧 图像.png"));
    QImage leftImage(3, 2, QImage::Format_ARGB32);
    leftImage.fill(qRgba(10, 20, 30, 255));
    QImage rightImage = leftImage;
    failures += !require(leftImage.save(imageLeft, "PNG")
                         && rightImage.save(imageRight, "PNG"),
                         "image CLI fixtures should be saved");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--image-compare") << imageLeft << imageRight
                      << QStringLiteral("--progress"),
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("mode")).toString() == QStringLiteral("image")
                         && json.value(QStringLiteral("totalPixels")).toString() == QStringLiteral("6")
                         && errors.contains(QStringLiteral("rows=2 total=2")),
                         "image CLI should report equal pixel metrics and final progress");

    rightImage.setPixel(1, 0, qRgba(13, 20, 30, 255));
    failures += !require(rightImage.save(imageRight, "PNG"),
                         "different image CLI fixture should be saved");
    const QString differenceImage = directory.filePath(QStringLiteral("difference-output.png"));
    exitCode = runCommand({"Compare", "--image-compare", imageLeft, imageRight,
                           "--difference-image", imageRight}, &output, &errors);
    failures += !require(exitCode == commandline::ErrorExit && errors.contains(QStringLiteral("输入文件"))
                         && QImage(imageRight).pixel(1, 0) == rightImage.pixel(1, 0),
                         "difference image output must preserve its original input");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--image-compare") << imageLeft << imageRight
                      << QStringLiteral("--difference-image") << differenceImage,
        &output,
        &errors);
    json = parseJson(output);
    const QJsonObject bounds = json.value(QStringLiteral("differenceBounds")).toObject();
    const QImage savedDifference(differenceImage);
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("differingPixels")).toString() == QStringLiteral("1")
                         && json.value(QStringLiteral("maxChannelDifference")).toInt() == 3
                         && bounds.value(QStringLiteral("x")).toInt() == 1
                         && bounds.value(QStringLiteral("width")).toInt() == 1
                         && !savedDifference.isNull()
                         && savedDifference.pixel(1, 0) == qRgba(255, 45, 45, 255),
                         "image CLI should expose difference metrics and atomically save PNG output");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--image-compare") << imageLeft << imageRight
                      << QStringLiteral("--image-tolerance") << QStringLiteral("3"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::EqualExit,
                         "image CLI should apply inclusive channel tolerance");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--image-compare") << imageLeft << imageRight
                      << QStringLiteral("--image-tolerance") << QStringLiteral("256"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "image CLI should reject invalid channel tolerance");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--image-compare") << imageLeft << imageRight
                      << QStringLiteral("--report") << folderReport,
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "image CLI should reject CSV report output");

    const QString archiveLeft = directory.filePath(QString::fromUtf8("左侧 压缩包.zip"));
    const QString archiveRight = directory.filePath(QString::fromUtf8("右侧 压缩包.zip"));
    const quint32 archiveTimeA = 0x50210000u;
    const quint32 archiveTimeB = 0x50210001u;
    const QByteArray zipPayloadA(1234, 'A');
    const QByteArray zipPayloadB(1234, 'B');
    const QString zipPayloadBCrcHex =
        QStringLiteral("%1").arg(ieeeCrc32(zipPayloadB), 8, 16, QLatin1Char('0')).toUpper();
    failures += !require(writeFile(archiveLeft,
                                   simpleZip(QString::fromUtf8("目录/数据.bin"), zipPayloadA,
                                             archiveTimeA))
                         && writeFile(archiveRight,
                                      simpleZip(QString::fromUtf8("目录/数据.bin"), zipPayloadA,
                                                archiveTimeB)),
                         "archive CLI fixtures should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--archive-compare") << archiveLeft << archiveRight
                      << QStringLiteral("--progress"),
        &output,
        &errors);
    json = parseJson(output);
    const QJsonObject archiveEntry = json.value(QStringLiteral("entries")).toArray()
        .first().toObject().value(QStringLiteral("left")).toObject();
    failures += !require(exitCode == commandline::EqualExit
                         && json.value(QStringLiteral("mode")).toString() == QStringLiteral("archive")
                         && archiveEntry.value(QStringLiteral("path")).toString()
                             == QString::fromUtf8("目录/数据.bin")
                         && archiveEntry.value(QStringLiteral("uncompressedSize")).toString()
                             == QStringLiteral("1234")
                         && errors.contains(QString::fromUtf8("phase=合并比较 entries=2 total=2")),
                         "archive CLI should emit precision-safe entry JSON and final progress");

    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--archive-compare") << archiveLeft << archiveRight
                      << QStringLiteral("--compare-archive-timestamps"),
        &output,
        &errors);
    failures += !require(exitCode == commandline::DifferentExit
                         && parseJson(output).value(QStringLiteral("status")).toString()
                             == QStringLiteral("different"),
                         "archive CLI should optionally compare DOS timestamps");

    failures += !require(writeFile(archiveRight,
                                   simpleZip(QString::fromUtf8("目录/数据.bin"), zipPayloadB,
                                             archiveTimeA)),
                         "different archive CLI fixture should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--archive-compare") << archiveLeft << archiveRight,
        &output,
        &errors);
    json = parseJson(output);
    failures += !require(exitCode == commandline::DifferentExit
                         && json.value(QStringLiteral("entriesRetained")).toInt() == 1
                         && json.value(QStringLiteral("entries")).toArray().first().toObject()
                                .value(QStringLiteral("right")).toObject()
                                .value(QStringLiteral("crc32Hex")).toString()
                             == zipPayloadBCrcHex,
                         "archive CLI should expose changed CRC metadata");
    failures += !require(writeFile(archiveLeft, QByteArray("not-a-zip")),
                         "invalid archive CLI fixture should be written");
    exitCode = runCommand(
        QStringList() << QStringLiteral("Compare.exe")
                      << QStringLiteral("--archive-compare") << archiveLeft << archiveRight,
        &output,
        &errors);
    failures += !require(exitCode == commandline::ErrorExit,
                         "archive CLI should reject malformed ZIP input");

    // V5.8-6: Unified CLI --report *.html support across binary & text modes
    {
        const QString hBinA = directory.filePath(QStringLiteral("html_a.bin"));
        const QString hBinB = directory.filePath(QStringLiteral("html_b.bin"));
        const QString hTxtA = directory.filePath(QStringLiteral("html_a.txt"));
        const QString hTxtB = directory.filePath(QStringLiteral("html_b.txt"));
        writeFile(hBinA, QByteArray("AAAA"));
        writeFile(hBinB, QByteArray("AAAB"));
        writeFile(hTxtA, QByteArray("line1\nline2\n"));
        writeFile(hTxtB, QByteArray("line1\nline2-changed\n"));
        const QString binHtml = directory.filePath(QStringLiteral("bin_report.html"));
        const QString txtHtml = directory.filePath(QStringLiteral("txt_report.html"));
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe")
                          << QStringLiteral("--binary-compare")
                          << QStringLiteral("--report") << binHtml
                          << hBinA << hBinB,
            &output, &errors);
        QFile bf(binHtml);
        failures += !require(exitCode == commandline::DifferentExit && bf.open(QIODevice::ReadOnly)
                                 && QString::fromUtf8(bf.readAll()).contains(QStringLiteral("<!DOCTYPE html>")),
                             "binary CLI --report *.html should write a standalone HTML report");

        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe")
                          << QStringLiteral("--text-compare")
                          << QStringLiteral("--report") << txtHtml
                          << hTxtA << hTxtB,
            &output, &errors);
        QFile tf(txtHtml);
        failures += !require(exitCode == commandline::DifferentExit && tf.open(QIODevice::ReadOnly)
                                 && QString::fromUtf8(tf.readAll()).contains(QStringLiteral("<!DOCTYPE html>")),
                             "text CLI --report *.html should write a standalone HTML report");
    }

    // Arch-6: Unified workflowrouter + CLI --auto-compare dispatch
    {
        const QString autoDirA = directory.filePath(QStringLiteral("auto_dir_a"));
        const QString autoDirB = directory.filePath(QStringLiteral("auto_dir_b"));
        QDir().mkpath(autoDirA);
        QDir().mkpath(autoDirB);
        writeFile(QDir(autoDirA).filePath(QStringLiteral("k.txt")), QByteArray("same"));
        writeFile(QDir(autoDirB).filePath(QStringLiteral("k.txt")), QByteArray("same"));
        const QString autoTxtA = directory.filePath(QStringLiteral("auto_a.txt"));
        const QString autoTxtB = directory.filePath(QStringLiteral("auto_b.txt"));
        const QString autoCsvA = directory.filePath(QStringLiteral("auto_a.csv"));
        const QString autoCsvB = directory.filePath(QStringLiteral("auto_b.csv"));
        const QString autoBinA = directory.filePath(QStringLiteral("auto_a.bin"));
        const QString autoBinB = directory.filePath(QStringLiteral("auto_b.bin"));
        writeFile(autoTxtA, QByteArray("hello\n"));
        writeFile(autoTxtB, QByteArray("hello\n"));
        writeFile(autoCsvA, QByteArray("a,b\n1,2\n"));
        writeFile(autoCsvB, QByteArray("a,b\n1,3\n"));
        writeFile(autoBinA, QByteArray("\x01\x02\x03", 3));
        writeFile(autoBinB, QByteArray("\x01\x02\x04", 3));

        failures += !require(workflowrouter::routePaths(autoDirA, autoDirB) == QLatin1String("folder")
                                 && workflowrouter::routePaths(autoTxtA, autoTxtB) == QLatin1String("text")
                                 && workflowrouter::routePaths(autoCsvA, autoCsvB) == QLatin1String("table")
                                 && workflowrouter::routePaths(autoBinA, autoBinB) == QLatin1String("binary")
                                 && workflowrouter::routeFiles(autoTxtA, QString()) == QLatin1String("text"),
                             "workflowrouter should classify folders, text, table, binary and single-side paths");

        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--auto-compare")
                          << autoDirA << autoDirB,
            &output, &errors);
        failures += !require(exitCode == commandline::EqualExit
                                 && parseJson(output).value(QStringLiteral("mode")).toString()
                                     == QStringLiteral("folder"),
                             "CLI --auto-compare should route two directories to folder mode");

        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--auto-compare")
                          << autoCsvA << autoCsvB,
            &output, &errors);
        failures += !require(exitCode == commandline::DifferentExit
                                 && parseJson(output).value(QStringLiteral("mode")).toString()
                                     == QStringLiteral("table"),
                             "CLI --auto-compare should route CSV files to table mode");

        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--auto-compare")
                          << autoTxtA << autoTxtB,
            &output, &errors);
        failures += !require(exitCode == commandline::EqualExit
                                 && parseJson(output).value(QStringLiteral("mode")).toString()
                                     == QStringLiteral("text"),
                             "CLI --auto-compare should route text files to text mode");

        // v6.2.0-4a: Custom format mask drives CLI --auto-compare routing
        const QString customCsvA = directory.filePath(QStringLiteral("custom_a.mycsv"));
        const QString customCsvB = directory.filePath(QStringLiteral("custom_b.mycsv"));
        writeFile(customCsvA, QByteArray("k,v\n1,2\n"));
        writeFile(customCsvB, QByteArray("k,v\n1,3\n"));
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--auto-compare")
                          << customCsvA << customCsvB,
            &output, &errors);
        failures += !require(exitCode == commandline::DifferentExit
                                 && parseJson(output).value(QStringLiteral("mode")).toString()
                                     == QStringLiteral("text"),
                             "without custom mask, plain-text .mycsv should route to text mode");

        QStringList customTableMasks = formatregistry::defaultMasks(QStringLiteral("table"));
        customTableMasks.append(QStringLiteral("*.mycsv"));
        formatregistry::setMasks(QStringLiteral("table"), customTableMasks);
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--auto-compare")
                          << customCsvA << customCsvB,
            &output, &errors);
        failures += !require(exitCode == commandline::DifferentExit
                                 && parseJson(output).value(QStringLiteral("mode")).toString()
                                     == QStringLiteral("table"),
                             "CLI --auto-compare should obey custom *.mycsv table mask");
        formatregistry::resetMasks();
    }

    // --- v6.3.0-3: CLI --patch (text/folder/binary) and --include-file-diffs (folder cascade HTML) ---
    {
        const QString tA = directory.filePath(QStringLiteral("cli_patch_a.txt"));
        const QString tB = directory.filePath(QStringLiteral("cli_patch_b.txt"));
        const QString tPatch = directory.filePath(QStringLiteral("cli_text.patch"));
        failures += !require(writeFile(tA, QByteArray("line1\nold\nline3\n"))
                             && writeFile(tB, QByteArray("line1\nnew\nline3\n")),
                             "CLI text patch fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-compare")
                          << tA << tB << QStringLiteral("--patch") << tPatch,
            &output, &errors);
        QFile tPatchFile(tPatch);
        failures += !require(exitCode == commandline::DifferentExit
                             && tPatchFile.open(QIODevice::ReadOnly)
                             && tPatchFile.readAll().contains("@@ "),
                             "CLI --text-compare --patch should export standard unified diff");

        const QString fDirA = directory.filePath(QStringLiteral("cli_fdir_a"));
        const QString fDirB = directory.filePath(QStringLiteral("cli_fdir_b"));
        QDir().mkpath(fDirA);
        QDir().mkpath(fDirB);
        failures += !require(writeFile(fDirA + QStringLiteral("/app.txt"), QByteArray("hello\nold\n"))
                             && writeFile(fDirB + QStringLiteral("/app.txt"), QByteArray("hello\nnew\n")),
                             "CLI folder patch/cascade fixtures should be written");
        const QString fPatch = directory.filePath(QStringLiteral("cli_folder.patch"));
        const QString fCascade = directory.filePath(QStringLiteral("cli_folder_cascade.html"));
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--folder-compare")
                          << fDirA << fDirB
                          << QStringLiteral("--report") << fCascade
                          << QStringLiteral("--include-file-diffs")
                          << QStringLiteral("--patch") << fPatch,
            &output, &errors);
        QFile fPatchFile(fPatch);
        QFile fCascadeFile(fCascade);
        failures += !require(exitCode == commandline::DifferentExit
                             && fPatchFile.open(QIODevice::ReadOnly)
                             && fPatchFile.readAll().contains("diff --git a/app.txt b/app.txt")
                             && fCascadeFile.open(QIODevice::ReadOnly)
                             && fCascadeFile.readAll().contains("<details class=\"filediff\""),
                             "CLI --folder-compare should support --include-file-diffs cascade HTML and --patch");

        const QString bA = directory.filePath(QStringLiteral("cli_bin_a.bin"));
        const QString bB = directory.filePath(QStringLiteral("cli_bin_b.bin"));
        const QString bPatch = directory.filePath(QStringLiteral("cli_bin.bfcpatch"));
        failures += !require(writeFile(bA, QByteArray::fromHex("00112233"))
                             && writeFile(bB, QByteArray::fromHex("00AA2233")),
                             "CLI binary patch fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--binary-compare")
                          << bA << bB << QStringLiteral("--patch") << bPatch,
            &output, &errors);
        QFile bPatchFile(bPatch);
        failures += !require(exitCode == commandline::DifferentExit
                             && bPatchFile.open(QIODevice::ReadOnly)
                             && bPatchFile.readAll().contains("CompareBinaryPatch"),
                             "CLI --binary-compare --patch should export .bfcpatch");
    }

    // --- v6.5.0-1 [P1]: CLI --merge must preserve UTF-16LE BOM original encoding ---
    {
        const QString uBase = directory.filePath(QStringLiteral("cli_merge_utf16_base.txt"));
        const QString uLeft = directory.filePath(QStringLiteral("cli_merge_utf16_left.txt"));
        const QString uRight = directory.filePath(QStringLiteral("cli_merge_utf16_right.txt"));
        const QString uOut = directory.filePath(QStringLiteral("cli_merge_utf16_out.txt"));
        const auto encodeUtf16Bom = [](const QString& s) {
            QByteArray raw("\xFF\xFE", 2);
            QStringEncoder enc(QStringConverter::Utf16LE);
            raw.append(enc.encode(s));
            return raw;
        };
        failures += !require(writeFile(uBase, encodeUtf16Bom(QStringLiteral("甲\r\n乙\r\n丙\r\n")))
                             && writeFile(uLeft, encodeUtf16Bom(QStringLiteral("甲改\r\n乙\r\n丙\r\n")))
                             && writeFile(uRight, encodeUtf16Bom(QStringLiteral("甲\r\n乙\r\n丙改\r\n"))),
                             "CLI UTF-16LE merge fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-merge")
                          << uBase << uLeft << uRight
                          << QStringLiteral("--merge-output") << uOut,
            &output, &errors);
        QFile outFile(uOut);
        const QByteArray outBytes = outFile.open(QIODevice::ReadOnly) ? outFile.readAll() : QByteArray();
        QStringDecoder dec16(QStringConverter::Utf16LE);
        const QString decoded = outBytes.size() >= 2 ? QString(dec16(outBytes.mid(2))) : QString();
        failures += !require(exitCode == commandline::EqualExit
                             && outBytes.startsWith(QByteArray("\xFF\xFE", 2))
                             && decoded == QStringLiteral("甲改\r\n乙\r\n丙改\r\n"),
                             "CLI --merge must preserve original UTF-16LE BOM encoding and CRLF line endings");
    }

    // --- v7.7.1: CLI --text-compare --structured semantic preprocessing & malformed fallback notice ---
    {
        const QString jA = directory.filePath(QStringLiteral("cli_struct_a.json"));
        const QString jB = directory.filePath(QStringLiteral("cli_struct_b.json"));
        const QString jBad = directory.filePath(QStringLiteral("cli_struct_bad.json"));
        failures += !require(writeFile(jA, QByteArray("{\"b\":2,\"a\":1}\n"))
                             && writeFile(jB, QByteArray("{\n  \"a\": 1,\n  \"b\": 2\n}\n"))
                             && writeFile(jBad, QByteArray("{\"broken\": [1, 2")),
                             "CLI structured JSON fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-compare")
                          << QStringLiteral("--structured") << QStringLiteral("auto")
                          << jA << jB,
            &output, &errors);
        failures += !require(exitCode == commandline::EqualExit
                                 && parseJson(output).value(QStringLiteral("equal")).toBool(),
                             "CLI --structured auto must treat key-reordered JSON as equal");

        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-compare")
                          << QStringLiteral("--structured") << QStringLiteral("json")
                          << jBad << jBad,
            &output, &errors);
        const QJsonObject badJsonObj = parseJson(output);
        failures += !require(exitCode == commandline::EqualExit
                                 && !badJsonObj.value(QStringLiteral("notice")).toString().isEmpty(),
                             "CLI --structured json on malformed JSON must emit fallback notice");

        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-compare")
                          << QStringLiteral("--structured") << QStringLiteral("bogus")
                          << jA << jB,
            &output, &errors);
        failures += !require(exitCode == commandline::ErrorExit,
                             "CLI --structured bogus must fail with invocation error");
    }

    // --- v7.7.1: CLI --archive-compare bounded JSON retention (--max-differences / --all-differences) ---
    {
        const QString zA = directory.filePath(QStringLiteral("bounded_a.zip"));
        const QString zB = directory.filePath(QStringLiteral("bounded_b.zip"));
        QString zErr;
        archivewriter::WriteOperation o1{archivewriter::WriteOperation::PutBytes, QStringLiteral("a_same.txt"), QByteArray("same"), QString()};
        archivewriter::WriteOperation o2{archivewriter::WriteOperation::PutBytes, QStringLiteral("b_same.txt"), QByteArray("same2"), QString()};
        archivewriter::WriteOperation o3a{archivewriter::WriteOperation::PutBytes, QStringLiteral("z_diff.txt"), QByteArray("left"), QString()};
        archivewriter::WriteOperation o3b{archivewriter::WriteOperation::PutBytes, QStringLiteral("z_diff.txt"), QByteArray("right"), QString()};
        failures += !require(archivewriter::modifyArchive(zA, {o1, o2, o3a}, &zErr)
                             && archivewriter::modifyArchive(zB, {o1, o2, o3b}, &zErr),
                             "bounded archive CLI fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--archive-compare")
                          << QStringLiteral("--max-differences") << QStringLiteral("1")
                          << zA << zB,
            &output, &errors);
        const QJsonObject truncJson = parseJson(output);
        failures += !require(exitCode == commandline::DifferentExit
                                 && truncJson.value(QStringLiteral("totalEntries")).toInt() == 3
                                 && truncJson.value(QStringLiteral("entriesRetained")).toInt() == 1
                                 && truncJson.value(QStringLiteral("entriesTruncated")).toBool()
                                 && truncJson.value(QStringLiteral("entries")).toArray().first().toObject()
                                        .value(QStringLiteral("left")).toObject()
                                        .value(QStringLiteral("path")).toString()
                                     == QStringLiteral("z_diff.txt"),
                             "CLI --archive-compare --max-differences 1 must truncate JSON and prioritize differing entries");

        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--archive-compare")
                          << QStringLiteral("--all-differences")
                          << zA << zB,
            &output, &errors);
        const QJsonObject allJson = parseJson(output);
        failures += !require(exitCode == commandline::DifferentExit
                                 && allJson.value(QStringLiteral("totalEntries")).toInt() == 3
                                 && allJson.value(QStringLiteral("entriesRetained")).toInt() == 3
                                 && !allJson.value(QStringLiteral("entriesTruncated")).toBool(),
                             "CLI --archive-compare --all-differences must retain all entries");
    }

    // --- v7.8.0: Phase 2 unified routing & CLI options (Tracks A/B/C/D) ---
    {
        // 1) WorkflowRouter: single-side .xls stays binary (not text), single-side .pptx/.odt/.rtf stay text
        failures += !require(workflowrouter::routeFiles(QStringLiteral("book.xls"), QString())
                                 == QLatin1String("binary")
                             && workflowrouter::routeFiles(QStringLiteral("a.xls"), QStringLiteral("b.xls"))
                                 == QLatin1String("table")
                             && workflowrouter::routeFiles(QStringLiteral("slides.pptx"), QString())
                                 == QLatin1String("text")
                             && workflowrouter::routeFiles(QStringLiteral("doc.odt"), QString())
                                 == QLatin1String("text")
                             && workflowrouter::routeFiles(QStringLiteral("note.rtf"), QString())
                                 == QLatin1String("text"),
                             "v7.8.0 workflowrouter should route single-side .xls to binary and .pptx/.odt/.rtf to text");

        // 2) Track B: --text-compare --align unsorted + --cli-help coverage
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--cli-help"),
            &output, &errors);
        failures += !require(exitCode == commandline::EqualExit
                             && output.contains(QStringLiteral("unsorted"))
                             && output.contains(QStringLiteral("--compare-versions"))
                             && output.contains(QStringLiteral("--image-channel"))
                             && output.contains(QStringLiteral("--archive-password")),
                             "v7.8.0 --cli-help must document unsorted, folder pro flags, image channel and archive passwords");

        const QString uTxtA = directory.filePath(QStringLiteral("unsorted_a.txt"));
        const QString uTxtB = directory.filePath(QStringLiteral("unsorted_b.txt"));
        const QString uTxtC = directory.filePath(QStringLiteral("unsorted_c.txt"));
        failures += !require(writeFile(uTxtA, QByteArray("beta\nalpha\nalpha\n"))
                             && writeFile(uTxtB, QByteArray("alpha\nbeta\nalpha\n"))
                             && writeFile(uTxtC, QByteArray("alpha\nbeta\nbeta\n")),
                             "unsorted text CLI fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-compare")
                          << QStringLiteral("--align") << QStringLiteral("unsorted")
                          << uTxtA << uTxtB,
            &output, &errors);
        failures += !require(exitCode == commandline::EqualExit
                             && parseJson(output).value(QStringLiteral("equal")).toBool(),
                             "CLI --align unsorted should treat same-multiset reordered lines as equal");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-compare")
                          << QStringLiteral("--align") << QStringLiteral("unsorted")
                          << uTxtA << uTxtC,
            &output, &errors);
        failures += !require(exitCode == commandline::DifferentExit,
                             "CLI --align unsorted must detect different duplicate counts");

        // 3) Track C: --table-compare --unimportant-column & --align-unsorted-rows
        const QString tblA = directory.filePath(QStringLiteral("tbl_v780_a.csv"));
        const QString tblB = directory.filePath(QStringLiteral("tbl_v780_b.csv"));
        const QString tblC = directory.filePath(QStringLiteral("tbl_v780_c.csv"));
        failures += !require(writeFile(tblA, QByteArray("id,note,val\n1,old,100\n2,keep,200\n"))
                             && writeFile(tblB, QByteArray("id,note,val\n1,new,100\n2,keep,200\n"))
                             && writeFile(tblC, QByteArray("id,note,val\n2,keep,200\n1,old,100\n")),
                             "v7.8.0 table CLI fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--table-compare")
                          << QStringLiteral("--unimportant-column") << QStringLiteral("1")
                          << tblA << tblB,
            &output, &errors);
        const QJsonObject tblMinorJson = parseJson(output);
        failures += !require(exitCode == commandline::DifferentExit
                             && tblMinorJson.value(QStringLiteral("minorDifferencesFound")).toString()
                                 == QStringLiteral("1")
                             && tblMinorJson.value(QStringLiteral("differences")).toArray()
                                    .first().toObject().value(QStringLiteral("isMinor")).toBool(),
                             "CLI --unimportant-column should mark note-only row diff as minor");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--table-compare")
                          << QStringLiteral("--align-unsorted-rows")
                          << tblA << tblC,
            &output, &errors);
        failures += !require(exitCode == commandline::EqualExit
                             && parseJson(output).value(QStringLiteral("equal")).toBool(),
                             "CLI --align-unsorted-rows should match reordered keyless CSV rows as equal");

        // 4) Track A: --folder-compare size/date/attribute filters & PE version injection
        const QString proDirA = directory.filePath(QStringLiteral("pro_dir_a"));
        const QString proDirB = directory.filePath(QStringLiteral("pro_dir_b"));
        QDir().mkpath(proDirA);
        QDir().mkpath(proDirB);
        const QString smallA = QDir(proDirA).filePath(QStringLiteral("small.txt"));
        const QString smallB = QDir(proDirB).filePath(QStringLiteral("small.txt"));
        const QString bigA = QDir(proDirA).filePath(QStringLiteral("big.txt"));
        const QString bigB = QDir(proDirB).filePath(QStringLiteral("big.txt"));
        failures += !require(writeFile(smallA, QByteArray("aa"))
                             && writeFile(smallB, QByteArray("bb"))
                             && writeFile(bigA, QByteArray(500, 'X'))
                             && writeFile(bigB, QByteArray(500, 'X')),
                             "v7.8.0 folder filter fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--folder-compare")
                          << QStringLiteral("--min-size") << QStringLiteral("100")
                          << proDirA << proDirB,
            &output, &errors);
        failures += !require(exitCode == commandline::EqualExit
                             && parseJson(output).value(QStringLiteral("entriesRetained")).toInt() == 1,
                             "CLI --min-size should exclude differing small files");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--folder-compare")
                          << QStringLiteral("--min-size") << QStringLiteral("200")
                          << QStringLiteral("--max-size") << QStringLiteral("100")
                          << proDirA << proDirB,
            &output, &errors);
        failures += !require(exitCode == commandline::ErrorExit,
                             "CLI --min-size > --max-size must fail with invocation error");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--folder-compare")
                          << QStringLiteral("--include-attributes") << QStringLiteral("Z")
                          << proDirA << proDirB,
            &output, &errors);
        failures += !require(exitCode == commandline::ErrorExit,
                             "CLI --include-attributes must reject invalid attribute letters");
        failures += !require(foldercompare::setFileReadOnly(bigA, true),
                             "setting read-only attribute on folder fixture should succeed");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--folder-compare")
                          << QStringLiteral("--min-size") << QStringLiteral("100")
                          << QStringLiteral("--compare-attributes")
                          << proDirA << proDirB,
            &output, &errors);
        const QJsonObject attrJson = parseJson(output);
        failures += !require(exitCode == commandline::DifferentExit
                             && attrJson.value(QStringLiteral("entries")).toArray().first().toObject()
                                    .value(QStringLiteral("leftAttributes")).toString().contains(QLatin1Char('R')),
                             "CLI --compare-attributes must detect read-only attribute mismatch");
        foldercompare::setFileReadOnly(bigA, false);

        const QString sysRoot = qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows"));
        const QString verDll = QDir(sysRoot).filePath(QStringLiteral("System32/version.dll"));
        const QString bcryptDll = QDir(sysRoot).filePath(QStringLiteral("System32/bcrypt.dll"));
        if (QFile::exists(verDll) && QFile::exists(bcryptDll)) {
            const QString peDirA = directory.filePath(QStringLiteral("pe_dir_a"));
            const QString peDirB = directory.filePath(QStringLiteral("pe_dir_b"));
            QDir().mkpath(peDirA);
            QDir().mkpath(peDirB);
            failures += !require(QFile::copy(verDll, QDir(peDirA).filePath(QStringLiteral("mod.dll")))
                                 && QFile::copy(verDll, QDir(peDirB).filePath(QStringLiteral("mod.dll"))),
                                 "PE version CLI fixtures should be copied");
            exitCode = runCommand(
                QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--folder-compare")
                              << QStringLiteral("--size-only") << QStringLiteral("--compare-versions")
                              << peDirA << peDirB,
                &output, &errors);
            const QJsonObject peEqJson = parseJson(output);
            const QJsonObject peEntry = peEqJson.value(QStringLiteral("entries")).toArray().first().toObject();
            failures += !require(exitCode == commandline::EqualExit
                                 && !peEntry.value(QStringLiteral("leftVersion")).toString().isEmpty()
                                 && peEntry.value(QStringLiteral("leftVersion")).toString()
                                     == peEntry.value(QStringLiteral("rightVersion")).toString(),
                                 "CLI --compare-versions must inject readPeFileVersionFast and populate versions");
        }

        // 5) Track D: --image-channel & --image-perceptual
        const QString chImgA = directory.filePath(QStringLiteral("ch_a.png"));
        const QString chImgB = directory.filePath(QStringLiteral("ch_b.png"));
        QImage imgA(4, 4, QImage::Format_ARGB32);
        QImage imgB(4, 4, QImage::Format_ARGB32);
        imgA.fill(qRgba(200, 100, 50, 255));
        imgB.fill(qRgba(10, 100, 50, 255));
        failures += !require(imgA.save(chImgA, "PNG") && imgB.save(chImgB, "PNG"),
                             "image channel CLI fixtures should be saved");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--image-compare")
                          << QStringLiteral("--image-channel") << QStringLiteral("g")
                          << chImgA << chImgB,
            &output, &errors);
        failures += !require(exitCode == commandline::EqualExit
                             && parseJson(output).value(QStringLiteral("differingPixels")).toString()
                                 == QStringLiteral("0"),
                             "CLI --image-channel g should report equal when only red channel differs");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--image-compare")
                          << QStringLiteral("--image-channel") << QStringLiteral("r")
                          << chImgA << chImgB,
            &output, &errors);
        failures += !require(exitCode == commandline::DifferentExit
                             && parseJson(output).value(QStringLiteral("differingPixels")).toString()
                                 == QStringLiteral("16"),
                             "CLI --image-channel r should detect all 16 differing red pixels");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--image-compare")
                          << QStringLiteral("--image-channel") << QStringLiteral("invalid")
                          << chImgA << chImgB,
            &output, &errors);
        failures += !require(exitCode == commandline::ErrorExit,
                             "CLI --image-channel must reject unknown channel values");
        QImage percA(8, 8, QImage::Format_ARGB32);
        QImage percB(8, 8, QImage::Format_ARGB32);
        percA.fill(qRgba(120, 120, 120, 255));
        percB.fill(qRgba(121, 120, 120, 255));
        const QString pImgA = directory.filePath(QStringLiteral("perc_a.png"));
        const QString pImgB = directory.filePath(QStringLiteral("perc_b.png"));
        failures += !require(percA.save(pImgA, "PNG") && percB.save(pImgB, "PNG"),
                             "image perceptual CLI fixtures should be saved");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--image-compare")
                          << QStringLiteral("--image-perceptual")
                          << QStringLiteral("--image-tolerance") << QStringLiteral("2")
                          << pImgA << pImgB,
            &output, &errors);
        failures += !require(exitCode == commandline::EqualExit,
                             "CLI --image-perceptual should tolerate tiny 1-unit Lab difference");

        // 6) Track D: --archive-password / --archive-left-password / --archive-right-password (zero echo)
        const QString encZipLeft = directory.filePath(QStringLiteral("enc_left.zip"));
        const QString encZipRight = directory.filePath(QStringLiteral("enc_right.zip"));
        const QString plainZip = directory.filePath(QStringLiteral("enc_plain.zip"));
        const QByteArray secretPayload("Compare v7.8.0 encrypted archive payload!");
        const QString leftSecret = QStringLiteral("LeftPass_v780_Secret!");
        const QString rightSecret = QStringLiteral("RightPass_v780_Secret!");
        failures += !require(
            writeFile(encZipLeft, simpleZip(QStringLiteral("secret.txt"), secretPayload, archiveTimeA, leftSecret))
            && writeFile(encZipRight, simpleZip(QStringLiteral("secret.txt"), secretPayload, archiveTimeA, rightSecret))
            && writeFile(plainZip, simpleZip(QStringLiteral("secret.txt"), secretPayload, archiveTimeA)),
            "encrypted ZIP CLI fixtures should be written");

        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--archive-compare")
                          << encZipLeft << plainZip,
            &output, &errors);
        const QJsonObject encNeedJson = parseJson(output);
        failures += !require(exitCode == commandline::DifferentExit
                             && encNeedJson.value(QStringLiteral("authStatus")).toString()
                                 == QStringLiteral("password_required")
                             && encNeedJson.value(QStringLiteral("leftNeedsPassword")).toBool(),
                             "CLI encrypted ZIP without password must emit password_required");

        const QString wrongSecret = QStringLiteral("WrongPass_NeverEcho_999");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--archive-compare")
                          << QStringLiteral("--archive-password") << wrongSecret
                          << encZipLeft << plainZip,
            &output, &errors);
        const QJsonObject encWrongJson = parseJson(output);
        failures += !require(exitCode == commandline::ErrorExit
                             && encWrongJson.value(QStringLiteral("authStatus")).toString()
                                 == QStringLiteral("wrong_password")
                             && !output.contains(wrongSecret) && !errors.contains(wrongSecret),
                             "CLI encrypted ZIP with wrong password must report wrong_password and never echo secret");

        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--archive-compare")
                          << QStringLiteral("--archive-password") << leftSecret
                          << encZipLeft << plainZip,
            &output, &errors);
        const QJsonObject encOkJson = parseJson(output);
        failures += !require(exitCode == commandline::EqualExit
                             && encOkJson.value(QStringLiteral("authStatus")).toString()
                                 == QStringLiteral("unlocked")
                             && !output.contains(leftSecret) && !errors.contains(leftSecret),
                             "CLI --archive-password should unlock encrypted ZIP cleanly without echoing secret");

        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--archive-compare")
                          << QStringLiteral("--archive-left-password") << leftSecret
                          << QStringLiteral("--archive-right-password") << rightSecret
                          << encZipLeft << encZipRight,
            &output, &errors);
        failures += !require(exitCode == commandline::EqualExit
                             && !output.contains(leftSecret) && !errors.contains(leftSecret)
                             && !output.contains(rightSecret) && !errors.contains(rightSecret),
                             "CLI per-side archive passwords should unlock both sides without echoing secrets");
    }

    // v7.11.0 Batch 1: --folder-compare --compare-rules (FileContentPipeline) + streaming JSON + safe --folder-sync default
    {
        const QString rLeft = directory.filePath(QStringLiteral("cli_rules_L"));
        const QString rRight = directory.filePath(QStringLiteral("cli_rules_R"));
        QDir().mkpath(rLeft);
        QDir().mkpath(rRight);
        failures += !require(
            writeFile(rLeft + QStringLiteral("/data.json"), "{\"z\":1,\"a\":2}\n")
                && writeFile(rRight + QStringLiteral("/data.json"), "{\n  \"a\": 2,\n  \"z\": 1\n}\n")
                && writeFile(rLeft + QStringLiteral("/doc.rtf"), "{\\rtf1\\ansi Alpha Beta\\par}")
                && writeFile(rRight + QStringLiteral("/doc.rtf"), "{\\rtf1\\ansi\\b0 Alpha   Beta\\par}"),
            "CLI --compare-rules fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--folder-compare")
                          << QStringLiteral("--compare-rules")
                          << rLeft << rRight,
            &output, &errors);
        const QJsonObject rulesJson = parseJson(output);
        failures += !require(exitCode == commandline::EqualExit
                             && rulesJson.value(QStringLiteral("equal")).toBool()
                             && rulesJson.value(QStringLiteral("entriesRetained")).toInt() == 2
                             && rulesJson.value(QStringLiteral("entries")).toArray().size() == 2,
                             "CLI --folder-compare --compare-rules must normalize JSON and extract RTF via FileContentPipeline with valid streaming JSON");

        // Safe default --folder-sync --dry-run (without --sync-mode) must default to update-ltr (no deletes, no B->A)
        const QString sLeft = directory.filePath(QStringLiteral("cli_sync_def_L"));
        const QString sRight = directory.filePath(QStringLiteral("cli_sync_def_R"));
        QDir().mkpath(sLeft);
        QDir().mkpath(sRight);
        failures += !require(
            writeFile(sLeft + QStringLiteral("/only_left.txt"), "L")
                && writeFile(sRight + QStringLiteral("/only_right.txt"), "R"),
            "CLI default sync fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--folder-sync")
                          << QStringLiteral("--dry-run") << sLeft << sRight,
            &output, &errors);
        const QJsonObject syncDefJson = parseJson(output);
        failures += !require(exitCode == commandline::DifferentExit
                             && syncDefJson.value(QStringLiteral("syncMode")).toString() == QStringLiteral("update-ltr")
                             && syncDefJson.value(QStringLiteral("leftToRightCount")).toInt() == 1
                             && syncDefJson.value(QStringLiteral("rightToLeftCount")).toInt() == 0
                             && syncDefJson.value(QStringLiteral("deleteRightCount")).toInt() == 0,
                             "CLI --folder-sync without --sync-mode must default to safe update-ltr");
    }

    // --- v8.0.0 Batch 2: CLI --text-merge --structured (JSON/YAML/malformed fallback & encoding preservation) ---
    {
        const QString smBase = directory.filePath(QStringLiteral("sm_base.json"));
        const QString smLeft = directory.filePath(QStringLiteral("sm_left.json"));
        const QString smRight = directory.filePath(QStringLiteral("sm_right.json"));
        const QString smOut = directory.filePath(QStringLiteral("sm_out.json"));
        const QByteArray utf8Bom("\xEF\xBB\xBF", 3);
        failures += !require(
            writeFile(smBase, utf8Bom + "{\r\n  \"a\": 1,\r\n  \"b\": 2\r\n}\r\n")
                && writeFile(smLeft, utf8Bom + "{\r\n  \"b\": 2,\r\n  \"a\": 10\r\n}\r\n")
                && writeFile(smRight, utf8Bom + "{\r\n  \"a\": 1,\r\n  \"b\": 20\r\n}\r\n"),
            "CLI structured merge JSON fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-merge")
                          << QStringLiteral("--structured") << QStringLiteral("auto")
                          << smBase << smLeft << smRight
                          << QStringLiteral("--merge-output") << smOut,
            &output, &errors);
        const QJsonObject smJson = parseJson(output);
        QFile smOutFile(smOut);
        const QByteArray smBytes = smOutFile.open(QIODevice::ReadOnly) ? smOutFile.readAll() : QByteArray();
        failures += !require(exitCode == commandline::EqualExit
                             && smJson.value(QStringLiteral("structuredMerge")).toBool()
                             && smJson.value(QStringLiteral("structuredFormat")).toString() == QStringLiteral("json")
                             && smJson.value(QStringLiteral("clean")).toBool()
                             && smBytes.startsWith(utf8Bom) && smBytes.contains("\r\n")
                             && smBytes.contains("10") && smBytes.contains("20"),
                             "CLI --text-merge --structured auto must cleanly merge reordered JSON and preserve UTF-8 BOM + CRLF");

        // Conflict exit code 1 with structured conflict paths
        const QString ycBase = directory.filePath(QStringLiteral("sm_conf_b.yaml"));
        const QString ycLeft = directory.filePath(QStringLiteral("sm_conf_l.yaml"));
        const QString ycRight = directory.filePath(QStringLiteral("sm_conf_r.yaml"));
        const QString ycOut = directory.filePath(QStringLiteral("sm_conf_out.yaml"));
        failures += !require(
            writeFile(ycBase, "kind: Service\nmetadata:\n  name: s1\nspec:\n  port: 80\n---\nkind: ConfigMap\nmetadata:\n  name: c1\ndata:\n  v: 1\n")
                && writeFile(ycLeft, "kind: Service\nmetadata:\n  name: s1\nspec:\n  port: 8080\n---\nkind: ConfigMap\nmetadata:\n  name: c1\ndata:\n  v: 1\n")
                && writeFile(ycRight, "kind: Service\nmetadata:\n  name: s1\nspec:\n  port: 9090\n---\nkind: ConfigMap\nmetadata:\n  name: c1\ndata:\n  v: 2\n"),
            "CLI multi-doc YAML conflict fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-merge")
                          << QStringLiteral("--structured") << QStringLiteral("yaml")
                          << ycBase << ycLeft << ycRight
                          << QStringLiteral("--merge-output") << ycOut,
            &output, &errors);
        const QJsonObject ycJson = parseJson(output);
        failures += !require(exitCode == commandline::DifferentExit
                             && ycJson.value(QStringLiteral("structuredMerge")).toBool()
                             && !ycJson.value(QStringLiteral("clean")).toBool()
                             && ycJson.value(QStringLiteral("conflicts")).toArray().size() == 1,
                             "CLI --text-merge --structured yaml must return exit code 1 with 1 exact semantic conflict");

        // Malformed JSON: auto safely falls back to line merge; explicit json returns ErrorExit without corrupting existing output
        const QString badLeft = directory.filePath(QStringLiteral("sm_bad_l.json"));
        const QString badOutAuto = directory.filePath(QStringLiteral("sm_bad_auto.json"));
        const QString badOutStrict = directory.filePath(QStringLiteral("sm_bad_strict.json"));
        failures += !require(writeFile(badLeft, "{ broken json") && writeFile(badOutStrict, "SENTINEL"),
                             "malformed structured merge fixtures should be written");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-merge")
                          << QStringLiteral("--structured") << QStringLiteral("auto")
                          << smBase << badLeft << smRight
                          << QStringLiteral("--merge-output") << badOutAuto,
            &output, &errors);
        const QJsonObject fbJson = parseJson(output);
        failures += !require((exitCode == commandline::EqualExit || exitCode == commandline::DifferentExit)
                             && fbJson.value(QStringLiteral("structuredFallback")).toBool()
                             && !fbJson.value(QStringLiteral("notice")).toString().isEmpty(),
                             "CLI --structured auto must safely fall back to line merge on malformed JSON");
        exitCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--text-merge")
                          << QStringLiteral("--structured") << QStringLiteral("json")
                          << smBase << badLeft << smRight
                          << QStringLiteral("--merge-output") << badOutStrict,
            &output, &errors);
        QFile sentinelCheck(badOutStrict);
        const QByteArray sentinelBytes = sentinelCheck.open(QIODevice::ReadOnly) ? sentinelCheck.readAll() : QByteArray();
        failures += !require(exitCode == commandline::ErrorExit && sentinelBytes == "SENTINEL",
                             "CLI explicit --structured json on malformed input must return ErrorExit without corrupting output");
    }

    // Batch 3 (v8.0.0): --cli-help must document --cli-batch-stdin JSONL protocol contract
    {
        QString helpOut;
        QString helpErr;
        const int helpCode = runCommand(
            QStringList() << QStringLiteral("Compare.exe") << QStringLiteral("--cli-help"),
            &helpOut, &helpErr);
        failures += !require(
            helpCode == commandline::EqualExit
                && helpOut.contains(QStringLiteral("--cli-batch-stdin"))
                && helpOut.contains(QStringLiteral("JSONL"))
                && helpOut.contains(QStringLiteral("exitCode")),
            "--cli-help must document --cli-batch-stdin JSONL request/response contract");
    }

    // Batch 3 (v9.0.0): Standard -h/--help/?/-v/--version flags & Compare.com console forwarder
    {
        auto checkCliFlag = [](const char* flag, bool expected) {
            char arg0[] = "Compare";
            char buf[64]{};
            std::strncpy(buf, flag, sizeof(buf) - 1);
            char* argv[] = {arg0, buf};
            return commandline::isCliRequest(2, argv) == expected;
        };
        failures += !require(checkCliFlag("-h", true)
                             && checkCliFlag("--help", true)
                             && checkCliFlag("/?", true)
                             && checkCliFlag("-?", true)
                             && checkCliFlag("-v", true)
                             && checkCliFlag("--version", true)
                             && checkCliFlag("--cli-help", true)
                             && checkCliFlag("--cli-version", true)
                             && checkCliFlag("--wait", false)
                             && checkCliFlag("--merge", false)
                             && checkCliFlag("left.txt", false),
                             "isCliRequest must recognize standard -h/--help/?/-v/--version and keep GUI flags non-CLI");

        const QString expectedVer = QStringLiteral("%1 %2")
            .arg(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION),
                 QString::fromLatin1(BINARY_FILE_COMPARER_BUILD));
        for (const QString& flag : {QStringLiteral("-v"), QStringLiteral("--version"), QStringLiteral("--cli-version")}) {
            QString vOut;
            QString vErr;
            const int vCode = runCommand(QStringList{QStringLiteral("Compare.exe"), flag}, &vOut, &vErr);
            failures += !require(vCode == commandline::EqualExit
                                 && vOut.trimmed() == expectedVer
                                 && vErr.isEmpty(),
                                 "-v/--version/--cli-version must print exact version+build and exit 0");
        }
        for (const QString& flag : {QStringLiteral("-h"), QStringLiteral("--help"), QStringLiteral("/?"), QStringLiteral("-?")}) {
            QString hOut;
            QString hErr;
            const int hCode = runCommand(QStringList{QStringLiteral("Compare.exe"), flag}, &hOut, &hErr);
            failures += !require(hCode == commandline::EqualExit
                                 && hOut.contains(QStringLiteral("--text-compare"))
                                 && hOut.contains(QStringLiteral("--wait"))
                                 && hErr.isEmpty(),
                                 "-h/--help/? must print help text including --wait and exit 0");
        }

#ifdef Q_OS_WIN
        // End-to-end Compare.com -> Compare.exe forwarding (exit codes 0/1/2, stdout/stderr, stdin JSONL pipe)
        const QDir binDir(QCoreApplication::applicationDirPath());
        const QString compareCom = binDir.filePath(QStringLiteral("Compare.com"));
        const QString compareExe = binDir.filePath(QStringLiteral("Compare.exe"));
        const bool hasComAndExe = QFileInfo::exists(compareCom) && QFileInfo::exists(compareExe);
        failures += !require(hasComAndExe,
                             "Compare.com and Compare.exe must both be built alongside test_commandline");
        if (hasComAndExe) {
            auto runCom = [&](const QStringList& args, const QByteArray& stdinData,
                              QString* outStr, QString* errStr) -> int {
                QProcess proc;
                proc.setProgram(compareCom);
                proc.setArguments(args);
                proc.start();
                if (!proc.waitForStarted(5000)) {
                    return -1;
                }
                if (!stdinData.isEmpty()) {
                    proc.write(stdinData);
                }
                proc.closeWriteChannel();
                if (!proc.waitForFinished(15000)) {
                    proc.kill();
                    proc.waitForFinished(2000);
                    return -2;
                }
                if (outStr) *outStr = QString::fromUtf8(proc.readAllStandardOutput());
                if (errStr) *errStr = QString::fromUtf8(proc.readAllStandardError());
                return proc.exitCode();
            };

            QString comOut;
            QString comErr;
            int code = runCom({QStringLiteral("--version")}, {}, &comOut, &comErr);
            failures += !require(code == 0 && comOut.trimmed() == expectedVer && comErr.isEmpty(),
                                 "Compare.com --version must forward stdout cleanly and return exit code 0");

            code = runCom({QStringLiteral("-h")}, {}, &comOut, &comErr);
            failures += !require(code == 0 && comOut.contains(QStringLiteral("--text-compare")) && comErr.isEmpty(),
                                 "Compare.com -h must forward help output and return exit code 0");

            const QString eqA = directory.filePath(QStringLiteral("com_eq_a.txt"));
            const QString eqB = directory.filePath(QStringLiteral("com_eq_b.txt"));
            const QString diffB = directory.filePath(QStringLiteral("com_diff_b.txt"));
            failures += !require(writeFile(eqA, "hello world\n")
                                 && writeFile(eqB, "hello world\n")
                                 && writeFile(diffB, "hello compare\n"),
                                 "Compare.com text fixtures should be written");

            code = runCom({QStringLiteral("--text-compare"), eqA, eqB}, {}, &comOut, &comErr);
            failures += !require(code == commandline::EqualExit && !comOut.isEmpty(),
                                 "Compare.com --text-compare equal files must return exit code 0");

            code = runCom({QStringLiteral("--text-compare"), eqA, diffB}, {}, &comOut, &comErr);
            failures += !require(code == commandline::DifferentExit && !comOut.isEmpty(),
                                 "Compare.com --text-compare different files must return exit code 1");

            code = runCom({QStringLiteral("--text-compare"), eqA}, {}, &comOut, &comErr);
            failures += !require(code == commandline::ErrorExit && !comErr.isEmpty(),
                                 "Compare.com invalid CLI invocation must forward stderr and return exit code 2");

            // Stdin JSONL forwarding through Compare.com --cli-batch-stdin
            const QJsonArray reqArgs{QStringLiteral("--text-compare"), eqA, diffB};
            const QByteArray batchReq = QJsonDocument(reqArgs).toJson(QJsonDocument::Compact) + "\n";
            code = runCom({QStringLiteral("--cli-batch-stdin")}, batchReq, &comOut, &comErr);
            const QJsonObject batchResp = parseJson(comOut);
            failures += !require(code == commandline::EqualExit
                                 && batchResp.value(QStringLiteral("exitCode")).toInt(-1) == commandline::DifferentExit,
                                 "Compare.com --cli-batch-stdin must forward piped stdin/stdout cleanly");
        }
#endif
    }

    if (failures == 0) {
        std::cout << "All command line tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
