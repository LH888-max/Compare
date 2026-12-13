#include "mediacomparer.h"
#include "mediacomparer_internal.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QSet>

#include <algorithm>

using mediacompare::detail::addMetadataBytes;
using mediacompare::detail::appendValue;
using mediacompare::detail::decodeUtf16;
using mediacompare::detail::finalizeValues;
using mediacompare::detail::hashDescription;
using mediacompare::detail::kMaximumMetadataBytes;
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

QString trimmedLatin1(const QByteArray& value)
{
    int end = value.size();
    while (end > 0 && (value.at(end - 1) == '\0' || value.at(end - 1) == ' ')) {
        --end;
    }
    return QString::fromLatin1(value.constData(), end).trimmed();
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

} // namespace mediacompare
