#include "foldersync.h"
#include "atomicdocumentwriter.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>

namespace foldersync {

namespace {

QString cleanRootKey(const QString& root)
{
    QString key = QDir::cleanPath(QFileInfo(root).absoluteFilePath());
#ifdef Q_OS_WIN
    key = key.toCaseFolded();
#endif
    return key;
}

bool entryChangedSince(const QString& currentPath,
                       qint64 currentSize,
                       qint64 currentModifiedMs,
                       qint64 prevSize,
                       qint64 prevModifiedMs,
                       bool prevHasCrc32,
                       quint32 prevCrc32,
                       qint64 toleranceMs,
                       bool ignoreDstHour)
{
    if (prevSize >= 0 && currentSize >= 0 && currentSize != prevSize) {
        return true;
    }
    if (prevHasCrc32 && !currentPath.isEmpty()) {
        quint32 currentCrc = 0;
        if (foldercompare::computeFileCrc32(currentPath, &currentCrc)) {
            return currentCrc != prevCrc32;
        }
    }
    if (prevModifiedMs >= 0 && currentModifiedMs >= 0) {
        const qint64 clampedTol = qMax<qint64>(0, toleranceMs);
        const qint64 delta = foldercompare::effectiveTimeDeltaMs(
            currentModifiedMs, prevModifiedMs, clampedTol, ignoreDstHour);
        if (qAbs(delta) > clampedTol) {
            return true;
        }
    }
    return false;
}

SyncAction stateAwareBidirectionalAction(const foldercompare::FolderEntry& entry,
                                         const SyncState& previousState,
                                         qint64 timestampToleranceMs,
                                         bool ignoreDstHour)
{
    if (entry.status == foldercompare::Equal || entry.status == foldercompare::ReadError) {
        return NoAction;
    }
    const QString key = entry.relativePath.toCaseFolded();
    const auto it = previousState.entries.constFind(key);
    if (it == previousState.entries.constEnd()) {
        return recommendedAction(entry, timestampToleranceMs, ignoreDstHour);
    }
    const SyncStateEntry& prev = it.value();
    if (entry.isDirectory) {
        if (entry.status == foldercompare::LeftOnly) {
            return DeleteLeft;
        }
        if (entry.status == foldercompare::RightOnly) {
            return DeleteRight;
        }
        return NoAction;
    }

    if (entry.status == foldercompare::LeftOnly) {
        const bool leftChanged = entryChangedSince(
            entry.leftPath, entry.leftSize, entry.leftModifiedMs,
            prev.leftSize, prev.leftModifiedMs, prev.hasCrc32, prev.crc32,
            timestampToleranceMs, ignoreDstHour);
        return leftChanged ? Conflict : DeleteLeft;
    }
    if (entry.status == foldercompare::RightOnly) {
        const bool rightChanged = entryChangedSince(
            entry.rightPath, entry.rightSize, entry.rightModifiedMs,
            prev.rightSize, prev.rightModifiedMs, prev.hasCrc32, prev.crc32,
            timestampToleranceMs, ignoreDstHour);
        return rightChanged ? Conflict : DeleteRight;
    }

    if (foldercompare::isDifferentStatus(entry.status)) {
        const bool leftChanged = entryChangedSince(
            entry.leftPath, entry.leftSize, entry.leftModifiedMs,
            prev.leftSize, prev.leftModifiedMs, prev.hasCrc32, prev.crc32,
            timestampToleranceMs, ignoreDstHour);
        const bool rightChanged = entryChangedSince(
            entry.rightPath, entry.rightSize, entry.rightModifiedMs,
            prev.rightSize, prev.rightModifiedMs, prev.hasCrc32, prev.crc32,
            timestampToleranceMs, ignoreDstHour);
        if (leftChanged && rightChanged) {
            return Conflict;
        }
        if (leftChanged && !rightChanged) {
            return CopyLeftToRight;
        }
        if (!leftChanged && rightChanged) {
            return CopyRightToLeft;
        }
        return recommendedAction(entry, timestampToleranceMs, ignoreDstHour);
    }
    return recommendedAction(entry, timestampToleranceMs, ignoreDstHour);
}

struct PendingEntryAction {
    int entryIndex = -1;
    SyncAction defaultAction = NoAction;
    SyncAction effectiveAction = NoAction;
    bool overridden = false;
    bool consumedByMove = false;
    QString moveSourceRel;
    QString moveSourceAbs;
};

bool fileFingerprintsMatch(const QString& pathA,
                           qint64 sizeA,
                           const QString& pathB,
                           qint64 sizeB,
                           QHash<QString, quint32>* crcCache,
                           qint64 maxHashBytes)
{
    if (sizeA < 0 || sizeA != sizeB || pathA.isEmpty() || pathB.isEmpty()) {
        return false;
    }
    if (sizeA == 0) {
        return false; // Avoid matching unrelated 0-byte placeholder files as renames
    }
    if (maxHashBytes > 0 && sizeA > maxHashBytes) {
        return false;
    }
    auto getCrc = [crcCache](const QString& path, quint32* out) -> bool {
        const auto it = crcCache->constFind(path);
        if (it != crcCache->constEnd()) {
            *out = it.value();
            return true;
        }
        quint32 crc = 0;
        if (!foldercompare::computeFileCrc32(path, &crc)) {
            return false;
        }
        crcCache->insert(path, crc);
        *out = crc;
        return true;
    };
    quint32 crcA = 0;
    quint32 crcB = 0;
    return getCrc(pathA, &crcA) && getCrc(pathB, &crcB) && crcA == crcB;
}

} // namespace

OperationPlan::OperationPlan()
    : totalCount(0),
      plannedCount(0),
      leftToRightCount(0),
      rightToLeftCount(0),
      deleteLeftCount(0),
      deleteRightCount(0),
      movedCount(0),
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
        || entry.status == foldercompare::ReadError
        || foldercompare::isReparseLinkKind(entry.leftLinkKind)
        || foldercompare::isReparseLinkKind(entry.rightLinkKind)) {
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
    case MoveLeftToRight:
        return QString::fromUtf8("移动/重命名 B");
    case MoveRightToLeft:
        return QString::fromUtf8("移动/重命名 A");
    case Conflict:
        return QString::fromUtf8("冲突（跳过）");
    case NoAction:
        return QString::fromUtf8("-");
    }
    return QString();
}

