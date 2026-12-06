#ifndef FOLDERSYNC_H
#define FOLDERSYNC_H

#include "foldercomparer.h"
#include "foldercopy.h"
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
    Conflict
};

enum SyncMode {
    UpdateBoth,
    UpdateLeftToRight,
    UpdateRightToLeft,
    MirrorLeftToRight,
    MirrorRightToLeft
};

struct SyncPlan {
    SyncPlan();

    QVector<foldercopy::CopyOperation> operations;
    int totalCount;
    int plannedCount;
    int leftToRightCount;
    int rightToLeftCount;
    int conflictCount;
    int skippedCount;
    bool canExecute;
};

struct SyncDecisionItem {
    QString relativePath;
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
    int conflictCount;
    int skippedCount;
    bool canExecute;
};

SyncAction recommendedAction(const foldercompare::FolderEntry& entry,
                             qint64 timestampToleranceMs = 2000);
QString actionName(SyncAction action);
SyncPlan buildBidirectionalPlan(const QVector<foldercompare::FolderEntry>& entries,
                                const QString& leftRoot,
                                const QString& rightRoot,
                                qint64 timestampToleranceMs = 2000);
OperationPlan buildOperationPlan(const QVector<foldercompare::FolderEntry>& entries,
                                 const QString& leftRoot,
                                 const QString& rightRoot,
                                 SyncMode mode,
                                 qint64 timestampToleranceMs = 2000,
                                 const QHash<QString, SyncAction>& overrides = {},
                                 bool skipUnresolvedConflicts = false);

} // namespace foldersync

#endif // FOLDERSYNC_H
