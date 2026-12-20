#include "mediacomparer.h"
#include "mediacomparer_internal.h"
#include "textcodec.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QTextCodec>
#include <QVector>

#include <algorithm>

using mediacompare::detail::addMetadataBytes;
using mediacompare::detail::appendValue;
using mediacompare::detail::computeSampledStreamChecksum;
using mediacompare::detail::decodeLegacyText;
using mediacompare::detail::decodeUtf16;
using mediacompare::detail::finalizeValues;
using mediacompare::detail::formatDurationMs;
using mediacompare::detail::hashDescription;
using mediacompare::detail::id3v1GenreName;
using mediacompare::detail::kMaximumMetadataBytes;
using mediacompare::detail::parseMkv;
using mediacompare::detail::parseMp4;
using mediacompare::detail::parseOgg;
using mediacompare::detail::parseVorbisComment;
using mediacompare::detail::parseWave;
using mediacompare::detail::readBigEndian24;
using mediacompare::detail::readBigEndian32;
using mediacompare::detail::readLittleEndian32;
using mediacompare::detail::text;

namespace {

bool readSynchsafe32(const char* data, quint32* value)
{
    for (int i = 0; i < 4; ++i) {
        if ((static_cast<unsigned char>(data[i]) & 0x80u) != 0) {
            return false;
        }
    }
    *value = (static_cast<quint32>(static_cast<unsigned char>(data[0])) << 21)
        | (static_cast<quint32>(static_cast<unsigned char>(data[1])) << 14)
        | (static_cast<quint32>(static_cast<unsigned char>(data[2])) << 7)
        | static_cast<quint32>(static_cast<unsigned char>(data[3]));
    return true;
}

QString trimmedLegacyText(const QByteArray& value)
{
    int end = value.size();
    while (end > 0 && (value.at(end - 1) == '\0' || value.at(end - 1) == ' ')) {
        --end;
    }
    return decodeLegacyText(value.left(end)).trimmed();
}

void parseMp3AudioStream(QFile* file,
                         qint64 audioStart,
                         qint64 audioEnd,
                         mediacompare::MediaMetadata* metadata)
{
    if (audioEnd <= audioStart) return;
    const qint64 audioLen = audioEnd - audioStart;
    metadata->fields.insert(text("MP3/音频流大小"), QString::number(audioLen));
    const QString sum = computeSampledStreamChecksum(file, audioStart, audioLen, metadata);
    if (!sum.isEmpty()) {
        metadata->fields.insert(text("MP3/音频流校验"), sum);
    }

    // Scan up to 64 KiB from audioStart for valid MPEG audio frame header
    if (!file->seek(audioStart)) return;
    const QByteArray probe = file->read(qMin<qint64>(65536, audioLen));
    static const int kBitratesV1L3[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
    static const int kBitratesV2L3[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
    static const int kSampleRates[4][4] = {
        {11025, 12000, 8000, 0},   // MPEG 2.5 (verBits=0)
        {0, 0, 0, 0},              // reserved
        {22050, 24000, 16000, 0},  // MPEG 2   (verBits=2)
        {44100, 48000, 32000, 0}   // MPEG 1   (verBits=3)
    };
    for (int i = 0; i + 4 <= probe.size(); ++i) {
        const uchar b0 = static_cast<uchar>(probe.at(i));
        const uchar b1 = static_cast<uchar>(probe.at(i + 1));
        if (b0 != 0xFF || (b1 & 0xE0) != 0xE0) continue;
        const int verBits = (b1 >> 3) & 0x03;
        const int layerBits = (b1 >> 1) & 0x03;
        if (verBits == 1 || layerBits == 0) continue;
        const uchar b2 = static_cast<uchar>(probe.at(i + 2));
        const uchar b3 = static_cast<uchar>(probe.at(i + 3));
        const int brIdx = (b2 >> 4) & 0x0F;
        const int srIdx = (b2 >> 2) & 0x03;
        const int pad = (b2 >> 1) & 0x01;
        const int chMode = (b3 >> 6) & 0x03;
        const int sr = kSampleRates[verBits][srIdx];
        if (brIdx == 0 || brIdx == 15 || sr == 0) continue;
        const int bitrateKbps = (verBits == 3) ? kBitratesV1L3[brIdx] : kBitratesV2L3[brIdx];
        if (bitrateKbps <= 0) continue;
        const int coeff = (verBits == 3) ? 144000 : 72000;
        const int frameLen = (coeff * bitrateKbps) / sr + pad;
        if (frameLen < 16) continue;
        // Verify second sync if buffer covers it
        if (i + frameLen + 2 <= probe.size()) {
            const uchar n0 = static_cast<uchar>(probe.at(i + frameLen));
            const uchar n1 = static_cast<uchar>(probe.at(i + frameLen + 1));
            if (n0 != 0xFF || (n1 & 0xE0) != 0xE0) continue;
        }
        const QString verStr = verBits == 3 ? QStringLiteral("MPEG-1")
            : (verBits == 2 ? QStringLiteral("MPEG-2") : QStringLiteral("MPEG-2.5"));
        const QString layerStr = layerBits == 1 ? QStringLiteral("Layer III")
            : (layerBits == 2 ? QStringLiteral("Layer II") : QStringLiteral("Layer I"));
        const QString chStr = chMode == 3 ? text("单声道 (1)") : text("立体声 (2)");
        metadata->fields.insert(text("MP3/编码"), verStr + QLatin1Char(' ') + layerStr);
        metadata->fields.insert(text("MP3/采样率"), QStringLiteral("%1 Hz").arg(sr));
        metadata->fields.insert(text("MP3/声道"), chStr);
        metadata->fields.insert(text("MP3/码率"), QStringLiteral("%1 kbps").arg(bitrateKbps));
        const quint64 durMs = static_cast<quint64>(
            (static_cast<double>(audioLen) * 8.0) / static_cast<double>(bitrateKbps));
        if (durMs > 0) {
            metadata->fields.insert(text("MP3/时长"), formatDurationMs(durMs));
        }
        break;
    }
}

QString decodeText(const QByteArray& payload)
{
    if (payload.isEmpty()) {
        return QString();
    }
    const unsigned char encoding = static_cast<unsigned char>(payload.at(0));
    QByteArray bytes = payload.mid(1);
    QString value;
    if (encoding == 0) {
        value = QString::fromLatin1(bytes);
    } else if (encoding == 3) {
        value = QString::fromUtf8(bytes);
    } else if (encoding == 1) {
        bool bigEndian = false;
        if (bytes.size() >= 2) {
            const unsigned char first = static_cast<unsigned char>(bytes.at(0));
            const unsigned char second = static_cast<unsigned char>(bytes.at(1));
            if (first == 0xfe && second == 0xff) {
                bigEndian = true;
                bytes.remove(0, 2);
            } else if (first == 0xff && second == 0xfe) {
                bytes.remove(0, 2);
            }
        }
        value = decodeUtf16(bytes, bigEndian);
    } else if (encoding == 2) {
        value = decodeUtf16(bytes, true);
    } else {
        return QString();
    }
    value.replace(QChar('\0'), text(" / "));
    return value.trimmed();
}

bool parseId3v2(const QByteArray& header,
                QFile* file,
                mediacompare::MediaMetadata* metadata,
                QString* error)
{
    if (header.size() < 10) {
        *error = text("ID3v2 标签头被截断。");
        return false;
    }
    const int majorVersion = static_cast<unsigned char>(header.at(3));
    if (majorVersion < 2 || majorVersion > 4) {
        *error = text("不支持的 ID3v2 版本：%1。").arg(majorVersion);
        return false;
    }
    quint32 tagSize = 0;
    if (!readSynchsafe32(header.constData() + 6, &tagSize)) {
        *error = text("ID3v2 标签大小无效。");
        return false;
    }
    if (tagSize > static_cast<quint32>(kMaximumMetadataBytes - 10)) {
        *error = text("ID3v2 元数据超过 64 MiB 安全上限。");
        return false;
    }
    const QByteArray tag = file->read(tagSize);
    if (tag.size() != static_cast<int>(tagSize)) {
        *error = text("ID3v2 标签被截断。");
        return false;
    }
    metadata->metadataBytesRead += tag.size();
    metadata->fields.insert(QStringLiteral("ID3v2/Version"),
                            text("2.%1.%2").arg(majorVersion)
                                .arg(static_cast<unsigned char>(header.at(4))));

    QMap<QString, QStringList> values;
    int position = 0;
    const unsigned char flags = static_cast<unsigned char>(header.at(5));
    if ((flags & 0x40u) != 0 && majorVersion >= 3 && tag.size() >= 4) {
        quint32 extSize = 0;
        if (majorVersion == 4) {
            if (!readSynchsafe32(tag.constData(), &extSize) || extSize < 6 || extSize > static_cast<quint32>(tag.size())) {
                *error = text("ID3v2.4 扩展头大小无效。");
                return false;
            }
            position = static_cast<int>(extSize);
        } else {
            extSize = readBigEndian32(tag.constData());
            if (extSize > static_cast<quint32>(tag.size() - 4)) {
                *error = text("ID3v2.3 扩展头大小无效。");
                return false;
            }
            position = 4 + static_cast<int>(extSize);
        }
    }
    while (position < tag.size()) {
        const int headerSize = majorVersion == 2 ? 6 : 10;
        if (position + headerSize > tag.size()) {
            break;
        }
        const int idSize = majorVersion == 2 ? 3 : 4;
        const QByteArray idBytes = tag.mid(position, idSize);
        bool padding = true;
        for (int i = 0; i < idBytes.size(); ++i) {
            if (idBytes.at(i) != '\0') {
                padding = false;
                break;
            }
        }
        if (padding) {
            break;
        }
        const QString id = QString::fromLatin1(idBytes);
        quint32 frameSize = 0;
        if (majorVersion == 2) {
            frameSize = readBigEndian24(tag.constData() + position + 3);
        } else if (majorVersion == 4) {
            if (!readSynchsafe32(tag.constData() + position + 4, &frameSize)) {
                *error = text("ID3v2.4 帧大小无效：") + id;
                return false;
            }
        } else {
            frameSize = readBigEndian32(tag.constData() + position + 4);
        }
        position += headerSize;
        if (frameSize > static_cast<quint32>(tag.size() - position)) {
            *error = text("ID3v2 帧被截断：") + id;
            return false;
        }
        const QByteArray payload = tag.mid(position, frameSize);
        QString value;
        if (id == QStringLiteral("COMM") || id == QStringLiteral("COM")) {
            if (payload.size() > 4) {
                QByteArray commText;
                commText.reserve(payload.size() - 3);
                commText.append(payload.at(0));
                commText.append(payload.mid(4));
                value = decodeText(commText);
            }
        } else if (id.startsWith(QLatin1Char('T'))) {
            value = decodeText(payload);
        }
        if (value.isEmpty()) {
            value = hashDescription(payload);
        }
        appendValue(&values, QStringLiteral("ID3v2/") + id, value);
        position += static_cast<int>(frameSize);
    }
    finalizeValues(values, &metadata->fields);
    return true;
}

void parseId3v1(const QByteArray& tag, mediacompare::MediaMetadata* metadata)
{
    if (tag.size() != 128 || tag.left(3) != QByteArray("TAG", 3)) {
        return;
    }
    metadata->fields.insert(QStringLiteral("ID3v1/Title"), trimmedLegacyText(tag.mid(3, 30)));
    metadata->fields.insert(QStringLiteral("ID3v1/Artist"), trimmedLegacyText(tag.mid(33, 30)));
    metadata->fields.insert(QStringLiteral("ID3v1/Album"), trimmedLegacyText(tag.mid(63, 30)));
    metadata->fields.insert(QStringLiteral("ID3v1/Year"), trimmedLegacyText(tag.mid(93, 4)));
    if (tag.at(125) == '\0' && tag.at(126) != '\0') {
        metadata->fields.insert(QStringLiteral("ID3v1/Comment"), trimmedLegacyText(tag.mid(97, 28)));
        metadata->fields.insert(QStringLiteral("ID3v1/Track"),
                                QString::number(static_cast<unsigned char>(tag.at(126))));
    } else {
        metadata->fields.insert(QStringLiteral("ID3v1/Comment"), trimmedLegacyText(tag.mid(97, 30)));
    }
    metadata->fields.insert(QStringLiteral("ID3v1/Genre"),
                            id3v1GenreName(static_cast<unsigned char>(tag.at(127))));
    metadata->metadataBytesRead += 128;
}

bool parseMp3(QFile* file,
              const QByteArray& header,
              mediacompare::MediaMetadata* metadata,
              QString* error)
{
    metadata->format = QStringLiteral("MP3");
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    qint64 audioStart = 0;
    if (header.left(3) == QByteArray("ID3", 3)) {
        quint32 tagSize = 0;
        if (header.size() >= 10 && readSynchsafe32(header.constData() + 6, &tagSize)) {
            audioStart = 10ll + static_cast<qint64>(tagSize);
        }
        if (!parseId3v2(header, file, metadata, error)) {
            return false;
        }
    }
    qint64 audioEnd = metadata->fileSize;
    if (metadata->fileSize >= 128 && file->seek(metadata->fileSize - 128)) {
        const QByteArray tail = file->read(128);
        if (tail.size() == 128 && tail.left(3) == QByteArray("TAG", 3)) {
            parseId3v1(tail, metadata);
            audioEnd = metadata->fileSize - 128;
        }
    }
    parseMp3AudioStream(file, audioStart, audioEnd, metadata);
    return true;
}

void parseStreamInfo(const QByteArray& block, QMap<QString, QString>* fields)
{
    if (block.size() != 34) {
        return;
    }
    const quint16 minimumBlock = (static_cast<quint16>(static_cast<unsigned char>(block.at(0))) << 8)
        | static_cast<quint16>(static_cast<unsigned char>(block.at(1)));
    const quint16 maximumBlock = (static_cast<quint16>(static_cast<unsigned char>(block.at(2))) << 8)
        | static_cast<quint16>(static_cast<unsigned char>(block.at(3)));
    quint64 packed = 0;
    for (int i = 10; i < 18; ++i) {
        packed = (packed << 8) | static_cast<unsigned char>(block.at(i));
    }
    fields->insert(QStringLiteral("FLAC/MinimumBlockSize"), QString::number(minimumBlock));
    fields->insert(QStringLiteral("FLAC/MaximumBlockSize"), QString::number(maximumBlock));
    fields->insert(QStringLiteral("FLAC/SampleRate"), QString::number((packed >> 44) & 0xfffffu));
    fields->insert(QStringLiteral("FLAC/Channels"), QString::number(((packed >> 41) & 0x7u) + 1));
    fields->insert(QStringLiteral("FLAC/BitsPerSample"), QString::number(((packed >> 36) & 0x1fu) + 1));
    fields->insert(QStringLiteral("FLAC/TotalSamples"),
                   QString::number(packed & 0xfffffffffu));
    fields->insert(QStringLiteral("FLAC/AudioMD5"),
                   QString::fromLatin1(block.mid(18, 16).toHex()));
}

bool parseFlac(QFile* file,
               mediacompare::MediaMetadata* metadata,
               mediacompare::CancelCallback shouldCancel,
               QString* error)
{
    metadata->format = QStringLiteral("FLAC");
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    metadata->metadataBytesRead = 4;
    QMap<QString, QStringList> values;
    bool last = false;
    while (!last) {
        if (shouldCancel && shouldCancel()) {
            return false;
        }
        const QByteArray blockHeader = file->read(4);
        if (blockHeader.size() != 4) {
            *error = text("FLAC 元数据块头被截断。");
            return false;
        }
        last = (static_cast<unsigned char>(blockHeader.at(0)) & 0x80u) != 0;
        const int type = static_cast<unsigned char>(blockHeader.at(0)) & 0x7f;
        const quint32 length = readBigEndian24(blockHeader.constData() + 1);
        if (metadata->metadataBytesRead + 4ll + length > kMaximumMetadataBytes) {
            *error = text("FLAC 元数据超过 64 MiB 安全上限。");
            return false;
        }
        const QByteArray block = file->read(length);
        if (block.size() != static_cast<int>(length)) {
            *error = text("FLAC 元数据块被截断。");
            return false;
        }
        metadata->metadataBytesRead += 4 + block.size();
        if (type == 0) {
            parseStreamInfo(block, &metadata->fields);
        } else if (type == 4) {
            if (!parseVorbisComment(block, QStringLiteral("FLAC/"), &values, error)) {
                return false;
            }
        } else if (type == 1) {
            // Padding does not carry semantic metadata.
        } else {
            appendValue(&values, text("FLAC/Block-%1").arg(type), hashDescription(block));
        }
    }
    finalizeValues(values, &metadata->fields);
    return true;
}

bool readMetadata(const QString& path,
                  mediacompare::MediaMetadata* metadata,
                  mediacompare::CancelCallback shouldCancel,
                  QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = text("无法打开媒体文件：") + file.errorString();
        return false;
    }
    metadata->path = path;
    metadata->fileSize = file.size();
    if (metadata->fileSize < 0) {
        *error = text("无法读取媒体文件大小。");
        return false;
    }
    if (shouldCancel && shouldCancel()) {
        return false;
    }
    const QByteArray header = file.read(12);
    metadata->metadataBytesRead = header.size();
    if (header.left(4) == QByteArray("fLaC", 4)) {
        if (!file.seek(4)) {
            *error = text("无法定位 FLAC 元数据。");
            return false;
        }
        return parseFlac(&file, metadata, shouldCancel, error);
    }
    if ((header.left(4) == QByteArray("RIFF", 4)
         || header.left(4) == QByteArray("RF64", 4))
        && header.mid(8, 4) == QByteArray("WAVE", 4)) {
        return parseWave(&file, header, metadata, shouldCancel, error);
    }
    if (header.left(4) == QByteArray("OggS", 4)) {
        return parseOgg(&file, metadata, shouldCancel, error);
    }
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (header.left(4) == QByteArray("\x1A\x45\xDF\xA3", 4)
        || suffix == QStringLiteral("mkv") || suffix == QStringLiteral("mka")
        || suffix == QStringLiteral("webm")) {
        return parseMkv(&file, metadata, shouldCancel, error);
    }
    if (header.mid(4, 4) == QByteArray("ftyp", 4)
        || suffix == QStringLiteral("mp4") || suffix == QStringLiteral("m4a")
        || suffix == QStringLiteral("m4b") || suffix == QStringLiteral("mov")) {
        return parseMp4(&file, metadata, shouldCancel, error);
    }
    if (header.left(3) == QByteArray("ID3", 3) || suffix == QStringLiteral("mp3")) {
        if (!file.seek(10)) {
            *error = text("无法定位 MP3 元数据。");
            return false;
        }
        metadata->metadataBytesRead = qMin(header.size(), 10);
        return parseMp3(&file, header.left(10), metadata, error);
    }
    *error = text("不支持的媒体格式；当前支持 MP3、FLAC、WAV/RF64、Ogg Vorbis/Opus、MP4/M4A/MOV 和 MKV。");
    return false;
}

} // namespace

namespace mediacompare {

namespace detail {

QString decodeUtf16(const QByteArray& bytes, bool bigEndian)
{
    QVector<ushort> characters;
    characters.reserve(bytes.size() / 2);
    for (int i = 0; i + 1 < bytes.size(); i += 2) {
        const unsigned char first = static_cast<unsigned char>(bytes.at(i));
        const unsigned char second = static_cast<unsigned char>(bytes.at(i + 1));
        characters.append(bigEndian ? static_cast<ushort>((first << 8) | second)
                                    : static_cast<ushort>((second << 8) | first));
    }
    return QString::fromUtf16(characters.constData(), characters.size());
}

QString decodeLegacyText(const QByteArray& bytes)
{
    if (bytes.isEmpty()) return QString();
    bool hasNonAscii = false;
    for (unsigned char c : bytes) {
        if (c >= 0x80) {
            hasNonAscii = true;
            break;
        }
    }
    if (!hasNonAscii) {
        return QString::fromLatin1(bytes);
    }
    if (textcodec::isValidUtf8(bytes)) {
        return QString::fromUtf8(bytes);
    }
    if (QTextCodec* gb = QTextCodec::codecForName("GB18030")) {
        const QString decoded = gb->toUnicode(bytes);
        if (!decoded.contains(QChar(0xFFFD))) {
            return decoded;
        }
    }
    return QString::fromLatin1(bytes);
}

QString id3v1GenreName(int genre)
{
    if (genre < 0 || genre == 255) return text("未指定");
    static const char* const kGenres[] = {
        "蓝调 (Blues)", "经典摇滚 (Classic Rock)", "乡村 (Country)", "舞曲 (Dance)",
        "迪斯科 (Disco)", "放克 (Funk)", "垃圾摇滚 (Grunge)", "嘻哈 (Hip-Hop)",
        "爵士 (Jazz)", "金属 (Metal)", "新世纪 (New Age)", "老歌 (Oldies)",
        "其他 (Other)", "流行 (Pop)", "节奏布鲁斯 (R&B)", "说唱 (Rap)",
        "雷鬼 (Reggae)", "摇滚 (Rock)", "泰克诺 (Techno)", "工业 (Industrial)",
        "另类 (Alternative)", "斯卡 (Ska)", "死亡金属 (Death Metal)", "恶搞 (Pranks)",
        "原声带 (Soundtrack)", "欧陆舞曲 (Euro-Techno)", "氛围 (Ambient)", "神游舞曲 (Trip-Hop)",
        "人声 (Vocal)", "爵士放克 (Jazz+Funk)", "融合 (Fusion)", "迷幻舞曲 (Trance)",
        "古典 (Classical)", "器乐 (Instrumental)", "迷幻酸 (Acid)", "浩室 (House)",
        "游戏 (Game)", "音效 (Sound Clip)", "福音 (Gospel)", "噪音 (Noise)",
        "另类摇滚 (AlternRock)", "贝斯 (Bass)", "灵魂乐 (Soul)", "朋克 (Punk)",
        "太空 (Space)", "冥想 (Meditative)", "器乐流行 (Instrumental Pop)", "器乐摇滚 (Instrumental Rock)",
        "民族 (Ethnic)", "哥特 (Gothic)", "暗潮 (Darkwave)", "工业科技 (Techno-Industrial)",
        "电子 (Electronic)", "流行民谣 (Pop-Folk)", "欧陆舞曲 (Eurodance)", "梦幻 (Dream)",
        "南方摇滚 (Southern Rock)", "喜剧 (Comedy)", "邪典 (Cult)", "匪帮说唱 (Gangsta)",
        "榜单金曲 (Top 40)", "基督说唱 (Christian Rap)", "流行放克 (Pop/Funk)", "丛林 (Jungle)",
        "印第安音乐 (Native American)", "歌舞厅 (Cabaret)", "新浪潮 (New Wave)", "迷幻 (Psychedelic)",
        "锐舞 (Rave)", "演出音乐 (Showtunes)", "预告片 (Trailer)", "低保真 (Lo-Fi)",
        "部落 (Tribal)", "酸朋克 (Acid Punk)", "酸爵士 (Acid Jazz)", "波尔卡 (Polka)",
        "复古 (Retro)", "音乐剧 (Musical)", "摇滚乐 (Rock & Roll)", "硬摇滚 (Hard Rock)",
        "民谣 (Folk)", "民谣摇滚 (Folk-Rock)", "民族民谣 (National Folk)", "摇摆 (Swing)"
    };
    constexpr int kCount = static_cast<int>(sizeof(kGenres) / sizeof(kGenres[0]));
    if (genre < kCount) {
        return text(kGenres[genre]);
    }
    return text("流派 #%1").arg(genre);
}

QString formatDurationMs(quint64 durationMs)
{
    const quint64 totalSec = durationMs / 1000ull;
    const quint64 mins = totalSec / 60ull;
    const quint64 secs = totalSec % 60ull;
    const quint64 ms = durationMs % 1000ull;
    if (mins >= 60) {
        const quint64 hrs = mins / 60ull;
        return QStringLiteral("%1:%2:%3.%4")
            .arg(hrs)
            .arg(mins % 60ull, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'))
            .arg(ms, 3, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2.%3")
        .arg(mins, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'))
        .arg(ms, 3, 10, QLatin1Char('0'));
}

QString computeSampledStreamChecksum(QFile* file,
                                     qint64 startOffset,
                                     qint64 byteLength,
                                     MediaMetadata* metadata)
{
    if (!file || startOffset < 0 || byteLength <= 0) return QString();
    const qint64 available = qMax<qint64>(0, metadata->fileSize - startOffset);
    const qint64 span = qMin(byteLength, available);
    if (span <= 0) return QString();

    QCryptographicHash hash(QCryptographicHash::Sha256);
    constexpr qint64 kFullHashThreshold = 1024ll * 1024ll;
    if (span <= kFullHashThreshold) {
        if (!file->seek(startOffset)) return QString();
        qint64 left = span;
        while (left > 0) {
            const QByteArray chunk = file->read(qMin<qint64>(65536, left));
            if (chunk.isEmpty()) break;
            hash.addData(chunk);
            left -= chunk.size();
        }
    } else {
        // Bounded 16 x 64 KiB evenly-spaced sampling (1 MiB total) so >100 GB stays bounded
        constexpr int kSlices = 16;
        constexpr qint64 kSliceBytes = 65536;
        for (int i = 0; i < kSlices; ++i) {
            const qint64 off = startOffset
                + static_cast<qint64>((static_cast<quint64>(span - kSliceBytes) * static_cast<quint64>(i))
                                      / static_cast<quint64>(kSlices - 1));
            if (!file->seek(off)) break;
            const QByteArray chunk = file->read(kSliceBytes);
            if (!chunk.isEmpty()) {
                hash.addData(chunk);
            }
        }
    }
    return QStringLiteral("SHA-256 ") + QString::fromLatin1(hash.result().toHex().left(16)).toUpper();
}

QString hashDescription(const QByteArray& payload)
{
    return text("SHA-256 %1 (%2 字节)")
        .arg(QString::fromLatin1(QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex()))
        .arg(payload.size());
}

void appendValue(QMap<QString, QStringList>* values,
                 const QString& key,
                 const QString& value)
{
    (*values)[key].append(value);
}

void finalizeValues(const QMap<QString, QStringList>& values,
                    QMap<QString, QString>* fields)
{
    for (QMap<QString, QStringList>::const_iterator it = values.constBegin();
         it != values.constEnd(); ++it) {
        QStringList list = it.value();
        list.sort(Qt::CaseSensitive);
        fields->insert(it.key(), list.join(text(" | ")));
    }
}

bool addMetadataBytes(qint64 bytes,
                      MediaMetadata* metadata,
                      QString* error)
{
    if (bytes < 0 || metadata->metadataBytesRead > kMaximumMetadataBytes - bytes) {
        *error = text("媒体元数据超过 64 MiB 安全上限。");
        return false;
    }
    metadata->metadataBytesRead += bytes;
    return true;
}

bool parseVorbisComment(const QByteArray& block,
                        const QString& prefix,
                        QMap<QString, QStringList>* values,
                        QString* error)
{
    int position = 0;
    if (block.size() < 8) {
        *error = text("FLAC Vorbis Comment 块被截断。");
        return false;
    }
    const quint32 vendorSize = readLittleEndian32(block.constData());
    position += 4;
    if (vendorSize > static_cast<quint32>(block.size() - position - 4)) {
        *error = text("FLAC Vorbis Comment 厂商字段无效。");
        return false;
    }
    appendValue(values, prefix + QStringLiteral("Vendor"),
                QString::fromUtf8(block.constData() + position, vendorSize));
    position += static_cast<int>(vendorSize);
    const quint32 count = readLittleEndian32(block.constData() + position);
    position += 4;
    if (count > 1000000u) {
        *error = text("FLAC Vorbis Comment 条目数超出上限。");
        return false;
    }
    for (quint32 i = 0; i < count; ++i) {
        if (position + 4 > block.size()) {
            *error = text("FLAC Vorbis Comment 条目被截断。");
            return false;
        }
        const quint32 length = readLittleEndian32(block.constData() + position);
        position += 4;
        if (length > static_cast<quint32>(block.size() - position)) {
            *error = text("FLAC Vorbis Comment 条目长度无效。");
            return false;
        }
        const QString comment = QString::fromUtf8(block.constData() + position, length);
        position += static_cast<int>(length);
        const int separator = comment.indexOf(QLatin1Char('='));
        const QString key = separator > 0
            ? comment.left(separator).trimmed().toUpper()
            : QStringLiteral("INVALID");
        const QString value = separator > 0 ? comment.mid(separator + 1) : comment;
        appendValue(values, prefix + key, value);
    }
    return true;
}

} // namespace detail

MediaMetadata::MediaMetadata()
    : fileSize(-1),
      metadataBytesRead(0)
{
}

MediaProgress::MediaProgress()
    : filesProcessed(0),
      filesTotal(2),
      metadataBytesRead(0)
{
}

MediaCompareResult::MediaCompareResult()
    : ok(false),
      canceled(false),
      equal(false)
{
}

MediaCompareResult compareMediaTags(const QString& leftPath,
                                    const QString& rightPath,
                                    CancelCallback shouldCancel,
                                    ProgressCallback onProgress)
{
    MediaCompareResult result;
    MediaProgress progress;
    QString error;
    if (!readMetadata(leftPath, &result.left, shouldCancel, &error)) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
        } else {
            result.error = error;
        }
        return result;
    }
    progress.filesProcessed = 1;
    progress.metadataBytesRead = static_cast<quint64>(result.left.metadataBytesRead);
    if (onProgress) {
        onProgress(progress);
    }
    if (!readMetadata(rightPath, &result.right, shouldCancel, &error)) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
        } else {
            result.error = error;
        }
        return result;
    }
    progress.filesProcessed = 2;
    progress.metadataBytesRead += static_cast<quint64>(result.right.metadataBytesRead);
    if (onProgress) {
        onProgress(progress);
    }

