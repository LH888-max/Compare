#include "tablecomparethread.h"
#include "tableadapter.h"

TableCompareThread::TableCompareThread(
    const QString& leftPath,
    const QString& rightPath,
    const tablecompare::TableCompareOptions& options,
    QObject* parent)
    : QThread(parent),
      leftPath_(leftPath),
      rightPath_(rightPath),
      options_(options)
{
}

void TableCompareThread::requestCancel()
{
    cancellation_.requestCancel();
}

void TableCompareThread::run()
{
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::MemorySink sink(&memory);
    const auto summary = comparetask::CompareTaskController::execute(
        [this](comparetask::TaskContext& context) {
            comparetask::TableCompareAdapter adapter;
            if (!adapter.open(leftPath_, rightPath_, &result_.error)) return false;
            result_ = adapter.compare(context, options_, [this](const auto& progress) {
                emit progressUpdated(progress);
            });
            return result_.ok;
        },
        cancellation_, memory, sink);
    if (summary.state == comparetask::TaskState::Canceled) {
        result_.ok = false;
        result_.canceled = true;
    } else if (summary.state == comparetask::TaskState::Failed) {
        result_.ok = false;
        if (result_.error.isEmpty()) result_.error = QStringLiteral("无法完成表格比较。");
    }
}
