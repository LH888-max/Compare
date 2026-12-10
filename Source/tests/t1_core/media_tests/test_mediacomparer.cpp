#include "mediacomparer.h"
#include "mediacover.h"
#include "mediareport.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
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

void appendBigEndian32(QByteArray* data, quint32 value)
{
    data->append(static_cast<char>((value >> 24) & 0xffu));
    data->append(static_cast<char>((value >> 16) & 0xffu));
    data->append(static_cast<char>((value >> 8) & 0xffu));
    data->append(static_cast<char>(value & 0xffu));
}

void appendBigEndian64(QByteArray* data, quint64 value)
{
    appendBigEndian32(data, static_cast<quint32>(value >> 32));
    appendBigEndian32(data, static_cast<quint32>(value));
}

void appendLittleEndian32(QByteArray* data, quint32 value)
{
    data->append(static_cast<char>(value & 0xffu));
    data->append(static_cast<char>((value >> 8) & 0xffu));
    data->append(static_cast<char>((value >> 16) & 0xffu));
    data->append(static_cast<char>((value >> 24) & 0xffu));
}

void appendLittleEndian16(QByteArray* data, quint16 value)
{
    data->append(static_cast<char>(value & 0xffu));
    data->append(static_cast<char>((value >> 8) & 0xffu));
}

void appendLittleEndian64(QByteArray* data, quint64 value)
{
    appendLittleEndian32(data, static_cast<quint32>(value));
    appendLittleEndian32(data, static_cast<quint32>(value >> 32));
}

QByteArray waveChunk(const QByteArray& id, const QByteArray& payload)
{
    QByteArray chunk = id;
    appendLittleEndian32(&chunk, payload.size());
    chunk += payload;
    if ((payload.size() & 1) != 0) {
        chunk.append('\0');
    }
    return chunk;
}

QByteArray waveWithInfo(const QString& title)
{
    QByteArray format;
    appendLittleEndian16(&format, 1);
    appendLittleEndian16(&format, 2);
    appendLittleEndian32(&format, 48000);
    appendLittleEndian32(&format, 192000);
    appendLittleEndian16(&format, 4);
    appendLittleEndian16(&format, 16);
    QByteArray info("INFO", 4);
    info += waveChunk("INAM", title.toUtf8() + '\0');
    QByteArray chunks = waveChunk("fmt ", format);
    chunks += waveChunk("data", QByteArray(4096, '\x5a'));
    chunks += waveChunk("LIST", info);
    QByteArray wave("RIFF", 4);
    appendLittleEndian32(&wave, 4 + chunks.size());
    wave += QByteArray("WAVE", 4);
    wave += chunks;
    return wave;
}

QByteArray rf64Info(const QString& title)
{
    QByteArray format;
    appendLittleEndian16(&format, 1);
    appendLittleEndian16(&format, 2);
    appendLittleEndian32(&format, 48000);
    appendLittleEndian32(&format, 192000);
    appendLittleEndian16(&format, 4);
    appendLittleEndian16(&format, 16);
    QByteArray info("INFO", 4);
    info += waveChunk("INAM", title.toUtf8() + '\0');
    const QByteArray audio(4096, '\x5a');
    QByteArray ds64;
    appendLittleEndian64(&ds64, 12 + 8 + 28 + 8 + format.size() + 8 + audio.size()
                                  + 8 + info.size());
    appendLittleEndian64(&ds64, audio.size());
    appendLittleEndian64(&ds64, 1024);
    appendLittleEndian32(&ds64, 0);
    QByteArray chunks = waveChunk("ds64", ds64);
    chunks += waveChunk("fmt ", format);
    chunks += QByteArray("data", 4);
    appendLittleEndian32(&chunks, 0xffffffffu);
    chunks += audio;
    chunks += waveChunk("LIST", info);
    QByteArray wave("RF64", 4);
    appendLittleEndian32(&wave, 0xffffffffu);
    wave += QByteArray("WAVE", 4);
    wave += chunks;
    return wave;
}

QByteArray oggPage(const QList<QByteArray>& packets)
{
    QByteArray page("OggS", 4);
    page += QByteArray(22, '\0');
    page[5] = '\2';
    page.append(static_cast<char>(packets.size()));
    QByteArray payload;
    for (int i = 0; i < packets.size(); ++i) {
        page.append(static_cast<char>(packets.at(i).size()));
        payload += packets.at(i);
    }
    page += payload;
    return page;
}

