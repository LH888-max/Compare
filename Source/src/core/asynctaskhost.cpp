#include "asynctaskhost.h"
#include "i18n.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QPointer>

#include <chrono>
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
            outcome_.error = i18n::tr("后台任务执行时发生未知异常。");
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

bool AsyncTaskHost::shouldEmitProgress(std::atomic<qint64>& lastTickMs, bool isFinal)
{
    const qint64 nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count();
    if (isFinal) {
        lastTickMs.store(nowMs, std::memory_order_release);
        return true;
    }
    qint64 prevMs = lastTickMs.load(std::memory_order_acquire);
    while (true) {
        if (prevMs >= 0 && (nowMs - prevMs) < kProgressThrottleIntervalMs) {
            return false;
        }
        if (lastTickMs.compare_exchange_weak(
                prevMs, nowMs, std::memory_order_acq_rel, std::memory_order_acquire)) {
            return true;
        }
    }
}

bool AsyncTaskHost::start(WorkFunction work,
                          CompletionHandler onFinished,
                          ProgressHandler onProgress)
{
    if (running_ || worker_ != nullptr) {
        return false;
    }

    auto cancelFlag = std::make_shared<std::atomic_bool>(false);
    auto lastProgressTickMs = std::make_shared<std::atomic<qint64>>(-1);
    cancelFlag_ = cancelFlag;
    const QPointer<AsyncTaskHost> self(this);

    ProgressReporter reporter = [self, cancelFlag, lastProgressTickMs, onProgress](
                                    int current, int total, const QString& message) {
        if (cancelFlag->load(std::memory_order_acquire)) {
            return;
        }
        const bool isFinal = (total > 0 && current >= total);
        if (!shouldEmitProgress(*lastProgressTickMs, isFinal)) {
            return;
        }
        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(
            self.data(),
            [self, cancelFlag, onProgress, current, total, message]() {
                if (!self || cancelFlag != self->cancelFlag_
                    || cancelFlag->load(std::memory_order_acquire)) {
                    return;
                }
                emit self->progressUpdated(current, total, message);
                if (!self || cancelFlag != self->cancelFlag_
                    || cancelFlag->load(std::memory_order_acquire)) {
                    return;
                }
                if (onProgress) {
                    onProgress(current, total, message);
                }
            },
            Qt::QueuedConnection);
    };

    auto* thread = new WorkerThread(std::move(work), cancelFlag, std::move(reporter), this);
    const QPointer<WorkerThread> weakThread(thread);
    worker_ = thread;
    running_ = true;

    connect(thread, &QThread::finished, this, [self, thread, onFinished]() {
        if (!self || self->worker_ != thread) {
            thread->deleteLater();
            return;
        }
        const AsyncTaskOutcome result = thread->outcome();
        // Safety rule: clear handle before emitting signals or invoking user callback.
        self->worker_ = nullptr;
        self->running_ = false;
        thread->deleteLater();
        emit self->busyChanged(false);
        if (!self) {
            return;
        }
        emit self->taskFinished(result.ok, result.canceled, result.error);
        if (!self) {
            return;
        }
        if (onFinished) {
            onFinished(result);
        }
    });

    emit self->busyChanged(true);
    if (!self || !weakThread) {
        return false;
    }
    weakThread->start();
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
        active->setParent(nullptr);
        active->deleteLater();
        QCoreApplication::sendPostedEvents(active, QEvent::DeferredDelete);
    }
    cancelFlag_.reset();
}

void AsyncTaskHost::cancelAndDetach()
{
    requestCancel();
    if (worker_) {
        WorkerThread* active = worker_;
        worker_ = nullptr;
        running_ = false;
        active->disconnect(this);
        active->setParent(nullptr);
        connect(active, &QThread::finished, active, &QObject::deleteLater);
        if (active->isFinished()) {
            active->deleteLater();
        }
        emit busyChanged(false);
    }
    cancelFlag_.reset();
}

} // namespace comparetask
