#include "foldersync.h"

#include <QDir>

namespace foldersync {

SyncPlan::SyncPlan()
    : totalCount(0),
      plannedCount(0),
      leftToRightCount(0),
      rightToLeftCount(0),
      conflictCount(0),
      skippedCount(0),
      canExecute(false)
{
}

OperationPlan::OperationPlan()
    : totalCount(0),
      plannedCount(0),
      leftToRightCount(0),
      rightToLeftCount(0),
      deleteLeftCount(0),
      deleteRightCount(0),
      conflictCount(0),
      skippedCount(0),
      canExecute(false)
{
}

SyncAction recommendedAction(const foldercompare::FolderEntry& entry,
                             qint64 timestampToleranceMs)
{
    if (entry.isDirectory
        || entry.status == foldercompare::Equal
        || entry.status == foldercompare::ReadError) {
        return NoAction;
    }
    if (entry.status == foldercompare::LeftOnly) {
        return CopyLeftToRight;
    }
    if (entry.status == foldercompare::RightOnly) {
        return CopyRightToLeft;
    }
    if (timestampToleranceMs < 0
        || entry.leftModifiedMs < 0
        || entry.rightModifiedMs < 0) {
        return Conflict;
    }
    if (entry.leftModifiedMs > entry.rightModifiedMs
        && entry.leftModifiedMs - entry.rightModifiedMs > timestampToleranceMs) {
        return CopyLeftToRight;
    }
    if (entry.rightModifiedMs > entry.leftModifiedMs
        && entry.rightModifiedMs - entry.leftModifiedMs > timestampToleranceMs) {
        return CopyRightToLeft;
    }
    return Conflict;
}

QString actionName(SyncAction action)
{
    switch (action) {
    case CopyLeftToRight:
        return QString::fromUtf8("A → B");
    case CopyRightToLeft:
        return QString::fromUtf8("B → A");
    case DeleteLeft:
        return QString::fromUtf8("删除 A");
    case DeleteRight:
        return QString::fromUtf8("删除 B");
    case Conflict:
        return QString::fromUtf8("冲突（跳过）");
    case NoAction:
        return QString::fromUtf8("-");
    }
    return QString();
}

OperationPlan buildOperationPlan(const QVector<foldercompare::FolderEntry>& entries,
                                 const QString& leftRoot,
                                 const QString& rightRoot,
                                 SyncMode mode,
                                 qint64 timestampToleranceMs,
                                 const QHash<QString, SyncAction>& overrides,
                                 bool skipUnresolvedConflicts)
{
    OperationPlan result;
    result.totalCount = entries.size();
    result.plan.leftRoot = leftRoot;
    result.plan.rightRoot = rightRoot;
    const QDir left(leftRoot);
    const QDir right(rightRoot);
    for (const foldercompare::FolderEntry& entry : entries) {
        if (entry.isDirectory) {
            ++result.skippedCount;
            continue;
        }
        SyncAction defaultAction = NoAction;
        if (mode == MirrorLeftToRight) {
            if (entry.status == foldercompare::LeftOnly
                || foldercompare::isDifferentStatus(entry.status)) {
                defaultAction = CopyLeftToRight;
            } else if (entry.status == foldercompare::RightOnly) {
                defaultAction = DeleteRight;
            }
        } else if (mode == MirrorRightToLeft) {
            if (entry.status == foldercompare::RightOnly
                || foldercompare::isDifferentStatus(entry.status)) {
                defaultAction = CopyRightToLeft;
            } else if (entry.status == foldercompare::LeftOnly) {
                defaultAction = DeleteLeft;
            }
        } else {
            defaultAction = recommendedAction(entry, timestampToleranceMs);
            if (mode == UpdateLeftToRight && defaultAction == CopyRightToLeft) {
                defaultAction = NoAction;
            } else if (mode == UpdateRightToLeft && defaultAction == CopyLeftToRight) {
                defaultAction = NoAction;
            }
        }

        const QString key = entry.relativePath.toCaseFolded();
        const bool hasOverride = overrides.contains(key);
        const SyncAction action = hasOverride ? overrides.value(key) : defaultAction;
        if (defaultAction != NoAction || hasOverride) {
            SyncDecisionItem item;
            item.relativePath = entry.relativePath;
            item.status = entry.status;
            item.defaultAction = defaultAction;
            item.effectiveAction = action;
            item.overridden = hasOverride;
            result.items.append(item);
        }

        if (action == Conflict) {
            ++result.conflictCount;
            continue;
        }
        if (action == NoAction) {
            ++result.skippedCount;
            continue;
        }

        folderoperation::Operation operation;
        operation.relativePath = entry.relativePath;
        if (action == CopyLeftToRight && !entry.leftPath.isEmpty()) {
            operation.type = folderoperation::CopyFile;
            operation.sourcePath = entry.leftPath;
            operation.destinationPath = right.filePath(entry.relativePath);
            operation.targetSize = entry.rightPath.isEmpty() ? -1 : entry.rightSize;
            operation.targetModifiedMs = entry.rightModifiedMs;
            ++result.leftToRightCount;
        } else if (action == CopyRightToLeft && !entry.rightPath.isEmpty()) {
            operation.type = folderoperation::CopyFile;
            operation.sourcePath = entry.rightPath;
            operation.destinationPath = left.filePath(entry.relativePath);
            operation.targetSize = entry.leftPath.isEmpty() ? -1 : entry.leftSize;
            operation.targetModifiedMs = entry.leftModifiedMs;
            ++result.rightToLeftCount;
        } else if (action == DeleteLeft && !entry.leftPath.isEmpty()) {
            operation.type = folderoperation::DeleteFile;
            operation.sourcePath = entry.leftPath;
            ++result.deleteLeftCount;
        } else if (action == DeleteRight && !entry.rightPath.isEmpty()) {
            operation.type = folderoperation::DeleteFile;
            operation.sourcePath = entry.rightPath;
            ++result.deleteRightCount;
        } else {
            ++result.conflictCount;
            continue;
        }
        const bool sourceLeft = action == CopyLeftToRight || action == DeleteLeft;
        operation.expectedSize = sourceLeft ? entry.leftSize : entry.rightSize;
        operation.expectedModifiedMs = sourceLeft ? entry.leftModifiedMs : entry.rightModifiedMs;
        result.plan.operations.append(operation);
    }
    result.plannedCount = result.plan.operations.size();
    result.canExecute = skipUnresolvedConflicts
        ? (result.plannedCount > 0)
        : (result.conflictCount == 0);
    return result;
}

SyncPlan buildBidirectionalPlan(const QVector<foldercompare::FolderEntry>& entries,
                                const QString& leftRoot,
                                const QString& rightRoot,
                                qint64 timestampToleranceMs)
{
    SyncPlan plan;
    plan.totalCount = entries.size();
    const QDir left(leftRoot);
    const QDir right(rightRoot);
    for (int i = 0; i < entries.size(); ++i) {
        const foldercompare::FolderEntry& entry = entries.at(i);
        if (entry.isDirectory) {
            ++plan.skippedCount;
            continue;
        }
        const SyncAction action = recommendedAction(entry, timestampToleranceMs);
        if (action == Conflict) {
            ++plan.conflictCount;
            continue;
        }
        if (action == NoAction) {
            ++plan.skippedCount;
            continue;
        }

        foldercopy::CopyOperation operation;
        operation.relativePath = entry.relativePath;
        if (action == CopyLeftToRight && !entry.leftPath.isEmpty()) {
            operation.sourcePath = entry.leftPath;
            operation.destinationPath = right.filePath(entry.relativePath);
            ++plan.leftToRightCount;
        } else if (action == CopyRightToLeft && !entry.rightPath.isEmpty()) {
            operation.sourcePath = entry.rightPath;
            operation.destinationPath = left.filePath(entry.relativePath);
            ++plan.rightToLeftCount;
        } else {
            ++plan.conflictCount;
            continue;
        }
        plan.operations.append(operation);
    }
    plan.plannedCount = plan.operations.size();
    plan.canExecute = plan.conflictCount == 0;
    return plan;
}

} // namespace foldersync
