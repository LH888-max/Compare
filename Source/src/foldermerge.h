#ifndef FOLDERMERGE_H
#define FOLDERMERGE_H

#include "foldercopy.h"

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace foldermerge {

enum MergeStatus {
    Equal,
    LeftChanged,
    RightChanged,
    BothChangedSame,
    Conflict,
    LeftOnly,
    RightOnly,
    BothAddedSame,
    AddedConflict,
    DeletedByBoth,
    LeftDeleted,
    RightDeleted,
    DeleteConflict,
    ReadError,
    Merged
};

enum MergeChoice {
    Unresolved,
    UseLeft,
    UseBase,
    UseRight,
    Skip,
    UseMerged
};

struct MergeEntry {
    MergeEntry();

    QString relativePath;
    QString leftPath;
    QString basePath;
    QString rightPath;
    QString mergedPath;
    qint64 leftSize;
    qint64 baseSize;
    qint64 rightSize;
    qint64 leftModifiedMs = -1;
    qint64 baseModifiedMs = -1;
    qint64 rightModifiedMs = -1;
    MergeStatus status;
    MergeChoice choice;
    QString detail;
};

struct MergeOptions {
    qint64 blockSize = 8ll * 1024ll * 1024ll;
    QStringList includePatterns = {QStringLiteral("*")};
    QStringList excludePatterns;
    bool includeHidden = true;
    bool skipSymlinks = true;
};

struct MergeResult {
    MergeResult();

    bool ok;
    bool canceled;
    QString error;
    QVector<MergeEntry> entries;
    int skippedSymlinks = 0;
    QStringList skippedSymlinkPaths;
    quint64 filesOpenedForCompare = 0;
    quint64 bytesReadForCompare = 0;
};

struct MergePlan {
    MergePlan();

    QString outputRoot;
    QVector<foldercopy::CopyOperation> copies;
    QVector<QString> deletes;
    int totalCount;
    int plannedCount;
    int unresolvedCount;
    int skippedCount;
    bool canExecute;
};

typedef std::function<bool()> CancelCallback;

MergeResult analyzeFolders(const QString& leftRoot,
                           const QString& baseRoot,
                           const QString& rightRoot,
                           qint64 blockSize = 8ll * 1024ll * 1024ll,
                           CancelCallback shouldCancel = CancelCallback());

MergeResult analyzeFolders(const QString& leftRoot,
                           const QString& baseRoot,
                           const QString& rightRoot,
                           const MergeOptions& options,
                           CancelCallback shouldCancel = CancelCallback());

QString statusName(MergeStatus status);
QString choiceName(MergeChoice choice);
MergeChoice recommendedChoice(MergeStatus status);
bool setChoice(QVector<MergeEntry>* entries, int index, MergeChoice choice, QString* error);
MergePlan buildPlan(const QVector<MergeEntry>& entries,
                    const QString& outputRoot,
                    QString* error);

} // namespace foldermerge

#endif // FOLDERMERGE_H
