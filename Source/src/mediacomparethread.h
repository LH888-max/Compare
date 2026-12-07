#ifndef MEDIACOMPARETHREAD_H
#define MEDIACOMPARETHREAD_H

#include "mediacomparer.h"
#include "taskframework.h"

#include <QThread>

class MediaCompareThread : public QThread {
    Q_OBJECT

public:
    MediaCompareThread(const QString& leftPath,
                       const QString& rightPath,
                       QObject* parent = 0);
    ~MediaCompareThread() override { requestCancel(); wait(); }

    void requestCancel();
    bool cancelRequested() const { return cancellation_.isCancelRequested(); }
    const mediacompare::MediaCompareResult& result() const { return result_; }

signals:
    void progressUpdated(int filesProcessed, int filesTotal, quint64 metadataBytesRead);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    comparetask::TaskCancellation cancellation_;
    mediacompare::MediaCompareResult result_;
};

#endif // MEDIACOMPARETHREAD_H
