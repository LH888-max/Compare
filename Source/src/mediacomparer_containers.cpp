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
