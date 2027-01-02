#include "filewatchservice.h"

#include "winhandle.h"

#include <QDir>
#include <QFileInfo>
#include <QMetaObject>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <unordered_map>

namespace comparetask {

namespace {

constexpr int kMinDebounceMs = 10;
constexpr int kMaxDebounceMs = 5000;

#ifdef _WIN32
constexpr ULONG_PTR kReconcileKey = 1;
constexpr ULONG_PTR kShutdownKey = 2;
constexpr DWORD kWatchNotifyFilter =
    FILE_NOTIFY_CHANGE_FILE_NAME
    | FILE_NOTIFY_CHANGE_DIR_NAME
    | FILE_NOTIFY_CHANGE_SIZE
    | FILE_NOTIFY_CHANGE_LAST_WRITE
    | FILE_NOTIFY_CHANGE_CREATION;

struct DirWatchEntry {
    QString dirKey;
    QString nativeDirPath;
    bool watchSubtree = false;
    winraii::ScopedWinHandle handle;
    OVERLAPPED overlapped{};
    alignas(DWORD) std::array<std::byte, 16384> buffer{};
    bool pendingIo = false;
    bool closing = false;
};

bool issueRead(DirWatchEntry* entry)
{
    if (!entry || entry->closing || !entry->handle) {
        return false;
    }
    std::memset(&entry->overlapped, 0, sizeof(entry->overlapped));
    const BOOL ok = ReadDirectoryChangesW(
        entry->handle.get(),
        entry->buffer.data(),
        static_cast<DWORD>(entry->buffer.size()),
        entry->watchSubtree ? TRUE : FALSE,
        kWatchNotifyFilter,
        nullptr,
        &entry->overlapped,
        nullptr);
    if (ok) {
        entry->pendingIo = true;
        return true;
    }
    entry->pendingIo = false;
    return false;
}
#endif

QString normalizeDirKey(const QString& dirPath)
{
    QString clean = QDir::cleanPath(dirPath);
    while (clean.size() > 3 && clean.endsWith(QLatin1Char('/'))) {
        clean.chop(1);
    }
    return clean.toCaseFolded();
}

} // namespace

struct FileWatchService::PlatformState {
#ifdef _WIN32
    winraii::ScopedWinHandle iocp;
#endif
};

FileWatchService::FileWatchService(QObject* parent)
    : QObject(parent),
      platform_(std::make_unique<PlatformState>())
{
}

FileWatchService::~FileWatchService()
{
    if (debounceTimerId_ != 0) {
        killTimer(debounceTimerId_);
        debounceTimerId_ = 0;
    }
    shutdownWorker();
}

void FileWatchService::setDebounceMs(int ms)
{
    debounceMs_ = std::clamp(ms, kMinDebounceMs, kMaxDebounceMs);
    if (debounceTimerId_ != 0) {
        killTimer(debounceTimerId_);
        debounceTimerId_ = startTimer(debounceMs_);
    }
}

void FileWatchService::timerEvent(QTimerEvent* event)
{
    Q_UNUSED(event);
    if (debounceTimerId_ != 0) {
        killTimer(debounceTimerId_);
        debounceTimerId_ = 0;
    }
    flushDebouncedEvents();
}

void FileWatchService::watchSession(const QString& sessionId, const QStringList& paths)
{
    if (sessionId.isEmpty()) {
        return;
    }
    QStringList cleaned;
    QSet<QString> seen;
    for (const QString& raw : paths) {
        const QString trimmed = QDir::cleanPath(raw.trimmed());
        if (trimmed.isEmpty()) {
            continue;
        }
        const QString key = trimmed.toCaseFolded();
        if (seen.contains(key)) {
            continue;
        }
        seen.insert(key);
        cleaned.append(trimmed);
    }
    if (cleaned.isEmpty()) {
        unwatchSession(sessionId);
        return;
    }
    const auto existing = sessionSpecs_.constFind(sessionId);
    if (existing != sessionSpecs_.constEnd() && existing->paths == cleaned) {
        return;
    }
    sessionSpecs_.insert(sessionId, SessionSpec{cleaned});
    rebuildDesiredAndSync();
}

void FileWatchService::unwatchSession(const QString& sessionId)
{
    if (sessionId.isEmpty()) {
        return;
    }
    pendingChangedPaths_.remove(sessionId);
    if (sessionSpecs_.remove(sessionId) == 0) {
        return;
    }
    rebuildDesiredAndSync();
}

void FileWatchService::clear()
{
    pendingChangedPaths_.clear();
    if (debounceTimerId_ != 0) {
        killTimer(debounceTimerId_);
        debounceTimerId_ = 0;
    }
    if (sessionSpecs_.isEmpty()) {
        return;
    }
    sessionSpecs_.clear();
    rebuildDesiredAndSync();
}

int FileWatchService::activeWatchHandleCount() const
{
    return activeHandleCount_.load(std::memory_order_acquire);
}

int FileWatchService::watchedSessionCount() const
{
    return sessionSpecs_.size();
}

void FileWatchService::rebuildDesiredAndSync()
{
    QHash<QString, DesiredDirSpec> nextDesired;

    for (auto it = sessionSpecs_.cbegin(); it != sessionSpecs_.cend(); ++it) {
        const QString& sid = it.key();
        // Per-session aggregation per watched directory
        QHash<QString, SessionDirInterest> sessionDirs;
        for (const QString& path : it.value().paths) {
            const QFileInfo info(path);
            QString watchDir;
            bool isDirWatch = false;
            QString targetFileName;
            if (info.exists() && info.isDir()) {
                watchDir = info.absoluteFilePath();
                isDirWatch = true;
            } else {
                const QDir parentDir = info.absoluteDir();
                if (!parentDir.exists()) {
                    continue;
                }
                watchDir = parentDir.absolutePath();
                targetFileName = info.fileName();
                if (targetFileName.isEmpty()) {
                    continue;
                }
            }
            const QString dirKey = normalizeDirKey(watchDir);
            auto& dirSpec = nextDesired[dirKey];
            if (dirSpec.dirKey.isEmpty()) {
                dirSpec.dirKey = dirKey;
                dirSpec.nativeDirPath = QDir::toNativeSeparators(QDir::cleanPath(watchDir));
            }
            if (isDirWatch) {
                dirSpec.watchSubtree = true;
            }
            auto& interest = sessionDirs[dirKey];
            if (interest.sessionId.isEmpty()) {
                interest.sessionId = sid;
                interest.rootPath = QDir::cleanPath(watchDir);
            }
            if (isDirWatch) {
                interest.watchSubtree = true;
            } else {
                interest.fileNamesToFullPath.insert(targetFileName.toCaseFolded(), path);
            }
        }
        for (auto sit = sessionDirs.begin(); sit != sessionDirs.end(); ++sit) {
            nextDesired[sit.key()].interests.push_back(std::move(sit.value()));
        }
    }

#ifdef _WIN32
    std::unique_lock<std::mutex> lock(mutex_);
    desiredDirs_ = std::move(nextDesired);
    if (!platform_->iocp && desiredDirs_.isEmpty()) {
        return;
    }
    ensureWorkerStartedLocked();
    if (!platform_->iocp) {
        return;
    }
    const std::uint64_t targetGen = ++desiredGeneration_;
    PostQueuedCompletionStatus(platform_->iocp.get(), 0, kReconcileKey, nullptr);
    reconcileCv_.wait(lock, [this, targetGen]() {
        return stopping_ || appliedGeneration_ >= targetGen;
    });
#else
    Q_UNUSED(nextDesired);
#endif
}

void FileWatchService::ensureWorkerStartedLocked()
{
#ifdef _WIN32
    if (platform_->iocp || stopping_) {
        return;
    }
    platform_->iocp.reset(CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1));
    if (!platform_->iocp) {
        return;
    }
    workerThread_ = std::jthread([this]() { workerLoop(); });
#endif
}

