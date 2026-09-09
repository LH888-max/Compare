#include "archivecomparethread.h"

ArchiveCompareThread::ArchiveCompareThread(
    const QString& leftPath,
    const QString& rightPath,
    const archivecompare::ArchiveCompareOptions& options,
    QObject* parent)
    : QThread(parent),
      leftPath_(leftPath),
      rightPath_(rightPath),
      options_(options),
      cancelRequested_(false)
{
}

void ArchiveCompareThread::requestCancel()
{
    cancelRequested_.store(true);
}

void ArchiveCompareThread::run()
{
    const archivecompare::ArchiveCompareResult result = archivecompare::compareArchives(
        leftPath_,
        rightPath_,
        options_,
        [this]() { return cancelRequested_.load(); },
        [this](const archivecompare::ArchiveProgress& progress) {
            emit progressUpdated(progress.phase,
                                 progress.entriesTotal,
                                 progress.entriesProcessed);
        });
    if (result.canceled) {
        emit comparisonCanceled();
    } else if (!result.ok) {
        emit comparisonFailed(result.error);
    } else {
        emit comparisonCompleted(result.differences);
    }
}
