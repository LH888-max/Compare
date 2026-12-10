#include "mediacomparer.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QSet>

#include <algorithm>

namespace {

const qint64 kMaximumMetadataBytes = 64ll * 1024ll * 1024ll;

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

quint32 readBigEndian24(const char* data)
{
    return (static_cast<quint32>(static_cast<unsigned char>(data[0])) << 16)
        | (static_cast<quint32>(static_cast<unsigned char>(data[1])) << 8)
        | static_cast<quint32>(static_cast<unsigned char>(data[2]));
}

quint32 readBigEndian32(const char* data)
{
    return (static_cast<quint32>(static_cast<unsigned char>(data[0])) << 24)
        | (static_cast<quint32>(static_cast<unsigned char>(data[1])) << 16)
        | (static_cast<quint32>(static_cast<unsigned char>(data[2])) << 8)
        | static_cast<quint32>(static_cast<unsigned char>(data[3]));
}

quint64 readBigEndian64(const char* data)
{
    quint64 value = 0;
    for (int i = 0; i < 8; ++i) {
        value = (value << 8) | static_cast<unsigned char>(data[i]);
    }
    return value;
}

quint32 readLittleEndian32(const char* data)
{
    return static_cast<quint32>(static_cast<unsigned char>(data[0]))
        | (static_cast<quint32>(static_cast<unsigned char>(data[1])) << 8)
        | (static_cast<quint32>(static_cast<unsigned char>(data[2])) << 16)
        | (static_cast<quint32>(static_cast<unsigned char>(data[3])) << 24);
}

quint16 readLittleEndian16(const char* data)
{
    return static_cast<quint16>(static_cast<unsigned char>(data[0]))
        | (static_cast<quint16>(static_cast<unsigned char>(data[1])) << 8);
}

quint64 readLittleEndian64(const char* data)
{
    quint64 value = 0;
    for (int i = 7; i >= 0; --i) {
        value = (value << 8) | static_cast<unsigned char>(data[i]);
    }
    return value;
}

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

QString trimmedLatin1(const QByteArray& value)
{
    int end = value.size();
    while (end > 0 && (value.at(end - 1) == '\0' || value.at(end - 1) == ' ')) {
        --end;
    }
    return QString::fromLatin1(value.constData(), end).trimmed();
}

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
    metadata->fields.insert(QStringLiteral("ID3v1/Title"), trimmedLatin1(tag.mid(3, 30)));
    metadata->fields.insert(QStringLiteral("ID3v1/Artist"), trimmedLatin1(tag.mid(33, 30)));
    metadata->fields.insert(QStringLiteral("ID3v1/Album"), trimmedLatin1(tag.mid(63, 30)));
    metadata->fields.insert(QStringLiteral("ID3v1/Year"), trimmedLatin1(tag.mid(93, 4)));
    if (tag.at(125) == '\0' && tag.at(126) != '\0') {
        metadata->fields.insert(QStringLiteral("ID3v1/Comment"), trimmedLatin1(tag.mid(97, 28)));
        metadata->fields.insert(QStringLiteral("ID3v1/Track"),
                                QString::number(static_cast<unsigned char>(tag.at(126))));
    } else {
        metadata->fields.insert(QStringLiteral("ID3v1/Comment"), trimmedLatin1(tag.mid(97, 30)));
    }
    metadata->fields.insert(QStringLiteral("ID3v1/Genre"),
                            QString::number(static_cast<unsigned char>(tag.at(127))));
    metadata->metadataBytesRead += 128;
}

bool parseMp3(QFile* file,
              const QByteArray& header,
              mediacompare::MediaMetadata* metadata,
              QString* error)
{
    metadata->format = QStringLiteral("MP3");
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    if (header.left(3) == QByteArray("ID3", 3)
        && !parseId3v2(header, file, metadata, error)) {
        return false;
    }
    if (metadata->fileSize >= 128 && file->seek(metadata->fileSize - 128)) {
        parseId3v1(file->read(128), metadata);
    }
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

bool addMetadataBytes(qint64 bytes,
                      mediacompare::MediaMetadata* metadata,
                      QString* error)
{
    if (bytes < 0 || metadata->metadataBytesRead > kMaximumMetadataBytes - bytes) {
        *error = text("媒体元数据超过 64 MiB 安全上限。");
        return false;
    }
    metadata->metadataBytesRead += bytes;
    return true;
}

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

bool parseWave(QFile* file,
               const QByteArray& header,
               mediacompare::MediaMetadata* metadata,
               mediacompare::CancelCallback shouldCancel,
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

void parseOggIdentification(const QByteArray& packet,
                            mediacompare::MediaMetadata* metadata)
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

bool parseOgg(QFile* file,
              mediacompare::MediaMetadata* metadata,
              mediacompare::CancelCallback shouldCancel,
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

struct Mp4Atom {
    QByteArray type;
    qint64 payloadPosition;
    qint64 endPosition;
};

bool readMp4Atom(QFile* file,
                 qint64 position,
                 qint64 parentEnd,
                 mediacompare::MediaMetadata* metadata,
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
                  mediacompare::MediaMetadata* metadata,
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
                       mediacompare::MediaMetadata* metadata,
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

bool parseMp4(QFile* file,
              mediacompare::MediaMetadata* metadata,
              mediacompare::CancelCallback shouldCancel,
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
    if (header.mid(4, 4) == QByteArray("ftyp", 4)
        || suffix == QStringLiteral("mp4") || suffix == QStringLiteral("m4a")
        || suffix == QStringLiteral("m4b")) {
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
    *error = text("不支持的媒体格式；当前支持 MP3、FLAC、WAV/RF64、Ogg Vorbis/Opus 和 MP4/M4A。");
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
