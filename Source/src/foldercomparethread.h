#ifndef FOLDERCOMPARETHREAD_H
#define FOLDERCOMPARETHREAD_H

#include "foldercomparer.h"
#include "taskframework.h"

#include <QThread>

class FolderCompareThread : public QThread {
    Q_OBJECT

public:
    FolderCompareThread(const QString& leftRoot,
                        const QString& rightRoot,
                        const foldercompare::FolderCompareOptions& options,
                        QObject* parent = 0);
    ~FolderCompareThread() override { requestCancel(); wait(); }

    void requestCancel();
    bool cancelRequested() const { return cancellation_.isCancelRequested(); }
    const foldercompare::FolderCompareResult& result() const { return result_; }

signals:
    void progressUpdated(const foldercompare::FolderProgress& progress);

protected:
    void run() override;

private:
    QString leftRoot_;
    QString rightRoot_;
    foldercompare::FolderCompareOptions options_;
    comparetask::TaskCancellation cancellation_;
    foldercompare::FolderCompareResult result_;
};

#endif // FOLDERCOMPARETHREAD_H
