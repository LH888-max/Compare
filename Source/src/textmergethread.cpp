#include "textmergethread.h"

TextMergeThread::TextMergeThread(const QString& basePath,
                                 const QString& leftPath,
                                 const QString& rightPath,
                                 const textmerge::TextMergeOptions& options,
                                 QObject* parent)
    : QThread(parent),
      basePath_(basePath),
      leftPath_(leftPath),
      rightPath_(rightPath),
      options_(options),
      cancelRequested_(false)
{
}

void TextMergeThread::requestCancel()
{
    cancelRequested_.store(true);
}

void TextMergeThread::run()
{
    const textmerge::TextMergeResult result = textmerge::mergeTextFiles(
        basePath_, leftPath_, rightPath_, options_,
        [this]() { return cancelRequested_.load(); },
        [this](const textmerge::TextMergeProgress& progress) {
            emit progressUpdated(progress.totalInputBytes,
                                 progress.inputBytesRead,
                                 progress.conflictsFound);
        });
    if (result.canceled) {
        emit mergeCanceled();
    } else if (!result.ok) {
        emit mergeFailed(result.error);
    } else {
        emit mergeCompleted(result.clean, result.mergedText, result.conflicts);
    }
}
