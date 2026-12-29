#include "mediacomparer.h"
#include "mediacomparer_internal.h"
#include "textcodec.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "attachedpictureframe.h"
#include "fileref.h"
#include "flacfile.h"
#include "id3v2header.h"
#include "id3v2tag.h"
#include "infotag.h"
#include "mpegfile.h"
#include "opusfile.h"
#include "tfilestream.h"
#include "tpropertymap.h"
#include "vorbisfile.h"
#include "wavfile.h"
#include "xiphcomment.h"
#include "i18n.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QVector>

#include <algorithm>
#include <cstring>
#include <string>

namespace mediacompare {
namespace detail {

QString fromTagString(const TagLib::String& s)
{
    const std::string utf8 = s.to8Bit(true);
    return QString::fromUtf8(utf8.data(), static_cast<qsizetype>(utf8.size()));
}

void extractId3v2Frames(TagLib::ID3v2::Tag* tag,
                        MediaMetadata* metadata)
{
    if (!tag) return;
    if (const auto* hdr = tag->header()) {
        metadata->fields.insert(QStringLiteral("ID3v2/Version"),
                                i18n::tr("2.%1.%2").arg(hdr->majorVersion()).arg(hdr->revisionNumber()));
        metadata->metadataBytesRead += qMin<qint64>(
            static_cast<qint64>(hdr->completeTagSize()), kMaximumMetadataBytes);
    }

    QMap<QString, QStringList> values;
    for (const auto* frame : tag->frameList()) {
        if (!frame) continue;
        const TagLib::ByteVector fid = frame->frameID();
        const QString id = QString::fromLatin1(fid.data(), static_cast<qsizetype>(fid.size()));
        QString value;
        if (const auto* apic = dynamic_cast<const TagLib::ID3v2::AttachedPictureFrame*>(frame)) {
            const TagLib::ByteVector pic = apic->picture();
            if (!pic.isEmpty()) {
                value = hashDescription(QByteArray(pic.data(), static_cast<qsizetype>(pic.size())));
            } else {
                const TagLib::ByteVector rendered = frame->render();
                value = hashDescription(QByteArray(rendered.data(), static_cast<qsizetype>(rendered.size())));
            }
        } else if (id.startsWith(QLatin1Char('T')) || id == QLatin1String("COMM")
                   || id == QLatin1String("USLT") || id.startsWith(QLatin1Char('W'))) {
            value = fromTagString(frame->toString()).trimmed();
        }
        if (value.isEmpty()) {
            const TagLib::ByteVector rendered = frame->render();
            value = hashDescription(QByteArray(rendered.data(), static_cast<qsizetype>(rendered.size())));
        }
        appendValue(&values, QStringLiteral("ID3v2/") + id, value);
    }
    finalizeValues(values, &metadata->fields);
}

} // namespace detail
} // namespace mediacompare

namespace {

using namespace mediacompare::detail;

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
    metadata->fields.insert(i18n::tr("MP3/音频流大小"), QString::number(audioLen));
    const QString sum = computeSampledStreamChecksum(file, audioStart, audioLen, metadata);
    if (!sum.isEmpty()) {
        metadata->fields.insert(i18n::tr("MP3/音频流校验"), sum);
    }

