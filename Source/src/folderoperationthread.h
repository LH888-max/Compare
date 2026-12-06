#ifndef FOLDEROPERATIONTHREAD_H
#define FOLDEROPERATIONTHREAD_H

#include "folderoperation.h"

#include <QMutex>
#include <QThread>
#include <QWaitCondition>

#include <atomic>

class FolderOperationThread : public QThread {
    Q_OBJECT

public:
    FolderOperationThread(const folderoperation::Plan& plan,
                          const QString& journalPath,
                          qint64 blockSize,
                          QObject* parent = 0);
    ~FolderOperationThread() override;

    void requestCancel();
    void requestPause();
    void resumeOperations();
    folderoperation::Plan plan() const;

signals:
    void progressUpdated(quint64 operationsTotal,
                         quint64 operationsCompleted,
                         quint64 bytesTotal,
                         quint64 bytesCompleted,
                         const QString& currentPath,
                         const QString& currentAction);
    void pauseStateChanged(bool paused);
    void operationsCompleted();
    void operationsCanceled();
    void operationsFailed(const QString& error);

protected:
    void run() override;

private:
    folderoperation::Plan plan_;
    QString journalPath_;
    qint64 blockSize_;
    std::atomic_bool cancelRequested_;
    std::atomic_bool pauseRequested_;
    mutable QMutex pauseMutex_;
    QWaitCondition pauseCondition_;
};

#endif // FOLDEROPERATIONTHREAD_H
