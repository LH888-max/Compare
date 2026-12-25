#ifndef ARCHIVEEXTRACT_H
#define ARCHIVEEXTRACT_H

#include "archivecomparer.h"

#include <QString>
#include <QtGlobal>

namespace archivecompare {

struct ArchiveExtractOptions {
    quint64 maxFileBytes = 64ull * 1024ull * 1024ull;
    quint64 maxTotalBytes = 256ull * 1024ull * 1024ull;
    int maxEntries = 20000;
    bool overwriteExisting = true;
    QString passphrase;
    PassphraseCallback passphraseCallback;
};

struct ArchiveExtractResult {
    bool ok = false;
    bool canceled = false;
    int filesExtracted = 0;
    int dirsCreated = 0;
    int encryptedSkipped = 0;
    quint64 bytesExtracted = 0;
    ArchiveAuthStatus authStatus = ArchiveAuthStatus::None;
    QString error;
};

// Normalizes an archive-internal relative path and rejects traversal (".."),
// drive prefixes ("C:"), UNC paths, or illegal Windows filename characters.
// Returns an empty string if the path is unsafe.
QString sanitizeRelativeArchivePath(const QString& rawPath);

ArchiveExtractResult extractSubtree(
    const QString& archivePath,
    const QString& entryOrPrefix,
    bool isDirectoryPrefix,
    const QString& targetRootDir,
    const ArchiveExtractOptions& options = ArchiveExtractOptions(),
    CancelCallback shouldCancel = CancelCallback(),
    ProgressCallback onProgress = ProgressCallback());

} // namespace archivecompare

#endif // ARCHIVEEXTRACT_H
