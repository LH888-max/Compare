#include "foldercomparethread.h"

FolderCompareThread::FolderCompareThread(
    const QString& leftRoot,
    const QString& rightRoot,
    const foldercompare::FolderCompareOptions& options,
    QObject* parent)
    : QThread(parent),
      leftRoot_(leftRoot),
      rightRoot_(rightRoot),
      options_(options),
      cancelRequested_(false)
{
}

void FolderCompareThread::requestCancel()
{
    cancelRequested_.store(true);
}

void FolderCompareThread::run()
{
    foldercompare::FolderCompareResult result;
    comparetask::TaskCancellation cancellation;
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::InMemoryResultSink sink(&memory);
    comparetask::CompareTaskController::execute(
        [this, &result](comparetask::TaskContext& context) {
            result = foldercompare::compareFolders(
                leftRoot_,
                rightRoot_,
                options_,
                [this]() { return cancelRequested_.load(); },
                [this](const foldercompare::FolderProgress& progress) {
                    emit progressUpdated(progress.enumerating,
                                         progress.filesTotal,
                                         progress.filesProcessed,
                                         progress.bytesTotal,
                                         progress.bytesCompared);
                });
            if (result.ok) {
                const QByteArray summary = QByteArrayLiteral("entries=")
                    + QByteArray::number(result.entries.size());
                if (!context.sink().append(0, summary)) return false;
            }
            return result.ok || result.canceled;
        },
        cancellation,
        memory,
        sink);

    if (result.canceled) {
        emit comparisonCanceled();
    } else if (!result.ok) {
        emit comparisonFailed(result.error);
    } else {
        emit comparisonCompleted(result.entries);
    }
}
