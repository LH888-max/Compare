#include "foldermerge.h"
#include "foldercomparer.h"
#include "folderwinfs.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>

namespace {

constexpr int kMaxRecordedSymlinkPaths = 100;

struct FileState {
    bool present = false;
    QString path;
    qint64 size = -1;
    qint64 modifiedMs = -1;
};

foldercompare::FolderCompareOptions toFilterOptions(const foldermerge::MergeOptions& options)
{
    foldercompare::FolderCompareOptions opts;
    opts.includePatterns = options.includePatterns.isEmpty()
        ? QStringList{QStringLiteral("*")}
        : options.includePatterns;
    opts.excludePatterns = options.excludePatterns;
    opts.includeHidden = options.includeHidden;
    return opts;
}

bool addFiles(const QString& root,
              const foldermerge::MergeOptions& options,
              const foldercompare::FolderCompareOptions& filterOpts,
              QMap<QString, FileState>* files,
              QVector<QPair<QString, QString>>* unreadableDirs,
              foldermerge::MergeResult* result,
              const foldermerge::CancelCallback& shouldCancel)
{
    const QFileInfo rootInfo(root);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        result->error = QString::fromUtf8("三方合并输入文件夹不存在或不可读：") + root;
        return false;
    }
    const QString cleanRoot = QDir::fromNativeSeparators(QDir::cleanPath(rootInfo.absoluteFilePath()));

    struct PendingDir {
        QString absPath;
        QString relPrefix;
    };
    QVector<PendingDir> pendingDirs;
    pendingDirs.append(PendingDir{cleanRoot, QString()});
    QVector<foldercompare::winfs::RawDirEntry> rawChildren;

    while (!pendingDirs.isEmpty()) {
        if (shouldCancel && shouldCancel()) {
            result->canceled = true;
            return false;
        }
        const PendingDir currentDir = pendingDirs.takeLast();
        if (!foldercompare::winfs::enumerateDirectory(currentDir.absPath, &rawChildren)) {
            if (currentDir.relPrefix.isEmpty()) {
                result->error = QString::fromUtf8("三方合并输入文件夹无法读取（权限不足或被占用）：")
                    + currentDir.absPath;
                return false;
            }
            if (unreadableDirs) {
                unreadableDirs->append({currentDir.relPrefix, currentDir.absPath});
            }
            continue;
        }
        for (const foldercompare::winfs::RawDirEntry& raw : std::as_const(rawChildren)) {
            if (shouldCancel && shouldCancel()) {
                result->canceled = true;
                return false;
            }
            if (!options.includeHidden && raw.isHidden) {
                continue;
            }
            const QString relative = currentDir.relPrefix.isEmpty()
                ? raw.name
                : (currentDir.relPrefix + QLatin1Char('/') + raw.name);
            const QString path = currentDir.absPath.endsWith(QLatin1Char('/'))
                ? (currentDir.absPath + raw.name)
                : (currentDir.absPath + QLatin1Char('/') + raw.name);
            const bool isLink = raw.isReparsePoint
                && foldercompare::isReparseLinkKind(raw.linkKind);
            if (raw.isDirectory) {
                if (foldercompare::shouldExcludeDirectory(filterOpts, relative)) {
                    continue;
                }
                if (isLink) {
                    if (!options.skipSymlinks) {
                        result->error = QString::fromUtf8("三方合并不支持符号链接或目录联接：") + path;
                        return false;
                    }
                    ++result->skippedSymlinks;
                    if (result->skippedSymlinkPaths.size() < kMaxRecordedSymlinkPaths) {
                        result->skippedSymlinkPaths.append(relative);
                    }
                    continue;
                }
                pendingDirs.append(PendingDir{path, relative});
                continue;
            }
            if (isLink) {
                if (foldercompare::matchesPatterns(filterOpts.excludePatterns, relative)) {
                    continue;
                }
                if (!options.skipSymlinks) {
                    result->error = QString::fromUtf8("三方合并不支持符号链接或目录联接：") + path;
                    return false;
                }
                ++result->skippedSymlinks;
                if (result->skippedSymlinkPaths.size() < kMaxRecordedSymlinkPaths) {
                    result->skippedSymlinkPaths.append(relative);
                }
                continue;
            }
            if (!foldercompare::shouldIncludePath(filterOpts, relative)) {
                continue;
            }
            FileState& state = (*files)[relative.toCaseFolded()];
            state.present = true;
            state.path = path;
            state.size = raw.size;
            state.modifiedMs = raw.modifiedMs;
        }
    }
    return true;
}

