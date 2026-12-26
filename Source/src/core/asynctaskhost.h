#ifndef ASYNCTASKHOST_H
#define ASYNCTASKHOST_H

#include <QMetaType>
#include <QObject>
#include <QString>
#include <QThread>

#include <atomic>
#include <functional>
#include <memory>

namespace comparetask {

enum class TaskState {
    Created,
    Queued,
    Running,
    Pausing,
    Paused,
    CancelRequested,
    Canceled,
    Failed,
    Completed
};

struct TaskProgress {
    QString phase;
    quint64 current = 0;
    quint64 total = 0;
    double rate = 0.0;
    qint64 elapsedMs = 0;
};

struct TaskSummary {
    TaskState state = TaskState::Created;
    TaskProgress progress;
    QString error;
    quint64 resultBytes = 0;
};

struct AsyncTaskOutcome {
    bool ok = false;
    bool canceled = false;
    QString error;
};

class AsyncTaskHost final : public QObject {
    Q_OBJECT

public:
    using ProgressReporter = std::function<void(int current, int total, const QString& message)>;
    using WorkFunction = std::function<AsyncTaskOutcome(const std::atomic_bool& canceled,
                                                        const ProgressReporter& reportProgress)>;
    using CompletionHandler = std::function<void(const AsyncTaskOutcome& outcome)>;
    using ProgressHandler = std::function<void(int current, int total, const QString& message)>;

    static constexpr qint64 kProgressThrottleIntervalMs = 33;
    static bool shouldEmitProgress(std::atomic<qint64>& lastTickMs, bool isFinal = false);

    explicit AsyncTaskHost(QObject* parent = nullptr);
    ~AsyncTaskHost() override;

    bool isRunning() const;
    bool isCancelRequested() const;

    bool start(WorkFunction work,
               CompletionHandler onFinished = {},
               ProgressHandler onProgress = {});

    void requestCancel();
    void cancelAndWait();
    void cancelAndDetach();

signals:
    void busyChanged(bool running);
    void progressUpdated(int current, int total, const QString& message);
    void taskFinished(bool ok, bool canceled, const QString& error);

private:
    class WorkerThread;

    WorkerThread* worker_ = nullptr;
    std::shared_ptr<std::atomic_bool> cancelFlag_;
    bool running_ = false;
};

} // namespace comparetask

Q_DECLARE_METATYPE(comparetask::TaskState)
Q_DECLARE_METATYPE(comparetask::TaskProgress)
Q_DECLARE_METATYPE(comparetask::TaskSummary)

#endif // ASYNCTASKHOST_H
