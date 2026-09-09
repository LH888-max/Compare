#ifndef MEDIACOMPARETHREAD_H
#define MEDIACOMPARETHREAD_H

#include "mediacomparer.h"

#include <QThread>

#include <atomic>

class MediaCompareThread : public QThread {
    Q_OBJECT

public:
    MediaCompareThread(const QString& leftPath,
                       const QString& rightPath,
                       QObject* parent = 0);

    void requestCancel();

signals:
    void progressUpdated(int filesProcessed, int filesTotal, quint64 metadataBytesRead);
    void comparisonCompleted(const mediacompare::MediaCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    std::atomic_bool cancelRequested_;
};

#endif // MEDIACOMPARETHREAD_H
