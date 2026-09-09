#ifndef ARCHIVECOMPARETHREAD_H
#define ARCHIVECOMPARETHREAD_H

#include "archivecomparer.h"

#include <QThread>

#include <atomic>

class ArchiveCompareThread : public QThread {
    Q_OBJECT

public:
    ArchiveCompareThread(const QString& leftPath,
                         const QString& rightPath,
                         const archivecompare::ArchiveCompareOptions& options,
                         QObject* parent = 0);

    void requestCancel();

signals:
    void progressUpdated(const QString& phase,
                         quint64 entriesTotal,
                         quint64 entriesProcessed);
    void comparisonCompleted(
        const QVector<archivecompare::ArchiveDifference>& differences);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    archivecompare::ArchiveCompareOptions options_;
    std::atomic_bool cancelRequested_;
};

#endif // ARCHIVECOMPARETHREAD_H