    if (!file->seek(audioStart)) return;
    const QByteArray probe = file->read(qMin<qint64>(65536, audioLen));
    static const int kBitratesV1L3[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
    static const int kBitratesV2L3[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
    static const int kSampleRates[4][4] = {
        {11025, 12000, 8000, 0},
        {0, 0, 0, 0},
        {22050, 24000, 16000, 0},
        {44100, 48000, 32000, 0}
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
        if (i + frameLen + 2 <= probe.size()) {
            const uchar n0 = static_cast<uchar>(probe.at(i + frameLen));
            const uchar n1 = static_cast<uchar>(probe.at(i + frameLen + 1));
            if (n0 != 0xFF || (n1 & 0xE0) != 0xE0) continue;
        }
        const QString verStr = verBits == 3 ? QStringLiteral("MPEG-1")
            : (verBits == 2 ? QStringLiteral("MPEG-2") : QStringLiteral("MPEG-2.5"));
        const QString layerStr = layerBits == 1 ? QStringLiteral("Layer III")
            : (layerBits == 2 ? QStringLiteral("Layer II") : QStringLiteral("Layer I"));
        const QString chStr = chMode == 3 ? i18n::tr("单声道 (1)") : i18n::tr("立体声 (2)");
        metadata->fields.insert(i18n::tr("MP3/编码"), verStr + QLatin1Char(' ') + layerStr);
        metadata->fields.insert(i18n::tr("MP3/采样率"), QStringLiteral("%1 Hz").arg(sr));
        metadata->fields.insert(i18n::tr("MP3/声道"), chStr);

        const int samplesPerFrame = (layerBits == 3) ? 384 : ((layerBits == 2 || verBits == 3) ? 1152 : 576);
        const int xingOff = (verBits == 3) ? (chMode == 3 ? 21 : 36) : (chMode == 3 ? 13 : 21);
        quint32 vbrFrames = 0;
        quint32 vbrBytes = 0;
        bool isVbrHeader = false;
        if (i + xingOff + 8 <= probe.size()) {
            const char* tagPtr = probe.constData() + i + xingOff;
            const bool isXing = (std::memcmp(tagPtr, "Xing", 4) == 0);
            const bool isInfo = (std::memcmp(tagPtr, "Info", 4) == 0);
            if (isXing || isInfo) {
                const quint32 flags = readBigEndian32(tagPtr + 4);
                int cursor = i + xingOff + 8;
                if ((flags & 0x0001u) && cursor + 4 <= probe.size()) {
                    vbrFrames = readBigEndian32(probe.constData() + cursor);
                    cursor += 4;
                }
                if ((flags & 0x0002u) && cursor + 4 <= probe.size()) {
                    vbrBytes = readBigEndian32(probe.constData() + cursor);
                }
                isVbrHeader = isXing;
            }
        }
        if (vbrFrames == 0 && i + 36 + 18 <= probe.size()
            && std::memcmp(probe.constData() + i + 36, "VBRI", 4) == 0) {
            vbrBytes = readBigEndian32(probe.constData() + i + 36 + 10);
            vbrFrames = readBigEndian32(probe.constData() + i + 36 + 14);
            isVbrHeader = true;
        }

        if (vbrFrames > 0) {
            const quint64 durMs = static_cast<quint64>(
                (static_cast<double>(vbrFrames) * static_cast<double>(samplesPerFrame) * 1000.0)
                / static_cast<double>(sr));
            const quint64 effectiveBytes = vbrBytes > 0 ? static_cast<quint64>(vbrBytes)
                                                        : static_cast<quint64>(audioLen);
            const int avgKbps = durMs > 0
                ? qMax(1, qRound((static_cast<double>(effectiveBytes) * 8.0) / static_cast<double>(durMs)))
                : bitrateKbps;
            metadata->fields.insert(i18n::tr("MP3/码率"),
                                    isVbrHeader ? QStringLiteral("%1 kbps (VBR)").arg(avgKbps)
                                                : QStringLiteral("%1 kbps").arg(avgKbps));
            if (durMs > 0) {
                metadata->fields.insert(i18n::tr("MP3/时长"), formatDurationMs(durMs));
            }
        } else {
            metadata->fields.insert(i18n::tr("MP3/码率"), QStringLiteral("%1 kbps").arg(bitrateKbps));
            const quint64 durMs = static_cast<quint64>(
                (static_cast<double>(audioLen) * 8.0) / static_cast<double>(bitrateKbps));
            if (durMs > 0) {
                metadata->fields.insert(i18n::tr("MP3/时长"), formatDurationMs(durMs));
            }
        }
        break;
    }
}

void parseId3v1Tail(const QByteArray& tag, mediacompare::MediaMetadata* metadata)
{
    if (tag.size() != 128 || tag.left(3) != QByteArray("TAG", 3)) {
        return;
    }
    // Preserve GBK/GB18030 legacy encoding and distinguish empty ID3v1 fields from absent tags.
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
        if (header.size() < 10) {
            *error = i18n::tr("ID3v2 标签头被截断。");
            return false;
        }
        const int majorVersion = static_cast<unsigned char>(header.at(3));
        if (majorVersion < 2 || majorVersion > 4) {
            *error = i18n::tr("不支持的 ID3v2 版本：%1。").arg(majorVersion);
            return false;
        }
        quint32 tagSize = 0;
        if (!readSynchsafe32(header.constData() + 6, &tagSize)) {
            *error = i18n::tr("ID3v2 标签大小无效。");
            return false;
        }
        if (tagSize > static_cast<quint32>(kMaximumMetadataBytes - 10)) {
            *error = i18n::tr("ID3v2 元数据超过 64 MiB 安全上限。");
            return false;
        }
        if (static_cast<qint64>(10ll + tagSize) > metadata->fileSize) {
            *error = i18n::tr("ID3v2 标签被截断。");
            return false;
        }
        audioStart = 10ll + static_cast<qint64>(tagSize);
    }

    const std::wstring wpath = toWin32LongPath(metadata->path);
    TagLib::FileStream stream(wpath.c_str(), true);
    if (stream.isOpen()) {
        TagLib::MPEG::File mp3(&stream, false);
        if (mp3.isValid() && mp3.hasID3v2Tag()) {
            extractId3v2Frames(mp3.ID3v2Tag(false), metadata);
        }
    }

    qint64 audioEnd = metadata->fileSize;
    if (metadata->fileSize >= 128 && file->seek(metadata->fileSize - 128)) {
        const QByteArray tail = file->read(128);
        if (tail.size() == 128 && tail.left(3) == QByteArray("TAG", 3)) {
            parseId3v1Tail(tail, metadata);
            audioEnd = metadata->fileSize - 128;
        }
    }
    parseMp3AudioStream(file, audioStart, audioEnd, metadata);
    return true;
}

bool parseFlacTagLib(mediacompare::MediaMetadata* metadata, QString* error)
{
    const std::wstring wpath = toWin32LongPath(metadata->path);
    TagLib::FileStream stream(wpath.c_str(), true);
    if (!stream.isOpen()) {
        *error = i18n::tr("无法打开 FLAC 文件。");
        return false;
    }
    TagLib::FLAC::File flac(&stream, true);
    if (!flac.isValid()) {
        *error = i18n::tr("FLAC 文件头无效或被截断。");
        return false;
    }

    metadata->format = QStringLiteral("FLAC");
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    qint64 metaBytes = 42; // magic + STREAMINFO

    if (const auto* props = flac.audioProperties()) {
        metadata->fields.insert(QStringLiteral("FLAC/SampleRate"),
                                QString::number(props->sampleRate()));
        metadata->fields.insert(QStringLiteral("FLAC/Channels"),
                                QString::number(props->channels()));
        metadata->fields.insert(QStringLiteral("FLAC/BitsPerSample"),
                                QString::number(props->bitsPerSample()));
        if (props->sampleFrames() > 0) {
            metadata->fields.insert(QStringLiteral("FLAC/TotalSamples"),
                                    QString::number(static_cast<quint64>(props->sampleFrames())));
        }
        const TagLib::ByteVector sig = props->signature();
        if (!sig.isEmpty()) {
            metadata->fields.insert(QStringLiteral("FLAC/AudioMD5"),
                                    QString::fromLatin1(QByteArray(sig.data(), static_cast<qsizetype>(sig.size())).toHex()));
        }
    }

    QMap<QString, QStringList> values;
    if (flac.hasXiphComment()) {
        if (auto* xiph = flac.xiphComment(false)) {
            const QString vendor = fromTagString(xiph->vendorID());
            if (!vendor.isEmpty()) {
                appendValue(&values, QStringLiteral("FLAC/Vendor"), vendor);
                metaBytes += vendor.toUtf8().size() + 8;
            }
            for (const auto& entry : xiph->fieldListMap()) {
                const QString key = fromTagString(entry.first).trimmed().toUpper();
                for (const auto& val : entry.second) {
                    const QString qv = fromTagString(val);
                    appendValue(&values, QStringLiteral("FLAC/") + key, qv);
                    metaBytes += key.toUtf8().size() + qv.toUtf8().size() + 5;
                }
            }
        }
    }
    if (flac.hasID3v2Tag()) {
        extractId3v2Frames(flac.ID3v2Tag(false), metadata);
    }
    for (auto* pic : flac.pictureList()) {
        if (!pic || pic->data().isEmpty()) continue;
        const QByteArray bytes(pic->data().data(), static_cast<qsizetype>(pic->data().size()));
        appendValue(&values, QStringLiteral("FLAC/Picture"), hashDescription(bytes));
        metaBytes += bytes.size();
    }
    finalizeValues(values, &metadata->fields);
    metadata->metadataBytesRead = qMin(metaBytes, qMax<qint64>(0, metadata->fileSize - 1));
    return true;
}

bool parseGenericTagLib(mediacompare::MediaMetadata* metadata, QString* error)
{
    const QString ext = QFileInfo(metadata->path).suffix().toLower();
    // Only route genuinely additional TagLib-supported formats here; malformed
    // files with extensions already rejected by magic checks must fail cleanly.
    static const QSet<QString> kExtraTagLibExts = {
        QStringLiteral("wma"), QStringLiteral("asf"),
        QStringLiteral("aif"), QStringLiteral("aiff"), QStringLiteral("aifc"),
        QStringLiteral("ape"), QStringLiteral("wv"), QStringLiteral("mpc"),
        QStringLiteral("spx"), QStringLiteral("oga")
    };
    if (!kExtraTagLibExts.contains(ext)) {
        return false;
    }

    const std::wstring wpath = toWin32LongPath(metadata->path);
    TagLib::FileStream stream(wpath.c_str(), true);
    if (!stream.isOpen()) return false;

    TagLib::FileRef ref(&stream, true);
    if (ref.isNull() || !ref.file() || !ref.file()->isValid()) {
        return false;
    }
    const auto* props = ref.audioProperties();
    const auto* tag = ref.tag();
    const bool hasProps = props && (props->sampleRate() > 0 || props->channels() > 0 || props->lengthInMilliseconds() > 0);
    const bool hasTag = tag && (!tag->isEmpty() || !tag->properties().isEmpty());
    if (!hasProps && !hasTag) {
        return false;
    }

    metadata->format = ext.toUpper();
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    qint64 metaBytes = 128;

    if (props) {
        if (props->sampleRate() > 0) {
            metadata->fields.insert(QStringLiteral("Audio/SampleRate"),
                                    QString::number(props->sampleRate()));
        }
        if (props->channels() > 0) {
            metadata->fields.insert(QStringLiteral("Audio/Channels"),
                                    QString::number(props->channels()));
        }
        if (props->bitrate() > 0) {
            metadata->fields.insert(QStringLiteral("Audio/Bitrate"),
                                    QStringLiteral("%1 kbps").arg(props->bitrate()));
        }
        if (props->lengthInMilliseconds() > 0) {
            metadata->fields.insert(QStringLiteral("Audio/Duration"),
                                    formatDurationMs(static_cast<quint64>(props->lengthInMilliseconds())));
        }
    }

    QMap<QString, QStringList> values;
    if (tag) {
        for (const auto& entry : tag->properties()) {
            const QString key = fromTagString(entry.first).trimmed().toUpper();
            for (const auto& val : entry.second) {
                const QString qv = fromTagString(val);
                appendValue(&values, QStringLiteral("Tag/") + key, qv);
                metaBytes += key.toUtf8().size() + qv.toUtf8().size() + 4;
            }
        }
        const auto pics = tag->complexProperties("PICTURE");
        for (const auto& map : pics) {
            auto it = map.find("data");
            if (it == map.end()) continue;
            const TagLib::ByteVector raw = it->second.toByteVector();
            if (raw.isEmpty()) continue;
            appendValue(&values, QStringLiteral("Tag/Picture"),
                        hashDescription(QByteArray(raw.data(), static_cast<qsizetype>(raw.size()))));
            metaBytes += static_cast<qint64>(raw.size());
        }
    }
    finalizeValues(values, &metadata->fields);
    metadata->metadataBytesRead = qMin(metaBytes, metadata->fileSize);
    Q_UNUSED(error);
    return true;
}

bool readMetadata(const QString& path,
                  mediacompare::MediaMetadata* metadata,
                  mediacompare::CancelCallback shouldCancel,
                  QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = i18n::tr("无法打开媒体文件：") + file.errorString();
        return false;
    }
    metadata->path = path;
    metadata->fileSize = file.size();
    if (metadata->fileSize < 0) {
        *error = i18n::tr("无法读取媒体文件大小。");
        return false;
    }
    if (shouldCancel && shouldCancel()) {
        return false;
    }
    const QByteArray header = file.read(12);
    metadata->metadataBytesRead = header.size();
    if (header.left(4) == QByteArray("fLaC", 4)) {
        return parseFlacTagLib(metadata, error);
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
        metadata->metadataBytesRead = qMin(header.size(), 10);
        return parseMp3(&file, header.left(10), metadata, error);
    }
    if (parseGenericTagLib(metadata, error)) {
        return true;
    }
    *error = i18n::tr("不支持的媒体格式；当前支持 MP3、FLAC、WAV/RF64、Ogg Vorbis/Opus、MP4/M4A/MOV、MKV、WMA/ASF、AIFF、APE 与 WavPack。");
    return false;
}

} // namespace

namespace mediacompare {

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

} // namespace mediacompare
