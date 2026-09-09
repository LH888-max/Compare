#include "foldercopythread.h"

FolderCopyThread::FolderCopyThread(
    const QVector<foldercopy::CopyOperation>& operations,
    qint64 blockSize,
    QObject* parent)
    : QThread(parent),
      operations_(operations),
      blockSize_(blockSize),
      cancelRequested_(false)
{
}

void FolderCopyThread::requestCancel()
{
    cancelRequested_.store(true);
}

void FolderCopyThread::run()
{
    const foldercopy::CopyResult result = foldercopy::copyFilesAtomically(
        operations_,
        blockSize_,
        [this]() { return cancelRequested_.load(); },
        [this](const foldercopy::CopyProgress& progress) {
            emit progressUpdated(progress.filesTotal,
                                 progress.filesCopied,
                                 progress.bytesTotal,
                                 progress.bytesCopied,
                                 progress.currentPath);
        });
    if (result.canceled) {
        emit copyCanceled();
    } else if (!result.ok) {
        emit copyFailed(result.error);
    } else {
        emit copyCompleted();
    }
}