void FileWatchService::shutdownWorker()
{
#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
        desiredDirs_.clear();
        if (platform_ && platform_->iocp) {
            PostQueuedCompletionStatus(platform_->iocp.get(), 0, kShutdownKey, nullptr);
        }
    }
    reconcileCv_.notify_all();
    if (workerThread_.joinable()) {
        workerThread_.join();
    }
    if (platform_) {
        platform_->iocp.reset();
    }
    activeHandleCount_.store(0, std::memory_order_release);
#endif
}

void FileWatchService::workerLoop()
{
#ifdef _WIN32
    std::unordered_map<QString, std::unique_ptr<DirWatchEntry>> active;
    std::unordered_map<DirWatchEntry*, std::unique_ptr<DirWatchEntry>> closing;

    auto closeEntry = [&](std::unique_ptr<DirWatchEntry> entry) {
        if (!entry) {
            return;
        }
        entry->closing = true;
        if (entry->handle) {
            if (entry->pendingIo) {
                CancelIoEx(entry->handle.get(), &entry->overlapped);
            }
            entry->handle.reset();
            activeHandleCount_.fetch_sub(1, std::memory_order_acq_rel);
        }
        if (entry->pendingIo) {
            DirWatchEntry* raw = entry.get();
            closing.emplace(raw, std::move(entry));
        }
    };

    auto reconcile = [&]() {
        QHash<QString, DesiredDirSpec> snapshot;
        std::uint64_t gen = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot = desiredDirs_;
            gen = desiredGeneration_;
        }

        // 1. Remove unneeded entries or entries whose watchSubtree mode changed
        for (auto it = active.begin(); it != active.end();) {
            const auto found = snapshot.constFind(it->first);
            if (found == snapshot.constEnd()
                || found->watchSubtree != it->second->watchSubtree) {
                closeEntry(std::move(it->second));
                it = active.erase(it);
            } else {
                ++it;
            }
        }

        // 2. Add newly requested directory entries
        for (auto it = snapshot.cbegin(); it != snapshot.cend(); ++it) {
            if (active.find(it.key()) != active.end()) {
                continue;
            }
            const std::wstring wpath = it->nativeDirPath.toStdWString();
            winraii::ScopedWinHandle h(CreateFileW(
                wpath.c_str(),
                FILE_LIST_DIRECTORY,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr,
                OPEN_EXISTING,
                FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
                nullptr));
            if (!h) {
                continue;
            }
            auto entry = std::make_unique<DirWatchEntry>();
            entry->dirKey = it.key();
            entry->nativeDirPath = it->nativeDirPath;
            entry->watchSubtree = it->watchSubtree;
            entry->handle = std::move(h);

            if (!CreateIoCompletionPort(
                    entry->handle.get(),
                    platform_->iocp.get(),
                    reinterpret_cast<ULONG_PTR>(entry.get()),
                    0)) {
                continue;
            }
            activeHandleCount_.fetch_add(1, std::memory_order_acq_rel);
            if (!issueRead(entry.get())) {
                entry->handle.reset();
                activeHandleCount_.fetch_sub(1, std::memory_order_acq_rel);
                continue;
            }
            active.emplace(entry->dirKey, std::move(entry));
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            appliedGeneration_ = std::max(appliedGeneration_, gen);
        }
        reconcileCv_.notify_all();
    };

    auto dispatchChanges = [&](DirWatchEntry* entry, DWORD bytesTransferred) {
        QSet<QString> changedRelLower;
        QSet<QString> changedTopNameLower;
        const bool overflow = (bytesTransferred == 0);
        if (!overflow) {
            DWORD offset = 0;
            while (offset < bytesTransferred) {
                if (offset + sizeof(FILE_NOTIFY_INFORMATION) > entry->buffer.size()) {
                    break;
                }
                const auto* info = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(
                    entry->buffer.data() + offset);
                const DWORD charCount = info->FileNameLength / sizeof(wchar_t);
                if (charCount > 0) {
                    const QString rel = QString::fromWCharArray(
                        info->FileName, static_cast<int>(charCount));
                    const QString normalized = QDir::fromNativeSeparators(rel);
                    changedRelLower.insert(normalized.toCaseFolded());
                    const int slash = normalized.indexOf(QLatin1Char('/'));
                    const QString base = (slash >= 0) ? normalized.mid(slash + 1) : normalized;
                    changedTopNameLower.insert(base.toCaseFolded());
                    changedTopNameLower.insert(normalized.toCaseFolded());
                }
                if (info->NextEntryOffset == 0) {
                    break;
                }
                offset += info->NextEntryOffset;
            }
        }

        QHash<QString, QStringList> hits;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_) {
                return;
            }
            const auto dit = desiredDirs_.constFind(entry->dirKey);
            if (dit == desiredDirs_.constEnd()) {
                return;
            }
            for (const SessionDirInterest& interest : dit->interests) {
                if (interest.watchSubtree) {
                    hits[interest.sessionId].append(interest.rootPath);
                    continue;
                }
                if (overflow) {
                    for (auto fit = interest.fileNamesToFullPath.cbegin();
                         fit != interest.fileNamesToFullPath.cend(); ++fit) {
                        hits[interest.sessionId].append(fit.value());
                    }
                    continue;
                }
                for (auto fit = interest.fileNamesToFullPath.cbegin();
                     fit != interest.fileNamesToFullPath.cend(); ++fit) {
                    if (changedTopNameLower.contains(fit.key())
                        || changedRelLower.contains(fit.key())) {
                        hits[interest.sessionId].append(fit.value());
                    }
                }
            }
        }

        if (!hits.isEmpty()) {
            QMetaObject::invokeMethod(
                this,
                [this, hits = std::move(hits)]() { enqueueSessionEvents(hits); },
                Qt::QueuedConnection);
        }
    };

    for (;;) {
        DWORD bytesTransferred = 0;
        ULONG_PTR completionKey = 0;
        LPOVERLAPPED overlapped = nullptr;
        const BOOL ok = GetQueuedCompletionStatus(
            platform_->iocp.get(),
            &bytesTransferred,
            &completionKey,
            &overlapped,
            INFINITE);

        if (completionKey == kShutdownKey) {
            break;
        }
        if (completionKey == kReconcileKey) {
            reconcile();
            continue;
        }
        if (completionKey <= kShutdownKey) {
            if (!ok && !overlapped) {
                break;
            }
            continue;
        }

        auto* entry = reinterpret_cast<DirWatchEntry*>(completionKey);
        const auto closingIt = closing.find(entry);
        if (closingIt != closing.end()) {
            closingIt->second->pendingIo = false;
            closing.erase(closingIt);
            continue;
        }

        entry->pendingIo = false;
        if (entry->closing) {
            continue;
        }
        if (ok) {
            dispatchChanges(entry, bytesTransferred);
            if (!issueRead(entry)) {
                const auto ait = active.find(entry->dirKey);
                if (ait != active.end() && ait->second.get() == entry) {
                    closeEntry(std::move(ait->second));
                    active.erase(ait);
                }
            }
        } else {
            const DWORD err = GetLastError();
            if (err != ERROR_OPERATION_ABORTED && entry->handle && !issueRead(entry)) {
                const auto ait = active.find(entry->dirKey);
                if (ait != active.end() && ait->second.get() == entry) {
                    closeEntry(std::move(ait->second));
                    active.erase(ait);
                }
            }
        }
    }

    // Cancel and close all remaining active watches
    for (auto& kv : active) {
        closeEntry(std::move(kv.second));
    }
    active.clear();

    // Drain cancelled OVERLAPPED packets so worker owns and frees all buffers safely
    int drainAttempts = 0;
    while (!closing.empty() && drainAttempts < 64) {
        ++drainAttempts;
        DWORD bytesTransferred = 0;
        ULONG_PTR completionKey = 0;
        LPOVERLAPPED overlapped = nullptr;
        const BOOL ok = GetQueuedCompletionStatus(
            platform_->iocp.get(),
            &bytesTransferred,
            &completionKey,
            &overlapped,
            50);
        if (!ok && !overlapped) {
            break;
        }
        if (completionKey > kShutdownKey) {
            auto* entry = reinterpret_cast<DirWatchEntry*>(completionKey);
            closing.erase(entry);
        }
    }
    closing.clear();