QByteArray vorbisOgg(const QStringList& comments)
{
    QByteArray identification("\1vorbis", 7);
    identification += QByteArray(4, '\0');
    identification.append('\2');
    appendLittleEndian32(&identification, 48000);
    identification += QByteArray(14, '\0');
    QByteArray comment("\3vorbis", 7);
    const QByteArray vendor("BinaryFileComparer tests");
    appendLittleEndian32(&comment, vendor.size());
    comment += vendor;
    appendLittleEndian32(&comment, comments.size());
    for (int i = 0; i < comments.size(); ++i) {
        const QByteArray value = comments.at(i).toUtf8();
        appendLittleEndian32(&comment, value.size());
        comment += value;
    }
    return oggPage(QList<QByteArray>() << identification << comment);
}

QByteArray opusOgg(const QString& title)
{
    QByteArray head("OpusHead", 8);
    head.append('\1');
    head.append('\2');
    appendLittleEndian16(&head, 312);
    appendLittleEndian32(&head, 48000);
    head += QByteArray(3, '\0');
    QByteArray tags("OpusTags", 8);
    const QByteArray vendor("BinaryFileComparer tests");
    appendLittleEndian32(&tags, vendor.size());
    tags += vendor;
    appendLittleEndian32(&tags, 1);
    const QByteArray value = QByteArray("TITLE=") + title.toUtf8();
    appendLittleEndian32(&tags, value.size());
    tags += value;
    return oggPage(QList<QByteArray>() << head << tags);
}

QByteArray mp4Atom(const QByteArray& type, const QByteArray& payload)
{
    QByteArray atom;
    appendBigEndian32(&atom, 8 + payload.size());
    atom += type;
    atom += payload;
    return atom;
}

QByteArray extAtom(const QByteArray& type, const QByteArray& payload)
{
    QByteArray atom;
    appendBigEndian32(&atom, 1);
    atom += type;
    appendBigEndian64(&atom, 16 + payload.size());
    atom += payload;
    return atom;
}

QByteArray mp4Data(quint32 dataType, const QByteArray& value)
{
    QByteArray payload;
    appendBigEndian32(&payload, dataType);
    appendBigEndian32(&payload, 0);
    payload += value;
    return mp4Atom("data", payload);
}

QByteArray mp4WithTags(const QString& title,
                       const QString& artist,
                       const QByteArray& cover,
                       bool reverseOrder)
{
    const QByteArray titleTag = mp4Atom(QByteArray::fromHex("a96e616d"),
                                       mp4Data(1, title.toUtf8()));
    const QByteArray artistTag = mp4Atom(QByteArray::fromHex("a9415254"),
                                        mp4Data(1, artist.toUtf8()));
    const QByteArray coverTag = mp4Atom("covr", mp4Data(13, cover));
    QByteArray track(2, '\0');
    track.append('\0'); track.append('\3');
    track.append('\0'); track.append('\12');
    track += QByteArray(2, '\0');
    const QByteArray trackTag = mp4Atom("trkn", mp4Data(0, track));
    QByteArray tags;
    if (reverseOrder) tags = trackTag + coverTag + artistTag + titleTag;
    else tags = titleTag + artistTag + coverTag + trackTag;
    QByteArray meta(4, '\0');
    meta += mp4Atom("ilst", tags);
    const QByteArray moov = mp4Atom("moov", mp4Atom("udta", mp4Atom("meta", meta)));
    QByteArray ftyp("M4A ", 4);
    appendBigEndian32(&ftyp, 0);
    ftyp += QByteArray("M4A isom", 8);
    return mp4Atom("ftyp", ftyp)
        + extAtom("mdat", QByteArray(4096, '\x5a'))
        + moov;
}

QByteArray synchsafe(quint32 value)
{
    QByteArray result;
    result.append(static_cast<char>((value >> 21) & 0x7fu));
    result.append(static_cast<char>((value >> 14) & 0x7fu));
    result.append(static_cast<char>((value >> 7) & 0x7fu));
    result.append(static_cast<char>(value & 0x7fu));
    return result;
}

