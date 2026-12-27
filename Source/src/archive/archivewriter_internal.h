#ifndef BFC_ARCHIVEWRITER_INTERNAL_H
#define BFC_ARCHIVEWRITER_INTERNAL_H

#include "archivewriter.h"

#include <QByteArray>
#include <QFile>
#include <QIODevice>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace archivewriter {
namespace detail {

constexpr quint32 kSigLocalHeader = 0x04034b50u;
constexpr quint32 kSigCentralDir = 0x02014b50u;
constexpr quint32 kSigEndOfCentralDir = 0x06054b50u;
constexpr quint32 kSigZip64Eocd = 0x06064b50u;
constexpr quint32 kSigZip64Locator = 0x07064b50u;
constexpr quint16 kExtraHeaderZip64 = 0x0001u;
constexpr quint16 kFlagEncrypted = 0x0001u;
constexpr quint16 kFlagDataDescriptor = 0x0008u;
constexpr quint16 kFlagUtf8 = 0x0800u;
constexpr quint64 kZip32Max = 0xFFFFFFFFull;

inline quint16 readLe16(const uchar* p)
{
    return static_cast<quint16>(p[0]) | (static_cast<quint16>(p[1]) << 8);
}

inline quint32 readLe32(const uchar* p)
{
    return static_cast<quint32>(p[0])
           | (static_cast<quint32>(p[1]) << 8)
           | (static_cast<quint32>(p[2]) << 16)
           | (static_cast<quint32>(p[3]) << 24);
}

inline quint64 readLe64(const uchar* p)
{
    return static_cast<quint64>(readLe32(p))
           | (static_cast<quint64>(readLe32(p + 4)) << 32);
}

inline void appendLe16(QByteArray* out, quint16 v)
{
    out->append(static_cast<char>(v & 0xFFu));
    out->append(static_cast<char>((v >> 8) & 0xFFu));
}

inline void appendLe32(QByteArray* out, quint32 v)
{
    out->append(static_cast<char>(v & 0xFFu));
    out->append(static_cast<char>((v >> 8) & 0xFFu));
    out->append(static_cast<char>((v >> 16) & 0xFFu));
    out->append(static_cast<char>((v >> 24) & 0xFFu));
}

inline void appendLe64(QByteArray* out, quint64 v)
{
    appendLe32(out, static_cast<quint32>(v & 0xFFFFFFFFu));
    appendLe32(out, static_cast<quint32>((v >> 32) & 0xFFFFFFFFu));
}

struct RawCentralEntry {
    QString decodedPath;
    QByteArray rawNameBytes;
    QByteArray rawCommentBytes;
    quint16 versionMadeBy = 20;
    quint16 versionNeeded = 20;
    quint16 flags = 0;
    quint16 compressionMethod = 0;
    quint32 dosTimestamp = 0;
    quint32 crc32Val = 0;
    quint64 compressedSize = 0;
    quint64 uncompressedSize = 0;
    quint16 internalAttr = 0;
    quint32 externalAttr = 0;
    quint64 localHeaderOffset = 0;
    bool directory = false;
};

struct OutputCentralRecord {
    QByteArray rawNameBytes;
    QByteArray rawCommentBytes;
    quint16 versionMadeBy = 20;
    quint16 versionNeeded = 20;
    quint16 flags = 0;
    quint16 compressionMethod = 0;
    quint32 dosTimestamp = 0;
    quint32 crc32Val = 0;
    quint64 compressedSize = 0;
    quint64 uncompressedSize = 0;
    quint16 internalAttr = 0;
    quint32 externalAttr = 0;
    quint64 localHeaderOffset = 0;
};

bool readZipCentralDirectory(const QString& zipPath,
                             QVector<RawCentralEntry>* outEntries,
                             QString* error);

QByteArray buildZip64LocalExtra(quint64 uncompressedSize, quint64 compressedSize);
QByteArray buildZip64CentralExtra(quint64 uncompressedSize,
                                  quint64 compressedSize,
                                  quint64 localHeaderOffset);

bool writeCentralDirectoryAndEocd(QIODevice& out,
                                  const QVector<OutputCentralRecord>& centralRecords,
                                  QString* error);

bool isTarArchivePath(const QString& archivePath);
bool modifyTarArchive(const QString& archivePath,
                      const QVector<WriteOperation>& operations,
                      QString* error);

} // namespace detail
} // namespace archivewriter

#endif // BFC_ARCHIVEWRITER_INTERNAL_H