#endif
}

void FileWatchService::enqueueSessionEvents(const QHash<QString, QStringList>& hits)
{
    bool added = false;
    for (auto it = hits.cbegin(); it != hits.cend(); ++it) {
        if (!sessionSpecs_.contains(it.key())) {
            continue;
        }
        auto& bucket = pendingChangedPaths_[it.key()];
        for (const QString& p : it.value()) {
            bucket.insert(p);
            added = true;
        }
    }
    if (added) {
        if (debounceTimerId_ != 0) {
            killTimer(debounceTimerId_);
        }
        debounceTimerId_ = startTimer(debounceMs_);
    }
}

void FileWatchService::flushDebouncedEvents()
{
    if (pendingChangedPaths_.isEmpty()) {
        return;
    }
    const QHash<QString, QSet<QString>> batch = std::move(pendingChangedPaths_);
    pendingChangedPaths_.clear();
    for (auto it = batch.cbegin(); it != batch.cend(); ++it) {
        if (!sessionSpecs_.contains(it.key())) {
            continue;
        }
        QStringList paths(it.value().cbegin(), it.value().cend());
        std::sort(paths.begin(), paths.end(), [](const QString& a, const QString& b) {
            return QString::compare(a, b, Qt::CaseInsensitive) < 0;
        });
        emit sessionPathsChanged(it.key(), paths);
    }
}

} // namespace comparetask
