#include "mediacomparethread.h"

MediaCompareThread::MediaCompareThread(const QString& leftPath,
                                       const QString& rightPath,
                                       QObject* parent)
    : QThread(parent),
      leftPath_(leftPath),
      rightPath_(rightPath),
      cancelRequested_(false)
{
}

void MediaCompareThread::requestCancel()
{
    cancelRequested_.store(true);
}

void MediaCompareThread::run()
{
    const mediacompare::MediaCompareResult result = mediacompare::compareMediaTags(
        leftPath_, rightPath_,
        [this]() { return cancelRequested_.load(); },
        [this](const mediacompare::MediaProgress& progress) {
            emit progressUpdated(progress.filesProcessed,
                                 progress.filesTotal,
                                 progress.metadataBytesRead);
        });
    if (result.canceled) {
        emit comparisonCanceled();
    } else if (!result.ok) {
        emit comparisonFailed(result.error);
    } else {
        emit comparisonCompleted(result);
    }
}
