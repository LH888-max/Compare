#ifndef IMAGECOMPARETHREAD_H
#define IMAGECOMPARETHREAD_H

#include "imagecomparer.h"

#include <QThread>

#include <atomic>

class ImageCompareThread : public QThread {
    Q_OBJECT

public:
    ImageCompareThread(const QString& leftPath,
                       const QString& rightPath,
                       const imagecompare::ImageCompareOptions& options,
                       QObject* parent = 0);

    void requestCancel();

signals:
    void progressUpdated(int rowsTotal, int rowsProcessed);
    void comparisonCompleted(const imagecompare::ImageCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    imagecompare::ImageCompareOptions options_;
    std::atomic_bool cancelRequested_;
};

#endif // IMAGECOMPARETHREAD_H
