#ifndef BFC_FILEWATCHSERVICE_H
#define BFC_FILEWATCHSERVICE_H

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace comparetask {

// Lightweight Win32 ReadDirectoryChangesW + OVERLAPPED + IOCP watcher with
// per-session debouncing and deterministic handle teardown:
// - One directory handle per unique watched directory (recursive trees use 1 handle)
// - Idle 0% CPU (blocked on GetQueuedCompletionStatus)
// - Synchronous handle release on unwatchSession()/clear()/destruction
class FileWatchService final : public QObject {
    Q_OBJECT

public:
    explicit FileWatchService(QObject* parent = nullptr);
    ~FileWatchService() override;

    FileWatchService(const FileWatchService&) = delete;
    FileWatchService& operator=(const FileWatchService&) = delete;

    void setDebounceMs(int ms);
    int debounceMs() const { return debounceMs_; }

    void watchSession(const QString& sessionId, const QStringList& paths);
    void unwatchSession(const QString& sessionId);
    void clear();

    int activeWatchHandleCount() const;
    int watchedSessionCount() const;

signals:
    void sessionPathsChanged(const QString& sessionId, const QStringList& changedPaths);

protected:
    void timerEvent(QTimerEvent* event) override;

private:
    struct SessionDirInterest {
        QString sessionId;
        bool watchSubtree = false;
        QString rootPath;
        QHash<QString, QString> fileNamesToFullPath; // case-folded fileName -> fullPath
    };

    struct DesiredDirSpec {
        QString dirKey;
        QString nativeDirPath;
        bool watchSubtree = false;
        std::vector<SessionDirInterest> interests;
    };

    struct SessionSpec {
        QStringList paths;
    };

    void rebuildDesiredAndSync();
    void ensureWorkerStartedLocked();
    void shutdownWorker();
    void workerLoop();
    void enqueueSessionEvents(const QHash<QString, QStringList>& hits);
    void flushDebouncedEvents();

    int debounceTimerId_ = 0;
    int debounceMs_ = 250;
    QHash<QString, SessionSpec> sessionSpecs_;
    QHash<QString, QSet<QString>> pendingChangedPaths_;

    mutable std::mutex mutex_;
    std::condition_variable reconcileCv_;
    std::uint64_t desiredGeneration_ = 0;
    std::uint64_t appliedGeneration_ = 0;
    bool stopping_ = false;
    QHash<QString, DesiredDirSpec> desiredDirs_;
    std::atomic<int> activeHandleCount_{0};

    struct PlatformState;
    std::unique_ptr<PlatformState> platform_;
    std::jthread workerThread_;
};

} // namespace comparetask

#endif // BFC_FILEWATCHSERVICE_H
