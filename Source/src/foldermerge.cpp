#include "foldermerge.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMap>

namespace {

struct FileState {
    bool present = false;
    QString path;
    qint64 size = -1;
};

bool addFiles(const QString& root, QMap<QString, FileState>* files, QString* error)
{
    const QFileInfo rootInfo(root);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        if (error) *error = QString::fromUtf8("三方合并输入文件夹不存在或不可读：") + root;
        return false;
    }
    const QDir directory(root);
    QDirIterator iterator(root, QDir::Files | QDir::NoDotAndDotDot,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        const QFileInfo info = iterator.fileInfo();
        if (info.isSymLink() || info.isSymbolicLink() || info.isJunction()) {
            if (error) *error = QString::fromUtf8("三方合并不支持符号链接或 Junction：") + path;
            return false;
        }
        const QString relative = QDir::cleanPath(directory.relativeFilePath(path));
        FileState& state = (*files)[relative.toCaseFolded()];
        state.present = true;
        state.path = path;
        state.size = info.size();
    }
    return true;
}

enum class CompareOutcome {
    Same,
    Different,
    ReadError,
    Canceled
};

CompareOutcome compareFileState(const FileState& left, const FileState& right, qint64 blockSize,
                                foldermerge::CancelCallback shouldCancel)
{
    if (!left.present || !right.present) {
        return left.present == right.present ? CompareOutcome::Same : CompareOutcome::Different;
    }
    if (left.size < 0 || right.size < 0) return CompareOutcome::ReadError;
    if (left.size != right.size) return CompareOutcome::Different;
    QFile leftFile(left.path);
    QFile rightFile(right.path);
    if (!leftFile.open(QIODevice::ReadOnly) || !rightFile.open(QIODevice::ReadOnly)) {
        return CompareOutcome::ReadError;
    }
    qint64 remaining = left.size;
    const qint64 chunk = qMax<qint64>(1, blockSize);
    while (remaining > 0) {
        if (shouldCancel && shouldCancel()) {
            return CompareOutcome::Canceled;
        }
        const qint64 amount = qMin(remaining, chunk);
        const QByteArray leftData = leftFile.read(amount);
        const QByteArray rightData = rightFile.read(amount);
        if (leftData.size() != amount || rightData.size() != amount) {
            return CompareOutcome::ReadError;
        }
        if (leftData != rightData) return CompareOutcome::Different;
        remaining -= amount;
    }
    if (!leftFile.atEnd() || !rightFile.atEnd()) {
        return CompareOutcome::ReadError;
    }
    return CompareOutcome::Same;
}

} // namespace

namespace foldermerge {

MergeEntry::MergeEntry()
    : leftSize(-1),
      baseSize(-1),
      rightSize(-1),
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
    MergeResult result;
    if (blockSize <= 0) {
        result.error = QString::fromUtf8("三方合并块大小必须大于 0。");
        return result;
    }
    QMap<QString, FileState> leftFiles;
    QMap<QString, FileState> baseFiles;
    QMap<QString, FileState> rightFiles;
    if (!addFiles(leftRoot, &leftFiles, &result.error)
        || !addFiles(baseRoot, &baseFiles, &result.error)
        || !addFiles(rightRoot, &rightFiles, &result.error)) {
        return result;
    }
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
        const CompareOutcome leftBaseRes = compareFileState(left, base, blockSize, shouldCancel);
        if (leftBaseRes == CompareOutcome::Canceled) {
            result.canceled = true;
            return result;
        }
        const CompareOutcome rightBaseRes = compareFileState(right, base, blockSize, shouldCancel);
        if (rightBaseRes == CompareOutcome::Canceled) {
            result.canceled = true;
            return result;
        }
        const CompareOutcome leftRightRes = compareFileState(left, right, blockSize, shouldCancel);
        if (leftRightRes == CompareOutcome::Canceled) {
            result.canceled = true;
            return result;
        }
        const bool anyReadError = leftBaseRes == CompareOutcome::ReadError
            || rightBaseRes == CompareOutcome::ReadError
            || leftRightRes == CompareOutcome::ReadError;
        const bool leftBase = leftBaseRes == CompareOutcome::Same;
        const bool rightBase = rightBaseRes == CompareOutcome::Same;
        const bool leftRight = leftRightRes == CompareOutcome::Same;
        if (anyReadError) {
            entry.status = ReadError;
        } else if (!left.present && !base.present && right.present) {
            entry.status = RightOnly;
        } else if (left.present && !base.present && !right.present) {
            entry.status = LeftOnly;
        } else if (!base.present && left.present && right.present) {
            entry.status = leftRight ? BothAddedSame : AddedConflict;
        } else if (base.present && !left.present && !right.present) {
            entry.status = DeletedByBoth;
        } else if (leftBase && rightBase) {
            entry.status = Equal;
        } else if (!leftBase && rightBase) {
            entry.status = LeftChanged;
        } else if (leftBase && !rightBase) {
            entry.status = RightChanged;
        } else if (leftRight) {
            entry.status = BothChangedSame;
        } else if (!left.present || !right.present) {
            entry.status = DeleteConflict;
        } else {
            entry.status = Conflict;
        }
        entry.choice = recommendedChoice(entry.status);
        result.entries.append(entry);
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
    for (const MergeEntry& entry : entries) {
        if (entry.choice == Unresolved) {
            ++plan.unresolvedCount;
            continue;
        }
        if (entry.choice == Skip) {
            ++plan.skippedCount;
            continue;
        }
        const QString destPath = output.filePath(entry.relativePath);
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
                // Already saved directly to the target output path via TextMergeDialog.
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
            ++plan.skippedCount;
            continue;
        }
        foldercopy::CopyOperation copy;
        copy.sourcePath = source;
        copy.destinationPath = destPath;
        copy.relativePath = entry.relativePath;
        plan.copies.append(copy);
    }
    plan.plannedCount = plan.copies.size();
    plan.canExecute = plan.unresolvedCount == 0;
    return plan;
}

} // namespace foldermerge
