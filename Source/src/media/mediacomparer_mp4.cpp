#include "mediacomparer_internal.h"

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
        *error = text("MP4 atom 头被截断。");
        return false;
    }
    if (!file->seek(position)) {
        *error = text("无法定位 MP4 atom。");
        return false;
    }
    const QByteArray header = file->read(8);
    if (header.size() != 8) {
        *error = text("MP4 atom 头读取不完整。");
        return false;
    }
    if (!addMetadataBytes(8, metadata, error)) {
        return false;
    }
    quint64 atomSize = readBigEndian32(header.constData());
    qint64 headerSize = 8;
    if (atomSize == 1) {
        if (parentEnd - position < 16) {
            *error = text("MP4 64 位扩展 atom 头被截断。");
            return false;
        }
        const QByteArray extended = file->read(8);
        if (extended.size() != 8 || !addMetadataBytes(8, metadata, error)) {
            if (error->isEmpty()) *error = text("MP4 64 位扩展 atom 头读取不完整。");
            return false;
        }
        atomSize = readBigEndian64(extended.constData());
        headerSize = 16;
    } else if (atomSize == 0) {
        atomSize = static_cast<quint64>(parentEnd - position);
    }
    if (atomSize < static_cast<quint64>(headerSize)
        || atomSize > static_cast<quint64>(parentEnd - position)) {
        *error = text("MP4 atom 大小超出父容器边界：")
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
    if (s == QLatin1String("isom")) return text("ISO 基础媒体 (isom)");
    if (s == QLatin1String("iso2")) return text("ISO 基础媒体 v2 (iso2)");
    if (s == QLatin1String("mp41")) return text("MP4 v1 (mp41)");
    if (s == QLatin1String("mp42")) return text("MP4 v2 (mp42)");
    if (s == QLatin1String("M4A")) return text("Apple M4A (M4A)");
    if (s == QLatin1String("M4V")) return text("Apple M4V (M4V)");
    if (s == QLatin1String("qt")) return text("QuickTime MOV (qt)");
    if (s == QLatin1String("avc1")) return text("H.264 / AVC (avc1)");
    return s;
}