QString syncStatePath(const QString& leftRoot, const QString& rightRoot)
{
    const QByteArray key = (cleanRootKey(leftRoot) + QChar::Null + cleanRootKey(rightRoot)).toUtf8();
    const QString name = QString::fromLatin1(
        QCryptographicHash::hash(key, QCryptographicHash::Sha256).toHex().left(20));
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("sync-states/") + name + QStringLiteral(".json"));
}

bool loadSyncState(const QString& path, SyncState* stateOut, QString* error)
{
    if (!stateOut) return false;
    *stateOut = SyncState();
    if (!QFileInfo::exists(path)) {
        return false;
    }
    constexpr qint64 kMaxSyncStateBytes = 32ll * 1024ll * 1024ll;
    QByteArray raw;
    if (!atomicwriter::readBoundedFile(path, kMaxSyncStateBytes, &raw, error)) {
        return false;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = parseErr.errorString();
        return false;
    }
    const QJsonObject root = doc.object();
    stateOut->formatVersion = root.value(QStringLiteral("formatVersion")).toInt(1);
    stateOut->leftRoot = root.value(QStringLiteral("leftRoot")).toString();
    stateOut->rightRoot = root.value(QStringLiteral("rightRoot")).toString();
    stateOut->savedAtMs = static_cast<qint64>(root.value(QStringLiteral("savedAtMs")).toDouble(0));
    const QJsonArray arr = root.value(QStringLiteral("entries")).toArray();
    for (const QJsonValue& val : arr) {
        const QJsonObject obj = val.toObject();
        SyncStateEntry e;
        e.relativePath = obj.value(QStringLiteral("relativePath")).toString();
        if (e.relativePath.isEmpty()) continue;
        e.leftSize = static_cast<qint64>(obj.value(QStringLiteral("leftSize")).toDouble(-1));
        e.leftModifiedMs = static_cast<qint64>(obj.value(QStringLiteral("leftModifiedMs")).toDouble(-1));
        e.rightSize = static_cast<qint64>(obj.value(QStringLiteral("rightSize")).toDouble(-1));
        e.rightModifiedMs = static_cast<qint64>(obj.value(QStringLiteral("rightModifiedMs")).toDouble(-1));
        e.hasCrc32 = obj.value(QStringLiteral("hasCrc32")).toBool(false);
        e.crc32 = static_cast<quint32>(obj.value(QStringLiteral("crc32")).toDouble(0));
        e.isDirectory = obj.value(QStringLiteral("isDirectory")).toBool(false);
        stateOut->entries.insert(e.relativePath.toCaseFolded(), e);
    }
    return true;
}

