#include "mediacomparer_internal.h"
#include "textcodec.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "infotag.h"
#include "opusfile.h"
#include "tfilestream.h"
#include "vorbisfile.h"
#include "wavfile.h"
#include "xiphcomment.h"
#include "i18n.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QCryptographicHash>
#include <QVector>

#include <algorithm>
#include <mutex>
#include <string>

namespace {

class LegacyRiffInfoStringHandler final : public TagLib::RIFF::Info::StringHandler {
public:
    TagLib::String parse(const TagLib::ByteVector& data) const override
    {
        QByteArray raw(data.data(), static_cast<qsizetype>(data.size()));
        while (!raw.isEmpty() && raw.endsWith('\0')) raw.chop(1);
        const QByteArray utf8 = mediacompare::detail::decodeLegacyText(raw).toUtf8();
        return TagLib::String(std::string(utf8.constData(), static_cast<size_t>(utf8.size())),
                              TagLib::String::UTF8);
    }
};

void ensureLegacyRiffInfoHandler()
{
    static std::once_flag flag;
    static LegacyRiffInfoStringHandler handler;
    std::call_once(flag, []() {
        TagLib::RIFF::Info::Tag::setStringHandler(&handler);
    });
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
    return QString::fromUtf16(
        reinterpret_cast<const char16_t*>(characters.constData()), characters.size());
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
    QString decoded;
    if (textcodec::decodeGb18030Strict(bytes, &decoded)) {
        return decoded;
    }
    return QString::fromLatin1(bytes);
}

QString id3v1GenreName(int genre)
{
    if (genre < 0 || genre == 255) return i18n::tr("未指定");
    static const char* const kGenres[] = {
        i18n::trNoop("蓝调 (Blues)"), i18n::trNoop("经典摇滚 (Classic Rock)"), i18n::trNoop("乡村 (Country)"), i18n::trNoop("舞曲 (Dance)"), i18n::trNoop("迪斯科 (Disco)"), i18n::trNoop("放克 (Funk)"), i18n::trNoop("垃圾摇滚 (Grunge)"), i18n::trNoop("嘻哈 (Hip-Hop)"),
        i18n::trNoop("爵士 (Jazz)"), i18n::trNoop("金属 (Metal)"), i18n::trNoop("新世纪 (New Age)"), i18n::trNoop("老歌 (Oldies)"), i18n::trNoop("其他 (Other)"), i18n::trNoop("流行 (Pop)"), i18n::trNoop("节奏布鲁斯 (R&B)"), i18n::trNoop("说唱 (Rap)"),
        i18n::trNoop("雷鬼 (Reggae)"), i18n::trNoop("摇滚 (Rock)"), i18n::trNoop("泰克诺 (Techno)"), i18n::trNoop("工业 (Industrial)"), i18n::trNoop("另类 (Alternative)"), i18n::trNoop("斯卡 (Ska)"), i18n::trNoop("死亡金属 (Death Metal)"), i18n::trNoop("恶搞 (Pranks)"),
        i18n::trNoop("原声带 (Soundtrack)"), i18n::trNoop("欧陆舞曲 (Euro-Techno)"), i18n::trNoop("氛围 (Ambient)"), i18n::trNoop("神游舞曲 (Trip-Hop)"), i18n::trNoop("人声 (Vocal)"), i18n::trNoop("爵士放克 (Jazz+Funk)"), i18n::trNoop("融合 (Fusion)"), i18n::trNoop("迷幻舞曲 (Trance)"),
        i18n::trNoop("古典 (Classical)"), i18n::trNoop("器乐 (Instrumental)"), i18n::trNoop("迷幻酸 (Acid)"), i18n::trNoop("浩室 (House)"), i18n::trNoop("游戏 (Game)"), i18n::trNoop("音效 (Sound Clip)"), i18n::trNoop("福音 (Gospel)"), i18n::trNoop("噪音 (Noise)"),
        i18n::trNoop("另类摇滚 (AlternRock)"), i18n::trNoop("贝斯 (Bass)"), i18n::trNoop("灵魂乐 (Soul)"), i18n::trNoop("朋克 (Punk)"), i18n::trNoop("太空 (Space)"), i18n::trNoop("冥想 (Meditative)"), i18n::trNoop("器乐流行 (Instrumental Pop)"), i18n::trNoop("器乐摇滚 (Instrumental Rock)"),
        i18n::trNoop("民族 (Ethnic)"), i18n::trNoop("哥特 (Gothic)"), i18n::trNoop("暗潮 (Darkwave)"), i18n::trNoop("工业科技 (Techno-Industrial)"), i18n::trNoop("电子 (Electronic)"), i18n::trNoop("流行民谣 (Pop-Folk)"), i18n::trNoop("欧陆舞曲 (Eurodance)"), i18n::trNoop("梦幻 (Dream)"),
        i18n::trNoop("南方摇滚 (Southern Rock)"), i18n::trNoop("喜剧 (Comedy)"), i18n::trNoop("邪典 (Cult)"), i18n::trNoop("匪帮说唱 (Gangsta)"), i18n::trNoop("榜单金曲 (Top 40)"), i18n::trNoop("基督说唱 (Christian Rap)"), i18n::trNoop("流行放克 (Pop/Funk)"), i18n::trNoop("丛林 (Jungle)"),
        i18n::trNoop("印第安音乐 (Native American)"), i18n::trNoop("歌舞厅 (Cabaret)"), i18n::trNoop("新浪潮 (New Wave)"), i18n::trNoop("迷幻 (Psychedelic)"), i18n::trNoop("锐舞 (Rave)"), i18n::trNoop("演出音乐 (Showtunes)"), i18n::trNoop("预告片 (Trailer)"), i18n::trNoop("低保真 (Lo-Fi)"),
        i18n::trNoop("部落 (Tribal)"), i18n::trNoop("酸朋克 (Acid Punk)"), i18n::trNoop("酸爵士 (Acid Jazz)"), i18n::trNoop("波尔卡 (Polka)"), i18n::trNoop("复古 (Retro)"), i18n::trNoop("音乐剧 (Musical)"), i18n::trNoop("摇滚乐 (Rock & Roll)"), i18n::trNoop("硬摇滚 (Hard Rock)"),
        i18n::trNoop("民谣 (Folk)"), i18n::trNoop("民谣摇滚 (Folk-Rock)"), i18n::trNoop("民族民谣 (National Folk)"), i18n::trNoop("摇摆 (Swing)")
    };
    constexpr int kCount = static_cast<int>(sizeof(kGenres) / sizeof(kGenres[0]));
    if (genre < kCount) {
        return i18n::tr(kGenres[genre]);
    }
    return i18n::tr("流派 #%1").arg(genre);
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
    return i18n::tr("SHA-256 %1 (%2 字节)")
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
        fields->insert(it.key(), list.join(i18n::tr(" | ")));
    }
}