QString translateFourcc(const QString& fourcc)
{
    const QString c = fourcc.trimmed();
    const QString l = c.toLower();
    if (l == QLatin1String("avc1") || l == QLatin1String("avc3")) return text("H.264 / AVC (%1)").arg(c);
    if (l == QLatin1String("hvc1") || l == QLatin1String("hev1")) return text("H.265 / HEVC (%1)").arg(c);
    if (l == QLatin1String("mp4v")) return text("MPEG-4 视频 (%1)").arg(c);
    if (l == QLatin1String("vp09")) return text("VP9 (%1)").arg(c);
    if (l == QLatin1String("av01")) return text("AV1 (%1)").arg(c);
    if (l == QLatin1String("mp4a")) return text("AAC (%1)").arg(c);
    if (l == QLatin1String("opus")) return text("Opus (%1)").arg(c);
    if (l == QLatin1String("alac")) return text("Apple 无损 ALAC (%1)").arg(c);
    if (l == QLatin1String("flac")) return text("FLAC 无损 (%1)").arg(c);
    if (l == QLatin1String("ac-3")) return text("Dolby AC-3 (%1)").arg(c);
    if (l == QLatin1String("ec-3")) return text("Dolby E-AC-3 (%1)").arg(c);
    if (l == QLatin1String("lpcm") || l == QLatin1String("sowt") || l == QLatin1String("twos")) {
        return text("PCM 未压缩音频 (%1)").arg(c);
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
    if (type == QByteArray::fromHex("a9746f6f")) return text("MP4/编码工具");
    if (type == QByteArray::fromHex("a96c7972")) return text("MP4/歌词");
    if (type == QByteArray::fromHex("a9677270")) return text("MP4/分组");
    if (type == QByteArray("desc", 4)) return text("MP4/描述");
    if (type == QByteArray("cprt", 4)) return text("MP4/版权");
    if (type == QByteArray("trkn", 4)) return QStringLiteral("MP4/Track");
    if (type == QByteArray("disk", 4)) return QStringLiteral("MP4/Disc");
    if (type == QByteArray("covr", 4)) return QStringLiteral("MP4/Cover");
    if (type == QByteArray("cpil", 4)) return QStringLiteral("MP4/Compilation");
    if (type == QByteArray("tmpo", 4)) return QStringLiteral("MP4/BPM");
    if (type == QByteArray("----", 4)) return text("MP4/扩展标签");
    return text("MP4/自定义标签(%1)").arg(QString::fromLatin1(type.toHex()));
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
            *error = text("MP4 标签子 atom 大小无效。");
            return false;
        }
        const QByteArray child = payload.mid(position + headerSize,
                                             static_cast<int>(size) - headerSize);
        if (childType == QByteArray("data", 4)) {
            if (child.size() < 8) {
                *error = text("MP4 data atom 被截断。");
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
            if (error->isEmpty()) *error = text("MP4 标签大小超过 64 MiB 安全上限。");
            return false;
        }
        if (!file->seek(tag.payloadPosition)) {
            *error = text("无法定位 MP4 标签数据。");
            return false;
        }
        const QByteArray payload = file->read(length);
        if (payload.size() != length) {
            *error = text("MP4 标签数据被截断。");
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
            metadata->fields.insert(text("MP4/总时长"), formatDurationMs(ms));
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
        if (error->isEmpty()) *error = text("无法定位 MP4 子 atom。");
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
        *error = text("MP4 容器嵌套层级超过安全上限。");
        return false;
    }
    qint64 position = start;
    if (fullBox) {
        if (end - position < 4 || !file->seek(position)
            || file->read(4).size() != 4 || !addMetadataBytes(4, metadata, error)) {
            if (error->isEmpty()) *error = text("MP4 meta atom 被截断。");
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
                if (error->isEmpty()) *error = text("MP4 ftyp atom 无效或超过 64 MiB 安全上限。");
                return false;
            }
            if (!file->seek(atom.payloadPosition)) {
                *error = text("无法定位 MP4 ftyp atom。");
                return false;
            }
            const QByteArray payload = file->read(length);
            if (payload.size() != length) {
                *error = text("MP4 ftyp atom 被截断。");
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
        *error = text("MP4/M4A 文件缺少 ftyp 或 moov atom。");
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
                ? text("MP4/视频/")
                : text("MP4/视频#%1/").arg(videoIdx);
            if (!trk.codecFourcc.isEmpty()) {
                metadata->fields.insert(pfx + text("编码"), translateFourcc(trk.codecFourcc));
            }
            const int w = trk.codedWidth > 0 ? trk.codedWidth : trk.displayWidth;
            const int h = trk.codedHeight > 0 ? trk.codedHeight : trk.displayHeight;
            if (w > 0 && h > 0) {
                metadata->fields.insert(pfx + text("分辨率"), QStringLiteral("%1×%2").arg(w).arg(h));
            }
            metadata->fields.insert(pfx + text("旋转角度"), QStringLiteral("%1°").arg(trk.rotationDeg));
            if (durSec > 0.0) {
                metadata->fields.insert(pfx + text("时长"),
                                        formatDurationMs(static_cast<quint64>(durSec * 1000.0)));
                if (trk.sampleCount > 0) {
                    metadata->fields.insert(pfx + text("帧率"),
                                            QStringLiteral("%1 fps").arg(trk.sampleCount / durSec, 0, 'f', 2));
                }
                if (trk.totalBytes > 0) {
                    const double kbps = (static_cast<double>(trk.totalBytes) * 8.0) / (durSec * 1000.0);
                    metadata->fields.insert(pfx + text("码率"),
                                            QStringLiteral("%1 kbps").arg(qRound(kbps)));
                }
            }
        } else if (trk.handlerType == QLatin1String("soun")) {
            ++audioIdx;
            const QString pfx = audioIdx == 1
                ? text("MP4/音频/")
                : text("MP4/音频#%1/").arg(audioIdx);
            if (!trk.codecFourcc.isEmpty()) {
                metadata->fields.insert(pfx + text("编码"), translateFourcc(trk.codecFourcc));
            }
            if (trk.audioSampleRate > 0) {
                metadata->fields.insert(pfx + text("采样率"),
                                        QStringLiteral("%1 Hz").arg(trk.audioSampleRate));
            }
            if (trk.audioChannels > 0) {
                metadata->fields.insert(pfx + text("声道"), QString::number(trk.audioChannels));
            }
            if (durSec > 0.0) {
                metadata->fields.insert(pfx + text("时长"),
                                        formatDurationMs(static_cast<quint64>(durSec * 1000.0)));
                if (trk.totalBytes > 0) {
                    const double kbps = (static_cast<double>(trk.totalBytes) * 8.0) / (durSec * 1000.0);
                    metadata->fields.insert(pfx + text("码率"),
                                            QStringLiteral("%1 kbps").arg(qRound(kbps)));
                }
            }
        }
    }
    if (mdatTotalBytes > 0) {
        metadata->fields.insert(text("MP4/媒体流大小"), QString::number(mdatTotalBytes));
        if (firstMdatStart >= 0 && firstMdatLen > 0) {
            const QString sum = computeSampledStreamChecksum(file, firstMdatStart, firstMdatLen, metadata);
            if (!sum.isEmpty()) {
                metadata->fields.insert(text("MP4/媒体流校验"), sum);
            }
        }
    }
    finalizeValues(values, &metadata->fields);
    return true;
}

namespace {

bool readEbmlId(const QByteArray& buf, int pos, quint32* idOut, int* lenOut)
{
    if (pos >= buf.size()) return false;
    const uchar first = static_cast<uchar>(buf.at(pos));
    if (first == 0) return false;
    int len = 1;
    uchar mask = 0x80;
    while (len <= 4 && (first & mask) == 0) {
        mask >>= 1;
        ++len;
    }
    if (len > 4 || pos + len > buf.size()) return false;
    quint32 id = 0;
    for (int i = 0; i < len; ++i) {
        id = (id << 8) | static_cast<uchar>(buf.at(pos + i));
    }
    *idOut = id;
    *lenOut = len;
    return true;
}

bool readEbmlSize(const QByteArray& buf, int pos, quint64* sizeOut, int* lenOut, bool* unknownOut = nullptr)
{
    if (pos >= buf.size()) return false;
    const uchar first = static_cast<uchar>(buf.at(pos));
    if (first == 0) return false;
    int len = 1;
    uchar mask = 0x80;
    while (len <= 8 && (first & mask) == 0) {
        mask >>= 1;
        ++len;
    }
    if (len > 8 || pos + len > buf.size()) return false;
    quint64 val = static_cast<quint64>(first & (mask - 1));
    const quint64 allOnes = (1ull << (7 * len)) - 1ull;
    for (int i = 1; i < len; ++i) {
        val = (val << 8) | static_cast<uchar>(buf.at(pos + i));
    }
    if (unknownOut) *unknownOut = (val == allOnes);
    *sizeOut = val;
    *lenOut = len;
    return true;
}

quint64 readEbmlUint(const QByteArray& buf, int pos, int len)
{
    quint64 v = 0;
    const int n = qMin(len, 8);
    for (int i = 0; i < n && pos + i < buf.size(); ++i) {
        v = (v << 8) | static_cast<uchar>(buf.at(pos + i));
    }
    return v;
}

double readEbmlFloat(const QByteArray& buf, int pos, int len)
{
    if (len == 4 && pos + 4 <= buf.size()) {
        const quint32 u = readBigEndian32(buf.constData() + pos);
        float f = 0.0f;
        std::memcpy(&f, &u, sizeof(float));
        return static_cast<double>(f);
    }
    if (len == 8 && pos + 8 <= buf.size()) {
        const quint64 u = readBigEndian64(buf.constData() + pos);
        double d = 0.0;
        std::memcpy(&d, &u, sizeof(double));
        return d;
    }
    return 0.0;
}

QString readEbmlUtf8(const QByteArray& buf, int pos, int len)
{
    const int safeLen = qMin(len, buf.size() - pos);
    QByteArray raw = buf.mid(pos, safeLen);
    while (!raw.isEmpty() && raw.endsWith('\0')) raw.chop(1);
    return QString::fromUtf8(raw).trimmed();
}

QString translateMkvCodec(const QString& codecId)
{
    if (codecId == QLatin1String("V_MPEG4/ISO/AVC")) return text("H.264 / AVC (V_MPEG4/ISO/AVC)");
    if (codecId == QLatin1String("V_MPEGH/ISO/HEVC")) return text("H.265 / HEVC (V_MPEGH/ISO/HEVC)");
    if (codecId == QLatin1String("V_VP9")) return text("VP9 (V_VP9)");
    if (codecId == QLatin1String("V_VP8")) return text("VP8 (V_VP8)");
    if (codecId == QLatin1String("V_AV1")) return text("AV1 (V_AV1)");
    if (codecId.startsWith(QLatin1String("A_AAC"))) return text("AAC (%1)").arg(codecId);
    if (codecId == QLatin1String("A_OPUS")) return text("Opus (A_OPUS)");
    if (codecId == QLatin1String("A_VORBIS")) return text("Vorbis (A_VORBIS)");
    if (codecId == QLatin1String("A_FLAC")) return text("FLAC 无损 (A_FLAC)");
    if (codecId == QLatin1String("A_AC3")) return text("Dolby AC-3 (A_AC3)");
    if (codecId == QLatin1String("A_EAC3")) return text("Dolby E-AC-3 (A_EAC3)");
    if (codecId == QLatin1String("A_MPEG/L3")) return text("MP3 (A_MPEG/L3)");
    if (codecId == QLatin1String("A_PCM/INT/LIT")) return text("PCM 音频 (A_PCM/INT/LIT)");
    return codecId;
}

void parseMkvInfo(const QByteArray& buf, int start, int end, MediaMetadata* metadata)
{
    quint64 timecodeScale = 1000000ull;
    double durationRaw = 0.0;
    int pos = start;
    while (pos < end) {
        quint32 id = 0;
        quint64 sz = 0;
        int idLen = 0, szLen = 0;
        if (!readEbmlId(buf, pos, &id, &idLen)) break;
        if (!readEbmlSize(buf, pos + idLen, &sz, &szLen)) break;
        const int dataPos = pos + idLen + szLen;
        if (sz > static_cast<quint64>(end - dataPos)) break;
        const int dataLen = static_cast<int>(sz);
        if (id == 0x2AD7B1u) timecodeScale = readEbmlUint(buf, dataPos, dataLen);
        else if (id == 0x4489u) durationRaw = readEbmlFloat(buf, dataPos, dataLen);
        else if (id == 0x7BA9u) metadata->fields.insert(text("MKV/标题"), readEbmlUtf8(buf, dataPos, dataLen));
        else if (id == 0x4D80u) metadata->fields.insert(text("MKV/封装工具"), readEbmlUtf8(buf, dataPos, dataLen));
        else if (id == 0x5741u) metadata->fields.insert(text("MKV/写入程序"), readEbmlUtf8(buf, dataPos, dataLen));
        pos = dataPos + dataLen;
    }
    if (durationRaw > 0.0 && timecodeScale > 0) {
        const quint64 ms = static_cast<quint64>((durationRaw * static_cast<double>(timecodeScale)) / 1000000.0);
        if (ms > 0) metadata->fields.insert(text("MKV/总时长"), formatDurationMs(ms));
    }
}

void parseMkvTracks(const QByteArray& buf, int start, int end, MediaMetadata* metadata)
{
    int pos = start;
    int videoIdx = 0;
    int audioIdx = 0;
    int subIdx = 0;
    while (pos < end) {
        quint32 id = 0;
        quint64 sz = 0;
        int idLen = 0, szLen = 0;
        if (!readEbmlId(buf, pos, &id, &idLen)) break;
        if (!readEbmlSize(buf, pos + idLen, &sz, &szLen)) break;
        const int dataPos = pos + idLen + szLen;
        if (sz > static_cast<quint64>(end - dataPos)) break;
        const int dataEnd = dataPos + static_cast<int>(sz);
        if (id == 0xAEu) {
            quint64 trackType = 0;
            QString codecId;
            quint64 defaultDurationNs = 0;
            int pixW = 0, pixH = 0;
            double sampleFreq = 0.0;
            int channels = 0, bitDepth = 0;
            int tp = dataPos;
            while (tp < dataEnd) {
                quint32 tid = 0;
                quint64 tsz = 0;
                int tidLen = 0, tszLen = 0;
                if (!readEbmlId(buf, tp, &tid, &tidLen)) break;
                if (!readEbmlSize(buf, tp + tidLen, &tsz, &tszLen)) break;
                const int td = tp + tidLen + tszLen;
                if (tsz > static_cast<quint64>(dataEnd - td)) break;
                const int tdLen = static_cast<int>(tsz);
                if (tid == 0x83u) trackType = readEbmlUint(buf, td, tdLen);
                else if (tid == 0x86u) codecId = readEbmlUtf8(buf, td, tdLen);
                else if (tid == 0x23E383u) defaultDurationNs = readEbmlUint(buf, td, tdLen);
                else if (tid == 0xE0u) {
                    int vp = td;
                    while (vp < td + tdLen) {
                        quint32 vid = 0; quint64 vsz = 0; int vl = 0, vsl = 0;
                        if (!readEbmlId(buf, vp, &vid, &vl) || !readEbmlSize(buf, vp + vl, &vsz, &vsl)) break;
                        const int vd = vp + vl + vsl;
                        if (vsz > static_cast<quint64>(td + tdLen - vd)) break;
                        if (vid == 0xB0u) pixW = static_cast<int>(readEbmlUint(buf, vd, static_cast<int>(vsz)));
                        else if (vid == 0xBAu) pixH = static_cast<int>(readEbmlUint(buf, vd, static_cast<int>(vsz)));
                        vp = vd + static_cast<int>(vsz);
                    }
                } else if (tid == 0xE1u) {
                    int ap = td;
                    while (ap < td + tdLen) {
                        quint32 aid = 0; quint64 asz = 0; int al = 0, asl = 0;
                        if (!readEbmlId(buf, ap, &aid, &al) || !readEbmlSize(buf, ap + al, &asz, &asl)) break;
                        const int ad = ap + al + asl;
                        if (asz > static_cast<quint64>(td + tdLen - ad)) break;
                        if (aid == 0xB5u) sampleFreq = readEbmlFloat(buf, ad, static_cast<int>(asz));
                        else if (aid == 0x9Fu) channels = static_cast<int>(readEbmlUint(buf, ad, static_cast<int>(asz)));
                        else if (aid == 0x6264u) bitDepth = static_cast<int>(readEbmlUint(buf, ad, static_cast<int>(asz)));
                        ap = ad + static_cast<int>(asz);
                    }
                }
                tp = td + tdLen;
            }
            if (trackType == 1) {
                ++videoIdx;
                const QString pfx = videoIdx == 1 ? text("MKV/视频/") : text("MKV/视频#%1/").arg(videoIdx);
                if (!codecId.isEmpty()) metadata->fields.insert(pfx + text("编码"), translateMkvCodec(codecId));
                if (pixW > 0 && pixH > 0) metadata->fields.insert(pfx + text("分辨率"), QStringLiteral("%1×%2").arg(pixW).arg(pixH));
                if (defaultDurationNs > 0) {
                    const double fps = 1000000000.0 / static_cast<double>(defaultDurationNs);
                    metadata->fields.insert(pfx + text("帧率"), QStringLiteral("%1 fps").arg(fps, 0, 'f', 2));
                }
            } else if (trackType == 2) {
                ++audioIdx;
                const QString pfx = audioIdx == 1 ? text("MKV/音频/") : text("MKV/音频#%1/").arg(audioIdx);
                if (!codecId.isEmpty()) metadata->fields.insert(pfx + text("编码"), translateMkvCodec(codecId));
                if (sampleFreq > 0.0) metadata->fields.insert(pfx + text("采样率"), QStringLiteral("%1 Hz").arg(qRound(sampleFreq)));
                if (channels > 0) metadata->fields.insert(pfx + text("声道"), QString::number(channels));
                if (bitDepth > 0) metadata->fields.insert(pfx + text("位深"), QStringLiteral("%1 bit").arg(bitDepth));
            } else if (trackType == 17) {
                ++subIdx;
            }
        }
        pos = dataEnd;
    }
    if (subIdx > 0) {
        metadata->fields.insert(text("MKV/字幕轨数"), QString::number(subIdx));
    }
}

void parseMkvTags(const QByteArray& buf, int start, int end, QMap<QString, QStringList>* values, int depth = 0)
{
    if (depth > 8) return;
    int pos = start;
    while (pos < end) {
        quint32 id = 0; quint64 sz = 0; int idLen = 0, szLen = 0;
        if (!readEbmlId(buf, pos, &id, &idLen) || !readEbmlSize(buf, pos + idLen, &sz, &szLen)) break;
        const int dataPos = pos + idLen + szLen;
        if (sz > static_cast<quint64>(end - dataPos)) break;
        const int dataEnd = dataPos + static_cast<int>(sz);
        if (id == 0x7373u) {
            parseMkvTags(buf, dataPos, dataEnd, values, depth + 1);
        } else if (id == 0x67C8u) {
            QString tagName;
            QString tagVal;
            int sp = dataPos;
            while (sp < dataEnd) {
                quint32 sid = 0; quint64 ssz = 0; int sl = 0, ssl = 0;
                if (!readEbmlId(buf, sp, &sid, &sl) || !readEbmlSize(buf, sp + sl, &ssz, &ssl)) break;
                const int sd = sp + sl + ssl;
                if (ssz > static_cast<quint64>(dataEnd - sd)) break;
                if (sid == 0x45A3u) tagName = readEbmlUtf8(buf, sd, static_cast<int>(ssz));
                else if (sid == 0x4487u) tagVal = readEbmlUtf8(buf, sd, static_cast<int>(ssz));
                sp = sd + static_cast<int>(ssz);
            }
            if (!tagName.isEmpty() && !tagVal.isEmpty()) {
                appendValue(values, QStringLiteral("MKV/Tag/") + tagName, tagVal);
            }
        }
        pos = dataEnd;
    }
}

bool readElementHeaderAt(QFile* file, qint64 offset, qint64 limit,
                         quint32* idOut, qint64* payloadPosOut, qint64* endPosOut)
{
    if (offset < 0 || offset >= limit || !file->seek(offset)) return false;
    const QByteArray hdr = file->read(static_cast<qint64>(qMin<qint64>(12, limit - offset)));
    if (hdr.size() < 2) return false;
    quint32 id = 0; quint64 sz = 0; int idLen = 0, szLen = 0; bool unknown = false;
    if (!readEbmlId(hdr, 0, &id, &idLen) || !readEbmlSize(hdr, idLen, &sz, &szLen, &unknown)) {
        return false;
    }
    const qint64 payloadPos = offset + idLen + szLen;
    if (payloadPos > limit) return false;
    const qint64 endPos = unknown
        ? limit
        : ((sz > static_cast<quint64>(limit - payloadPos)) ? limit : (payloadPos + static_cast<qint64>(sz)));
    *idOut = id;
    *payloadPosOut = payloadPos;
    *endPosOut = endPos;
    return true;
}

} // namespace

bool parseMkv(QFile* file,
              MediaMetadata* metadata,
              CancelCallback shouldCancel,
              QString* error)
{
    metadata->format = QStringLiteral("MKV");
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    metadata->metadataBytesRead = 0;
    if (metadata->fileSize < 12) {
        *error = text("MKV/Matroska 文件被截断。");
        return false;
    }

    quint32 ebmlId = 0;
    qint64 ebmlPayload = 0, ebmlEnd = 0;
    if (!readElementHeaderAt(file, 0, metadata->fileSize, &ebmlId, &ebmlPayload, &ebmlEnd)
        || ebmlId != 0x1A45DFA3u) {
        *error = text("无效的 MKV/EBML 文件头。");
        return false;
    }
    if (!addMetadataBytes(ebmlEnd, metadata, error)) return false;

    quint32 segId = 0;
    qint64 segPayload = 0, segEnd = 0;
    if (!readElementHeaderAt(file, ebmlEnd, metadata->fileSize, &segId, &segPayload, &segEnd)
        || segId != 0x18538067u) {
        *error = text("MKV 文件缺少 Segment 容器。");
        return false;
    }

    QMap<QString, QStringList> values;
    bool foundInfo = false;
    bool foundTracks = false;
    qint64 firstClusterStart = -1;
    qint64 clusterBytesTotal = 0;
    int topLevelScanned = 0;
    qint64 pos = segPayload;
    while (pos < segEnd && topLevelScanned < 4096) {
        if (shouldCancel && shouldCancel()) return false;
        quint32 id = 0;
        qint64 payloadPos = 0, endPos = 0;
        if (!readElementHeaderAt(file, pos, segEnd, &id, &payloadPos, &endPos)) break;
        ++topLevelScanned;
        const qint64 len = endPos - payloadPos;
        if (id == 0x1549A966u || id == 0x1654AE6Bu || id == 0x1254C367u) {
            if (len > 0 && len <= 4ll * 1024ll * 1024ll) {
                if (!addMetadataBytes(len, metadata, error) || !file->seek(payloadPos)) return false;
                const QByteArray buf = file->read(len);
                if (id == 0x1549A966u) { parseMkvInfo(buf, 0, buf.size(), metadata); foundInfo = true; }
                else if (id == 0x1654AE6Bu) { parseMkvTracks(buf, 0, buf.size(), metadata); foundTracks = true; }
                else if (id == 0x1254C367u) { parseMkvTags(buf, 0, buf.size(), &values); }
            }
        } else if (id == 0x1F43B675u) {
            if (firstClusterStart < 0) firstClusterStart = payloadPos;
            clusterBytesTotal += qMax<qint64>(0, len);
        }
        if (endPos <= pos) break;
        pos = endPos;
    }
    if (!foundInfo && !foundTracks && firstClusterStart < 0) {
        *error = text("MKV 文件缺少有效的 Info/Tracks 轨道信息。");
        return false;
    }
    const qint64 streamStart = firstClusterStart >= 0 ? firstClusterStart : segPayload;
    const qint64 streamSpan = qMax<qint64>(0, segEnd - streamStart);
    if (clusterBytesTotal > 0 || streamSpan > 0) {
        metadata->fields.insert(text("MKV/媒体流大小"),
                                QString::number(clusterBytesTotal > 0 ? clusterBytesTotal : streamSpan));
        const QString sum = computeSampledStreamChecksum(file, streamStart, streamSpan, metadata);
        if (!sum.isEmpty()) {
            metadata->fields.insert(text("MKV/媒体流校验"), sum);
        }
    }
    finalizeValues(values, &metadata->fields);
    return true;
}

} // namespace detail
} // namespace mediacompare
