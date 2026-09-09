#include "executablecomparethread.h"

ExecutableCompareThread::ExecutableCompareThread(const QString& leftPath,
                                                 const QString& rightPath,
                                                 QObject* parent)
    : QThread(parent),
      leftPath_(leftPath),
      rightPath_(rightPath),
      cancelRequested_(false)
{
}

void ExecutableCompareThread::requestCancel()
{
    cancelRequested_.store(true);
}

void ExecutableCompareThread::run()
{
    const executablecompare::ExecutableCompareResult result =
        executablecompare::compareExecutables(
            leftPath_,
            rightPath_,
            [this]() { return cancelRequested_.load(); },
            [this](const executablecompare::ExecutableProgress& progress) {
                emit progressUpdated(progress.filesProcessed, progress.filesTotal);
            });
    if (result.canceled) {
        emit comparisonCanceled();
    } else if (!result.ok) {
        emit comparisonFailed(result.error);
    } else {
        emit comparisonCompleted(result);
    }
}
