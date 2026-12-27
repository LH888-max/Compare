#include "appversion.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QImage>
#include <QProcess>
#include <QSettings>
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

void append16(QByteArray* data, quint16 value)
{
    data->append(static_cast<char>(value & 0xffu));
    data->append(static_cast<char>((value >> 8) & 0xffu));
}

void append32(QByteArray* data, quint32 value)
{
    append16(data, static_cast<quint16>(value));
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

quint32 ieeeCrc32(const QByteArray& data)
{
    quint32 crc = 0xFFFFFFFFu;
    for (char ch : data) {
        crc ^= static_cast<unsigned char>(ch);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

QByteArray simpleZip(const QString& path, const QByteArray& payload)
{
    const QByteArray name = path.toUtf8();
    const quint32 crc = ieeeCrc32(payload);
    QByteArray local;
    append32(&local, 0x04034b50u);
    append16(&local, 20); append16(&local, 0x0800u); append16(&local, 0);
    append16(&local, 0); append16(&local, 0);
    append32(&local, crc);
    append32(&local, static_cast<quint32>(payload.size()));
    append32(&local, static_cast<quint32>(payload.size()));
    append16(&local, static_cast<quint16>(name.size())); append16(&local, 0);
    local += name;
    local += payload;

    QByteArray central;
    append32(&central, 0x02014b50u);
    append16(&central, 20); append16(&central, 20); append16(&central, 0x0800u);
    append16(&central, 0); append16(&central, 0); append16(&central, 0);
    append32(&central, crc);
    append32(&central, static_cast<quint32>(payload.size()));
    append32(&central, static_cast<quint32>(payload.size()));
    append16(&central, static_cast<quint16>(name.size())); append16(&central, 0); append16(&central, 0);
    append16(&central, 0); append16(&central, 0); append32(&central, 0); append32(&central, 0);
    central += name;

    QByteArray archive = local + central;
    append32(&archive, 0x06054b50u);
    append16(&archive, 0); append16(&archive, 0); append16(&archive, 1);
    append16(&archive, 1); append32(&archive, static_cast<quint32>(central.size()));
    append32(&archive, static_cast<quint32>(local.size())); append16(&archive, 0);
    return archive;
}

bool runProcess(const QString& executable,
                const QStringList& arguments,
                int* exitCode,
                QByteArray* output,
                QByteArray* errors)
{
    QProcess process;
    process.setProgram(executable);
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted(5000) || !process.waitForFinished(30000)) {
        process.kill();
        process.waitForFinished();
        return false;
    }
    *exitCode = process.exitCode();
    *output = process.readAllStandardOutput();
    *errors = process.readAllStandardError();
    return process.exitStatus() == QProcess::NormalExit;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    const QString executable = QDir(QCoreApplication::applicationDirPath())
        .absoluteFilePath(QStringLiteral("../../bin/Compare.exe"));
    QTemporaryDir directory;
    if (!require(QFile::exists(executable), "full-build CLI executable should exist")
        || !require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    int failures = 0;
    int exitCode = -1;
    QByteArray output;
    QByteArray errors;
    failures += !require(runProcess(executable,
                                    QStringList() << QStringLiteral("--cli-version"),
                                    &exitCode,
                                    &output,
                                    &errors)
                         && exitCode == 0
                         && output.contains(BINARY_FILE_COMPARER_VERSION),
                         "packaged application entry point should expose CLI version output");

    const QString left = directory.filePath(QString::fromUtf8("左侧 数据.bin"));
    const QString right = directory.filePath(QString::fromUtf8("右侧 数据.bin"));
    failures += !require(writeFile(left, QByteArray("abc"))
                         && writeFile(right, QByteArray("axc")),
                         "process-level CLI fixtures should be written");

    const QString shellFile = directory.filePath(
        QString::fromUtf8("资源管理器 选择左侧.bin"));
    failures += !require(writeFile(shellFile, QByteArray("shell")),
                         "Explorer shell fixture should be written");
    QSettings shellSettings(QSettings::NativeFormat,
                            QSettings::UserScope,
                            QStringLiteral("LiHao"),
                            QStringLiteral("Compare"));
    const QString selectedLeftKey = QStringLiteral("explorer/selectedLeftPath");
    const bool hadSelectedLeft = shellSettings.contains(selectedLeftKey);
    const QVariant previousSelectedLeft = shellSettings.value(selectedLeftKey);
    const bool shellProcessPassed = runProcess(
        executable,
        QStringList() << QStringLiteral("--shell-select-left") << shellFile,
        &exitCode,
        &output,
        &errors);
    shellSettings.sync();
    const QString selectedLeft = shellSettings.value(selectedLeftKey).toString();
    if (hadSelectedLeft) {
        shellSettings.setValue(selectedLeftKey, previousSelectedLeft);
    } else {
        shellSettings.remove(selectedLeftKey);
    }
    shellSettings.sync();
    failures += !require(shellProcessPassed && exitCode == 0
                             && output.isEmpty() && errors.isEmpty()
                             && selectedLeft
                                    == QDir::toNativeSeparators(
                                        QFileInfo(shellFile).canonicalFilePath()),
                         "real Explorer select-left process should persist a Unicode path and exit silently");

    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--binary-compare")
                                           << left << right
                                           << QStringLiteral("--buffer-mib") << QStringLiteral("1"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 1,
                         "real CLI process should return exit 1 for different files");
    const QJsonObject json = QJsonDocument::fromJson(output.trimmed()).object();
    failures += !require(json.value(QStringLiteral("status")).toString()
                             == QStringLiteral("different")
                         && json.value(QStringLiteral("bytesCompared")).toString()
                             == QStringLiteral("3"),
                         "real CLI process should emit parseable JSON on stdout");

    failures += !require(writeFile(left, QByteArray("Alpha   beta\n"))
                         && writeFile(right, QByteArray("alpha beta\n")),
                         "process-level text CLI fixtures should be written");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--text-compare")
                                           << left << right
                                           << QStringLiteral("--ignore-whitespace")
                                           << QStringLiteral("--ignore-case"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real CLI process should run streaming text comparison");
    const QJsonObject textJson = QJsonDocument::fromJson(output.trimmed()).object();
    failures += !require(textJson.value(QStringLiteral("mode")).toString()
                             == QStringLiteral("text")
                         && textJson.value(QStringLiteral("status")).toString()
                             == QStringLiteral("equal"),
                         "real text CLI process should emit parseable JSON on stdout");

    const QString mergeBase = directory.filePath(QString::fromUtf8("真实 基准.txt"));
    const QString mergeLeft = directory.filePath(QString::fromUtf8("真实 左侧.txt"));
    const QString mergeRight = directory.filePath(QString::fromUtf8("真实 右侧.txt"));
    const QString mergeOutput = directory.filePath(QString::fromUtf8("真实 合并结果.txt"));
    failures += !require(writeFile(mergeBase, QByteArray("one\ntwo\nthree\n"))
                         && writeFile(mergeLeft, QByteArray("one\nLEFT\nthree\n"))
                         && writeFile(mergeRight, QByteArray("one\ntwo\nRIGHT\n")),
                         "process-level text merge fixtures should be written");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--text-merge")
                                           << mergeBase << mergeLeft << mergeRight
                                           << QStringLiteral("--merge-output") << mergeOutput
                                           << QStringLiteral("--progress"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real CLI process should run three-way text merge");
    const QJsonObject mergeJson = QJsonDocument::fromJson(output.trimmed()).object();
    QFile mergedFile(mergeOutput);
    failures += !require(mergeJson.value(QStringLiteral("mode")).toString()
                             == QStringLiteral("text-merge")
                         && mergeJson.value(QStringLiteral("status")).toString()
                             == QStringLiteral("clean")
                         && mergedFile.open(QIODevice::ReadOnly)
                         && mergedFile.readAll() == QByteArray("one\nLEFT\nRIGHT\n")
                         && errors.contains("progress"),
                         "real text merge process should save exact output and progress");

    failures += !require(writeFile(left, QByteArray("id,value\n2,b\n1,a\n"))
                         && writeFile(right, QByteArray("id,value\n1,a\n2,b\n")),
                         "process-level table CLI fixtures should be written");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--table-compare")
                                           << left << right
                                           << QStringLiteral("--key-column") << QStringLiteral("0")
                                           << QStringLiteral("--sort-by-key")
                                           << QStringLiteral("--sort-memory-mib") << QStringLiteral("1")
                                           << QStringLiteral("--sort-temp") << directory.path(),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real CLI process should run external-sort table comparison");
    const QJsonObject tableJson = QJsonDocument::fromJson(output.trimmed()).object();
    failures += !require(tableJson.value(QStringLiteral("mode")).toString()
                             == QStringLiteral("table")
                         && tableJson.value(QStringLiteral("status")).toString()
                             == QStringLiteral("equal"),
                         "real table CLI process should emit parseable JSON on stdout");

    QFile::remove(left);
    QFile::remove(right);
    failures += !require(QFile::copy(executable, left) && QFile::copy(executable, right),
                         "process-level executable CLI fixtures should be copied");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--executable-compare")
                                           << left << right
                                           << QStringLiteral("--progress"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real CLI process should run executable metadata comparison");
    const QJsonObject executableJson = QJsonDocument::fromJson(output.trimmed()).object();
    const bool executableOutputValid =
        executableJson.value(QStringLiteral("mode")).toString() == QStringLiteral("executable")
        && executableJson.value(QStringLiteral("status")).toString() == QStringLiteral("equal")
        && !executableJson.value(QStringLiteral("leftFields")).toObject().isEmpty()
        && errors.contains("files=2 total=2");
    if (!executableOutputValid) {
        std::cerr << "Executable CLI stdout: " << output.constData() << std::endl
                  << "Executable CLI stderr: " << errors.constData() << std::endl;
    }
    failures += !require(executableOutputValid,
                         "real executable CLI process should emit metadata JSON and progress");

    const QString mediaLeft = directory.filePath(QString::fromUtf8("左侧 媒体.mp3"));
    const QString mediaRight = directory.filePath(QString::fromUtf8("右侧 媒体.mp3"));
    failures += !require(writeFile(mediaLeft, mediaMp3(QString::fromUtf8("真实进程")))
                         && writeFile(mediaRight, mediaMp3(QString::fromUtf8("真实进程"))),
                         "process-level media CLI fixtures should be written");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--media-compare")
                                           << mediaLeft << mediaRight
                                           << QStringLiteral("--progress"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real CLI process should run media tag comparison");
    const QJsonObject mediaJson = QJsonDocument::fromJson(output.trimmed()).object();
    failures += !require(mediaJson.value(QStringLiteral("mode")).toString()
                              == QStringLiteral("media")
                         && mediaJson.value(QStringLiteral("status")).toString()
                              == QStringLiteral("equal")
                         && mediaJson.value(QStringLiteral("leftFields")).toObject()
                                .value(QStringLiteral("ID3v2/TIT2")).toString()
                              == QString::fromUtf8("真实进程")
                         && errors.contains("files=2 total=2"),
                          "real media CLI process should preserve Unicode tags and progress");

    const QString opusLeft = directory.filePath(QString::fromUtf8("左侧 标签.opus"));
    const QString opusRight = directory.filePath(QString::fromUtf8("右侧 标签.opus"));
    failures += !require(writeFile(opusLeft, mediaOpus(QString::fromUtf8("真实 Opus")))
                         && writeFile(opusRight, mediaOpus(QString::fromUtf8("真实 Opus"))),
                         "process-level Opus fixtures should be written");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--media-compare")
                                           << opusLeft << opusRight,
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real CLI process should run Opus tag comparison");
    const QJsonObject opusJson = QJsonDocument::fromJson(output.trimmed()).object();
    failures += !require(opusJson.value(QStringLiteral("leftFormat")).toString()
                              == QStringLiteral("Ogg Opus")
                         && opusJson.value(QStringLiteral("leftFields")).toObject()
                                .value(QStringLiteral("Opus/TITLE")).toString()
                              == QString::fromUtf8("真实 Opus"),
                         "real media CLI process should preserve Unicode OpusTags");

    const QString mp4Left = directory.filePath(QString::fromUtf8("左侧 M4A.m4a"));
    const QString mp4Right = directory.filePath(QString::fromUtf8("右侧 M4A.m4a"));
    failures += !require(writeFile(mp4Left, mediaMp4(QString::fromUtf8("真实 M4A")))
                         && writeFile(mp4Right, mediaMp4(QString::fromUtf8("真实 M4A"))),
                         "process-level MP4 fixtures should be written");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--media-compare")
                                           << mp4Left << mp4Right,
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real CLI process should run MP4 tag comparison");
    const QJsonObject mp4Json = QJsonDocument::fromJson(output.trimmed()).object();
    failures += !require(mp4Json.value(QStringLiteral("leftFormat")).toString()
                              == QStringLiteral("MP4/M4A")
                         && mp4Json.value(QStringLiteral("leftFields")).toObject()
                                .value(QStringLiteral("MP4/Title")).toString()
                              == QString::fromUtf8("真实 M4A"),
                         "real media CLI process should preserve Unicode MP4 tags");

    const QString registryLeft = directory.filePath(QString::fromUtf8("左侧 注册表.reg"));
    const QString registryRight = directory.filePath(QString::fromUtf8("右侧 注册表.reg"));
    const QByteArray registryHeader("Windows Registry Editor Version 5.00\r\n\r\n");
    failures += !require(
        writeFile(registryLeft, registryHeader
                      + "[HKEY_CURRENT_USER\\Software\\Process]\r\n\"Name\"=\"真实进程\"\r\n")
            && writeFile(registryRight, registryHeader
                      + "[hkcu\\software\\process]\r\n\"name\"=\"真实进程\"\r\n"),
        "process-level registry fixtures should be written");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--registry-compare")
                                           << registryLeft << registryRight
                                           << QStringLiteral("--sort-memory-mib")
                                           << QStringLiteral("1")
                                           << QStringLiteral("--progress"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real CLI process should run registry export comparison");
    const QJsonObject registryJson = QJsonDocument::fromJson(output.trimmed()).object();
    failures += !require(registryJson.value(QStringLiteral("mode")).toString()
                              == QStringLiteral("registry")
                         && registryJson.value(QStringLiteral("status")).toString()
                              == QStringLiteral("equal")
                         && registryJson.value(QStringLiteral("leftEntries")).toString()
                              == QStringLiteral("2")
                         && errors.contains("entries="),
                         "real registry CLI process should preserve Unicode values and progress");

    const QString folderLeft = directory.filePath(QString::fromUtf8("左侧 文件夹"));
    const QString folderRight = directory.filePath(QString::fromUtf8("右侧 文件夹"));
    failures += !require(QDir().mkpath(folderLeft) && QDir().mkpath(folderRight)
                         && writeFile(QDir(folderLeft).filePath(QStringLiteral("same.bin")),
                                      QByteArray("same"))
                         && writeFile(QDir(folderRight).filePath(QStringLiteral("same.bin")),
                                      QByteArray("same")),
                         "process-level folder CLI fixtures should be written");
    const qint64 folderTimestampBase = QDateTime(QDate(2020, 1, 1),
                                                  QTime(0, 0), Qt::UTC)
        .toMSecsSinceEpoch();
    failures += !require(
        setModifiedTime(QDir(folderLeft).filePath(QStringLiteral("same.bin")),
                        folderTimestampBase)
            && setModifiedTime(QDir(folderRight).filePath(QStringLiteral("same.bin")),
                               folderTimestampBase + 6000),
        "process-level folder timestamps should be configured");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--folder-compare")
                                           << folderLeft << folderRight
                                           << QStringLiteral("--folder-block-mib") << QStringLiteral("1")
                                           << QStringLiteral("--progress"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real CLI process should run recursive folder comparison");
    const QJsonObject folderJson = QJsonDocument::fromJson(output.trimmed()).object();
    failures += !require(folderJson.value(QStringLiteral("mode")).toString()
                             == QStringLiteral("folder")
                         && folderJson.value(QStringLiteral("status")).toString()
                             == QStringLiteral("equal")
                         && folderJson.value(QStringLiteral("entriesRetained")).toInt() == 1
                         && errors.contains("files=1 total=1"),
                         "real folder CLI process should emit JSON and final progress");

    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--folder-compare")
                                           << folderLeft << folderRight
                                           << QStringLiteral("--compare-modified-time"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 1
                         && QJsonDocument::fromJson(output.trimmed()).object()
                                .value(QStringLiteral("status")).toString()
                             == QStringLiteral("different"),
                         "real folder CLI process should detect timestamp-only differences");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--folder-compare")
                                           << folderLeft << folderRight
                                           << QStringLiteral("--compare-modified-time")
                                           << QStringLiteral("--modified-time-tolerance-seconds")
                                           << QStringLiteral("10"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real folder CLI process should apply timestamp tolerance");

    const QString imageLeft = directory.filePath(QString::fromUtf8("左侧 图像.png"));
    const QString imageRight = directory.filePath(QString::fromUtf8("右侧 图像.png"));
    QImage imageA(2, 2, QImage::Format_ARGB32);
    imageA.fill(qRgba(10, 20, 30, 255));
    QImage imageB = imageA;
    imageB.setPixel(0, 1, qRgba(20, 20, 30, 255));
    const QString differenceImage = directory.filePath(QStringLiteral("difference.png"));
    failures += !require(imageA.save(imageLeft, "PNG") && imageB.save(imageRight, "PNG"),
                         "process-level image CLI fixtures should be saved");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--image-compare")
                                           << imageLeft << imageRight
                                           << QStringLiteral("--difference-image") << differenceImage
                                           << QStringLiteral("--progress"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 1,
                         "real CLI process should run pixel image comparison");
    const QJsonObject imageJson = QJsonDocument::fromJson(output.trimmed()).object();
    failures += !require(imageJson.value(QStringLiteral("mode")).toString()
                             == QStringLiteral("image")
                         && imageJson.value(QStringLiteral("status")).toString()
                             == QStringLiteral("different")
                         && imageJson.value(QStringLiteral("differingPixels")).toString()
                             == QStringLiteral("1")
                         && !QImage(differenceImage).isNull()
                         && errors.contains("rows=2 total=2"),
                         "real image CLI process should emit JSON, PNG and final progress");

    const QString archiveLeft = directory.filePath(QString::fromUtf8("左侧 压缩包.zip"));
    const QString archiveRight = directory.filePath(QString::fromUtf8("右侧 压缩包.zip"));
    const QByteArray archiveData = simpleZip(QString::fromUtf8("目录/数据.bin"), QByteArray("1234"));
    failures += !require(writeFile(archiveLeft, archiveData)
                         && writeFile(archiveRight, archiveData),
                         "process-level archive CLI fixtures should be written");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--archive-compare")
                                           << archiveLeft << archiveRight
                                           << QStringLiteral("--progress"),
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0,
                         "real CLI process should run ZIP directory comparison");
    const QJsonObject archiveJson = QJsonDocument::fromJson(output.trimmed()).object();
    failures += !require(archiveJson.value(QStringLiteral("mode")).toString()
                             == QStringLiteral("archive")
                         && archiveJson.value(QStringLiteral("status")).toString()
                             == QStringLiteral("equal")
                         && archiveJson.value(QStringLiteral("entriesRetained")).toInt() == 1
                         && errors.contains(QString::fromUtf8(
                                                "phase=合并比较 entries=2 total=2").toUtf8()),
                         "real archive CLI process should emit UTF-8 JSON and final progress");

    // Arch-6: real Compare.exe process --auto-compare end-to-end routing
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--auto-compare")
                                           << folderLeft << folderRight,
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0
                         && QJsonDocument::fromJson(output.trimmed()).object()
                                .value(QStringLiteral("mode")).toString()
                             == QStringLiteral("folder"),
                         "real CLI process --auto-compare should route directories via shared workflowrouter");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--auto-compare")
                                           << imageLeft << imageRight,
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 1
                         && QJsonDocument::fromJson(output.trimmed()).object()
                                .value(QStringLiteral("mode")).toString()
                             == QStringLiteral("image"),
                         "real CLI process --auto-compare should route PNG files via shared workflowrouter");

    // v7.8.0: real Compare.exe process --auto-compare for .rtf document + --align unsorted
    const QString rtfLeft = directory.filePath(QStringLiteral("doc_a.rtf"));
    const QString rtfRight = directory.filePath(QStringLiteral("doc_b.rtf"));
    failures += !require(writeFile(rtfLeft, QByteArray("{\\rtf1\\ansi line2\\par line1\\par}"))
                         && writeFile(rtfRight, QByteArray("{\\rtf1\\ansi line1\\par line2\\par}")),
                         "process-level RTF fixtures should be written");
    failures += !require(runProcess(
                             executable,
                             QStringList() << QStringLiteral("--auto-compare")
                                           << QStringLiteral("--align") << QStringLiteral("unsorted")
                                           << rtfLeft << rtfRight,
                             &exitCode,
                             &output,
                             &errors)
                         && exitCode == 0
                         && QJsonDocument::fromJson(output.trimmed()).object()
                                .value(QStringLiteral("mode")).toString()
                             == QStringLiteral("text"),
                         "real CLI process --auto-compare --align unsorted should route .rtf to text and match reordered lines");

    bool repeatedLaunchesPassed = true;
    for (int launch = 0; launch < 20; ++launch) {
        if (!runProcess(executable,
                        QStringList() << QStringLiteral("--cli-version"),
                        &exitCode,
                        &output,
                        &errors)
            || exitCode != 0
            || !output.contains(BINARY_FILE_COMPARER_VERSION)) {
            repeatedLaunchesPassed = false;
            break;
        }
    }
    failures += !require(repeatedLaunchesPassed,
                         "packaged CLI should survive 20 repeated launches and clean exits");

    const QStringList temporaryDirectories = QDir(directory.path()).entryList(
        QStringList() << QStringLiteral("Compare_*"),
        QDir::Dirs | QDir::NoDotAndDotDot);
    failures += !require(temporaryDirectories.isEmpty(),
                         "table and registry workflows should clean external-sort temporary directories");

    // Batch stdin worker mode: multiple requests in one process + invalid JSON + nested guard + EOF clean exit
    {
        QProcess batchProc;
        batchProc.start(executable, QStringList() << QStringLiteral("--cli-batch-stdin"));
        const bool started = batchProc.waitForStarted(10000);
        QByteArray batchPayload;
        batchPayload += "\n";
        batchPayload += "[\"--cli-version\"]\n";
        batchPayload += QJsonDocument(QJsonArray{
            QStringLiteral("--binary-compare"), rtfLeft, rtfRight
        }).toJson(QJsonDocument::Compact) + "\n";
        batchPayload += "{broken_json\n";
        batchPayload += "[\"--cli-batch-stdin\"]\n";
        batchPayload += "{\"id\":\"job-42\",\"args\":[\"--cli-version\"]}\n";
        batchPayload += "[123]\n";
        batchPayload += "[]\n";
        if (started) {
            batchProc.write(batchPayload);
            batchProc.closeWriteChannel();
        }
        const bool finished = started && batchProc.waitForFinished(30000);
        const QList<QByteArray> respLines = batchProc.readAllStandardOutput().split('\n');
        QList<QJsonObject> parsedResps;
        for (const QByteArray& ln : respLines) {
            const QByteArray trimmed = ln.trimmed();
            if (!trimmed.isEmpty()) {
                parsedResps.append(QJsonDocument::fromJson(trimmed).object());
            }
        }
        failures += !require(finished
                                 && batchProc.exitStatus() == QProcess::NormalExit
                                 && batchProc.exitCode() == 0
                                 && parsedResps.size() == 7
                                 && parsedResps[0].value(QStringLiteral("exitCode")).toInt() == 0
                                 && parsedResps[0].value(QStringLiteral("stdout")).toString()
                                        .contains(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION))
                                 && parsedResps[1].value(QStringLiteral("exitCode")).toInt() == 1
                                 && parsedResps[2].value(QStringLiteral("exitCode")).toInt() == 2
                                 && parsedResps[3].value(QStringLiteral("exitCode")).toInt() == 2
                                 && parsedResps[4].value(QStringLiteral("exitCode")).toInt() == 0
                                 && parsedResps[4].value(QStringLiteral("id")).toString() == QStringLiteral("job-42")
                                 && parsedResps[5].value(QStringLiteral("exitCode")).toInt() == 2
                                 && !parsedResps[5].value(QStringLiteral("stderr")).toString().isEmpty()
                                 && parsedResps[6].value(QStringLiteral("exitCode")).toInt() == 2,
                             "real CLI process --cli-batch-stdin should handle array/object+id worker stream, reject non-strings/empty/invalid JSON/nesting, skip blank lines, and exit 0 on EOF");
    }

    if (failures == 0) {
        std::cout << "All CLI process tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
