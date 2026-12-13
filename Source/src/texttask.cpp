#include "texttask.h"

#include <QElapsedTimer>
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
    comparetask::TaskSummary taskSummary;
    QElapsedTimer timer;
    timer.start();

    if (onState) {
        onState(comparetask::TaskState::Queued);
        onState(comparetask::TaskState::Running);
    }

    if (canceled.load(std::memory_order_acquire)) {
        taskSummary.state = comparetask::TaskState::Canceled;
        taskSummary.progress.elapsedMs = timer.elapsed();
        result.ok = false;
        result.canceled = true;
        result.error.clear();
        if (onState) {
            onState(taskSummary.state);
        }
        return {request.taskId, request.sessionId, request.generation, taskSummary, result};
    }

    QString error;
    if (!validateRequest(request, &error)) {
        result.ok = false;
        result.error = error;
        taskSummary.state = comparetask::TaskState::Failed;
        taskSummary.error = error;
        taskSummary.progress.elapsedMs = timer.elapsed();
        if (onState) {
            onState(taskSummary.state);
        }
        return {request.taskId, request.sessionId, request.generation, taskSummary, result};
    }

    result = textcompare::compareTextFiles(
        request.leftPath,
        request.rightPath,
        request.options,
        [&canceled]() { return canceled.load(std::memory_order_acquire); },
        [&](const textcompare::TextProgress& progress) {
            taskSummary.progress.phase = QStringLiteral("比较文本");
            taskSummary.progress.current = qMax(progress.bytesReadA, progress.bytesReadB);
            taskSummary.progress.total = qMax(progress.sizeA, progress.sizeB);
            taskSummary.progress.elapsedMs = timer.elapsed();
            if (onProgress) {
                onProgress(progress);
            }
        });

    taskSummary.progress.current = qMax(result.progress.bytesReadA, result.progress.bytesReadB);
    taskSummary.progress.total = qMax(result.progress.sizeA, result.progress.sizeB);
    taskSummary.progress.elapsedMs = timer.elapsed();

    if (canceled.load(std::memory_order_acquire) || result.canceled) {
        taskSummary.state = comparetask::TaskState::Canceled;
        result.ok = false;
        result.canceled = true;
        result.error.clear();
    } else if (result.ok) {
        taskSummary.state = comparetask::TaskState::Completed;
        taskSummary.progress.phase = QStringLiteral("完成");
    } else {
        taskSummary.state = comparetask::TaskState::Failed;
        taskSummary.error = result.error;
    }

    if (onState) {
        onState(taskSummary.state);
    }
    return {request.taskId, request.sessionId, request.generation, taskSummary, result};
}

} // namespace texttask