enum class CompareOutcome {
    Same,
    Different,
    ReadError,
    Canceled
};

CompareOutcome compareTwoFiles(const FileState& a,
                               const FileState& b,
                               qint64 blockSize,
                               const foldermerge::CancelCallback& shouldCancel,
                               quint64* filesOpened,
                               quint64* bytesRead)
{
    if (!a.present || !b.present) {
        return a.present == b.present ? CompareOutcome::Same : CompareOutcome::Different;
    }
    if (a.size < 0 || b.size < 0) return CompareOutcome::ReadError;
    if (a.size != b.size) return CompareOutcome::Different;
    QFile fileA(a.path);
    QFile fileB(b.path);
    if (!fileA.open(QIODevice::ReadOnly) || !fileB.open(QIODevice::ReadOnly)) {
        return CompareOutcome::ReadError;
    }
    if (filesOpened) *filesOpened += 2;
    qint64 remaining = a.size;
    const qint64 chunk = qMax<qint64>(1, blockSize);
    while (remaining > 0) {
        if (shouldCancel && shouldCancel()) {
            return CompareOutcome::Canceled;
        }
        const qint64 amount = qMin(remaining, chunk);
        const QByteArray dataA = fileA.read(amount);
        const QByteArray dataB = fileB.read(amount);
        if (dataA.size() != amount || dataB.size() != amount) {
            return CompareOutcome::ReadError;
        }
        if (bytesRead) *bytesRead += static_cast<quint64>(amount) * 2ull;
        if (dataA != dataB) return CompareOutcome::Different;
        remaining -= amount;
    }
    if (!fileA.atEnd() || !fileB.atEnd()) {
        return CompareOutcome::ReadError;
    }
    return CompareOutcome::Same;
}

struct ThreeWayCompareResult {
    bool leftBase = false;
    bool rightBase = false;
    bool leftRight = false;
    bool readError = false;
    bool canceled = false;
};

