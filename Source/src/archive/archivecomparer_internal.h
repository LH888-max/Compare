#ifndef BFC_ARCHIVECOMPARER_INTERNAL_H
#define BFC_ARCHIVECOMPARER_INTERNAL_H

#include "archivecomparer.h"

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtZlib/zlib.h>

#include <functional>

namespace archivecompare {
namespace detail {

inline uLong calcCrc32(uLong crc, const Bytef* buf, uInt len)
{
    return ::crc32(crc, buf, len);
}

#ifdef crc32
#undef crc32
#endif

constexpr quint64 kMaxEntries = 1000000ull;
constexpr qint64 kStreamChunk = 64 * 1024;

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

bool isZipArchivePathOrMagic(const QString& path);
bool isUnsupportedEncryptedArchiveFormat(const QString& path);
QString normalizeTarPath(QString path);
QString readGzipOriginalName(const QString& path);

bool readLibArchiveEntries(const QString& path,
                           const QString& phase,
                           QVector<ArchiveEntry>* entries,
                           QString* error,
                           CancelCallback shouldCancel,
                           ProgressCallback onProgress,
                           bool* canceled,
                           const QString& passphrase = QString(),
                           PassphraseCallback passphraseCallback = PassphraseCallback(),
                           ArchiveAuthStatus* authStatusOut = nullptr,
                           bool computeCrc = true);

bool extractLibArchiveEntry(const QString& path,
                            const QString& targetPath,
                            const QString& outputPath,
                            quint64 maxBytes,
                            QString* error,
                            const QString& passphrase = QString(),
                            PassphraseCallback passphraseCallback = PassphraseCallback(),
                            ArchiveAuthStatus* authStatusOut = nullptr);

bool extractLibArchiveBatch(const QString& path,
                            const QHash<QString, QString>& targetPathToOutPath,
                            quint64 maxFileBytes,
                            quint64 maxTotalBytes,
                            CancelCallback shouldCancel,
                            const std::function<void(const QString&, quint64)>& onFileExtracted,
                            QString* error,
                            bool* canceled,
                            const QString& passphrase = QString(),
                            PassphraseCallback passphraseCallback = PassphraseCallback(),
                            ArchiveAuthStatus* authStatusOut = nullptr);

bool readLibArchiveBoundedEntries(const QString& path,
                                  const QStringList& entryPaths,
                                  quint64 maxEntryBytes,
                                  QHash<QString, BoundedZipReadItem>* resultsOut,
                                  QString* error,
                                  quint64 maxTotalBytes = 0,
                                  const QString& passphrase = QString(),
                                  PassphraseCallback passphraseCallback = PassphraseCallback(),
                                  ArchiveAuthStatus* authStatusOut = nullptr);

} // namespace detail
} // namespace archivecompare

#endif // BFC_ARCHIVECOMPARER_INTERNAL_H
