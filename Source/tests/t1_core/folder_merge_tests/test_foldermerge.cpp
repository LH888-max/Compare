#include "foldermerge.h"

#include <QDir>
#include <QFile>
#include <QProcess>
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

    // v6.5.0-4: Single-pass 3-way compare eliminates 3x redundant disk reads,
    // supports include/exclude filters, and skips symlinks/junctions without failing the batch.
    {
        QTemporaryDir v65Temp;
        if (!require(v65Temp.isValid(), "v65 merge temp dir")) return 1;
        const QString lDir = v65Temp.filePath(QStringLiteral("l"));
        const QString bDir = v65Temp.filePath(QStringLiteral("b"));
        const QString rDir = v65Temp.filePath(QStringLiteral("r"));
        const QString targetDir = v65Temp.filePath(QStringLiteral("ext_target"));
        QDir().mkpath(lDir);
        QDir().mkpath(bDir);
        QDir().mkpath(rDir);
        QDir().mkpath(targetDir);

        const QByteArray payload128k(128 * 1024, 'Z');
        if (!require(writeFile(lDir + QStringLiteral("/big_same.dat"), payload128k)
                     && writeFile(bDir + QStringLiteral("/big_same.dat"), payload128k)
                     && writeFile(rDir + QStringLiteral("/big_same.dat"), payload128k)
                     && writeFile(lDir + QStringLiteral("/size_diff.dat"), QByteArray(100, 'A'))
                     && writeFile(bDir + QStringLiteral("/size_diff.dat"), QByteArray(200, 'B'))
                     && writeFile(rDir + QStringLiteral("/size_diff.dat"), QByteArray(300, 'C'))
                     && writeFile(lDir + QStringLiteral("/node_modules/pkg.js"), "left")
                     && writeFile(bDir + QStringLiteral("/node_modules/pkg.js"), "base")
                     && writeFile(rDir + QStringLiteral("/node_modules/pkg.js"), "right")
                     && writeFile(lDir + QStringLiteral("/ignore.tmp"), "tmp")
                     && writeFile(targetDir + QStringLiteral("/outside.txt"), "outside"),
                     "v65 merge fixtures")) return 1;

        // Create a Windows directory junction (does not require admin privileges)
        const QString junctionPath = QDir::toNativeSeparators(lDir + QStringLiteral("/linked_dir"));
        const QString targetNative = QDir::toNativeSeparators(targetDir);
        QProcess::execute(QStringLiteral("cmd.exe"),
                          {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"),
                           junctionPath, targetNative});

        foldermerge::MergeOptions opts;
        opts.includePatterns = QStringList{QStringLiteral("*.dat")};
        opts.excludePatterns = QStringList{QStringLiteral("node_modules"), QStringLiteral("*.tmp")};
        opts.skipSymlinks = true;
        const foldermerge::MergeResult res = foldermerge::analyzeFolders(lDir, bDir, rDir, opts);
        if (!require(res.ok && res.entries.size() == 2,
                     "filtered analyzeFolders with junction should succeed with only 2 .dat entries")) return 1;
        if (!require(res.filesOpenedForCompare == 3
                     && res.bytesReadForCompare == static_cast<quint64>(payload128k.size()) * 3ull,
                     "single-pass 3-way compare must open equal-size triple once (3 opens, 0 for size-distinct)")) return 1;
        if (QFileInfo::exists(lDir + QStringLiteral("/linked_dir"))) {
            if (!require(res.skippedSymlinks >= 1,
                         "skipSymlinks=true should record skipped directory junction")) return 1;
            foldermerge::MergeOptions strictOpts = opts;
            strictOpts.skipSymlinks = false;
            const foldermerge::MergeResult strictRes = foldermerge::analyzeFolders(lDir, bDir, rDir, strictOpts);
            if (!require(!strictRes.ok,
                         "skipSymlinks=false should reject junction when strict mode is explicitly requested")) return 1;
            QProcess::execute(QStringLiteral("cmd.exe"),
                              {QStringLiteral("/c"), QStringLiteral("rmdir"), junctionPath});
        }
    }

    // v6.6.0-2: single-side deletion classification (LeftDeleted / RightDeleted), timestamps,
    // and non-empty output zombie file cleanup in buildPlan().
    {
        QTemporaryDir delTemp;
        if (!require(delTemp.isValid(), "v66 delete temp dir")) return 1;
        const QString dl = delTemp.filePath(QStringLiteral("l"));
        const QString db = delTemp.filePath(QStringLiteral("b"));
        const QString dr = delTemp.filePath(QStringLiteral("r"));
        const QString dout = delTemp.filePath(QStringLiteral("out"));
        QDir().mkpath(dl);
        QDir().mkpath(db);
        QDir().mkpath(dr);
        QDir().mkpath(dout);
        if (!require(writeFile(db + "/del_by_left.txt", "same")
                     && writeFile(dr + "/del_by_left.txt", "same")
                     && writeFile(db + "/del_by_right.txt", "same")
                     && writeFile(dl + "/del_by_right.txt", "same")
                     && writeFile(dout + "/del_by_left.txt", "stale")
                     && writeFile(dout + "/del_by_right.txt", "stale"),
                     "write single-side delete fixtures")) return 1;
        const foldermerge::MergeResult delRes = foldermerge::analyzeFolders(dl, db, dr);
        if (!require(delRes.ok && delRes.entries.size() == 2, "analyze single-side deletions")) return 1;
        bool sawLeftDel = false;
        bool sawRightDel = false;
        for (const auto& e : delRes.entries) {
            if (e.relativePath == QStringLiteral("del_by_left.txt")) {
                sawLeftDel = (e.status == foldermerge::LeftDeleted
                              && e.choice == foldermerge::Skip
                              && e.baseModifiedMs > 0 && e.rightModifiedMs > 0 && e.leftModifiedMs < 0);
            }
            if (e.relativePath == QStringLiteral("del_by_right.txt")) {
                sawRightDel = (e.status == foldermerge::RightDeleted
                               && e.choice == foldermerge::Skip
                               && e.baseModifiedMs > 0 && e.leftModifiedMs > 0 && e.rightModifiedMs < 0);
            }
        }
        if (!require(sawLeftDel && sawRightDel,
                     "single-side deletions must classify as LeftDeleted/RightDeleted with timestamps")) return 1;
        QString delErr;
        const foldermerge::MergePlan delPlan = foldermerge::buildPlan(delRes.entries, dout, &delErr);
        if (!require(delPlan.canExecute && delPlan.deletes.size() == 2 && delPlan.plannedCount == 2,
                     "buildPlan must queue stale zombie files in non-empty output for deletion")) return 1;
    }

    // v9.0.0 Bug 1 regression: unreadable/access-denied subdirectory must record ReadError, never LeftDeleted
