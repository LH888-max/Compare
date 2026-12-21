#ifndef BFC_ARCHIVEWRITER_H
#define BFC_ARCHIVEWRITER_H

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>

namespace archivewriter {

struct WriteOperation {
    enum Kind {
        PutBytes,
        PutFile,
        DeletePath
    };

    Kind kind = PutBytes;
    QString entryPath;       // Normalized relative ZIP path (forward slashes)
    QByteArray payload;      // Used for PutBytes
    QString localSourcePath; // Used for PutFile
    bool deleteDirectoryPrefix = false;
    QDateTime modifiedUtc;   // Optional; defaults to file mtime or current time
};

bool isWritableArchivePath(const QString& archivePath);

bool validateEntryPath(const QString& rawPath, QString* normalizedOut, QString* error = nullptr);

bool modifyArchive(const QString& zipPath,
                   const QVector<WriteOperation>& operations,
                   QString* error = nullptr);

bool addLocalFileToArchive(const QString& zipPath,
                           const QString& localFilePath,
                           const QString& archiveEntryPath,
                           QString* error = nullptr);

bool deleteEntryFromArchive(const QString& zipPath,
                            const QString& entryPath,
                            bool isDirectory,
                            QString* error = nullptr);

bool copyEntryBetweenArchives(const QString& sourceZipPath,
                              const QString& sourceEntryPath,
                              const QString& destZipPath,
                              const QString& destEntryPath = QString(),
                              QString* error = nullptr);

} // namespace archivewriter

#endif // BFC_ARCHIVEWRITER_H
