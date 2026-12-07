#ifndef ARCHIVECOMPARETHREAD_H
#define ARCHIVECOMPARETHREAD_H

#include "archivecomparer.h"
#include "taskframework.h"

#include <QThread>

class ArchiveCompareThread : public QThread {
    Q_OBJECT

public:
    ArchiveCompareThread(const QString& leftPath,
                         const QString& rightPath,
                         const archivecompare::ArchiveCompareOptions& options,
                         QObject* parent = 0);
    ~ArchiveCompareThread() override { requestCancel(); wait(); }

    void requestCancel();
    bool cancelRequested() const { return cancellation_.isCancelRequested(); }
    const archivecompare::ArchiveCompareResult& result() const { return result_; }

signals:
    void progressUpdated(const QString& phase,
                         quint64 entriesTotal,
                         quint64 entriesProcessed);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    archivecompare::ArchiveCompareOptions options_;
    comparetask::TaskCancellation cancellation_;
    archivecompare::ArchiveCompareResult result_;
};

#endif // ARCHIVECOMPARETHREAD_H
