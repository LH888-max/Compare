#include "asynctaskhost.h"

#include <QMetaObject>

#include <exception>

namespace comparetask {

class AsyncTaskHost::WorkerThread final : public QThread {
public:
    WorkerThread(WorkFunction work,
                 std::shared_ptr<std::atomic_bool> cancelFlag,
                 ProgressReporter reporter,
                 QObject* parent = nullptr)
        : QThread(parent),
          work_(std::move(work)),
          cancelFlag_(std::move(cancelFlag)),
          reporter_(std::move(reporter))
    {
    }

    const AsyncTaskOutcome& outcome() const { return outcome_; }

protected:
    void run() override
    {
        if (!work_) {
            outcome_.ok = true;
            return;
        }
        try {
            outcome_ = work_(*cancelFlag_, reporter_);
        } catch (const std::exception& ex) {
            outcome_.ok = false;
            outcome_.canceled = cancelFlag_->load(std::memory_order_acquire);
            outcome_.error = QString::fromUtf8(ex.what());
        } catch (...) {
            outcome_.ok = false;
            outcome_.canceled = cancelFlag_->load(std::memory_order_acquire);
            outcome_.error = QString::fromUtf8("后台任务执行时发生未知异常。");
        }
        if (cancelFlag_->load(std::memory_order_acquire) && !outcome_.ok) {
            outcome_.canceled = true;
        }
    }

private:
    WorkFunction work_;
    std::shared_ptr<std::atomic_bool> cancelFlag_;
    ProgressReporter reporter_;
    AsyncTaskOutcome outcome_;
};

AsyncTaskHost::AsyncTaskHost(QObject* parent)
    : QObject(parent)
{
}

AsyncTaskHost::~AsyncTaskHost()
{
    cancelAndWait();
}

bool AsyncTaskHost::isRunning() const
{
    return running_;
}

bool AsyncTaskHost::isCancelRequested() const
{
    return cancelFlag_ && cancelFlag_->load(std::memory_order_acquire);
}

bool AsyncTaskHost::start(WorkFunction work,
                          CompletionHandler onFinished,
                          ProgressHandler onProgress)
{
    if (running_ || worker_ != nullptr) {
        return false;
    }

    auto cancelFlag = std::make_shared<std::atomic_bool>(false);
    cancelFlag_ = cancelFlag;

    ProgressReporter reporter = [this, cancelFlag, onProgress](
                                    int current, int total, const QString& message) {
        if (cancelFlag->load(std::memory_order_acquire)) {
            return;
        }
        QMetaObject::invokeMethod(
            this,
            [this, cancelFlag, onProgress, current, total, message]() {
                if (cancelFlag != cancelFlag_ || cancelFlag->load(std::memory_order_acquire)) {
                    return;
                }
                emit progressUpdated(current, total, message);
                if (onProgress) {
                    onProgress(current, total, message);
                }
            },
            Qt::QueuedConnection);
    };

    auto* thread = new WorkerThread(std::move(work), cancelFlag, std::move(reporter), this);
    worker_ = thread;
    running_ = true;

    connect(thread, &QThread::finished, this, [this, thread, onFinished]() {
        const AsyncTaskOutcome result = thread->outcome();
        // Safety rule: clear handle before emitting signals or invoking user callback.
        if (worker_ == thread) {
            worker_ = nullptr;
            running_ = false;
        }
        thread->deleteLater();
        emit busyChanged(false);
        emit taskFinished(result.ok, result.canceled, result.error);
        if (onFinished) {
            onFinished(result);
        }
    });

    emit busyChanged(true);
    thread->start();
    return true;
}

void AsyncTaskHost::requestCancel()
{
    if (cancelFlag_) {
        cancelFlag_->store(true, std::memory_order_release);
    }
    if (worker_) {
        worker_->requestInterruption();
    }
}

void AsyncTaskHost::cancelAndWait()
{
    requestCancel();
    if (worker_) {
        WorkerThread* active = worker_;
        worker_ = nullptr;
        running_ = false;
        active->disconnect(this);
        active->quit();
        active->wait();
        delete active;
    }
    cancelFlag_.reset();
}

} // namespace comparetask