ThreeWayCompareResult compareThreeWaySinglePass(const FileState& left,
                                                const FileState& base,
                                                const FileState& right,
                                                qint64 blockSize,
                                                const foldermerge::CancelCallback& shouldCancel,
                                                quint64* filesOpened,
                                                quint64* bytesRead)
{
    ThreeWayCompareResult out;
    if (left.size < 0 || base.size < 0 || right.size < 0) {
        out.readError = true;
        return out;
    }
    const bool lbSize = (left.size == base.size);
    const bool rbSize = (right.size == base.size);
    const bool lrSize = (left.size == right.size);
    if (!lbSize && !rbSize && !lrSize) {
        return out; // All three sizes differ -> 0 disk reads.
    }
    if (lbSize && rbSize) {
        // All three sizes equal: open each file once and compare in a single streaming pass.
        QFile leftFile(left.path);
        QFile baseFile(base.path);
        QFile rightFile(right.path);
        if (!leftFile.open(QIODevice::ReadOnly)
            || !baseFile.open(QIODevice::ReadOnly)
            || !rightFile.open(QIODevice::ReadOnly)) {
            out.readError = true;
            return out;
        }
        if (filesOpened) *filesOpened += 3;
        bool lbSame = true;
        bool rbSame = true;
        bool lrSame = true;
        qint64 remaining = left.size;
        const qint64 chunk = qMax<qint64>(1, blockSize);
        bool earlyExit = false;
        while (remaining > 0) {
            if (shouldCancel && shouldCancel()) {
                out.canceled = true;
                return out;
            }
            const qint64 amount = qMin(remaining, chunk);
            const QByteArray lData = leftFile.read(amount);
            const QByteArray bData = baseFile.read(amount);
            const QByteArray rData = rightFile.read(amount);
            if (lData.size() != amount || bData.size() != amount || rData.size() != amount) {
                out.readError = true;
                return out;
            }
            if (bytesRead) *bytesRead += static_cast<quint64>(amount) * 3ull;
            if (lbSame && lData != bData) lbSame = false;
            if (rbSame && rData != bData) rbSame = false;
            if (lrSame && lData != rData) lrSame = false;
            remaining -= amount;
            if (!lbSame && !rbSame && !lrSame) {
                earlyExit = true;
                break;
            }
        }
        if (!earlyExit && (!leftFile.atEnd() || !baseFile.atEnd() || !rightFile.atEnd())) {
            out.readError = true;
            return out;
        }
        out.leftBase = lbSame;
        out.rightBase = rbSame;
        out.leftRight = lrSame;
        return out;
    }

    // Exactly two sides share the same size: compare only that pair once.
    if (lbSize) {
        const CompareOutcome res = compareTwoFiles(left, base, blockSize, shouldCancel, filesOpened, bytesRead);
        out.canceled = (res == CompareOutcome::Canceled);
        out.readError = (res == CompareOutcome::ReadError);
        out.leftBase = (res == CompareOutcome::Same);
    } else if (rbSize) {
        const CompareOutcome res = compareTwoFiles(right, base, blockSize, shouldCancel, filesOpened, bytesRead);
        out.canceled = (res == CompareOutcome::Canceled);
        out.readError = (res == CompareOutcome::ReadError);
        out.rightBase = (res == CompareOutcome::Same);
    } else if (lrSize) {
        const CompareOutcome res = compareTwoFiles(left, right, blockSize, shouldCancel, filesOpened, bytesRead);
        out.canceled = (res == CompareOutcome::Canceled);
        out.readError = (res == CompareOutcome::ReadError);
        out.leftRight = (res == CompareOutcome::Same);
    }
    return out;
}

} // namespace

