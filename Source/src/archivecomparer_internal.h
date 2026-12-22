#ifndef BFC_ARCHIVECOMPARER_INTERNAL_H
#define BFC_ARCHIVECOMPARER_INTERNAL_H

#include "archivecomparer.h"

#include <QByteArray>
#include <QFile>
#include <QHash>
#include <QProcess>
#include <QString>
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

enum class ArchiveKind {
    Zip,
    Tar,
    Gzip,
    External
};

class ByteStream {
public:
    virtual ~ByteStream() = default;
    virtual qint64 read(char* dst, qint64 maxLen,
                        CancelCallback shouldCancel,
                        bool* canceled,
                        QString* error) = 0;
    virtual bool finish(QString* error) { Q_UNUSED(error); return true; }
};

bool readExact(ByteStream& stream, char* dst, qint64 len,
               CancelCallback shouldCancel,
               bool* canceled, QString* error, qint64* gotOut);

class FileStream final : public ByteStream {
public:
    explicit FileStream(const QString& path);
    bool open(QString* error);
    qint64 read(char* dst, qint64 maxLen,
                CancelCallback shouldCancel,
                bool* canceled, QString* error) override;

private:
    QFile file_;
};

class GzipStream final : public ByteStream {
public:
    explicit GzipStream(const QString& path);
    ~GzipStream() override;
    bool open(QString* error);
    qint64 read(char* dst, qint64 maxLen,
                CancelCallback shouldCancel,
                bool* canceled, QString* error) override;

private:
    QFile file_;
    z_stream zs_ = {};
    bool initialized_ = false;
    bool eof_ = false;
    QByteArray inBuf_;
};

class PrefixedStream final : public ByteStream {
public:
    PrefixedStream(QByteArray prefix, ByteStream* inner);
    qint64 read(char* dst, qint64 maxLen,
                CancelCallback shouldCancel,
                bool* canceled, QString* error) override;
    bool finish(QString* error) override;

private:
    QByteArray prefix_;
    qint64 pos_ = 0;
    ByteStream* inner_ = nullptr;
};

class TarPipeStream final : public ByteStream {
public:
    explicit TarPipeStream(const QString& archivePath);
    ~TarPipeStream() override;
    bool start(QString* error);
    qint64 read(char* dst, qint64 maxLen,
                CancelCallback shouldCancel,
                bool* canceled, QString* error) override;
    bool finish(QString* error) override;

private:
    QString archivePath_;
    QProcess proc_;
    bool finishedChecked_ = false;
};

bool readZipEntries(const QString& path,
                    const QString& phase,
                    QVector<ArchiveEntry>* entries,
                    QString* error,
                    CancelCallback shouldCancel,
                    ProgressCallback onProgress,
                    bool* canceled);

bool readZipEntryData(QFile& zipFile,
                      const ArchiveEntry& entry,
                      quint64 maxBytes,
                      QByteArray* plainBytesOut,
                      QString* error);

bool isValidTarHeader(const char* block);
ArchiveKind detectArchiveKind(const QString& path);
QString readGzipOriginalName(const QString& path);
QString normalizeTarPath(QString path);

bool readTarStreamEntries(ByteStream& stream,
                          const QString& phase,
                          QVector<ArchiveEntry>* entries,
                          QString* error,
                          CancelCallback shouldCancel,
                          ProgressCallback onProgress,
                          bool* canceled);
bool extractTarStreamBatch(ByteStream& stream,
                           const QHash<QString, QString>& targetPathToOutPath,
                           quint64 maxFileBytes,
                           quint64 maxTotalBytes,
                           CancelCallback shouldCancel,
                           const std::function<void(const QString&, quint64)>& onFileExtracted,
                           QString* error,
                           bool* canceled);
bool extractTarStreamEntry(ByteStream& stream,
                           const QString& targetPath,
                           const QString& outputPath,
                           quint64 maxBytes,
                           QString* error);
bool readGzipArchiveEntries(const QString& path,
                            const QString& phase,
                            QVector<ArchiveEntry>* entries,
                            QString* error,
                            CancelCallback shouldCancel,
                            ProgressCallback onProgress,
                            bool* canceled);

} // namespace detail
} // namespace archivecompare

#endif // BFC_ARCHIVECOMPARER_INTERNAL_H
