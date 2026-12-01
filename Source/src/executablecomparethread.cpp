#include "executablecomparethread.h"

ExecutableCompareThread::ExecutableCompareThread(const QString& leftPath,
                                                 const QString& rightPath,
                                                 QObject* parent)
    : QThread(parent),
      leftPath_(leftPath),
      rightPath_(rightPath)
{
}

void ExecutableCompareThread::requestCancel()
{
    cancellation_.requestCancel();
}

void ExecutableCompareThread::run()
{
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::MemorySink sink(&memory);
    const auto summary = comparetask::CompareTaskController::execute(
        [this](comparetask::TaskContext&) {
            result_ = executablecompare::compareExecutables(
                leftPath_, rightPath_,
                [this]() { return cancellation_.isCancelRequested(); },
                [this](const executablecompare::ExecutableProgress& progress) {
                    emit progressUpdated(progress.filesProcessed, progress.filesTotal);
                });
            return result_.ok;
        },
        cancellation_, memory, sink);
    if (summary.state == comparetask::TaskState::Canceled) {
        result_.ok = false;
        result_.canceled = true;
    } else if (summary.state == comparetask::TaskState::Failed) {
        result_.ok = false;
        if (result_.error.isEmpty()) result_.error = QStringLiteral("无法完成可执行文件比较。");
    }
}