    QSet<QString> fieldSet;
    for (QMap<QString, QString>::const_iterator it = result.left.fields.constBegin();
         it != result.left.fields.constEnd(); ++it) {
        fieldSet.insert(it.key());
    }
    for (QMap<QString, QString>::const_iterator it = result.right.fields.constBegin();
         it != result.right.fields.constEnd(); ++it) {
        fieldSet.insert(it.key());
    }
    QStringList fields = fieldSet.values();
    fields.sort(Qt::CaseInsensitive);
    for (int i = 0; i < fields.size(); ++i) {
        const QString field = fields.at(i);
        const bool hasLeft = result.left.fields.contains(field);
        const bool hasRight = result.right.fields.contains(field);
        const QString leftValue = result.left.fields.value(field);
        const QString rightValue = result.right.fields.value(field);
        if (hasLeft != hasRight || leftValue != rightValue) {
            MediaDifference difference;
            difference.field = field;
            difference.leftValue = leftValue;
            difference.rightValue = rightValue;
            result.differences.append(difference);
        }
    }
    result.equal = result.differences.isEmpty();
    result.ok = true;
    return result;
}

namespace detail {

namespace {

void parseWaveInfo(const QByteArray& list,
                   QMap<QString, QStringList>* values)
{
    int position = 4;
    while (position + 8 <= list.size()) {
        const QString id = QString::fromLatin1(list.constData() + position, 4);
        const quint32 size = readLittleEndian32(list.constData() + position + 4);
        position += 8;
        if (size > static_cast<quint32>(list.size() - position)) {
            return;
        }
        QByteArray raw = list.mid(position, size);
        while (!raw.isEmpty() && raw.endsWith('\0')) raw.chop(1);
        const QString utf8 = QString::fromUtf8(raw);
        appendValue(values, QStringLiteral("WAV/INFO/") + id,
                    (utf8.toUtf8() == raw ? utf8 : QString::fromLocal8Bit(raw)).trimmed());
        position += static_cast<int>(size);
        if ((size & 1u) != 0 && position < list.size()) {
            ++position;
        }
    }
}

void parseOggIdentification(const QByteArray& packet,
                            MediaMetadata* metadata)
{
    if (packet.startsWith(QByteArray("\1vorbis", 7)) && packet.size() >= 16) {
        metadata->format = QStringLiteral("Ogg Vorbis");
        metadata->fields.insert(QStringLiteral("Format"), metadata->format);
        metadata->fields.insert(QStringLiteral("Vorbis/Channels"),
                                QString::number(static_cast<unsigned char>(packet.at(11))));
        metadata->fields.insert(QStringLiteral("Vorbis/SampleRate"),
                                QString::number(readLittleEndian32(packet.constData() + 12)));
    } else if (packet.startsWith(QByteArray("OpusHead", 8)) && packet.size() >= 16) {
        metadata->format = QStringLiteral("Ogg Opus");
        metadata->fields.insert(QStringLiteral("Format"), metadata->format);
        metadata->fields.insert(QStringLiteral("Opus/Channels"),
                                QString::number(static_cast<unsigned char>(packet.at(9))));
        metadata->fields.insert(QStringLiteral("Opus/PreSkip"),
                                QString::number(readLittleEndian16(packet.constData() + 10)));
        metadata->fields.insert(QStringLiteral("Opus/InputSampleRate"),
                                QString::number(readLittleEndian32(packet.constData() + 12)));
    }
}

} // namespace

bool parseWave(QFile* file,
               const QByteArray& header,
               MediaMetadata* metadata,
               CancelCallback shouldCancel,
               QString* error)
{
    if (header.size() < 12 || header.mid(8, 4) != QByteArray("WAVE", 4)) {
        *error = text("WAV/RF64 文件头无效。");
        return false;
    }
    const bool rf64 = header.left(4) == QByteArray("RF64", 4);
    metadata->format = rf64 ? QStringLiteral("RF64/WAVE") : QStringLiteral("WAV");
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    metadata->metadataBytesRead = 12;
    quint64 rf64DataSize = 0;
    bool rf64SizeFound = false;
    QMap<QString, QStringList> values;
    qint64 position = 12;
    while (position + 8 <= metadata->fileSize) {
        if (shouldCancel && shouldCancel()) {
            return false;
        }
        if (!file->seek(position)) {
            *error = text("无法定位 WAV 元数据块。");
            return false;
        }
        const QByteArray chunkHeader = file->read(8);
        if (chunkHeader.size() != 8 || !addMetadataBytes(8, metadata, error)) {
            if (chunkHeader.size() != 8) {
                *error = text("WAV 块头被截断。");
            }
            return false;
        }
        const QByteArray id = chunkHeader.left(4);
        const quint32 size32 = readLittleEndian32(chunkHeader.constData() + 4);
        quint64 chunkSize = size32;
        if (id == QByteArray("data", 4) && size32 == 0xffffffffu) {
            if (!rf64SizeFound) {
                *error = text("RF64 data 块缺少有效的 ds64 大小。");
                return false;
            }
            chunkSize = rf64DataSize;
        }
        const quint64 dataPosition = static_cast<quint64>(position) + 8u;
        if (chunkSize > static_cast<quint64>(metadata->fileSize) - dataPosition) {
            *error = text("WAV 块大小超出文件边界：") + QString::fromLatin1(id);
            return false;
        }
        if (id == QByteArray("data", 4)) {
            // Audio payload is intentionally skipped with a 64-bit seek offset.
        } else {
            if (chunkSize > static_cast<quint64>(kMaximumMetadataBytes)
                || !addMetadataBytes(static_cast<qint64>(chunkSize), metadata, error)) {
                return false;
            }
            const QByteArray chunk = file->read(static_cast<qint64>(chunkSize));
            if (chunk.size() != static_cast<qint64>(chunkSize)) {
                *error = text("WAV 元数据块被截断：") + QString::fromLatin1(id);
                return false;
            }
            if (id == QByteArray("fmt ", 4) && chunk.size() >= 16) {
                metadata->fields.insert(QStringLiteral("WAV/FormatTag"),
                                        QString::number(readLittleEndian16(chunk.constData())));
                metadata->fields.insert(QStringLiteral("WAV/Channels"),
                                        QString::number(readLittleEndian16(chunk.constData() + 2)));
                metadata->fields.insert(QStringLiteral("WAV/SampleRate"),
                                        QString::number(readLittleEndian32(chunk.constData() + 4)));
                metadata->fields.insert(QStringLiteral("WAV/AverageBytesPerSecond"),
                                        QString::number(readLittleEndian32(chunk.constData() + 8)));
                metadata->fields.insert(QStringLiteral("WAV/BlockAlign"),
                                        QString::number(readLittleEndian16(chunk.constData() + 12)));
                metadata->fields.insert(QStringLiteral("WAV/BitsPerSample"),
                                        QString::number(readLittleEndian16(chunk.constData() + 14)));
            } else if (id == QByteArray("LIST", 4)
                       && chunk.size() >= 4 && chunk.left(4) == QByteArray("INFO", 4)) {
                parseWaveInfo(chunk, &values);
            } else if (id == QByteArray("ds64", 4)) {
                if (chunk.size() < 28) {
                    *error = text("RF64 ds64 块被截断。");
                    return false;
                }
                rf64DataSize = readLittleEndian64(chunk.constData() + 8);
                rf64SizeFound = true;
                metadata->fields.insert(QStringLiteral("RF64/RiffSize"),
                                        QString::number(readLittleEndian64(chunk.constData())));
                metadata->fields.insert(QStringLiteral("RF64/DataSize"),
                                        QString::number(rf64DataSize));
                metadata->fields.insert(QStringLiteral("RF64/SampleCount"),
                                        QString::number(readLittleEndian64(chunk.constData() + 16)));
                const quint32 tableLength = readLittleEndian32(chunk.constData() + 24);
                if (tableLength > static_cast<quint32>((chunk.size() - 28) / 12)) {
                    *error = text("RF64 ds64 块大小表被截断。");
                    return false;
                }
                for (quint32 i = 0; i < tableLength; ++i) {
                    const char* entry = chunk.constData() + 28 + static_cast<int>(i) * 12;
                    appendValue(&values,
                                QStringLiteral("RF64/ChunkSize-")
                                    + QString::fromLatin1(entry, 4),
                                QString::number(readLittleEndian64(entry + 4)));
                }
            } else if (id != QByteArray("JUNK", 4) && id != QByteArray("PAD ", 4)) {
                appendValue(&values, QStringLiteral("WAV/Chunk-") + QString::fromLatin1(id),
                            hashDescription(chunk));
            }
        }
        const quint64 paddedSize = chunkSize + (chunkSize & 1u);
        if (paddedSize > static_cast<quint64>(metadata->fileSize) - dataPosition) {
            position = metadata->fileSize;
        } else {
            position = static_cast<qint64>(dataPosition + paddedSize);
        }
    }
    finalizeValues(values, &metadata->fields);
    return true;
}

bool parseOgg(QFile* file,
              MediaMetadata* metadata,
              CancelCallback shouldCancel,
              QString* error)
{
    if (!file->seek(0)) {
        *error = text("无法定位 Ogg 文件头。");
        return false;
    }
    metadata->metadataBytesRead = 0;
    QMap<QString, QStringList> values;
    QByteArray packet;
    int packetIndex = 0;
    while (!file->atEnd()) {
        if (shouldCancel && shouldCancel()) {
            return false;
        }
        const QByteArray pageHeader = file->read(27);
        if (pageHeader.size() != 27 || pageHeader.left(4) != QByteArray("OggS", 4)) {
            *error = text("Ogg 页头无效或被截断。");
            return false;
        }
        const int segmentCount = static_cast<unsigned char>(pageHeader.at(26));
        const QByteArray laces = file->read(segmentCount);
        if (laces.size() != segmentCount) {
            *error = text("Ogg 分段表被截断。");
            return false;
        }
        int payloadSize = 0;
        for (int i = 0; i < laces.size(); ++i) {
            payloadSize += static_cast<unsigned char>(laces.at(i));
        }
        if (!addMetadataBytes(27 + segmentCount + payloadSize, metadata, error)) {
            return false;
        }
        const QByteArray payload = file->read(payloadSize);
        if (payload.size() != payloadSize) {
            *error = text("Ogg 页数据被截断。");
            return false;
        }
        int payloadPosition = 0;
        for (int i = 0; i < laces.size(); ++i) {
            const int segmentSize = static_cast<unsigned char>(laces.at(i));
            packet += payload.mid(payloadPosition, segmentSize);
            payloadPosition += segmentSize;
            if (packet.size() > kMaximumMetadataBytes) {
                *error = text("Ogg 元数据包超过 64 MiB 安全上限。");
                return false;
            }
            if (segmentSize < 255) {
                if (packetIndex == 0) {
                    parseOggIdentification(packet, metadata);
                    if (metadata->format.isEmpty()) {
                        *error = text("不支持的 Ogg 编码；当前支持 Vorbis 和 Opus。");
                        return false;
                    }
                } else if (metadata->format == QStringLiteral("Ogg Vorbis")
                           && packet.startsWith(QByteArray("\3vorbis", 7))) {
                    if (!parseVorbisComment(packet.mid(7), QStringLiteral("Vorbis/"),
                                            &values, error)) {
                        return false;
                    }
                    finalizeValues(values, &metadata->fields);
                    return true;
                } else if (metadata->format == QStringLiteral("Ogg Opus")
                           && packet.startsWith(QByteArray("OpusTags", 8))) {
                    if (!parseVorbisComment(packet.mid(8), QStringLiteral("Opus/"),
                                            &values, error)) {
                        return false;
                    }
                    finalizeValues(values, &metadata->fields);
                    return true;
                }
                packet.clear();
                ++packetIndex;
            }
        }
    }
    *error = text("Ogg 文件中缺少 Vorbis Comment 或 OpusTags 包。");
    return false;
}

} // namespace detail

} // namespace mediacompare