#ifdef Q_OS_WIN
    {
        const QString ul = temp.filePath(QStringLiteral("unreadable_left"));
        const QString ub = temp.filePath(QStringLiteral("unreadable_base"));
        const QString ur = temp.filePath(QStringLiteral("unreadable_right"));
        const QString uout = temp.filePath(QStringLiteral("unreadable_out"));
        const QString lockedSub = ul + QStringLiteral("/locked_sub");
        const QString lockedOnly = ul + QStringLiteral("/locked_only");
        if (!require(QDir().mkpath(lockedSub) && QDir().mkpath(lockedOnly)
                     && writeFile(lockedSub + QStringLiteral("/keep.txt"), "precious")
                     && writeFile(ub + QStringLiteral("/locked_sub/keep.txt"), "precious")
                     && writeFile(ur + QStringLiteral("/locked_sub/keep.txt"), "precious")
                     && writeFile(uout + QStringLiteral("/locked_sub/keep.txt"), "precious"),
                     "write unreadable-dir regression fixtures")) return 1;

        struct AclRestoreGuard {
            QStringList paths;
            ~AclRestoreGuard()
            {
                for (const QString& p : paths) {
                    QProcess::execute(QStringLiteral("icacls"),
                                      {QDir::toNativeSeparators(p), QStringLiteral("/remove:d"), QStringLiteral("*S-1-1-0")});
                }
            }
        } aclGuard{{lockedSub, lockedOnly}};

        const int deny1 = QProcess::execute(
            QStringLiteral("icacls"),
            {QDir::toNativeSeparators(lockedSub), QStringLiteral("/deny"), QStringLiteral("*S-1-1-0:(OI)(CI)(R)")});
        const int deny2 = QProcess::execute(
            QStringLiteral("icacls"),
            {QDir::toNativeSeparators(lockedOnly), QStringLiteral("/deny"), QStringLiteral("*S-1-1-0:(OI)(CI)(R)")});
        if (!require(deny1 == 0 && deny2 == 0, "icacls deny read on test subdirectories must succeed")) return 1;

        const foldermerge::MergeResult res = foldermerge::analyzeFolders(ul, ub, ur);
        if (!require(res.ok, "analyzeFolders with unreadable subdirectory must complete with ReadError entries")) return 1;
        bool keepIsReadError = false;
        bool keepMisclassifiedDeleted = false;
        bool lockedOnlyReported = false;
        for (const auto& e : res.entries) {
            if (e.relativePath == QStringLiteral("locked_sub/keep.txt")) {
                keepIsReadError = (e.status == foldermerge::ReadError && e.choice == foldermerge::Unresolved);
                keepMisclassifiedDeleted = (e.status == foldermerge::LeftDeleted || e.status == foldermerge::DeletedByBoth);
            }
            if (e.relativePath == QStringLiteral("locked_only")) {
                lockedOnlyReported = (e.status == foldermerge::ReadError && e.choice == foldermerge::Unresolved);
            }
        }
        if (!require(keepIsReadError && !keepMisclassifiedDeleted && lockedOnlyReported,
                     "unreadable subdirectory and files beneath it must be ReadError/Unresolved, never LeftDeleted")) return 1;
        QString planErr;
        const foldermerge::MergePlan plan = foldermerge::buildPlan(res.entries, uout, &planErr);
        if (!require(!plan.canExecute && plan.unresolvedCount >= 2 && plan.deletes.isEmpty(),
                     "buildPlan must block execution and never queue deletes under an unreadable directory")) return 1;
    }
#endif
    return 0;
}
