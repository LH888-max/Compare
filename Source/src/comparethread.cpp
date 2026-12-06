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
      options_(options)
{
}

void CompareThread::requestCancel()
{
    cancellation_.requestCancel();
}

void CompareThread::run()
{
    const QByteArray pathAUtf8 = pathA_.toUtf8();
    const QByteArray pathBUtf8 = pathB_.toUtf8();

    bincompare::CompareResult result;
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::MemorySink sink(&memory);
    const comparetask::TaskSummary taskSummary = comparetask::CompareTaskController::execute(
        [this, &result, &pathAUtf8, &pathBUtf8](comparetask::TaskContext& context) {
            result = bincompare::compareFiles(
                pathAUtf8.constData(),
                pathBUtf8.constData(),
                options_,
                [this]() {
                    return cancellation_.isCancelRequested();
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
        cancellation_,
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
        QString errMsg = QString::fromUtf8(result.error.c_str());
        if (errMsg.isEmpty()) errMsg = taskSummary.error;
        if (errMsg.isEmpty()) errMsg = QString::fromUtf8("比较过程中发生未知错误");
        emit compareFailed(errMsg,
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