namespace foldermerge {

MergeEntry::MergeEntry()
    : leftSize(-1),
      baseSize(-1),
      rightSize(-1),
      leftModifiedMs(-1),
      baseModifiedMs(-1),
      rightModifiedMs(-1),
      status(ReadError),
      choice(Unresolved)
{
}

MergeResult::MergeResult()
    : ok(false),
      canceled(false)
{
}

MergePlan::MergePlan()
    : totalCount(0),
      plannedCount(0),
      unresolvedCount(0),
      skippedCount(0),
      canExecute(false)
{
}

MergeResult analyzeFolders(const QString& leftRoot,
                           const QString& baseRoot,
                           const QString& rightRoot,
                           qint64 blockSize,
                           CancelCallback shouldCancel)
{
    MergeOptions opts;
    opts.blockSize = blockSize;
    return analyzeFolders(leftRoot, baseRoot, rightRoot, opts, std::move(shouldCancel));
}

MergeResult analyzeFolders(const QString& leftRoot,
                           const QString& baseRoot,
                           const QString& rightRoot,
                           const MergeOptions& options,
                           CancelCallback shouldCancel)
{
    MergeResult result;
    if (options.blockSize <= 0) {
        result.error = QString::fromUtf8("三方合并块大小必须大于 0。");
        return result;
    }
    const foldercompare::FolderCompareOptions filterOpts = toFilterOptions(options);
    QMap<QString, FileState> leftFiles;
    QMap<QString, FileState> baseFiles;
    QMap<QString, FileState> rightFiles;
    QVector<QPair<QString, QString>> leftUnreadable;
    QVector<QPair<QString, QString>> baseUnreadable;
    QVector<QPair<QString, QString>> rightUnreadable;
    if (!addFiles(leftRoot, options, filterOpts, &leftFiles, &leftUnreadable, &result, shouldCancel)
        || !addFiles(baseRoot, options, filterOpts, &baseFiles, &baseUnreadable, &result, shouldCancel)
        || !addFiles(rightRoot, options, filterOpts, &rightFiles, &rightUnreadable, &result, shouldCancel)) {
        return result;
    }
    const auto isUnderUnreadable = [](const QString& foldedKey,
                                      const QVector<QPair<QString, QString>>& dirs) -> bool {
        for (const auto& d : dirs) {
            const QString prefix = d.first.toCaseFolded();
            if (foldedKey == prefix || foldedKey.startsWith(prefix + QLatin1Char('/'))) {
                return true;
            }
        }
        return false;
    };
    QMap<QString, QString> names;
    for (auto it = leftFiles.constBegin(); it != leftFiles.constEnd(); ++it) names[it.key()] = it.value().path;
    for (auto it = baseFiles.constBegin(); it != baseFiles.constEnd(); ++it) names[it.key()] = it.value().path;
    for (auto it = rightFiles.constBegin(); it != rightFiles.constEnd(); ++it) names[it.key()] = it.value().path;

    const QDir leftDir(leftRoot);
    const QDir baseDir(baseRoot);
    const QDir rightDir(rightRoot);
    for (auto it = names.constBegin(); it != names.constEnd(); ++it) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        const QString key = it.key();
        const FileState left = leftFiles.value(key);
        const FileState base = baseFiles.value(key);
        const FileState right = rightFiles.value(key);
        MergeEntry entry;
        entry.relativePath = left.present ? leftDir.relativeFilePath(left.path)
            : (base.present ? baseDir.relativeFilePath(base.path) : rightDir.relativeFilePath(right.path));
        entry.leftPath = left.path;
        entry.basePath = base.path;
        entry.rightPath = right.path;
        entry.leftSize = left.size;
        entry.baseSize = base.size;
        entry.rightSize = right.size;
        entry.leftModifiedMs = left.modifiedMs;
        entry.baseModifiedMs = base.modifiedMs;
        entry.rightModifiedMs = right.modifiedMs;

        if (isUnderUnreadable(key, leftUnreadable)
            || isUnderUnreadable(key, baseUnreadable)
            || isUnderUnreadable(key, rightUnreadable)) {
            entry.status = ReadError;
            entry.choice = Unresolved;
            entry.detail = QString::fromUtf8("所属目录无权读取或被占用，已阻止误判为删除");
            result.entries.append(entry);
            continue;
        }

        if (!left.present && !base.present && right.present) {
            entry.status = RightOnly;
        } else if (left.present && !base.present && !right.present) {
            entry.status = LeftOnly;
        } else if (base.present && !left.present && !right.present) {
            entry.status = DeletedByBoth;
        } else if (!base.present && left.present && right.present) {
            const CompareOutcome lr = compareTwoFiles(
                left, right, options.blockSize, shouldCancel,
                &result.filesOpenedForCompare, &result.bytesReadForCompare);
            if (lr == CompareOutcome::Canceled) {
                result.canceled = true;
                return result;
            }
            entry.status = (lr == CompareOutcome::ReadError)
                ? ReadError
                : (lr == CompareOutcome::Same ? BothAddedSame : AddedConflict);
        } else if (base.present && left.present && !right.present) {
            const CompareOutcome lb = compareTwoFiles(
                left, base, options.blockSize, shouldCancel,
                &result.filesOpenedForCompare, &result.bytesReadForCompare);
            if (lb == CompareOutcome::Canceled) {
                result.canceled = true;
                return result;
            }
            entry.status = (lb == CompareOutcome::ReadError)
                ? ReadError
                : (lb == CompareOutcome::Same ? RightDeleted : DeleteConflict);
        } else if (base.present && !left.present && right.present) {
            const CompareOutcome rb = compareTwoFiles(
                right, base, options.blockSize, shouldCancel,
                &result.filesOpenedForCompare, &result.bytesReadForCompare);
            if (rb == CompareOutcome::Canceled) {
                result.canceled = true;
                return result;
            }
            entry.status = (rb == CompareOutcome::ReadError)
                ? ReadError
                : (rb == CompareOutcome::Same ? LeftDeleted : DeleteConflict);
        } else {
            // All three present: single-pass 3-way compare (at most 1 read per file).
            const ThreeWayCompareResult cmp = compareThreeWaySinglePass(
                left, base, right, options.blockSize, shouldCancel,
                &result.filesOpenedForCompare, &result.bytesReadForCompare);
            if (cmp.canceled) {
                result.canceled = true;
                return result;
            }
            if (cmp.readError) {
                entry.status = ReadError;
            } else if (cmp.leftBase && cmp.rightBase) {
                entry.status = Equal;
            } else if (!cmp.leftBase && cmp.rightBase) {
                entry.status = LeftChanged;
            } else if (cmp.leftBase && !cmp.rightBase) {
                entry.status = RightChanged;
            } else if (cmp.leftRight) {
                entry.status = BothChangedSame;
            } else {
                entry.status = Conflict;
            }
        }
        entry.choice = recommendedChoice(entry.status);
        result.entries.append(entry);
    }
    if (!leftUnreadable.isEmpty() || !baseUnreadable.isEmpty() || !rightUnreadable.isEmpty()) {
        QMap<QString, MergeEntry> unreadableEntries;
        const auto recordDir = [&](const QVector<QPair<QString, QString>>& dirs, int side) {
            for (const auto& d : dirs) {
                const QString k = d.first.toCaseFolded();
                MergeEntry& e = unreadableEntries[k];
                if (e.relativePath.isEmpty()) {
                    e.relativePath = d.first;
                    e.status = ReadError;
                    e.choice = Unresolved;
                    e.detail = QString::fromUtf8("目录无法读取（权限不足或被占用）");
                }
                if (side == 0) e.leftPath = d.second;
                else if (side == 1) e.basePath = d.second;
                else e.rightPath = d.second;
            }
        };
        recordDir(leftUnreadable, 0);
        recordDir(baseUnreadable, 1);
        recordDir(rightUnreadable, 2);
        for (auto it = unreadableEntries.constBegin(); it != unreadableEntries.constEnd(); ++it) {
            result.entries.append(it.value());
        }
    }
    result.ok = true;
    return result;
}

