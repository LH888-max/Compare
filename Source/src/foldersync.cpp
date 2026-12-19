#include "foldersync.h"

#include <QDir>

namespace foldersync {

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
                             qint64 timestampToleranceMs,
                             bool ignoreDstHour)
{
    if (entry.status == foldercompare::Equal
        || entry.status == foldercompare::ReadError) {
        return NoAction;
    }
    if (entry.status == foldercompare::LeftOnly) {
        return CopyLeftToRight;
    }
    if (entry.status == foldercompare::RightOnly) {
        return CopyRightToLeft;
    }
    if (entry.isDirectory) {
        return NoAction;
    }
    if (timestampToleranceMs < 0
        || entry.leftModifiedMs < 0
        || entry.rightModifiedMs < 0) {
        return Conflict;
    }
    const qint64 delta = foldercompare::effectiveTimeDeltaMs(
        entry.leftModifiedMs, entry.rightModifiedMs, timestampToleranceMs, ignoreDstHour);
    if (delta > timestampToleranceMs) {
        return CopyLeftToRight;
    }
    if (delta < -timestampToleranceMs) {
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
                                 bool skipUnresolvedConflicts,
                                 bool ignoreDstHour)
{
    OperationPlan result;
    result.totalCount = entries.size();
    result.plan.leftRoot = leftRoot;
    result.plan.rightRoot = rightRoot;
    const QDir left(leftRoot);
    const QDir right(rightRoot);
    for (const foldercompare::FolderEntry& entry : entries) {
        SyncAction defaultAction = NoAction;
        if (mode == MirrorLeftToRight) {
            if (entry.status == foldercompare::LeftOnly
                || (!entry.isDirectory && foldercompare::isDifferentStatus(entry.status))) {
                defaultAction = CopyLeftToRight;
            } else if (entry.status == foldercompare::RightOnly) {
                defaultAction = DeleteRight;
            }
        } else if (mode == MirrorRightToLeft) {
            if (entry.status == foldercompare::RightOnly
                || (!entry.isDirectory && foldercompare::isDifferentStatus(entry.status))) {
                defaultAction = CopyRightToLeft;
            } else if (entry.status == foldercompare::LeftOnly) {
                defaultAction = DeleteLeft;
            }
        } else {
            defaultAction = recommendedAction(entry, timestampToleranceMs, ignoreDstHour);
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
        QString cleanRel = entry.relativePath;
        while (cleanRel.endsWith(QLatin1Char('/')) || cleanRel.endsWith(QLatin1Char('\\'))) {
            cleanRel.chop(1);
        }
        operation.relativePath = cleanRel;
        if (entry.isDirectory) {
            if (action == CopyLeftToRight && !entry.leftPath.isEmpty()) {
                operation.type = folderoperation::CreateDirectory;
                operation.sourcePath = entry.leftPath;
                operation.destinationPath = right.filePath(cleanRel);
                ++result.leftToRightCount;
            } else if (action == CopyRightToLeft && !entry.rightPath.isEmpty()) {
                operation.type = folderoperation::CreateDirectory;
                operation.sourcePath = entry.rightPath;
                operation.destinationPath = left.filePath(cleanRel);
                ++result.rightToLeftCount;
            } else if (action == DeleteLeft && !entry.leftPath.isEmpty()) {
                operation.type = folderoperation::DeleteDirectory;
                operation.sourcePath = entry.leftPath;
                ++result.deleteLeftCount;
            } else if (action == DeleteRight && !entry.rightPath.isEmpty()) {
                operation.type = folderoperation::DeleteDirectory;
                operation.sourcePath = entry.rightPath;
                ++result.deleteRightCount;
            } else {
                ++result.skippedCount;
                continue;
            }
            result.plan.operations.append(operation);
            continue;
        }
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

} // namespace foldersync
