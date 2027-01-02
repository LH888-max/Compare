#ifndef BFC_FOLDERACTIONEXECUTOR_INTERNAL_H
#define BFC_FOLDERACTIONEXECUTOR_INTERNAL_H

#include "folderactionexecutor.h"

#include <QMessageBox>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QWaitCondition>

#include <atomic>

struct FolderActionExecutor::OperationPauseGate {
    QMutex mutex;
    QWaitCondition cv;
    std::atomic_bool paused{false};
    std::atomic_bool canceled{false};

    void requestPause()
    {
        QMutexLocker locker(&mutex);
        paused.store(true, std::memory_order_release);
    }

    void resume()
    {
        QMutexLocker locker(&mutex);
        paused.store(false, std::memory_order_release);
        cv.wakeAll();
    }

    void cancel()
    {
        QMutexLocker locker(&mutex);
        canceled.store(true, std::memory_order_release);
        paused.store(false, std::memory_order_release);
        cv.wakeAll();
    }
};

struct FolderActionExecutor::OperationErrorGate {
    QMutex mutex;
    QWaitCondition cv;
    bool waiting = false;
    bool canceled = false;
    folderoperation::ErrorResolution resolution = folderoperation::ErrorResolution::Abort;
    QPointer<QMessageBox> activeDialog;

    void cancel()
    {
        QPointer<QMessageBox> dlg;
        {
            QMutexLocker locker(&mutex);
            canceled = true;
            waiting = false;
            resolution = folderoperation::ErrorResolution::Abort;
            dlg = activeDialog;
            cv.wakeAll();
        }
        if (dlg) dlg->reject();
    }
};

#endif // BFC_FOLDERACTIONEXECUTOR_INTERNAL_H
