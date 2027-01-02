#ifndef FOLDEROPERATION_H
#define FOLDEROPERATION_H

#include <QString>
#include <QVector>
#include <QtGlobal>

#include <functional>

namespace folderoperation {

#ifdef CreateDirectory
#undef CreateDirectory
#endif

enum OperationType {
    CopyFile,
    MoveFile,
    DeleteFile,
    RenameFile,
    CreateDirectory,
    DeleteDirectory
};

enum OperationState {
    Pending,
    Completed,
    Failed,
    Skipped
};

enum class ErrorResolution {
    Abort,
    Retry,
    Skip,
    SkipAll
};

struct Operation {
    Operation();

    OperationType type;
    OperationState state;
    QString sourcePath;
    QString destinationPath;
    QString relativePath;
    qint64 expectedSize;
    qint64 expectedModifiedMs;
    qint64 targetSize = -2; // -2: no preview, -1: absent
    qint64 targetModifiedMs = -1;
    QString targetId;
    QString stagedSourcePath;
    QString error;
};

struct Plan {
    Plan();

    int formatVersion;
    QString leftRoot;
    QString rightRoot;
    bool backupBeforeOverwrite;
    QString backupRootDir;
    QString backupStamp;
    QVector<Operation> operations;
};

struct Progress {
    Progress();

    quint64 operationsTotal;
    quint64 operationsCompleted;
    quint64 bytesTotal;
    quint64 bytesCompleted;
    quint64 currentFileBytesTotal;
    quint64 currentFileBytesCompleted;
    int skippedCount;
    int failedCount;
    QString currentPath;
    QString currentAction;
};

struct Result {
    Result();

    bool ok;
    bool canceled;
    int failedIndex;
    int skippedCount;
    QString error;
    Progress progress;
    QVector<Operation> failedOrSkippedOperations;
};

typedef std::function<bool()> ContinueCallback;
typedef std::function<bool()> CancelCallback;
typedef std::function<void(const Progress&)> ProgressCallback;
typedef std::function<bool(const QString&)> DeleteCallback;
typedef std::function<ErrorResolution(const Operation&, int index, const QString& error)> ErrorCallback;

QString operationName(OperationType type);
QString journalPath(const QString& leftRoot, const QString& rightRoot);
int pendingOperationCount(const Plan& plan);

bool preparePlan(Plan* plan, QString* error);
Plan buildRetryPlan(const Plan& original, const QVector<Operation>& retryOps);
bool savePlan(const QString& path, const Plan& plan, QString* error);
bool loadPlan(const QString& path, Plan* plan, QString* error);
bool discardPlan(const QString& path, QString* error);

Result executePlan(Plan* plan,
                   const QString& path,
                   qint64 blockSize,
                   ContinueCallback waitUntilReady = ContinueCallback(),
                   CancelCallback shouldCancel = CancelCallback(),
                   ProgressCallback onProgress = ProgressCallback(),
                   DeleteCallback deleteFile = DeleteCallback(),
                   ErrorCallback onError = ErrorCallback());

} // namespace folderoperation

#endif // FOLDEROPERATION_H