QByteArray id3Frame(const QByteArray& id, const QByteArray& payload)
{
    QByteArray frame = id;
    appendBigEndian32(&frame, payload.size());
    frame.append('\0');
    frame.append('\0');
    frame += payload;
    return frame;
}

QByteArray mp3WithTags(const QString& title,
                       const QString& artist,
                       const QByteArray& picture = QByteArray())
{
    QByteArray frames;
    frames += id3Frame("TIT2", QByteArray(1, '\3') + title.toUtf8());
    frames += id3Frame("TPE1", QByteArray(1, '\3') + artist.toUtf8());
    if (!picture.isEmpty()) {
        frames += id3Frame("APIC", picture);
    }
    QByteArray data("ID3\3\0\0", 6);
    data += synchsafe(frames.size());
    data += frames;
    data += QByteArray("audio-payload");
    return data;
}

QByteArray mp3EmptyTag(const QString& title, const QString& artist)
{
    QByteArray data = mp3WithTags(title, artist);
    data += QByteArray("TAG", 3) + QByteArray(125, '\0');
    return data;
}

QByteArray flacVorbis(const QStringList& comments)
{
    QByteArray streamInfo(34, '\0');
    streamInfo[0] = '\x10';
    streamInfo[2] = '\x10';
    QByteArray vorbis;
    const QByteArray vendor("BinaryFileComparer tests");
    appendLittleEndian32(&vorbis, vendor.size());
    vorbis += vendor;
    appendLittleEndian32(&vorbis, comments.size());
    for (int i = 0; i < comments.size(); ++i) {
        const QByteArray value = comments.at(i).toUtf8();
        appendLittleEndian32(&vorbis, value.size());
        vorbis += value;
    }
    QByteArray data("fLaC", 4);
    data.append('\0');
    data.append('\0');
    data.append('\0');
    data.append(static_cast<char>(streamInfo.size()));
    data += streamInfo;
    const char lastVorbisCommentBlock = -124;
    data.append(lastVorbisCommentBlock);
    data.append(static_cast<char>((vorbis.size() >> 16) & 0xff));
    data.append(static_cast<char>((vorbis.size() >> 8) & 0xff));
    data.append(static_cast<char>(vorbis.size() & 0xff));
    data += vorbis;
    data += QByteArray("audio");
    return data;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    int failures = 0;
    const QString left = directory.filePath(QString::fromUtf8("左侧 音频.mp3"));
    const QString right = directory.filePath(QString::fromUtf8("右侧 音频.mp3"));
    failures += !require(writeFile(left, mp3WithTags(QString::fromUtf8("夜曲"),
                                                     QString::fromUtf8("艺术家"), "picture"))
                         && writeFile(right, mp3WithTags(QString::fromUtf8("夜曲"),
                                                        QString::fromUtf8("艺术家"), "picture")),
                         "equal MP3 fixtures should be written");
    QVector<mediacompare::MediaProgress> progress;
    mediacompare::MediaCompareResult result = mediacompare::compareMediaTags(
        left, right, mediacompare::CancelCallback(),
        [&progress](const mediacompare::MediaProgress& value) { progress.append(value); });
    failures += !require(result.ok && result.equal && result.differences.isEmpty()
                         && result.left.format == QStringLiteral("MP3")
                         && result.left.fields.value(QStringLiteral("ID3v2/TIT2"))
                                == QString::fromUtf8("夜曲")
                         && result.left.fields.value(QStringLiteral("ID3v2/APIC"))
                                .startsWith(QStringLiteral("SHA-256")),
                         "MP3 ID3 text and binary frames should compare canonically");
    failures += !require(progress.size() == 2 && progress.last().filesProcessed == 2
                         && progress.last().metadataBytesRead > 0,
                         "media comparison should report bounded metadata progress");

    failures += !require(writeFile(right, mp3WithTags(QString::fromUtf8("晴天"),
                                                      QString::fromUtf8("艺术家"), "picture-2")),
                         "different MP3 fixture should be written");
    result = mediacompare::compareMediaTags(left, right);
    failures += !require(result.ok && !result.equal && result.differences.size() == 2,
                         "changed MP3 title and picture should produce two differences");
    const QString reportPath = directory.filePath(QStringLiteral("media-report.csv"));
    QString reportError;
    QFile reportFile(reportPath);
    failures += !require(mediacompare::saveMediaReportCsv(reportPath, result, &reportError)
                         && reportFile.open(QIODevice::ReadOnly)
                         && reportFile.read(3) == QByteArray("\xEF\xBB\xBF", 3),
                         "media report should be atomically written as UTF-8 BOM CSV");

    failures += !require(writeFile(left, mp3EmptyTag(QString::fromUtf8("夜曲"),
                                                           QString::fromUtf8("艺术家")))
                         && writeFile(right, mp3WithTags(QString::fromUtf8("夜曲"),
                                                         QString::fromUtf8("艺术家"))),
                         "empty-versus-missing MP3 fixtures should be written");
    result = mediacompare::compareMediaTags(left, right);
    bool foundEmptyTitle = false;
    for (int i = 0; i < result.differences.size(); ++i) {
        if (result.differences.at(i).field == QStringLiteral("ID3v1/Title")) {
            foundEmptyTitle = true;
            break;
        }
    }
    const QString emptyReportPath = directory.filePath(QStringLiteral("empty-media-report.csv"));
    QFile emptyReport(emptyReportPath);
    failures += !require(result.ok && !result.equal && foundEmptyTitle
                         && mediacompare::saveMediaReportCsv(emptyReportPath, result, &reportError)
                         && emptyReport.open(QIODevice::ReadOnly)
                         && QString::fromUtf8(emptyReport.readAll()).contains(
                                QString::fromUtf8("\"ID3v1/Title\",\"(空)\",\"(缺失)\",\"不同\"")),
                         "empty and missing media fields should remain distinct in results and reports");

    const QString flacLeft = directory.filePath(QStringLiteral("left.flac"));
    const QString flacRight = directory.filePath(QStringLiteral("right.flac"));
    failures += !require(writeFile(flacLeft, flacVorbis(
                                           QStringList() << QStringLiteral("TITLE=Song")
                                                         << QStringLiteral("ARTIST=A")
                                                         << QStringLiteral("ARTIST=B")))
                         && writeFile(flacRight, flacVorbis(
                                            QStringList() << QStringLiteral("ARTIST=B")
                                                          << QStringLiteral("TITLE=Song")
                                                          << QStringLiteral("ARTIST=A"))),
                         "FLAC fixtures should be written");
    result = mediacompare::compareMediaTags(flacLeft, flacRight);
    failures += !require(result.ok && result.equal
                         && result.left.fields.value(QStringLiteral("FLAC/ARTIST"))
                                == QStringLiteral("A | B")
                         && result.left.metadataBytesRead < QFileInfo(flacLeft).size(),
                         "FLAC comments should compare independent of entry order without reading audio");

    const QString waveLeft = directory.filePath(QStringLiteral("left.wav"));
    const QString waveRight = directory.filePath(QStringLiteral("right.wav"));
    failures += !require(writeFile(waveLeft, waveWithInfo(QString::fromUtf8("标题 A")))
                         && writeFile(waveRight, waveWithInfo(QString::fromUtf8("标题 A"))),
                         "WAV fixtures should be written");
    result = mediacompare::compareMediaTags(waveLeft, waveRight);
    failures += !require(result.ok && result.equal
                         && result.left.fields.value(QStringLiteral("WAV/INFO/INAM"))
                                == QString::fromUtf8("标题 A")
                         && result.left.fields.value(QStringLiteral("WAV/SampleRate"))
                                == QStringLiteral("48000")
                         && result.left.metadataBytesRead < QFileInfo(waveLeft).size(),
                         "WAV should seek over audio data and compare INFO/fmt metadata");
    failures += !require(writeFile(waveRight, waveWithInfo(QString::fromUtf8("标题 B"))),
                         "different WAV fixture should be written");
    result = mediacompare::compareMediaTags(waveLeft, waveRight);
    failures += !require(result.ok && !result.equal && result.differences.size() == 1,
                          "WAV INFO differences should be detected without comparing samples");

    const QString rf64Left = directory.filePath(QStringLiteral("left-rf64.wav"));
    const QString rf64Right = directory.filePath(QStringLiteral("right-rf64.wav"));
    failures += !require(writeFile(rf64Left, rf64Info(QStringLiteral("RF64 title")))
                         && writeFile(rf64Right, rf64Info(QStringLiteral("RF64 title"))),
                         "RF64 fixtures should be written");
    result = mediacompare::compareMediaTags(rf64Left, rf64Right);
    failures += !require(result.ok && result.equal
                         && result.left.format == QStringLiteral("RF64/WAVE")
                         && result.left.fields.value(QStringLiteral("RF64/DataSize"))
                                == QStringLiteral("4096")
                         && result.left.fields.value(QStringLiteral("RF64/SampleCount"))
                                == QStringLiteral("1024")
                         && result.left.fields.value(QStringLiteral("WAV/INFO/INAM"))
                                == QStringLiteral("RF64 title")
                         && result.left.metadataBytesRead < QFileInfo(rf64Left).size(),
                         "RF64 should use ds64 to seek over data and compare trailing INFO");

    const QString oggLeft = directory.filePath(QStringLiteral("left.ogg"));
    const QString oggRight = directory.filePath(QStringLiteral("right.ogg"));
    failures += !require(writeFile(oggLeft, vorbisOgg(
                                          QStringList() << QStringLiteral("TITLE=Song")
                                                        << QStringLiteral("ARTIST=A")
                                                        << QStringLiteral("ARTIST=B")))
                         && writeFile(oggRight, vorbisOgg(
                                           QStringList() << QStringLiteral("ARTIST=B")
                                                         << QStringLiteral("TITLE=Song")
                                                         << QStringLiteral("ARTIST=A"))),
                         "Ogg Vorbis fixtures should be written");
    result = mediacompare::compareMediaTags(oggLeft, oggRight);
    failures += !require(result.ok && result.equal
                         && result.left.format == QStringLiteral("Ogg Vorbis")
                         && result.left.fields.value(QStringLiteral("Vorbis/ARTIST"))
                                == QStringLiteral("A | B"),
                         "Ogg Vorbis comments should compare independent of order");

    const QString opusLeft = directory.filePath(QStringLiteral("left.opus"));
    const QString opusRight = directory.filePath(QStringLiteral("right.opus"));
    failures += !require(writeFile(opusLeft, opusOgg(QString::fromUtf8("作品")))
                         && writeFile(opusRight, opusOgg(QString::fromUtf8("作品"))),
                         "Ogg Opus fixtures should be written");
    result = mediacompare::compareMediaTags(opusLeft, opusRight);
    failures += !require(result.ok && result.equal
                         && result.left.format == QStringLiteral("Ogg Opus")
                         && result.left.fields.value(QStringLiteral("Opus/TITLE"))
                                == QString::fromUtf8("作品"),
                          "OpusHead and OpusTags should be parsed with Unicode values");

    const QString mp4Left = directory.filePath(QString::fromUtf8("左侧 标签.m4a"));
    const QString mp4Right = directory.filePath(QString::fromUtf8("右侧 标签.m4a"));
    failures += !require(writeFile(mp4Left, mp4WithTags(QString::fromUtf8("作品"),
                                                        QString::fromUtf8("艺术家"),
                                                        "cover", false))
                         && writeFile(mp4Right, mp4WithTags(QString::fromUtf8("作品"),
                                                           QString::fromUtf8("艺术家"),
                                                           "cover", true)),
                         "MP4/M4A fixtures should be written");
    result = mediacompare::compareMediaTags(mp4Left, mp4Right);
    failures += !require(result.ok && result.equal
                         && result.left.format == QStringLiteral("MP4/M4A")
                         && result.left.fields.value(QStringLiteral("MP4/Title"))
                                == QString::fromUtf8("作品")
                         && result.left.fields.value(QStringLiteral("MP4/Artist"))
                                == QString::fromUtf8("艺术家")
                         && result.left.fields.value(QStringLiteral("MP4/Track"))
                                == QStringLiteral("3/10")
                         && result.left.fields.value(QStringLiteral("MP4/Cover"))
                                .startsWith(QStringLiteral("SHA-256"))
                         && result.left.metadataBytesRead < QFileInfo(mp4Left).size(),
                         "MP4 should skip extended-size mdat and compare canonical ilst tags");
    failures += !require(writeFile(mp4Right, mp4WithTags(QString::fromUtf8("另一作品"),
                                                         QString::fromUtf8("艺术家"),
                                                         "different-cover", false)),
                         "different MP4/M4A fixture should be written");
    result = mediacompare::compareMediaTags(mp4Left, mp4Right);
    failures += !require(result.ok && !result.equal && result.differences.size() == 2,
                         "MP4 title and cover differences should be reported");

    const QString unsupported = directory.filePath(QStringLiteral("unsupported.wav"));
    failures += !require(writeFile(unsupported, QByteArray("RIFF-not-supported")),
                         "unsupported fixture should be written");
    result = mediacompare::compareMediaTags(unsupported, flacRight);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "unsupported media formats should return a clear error");
    result = mediacompare::compareMediaTags(left, right, []() { return true; });
    failures += !require(result.canceled && !result.ok,
                         "media metadata comparison should support cancellation");

    // Fix-4 regressions: truncated 4-byte ID3 header and deeply nested MP4 udta atoms must fail safely
    const QString shortId3 = directory.filePath(QStringLiteral("short.mp3"));
    failures += !require(writeFile(shortId3, QByteArray("ID3\3", 4)),
                         "truncated ID3 fixture should be written");
    result = mediacompare::compareMediaTags(shortId3, right);
    failures += !require(!result.ok && result.error.contains(QString::fromUtf8("截断")),
                         "3-9 byte ID3 header must be rejected safely without OOB read");

    QByteArray deepUdta;
    const int depth = 64;
    for (int i = 0; i < depth; ++i) {
        const quint32 sz = static_cast<quint32>((depth - i) * 8);
        appendBigEndian32(&deepUdta, sz);
        deepUdta.append("udta", 4);
    }
    QByteArray deepMp4;
    appendBigEndian32(&deepMp4, 16);
    deepMp4.append("ftypisom\0\0\0\0", 12);
    appendBigEndian32(&deepMp4, static_cast<quint32>(8 + deepUdta.size()));
    deepMp4.append("moov", 4);
    deepMp4.append(deepUdta);
    const QString deepMp4Path = directory.filePath(QStringLiteral("deep.mp4"));
    failures += !require(writeFile(deepMp4Path, deepMp4),
                         "deeply nested MP4 fixture should be written");
    result = mediacompare::compareMediaTags(deepMp4Path, mp4Right);
    failures += !require(!result.ok && result.error.contains(QString::fromUtf8("嵌套层级")),
                         "deeply nested MP4 udta atoms must hit depth limit instead of overflowing stack");

    // v6.2.0-4b: Bounded embedded cover art extraction across ID3v2 APIC, FLAC PICTURE, and MP4 covr
    {
        QImage coverImg(16, 12, QImage::Format_ARGB32);
        coverImg.fill(qRgba(210, 40, 60, 255));
        QByteArray pngBytes;
        QBuffer pngBuf(&pngBytes);
        failures += !require(pngBuf.open(QIODevice::WriteOnly) && coverImg.save(&pngBuf, "PNG"),
                             "synthetic PNG cover fixture should encode");

        // 1. MP3 with ID3v2.3 APIC (encoding=0, mime="image/png\0", type=3, desc="\0", pngBytes)
        QByteArray apicPayload;
        apicPayload.append('\0');
        apicPayload.append("image/png");
        apicPayload.append('\0');
        apicPayload.append('\3');
        apicPayload.append('\0');
        apicPayload += pngBytes;
        const QString mp3CoverPath = directory.filePath(QStringLiteral("cover_id3.mp3"));
        failures += !require(writeFile(mp3CoverPath, mp3WithTags(QStringLiteral("CoverTrack"),
                                                                 QStringLiteral("Artist"), apicPayload)),
                             "MP3 cover fixture should be written");
        const auto id3Cover = mediacompare::extractCoverArt(mp3CoverPath);
        failures += !require(id3Cover.present
                                 && id3Cover.containerFormat == QStringLiteral("ID3v2 APIC")
                                 && id3Cover.imageFormat == QStringLiteral("PNG")
                                 && id3Cover.width == 16 && id3Cover.height == 12
                                 && id3Cover.imageBytes == pngBytes
                                 && id3Cover.sha256Hex.size() == 64,
                             "extractCoverArt should decode ID3v2 APIC PNG cover with exact dimensions and SHA-256");

        // 2. FLAC with METADATA_BLOCK_PICTURE (block type 6)
        QByteArray picBlock;
        appendBigEndian32(&picBlock, 3u); // front cover
        const QByteArray mime("image/png");
        appendBigEndian32(&picBlock, static_cast<quint32>(mime.size()));
        picBlock += mime;
        appendBigEndian32(&picBlock, 0u); // description
        appendBigEndian32(&picBlock, 16u);
        appendBigEndian32(&picBlock, 12u);
        appendBigEndian32(&picBlock, 32u);
        appendBigEndian32(&picBlock, 0u);
        appendBigEndian32(&picBlock, static_cast<quint32>(pngBytes.size()));
        picBlock += pngBytes;
        QByteArray flacData("fLaC", 4);
        flacData.append(static_cast<char>(0x80 | 6)); // last block + PICTURE
        flacData.append(static_cast<char>((picBlock.size() >> 16) & 0xff));
        flacData.append(static_cast<char>((picBlock.size() >> 8) & 0xff));
        flacData.append(static_cast<char>(picBlock.size() & 0xff));
        flacData += picBlock;
        const QString flacCoverPath = directory.filePath(QStringLiteral("cover_flac.flac"));
        failures += !require(writeFile(flacCoverPath, flacData), "FLAC cover fixture should be written");
        const auto flacCover = mediacompare::extractCoverArt(flacCoverPath);
        failures += !require(flacCover.present
                                 && flacCover.containerFormat == QStringLiteral("FLAC PICTURE")
                                 && flacCover.width == 16 && flacCover.height == 12
                                 && flacCover.sha256Hex == id3Cover.sha256Hex,
                             "extractCoverArt should decode FLAC PICTURE block with matching SHA-256");

        // 3. MP4 with covr data atom (type 14 = PNG)
        QByteArray covrPayload;
        appendBigEndian32(&covrPayload, 14u);
        appendBigEndian32(&covrPayload, 0u);
        covrPayload += pngBytes;
        QByteArray dataBox;
        appendBigEndian32(&dataBox, static_cast<quint32>(8 + covrPayload.size()));
        dataBox.append("data", 4);
        dataBox += covrPayload;
        QByteArray covrBox;
        appendBigEndian32(&covrBox, static_cast<quint32>(8 + dataBox.size()));
        covrBox.append("covr", 4);
        covrBox += dataBox;
        QByteArray ilstBox;
        appendBigEndian32(&ilstBox, static_cast<quint32>(8 + covrBox.size()));
        ilstBox.append("ilst", 4);
        ilstBox += covrBox;
        QByteArray metaBox;
        appendBigEndian32(&metaBox, static_cast<quint32>(12 + ilstBox.size()));
        metaBox.append("meta", 4);
        metaBox += QByteArray(4, '\0');
        metaBox += ilstBox;
        QByteArray udtaBox;
        appendBigEndian32(&udtaBox, static_cast<quint32>(8 + metaBox.size()));
        udtaBox.append("udta", 4);
        udtaBox += metaBox;
        QByteArray moovBox;
        appendBigEndian32(&moovBox, static_cast<quint32>(8 + udtaBox.size()));
        moovBox.append("moov", 4);
        moovBox += udtaBox;
        QByteArray mp4Data;
        appendBigEndian32(&mp4Data, 16u);
        mp4Data.append("ftypisom\0\0\0\0", 12);
        mp4Data += moovBox;
        const QString mp4CoverPath = directory.filePath(QStringLiteral("cover_mp4.m4a"));
        failures += !require(writeFile(mp4CoverPath, mp4Data), "MP4 cover fixture should be written");
        const auto mp4Cover = mediacompare::extractCoverArt(mp4CoverPath);
        failures += !require(mp4Cover.present
                                 && mp4Cover.containerFormat == QStringLiteral("MP4 covr")
                                 && mp4Cover.width == 16 && mp4Cover.height == 12
                                 && mp4Cover.sha256Hex == id3Cover.sha256Hex,
                             "extractCoverArt should decode MP4 covr PNG atom with matching SHA-256");

        // 4. Truncated/coverless files return present == false safely
        const auto noCover = mediacompare::extractCoverArt(shortId3);
        failures += !require(!noCover.present, "truncated ID3 file should report no cover cleanly");
    }

    if (failures == 0) {
        std::cout << "All media comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
