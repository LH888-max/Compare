#ifndef FOLDERCOPYTHREAD_H
#define FOLDERCOPYTHREAD_H

#include "foldercopy.h"

#include <QThread>

#include <atomic>

class FolderCopyThread : public QThread {
    Q_OBJECT

public:
    FolderCopyThread(const QVector<foldercopy::CopyOperation>& operations,
                     qint64 blockSize,
                     QObject* parent = 0);

    void requestCancel();

signals:
    void progressUpdated(quint64 filesTotal,
                         quint64 filesCopied,
                         quint64 bytesTotal,
                         quint64 bytesCopied,
                         const QString& currentPath);
    void copyCompleted();
    void copyCanceled();
    void copyFailed(const QString& error);

protected:
    void run() override;

private:
    QVector<foldercopy::CopyOperation> operations_;
    qint64 blockSize_;
    std::atomic_bool cancelRequested_;
};

#endif // FOLDERCOPYTHREAD_H
