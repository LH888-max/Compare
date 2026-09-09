#include "filesearchthread.h"

#include "filesearcher.h"

FileSearchThread::FileSearchThread(const QString& path,
                                   const QByteArray& pattern,
                                   const QByteArray& mask,
                                   quint64 startOffset,
                                   quint64 endOffset,
                                   qint64 blockSize,
                                   bool backwards,
                                   QObject* parent)
    : QThread(parent),
      path_(path),
      pattern_(pattern),
      mask_(mask),
      startOffset_(startOffset),
      endOffset_(endOffset),
      blockSize_(blockSize),
      backwards_(backwards),
      cancelRequested_(false)
{
}

void FileSearchThread::requestCancel()
{
    cancelRequested_.store(true);
}

void FileSearchThread::run()
{
    const binsearch::CancelCallback cancel = [this]() { return cancelRequested_.load(); };
    const binsearch::ProgressCallback progress = [this](quint64 totalBytes,
                                                         quint64 bytesScanned) {
        emit progressUpdated(totalBytes, bytesScanned);
    };
    const binsearch::SearchResult result = backwards_
        ? binsearch::searchFileBackwardMasked(path_,
                                        pattern_, mask_,
                                        startOffset_,
                                        endOffset_,
                                        blockSize_,
                                        cancel,
                                        progress)
        : binsearch::searchFileMasked(path_,
                                pattern_, mask_,
                                startOffset_,
                                endOffset_,
                                blockSize_,
                                cancel,
                                progress);

    if (result.canceled) {
        emit searchCanceled(result.bytesScanned);
    } else if (!result.ok) {
        emit searchFailed(result.error);
    } else {
        emit searchCompleted(result.found, result.offset, result.bytesScanned);
    }
}
