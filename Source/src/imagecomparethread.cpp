#include "imagecomparethread.h"

ImageCompareThread::ImageCompareThread(
    const QString& leftPath,
    const QString& rightPath,
    const imagecompare::ImageCompareOptions& options,
    QObject* parent)
    : QThread(parent),
      leftPath_(leftPath),
      rightPath_(rightPath),
      options_(options),
      cancelRequested_(false)
{
}

void ImageCompareThread::requestCancel()
{
    cancelRequested_.store(true);
}

void ImageCompareThread::run()
{
    const imagecompare::ImageCompareResult result = imagecompare::compareImages(
        leftPath_,
        rightPath_,
        options_,
        [this]() { return cancelRequested_.load(); },
        [this](const imagecompare::ImageProgress& progress) {
            emit progressUpdated(progress.rowsTotal, progress.rowsProcessed);
        });
    if (result.canceled) {
        emit comparisonCanceled();
    } else if (!result.ok) {
        emit comparisonFailed(result.error);
    } else {
        emit comparisonCompleted(result);
    }
}
