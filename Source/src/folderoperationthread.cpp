#include "folderoperationthread.h"

#include <QMutexLocker>

FolderOperationThread::FolderOperationThread(const folderoperation::Plan& plan,
                                             const QString& journalPath,
                                             qint64 blockSize,
                                             QObject* parent)
    : QThread(parent),
      plan_(plan),
      journalPath_(journalPath),
      blockSize_(blockSize),
      cancelRequested_(false),
      pauseRequested_(false)
{
}

void FolderOperationThread::requestCancel()
{
    cancelRequested_.store(true);
    pauseCondition_.wakeAll();
}

void FolderOperationThread::requestPause()
{
    pauseRequested_.store(true);
}

void FolderOperationThread::resumeOperations()
{
    pauseRequested_.store(false);
    pauseCondition_.wakeAll();
}

folderoperation::Plan FolderOperationThread::plan() const
{
    return plan_;
}

void FolderOperationThread::run()
{
    const folderoperation::Result result = folderoperation::executePlan(
        &plan_,
        journalPath_,
        blockSize_,
        [this]() {
            if (!pauseRequested_.load()) {
                return !cancelRequested_.load();
            }
            emit pauseStateChanged(true);
            QMutexLocker locker(&pauseMutex_);
            while (pauseRequested_.load() && !cancelRequested_.load()) {
                pauseCondition_.wait(&pauseMutex_);
            }
            emit pauseStateChanged(false);
            return !cancelRequested_.load();
        },
        [this]() { return cancelRequested_.load(); },
        [this](const folderoperation::Progress& progress) {
            emit progressUpdated(progress.operationsTotal,
                                 progress.operationsCompleted,
                                 progress.bytesTotal,
                                 progress.bytesCompleted,
                                 progress.currentPath,
                                 progress.currentAction);
        });
    if (result.canceled) {
        emit operationsCanceled();
    } else if (!result.ok) {
        emit operationsFailed(result.error);
    } else {
        emit operationsCompleted();
    }
}

