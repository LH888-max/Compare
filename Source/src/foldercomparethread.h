#ifndef FOLDERCOMPARETHREAD_H
#define FOLDERCOMPARETHREAD_H

#include "foldercomparer.h"
#include "taskframework.h"

#include <QThread>

#include <atomic>

class FolderCompareThread : public QThread {
    Q_OBJECT

public:
    FolderCompareThread(const QString& leftRoot,
                        const QString& rightRoot,
                        const foldercompare::FolderCompareOptions& options,
                        QObject* parent = 0);

    void requestCancel();

signals:
    void progressUpdated(bool enumerating,
                         quint64 filesTotal,
                         quint64 filesProcessed,
                         quint64 bytesTotal,
                         quint64 bytesCompared);
    void comparisonCompleted(const QVector<foldercompare::FolderEntry>& entries);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

protected:
    void run() override;

private:
    QString leftRoot_;
    QString rightRoot_;
    foldercompare::FolderCompareOptions options_;
    std::atomic_bool cancelRequested_;
};

#endif // FOLDERCOMPARETHREAD_H
