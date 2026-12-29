#include "mediacomparer_internal.h"
#include "i18n.h"

#include <QCryptographicHash>
#include <QtMath>

#include <cmath>
#include <cstring>

namespace mediacompare {
namespace detail {

namespace {

struct Mp4Atom {
    QByteArray type;
    qint64 payloadPosition = 0;
    qint64 endPosition = 0;
};

struct Mp4TrackInfo {
    QString handlerType; // "vide", "soun", "subt"
    quint32 trackTimescale = 0;
    quint64 trackDuration = 0;
    int displayWidth = 0;
    int displayHeight = 0;
    int rotationDeg = 0;
    QString codecFourcc;
    int codedWidth = 0;
    int codedHeight = 0;
    int audioChannels = 0;
    int audioSampleRate = 0;
    quint64 sampleCount = 0;
    quint64 totalBytes = 0;
};

bool readMp4Atom(QFile* file,
                 qint64 position,
                 qint64 parentEnd,
                 MediaMetadata* metadata,
                 Mp4Atom* atom,
                 QString* error)
{
    if (position < 0 || parentEnd < position || parentEnd - position < 8) {
        *error = i18n::tr("MP4 atom 头被截断。");
        return false;
    }
    if (!file->seek(position)) {
        *error = i18n::tr("无法定位 MP4 atom。");
        return false;
    }
    const QByteArray header = file->read(8);
    if (header.size() != 8) {
        *error = i18n::tr("MP4 atom 头读取不完整。");
        return false;
    }
    if (!addMetadataBytes(8, metadata, error)) {
        return false;
    }
    quint64 atomSize = readBigEndian32(header.constData());
    qint64 headerSize = 8;
    if (atomSize == 1) {
        if (parentEnd - position < 16) {
            *error = i18n::tr("MP4 64 位扩展 atom 头被截断。");
            return false;
        }
        const QByteArray extended = file->read(8);
        if (extended.size() != 8 || !addMetadataBytes(8, metadata, error)) {
            if (error->isEmpty()) *error = i18n::tr("MP4 64 位扩展 atom 头读取不完整。");
            return false;
        }
        atomSize = readBigEndian64(extended.constData());
        headerSize = 16;
    } else if (atomSize == 0) {
        atomSize = static_cast<quint64>(parentEnd - position);
    }
    if (atomSize < static_cast<quint64>(headerSize)
        || atomSize > static_cast<quint64>(parentEnd - position)) {
        *error = i18n::tr("MP4 atom 大小超出父容器边界：")
            + QString::fromLatin1(header.mid(4, 4).toHex());
        return false;
    }
    atom->type = header.mid(4, 4);
    atom->payloadPosition = position + headerSize;
    atom->endPosition = position + static_cast<qint64>(atomSize);
    return true;
}

QString translateBrand(const QByteArray& raw)
{
    const QString s = QString::fromLatin1(raw).trimmed();
    if (s == QLatin1String("isom")) return i18n::tr("ISO 基础媒体 (isom)");
    if (s == QLatin1String("iso2")) return i18n::tr("ISO 基础媒体 v2 (iso2)");
    if (s == QLatin1String("mp41")) return i18n::tr("MP4 v1 (mp41)");
    if (s == QLatin1String("mp42")) return i18n::tr("MP4 v2 (mp42)");
    if (s == QLatin1String("M4A")) return i18n::tr("Apple M4A (M4A)");
    if (s == QLatin1String("M4V")) return i18n::tr("Apple M4V (M4V)");
    if (s == QLatin1String("qt")) return i18n::tr("QuickTime MOV (qt)");
    if (s == QLatin1String("avc1")) return i18n::tr("H.264 / AVC (avc1)");
    return s;
}

QString translateFourcc(const QString& fourcc)
{
    const QString c = fourcc.trimmed();
    const QString l = c.toLower();
    if (l == QLatin1String("avc1") || l == QLatin1String("avc3")) return i18n::tr("H.264 / AVC (%1)").arg(c);
    if (l == QLatin1String("hvc1") || l == QLatin1String("hev1")) return i18n::tr("H.265 / HEVC (%1)").arg(c);
    if (l == QLatin1String("mp4v")) return i18n::tr("MPEG-4 视频 (%1)").arg(c);
    if (l == QLatin1String("vp09")) return i18n::tr("VP9 (%1)").arg(c);
    if (l == QLatin1String("av01")) return i18n::tr("AV1 (%1)").arg(c);
    if (l == QLatin1String("mp4a")) return i18n::tr("AAC (%1)").arg(c);
    if (l == QLatin1String("opus")) return i18n::tr("Opus (%1)").arg(c);
    if (l == QLatin1String("alac")) return i18n::tr("Apple 无损 ALAC (%1)").arg(c);
    if (l == QLatin1String("flac")) return i18n::tr("FLAC 无损 (%1)").arg(c);
    if (l == QLatin1String("ac-3")) return i18n::tr("Dolby AC-3 (%1)").arg(c);
    if (l == QLatin1String("ec-3")) return i18n::tr("Dolby E-AC-3 (%1)").arg(c);
    if (l == QLatin1String("lpcm") || l == QLatin1String("sowt") || l == QLatin1String("twos")) {
        return i18n::tr("PCM 未压缩音频 (%1)").arg(c);
    }
    return c;
}

QString readTagName(const QByteArray& type)
{
    if (type == QByteArray::fromHex("a96e616d")) return QStringLiteral("MP4/Title");
    if (type == QByteArray::fromHex("a9415254")) return QStringLiteral("MP4/Artist");
    if (type == QByteArray("aART", 4)) return QStringLiteral("MP4/AlbumArtist");
    if (type == QByteArray::fromHex("a9616c62")) return QStringLiteral("MP4/Album");
    if (type == QByteArray::fromHex("a9646179")) return QStringLiteral("MP4/Date");
    if (type == QByteArray::fromHex("a967656e")) return QStringLiteral("MP4/Genre");
    if (type == QByteArray("gnre", 4)) return QStringLiteral("MP4/Genre");
    if (type == QByteArray::fromHex("a9636d74")) return QStringLiteral("MP4/Comment");
    if (type == QByteArray::fromHex("a9777274")) return QStringLiteral("MP4/Composer");
    if (type == QByteArray::fromHex("a9746f6f")) return i18n::tr("MP4/编码工具");
    if (type == QByteArray::fromHex("a96c7972")) return i18n::tr("MP4/歌词");
    if (type == QByteArray::fromHex("a9677270")) return i18n::tr("MP4/分组");
    if (type == QByteArray("desc", 4)) return i18n::tr("MP4/描述");
    if (type == QByteArray("cprt", 4)) return i18n::tr("MP4/版权");
    if (type == QByteArray("trkn", 4)) return QStringLiteral("MP4/Track");
    if (type == QByteArray("disk", 4)) return QStringLiteral("MP4/Disc");
    if (type == QByteArray("covr", 4)) return QStringLiteral("MP4/Cover");
    if (type == QByteArray("cpil", 4)) return QStringLiteral("MP4/Compilation");
    if (type == QByteArray("tmpo", 4)) return QStringLiteral("MP4/BPM");
    if (type == QByteArray("----", 4)) return i18n::tr("MP4/扩展标签");
    return i18n::tr("MP4/自定义标签(%1)").arg(QString::fromLatin1(type.toHex()));
}

QString mp4Value(const QByteArray& tag, quint32 dataType, const QByteArray& data)
{
    if ((tag == QByteArray("trkn", 4) || tag == QByteArray("disk", 4)) && data.size() >= 6) {
        const quint16 current = (static_cast<quint16>(static_cast<unsigned char>(data.at(2))) << 8)
            | static_cast<unsigned char>(data.at(3));
        const quint16 total = (static_cast<quint16>(static_cast<unsigned char>(data.at(4))) << 8)
            | static_cast<unsigned char>(data.at(5));
        return total == 0 ? QString::number(current)
                          : QStringLiteral("%1/%2").arg(current).arg(total);
    }
    if (tag == QByteArray("gnre", 4) && data.size() >= 2) {
        const int idx = ((static_cast<int>(static_cast<unsigned char>(data.at(0))) << 8)
            | static_cast<int>(static_cast<unsigned char>(data.at(1)))) - 1;
        return id3v1GenreName(idx);
    }
    if (tag == QByteArray("covr", 4)) {
        return hashDescription(data);
    }
    if (dataType == 1) return QString::fromUtf8(data).trimmed();
    if (dataType == 2) return decodeUtf16(data, true).trimmed();
    if (dataType == 21 || dataType == 22 || dataType == 0) {
        if (data.size() == 1) return QString::number(static_cast<unsigned char>(data.at(0)));
        if (data.size() == 2) {
            return QString::number((static_cast<quint16>(static_cast<unsigned char>(data.at(0))) << 8)
                                   | static_cast<unsigned char>(data.at(1)));
        }
        if (data.size() == 4) return QString::number(readBigEndian32(data.constData()));
        if (data.size() == 8) return QString::number(readBigEndian64(data.constData()));
    }
    return hashDescription(data);
}

bool parseMp4Tag(const QByteArray& tagType,
                 const QByteArray& payload,
                 QMap<QString, QStringList>* values,
                 QString* error)
{
    int position = 0;
    QString mean;
    QString name;
    QVector<QPair<quint32, QByteArray>> dataValues;
    while (position + 8 <= payload.size()) {
        quint64 size = readBigEndian32(payload.constData() + position);
        int headerSize = 8;
        const QByteArray childType = payload.mid(position + 4, 4);
        if (size == 1 && position + 16 <= payload.size()) {
            size = readBigEndian64(payload.constData() + position + 8);
            headerSize = 16;
        } else if (size == 0) {
            size = static_cast<quint64>(payload.size() - position);
        }
        if (size < static_cast<quint64>(headerSize)
            || size > static_cast<quint64>(payload.size() - position)) {
            *error = i18n::tr("MP4 标签子 atom 大小无效。");
            return false;
        }
        const QByteArray child = payload.mid(position + headerSize,
                                             static_cast<int>(size) - headerSize);
        if (childType == QByteArray("data", 4)) {
            if (child.size() < 8) {
                *error = i18n::tr("MP4 data atom 被截断。");
                return false;
            }
            dataValues.append(qMakePair(readBigEndian32(child.constData()), child.mid(8)));
        } else if ((childType == QByteArray("mean", 4) || childType == QByteArray("name", 4))
                   && child.size() >= 4) {
            const QString v = QString::fromUtf8(child.mid(4)).trimmed();
            if (childType == QByteArray("mean", 4)) mean = v;
            else name = v;
        }
        position += static_cast<int>(size);
    }
    QString key = readTagName(tagType);
    if (tagType == QByteArray("----", 4) && (!mean.isEmpty() || !name.isEmpty())) {
        key = QStringLiteral("MP4/Freeform/") + mean + QLatin1Char('/') + name;
    }
    for (const auto& dv : dataValues) {
        appendValue(values, key, mp4Value(tagType, dv.first, dv.second));
    }
    if (dataValues.isEmpty()) {
        appendValue(values, key, hashDescription(payload));
    }
    return true;
}

bool parseMp4Ilst(QFile* file,
                  qint64 start,
                  qint64 end,
                  MediaMetadata* metadata,
                  QMap<QString, QStringList>* values,
                  QString* error)
{
    qint64 position = start;
    while (position < end) {
        Mp4Atom tag;
        if (!readMp4Atom(file, position, end, metadata, &tag, error)) {
            return false;
        }
        const qint64 length = tag.endPosition - tag.payloadPosition;
        if (length > kMaximumMetadataBytes || !addMetadataBytes(length, metadata, error)) {
            if (error->isEmpty()) *error = i18n::tr("MP4 标签大小超过 64 MiB 安全上限。");
            return false;
        }
        if (!file->seek(tag.payloadPosition)) {
            *error = i18n::tr("无法定位 MP4 标签数据。");
            return false;
        }
        const QByteArray payload = file->read(length);
        if (payload.size() != length) {
            *error = i18n::tr("MP4 标签数据被截断。");
            return false;
        }
        if (!parseMp4Tag(tag.type, payload, values, error)) {
            return false;
        }
        position = tag.endPosition;
    }
    return true;
}

void parseMvhdPayload(const QByteArray& buf, MediaMetadata* metadata)
{
    if (buf.size() < 24) return;
    const uchar version = static_cast<uchar>(buf.at(0));
    quint32 timescale = 0;
    quint64 duration = 0;
    if (version == 0 && buf.size() >= 20) {
        timescale = readBigEndian32(buf.constData() + 12);
        duration = readBigEndian32(buf.constData() + 16);
    } else if (version == 1 && buf.size() >= 32) {
        timescale = readBigEndian32(buf.constData() + 20);
        duration = readBigEndian64(buf.constData() + 24);
    }
    if (timescale > 0 && duration > 0 && duration != ~0ull) {
        const quint64 sec = duration / timescale;
        const quint64 rem = duration % timescale;
        if (sec <= (~0ull / 1000ull) - 1ull) {
            const quint64 ms = sec * 1000ull + (rem * 1000ull) / timescale;
            metadata->fields.insert(i18n::tr("MP4/总时长"), formatDurationMs(ms));
        }
    }
}

void parseTkhdPayload(const QByteArray& buf, Mp4TrackInfo* track)
{
    if (buf.size() < 84) return;
    const uchar version = static_cast<uchar>(buf.at(0));
    const int matrixOff = (version == 1) ? 52 : 40;
    if (buf.size() < matrixOff + 44) return;
    const qint32 a = static_cast<qint32>(readBigEndian32(buf.constData() + matrixOff));
    const qint32 b = static_cast<qint32>(readBigEndian32(buf.constData() + matrixOff + 4));
    const double angle = std::atan2(static_cast<double>(b), static_cast<double>(a)) * (180.0 / M_PI);
    int deg = (qRound(angle / 90.0) * 90) % 360;
    if (deg < 0) deg += 360;
    track->rotationDeg = deg;
    track->displayWidth = static_cast<int>(readBigEndian32(buf.constData() + matrixOff + 36) >> 16);
    track->displayHeight = static_cast<int>(readBigEndian32(buf.constData() + matrixOff + 40) >> 16);
}

void parseMdhdPayload(const QByteArray& buf, Mp4TrackInfo* track)
{
    if (buf.size() < 20) return;
    const uchar version = static_cast<uchar>(buf.at(0));
    if (version == 0 && buf.size() >= 20) {
        track->trackTimescale = readBigEndian32(buf.constData() + 12);
        track->trackDuration = readBigEndian32(buf.constData() + 16);
    } else if (version == 1 && buf.size() >= 32) {
        track->trackTimescale = readBigEndian32(buf.constData() + 20);
        track->trackDuration = readBigEndian64(buf.constData() + 24);
    }
}

void parseStsdPayload(const QByteArray& buf, Mp4TrackInfo* track)
{
    if (buf.size() < 16) return;
    const quint32 entryCount = readBigEndian32(buf.constData() + 4);
    if (entryCount == 0) return;
    const quint32 entrySize = readBigEndian32(buf.constData() + 8);
    if (entrySize < 8 || static_cast<quint64>(entrySize) > static_cast<quint64>(buf.size() - 8)) return;
    track->codecFourcc = QString::fromLatin1(buf.mid(12, 4));
    if (track->handlerType == QLatin1String("vide") && entrySize >= 36) {
        const int w = (static_cast<int>(static_cast<uchar>(buf.at(8 + 32))) << 8)
            | static_cast<int>(static_cast<uchar>(buf.at(8 + 33)));
        const int h = (static_cast<int>(static_cast<uchar>(buf.at(8 + 34))) << 8)
            | static_cast<int>(static_cast<uchar>(buf.at(8 + 35)));
        if (w > 0 && h > 0) {
            track->codedWidth = w;
            track->codedHeight = h;
        }
    } else if (track->handlerType == QLatin1String("soun") && entrySize >= 36) {
        const int ch = (static_cast<int>(static_cast<uchar>(buf.at(8 + 24))) << 8)
            | static_cast<int>(static_cast<uchar>(buf.at(8 + 25)));
        const quint32 srFixed = readBigEndian32(buf.constData() + 8 + 32);
        const int sr = static_cast<int>(srFixed >> 16);
        if (ch > 0) track->audioChannels = ch;
        if (sr > 0) track->audioSampleRate = sr;
    }
}

void parseSttsPayload(const QByteArray& buf, Mp4TrackInfo* track)
{
    if (buf.size() < 8) return;
    const quint32 count = qMin(readBigEndian32(buf.constData() + 4), 200000u);
    quint64 samples = 0;
    for (quint32 i = 0; i < count && static_cast<int>(8 + (i + 1) * 8) <= buf.size(); ++i) {
        samples += readBigEndian32(buf.constData() + 8 + static_cast<int>(i * 8));
    }
    track->sampleCount = samples;
}

void parseStszPayload(const QByteArray& buf, Mp4TrackInfo* track)
{
    if (buf.size() < 12) return;
    const quint32 fixedSize = readBigEndian32(buf.constData() + 4);
    const quint32 count = readBigEndian32(buf.constData() + 8);
    if (fixedSize > 0) {
        track->totalBytes = static_cast<quint64>(fixedSize) * count;
        return;
    }
    const quint32 capped = qMin(count, 1000000u);
    quint64 sum = 0;
    for (quint32 i = 0; i < capped && static_cast<int>(12 + (i + 1) * 4) <= buf.size(); ++i) {
        sum += readBigEndian32(buf.constData() + 12 + static_cast<int>(i * 4));
    }
    track->totalBytes = sum;
}

bool readBoundedAtomPayload(QFile* file,
                            const Mp4Atom& atom,
                            qint64 maxLen,
                            MediaMetadata* metadata,
                            QByteArray* out,
                            QString* error)
{
    const qint64 len = atom.endPosition - atom.payloadPosition;
    if (len < 0 || len > maxLen) {
        out->clear();
        return true;
    }
    if (!addMetadataBytes(len, metadata, error) || !file->seek(atom.payloadPosition)) {
        if (error->isEmpty()) *error = i18n::tr("无法定位 MP4 子 atom。");
        return false;
    }
    *out = file->read(len);
    return true;
}

bool parseMp4Track(QFile* file,
                   qint64 start,
                   qint64 end,
                   MediaMetadata* metadata,
                   Mp4TrackInfo* track,
                   QString* error,
                   int depth = 0)
{
    if (depth > 16) return true;
    qint64 position = start;
    while (position < end) {
        Mp4Atom atom;
        if (!readMp4Atom(file, position, end, metadata, &atom, error)) {
            return false;
        }
        if (atom.type == QByteArray("mdia", 4)
            || atom.type == QByteArray("minf", 4)
            || atom.type == QByteArray("stbl", 4)) {
            if (!parseMp4Track(file, atom.payloadPosition, atom.endPosition,
                               metadata, track, error, depth + 1)) {
                return false;
            }
        } else if (atom.type == QByteArray("tkhd", 4)) {
            QByteArray buf;
            if (!readBoundedAtomPayload(file, atom, 1024, metadata, &buf, error)) return false;
            parseTkhdPayload(buf, track);
        } else if (atom.type == QByteArray("mdhd", 4)) {
            QByteArray buf;
            if (!readBoundedAtomPayload(file, atom, 1024, metadata, &buf, error)) return false;
            parseMdhdPayload(buf, track);
        } else if (atom.type == QByteArray("hdlr", 4)) {
            QByteArray buf;
            if (!readBoundedAtomPayload(file, atom, 4096, metadata, &buf, error)) return false;
            if (buf.size() >= 12) {
                const QString h = QString::fromLatin1(buf.mid(8, 4));
                if (h == QLatin1String("vide") || h == QLatin1String("soun")
                    || h == QLatin1String("text") || h == QLatin1String("subt")
                    || h == QLatin1String("sbtl") || track->handlerType.isEmpty()) {
                    track->handlerType = h;
                }
            }
        } else if (atom.type == QByteArray("stsd", 4)) {
            QByteArray buf;
            if (!readBoundedAtomPayload(file, atom, 64 * 1024, metadata, &buf, error)) return false;
            parseStsdPayload(buf, track);
        } else if (atom.type == QByteArray("stts", 4)) {
            QByteArray buf;
            if (!readBoundedAtomPayload(file, atom, 2 * 1024 * 1024, metadata, &buf, error)) return false;
            parseSttsPayload(buf, track);
        } else if (atom.type == QByteArray("stsz", 4)) {
            QByteArray buf;
            if (!readBoundedAtomPayload(file, atom, 8 * 1024 * 1024, metadata, &buf, error)) return false;
            parseStszPayload(buf, track);
        }
        position = atom.endPosition;
    }
    return true;
}

bool parseMp4Container(QFile* file,
                       qint64 start,
                       qint64 end,
                       bool fullBox,
                       MediaMetadata* metadata,
                       QMap<QString, QStringList>* values,
                       QVector<Mp4TrackInfo>* tracks,
                       QString* error,
                       int depth = 0)
{
    if (depth > 32) {
        *error = i18n::tr("MP4 容器嵌套层级超过安全上限。");
        return false;
    }
    qint64 position = start;
    if (fullBox) {
        if (end - position < 4 || !file->seek(position)
            || file->read(4).size() != 4 || !addMetadataBytes(4, metadata, error)) {
            if (error->isEmpty()) *error = i18n::tr("MP4 meta atom 被截断。");
            return false;
        }
        position += 4;
    }
    while (position < end) {
        Mp4Atom atom;
        if (!readMp4Atom(file, position, end, metadata, &atom, error)) {
            return false;
        }
        if (atom.type == QByteArray("ilst", 4)) {
            if (!parseMp4Ilst(file, atom.payloadPosition, atom.endPosition,
                              metadata, values, error)) {
                return false;
            }
        } else if (atom.type == QByteArray("mvhd", 4)) {
            QByteArray buf;
            if (!readBoundedAtomPayload(file, atom, 1024, metadata, &buf, error)) return false;
            parseMvhdPayload(buf, metadata);
        } else if (atom.type == QByteArray("trak", 4) && tracks) {
            Mp4TrackInfo trk;
            if (!parseMp4Track(file, atom.payloadPosition, atom.endPosition,
                               metadata, &trk, error)) {
                return false;
            }
            tracks->append(trk);
        } else if (atom.type == QByteArray("udta", 4)
                   || atom.type == QByteArray("meta", 4)) {
            if (!parseMp4Container(file, atom.payloadPosition, atom.endPosition,
                                   atom.type == QByteArray("meta", 4),
                                   metadata, values, nullptr, error, depth + 1)) {
                return false;
            }
        }
        position = atom.endPosition;
    }
    return true;
}

} // namespace

bool parseMp4(QFile* file,
              MediaMetadata* metadata,
              CancelCallback shouldCancel,
              QString* error)
{
    metadata->format = QStringLiteral("MP4/M4A");
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    metadata->metadataBytesRead = 0;
    QMap<QString, QStringList> values;
    QVector<Mp4TrackInfo> tracks;
    bool foundFtyp = false;
    bool foundMoov = false;
    qint64 mdatTotalBytes = 0;
    qint64 firstMdatStart = -1;
    qint64 firstMdatLen = 0;
    qint64 position = 0;
    while (position < metadata->fileSize) {
        if (shouldCancel && shouldCancel()) {
            return false;
        }
        Mp4Atom atom;
        if (!readMp4Atom(file, position, metadata->fileSize, metadata, &atom, error)) {
            return false;
        }
        if (atom.type == QByteArray("ftyp", 4)) {
            const qint64 length = atom.endPosition - atom.payloadPosition;
            if (length < 8 || length > kMaximumMetadataBytes || !addMetadataBytes(length, metadata, error)) {
                if (error->isEmpty()) *error = i18n::tr("MP4 ftyp atom 无效或超过 64 MiB 安全上限。");
                return false;
            }
            if (!file->seek(atom.payloadPosition)) {
                *error = i18n::tr("无法定位 MP4 ftyp atom。");
                return false;
            }
            const QByteArray payload = file->read(length);
            if (payload.size() != length) {
                *error = i18n::tr("MP4 ftyp atom 被截断。");
                return false;
            }
            const QByteArray major = payload.left(4);
            if (major == QByteArray("qt  ", 4)) {
                metadata->format = QStringLiteral("MOV");
                metadata->fields.insert(QStringLiteral("Format"), metadata->format);
            }
            metadata->fields.insert(QStringLiteral("MP4/MajorBrand"), translateBrand(major));
            metadata->fields.insert(QStringLiteral("MP4/MinorVersion"),
                                    QString::number(readBigEndian32(payload.constData() + 4)));
            QStringList brands;
            for (int i = 8; i + 4 <= payload.size(); i += 4) {
                brands.append(translateBrand(payload.mid(i, 4)));
            }
            metadata->fields.insert(QStringLiteral("MP4/CompatibleBrands"),
                                    brands.join(QStringLiteral(" | ")));
            foundFtyp = true;
        } else if (atom.type == QByteArray("moov", 4)) {
            if (!parseMp4Container(file, atom.payloadPosition, atom.endPosition,
                                   false, metadata, &values, &tracks, error)) {
                return false;
            }
            foundMoov = true;
        } else if (atom.type == QByteArray("mdat", 4)) {
            const qint64 len = atom.endPosition - atom.payloadPosition;
            if (len > 0) {
                mdatTotalBytes += len;
                if (firstMdatStart < 0) {
                    firstMdatStart = atom.payloadPosition;
                    firstMdatLen = len;
                }
            }
        }
        position = atom.endPosition;
    }
    if (!foundMoov || (!foundFtyp && !file->fileName().endsWith(QLatin1String(".mov"), Qt::CaseInsensitive))) {
        *error = i18n::tr("MP4/M4A 文件缺少 ftyp 或 moov atom。");
        return false;
    }
    if (!foundFtyp && foundMoov) {
        metadata->format = QStringLiteral("MOV");
        metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    }

    int videoIdx = 0;
    int audioIdx = 0;
    for (const Mp4TrackInfo& trk : tracks) {
        const double durSec = (trk.trackTimescale > 0 && trk.trackDuration > 0)
            ? (static_cast<double>(trk.trackDuration) / static_cast<double>(trk.trackTimescale))
            : 0.0;
        if (trk.handlerType == QLatin1String("vide")) {
            ++videoIdx;
            const QString pfx = videoIdx == 1
                ? i18n::tr("MP4/视频/")
                : i18n::tr("MP4/视频#%1/").arg(videoIdx);
            if (!trk.codecFourcc.isEmpty()) {
                metadata->fields.insert(pfx + i18n::tr("编码"), translateFourcc(trk.codecFourcc));
            }
            const int w = trk.codedWidth > 0 ? trk.codedWidth : trk.displayWidth;
            const int h = trk.codedHeight > 0 ? trk.codedHeight : trk.displayHeight;
            if (w > 0 && h > 0) {
                metadata->fields.insert(pfx + i18n::tr("分辨率"), QStringLiteral("%1×%2").arg(w).arg(h));
            }
            metadata->fields.insert(pfx + i18n::tr("旋转角度"), QStringLiteral("%1°").arg(trk.rotationDeg));
            if (durSec > 0.0) {
                metadata->fields.insert(pfx + i18n::tr("时长"),
                                        formatDurationMs(static_cast<quint64>(durSec * 1000.0)));
                if (trk.sampleCount > 0) {
                    metadata->fields.insert(pfx + i18n::tr("帧率"),
                                            QStringLiteral("%1 fps").arg(trk.sampleCount / durSec, 0, 'f', 2));
                }
                if (trk.totalBytes > 0) {
                    const double kbps = (static_cast<double>(trk.totalBytes) * 8.0) / (durSec * 1000.0);
                    metadata->fields.insert(pfx + i18n::tr("码率"),
                                            QStringLiteral("%1 kbps").arg(qRound(kbps)));
                }
            }
        } else if (trk.handlerType == QLatin1String("soun")) {
            ++audioIdx;
            const QString pfx = audioIdx == 1
                ? i18n::tr("MP4/音频/")
                : i18n::tr("MP4/音频#%1/").arg(audioIdx);
            if (!trk.codecFourcc.isEmpty()) {
                metadata->fields.insert(pfx + i18n::tr("编码"), translateFourcc(trk.codecFourcc));
            }
            if (trk.audioSampleRate > 0) {
                metadata->fields.insert(pfx + i18n::tr("采样率"),
                                        QStringLiteral("%1 Hz").arg(trk.audioSampleRate));
            }
            if (trk.audioChannels > 0) {
                metadata->fields.insert(pfx + i18n::tr("声道"), QString::number(trk.audioChannels));
            }
            if (durSec > 0.0) {
                metadata->fields.insert(pfx + i18n::tr("时长"),
                                        formatDurationMs(static_cast<quint64>(durSec * 1000.0)));
                if (trk.totalBytes > 0) {
                    const double kbps = (static_cast<double>(trk.totalBytes) * 8.0) / (durSec * 1000.0);
                    metadata->fields.insert(pfx + i18n::tr("码率"),
                                            QStringLiteral("%1 kbps").arg(qRound(kbps)));
                }
            }
        }
    }
    if (mdatTotalBytes > 0) {
        metadata->fields.insert(i18n::tr("MP4/媒体流大小"), QString::number(mdatTotalBytes));
        if (firstMdatStart >= 0 && firstMdatLen > 0) {
            const QString sum = computeSampledStreamChecksum(file, firstMdatStart, firstMdatLen, metadata);
            if (!sum.isEmpty()) {
                metadata->fields.insert(i18n::tr("MP4/媒体流校验"), sum);
            }
        }
    }
    finalizeValues(values, &metadata->fields);
    return true;
}

} // namespace detail
} // namespace mediacompare
