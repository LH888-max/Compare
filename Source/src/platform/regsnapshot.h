#ifndef REGSNAPSHOT_H
#define REGSNAPSHOT_H

#include <QString>
#include <QtGlobal>

#include <functional>

namespace regsnapshot {

struct LiveSnapshotOptions {
    int maxDepth = 16;
    int maxKeys = 20000;
    int maxValues = 100000;
    quint64 maxValueBytes = 1024ull * 1024ull;
};

struct LiveSnapshotProgress {
    int keysRead = 0;
    int valuesRead = 0;
    QString currentKey;
};

struct LiveSnapshotResult {
    bool ok = false;
    bool canceled = false;
    bool truncated = false;
    int keysRead = 0;
    int valuesRead = 0;
    int accessDeniedSkipped = 0;
    QString canonicalKeyPath;
    QString error;
};

using CancelCallback = std::function<bool()>;
using ProgressCallback = std::function<void(const LiveSnapshotProgress&)>;

// Returns true when input refers to a live Windows registry key path
// (e.g. "HKCU\\Software\\..." or "HKEY_CURRENT_USER\\..." or "reg://HKCU\\...").
bool isLiveRegistryPath(const QString& input);

// Normalizes a live registry key path into canonical hive name + subkey path.
bool parseLiveRegistryPath(const QString& input,
                           QString* canonicalRoot,
                           QString* subKey,
                           QString* error = nullptr);

// Strictly READ-ONLY snapshot of a local Windows registry subtree into a
// standard UTF-16LE "Windows Registry Editor Version 5.00" .reg file.
// Never opens keys with write access and never modifies the Windows registry.
LiveSnapshotResult exportLiveKeyToRegFile(
    const QString& liveKeyPath,
    const QString& outputRegPath,
    const LiveSnapshotOptions& options = LiveSnapshotOptions(),
    CancelCallback shouldCancel = CancelCallback(),
    ProgressCallback onProgress = ProgressCallback());

} // namespace regsnapshot

#endif // REGSNAPSHOT_H