bool addMetadataBytes(qint64 bytes,
                      MediaMetadata* metadata,
                      QString* error)
{
    if (bytes < 0 || metadata->metadataBytesRead > kMaximumMetadataBytes - bytes) {
        *error = i18n::tr("媒体元数据超过 64 MiB 安全上限。");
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
        *error = i18n::tr("Vorbis Comment 块被截断。");
        return false;
    }
    const quint32 vendorSize = readLittleEndian32(block.constData());
    position += 4;
    if (vendorSize > static_cast<quint32>(block.size() - position - 4)) {
        *error = i18n::tr("Vorbis Comment 厂商字段无效。");
        return false;
    }
    appendValue(values, prefix + QStringLiteral("Vendor"),
                QString::fromUtf8(block.constData() + position, vendorSize));
    position += static_cast<int>(vendorSize);
    const quint32 count = readLittleEndian32(block.constData() + position);
    position += 4;
    if (count > 1000000u) {
        *error = i18n::tr("Vorbis Comment 条目数超出上限。");
        return false;
    }
    for (quint32 i = 0; i < count; ++i) {
        if (position + 4 > block.size()) {
            *error = i18n::tr("Vorbis Comment 条目被截断。");
            return false;
        }
        const quint32 length = readLittleEndian32(block.constData() + position);
        position += 4;
        if (length > static_cast<quint32>(block.size() - position)) {
            *error = i18n::tr("Vorbis Comment 条目长度无效。");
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

bool parseWave(QFile* file,
               const QByteArray& header,
               MediaMetadata* metadata,
               CancelCallback shouldCancel,
               QString* error)
{
    if (header.size() < 12 || header.mid(8, 4) != QByteArray("WAVE", 4)) {
        *error = i18n::tr("WAV/RF64 文件头无效。");
        return false;
    }
    const bool rf64 = header.left(4) == QByteArray("RF64", 4);
    if (!rf64) {
        ensureLegacyRiffInfoHandler();
        const std::wstring wpath = toWin32LongPath(metadata->path);
        TagLib::FileStream stream(wpath.c_str(), true);
        if (stream.isOpen()) {
            TagLib::RIFF::WAV::File wav(&stream, true);
            if (wav.isValid()) {
                metadata->format = QStringLiteral("WAV");
                metadata->fields.insert(QStringLiteral("Format"), metadata->format);
                qint64 metaBytes = 44;
                if (const auto* props = wav.audioProperties()) {
                    metadata->fields.insert(QStringLiteral("WAV/FormatTag"), QString::number(props->format()));
                    metadata->fields.insert(QStringLiteral("WAV/Channels"), QString::number(props->channels()));
                    metadata->fields.insert(QStringLiteral("WAV/SampleRate"), QString::number(props->sampleRate()));
                    metadata->fields.insert(QStringLiteral("WAV/BitsPerSample"), QString::number(props->bitsPerSample()));
                }
                QMap<QString, QStringList> values;
                if (wav.hasInfoTag()) {
                    if (const auto* info = wav.InfoTag()) {
                        for (const auto& entry : info->fieldListMap()) {
                            const QString id = QString::fromLatin1(
                                entry.first.data(), static_cast<qsizetype>(entry.first.size()));
                            const QString val = fromTagString(entry.second).trimmed();
                            appendValue(&values, QStringLiteral("WAV/INFO/") + id, val);
                            metaBytes += id.size() + val.toUtf8().size() + 8;
                        }
                    }
                }
                if (wav.hasID3v2Tag()) {
                    extractId3v2Frames(wav.ID3v2Tag(), metadata);
                }
                finalizeValues(values, &metadata->fields);
                metadata->metadataBytesRead = qMin(metaBytes, qMax<qint64>(0, metadata->fileSize - 1));
                return true;
            }
        }
        *error = i18n::tr("WAV 文件头无效或被截断。");
        return false;
    }

    // RF64 64-bit ds64 extension (exceeds standard 32-bit RIFF chunk sizes; unsupported by TagLib)
    metadata->format = QStringLiteral("RF64/WAVE");
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    metadata->metadataBytesRead = 12;
    quint64 rf64DataSize = 0;
    bool rf64SizeFound = false;
    QMap<QString, QStringList> values;
    qint64 position = 12;
    while (position + 8 <= metadata->fileSize) {
        if (shouldCancel && shouldCancel()) return false;
        if (!file->seek(position)) {
            *error = i18n::tr("无法定位 WAV 元数据块。");
            return false;
        }
        const QByteArray chunkHeader = file->read(8);
        if (chunkHeader.size() != 8 || !addMetadataBytes(8, metadata, error)) {
            if (chunkHeader.size() != 8) *error = i18n::tr("WAV 块头被截断。");
            return false;
        }
        const QByteArray id = chunkHeader.left(4);
        const quint32 size32 = readLittleEndian32(chunkHeader.constData() + 4);
        quint64 chunkSize = size32;
        if (id == QByteArray("data", 4) && size32 == 0xffffffffu) {
            if (!rf64SizeFound) {
                *error = i18n::tr("RF64 data 块缺少有效的 ds64 大小。");
                return false;
            }
            chunkSize = rf64DataSize;
        }
        const quint64 dataPosition = static_cast<quint64>(position) + 8u;
        if (chunkSize > static_cast<quint64>(metadata->fileSize) - dataPosition) {
            *error = i18n::tr("WAV 块大小超出文件边界：") + QString::fromLatin1(id);
            return false;
        }
        if (id != QByteArray("data", 4)) {
            if (chunkSize > static_cast<quint64>(kMaximumMetadataBytes)
                || !addMetadataBytes(static_cast<qint64>(chunkSize), metadata, error)) {
                return false;
            }
            const QByteArray chunk = file->read(static_cast<qint64>(chunkSize));
            if (chunk.size() != static_cast<qint64>(chunkSize)) {
                *error = i18n::tr("WAV 元数据块被截断：") + QString::fromLatin1(id);
                return false;
            }
            if (id == QByteArray("fmt ", 4) && chunk.size() >= 16) {
                metadata->fields.insert(QStringLiteral("WAV/FormatTag"), QString::number(readLittleEndian16(chunk.constData())));
                metadata->fields.insert(QStringLiteral("WAV/Channels"), QString::number(readLittleEndian16(chunk.constData() + 2)));
                metadata->fields.insert(QStringLiteral("WAV/SampleRate"), QString::number(readLittleEndian32(chunk.constData() + 4)));
                metadata->fields.insert(QStringLiteral("WAV/BitsPerSample"), QString::number(readLittleEndian16(chunk.constData() + 14)));
            } else if (id == QByteArray("LIST", 4) && chunk.size() >= 4 && chunk.left(4) == QByteArray("INFO", 4)) {
                int p = 4;
                while (p + 8 <= chunk.size()) {
                    const QString tid = QString::fromLatin1(chunk.constData() + p, 4);
                    const quint32 sz = readLittleEndian32(chunk.constData() + p + 4);
                    p += 8;
                    if (sz > static_cast<quint32>(chunk.size() - p)) break;
                    QByteArray raw = chunk.mid(p, static_cast<int>(sz));
                    while (!raw.isEmpty() && raw.endsWith('\0')) raw.chop(1);
                    appendValue(&values, QStringLiteral("WAV/INFO/") + tid, decodeLegacyText(raw).trimmed());
                    p += static_cast<int>(sz) + static_cast<int>(sz & 1u);
                }
            } else if (id == QByteArray("ds64", 4) && chunk.size() >= 28) {
                rf64DataSize = readLittleEndian64(chunk.constData() + 8);
                rf64SizeFound = true;
                metadata->fields.insert(QStringLiteral("RF64/RiffSize"), QString::number(readLittleEndian64(chunk.constData())));
                metadata->fields.insert(QStringLiteral("RF64/DataSize"), QString::number(rf64DataSize));
                metadata->fields.insert(QStringLiteral("RF64/SampleCount"), QString::number(readLittleEndian64(chunk.constData() + 16)));
            }
        }
        const quint64 paddedSize = chunkSize + (chunkSize & 1u);
        position = (paddedSize > static_cast<quint64>(metadata->fileSize) - dataPosition)
            ? metadata->fileSize
            : static_cast<qint64>(dataPosition + paddedSize);
    }
    finalizeValues(values, &metadata->fields);
    return true;
}

bool parseOgg(QFile* file,
              MediaMetadata* metadata,
              CancelCallback shouldCancel,
              QString* error)
{
    bool isOpusStream = false;
    if (file->seek(0)) {
        const QByteArray probe = file->read(128);
        if (probe.contains("OpusHead")) isOpusStream = true;
    }
    const auto collectXiph = [&](const TagLib::Ogg::XiphComment* xiph, const QString& prefix) {
        QMap<QString, QStringList> values;
        qint64 metaBytes = 64;
        const QString vendor = fromTagString(xiph->vendorID());
        if (!vendor.isEmpty()) {
            appendValue(&values, prefix + QStringLiteral("Vendor"), vendor);
            metaBytes += vendor.toUtf8().size() + 8;
        }
        for (const auto& entry : xiph->fieldListMap()) {
            const QString key = fromTagString(entry.first).trimmed().toUpper();
            for (const auto& val : entry.second) {
                const QString qv = fromTagString(val);
                appendValue(&values, prefix + key, qv);
                metaBytes += key.toUtf8().size() + qv.toUtf8().size() + 5;
            }
        }
        finalizeValues(values, &metadata->fields);
        metadata->metadataBytesRead = qMin(metaBytes, metadata->fileSize);
    };
    const std::wstring wpath = toWin32LongPath(metadata->path);
    {
        TagLib::FileStream stream(wpath.c_str(), true);
        if (stream.isOpen()) {
            if (isOpusStream) {
                TagLib::Ogg::Opus::File opus(&stream, true);
                if (opus.isValid() && opus.tag()) {
                    metadata->format = QStringLiteral("Ogg Opus");
                    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
                    if (const auto* props = opus.audioProperties()) {
                        metadata->fields.insert(QStringLiteral("Opus/Channels"), QString::number(props->channels()));
                        metadata->fields.insert(QStringLiteral("Opus/InputSampleRate"), QString::number(props->inputSampleRate()));
                    }
                    collectXiph(opus.tag(), QStringLiteral("Opus/"));
                    return true;
                }
            } else {
                TagLib::Ogg::Vorbis::File vorbis(&stream, true);
                if (vorbis.isValid() && vorbis.tag()) {
                    metadata->format = QStringLiteral("Ogg Vorbis");
                    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
                    if (const auto* props = vorbis.audioProperties()) {
                        metadata->fields.insert(QStringLiteral("Vorbis/Channels"), QString::number(props->channels()));
                        metadata->fields.insert(QStringLiteral("Vorbis/SampleRate"), QString::number(props->sampleRate()));
                    }
                    collectXiph(vorbis.tag(), QStringLiteral("Vorbis/"));
                    return true;
                }
            }
        }
    }

    // Minimal header-only Ogg page fallback for synthetic/truncated single-page streams
    if (!file->seek(0)) {
        *error = i18n::tr("无法定位 Ogg 文件头。");
        return false;
    }
    metadata->metadataBytesRead = 0;
    QMap<QString, QStringList> values;
    QByteArray packet;
    int packetIndex = 0;
    while (!file->atEnd()) {
        if (shouldCancel && shouldCancel()) return false;
        const QByteArray pageHeader = file->read(27);
        if (pageHeader.size() != 27 || pageHeader.left(4) != QByteArray("OggS", 4)) {
            *error = i18n::tr("Ogg 页头无效或被截断。");
            return false;
        }
        const int segmentCount = static_cast<unsigned char>(pageHeader.at(26));
        const QByteArray laces = file->read(segmentCount);
        if (laces.size() != segmentCount) {
            *error = i18n::tr("Ogg 分段表被截断。");
            return false;
        }
        int payloadSize = 0;
        for (int i = 0; i < laces.size(); ++i) payloadSize += static_cast<unsigned char>(laces.at(i));
        if (!addMetadataBytes(27 + segmentCount + payloadSize, metadata, error)) return false;
        const QByteArray payload = file->read(payloadSize);
        if (payload.size() != payloadSize) {
            *error = i18n::tr("Ogg 页数据被截断。");
            return false;
        }
        int payloadPos = 0;
        for (int i = 0; i < laces.size(); ++i) {
            const int segSize = static_cast<unsigned char>(laces.at(i));
            packet += payload.mid(payloadPos, segSize);
            payloadPos += segSize;
            if (segSize < 255) {
                if (packetIndex == 0) {
                    if (packet.startsWith(QByteArray("\1vorbis", 7)) && packet.size() >= 16) {
                        metadata->format = QStringLiteral("Ogg Vorbis");
                        metadata->fields.insert(QStringLiteral("Format"), metadata->format);
                        metadata->fields.insert(QStringLiteral("Vorbis/Channels"), QString::number(static_cast<unsigned char>(packet.at(11))));
                        metadata->fields.insert(QStringLiteral("Vorbis/SampleRate"), QString::number(readLittleEndian32(packet.constData() + 12)));
                    } else if (packet.startsWith(QByteArray("OpusHead", 8)) && packet.size() >= 16) {
                        metadata->format = QStringLiteral("Ogg Opus");
                        metadata->fields.insert(QStringLiteral("Format"), metadata->format);
                        metadata->fields.insert(QStringLiteral("Opus/Channels"), QString::number(static_cast<unsigned char>(packet.at(9))));
                        metadata->fields.insert(QStringLiteral("Opus/InputSampleRate"), QString::number(readLittleEndian32(packet.constData() + 12)));
                    } else {
                        *error = i18n::tr("不支持的 Ogg 编码；当前支持 Vorbis 和 Opus。");
                        return false;
                    }
                } else if (metadata->format == QStringLiteral("Ogg Vorbis") && packet.startsWith(QByteArray("\3vorbis", 7))) {
                    if (!parseVorbisComment(packet.mid(7), QStringLiteral("Vorbis/"), &values, error)) return false;
                    finalizeValues(values, &metadata->fields);
                    return true;
                } else if (metadata->format == QStringLiteral("Ogg Opus") && packet.startsWith(QByteArray("OpusTags", 8))) {
                    if (!parseVorbisComment(packet.mid(8), QStringLiteral("Opus/"), &values, error)) return false;
                    finalizeValues(values, &metadata->fields);
                    return true;
                }
                packet.clear();
                ++packetIndex;
            }
        }
    }
    *error = i18n::tr("Ogg 文件中缺少 Vorbis Comment 或 OpusTags 包。");
    return false;
}

} // namespace detail

} // namespace mediacompare