QString statusName(MergeStatus status)
{
    switch (status) {
    case Equal: return QString::fromUtf8("三方相同");
    case LeftChanged: return QString::fromUtf8("仅左侧变更");
    case RightChanged: return QString::fromUtf8("仅右侧变更");
    case BothChangedSame: return QString::fromUtf8("左右变更相同");
    case Conflict: return QString::fromUtf8("左右均变更且冲突");
    case LeftOnly: return QString::fromUtf8("仅左侧新增");
    case RightOnly: return QString::fromUtf8("仅右侧新增");
    case BothAddedSame: return QString::fromUtf8("左右新增相同");
    case AddedConflict: return QString::fromUtf8("左右新增冲突");
    case DeletedByBoth: return QString::fromUtf8("左右均删除");
    case LeftDeleted: return QString::fromUtf8("仅左侧删除");
    case RightDeleted: return QString::fromUtf8("仅右侧删除");
    case DeleteConflict: return QString::fromUtf8("删除与修改冲突");
    case ReadError: return QString::fromUtf8("读取错误");
    case Merged: return QString::fromUtf8("已手动合并");
    }
    return QString();
}

QString choiceName(MergeChoice choice)
{
    switch (choice) {
    case Unresolved: return QString::fromUtf8("未选择");
    case UseLeft: return QString::fromUtf8("采用左侧");
    case UseBase: return QString::fromUtf8("采用基准");
    case UseRight: return QString::fromUtf8("采用右侧");
    case Skip: return QString::fromUtf8("跳过");
    case UseMerged: return QString::fromUtf8("已合并结果");
    }
    return QString();
}

