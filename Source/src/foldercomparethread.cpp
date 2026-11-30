#include "foldercomparethread.h"

FolderCompareThread::FolderCompareThread(
    const QString& leftRoot,
    const QString& rightRoot,
    const foldercompare::FolderCompareOptions& options,
    QObject* parent)
    : QThread(parent),
      leftRoot_(leftRoot),
      rightRoot_(rightRoot),
      options_(options)
{
}

void FolderCompareThread::requestCancel()
{
    cancellation_.requestCancel();
}

void FolderCompareThread::run()
{
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::MemorySink sink(&memory);
    const auto summary = comparetask::CompareTaskController::execute(
        [this](comparetask::TaskContext& context) {
            comparetask::FolderCompareAdapter adapter;
            if (!adapter.open(leftRoot_, rightRoot_, &result_.error)) return false;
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
        if (result_.error.isEmpty()) result_.error = QStringLiteral("无法完成文件夹比较。");
    }
}
