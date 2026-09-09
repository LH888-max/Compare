#include "registrycomparethread.h"

RegistryCompareThread::RegistryCompareThread(
    const QString& leftPath,
    const QString& rightPath,
    const registrycompare::RegistryCompareOptions& options,
    QObject* parent)
    : QThread(parent),
      leftPath_(leftPath),
      rightPath_(rightPath),
      options_(options),
      cancelRequested_(false)
{
}

void RegistryCompareThread::requestCancel()
{
    cancelRequested_.store(true);
}

void RegistryCompareThread::run()
{
    const registrycompare::RegistryCompareResult result =
        registrycompare::compareRegistryExports(
            leftPath_, rightPath_, options_,
            [this]() { return cancelRequested_.load(); },
            [this](const registrycompare::RegistryProgress& progress) {
                emit progressUpdated(static_cast<int>(progress.phase),
                                     progress.bytesReadA, progress.bytesReadB,
                                     progress.sizeA, progress.sizeB,
                                     progress.entriesA + progress.entriesB,
                                     progress.differencesFound);
            });
    if (result.canceled) emit comparisonCanceled();
    else if (!result.ok) emit comparisonFailed(result.error);
    else emit comparisonCompleted(result);
}