MergeChoice recommendedChoice(MergeStatus status)
{
    switch (status) {
    case Equal:
        return UseBase;
    case DeletedByBoth:
    case LeftDeleted:
    case RightDeleted:
        return Skip;
    case LeftChanged:
    case LeftOnly:
        return UseLeft;
    case RightChanged:
    case RightOnly:
        return UseRight;
    case BothChangedSame:
    case BothAddedSame:
        return UseLeft;
    case Merged:
        return UseMerged;
    case Conflict:
    case AddedConflict:
    case DeleteConflict:
    case ReadError:
        return Unresolved;
    }
    return Unresolved;
}

bool setChoice(QVector<MergeEntry>* entries, int index, MergeChoice choice, QString* error)
{
    if (!entries || index < 0 || index >= entries->size()) {
        if (error) *error = QString::fromUtf8("三方合并选择项索引无效。");
        return false;
    }
    (*entries)[index].choice = choice;
    return true;
}

MergePlan buildPlan(const QVector<MergeEntry>& entries,
                    const QString& outputRoot,
                    QString* error)
{
    MergePlan plan;
    plan.totalCount = entries.size();
    plan.outputRoot = QDir::cleanPath(outputRoot);
    if (plan.outputRoot.isEmpty() || QDir::isRelativePath(plan.outputRoot)) {
        if (error) *error = QString::fromUtf8("三方合并输出文件夹必须是绝对路径。");
        return plan;
    }
    const QDir output(plan.outputRoot);
    const auto maybeQueueDelete = [&](const QString& destPath) {
        const QFileInfo fi(destPath);
        if (fi.exists() && fi.isFile() && !fi.isSymLink() && !fi.isSymbolicLink()) {
            plan.deletes.append(destPath);
            return true;
        }
        return false;
    };
    for (const MergeEntry& entry : entries) {
        if (entry.choice == Unresolved) {
            ++plan.unresolvedCount;
            continue;
        }
        const QString destPath = output.filePath(entry.relativePath);
        const bool isDeleteStatus = (entry.status == DeletedByBoth
            || entry.status == LeftDeleted
            || entry.status == RightDeleted);
        if (entry.choice == Skip) {
            if (!(isDeleteStatus && maybeQueueDelete(destPath))) {
                ++plan.skippedCount;
            }
            continue;
        }
        if (entry.choice == UseMerged) {
            if (entry.mergedPath.isEmpty()) {
                ++plan.skippedCount;
                continue;
            }
            const QFileInfo srcInfo(entry.mergedPath);
            const QFileInfo dstInfo(destPath);
            const QString srcCanon = srcInfo.exists()
                ? QDir::cleanPath(srcInfo.canonicalFilePath())
                : QDir::cleanPath(srcInfo.absoluteFilePath());
            const QString dstCanon = dstInfo.exists()
                ? QDir::cleanPath(dstInfo.canonicalFilePath())
                : QDir::cleanPath(dstInfo.absoluteFilePath());
            if (srcCanon.compare(dstCanon, Qt::CaseInsensitive) == 0) {
                continue;
            }
            foldercopy::CopyOperation copy;
            copy.sourcePath = entry.mergedPath;
            copy.destinationPath = destPath;
            copy.relativePath = entry.relativePath;
            plan.copies.append(copy);
            continue;
        }
        QString source;
        if (entry.choice == UseLeft) source = entry.leftPath;
        else if (entry.choice == UseBase) source = entry.basePath;
        else if (entry.choice == UseRight) source = entry.rightPath;
        if (source.isEmpty()) {
            if (!maybeQueueDelete(destPath)) {
                ++plan.skippedCount;
            }
            continue;
        }
        foldercopy::CopyOperation copy;
        copy.sourcePath = source;
        copy.destinationPath = destPath;
        copy.relativePath = entry.relativePath;
        plan.copies.append(copy);
    }
    plan.plannedCount = plan.copies.size() + plan.deletes.size();
    plan.canExecute = plan.unresolvedCount == 0;
    return plan;
}

} // namespace foldermerge
