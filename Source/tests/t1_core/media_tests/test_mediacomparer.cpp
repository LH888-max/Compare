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

    // v6.6.0-2 Track 4A regressions: GBK ID3v1 + Chinese genre, same-tag diff-audio MP3,
    // MP4 tkhd rotation + mdat checksum + ©too, and MKV EBML metadata
    {
        // 1. GBK ID3v1 Chinese text + numeric genre 13 -> "流行 (Pop)"
        QByteArray id3v1(128, '\0');
        id3v1.replace(0, 3, "TAG");
        const QByteArray gbkTitle = QByteArray::fromHex("B2E2CAD4B8E8C7FA"); // "测试歌曲" in GBK
        id3v1.replace(3, gbkTitle.size(), gbkTitle);
        id3v1[127] = static_cast<char>(13); // Pop
        QByteArray mp3GbkA = mp3WithTags(QString::fromUtf8("夜曲"), QString::fromUtf8("艺术家")) + id3v1;
        QByteArray mp3GbkB = mp3GbkA;
        // Same tags, different audio payload byte right before TAG
        mp3GbkB[mp3GbkB.size() - 129] = 'Z';
        const QString gbkPathA = directory.filePath(QStringLiteral("gbk_a.mp3"));
        const QString gbkPathB = directory.filePath(QStringLiteral("gbk_b.mp3"));
        failures += !require(writeFile(gbkPathA, mp3GbkA) && writeFile(gbkPathB, mp3GbkB),
                             "GBK ID3v1 MP3 fixtures should be written");
        const auto gbkRes = mediacompare::compareMediaTags(gbkPathA, gbkPathB);
        failures += !require(gbkRes.ok && !gbkRes.equal
                                 && gbkRes.left.fields.value(QStringLiteral("ID3v1/Title"))
                                        == QString::fromUtf8("测试歌曲")
                                 && gbkRes.left.fields.value(QStringLiteral("ID3v1/Genre"))
                                        .contains(QString::fromUtf8("流行"))
                                 && gbkRes.left.fields.contains(QString::fromUtf8("MP3/音频流校验")),
                             "GBK ID3v1 should decode cleanly, translate genre 13, and detect same-tag audio payload differences");

        // 2. MP4 with tkhd 90-deg rotation matrix + ©too encoder tag + differing mdat bytes
        auto buildRichMp4 = [](qint32 a, qint32 b, qint32 c, qint32 d, char mdatFill) {
            QByteArray mvhd(100, '\0');
            // timescale = 1000 at offset 12, duration = 2500 at offset 16
            appendBigEndian32(&mvhd, 0); // dummy, replace below
            mvhd.resize(100);
            mvhd[14] = static_cast<char>(0x03); mvhd[15] = static_cast<char>(0xe8); // 1000
            mvhd[18] = static_cast<char>(0x09); mvhd[19] = static_cast<char>(0xc4); // 2500
            QByteArray tkhd(84, '\0');
            auto putBe32 = [](QByteArray& buf, int off, quint32 v) {
                buf[off] = static_cast<char>((v >> 24) & 0xffu);
                buf[off + 1] = static_cast<char>((v >> 16) & 0xffu);
                buf[off + 2] = static_cast<char>((v >> 8) & 0xffu);
                buf[off + 3] = static_cast<char>(v & 0xffu);
            };
            putBe32(tkhd, 40, static_cast<quint32>(a));
            putBe32(tkhd, 44, static_cast<quint32>(b));
            putBe32(tkhd, 52, static_cast<quint32>(c));
            putBe32(tkhd, 56, static_cast<quint32>(d));
            putBe32(tkhd, 76, 1920u << 16);
            putBe32(tkhd, 80, 1080u << 16);
            QByteArray hdlr(24, '\0');
            hdlr.replace(8, 4, "vide");
            const QByteArray mdia = mp4Atom("mdia", mp4Atom("hdlr", hdlr));
            const QByteArray trak = mp4Atom("trak", mp4Atom("tkhd", tkhd) + mdia);
            const QByteArray encTag = mp4Atom(QByteArray::fromHex("a9746f6f"),
                                              mp4Data(1, QByteArray("Lavf60.16.100")));
            QByteArray meta(4, '\0');
            meta += mp4Atom("ilst", encTag);
            const QByteArray moov = mp4Atom("moov", mp4Atom("mvhd", mvhd) + trak
                                            + mp4Atom("udta", mp4Atom("meta", meta)));
            QByteArray ftyp("isom", 4);
            appendBigEndian32(&ftyp, 512);
            ftyp += QByteArray("isommp42", 8);
            return mp4Atom("ftyp", ftyp) + mp4Atom("mdat", QByteArray(512, mdatFill)) + moov;
        };
        const QString mp4Rot0 = directory.filePath(QStringLiteral("rot0.mp4"));
        const QString mp4Rot90 = directory.filePath(QStringLiteral("rot90.mp4"));
        failures += !require(writeFile(mp4Rot0, buildRichMp4(0x00010000, 0, 0, 0x00010000, 'A'))
                                 && writeFile(mp4Rot90, buildRichMp4(0, 0x00010000, -0x00010000, 0, 'B')),
                             "MP4 rotation/mdat fixtures should be written");
        const auto mp4RichRes = mediacompare::compareMediaTags(mp4Rot0, mp4Rot90);
        failures += !require(mp4RichRes.ok && !mp4RichRes.equal
                                 && mp4RichRes.left.fields.value(QString::fromUtf8("MP4/视频/旋转角度"))
                                        == QString::fromUtf8("0°")
                                 && mp4RichRes.right.fields.value(QString::fromUtf8("MP4/视频/旋转角度"))
                                        == QString::fromUtf8("90°")
                                 && mp4RichRes.left.fields.value(QString::fromUtf8("MP4/编码工具"))
                                        == QStringLiteral("Lavf60.16.100")
                                 && mp4RichRes.left.fields.value(QString::fromUtf8("MP4/媒体流校验"))
                                        != mp4RichRes.right.fields.value(QString::fromUtf8("MP4/媒体流校验")),
                             "MP4 should parse tkhd rotation, ©too encoder tag, and differing mdat checksum");

        // 3. Minimal MKV EBML container with Info/Title + Video Track
        auto ebmlEl = [](const QByteArray& id, const QByteArray& body) {
            QByteArray out = id;
            const quint64 len = static_cast<quint64>(body.size());
            if (len < 127) {
                out.append(static_cast<char>(0x80u | len));
            } else {
                out.append(static_cast<char>(0x40u | ((len >> 8) & 0x3fu)));
                out.append(static_cast<char>(len & 0xffu));
            }
            out += body;
            return out;
        };
        auto buildMkv = [&ebmlEl](const QByteArray& titleUtf8, quint16 width) {
            const QByteArray ebmlHdr = ebmlEl(QByteArray::fromHex("1A45DFA3"),
                                              ebmlEl(QByteArray::fromHex("4282"), "matroska"));
            const QByteArray info = ebmlEl(QByteArray::fromHex("1549A966"),
                                           ebmlEl(QByteArray::fromHex("7BA9"), titleUtf8));
            QByteArray wBytes;
            wBytes.append(static_cast<char>((width >> 8) & 0xffu));
            wBytes.append(static_cast<char>(width & 0xffu));
            const QByteArray video = ebmlEl(QByteArray::fromHex("E0"),
                                            ebmlEl(QByteArray::fromHex("B0"), wBytes)
                                            + ebmlEl(QByteArray::fromHex("BA"), QByteArray::fromHex("0438")));
            const QByteArray trackEntry = ebmlEl(QByteArray::fromHex("AE"),
                                                 ebmlEl(QByteArray::fromHex("83"), QByteArray(1, '\1'))
                                                 + ebmlEl(QByteArray::fromHex("86"), "V_MPEG4/ISO/AVC")
                                                 + video);
            const QByteArray tracks = ebmlEl(QByteArray::fromHex("1654AE6B"), trackEntry);
            return ebmlHdr + ebmlEl(QByteArray::fromHex("18538067"), info + tracks);
        };
        const QString mkvA = directory.filePath(QStringLiteral("a.mkv"));
        const QString mkvB = directory.filePath(QStringLiteral("b.mkv"));
        failures += !require(writeFile(mkvA, buildMkv("Demo A", 1920))
                                 && writeFile(mkvB, buildMkv("Demo B", 1280)),
                             "MKV EBML fixtures should be written");
        const auto mkvRes = mediacompare::compareMediaTags(mkvA, mkvB);
        failures += !require(mkvRes.ok && !mkvRes.equal
                                 && mkvRes.left.format == QStringLiteral("MKV")
                                 && mkvRes.left.fields.value(QString::fromUtf8("MKV/标题")) == QStringLiteral("Demo A")
                                 && mkvRes.left.fields.value(QString::fromUtf8("MKV/视频/分辨率")) == QStringLiteral("1920×1080")
                                 && mkvRes.right.fields.value(QString::fromUtf8("MKV/视频/分辨率")) == QStringLiteral("1280×1080"),
                             "MKV EBML parser should decode title, codec, and resolution differences");

        // 4. v7.7.1 P1 adversarial regression: GBK-encoded WAV LIST/INFO must decode Chinese cleanly without mojibake
        QByteArray gbkWavFmt;
        appendLittleEndian16(&gbkWavFmt, 1);
        appendLittleEndian16(&gbkWavFmt, 2);
        appendLittleEndian32(&gbkWavFmt, 44100);
        appendLittleEndian32(&gbkWavFmt, 176400);
        appendLittleEndian16(&gbkWavFmt, 4);
        appendLittleEndian16(&gbkWavFmt, 16);
        QByteArray gbkInfo("INFO", 4);
        gbkInfo += waveChunk("INAM", QByteArray::fromHex("B2E2CAD4B8E8C7FA") + '\0'); // "测试歌曲" in GBK
        QByteArray gbkChunks = waveChunk("fmt ", gbkWavFmt) + waveChunk("data", QByteArray(1024, '\0')) + waveChunk("LIST", gbkInfo);
        QByteArray gbkWav("RIFF", 4);
        appendLittleEndian32(&gbkWav, 4 + gbkChunks.size());
        gbkWav += QByteArray("WAVE", 4) + gbkChunks;
        const QString gbkWavPath = directory.filePath(QStringLiteral("gbk_info.wav"));
        failures += !require(writeFile(gbkWavPath, gbkWav), "GBK WAV fixture should be written");
        const auto gbkWavRes = mediacompare::compareMediaTags(gbkWavPath, gbkWavPath);
        failures += !require(gbkWavRes.ok && gbkWavRes.equal
                                 && gbkWavRes.left.fields.value(QStringLiteral("WAV/INFO/INAM"))
                                        == QString::fromUtf8("测试歌曲"),
                             "TagLib WAV LIST/INFO custom StringHandler must decode GBK Chinese cleanly");

        // 5. v9.0.0 Bug 9 regression: VBR MP3 Xing & VBRI header parsing + \\?\ long-path TagLib access
        const auto buildVbrMp3 = [](const char* vbrTag, quint32 frameCount, quint32 byteCount) -> QByteArray {
            // MPEG-1 Layer III, 32 kbps (brIdx=1), 44100 Hz (srIdx=0), Stereo (chMode=0) -> frameLen = 104 bytes
            QByteArray frame1(104, '\0');
            frame1[0] = static_cast<char>(0xFF);
            frame1[1] = static_cast<char>(0xFB); // MPEG-1, Layer III, no CRC
            frame1[2] = static_cast<char>(0x10); // 32 kbps, 44100 Hz, no pad
            frame1[3] = static_cast<char>(0x00); // Stereo
            auto writeBe32 = [&](int off, quint32 v) {
                frame1[off] = static_cast<char>((v >> 24) & 0xFF);
                frame1[off + 1] = static_cast<char>((v >> 16) & 0xFF);
                frame1[off + 2] = static_cast<char>((v >> 8) & 0xFF);
                frame1[off + 3] = static_cast<char>(v & 0xFF);
            };
            if (std::strcmp(vbrTag, "Xing") == 0) {
                frame1.replace(36, 4, "Xing");
                writeBe32(40, 0x00000003u); // FRAMES | BYTES
                writeBe32(44, frameCount);
                writeBe32(48, byteCount);
            } else {
                frame1.replace(36, 4, "VBRI");
                writeBe32(36 + 10, byteCount);
                writeBe32(36 + 14, frameCount);
            }
            // Append a second valid sync header so frameLen validation passes
            QByteArray frame2(104, '\0');
            frame2[0] = static_cast<char>(0xFF);
            frame2[1] = static_cast<char>(0xFB);
            frame2[2] = static_cast<char>(0x10);
            frame2[3] = static_cast<char>(0x00);
            return frame1 + frame2;
        };
        const QString xingPath = directory.filePath(QStringLiteral("vbr_xing.mp3"));
        const QString vbriPath = directory.filePath(QStringLiteral("vbr_vbri.mp3"));
        // 1000 frames * 1152 / 44100 = 26.122s -> 00:26; 653060 bytes * 8 / 26122ms = 200 kbps (VBR)
        failures += !require(writeFile(xingPath, buildVbrMp3("Xing", 1000u, 653060u))
                                 && writeFile(vbriPath, buildVbrMp3("VBRI", 1000u, 653060u)),
                             "VBR Xing/VBRI MP3 fixtures should be written");
        const auto vbrRes = mediacompare::compareMediaTags(xingPath, vbriPath);
        failures += !require(vbrRes.ok
                                 && vbrRes.left.fields.value(QString::fromUtf8("MP3/码率")) == QStringLiteral("200 kbps (VBR)")
                                 && vbrRes.left.fields.value(QString::fromUtf8("MP3/时长")) == QStringLiteral("00:26.122")
                                 && vbrRes.right.fields.value(QString::fromUtf8("MP3/码率")) == QStringLiteral("200 kbps (VBR)")
                                 && vbrRes.right.fields.value(QString::fromUtf8("MP3/时长")) == QStringLiteral("00:26.122"),
                             "VBR MP3 Xing and VBRI headers must compute accurate average VBR bitrate and duration");
    }

    if (failures == 0) {
        std::cout << "All media comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
