#ifndef ARCHIVECOMPARER_H
#define ARCHIVECOMPARER_H

#include <QByteArray>
#include <QHash>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>

#include <functional>

namespace archivecompare {

enum DifferenceStatus {
    Equal,
    Different,
    LeftOnly,
    RightOnly
};

struct ArchiveEntry {
    ArchiveEntry();

    QString path;
    quint64 compressedSize;
    quint64 uncompressedSize;
    quint64 localHeaderOffset;
    quint32 crc32;
    quint32 dosTimestamp;
    qint64 modifiedMs;
    quint16 compressionMethod;
    quint16 flags;
    bool directory;
};

struct ArchiveDifference {
    ArchiveDifference();

    DifferenceStatus status;
    bool hasLeft;
    bool hasRight;
    ArchiveEntry left;
    ArchiveEntry right;
};

struct ArchiveCompareOptions {
    ArchiveCompareOptions();

    bool compareTimestamps;
};

struct ArchiveProgress {
    ArchiveProgress();

    QString phase;
    quint64 entriesTotal;
    quint64 entriesProcessed;
};

struct ArchiveCompareResult {
    ArchiveCompareResult();

    bool ok;
    bool canceled;
    QString error;
    QVector<ArchiveDifference> differences;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const ArchiveProgress&)> ProgressCallback;

ArchiveCompareResult compareArchives(
    const QString& leftPath,
    const QString& rightPath,
    const ArchiveCompareOptions& options = ArchiveCompareOptions(),
    CancelCallback shouldCancel = CancelCallback(),
    ProgressCallback onProgress = ProgressCallback());

QString statusName(DifferenceStatus status);
QString compressionMethodName(quint16 method);
QString archiveFormatName(const QString& path);

bool isSupportedArchivePath(const QString& path);
bool isEntryEncrypted(const ArchiveEntry& entry);
qint64 dosTimestampToMs(quint32 dosTimestamp);
bool listArchiveEntries(const QString& archivePath,
                        QVector<ArchiveEntry>* entries,
                        QString* error,
                        CancelCallback shouldCancel = CancelCallback(),
                        bool* canceled = nullptr);

bool extractEntry(const QString& archivePath,
                  const QString& entryPath,
                  const QString& outputPath,
                  quint64 maxBytes,
                  QString* error);

struct BoundedZipReadItem {
    bool found = false;
    bool oversized = false;
    QByteArray data;
};

bool readBoundedZipEntries(const QString& zipPath,
                           const QStringList& entryPaths,
                           quint64 maxEntryBytes,
                           QHash<QString, BoundedZipReadItem>* resultsOut,
                           QString* error);

} // namespace archivecompare

Q_DECLARE_METATYPE(QVector<archivecompare::ArchiveDifference>)

#endif // ARCHIVECOMPARER_H
