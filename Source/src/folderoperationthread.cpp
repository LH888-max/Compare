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

FolderOperationThread::~FolderOperationThread()
{
    requestCancel();
    wait();
}

void FolderOperationThread::requestCancel()
{
    QMutexLocker locker(&pauseMutex_);
    cancelRequested_.store(true);
    pauseCondition_.wakeAll();
}

void FolderOperationThread::requestPause()
{
    QMutexLocker locker(&pauseMutex_);
    pauseRequested_.store(true);
}

void FolderOperationThread::resumeOperations()
{
    QMutexLocker locker(&pauseMutex_);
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
            QMutexLocker locker(&pauseMutex_);
            if (!pauseRequested_.load()) {
                return !cancelRequested_.load();
            }
            locker.unlock();
            emit pauseStateChanged(true);
            locker.relock();
            while (pauseRequested_.load() && !cancelRequested_.load()) {
                pauseCondition_.wait(&pauseMutex_);
            }
            const bool shouldContinue = !cancelRequested_.load();
            locker.unlock();
            emit pauseStateChanged(false);
            return shouldContinue;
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

