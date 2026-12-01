#include "textmergethread.h"

TextMergeThread::TextMergeThread(const QString& basePath,
                                 const QString& leftPath,
                                 const QString& rightPath,
                                 const textmerge::TextMergeOptions& options,
                                 QObject* parent)
    : QThread(parent),
      basePath_(basePath),
      leftPath_(leftPath),
      rightPath_(rightPath),
      options_(options)
{
}

void TextMergeThread::requestCancel()
{
    cancellation_.requestCancel();
}

void TextMergeThread::run()
{
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::MemorySink sink(&memory);
    const auto summary = comparetask::CompareTaskController::execute(
        [this](comparetask::TaskContext&) {
            result_ = textmerge::mergeTextFiles(
                basePath_, leftPath_, rightPath_, options_,
                [this]() { return cancellation_.isCancelRequested(); },
                [this](const textmerge::TextMergeProgress& progress) {
                    emit progressUpdated(progress.totalInputBytes,
                                         progress.inputBytesRead,
                                         progress.conflictsFound);
                });
            return result_.ok;
        },
        cancellation_, memory, sink);
    if (summary.state == comparetask::TaskState::Canceled) {
        result_.ok = false;
        result_.canceled = true;
    } else if (summary.state == comparetask::TaskState::Failed) {
        result_.ok = false;
        if (result_.error.isEmpty()) result_.error = QStringLiteral("无法完成三方文本合并。");
    }
}
