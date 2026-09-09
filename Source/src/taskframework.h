#ifndef TASKFRAMEWORK_H
#define TASKFRAMEWORK_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QFile>
#include <QObject>
#include <QString>
#include <QVector>

#include <functional>
#include <memory>
#include <atomic>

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

struct TaskResultChunk {
    quint64 offset = 0;
    QByteArray payload;
};

class TaskCancellation final {
public:
    void requestCancel();
    void requestPause();
    void resume();
    bool isCancelRequested() const;
    bool isPauseRequested() const;
    bool waitIfPaused();

private:
    std::atomic_bool cancelRequested_{false};
    std::atomic_bool pauseRequested_{false};
};

class TaskMemoryBudget final {
public:
    explicit TaskMemoryBudget(quint64 limitBytes = 0);

    quint64 limitBytes() const;
    quint64 usedBytes() const;
    quint64 peakBytes() const;
    bool reserve(quint64 bytes);
    void release(quint64 bytes);

private:
    quint64 limitBytes_;
    std::atomic<quint64> usedBytes_{0};
    std::atomic<quint64> peakBytes_{0};
};

class TaskResultSink {
public:
    virtual ~TaskResultSink() = default;
    virtual bool append(quint64 offset, const QByteArray &payload) = 0;
    virtual QByteArray readAll() const = 0;
    virtual QVector<TaskResultChunk> chunks() const = 0;
    virtual QByteArray readRange(quint64 offset, quint64 length) const = 0;
    virtual quint64 sizeBytes() const = 0;
    virtual bool finalize() = 0;
    virtual bool isFinalized() const = 0;
    virtual QString errorString() const = 0;
};

class TaskResultViewModel final {
public:
    QVector<TaskResultChunk> chunksInRange(const TaskResultSink &sink,
                                           quint64 offset,
                                           quint64 length) const;
    QByteArray dataInRange(const TaskResultSink &sink,
                           quint64 offset,
                           quint64 length) const;
};

class InMemoryResultSink final : public TaskResultSink {
public:
    explicit InMemoryResultSink(TaskMemoryBudget *budget = nullptr);
    ~InMemoryResultSink() override;

    bool append(quint64 offset, const QByteArray &payload) override;
    QByteArray readAll() const override;
    QVector<TaskResultChunk> chunks() const override;
    QByteArray readRange(quint64 offset, quint64 length) const override;
    quint64 sizeBytes() const override;
    bool finalize() override;
    bool isFinalized() const override;
    QString errorString() const override;

private:
    struct Entry { quint64 offset; QByteArray payload; };
    QVector<Entry> entries_;
    TaskMemoryBudget *budget_ = nullptr;
    quint64 bytes_ = 0;
    bool finalized_ = false;
    mutable QString error_;
};

class SegmentedFileResultSink final : public TaskResultSink {
public:
    explicit SegmentedFileResultSink(const QString &path);

    bool append(quint64 offset, const QByteArray &payload) override;
    QByteArray readAll() const override;
    QVector<TaskResultChunk> chunks() const override;
    QByteArray readRange(quint64 offset, quint64 length) const override;
    quint64 sizeBytes() const override;
    bool finalize() override;
    bool isFinalized() const override;
    bool validate() const;
    QString errorString() const override;
    QString path() const;

private:
    QString path_;
    mutable quint64 bytes_ = 0;
    bool finalized_ = false;
    mutable QString error_;
};

class TaskContext final {
public:
    TaskContext(TaskCancellation &cancellation,
                TaskMemoryBudget &memory,
                TaskResultSink &sink,
                std::function<void(const TaskProgress &)> progressCallback = {});

    TaskCancellation &cancellation();
    TaskMemoryBudget &memory();
    TaskResultSink &sink();
    bool reportProgress(QString phase, quint64 current, quint64 total);
    bool waitIfPaused();
    const TaskProgress &progress() const;

private:
    TaskCancellation &cancellation_;
    TaskMemoryBudget &memory_;
    TaskResultSink &sink_;
    std::function<void(const TaskProgress &)> progressCallback_;
    TaskProgress progress_;
    QElapsedTimer timer_;
};

using TaskWork = std::function<bool(TaskContext &)>;

class CompareTaskController final : public QObject {
    Q_OBJECT
public:
    explicit CompareTaskController(QObject *parent = nullptr);
    static TaskSummary execute(const TaskWork &work,
                               TaskCancellation &cancellation,
                               TaskMemoryBudget &memory,
                               TaskResultSink &sink,
                               std::function<void(const TaskProgress &)> progressCallback = {});
    TaskSummary run(const TaskWork &work);
    void requestCancel();
    void requestPause();
    void resume();
    bool setMemoryLimit(quint64 limitBytes);
    bool setResultSink(std::unique_ptr<TaskResultSink> sink);
    TaskState state() const;
    const TaskSummary &summary() const;
    TaskCancellation &cancellation();

signals:
    void stateChanged(comparetask::TaskState state);
    void progressChanged(const comparetask::TaskProgress &progress);
    void resultChunkReady(quint64 offset, quint64 length);
    void completed(const comparetask::TaskSummary &summary);
    void failed(const QString &message);

private:
    void setState(TaskState state);
    TaskCancellation cancellation_;
    std::unique_ptr<TaskMemoryBudget> memory_;
    quint64 memoryLimit_ = 64 * 1024 * 1024;
    std::unique_ptr<TaskResultSink> sink_;
    TaskState state_ = TaskState::Created;
    TaskSummary summary_;
};

class TaskScheduler final {
public:
    explicit TaskScheduler(int maxConcurrent = 1);
    bool enqueue(const TaskWork &work);
    QVector<TaskSummary> runAll();
    int maxConcurrent() const;
    int queuedCount() const;

private:
    int maxConcurrent_;
    QVector<TaskWork> queue_;
};

class CompareAdapter {
public:
    enum class Kind { Binary, Text, Folder };
    virtual ~CompareAdapter() = default;
    virtual Kind kind() const = 0;
    virtual bool open(const QString &left, const QString &right, QString *error = nullptr) = 0;
    virtual bool run(TaskContext &context) = 0;
};

class BinaryCompareAdapter final : public CompareAdapter {
public:
    Kind kind() const override;
    bool open(const QString &left, const QString &right, QString *error = nullptr) override;
    bool run(TaskContext &context) override;

private:
    QString left_;
    QString right_;
};

class TextCompareAdapter final : public CompareAdapter {
public:
    Kind kind() const override;
    bool open(const QString &left, const QString &right, QString *error = nullptr) override;
    bool run(TaskContext &context) override;

private:
    QString left_;
    QString right_;
};

class FolderCompareAdapter final : public CompareAdapter {
public:
    Kind kind() const override;
    bool open(const QString &left, const QString &right, QString *error = nullptr) override;
    bool run(TaskContext &context) override;

private:
    QString left_;
    QString right_;
};

} // namespace comparetask

Q_DECLARE_METATYPE(comparetask::TaskState)
Q_DECLARE_METATYPE(comparetask::TaskProgress)
Q_DECLARE_METATYPE(comparetask::TaskSummary)

#endif // TASKFRAMEWORK_H
