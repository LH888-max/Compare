#include "mediacomparer_internal.h"

#include <QPair>
#include <QVector>

namespace mediacompare {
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

struct Mp4Atom {
    QByteArray type;
    qint64 payloadPosition;
    qint64 endPosition;
};

bool readMp4Atom(QFile* file,
                 qint64 position,
                 qint64 parentEnd,
                 MediaMetadata* metadata,
                 Mp4Atom* atom,
                 QString* error)
{
    if (position < 0 || parentEnd - position < 8 || !file->seek(position)) {
        *error = text("MP4 atom 头位置无效。");
        return false;
    }
    const QByteArray header = file->read(8);
    if (header.size() != 8 || !addMetadataBytes(8, metadata, error)) {
        if (header.size() != 8) {
            *error = text("MP4 atom 头被截断。");
        }
        return false;
    }
    quint64 atomSize = readBigEndian32(header.constData());
    qint64 headerSize = 8;
    if (atomSize == 1) {
        const QByteArray extended = file->read(8);
        if (extended.size() != 8 || !addMetadataBytes(8, metadata, error)) {
            if (extended.size() != 8) {
                *error = text("MP4 64 位 atom 头被截断。");
            }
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

QString readTagName(const QByteArray& type)
{
    if (type == QByteArray::fromHex("a96e616d")) return QStringLiteral("MP4/Title");
    if (type == QByteArray::fromHex("a9415254")) return QStringLiteral("MP4/Artist");
    if (type == QByteArray("aART", 4)) return QStringLiteral("MP4/AlbumArtist");
    if (type == QByteArray::fromHex("a9616c62")) return QStringLiteral("MP4/Album");
    if (type == QByteArray::fromHex("a9646179")) return QStringLiteral("MP4/Date");
    if (type == QByteArray::fromHex("a967656e")) return QStringLiteral("MP4/Genre");
    if (type == QByteArray::fromHex("a9636d74")) return QStringLiteral("MP4/Comment");
    if (type == QByteArray::fromHex("a9777274")) return QStringLiteral("MP4/Composer");
    if (type == QByteArray("trkn", 4)) return QStringLiteral("MP4/Track");
    if (type == QByteArray("disk", 4)) return QStringLiteral("MP4/Disc");
    if (type == QByteArray("covr", 4)) return QStringLiteral("MP4/Cover");
    if (type == QByteArray("cpil", 4)) return QStringLiteral("MP4/Compilation");
    if (type == QByteArray("tmpo", 4)) return QStringLiteral("MP4/BPM");
    return QStringLiteral("MP4/Tag-") + QString::fromLatin1(type.toHex());
}

QString mp4Value(const QByteArray& tag,
                 quint32 dataType,
                 const QByteArray& data)
{
    if ((tag == QByteArray("trkn", 4) || tag == QByteArray("disk", 4))
        && data.size() >= 6) {
        const quint16 current = (static_cast<quint16>(static_cast<unsigned char>(data.at(2))) << 8)
            | static_cast<unsigned char>(data.at(3));
        const quint16 total = (static_cast<quint16>(static_cast<unsigned char>(data.at(4))) << 8)
            | static_cast<unsigned char>(data.at(5));
        return total == 0 ? QString::number(current)
                          : text("%1/%2").arg(current).arg(total);
    }
    if (tag == QByteArray("covr", 4)) {
        return hashDescription(data);
    }
    if (dataType == 1 || dataType == 0) {
        QByteArray value = data;
        while (!value.isEmpty() && value.endsWith('\0')) {
            value.chop(1);
        }
        return QString::fromUtf8(value).trimmed();
    }
    if (dataType == 2) {
        return decodeUtf16(data, true).trimmed();
    }
    if (dataType == 21 && !data.isEmpty() && data.size() <= 8) {
        quint64 value = 0;
        for (int i = 0; i < data.size(); ++i) {
            value = (value << 8) | static_cast<unsigned char>(data.at(i));
        }
        return QString::number(value);
    }
    return hashDescription(data);
}

bool parseMp4Tag(const QByteArray& tag,
                 const QByteArray& payload,
                 QMap<QString, QStringList>* values,
                 QString* error)
{
    int position = 0;
    QString mean;
    QString name;
    QVector<QPair<quint32, QByteArray> > dataValues;
    while (position + 8 <= payload.size()) {
        quint64 size = readBigEndian32(payload.constData() + position);
        const QByteArray type = payload.mid(position + 4, 4);
        int headerSize = 8;
        if (size == 1) {
            if (position + 16 > payload.size()) {
                *error = text("MP4 标签子 atom 头被截断。");
                return false;
            }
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
        if (type == QByteArray("data", 4)) {
            if (child.size() < 8) {
                *error = text("MP4 data atom 被截断。");
                return false;
            }
            dataValues.append(qMakePair(readBigEndian32(child.constData()), child.mid(8)));
        } else if ((type == QByteArray("mean", 4) || type == QByteArray("name", 4))
                   && child.size() >= 4) {
            const QString value = QString::fromUtf8(child.mid(4));
            if (type == QByteArray("mean", 4)) mean = value;
            else name = value;
        }
        position += static_cast<int>(size);
    }
    QString key = readTagName(tag);
    if (tag == QByteArray("----", 4) && (!mean.isEmpty() || !name.isEmpty())) {
        key = QStringLiteral("MP4/Freeform/") + mean + QLatin1Char('/') + name;
    }
    for (int i = 0; i < dataValues.size(); ++i) {
        appendValue(values, key,
                    mp4Value(tag, dataValues.at(i).first, dataValues.at(i).second));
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
        if (length > kMaximumMetadataBytes) {
            *error = text("MP4 标签超过 64 MiB 安全上限。");
            return false;
        }
        if (!addMetadataBytes(length, metadata, error)) {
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

bool parseMp4Container(QFile* file,
                       qint64 start,
                       qint64 end,
                       bool fullBox,
                       MediaMetadata* metadata,
                       QMap<QString, QStringList>* values,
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
        } else if (atom.type == QByteArray("udta", 4)
                   || atom.type == QByteArray("meta", 4)) {
            if (!parseMp4Container(file, atom.payloadPosition, atom.endPosition,
                                   atom.type == QByteArray("meta", 4),
                                   metadata, values, error, depth + 1)) {
                return false;
            }
        }
        position = atom.endPosition;
    }
    return true;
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

bool parseMp4(QFile* file,
              MediaMetadata* metadata,
              CancelCallback shouldCancel,
              QString* error)
{
    metadata->format = QStringLiteral("MP4/M4A");
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    metadata->metadataBytesRead = 0;
    QMap<QString, QStringList> values;
    bool foundFtyp = false;
    bool foundMoov = false;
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
            if (length < 8 || length > kMaximumMetadataBytes) {
                *error = text("MP4 ftyp atom 无效或超过 64 MiB 安全上限。");
                return false;
            }
            if (!addMetadataBytes(length, metadata, error)) {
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
            metadata->fields.insert(QStringLiteral("MP4/MajorBrand"),
                                    QString::fromLatin1(payload.left(4)));
            metadata->fields.insert(QStringLiteral("MP4/MinorVersion"),
                                    QString::number(readBigEndian32(payload.constData() + 4)));
            QStringList brands;
            for (int i = 8; i + 4 <= payload.size(); i += 4) {
                brands.append(QString::fromLatin1(payload.mid(i, 4)));
            }
            metadata->fields.insert(QStringLiteral("MP4/CompatibleBrands"),
                                    brands.join(QStringLiteral(" | ")));
            foundFtyp = true;
        } else if (atom.type == QByteArray("moov", 4)) {
            if (!parseMp4Container(file, atom.payloadPosition, atom.endPosition,
                                   false, metadata, &values, error)) {
                return false;
            }
            foundMoov = true;
        }
        // mdat and unrelated atoms are skipped by their 64-bit end offsets.
        position = atom.endPosition;
    }
    if (!foundFtyp || !foundMoov) {
        *error = text("MP4/M4A 文件缺少 ftyp 或 moov atom。");
        return false;
    }
    finalizeValues(values, &metadata->fields);
    return true;
}

} // namespace detail
} // namespace mediacompare
