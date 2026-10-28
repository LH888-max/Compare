#include "textcomparethread.h"

TextCompareThread::TextCompareThread(
    const texttask::TextTaskRequest& request,
    QObject* parent)
    : QThread(parent),
      request_(request)
{
    qRegisterMetaType<comparetask::TaskState>("comparetask::TaskState");
    qRegisterMetaType<comparetask::TaskSummary>("comparetask::TaskSummary");
    qRegisterMetaType<texttask::TextTaskResult>("texttask::TextTaskResult");
}

void TextCompareThread::requestCancel()
{
    cancellation_.requestCancel();
}

void TextCompareThread::emitTaskState(comparetask::TaskState state)
{
    emit taskStateChanged(request_.taskId,
                          request_.sessionId,
                          request_.generation,
                          state);
}

void TextCompareThread::run()
{
    textcompare::TextCompareResult result;
    comparetask::TaskSummary taskSummary;
    comparetask::TaskMemoryBudget memory(64 * 1024 * 1024);
    comparetask::MemorySink sink(&memory);
    emitTaskState(comparetask::TaskState::Queued);
    emitTaskState(comparetask::TaskState::Running);
    QString requestError;
    if (!texttask::validateRequest(request_, &requestError)) {
        result.ok = false;
        result.error = requestError;
        taskSummary.state = comparetask::TaskState::Failed;
        taskSummary.error = requestError;
        emitTaskState(taskSummary.state);
        emit resultReady({request_.taskId, request_.sessionId, request_.generation,
                          taskSummary, result});
        return;
    }
    taskSummary = comparetask::CompareTaskController::execute(
        [this, &result](comparetask::TaskContext& context) {
            comparetask::TextCompareAdapter adapter;
            QString error;
            if (!adapter.open(request_.leftPath, request_.rightPath, &error)) {
                result.ok = false;
                result.error = error;
                return false;
            }
            adapter.setOptions(request_.options);
            adapter.setProgressCallback(
                [this](const textcompare::TextProgress& progress) {
                    emit progressUpdated(request_.taskId,
                                         request_.sessionId,
                                         request_.generation,
                                         progress);
                });
            const bool completed = adapter.run(context);
            result = adapter.result();
            return completed || result.canceled;
        },
        cancellation_,
        memory,
        sink);
    emitTaskState(taskSummary.state);
    emit resultReady({request_.taskId, request_.sessionId, request_.generation,
                      taskSummary, result});
}
