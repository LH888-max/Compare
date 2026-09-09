#include "textcomparethread.h"

TextCompareThread::TextCompareThread(
    const QString& leftPath,
    const QString& rightPath,
    const textcompare::TextCompareOptions& options,
    QObject* parent)
    : QThread(parent),
      leftPath_(leftPath),
      rightPath_(rightPath),
      options_(options),
      cancelRequested_(false)
{
}

void TextCompareThread::requestCancel()
{
    cancelRequested_.store(true);
}

void TextCompareThread::run()
{
    textcompare::TextCompareResult result;
    comparetask::TaskCancellation cancellation;
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::InMemoryResultSink sink(&memory);
    comparetask::CompareTaskController::execute(
        [this, &result](comparetask::TaskContext& context) {
            result = textcompare::compareTextFiles(
                leftPath_,
                rightPath_,
                options_,
                [this]() { return cancelRequested_.load(); },
                [this](const textcompare::TextProgress& progress) {
                    emit progressUpdated(progress.sizeA,
                                         progress.sizeB,
                                         progress.bytesReadA,
                                         progress.bytesReadB,
                                         progress.differencesFound);
                });
            if (result.ok) {
                const QByteArray summary = QByteArrayLiteral("differences=")
                    + QByteArray::number(result.differences.size());
                if (!context.sink().append(0, summary)) return false;
            }
            return result.ok || result.canceled;
        },
        cancellation,
        memory,
        sink);

    if (result.canceled) {
        emit comparisonCanceled();
    } else if (!result.ok) {
        emit comparisonFailed(result.error);
    } else {
        emit comparisonCompleted(result.equal,
                                 result.maxDifferencesReached,
                                 result.progress.differencesFound,
                                 result.differences);
    }
}
