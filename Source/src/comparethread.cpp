#include "comparethread.h"

#include <QByteArray>
#include <QVector>

CompareThread::CompareThread(const QString& pathA,
                             const QString& pathB,
                             const bincompare::CompareOptions& options,
                             QObject* parent)
    : QThread(parent),
      pathA_(pathA),
      pathB_(pathB),
      options_(options),
      cancelRequested_(false)
{
}

void CompareThread::requestCancel()
{
    cancelRequested_.store(true);
}

void CompareThread::run()
{
    const QByteArray pathAUtf8 = pathA_.toUtf8();
    const QByteArray pathBUtf8 = pathB_.toUtf8();

    bincompare::CompareResult result;
    comparetask::TaskCancellation cancellation;
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::InMemoryResultSink sink(&memory);
    comparetask::CompareTaskController::execute(
        [this, &result, &pathAUtf8, &pathBUtf8](comparetask::TaskContext& context) {
            result = bincompare::compareFiles(
                pathAUtf8.constData(),
                pathBUtf8.constData(),
                options_,
                [this]() {
                    return cancelRequested_.load();
                },
                [this](const bincompare::CompareProgress& progress) {
                    emit progressUpdated(progress.totalBytes,
                                         progress.bytesCompared,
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

    QVector<bincompare::DifferenceRange> differences;
    differences.reserve(static_cast<int>(result.differences.size()));
    for (std::size_t i = 0; i < result.differences.size(); ++i) {
        differences.push_back(result.differences[i]);
    }

    if (result.canceled) {
        emit compareCanceled(result.totalBytes,
                             result.bytesCompared,
                             differences);
    } else if (!result.ok) {
        emit compareFailed(QString::fromUtf8(result.error.c_str()),
                           result.totalBytes,
                           result.bytesCompared,
                           differences);
    } else {
        emit compareCompleted(result.totalBytes,
                              result.bytesCompared,
                              result.equal,
                              result.sizeDifferent,
                              result.maxDifferencesReached,
                              differences);
    }
}
