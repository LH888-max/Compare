#ifndef BFC_MEDIACOMPARER_INTERNAL_H
#define BFC_MEDIACOMPARER_INTERNAL_H

#include "mediacomparer.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QMap>
#include <QString>
#include <QStringList>
#include <string>

namespace TagLib {
class String;
namespace ID3v2 {
class Tag;
}
}

namespace mediacompare {
namespace detail {

constexpr qint64 kMaximumMetadataBytes = 64ll * 1024ll * 1024ll;

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

inline quint32 readBigEndian24(const char* data)
{
    return (static_cast<quint32>(static_cast<unsigned char>(data[0])) << 16)
        | (static_cast<quint32>(static_cast<unsigned char>(data[1])) << 8)
        | static_cast<quint32>(static_cast<unsigned char>(data[2]));
}

inline quint32 readBigEndian32(const char* data)
{
    return (static_cast<quint32>(static_cast<unsigned char>(data[0])) << 24)
        | (static_cast<quint32>(static_cast<unsigned char>(data[1])) << 16)
        | (static_cast<quint32>(static_cast<unsigned char>(data[2])) << 8)
        | static_cast<quint32>(static_cast<unsigned char>(data[3]));
}

inline quint64 readBigEndian64(const char* data)
{
    quint64 value = 0;
    for (int i = 0; i < 8; ++i) {
        value = (value << 8) | static_cast<unsigned char>(data[i]);
    }
    return value;
}

inline quint32 readLittleEndian32(const char* data)
{
    return static_cast<quint32>(static_cast<unsigned char>(data[0]))
        | (static_cast<quint32>(static_cast<unsigned char>(data[1])) << 8)
        | (static_cast<quint32>(static_cast<unsigned char>(data[2])) << 16)
        | (static_cast<quint32>(static_cast<unsigned char>(data[3])) << 24);
}

inline quint16 readLittleEndian16(const char* data)
{
    return static_cast<quint16>(static_cast<unsigned char>(data[0]))
        | (static_cast<quint16>(static_cast<unsigned char>(data[1])) << 8);
}

inline quint64 readLittleEndian64(const char* data)
{
    quint64 value = 0;
    for (int i = 7; i >= 0; --i) {
        value = (value << 8) | static_cast<unsigned char>(data[i]);
    }
    return value;
}

inline std::wstring toWin32LongPath(const QString& path)
{
    QString native = QDir::toNativeSeparators(path);
#ifdef Q_OS_WIN
    if (native.size() >= 248 && !native.startsWith(QLatin1String("\\\\?\\"))) {
        if (native.startsWith(QLatin1String("\\\\"))) {
            native = QStringLiteral("\\\\?\\UNC\\") + native.mid(2);
        } else {
            native = QStringLiteral("\\\\?\\") + native;
        }
    }
#endif
    return native.toStdWString();
}

QString decodeUtf16(const QByteArray& bytes, bool bigEndian);
QString decodeLegacyText(const QByteArray& bytes);
QString id3v1GenreName(int genre);
QString formatDurationMs(quint64 durationMs);
QString computeSampledStreamChecksum(QFile* file,
                                     qint64 startOffset,
                                     qint64 byteLength,
                                     MediaMetadata* metadata);
QString hashDescription(const QByteArray& payload);
void appendValue(QMap<QString, QStringList>* values, const QString& key, const QString& value);
void finalizeValues(const QMap<QString, QStringList>& values, QMap<QString, QString>* fields);
bool addMetadataBytes(qint64 bytes, MediaMetadata* metadata, QString* error);
bool parseVorbisComment(const QByteArray& block,
                        const QString& prefix,
                        QMap<QString, QStringList>* values,
                        QString* error);

QString fromTagString(const TagLib::String& s);
void extractId3v2Frames(TagLib::ID3v2::Tag* tag,
                        MediaMetadata* metadata);

bool parseWave(QFile* file,
               const QByteArray& header,
               MediaMetadata* metadata,
               CancelCallback shouldCancel,
               QString* error);
bool parseOgg(QFile* file,
              MediaMetadata* metadata,
              CancelCallback shouldCancel,
              QString* error);
bool parseMp4(QFile* file,
              MediaMetadata* metadata,
              CancelCallback shouldCancel,
              QString* error);
bool parseMkv(QFile* file,
              MediaMetadata* metadata,
              CancelCallback shouldCancel,
              QString* error);

} // namespace detail
} // namespace mediacompare

#endif // BFC_MEDIACOMPARER_INTERNAL_H