bool saveSyncState(const QString& path, const SyncState& state, QString* error)
{
    QJsonObject root;
    root.insert(QStringLiteral("formatVersion"), state.formatVersion);
    root.insert(QStringLiteral("leftRoot"), state.leftRoot);
    root.insert(QStringLiteral("rightRoot"), state.rightRoot);
    root.insert(QStringLiteral("savedAtMs"), static_cast<double>(
        state.savedAtMs > 0 ? state.savedAtMs : QDateTime::currentMSecsSinceEpoch()));
    QJsonArray arr;
    for (auto it = state.entries.constBegin(); it != state.entries.constEnd(); ++it) {
        const SyncStateEntry& e = it.value();
        QJsonObject obj;
        obj.insert(QStringLiteral("relativePath"), e.relativePath);
        obj.insert(QStringLiteral("leftSize"), static_cast<double>(e.leftSize));
        obj.insert(QStringLiteral("leftModifiedMs"), static_cast<double>(e.leftModifiedMs));
        obj.insert(QStringLiteral("rightSize"), static_cast<double>(e.rightSize));
        obj.insert(QStringLiteral("rightModifiedMs"), static_cast<double>(e.rightModifiedMs));
        if (e.hasCrc32) {
            obj.insert(QStringLiteral("hasCrc32"), true);
            obj.insert(QStringLiteral("crc32"), static_cast<double>(e.crc32));
        }
        if (e.isDirectory) {
            obj.insert(QStringLiteral("isDirectory"), true);
        }
        arr.append(obj);
    }
    root.insert(QStringLiteral("entries"), arr);
    const QFileInfo fi(path);
    if (!fi.dir().exists() && !QDir().mkpath(fi.absolutePath())) {
        if (error) *error = QString::fromUtf8("无法创建同步状态目录。");
        return false;
    }
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Compact);
    return atomicwriter::writeBytes(path, payload, error);
}

SyncState captureSyncState(const QVector<foldercompare::FolderEntry>& entries,
                           const QString& leftRoot,
                           const QString& rightRoot,
                           bool computeCrc)
{
    SyncState state;
    state.formatVersion = 1;
    state.leftRoot = QDir::cleanPath(QFileInfo(leftRoot).absoluteFilePath());
    state.rightRoot = QDir::cleanPath(QFileInfo(rightRoot).absoluteFilePath());
    state.savedAtMs = QDateTime::currentMSecsSinceEpoch();
    for (const foldercompare::FolderEntry& entry : entries) {
        if (entry.status != foldercompare::Equal) continue;
        SyncStateEntry se;
        se.relativePath = entry.relativePath;
        se.leftSize = entry.leftSize;
        se.leftModifiedMs = entry.leftModifiedMs;
        se.rightSize = entry.rightSize;
        se.rightModifiedMs = entry.rightModifiedMs;
        se.isDirectory = entry.isDirectory;
        if (computeCrc && !entry.isDirectory && !entry.leftPath.isEmpty()) {
            quint32 crc = 0;
            if (foldercompare::computeFileCrc32(entry.leftPath, &crc)) {
                se.crc32 = crc;
                se.hasCrc32 = true;
            }
        }
        state.entries.insert(se.relativePath.toCaseFolded(), se);
    }
    return state;
}

