#include "foldermerge.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool writeFile(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

bool require(bool value, const char* message)
{
    if (!value) std::cerr << message << std::endl;
    return value;
}

} // namespace

int main()
{
    QTemporaryDir temp;
    if (!require(temp.isValid(), "temporary directory")) return 1;
    const QString left = temp.filePath("left");
    const QString base = temp.filePath("base");
    const QString right = temp.filePath("right");
    QDir().mkpath(left);
    QDir().mkpath(base);
    QDir().mkpath(right);
    if (!require(writeFile(left + "/same.bin", "same")
                     && writeFile(base + "/same.bin", "same")
                     && writeFile(right + "/same.bin", "same"), "write same")) return 1;
    if (!require(writeFile(base + "/deleted.txt", "gone"), "write deleted")) return 1;
    if (!require(writeFile(left + "/left.txt", "left"), "write left")) return 1;
    if (!require(writeFile(base + "/left.txt", "base"), "write base")) return 1;
    if (!require(writeFile(right + "/left.txt", "base"), "write right base")) return 1;
    if (!require(writeFile(left + "/conflict.txt", "L"), "write conflict left")) return 1;
    if (!require(writeFile(base + "/conflict.txt", "B"), "write conflict base")) return 1;
    if (!require(writeFile(right + "/conflict.txt", "R"), "write conflict right")) return 1;
    if (!require(writeFile(left + "/add.txt", "A"), "write add left")) return 1;
    if (!require(writeFile(right + "/add.txt", "A"), "write add right")) return 1;

    const foldermerge::MergeResult result = foldermerge::analyzeFolders(left, base, right);
    if (!require(result.ok && result.entries.size() == 5, "analyze result")) return 1;
    bool sawSame = false;
    bool sawDeleted = false;
    bool sawLeft = false;
    bool sawConflict = false;
    bool sawAdded = false;
    int deletedIndex = -1;
    for (int i = 0; i < result.entries.size(); ++i) {
        const foldermerge::MergeEntry& entry = result.entries.at(i);
        if (entry.relativePath == "same.bin") {
            sawSame = entry.status == foldermerge::Equal && entry.choice == foldermerge::UseBase;
        }
        if (entry.relativePath == "deleted.txt") {
            sawDeleted = entry.status == foldermerge::DeletedByBoth
                && entry.choice == foldermerge::Skip;
            deletedIndex = i;
        }
        if (entry.relativePath == "left.txt") sawLeft = entry.status == foldermerge::LeftChanged;
        if (entry.relativePath == "conflict.txt") sawConflict = entry.status == foldermerge::Conflict;
        if (entry.relativePath == "add.txt") sawAdded = entry.status == foldermerge::BothAddedSame;
    }
    if (!require(sawSame && sawDeleted && sawLeft && sawConflict && sawAdded && deletedIndex >= 0,
                 "status classification")) return 1;

    QVector<foldermerge::MergeEntry> entries = result.entries;
    int conflictIndex = -1;
    for (int i = 0; i < entries.size(); ++i) {
        if (entries.at(i).relativePath == "conflict.txt") conflictIndex = i;
    }
    QString error;
    if (!require(foldermerge::setChoice(&entries, conflictIndex,
                                        foldermerge::UseRight, &error), "set choice")) return 1;
    const foldermerge::MergePlan plan = foldermerge::buildPlan(entries, temp.filePath("out"), &error);
    bool copiedDeleted = false;
    for (const foldercopy::CopyOperation& op : plan.copies) {
        if (op.relativePath == "deleted.txt") copiedDeleted = true;
    }
    if (!require(plan.totalCount == 5 && plan.plannedCount == 4 && plan.skippedCount == 1
                     && plan.unresolvedCount == 0 && plan.copies.size() == 4
                     && !copiedDeleted && plan.canExecute, "build plan summary")) return 1;

    if (!require(foldermerge::setChoice(&entries, deletedIndex,
                                        foldermerge::UseBase, &error), "override deleted choice")) return 1;
    const foldermerge::MergePlan restored = foldermerge::buildPlan(entries, temp.filePath("out"), &error);
    if (!require(restored.plannedCount == 5 && restored.skippedCount == 0,
                 "explicit UseBase on DeletedByBoth should still copy base")) return 1;

    // Fix-1 regression: all-skipped merge plan is valid and executable with 0 copies
    for (int i = 0; i < entries.size(); ++i) {
        if (!require(foldermerge::setChoice(&entries, i, foldermerge::Skip, &error), "skip all")) return 1;
    }
    const foldermerge::MergePlan allSkipped = foldermerge::buildPlan(entries, temp.filePath("out"), &error);
    if (!require(allSkipped.canExecute && allSkipped.plannedCount == 0
                 && allSkipped.skippedCount == entries.size(),
                 "all-skipped merge plan should remain executable")) return 1;
    return 0;
}
