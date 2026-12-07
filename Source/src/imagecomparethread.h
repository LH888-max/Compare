#ifndef IMAGECOMPARETHREAD_H
#define IMAGECOMPARETHREAD_H

#include "imagecomparer.h"
#include "taskframework.h"

#include <QThread>

class ImageCompareThread : public QThread {
    Q_OBJECT

public:
    ImageCompareThread(const QString& leftPath,
                       const QString& rightPath,
                       const imagecompare::ImageCompareOptions& options,
                       QObject* parent = 0);
    ~ImageCompareThread() override { requestCancel(); wait(); }

    void requestCancel();
    bool cancelRequested() const { return cancellation_.isCancelRequested(); }
    const imagecompare::ImageCompareResult& result() const { return result_; }

signals:
    void progressUpdated(int rowsTotal, int rowsProcessed);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    imagecompare::ImageCompareOptions options_;
    comparetask::TaskCancellation cancellation_;
    imagecompare::ImageCompareResult result_;
};

#endif // IMAGECOMPARETHREAD_H