OperationPlan buildOperationPlan(const QVector<foldercompare::FolderEntry>& entries,
                                 const QString& leftRoot,
                                 const QString& rightRoot,
                                 SyncMode mode,
                                 qint64 timestampToleranceMs,
                                 const QHash<QString, SyncAction>& overrides,
                                 bool skipUnresolvedConflicts,
                                 bool ignoreDstHour,
                                 const SyncState* previousState,
                                 bool detectRenames,
                                 qint64 maxRenameHashBytes)
{
    OperationPlan result;
    result.totalCount = entries.size();
    result.plan.leftRoot = leftRoot;
    result.plan.rightRoot = rightRoot;
    const QDir left(leftRoot);
    const QDir right(rightRoot);

    QVector<PendingEntryAction> pending;
    pending.reserve(entries.size());
    for (int idx = 0; idx < entries.size(); ++idx) {
        const foldercompare::FolderEntry& entry = entries.at(idx);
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
        } else if (mode == UpdateBoth && previousState && !previousState->entries.isEmpty()) {
            defaultAction = stateAwareBidirectionalAction(
                entry, *previousState, timestampToleranceMs, ignoreDstHour);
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
        PendingEntryAction item;
        item.entryIndex = idx;
        item.defaultAction = defaultAction;
        item.effectiveAction = action;
        item.overridden = hasOverride;
        pending.append(item);
    }

    if (detectRenames) {
        QHash<QString, quint32> crcCache;
        QHash<qint64, QVector<int>> deleteRightBySize;
        QHash<qint64, QVector<int>> deleteLeftBySize;
        for (int i = 0; i < pending.size(); ++i) {
            const foldercompare::FolderEntry& e = entries.at(pending.at(i).entryIndex);
            if (e.isDirectory || pending.at(i).overridden) continue;
            if (pending.at(i).effectiveAction == DeleteRight && e.rightSize > 0) {
                deleteRightBySize[e.rightSize].append(i);
            } else if (pending.at(i).effectiveAction == DeleteLeft && e.leftSize > 0) {
                deleteLeftBySize[e.leftSize].append(i);
            }
        }
        for (int i = 0; i < pending.size(); ++i) {
            PendingEntryAction& dst = pending[i];
            if (dst.consumedByMove || dst.overridden) continue;
            const foldercompare::FolderEntry& dstEntry = entries.at(dst.entryIndex);
            if (dstEntry.isDirectory) continue;

            if (dst.effectiveAction == CopyLeftToRight && dstEntry.status == foldercompare::LeftOnly
                && dstEntry.leftSize > 0 && deleteRightBySize.contains(dstEntry.leftSize)) {
                auto& candidates = deleteRightBySize[dstEntry.leftSize];
                for (int cIdx = 0; cIdx < candidates.size(); ++cIdx) {
                    const int srcPos = candidates.at(cIdx);
                    if (pending.at(srcPos).consumedByMove) continue;
                    const foldercompare::FolderEntry& srcEntry = entries.at(pending.at(srcPos).entryIndex);
                    if (fileFingerprintsMatch(dstEntry.leftPath, dstEntry.leftSize,
                                              srcEntry.rightPath, srcEntry.rightSize,
                                              &crcCache, maxRenameHashBytes)) {
                        pending[srcPos].consumedByMove = true;
                        dst.defaultAction = MoveLeftToRight;
                        dst.effectiveAction = MoveLeftToRight;
                        dst.moveSourceRel = srcEntry.relativePath;
                        dst.moveSourceAbs = srcEntry.rightPath;
                        break;
                    }
                }
            } else if (dst.effectiveAction == CopyRightToLeft && dstEntry.status == foldercompare::RightOnly
                       && dstEntry.rightSize > 0 && deleteLeftBySize.contains(dstEntry.rightSize)) {
                auto& candidates = deleteLeftBySize[dstEntry.rightSize];
                for (int cIdx = 0; cIdx < candidates.size(); ++cIdx) {
                    const int srcPos = candidates.at(cIdx);
                    if (pending.at(srcPos).consumedByMove) continue;
                    const foldercompare::FolderEntry& srcEntry = entries.at(pending.at(srcPos).entryIndex);
                    if (fileFingerprintsMatch(dstEntry.rightPath, dstEntry.rightSize,
                                              srcEntry.leftPath, srcEntry.leftSize,
                                              &crcCache, maxRenameHashBytes)) {
                        pending[srcPos].consumedByMove = true;
                        dst.defaultAction = MoveRightToLeft;
                        dst.effectiveAction = MoveRightToLeft;
                        dst.moveSourceRel = srcEntry.relativePath;
                        dst.moveSourceAbs = srcEntry.leftPath;
                        break;
                    }
                }
            }
        }
    }

    for (const PendingEntryAction& pa : pending) {
        if (pa.consumedByMove) continue;
        const foldercompare::FolderEntry& entry = entries.at(pa.entryIndex);
        const SyncAction defaultAction = pa.defaultAction;
        const SyncAction action = pa.effectiveAction;

        if (defaultAction != NoAction || pa.overridden) {
            SyncDecisionItem item;
            item.relativePath = entry.relativePath;
            item.moveSourcePath = pa.moveSourceRel;
            item.status = entry.status;
            item.defaultAction = defaultAction;
            item.effectiveAction = action;
            item.overridden = pa.overridden;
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

        if (action == MoveLeftToRight && !pa.moveSourceAbs.isEmpty()) {
            operation.type = folderoperation::MoveFile;
            operation.sourcePath = pa.moveSourceAbs;
            operation.destinationPath = right.filePath(entry.relativePath);
            operation.targetSize = -1;
            operation.targetModifiedMs = -1;
            operation.expectedSize = entry.leftSize;
            operation.expectedModifiedMs = -1;
            ++result.movedCount;
            result.plan.operations.append(operation);
            continue;
        }
        if (action == MoveRightToLeft && !pa.moveSourceAbs.isEmpty()) {
            operation.type = folderoperation::MoveFile;
            operation.sourcePath = pa.moveSourceAbs;
            operation.destinationPath = left.filePath(entry.relativePath);
            operation.targetSize = -1;
            operation.targetModifiedMs = -1;
            operation.expectedSize = entry.rightSize;
            operation.expectedModifiedMs = -1;
            ++result.movedCount;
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
