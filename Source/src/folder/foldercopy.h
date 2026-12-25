#ifndef FOLDERCOPY_H
#define FOLDERCOPY_H

#include <QString>
#include <QVector>
#include <QtGlobal>

#include <functional>

namespace foldercopy {

struct CopyOperation {
    QString sourcePath;
    QString destinationPath;
    QString relativePath;
    bool createOnly = false;
};

struct CopyProgress {
    CopyProgress();

    quint64 filesTotal;
    quint64 filesCopied;
    quint64 bytesTotal;
    quint64 bytesCopied;
    QString currentPath;
};

struct CopyResult {
    CopyResult();

    bool ok;
    bool canceled;
    QString error;
    CopyProgress progress;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const CopyProgress&)> ProgressCallback;

CopyResult copyFilesAtomically(const QVector<CopyOperation>& operations,
                               qint64 blockSize,
                               CancelCallback shouldCancel = CancelCallback(),
                               ProgressCallback onProgress = ProgressCallback(),
                               std::function<bool(QString*)> beforeCommit = {});

} // namespace foldercopy

#endif // FOLDERCOPY_H
