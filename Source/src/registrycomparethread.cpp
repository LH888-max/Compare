#include "registrycomparethread.h"

RegistryCompareThread::RegistryCompareThread(
    const QString& leftPath,
    const QString& rightPath,
    const registrycompare::RegistryCompareOptions& options,
    QObject* parent)
    : QThread(parent),
      leftPath_(leftPath),
      rightPath_(rightPath),
      options_(options)
{
}

void RegistryCompareThread::requestCancel()
{
    cancellation_.requestCancel();
}

void RegistryCompareThread::run()
{
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::MemorySink sink(&memory);
    const auto summary = comparetask::CompareTaskController::execute(
        [this](comparetask::TaskContext&) {
            result_ = registrycompare::compareRegistryExports(
                leftPath_, rightPath_, options_,
                [this]() { return cancellation_.isCancelRequested(); },
                [this](const registrycompare::RegistryProgress& progress) {
                    emit progressUpdated(static_cast<int>(progress.phase),
                                         progress.bytesReadA, progress.bytesReadB,
                                         progress.sizeA, progress.sizeB,
                                         progress.entriesA + progress.entriesB,
                                         progress.differencesFound);
                });
            return result_.ok;
        },
        cancellation_, memory, sink);
    if (summary.state == comparetask::TaskState::Canceled) {
        result_.ok = false;
        result_.canceled = true;
    } else if (summary.state == comparetask::TaskState::Failed) {
        result_.ok = false;
        if (result_.error.isEmpty()) result_.error = QStringLiteral("无法完成注册表比较。");
    }
}
