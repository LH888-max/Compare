#ifndef FOLDERSYNC_H
#define FOLDERSYNC_H

#include "foldercomparer.h"
#include "folderoperation.h"

#include <QHash>
#include <QString>
#include <QVector>

namespace foldersync {

enum SyncAction {
    NoAction,
    CopyLeftToRight,
    CopyRightToLeft,
    DeleteLeft,
    DeleteRight,
    Conflict,
    MoveLeftToRight,
    MoveRightToLeft
};

enum SyncMode {
    UpdateBoth,
    UpdateLeftToRight,
    UpdateRightToLeft,
    MirrorLeftToRight,
    MirrorRightToLeft
};

struct SyncStateEntry {
    QString relativePath;
    qint64 leftSize = -1;
    qint64 leftModifiedMs = -1;
    qint64 rightSize = -1;
    qint64 rightModifiedMs = -1;
    quint32 crc32 = 0;
    bool hasCrc32 = false;
    bool isDirectory = false;
};

struct SyncState {
    int formatVersion = 1;
    QString leftRoot;
    QString rightRoot;
    qint64 savedAtMs = 0;
    QHash<QString, SyncStateEntry> entries; // keyed by relativePath.toCaseFolded()
};

struct SyncDecisionItem {
    QString relativePath;
    QString moveSourcePath; // non-empty for MoveLeftToRight / MoveRightToLeft
    foldercompare::EntryStatus status = foldercompare::Equal;
    SyncAction defaultAction = NoAction;
    SyncAction effectiveAction = NoAction;
    bool overridden = false;
};

struct OperationPlan {
    OperationPlan();

    folderoperation::Plan plan;
    QVector<SyncDecisionItem> items;
    int totalCount;
    int plannedCount;
    int leftToRightCount;
    int rightToLeftCount;
    int deleteLeftCount;
    int deleteRightCount;
    int movedCount;
    int conflictCount;
    int skippedCount;
    bool canExecute;
};

SyncAction recommendedAction(const foldercompare::FolderEntry& entry,
                             qint64 timestampToleranceMs = 2000,
                             bool ignoreDstHour = false);
QString actionName(SyncAction action);

QString syncStatePath(const QString& leftRoot, const QString& rightRoot);
bool loadSyncState(const QString& path, SyncState* stateOut, QString* error = nullptr);
bool saveSyncState(const QString& path, const SyncState& state, QString* error = nullptr);
SyncState captureSyncState(const QVector<foldercompare::FolderEntry>& entries,
                           const QString& leftRoot,
                           const QString& rightRoot,
                           bool computeCrc = false);

OperationPlan buildOperationPlan(const QVector<foldercompare::FolderEntry>& entries,
                                 const QString& leftRoot,
                                 const QString& rightRoot,
                                 SyncMode mode,
                                 qint64 timestampToleranceMs = 2000,
                                 const QHash<QString, SyncAction>& overrides = {},
                                 bool skipUnresolvedConflicts = false,
                                 bool ignoreDstHour = false,
                                 const SyncState* previousState = nullptr,
                                 bool detectRenames = false,
                                 qint64 maxRenameHashBytes = 0);

} // namespace foldersync

#endif // FOLDERSYNC_H
