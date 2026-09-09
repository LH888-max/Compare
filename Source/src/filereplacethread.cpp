#include "filereplacethread.h"

#include "filereplacer.h"

FileReplaceThread::FileReplaceThread(const QString& path,
                                     const QByteArray& pattern,
                                     const QByteArray& mask,
                                     const QByteArray& replacement,
                                     quint64 startOffset,
                                     quint64 endOffset,
                                     qint64 blockSize,
                                     QObject* parent)
    : QThread(parent),
      path_(path),
      pattern_(pattern),
      mask_(mask),
      replacement_(replacement),
      startOffset_(startOffset),
      endOffset_(endOffset),
      blockSize_(blockSize),
      cancelRequested_(false)
{
}

void FileReplaceThread::requestCancel()
{
    cancelRequested_.store(true);
}

void FileReplaceThread::run()
{
    const binreplace::ReplaceResult result = binreplace::replaceAllInFileMasked(
        path_, pattern_, mask_, replacement_, startOffset_, endOffset_, blockSize_,
        [this]() { return cancelRequested_.load(); },
        [this](quint64 totalBytes, quint64 bytesProcessed, quint64 replacements) {
            emit progressUpdated(totalBytes, bytesProcessed, replacements);
        });
    if (result.canceled) {
        emit replacementCanceled(result.replacements, result.bytesProcessed);
    } else if (!result.ok) {
        emit replacementFailed(result.error);
    } else {
        emit replacementCompleted(result.replacements);
    }
}
