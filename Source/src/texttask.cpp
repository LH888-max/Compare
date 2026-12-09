#include "texttask.h"

#include <QFileInfo>

namespace texttask {

bool validateRequest(const TextTaskRequest& request, QString* error)
{
    if (request.taskId.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("文本任务标识不能为空。");
        return false;
    }
    if (request.sessionId.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("文本会话标识不能为空。");
        return false;
    }
    if (request.generation == 0) {
        if (error) *error = QStringLiteral("文本任务代数无效。");
        return false;
    }
    const QFileInfo left(request.leftPath);
    const QFileInfo right(request.rightPath);
    if (!left.exists() || !right.exists() || !left.isFile() || !right.isFile()) {
        if (error) *error = QStringLiteral("左右输入必须是存在的普通文本文件。");
        return false;
    }
    return true;
}

TextTaskResult executeTask(const TextTaskRequest& request,
                           const std::atomic_bool& canceled,
                           const StateCallback& onState,
                           const ProgressCallback& onProgress)
{
    textcompare::TextCompareResult result;
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::MemorySink sink(&memory);
    comparetask::TaskCancellation token;
    if (canceled.load(std::memory_order_acquire)) {
        token.requestCancel();
    }
    if (onState) {
        onState(comparetask::TaskState::Queued);
        onState(comparetask::TaskState::Running);
    }
    comparetask::TaskSummary taskSummary = comparetask::CompareTaskController::execute(
        [&](comparetask::TaskContext& context) {
            if (canceled.load(std::memory_order_acquire)) {
                token.requestCancel();
                return false;
            }
            comparetask::TextCompareAdapter adapter;
            QString error;
            if (!validateRequest(request, &error)
                || !adapter.open(request.leftPath, request.rightPath, &error)) {
                result.ok = false;
                result.error = error;
                return false;
            }
            adapter.setOptions(request.options);
            adapter.setProgressCallback(
                [&](const textcompare::TextProgress& progress) {
                    if (canceled.load(std::memory_order_acquire)) {
                        token.requestCancel();
                        return;
                    }
                    if (onProgress) {
                        onProgress(progress);
                    }
                });
            const bool completed = adapter.run(context);
            result = adapter.result();
            if (canceled.load(std::memory_order_acquire)) {
                token.requestCancel();
            }
            return completed || result.canceled;
        },
        token,
        memory,
        sink);
    if (canceled.load(std::memory_order_acquire)
        || taskSummary.state == comparetask::TaskState::Canceled) {
        taskSummary.state = comparetask::TaskState::Canceled;
        result.ok = false;
        result.canceled = true;
        result.error.clear();
    } else if (taskSummary.state == comparetask::TaskState::Failed && !result.error.isEmpty()) {
        taskSummary.error = result.error;
    }
    if (onState) {
        onState(taskSummary.state);
    }
    return {request.taskId, request.sessionId, request.generation, taskSummary, result};
}

} // namespace texttask
