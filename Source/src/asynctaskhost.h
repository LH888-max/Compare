#ifndef ASYNCTASKHOST_H
#define ASYNCTASKHOST_H

#include <QObject>
#include <QString>
#include <QThread>

#include <atomic>
#include <functional>
#include <memory>

namespace comparetask {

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

    explicit AsyncTaskHost(QObject* parent = nullptr);
    ~AsyncTaskHost() override;

    bool isRunning() const;
    bool isCancelRequested() const;

    bool start(WorkFunction work,
               CompletionHandler onFinished = {},
               ProgressHandler onProgress = {});

    void requestCancel();
    void cancelAndWait();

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

#endif // ASYNCTASKHOST_H
