#include "foldersync.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

foldercompare::FolderEntry entry(foldercompare::EntryStatus status,
                                 const QString& relativePath)
{
    foldercompare::FolderEntry value;
    value.status = status;
    value.relativePath = relativePath;
    return value;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    foldercompare::FolderEntry leftOnly = entry(foldercompare::LeftOnly,
                                                QStringLiteral("left-only.bin"));
    leftOnly.leftPath = QStringLiteral("C:/left/left-only.bin");
    foldercompare::FolderEntry rightOnly = entry(foldercompare::RightOnly,
                                                 QStringLiteral("right-only.bin"));
    rightOnly.rightPath = QStringLiteral("D:/right/right-only.bin");
    foldercompare::FolderEntry leftNewer = entry(foldercompare::Different,
                                                QStringLiteral("left-newer.bin"));
    leftNewer.leftPath = QStringLiteral("C:/left/left-newer.bin");
    leftNewer.rightPath = QStringLiteral("D:/right/left-newer.bin");
    leftNewer.leftModifiedMs = 10000;
    leftNewer.rightModifiedMs = 7000;
    foldercompare::FolderEntry rightNewer = entry(foldercompare::Different,
                                                 QStringLiteral("right-newer.bin"));
    rightNewer.leftPath = QStringLiteral("C:/left/right-newer.bin");
    rightNewer.rightPath = QStringLiteral("D:/right/right-newer.bin");
    rightNewer.leftModifiedMs = 1000;
    rightNewer.rightModifiedMs = 5000;
    foldercompare::FolderEntry conflict = entry(foldercompare::Different,
                                                QStringLiteral("conflict.bin"));
    conflict.leftPath = QStringLiteral("C:/left/conflict.bin");
    conflict.rightPath = QStringLiteral("D:/right/conflict.bin");
    conflict.leftModifiedMs = 10000;
    conflict.rightModifiedMs = 9000;
    foldercompare::FolderEntry missingTime = entry(foldercompare::Different,
                                                   QStringLiteral("missing-time.bin"));
    missingTime.leftPath = QStringLiteral("C:/left/missing-time.bin");
    missingTime.rightPath = QStringLiteral("D:/right/missing-time.bin");
    foldercompare::FolderEntry equal = entry(foldercompare::Equal,
                                             QStringLiteral("equal.bin"));

    int failures = 0;
    failures += !require(foldersync::recommendedAction(leftOnly)
                             == foldersync::CopyLeftToRight,
                         "left-only files should be proposed for the right side");
    failures += !require(foldersync::recommendedAction(rightOnly)
                             == foldersync::CopyRightToLeft,
                         "right-only files should be proposed for the left side");
    failures += !require(foldersync::recommendedAction(leftNewer)
                             == foldersync::CopyLeftToRight,
                         "newer left files should replace older right files");
    failures += !require(foldersync::recommendedAction(rightNewer)
                             == foldersync::CopyRightToLeft,
                         "newer right files should replace older left files");
    failures += !require(foldersync::recommendedAction(conflict)
                             == foldersync::Conflict,
                         "timestamps inside the tolerance should remain conflicts");
    failures += !require(foldersync::recommendedAction(missingTime)
                             == foldersync::Conflict,
                         "missing timestamps should remain conflicts");
    failures += !require(foldersync::recommendedAction(equal)
                             == foldersync::NoAction,
                         "equal files should not create synchronization work");

    // v6.6.0-2: unified DST 1-hour ignore in foldersync
    foldercompare::FolderEntry dstDiff = entry(foldercompare::Different,
                                               QStringLiteral("dst-diff.bin"));
    dstDiff.leftPath = QStringLiteral("C:/left/dst-diff.bin");
    dstDiff.rightPath = QStringLiteral("D:/right/dst-diff.bin");
    dstDiff.leftModifiedMs = 10000000;
    dstDiff.rightModifiedMs = 10000000 + 3600000;
    failures += !require(foldersync::recommendedAction(dstDiff, 2000, false)
                             == foldersync::CopyRightToLeft
                         && foldersync::recommendedAction(dstDiff, 2000, true)
                             == foldersync::Conflict,
                         "ignoreDstHour=true must prevent Sync from treating 1h DST offset as newer");

    const QVector<foldercompare::FolderEntry> entries =
        QVector<foldercompare::FolderEntry>()
            << leftOnly << rightOnly << leftNewer << rightNewer
            << conflict << missingTime << equal;
    const foldersync::OperationPlan plan = foldersync::buildOperationPlan(
        entries, QStringLiteral("C:/left"), QStringLiteral("D:/right"),
        foldersync::UpdateBoth);
    failures += !require(plan.plan.operations.size() == 4
                         && plan.totalCount == 7
                         && plan.plannedCount == 4
                         && plan.leftToRightCount == 2
                         && plan.rightToLeftCount == 2
                         && plan.conflictCount == 2
                         && plan.skippedCount == 1
                         && !plan.canExecute,
                         "plan should expose a non-executable conflict summary");
    failures += !require(plan.plan.operations.at(0).destinationPath
                             == QStringLiteral("D:/right/left-only.bin")
                         && plan.plan.operations.at(1).destinationPath
                             == QStringLiteral("C:/left/right-only.bin"),
                         "plan should preserve relative paths under the opposite root");

    const foldersync::OperationPlan mirrorRight = foldersync::buildOperationPlan(
        entries,
        QStringLiteral("C:/left"),
        QStringLiteral("D:/right"),
        foldersync::MirrorLeftToRight);
    failures += !require(mirrorRight.plan.operations.size() == 6
                             && mirrorRight.totalCount == 7
                             && mirrorRight.plannedCount == 6
                             && mirrorRight.leftToRightCount == 5
                             && mirrorRight.deleteRightCount == 1
                             && mirrorRight.rightToLeftCount == 0
                             && mirrorRight.deleteLeftCount == 0,
                         "mirror-to-right should replace differences and delete right orphans");
    failures += !require(mirrorRight.canExecute,
                         "mirror-to-right without conflicts should be executable");
    failures += !require(mirrorRight.plan.operations.at(1).type
                                 == folderoperation::DeleteFile
                             && mirrorRight.plan.operations.at(1).sourcePath
                                 == QStringLiteral("D:/right/right-only.bin"),
                         "mirror-to-right should express right orphan removal explicitly");

    const foldersync::OperationPlan oneWay = foldersync::buildOperationPlan(
        entries,
        QStringLiteral("C:/left"),
        QStringLiteral("D:/right"),
        foldersync::UpdateLeftToRight);
    failures += !require(oneWay.plan.operations.size() == 2
                             && oneWay.totalCount == 7
                             && oneWay.plannedCount == 2
                             && oneWay.leftToRightCount == 2
                             && oneWay.rightToLeftCount == 0
                             && oneWay.deleteLeftCount == 0
                             && oneWay.deleteRightCount == 0,
                         "one-way update should retain suggested copies without deleting files");
    failures += !require(!oneWay.canExecute && oneWay.conflictCount == 2,
                         "one-way update with an unresolved conflict should be blocked");

    QTemporaryDir directory;
    failures += !require(directory.isValid(),
                         "sync integration temporary directory should be valid");
    const QString actualLeft = directory.filePath(QStringLiteral("left"));
    const QString actualRight = directory.filePath(QStringLiteral("right"));
    QDir().mkpath(actualLeft);
    QDir().mkpath(actualRight);
    const QString leftSource = actualLeft + QStringLiteral("/from-left.bin");
    const QString rightSource = actualRight + QStringLiteral("/from-right.bin");
    failures += !require(writeFile(leftSource, QByteArray("left-data"))
                         && writeFile(rightSource, QByteArray("right-data")),
                         "sync integration source files should be written");
    foldercompare::FolderEntry actualLeftOnly = entry(
        foldercompare::LeftOnly, QStringLiteral("from-left.bin"));
    actualLeftOnly.leftPath = leftSource;
    foldercompare::FolderEntry actualRightOnly = entry(
        foldercompare::RightOnly, QStringLiteral("from-right.bin"));
    actualRightOnly.rightPath = rightSource;
    foldersync::OperationPlan actualPlan = foldersync::buildOperationPlan(
        QVector<foldercompare::FolderEntry>() << actualLeftOnly << actualRightOnly,
        actualLeft,
        actualRight,
        foldersync::UpdateBoth);
    const QString syncJournal = directory.filePath(QStringLiteral("sync.journal"));
    QString prepError;
    failures += !require(folderoperation::preparePlan(&actualPlan.plan, &prepError),
                         "sync plan should prepare cleanly");
    const folderoperation::Result execResult = folderoperation::executePlan(
        &actualPlan.plan, syncJournal, 4096);
    failures += !require(execResult.ok && !execResult.canceled,
                         "planned bidirectional sync should execute through folderoperation");
    failures += !require(actualPlan.totalCount == 2
                             && actualPlan.plannedCount == 2
                             && actualPlan.canExecute,
                         "executable sync result should expose a complete summary");
    failures += !require(readFile(actualRight + QStringLiteral("/from-left.bin"))
                             == QByteArray("left-data")
                         && readFile(actualLeft + QStringLiteral("/from-right.bin"))
                             == QByteArray("right-data"),
                         "bidirectional sync should copy each one-sided file to the opposite root");

    // v6.1.0-3: empty directory entries should be synced (CreateDirectory / DeleteDirectory) cleanly
    const QString dirSyncLeft = directory.filePath(QStringLiteral("dir_sync_left"));
    const QString dirSyncRight = directory.filePath(QStringLiteral("dir_sync_right"));
    QDir().mkpath(dirSyncLeft + QStringLiteral("/empty_sub"));
    QDir().mkpath(dirSyncRight + QStringLiteral("/orphan_dir"));
    const QString dirSyncFile = dirSyncLeft + QStringLiteral("/new-file.bin");
    failures += !require(writeFile(dirSyncFile, QByteArray("hello")),
                         "dir sync file should be written");
    foldercompare::FolderEntry dirSyncFileEntry = entry(foldercompare::LeftOnly, QStringLiteral("new-file.bin"));
    dirSyncFileEntry.leftPath = dirSyncFile;
    foldercompare::FolderEntry emptyDir = entry(foldercompare::LeftOnly, QStringLiteral("empty_sub/"));
    emptyDir.isDirectory = true;
    emptyDir.leftPath = dirSyncLeft + QStringLiteral("/empty_sub");
    foldercompare::FolderEntry orphanDir = entry(foldercompare::RightOnly, QStringLiteral("orphan_dir/"));
    orphanDir.isDirectory = true;
    orphanDir.rightPath = dirSyncRight + QStringLiteral("/orphan_dir");
    failures += !require(foldersync::recommendedAction(emptyDir) == foldersync::CopyLeftToRight,
                         "left-only directory entries should recommend CopyLeftToRight");
    foldersync::OperationPlan dirMirror = foldersync::buildOperationPlan(
        QVector<foldercompare::FolderEntry>() << emptyDir << orphanDir << dirSyncFileEntry,
        dirSyncLeft,
        dirSyncRight,
        foldersync::MirrorLeftToRight);
    failures += !require(dirMirror.canExecute && dirMirror.plannedCount == 3
                             && dirMirror.leftToRightCount == 2
                             && dirMirror.deleteRightCount == 1
                             && dirMirror.plan.operations.at(0).type == folderoperation::CreateDirectory
                             && dirMirror.plan.operations.at(1).type == folderoperation::DeleteDirectory,
                         "MirrorLeftToRight should create left-only empty dirs and delete right-only empty dirs");
    QString dirPrepErr;
    failures += !require(folderoperation::preparePlan(&dirMirror.plan, &dirPrepErr),
                         "preparePlan should validate CreateDirectory and DeleteDirectory operations");
    const auto dirExec = folderoperation::executePlan(
        &dirMirror.plan, QString(), 64 * 1024, {}, {}, {},
        [](const QString& path) { return QDir().rmdir(path); });
    failures += !require(dirExec.ok
                             && QFileInfo(dirSyncRight + QStringLiteral("/empty_sub")).isDir()
                             && !QFileInfo::exists(dirSyncRight + QStringLiteral("/orphan_dir"))
                             && readFile(dirSyncRight + QStringLiteral("/new-file.bin")) == QByteArray("hello"),
                         "executePlan should create left-only empty dir and remove right-only empty dir");

    // V5.8-1: Per-item conflict resolution overrides and non-blocking partial sync
    {
        QHash<QString, foldersync::SyncAction> overrides;
        overrides.insert(QStringLiteral("conflict.bin"), foldersync::CopyLeftToRight);
        overrides.insert(QStringLiteral("missing-time.bin"), foldersync::NoAction);
        const foldersync::OperationPlan resolved = foldersync::buildOperationPlan(
            entries, QStringLiteral("C:/left"), QStringLiteral("D:/right"),
            foldersync::UpdateBoth, 2000, overrides, true);
        failures += !require(resolved.canExecute && resolved.conflictCount == 0
                             && resolved.leftToRightCount == 3 && resolved.rightToLeftCount == 2
                             && resolved.plannedCount == 5,
                             "per-item overrides should resolve conflicts into executable plan");

        const foldersync::OperationPlan partial = foldersync::buildOperationPlan(
            entries, QStringLiteral("C:/left"), QStringLiteral("D:/right"),
            foldersync::UpdateBoth, 2000, {}, true);
        failures += !require(partial.canExecute && partial.conflictCount == 2
                             && partial.plannedCount == 4,
                             "skipUnresolvedConflicts should allow executing non-conflicting items");
    }

    // v6.7.0-4: Persistent bidirectional sync state (no deletion resurrection, both-modified conflict, rename/move detection)
    {
        const QString stateLeft = directory.filePath(QStringLiteral("state_left"));
        const QString stateRight = directory.filePath(QStringLiteral("state_right"));
        const QString stateJsonPath = directory.filePath(QStringLiteral("sync_state.json"));
        QDir().mkpath(stateLeft);
        QDir().mkpath(stateRight);
        const QByteArray renamePayload = "unique_renamed_payload_content_v6704_1234567890";
        failures += !require(writeFile(stateLeft + QStringLiteral("/deleted_on_left.txt"), QByteArray("old"))
                             && writeFile(stateRight + QStringLiteral("/deleted_on_left.txt"), QByteArray("old"))
                             && writeFile(stateLeft + QStringLiteral("/both_mod.txt"), QByteArray("base"))
                             && writeFile(stateRight + QStringLiteral("/both_mod.txt"), QByteArray("base"))
                             && writeFile(stateLeft + QStringLiteral("/old_name.bin"), renamePayload)
                             && writeFile(stateRight + QStringLiteral("/old_name.bin"), renamePayload),
                             "v6.7.0-4 sync state fixtures should be created");
        const auto initCmp = foldercompare::compareFolders(stateLeft, stateRight);
        const foldersync::SyncState savedState = foldersync::captureSyncState(
            initCmp.entries, stateLeft, stateRight, true);
        QString stateErr;
        failures += !require(foldersync::saveSyncState(stateJsonPath, savedState, &stateErr),
                             "saveSyncState must persist sync state atomically");
        foldersync::SyncState loadedState;
        failures += !require(foldersync::loadSyncState(stateJsonPath, &loadedState, &stateErr)
                                 && loadedState.entries.size() == 3,
                             "loadSyncState must restore all synced entries");

        // Now simulate: (1) Left deletes deleted_on_left.txt, (2) Both modify both_mod.txt with different timestamps,
        // (3) Left renames old_name.bin -> moved/new_name.bin
        QFile::remove(stateLeft + QStringLiteral("/deleted_on_left.txt"));
        writeFile(stateLeft + QStringLiteral("/both_mod.txt"), QByteArray("left_edit_longer"));
        writeFile(stateRight + QStringLiteral("/both_mod.txt"), QByteArray("right_edit_even_longer"));
        QFile::remove(stateLeft + QStringLiteral("/old_name.bin"));
        QDir().mkpath(stateLeft + QStringLiteral("/moved"));
        writeFile(stateLeft + QStringLiteral("/moved/new_name.bin"), renamePayload);

        const auto nextCmp = foldercompare::compareFolders(stateLeft, stateRight);
        const foldersync::OperationPlan bidirPlan = foldersync::buildOperationPlan(
            nextCmp.entries, stateLeft, stateRight, foldersync::UpdateBoth,
            2000, {}, true, false, &loadedState, true);
        bool sawDeleteRight = false;
        bool sawBothConflict = false;
        bool sawMove = false;
        for (const auto& item : bidirPlan.items) {
            if (item.relativePath == QStringLiteral("deleted_on_left.txt")
                && item.effectiveAction == foldersync::DeleteRight) {
                sawDeleteRight = true;
            }
            if (item.relativePath == QStringLiteral("both_mod.txt")
                && item.effectiveAction == foldersync::Conflict) {
                sawBothConflict = true;
            }
            if (item.relativePath == QStringLiteral("moved/new_name.bin")
                && item.effectiveAction == foldersync::MoveLeftToRight
                && item.moveSourcePath == QStringLiteral("old_name.bin")) {
                sawMove = true;
            }
        }
        failures += !require(sawDeleteRight && sawBothConflict && sawMove && bidirPlan.movedCount == 1,
                             "state-aware bidirectional sync must propagate deletion, flag both-modified conflict, and detect rename/move");

        // Regression (P0-A): Same-size files with DIFFERENT content must NEVER be misclassified as rename/move
        const QString diffLeft = directory.filePath(QStringLiteral("diff_size_left"));
        const QString diffRight = directory.filePath(QStringLiteral("diff_size_right"));
        QDir().mkpath(diffLeft);
        QDir().mkpath(diffRight);
        failures += !require(writeFile(diffLeft + QStringLiteral("/alpha.bin"), QByteArray("AAAAAAAAAAAAAAAA"))
                             && writeFile(diffRight + QStringLiteral("/beta.bin"), QByteArray("BBBBBBBBBBBBBBBB")),
                             "same-size different-content rename guard fixtures should be written");
        const auto diffCmp = foldercompare::compareFolders(diffLeft, diffRight);
        const foldersync::OperationPlan diffPlan = foldersync::buildOperationPlan(
            diffCmp.entries, diffLeft, diffRight, foldersync::MirrorLeftToRight,
            2000, {}, true, false, nullptr, true);
        failures += !require(diffPlan.movedCount == 0 && diffPlan.leftToRightCount == 1 && diffPlan.deleteRightCount == 1,
                             "same-size files with different CRC must never be paired as rename/move");

        // v7.8.0: Symlink / directory junction safety bottom line — sync must never recommend modifying reparse links
        foldercompare::FolderEntry linkEntry = entry(foldercompare::LeftOnly, QStringLiteral("ext_link"));
        linkEntry.leftLinkKind = foldercompare::LinkKind::DirectoryJunction;
        foldercompare::FolderEntry symEntry = entry(foldercompare::Different, QStringLiteral("sym_file"));
        symEntry.leftLinkKind = foldercompare::LinkKind::FileSymlink;
        symEntry.rightLinkKind = foldercompare::LinkKind::FileSymlink;
        failures += !require(foldersync::recommendedAction(linkEntry) == foldersync::NoAction
                             && foldersync::recommendedAction(symEntry) == foldersync::NoAction,
                             "sync must never recommend copying or overwriting symlink/junction entries");

        // v9.0.0 Bug 8 regression: persisted prev.crc32 must detect same-size/same-mtime edits in bidirectional sync
        const QString crcLeft = directory.filePath(QStringLiteral("crc_left"));
        const QString crcRight = directory.filePath(QStringLiteral("crc_right"));
        QDir().mkpath(crcLeft);
        QDir().mkpath(crcRight);
        const QString bothPathL = crcLeft + QStringLiteral("/both_same_size.txt");
        const QString bothPathR = crcRight + QStringLiteral("/both_same_size.txt");
        const QString delModPathL = crcLeft + QStringLiteral("/del_vs_same_size_mod.txt");
        const QString delModPathR = crcRight + QStringLiteral("/del_vs_same_size_mod.txt");
        const QString oneSidePathL = crcLeft + QStringLiteral("/one_side_same_size.txt");
        const QString oneSidePathR = crcRight + QStringLiteral("/one_side_same_size.txt");
        failures += !require(writeFile(bothPathL, "AAAA") && writeFile(bothPathR, "AAAA")
                             && writeFile(delModPathL, "BBBB") && writeFile(delModPathR, "BBBB")
                             && writeFile(oneSidePathL, "1111") && writeFile(oneSidePathR, "1111"),
                             "CRC conflict fixtures should be created");
        const auto crcInitCmp = foldercompare::compareFolders(crcLeft, crcRight);
        const foldersync::SyncState crcState = foldersync::captureSyncState(
            crcInitCmp.entries, crcLeft, crcRight, true);
        const auto setMtime = [](const QString& p, qint64 ms) {
            QFile f(p);
            if (f.open(QIODevice::ReadWrite)) {
                f.setFileTime(QDateTime::fromMSecsSinceEpoch(ms), QFileDevice::FileModificationTime);
            }
        };
        const qint64 origBothMs = crcState.entries.value(QStringLiteral("both_same_size.txt")).leftModifiedMs;
        const qint64 origDelMs = crcState.entries.value(QStringLiteral("del_vs_same_size_mod.txt")).rightModifiedMs;
        const qint64 origOneMs = crcState.entries.value(QStringLiteral("one_side_same_size.txt")).leftModifiedMs;

        // Modify with SAME size and restore ORIGINAL mtime so only prev.crc32 can detect the change
        writeFile(bothPathL, "XXXX"); setMtime(bothPathL, origBothMs);
        writeFile(bothPathR, "YYYY"); setMtime(bothPathR, origBothMs);
        QFile::remove(delModPathL);
        writeFile(delModPathR, "ZZZZ"); setMtime(delModPathR, origDelMs);
        writeFile(oneSidePathL, "2222"); setMtime(oneSidePathL, origOneMs);

        foldercompare::FolderCompareOptions crcCmpOpts;
        crcCmpOpts.compareContent = true;
        const auto crcNextCmp = foldercompare::compareFolders(crcLeft, crcRight, crcCmpOpts);
        const foldersync::OperationPlan crcPlan = foldersync::buildOperationPlan(
            crcNextCmp.entries, crcLeft, crcRight, foldersync::UpdateBoth,
            2000, {}, true, false, &crcState, false);
        bool bothCrcConflict = false;
        bool delModCrcConflict = false;
        bool oneSideCrcCopy = false;
        for (const auto& item : crcPlan.items) {
            if (item.relativePath == QStringLiteral("both_same_size.txt")) {
                bothCrcConflict = (item.effectiveAction == foldersync::Conflict);
            } else if (item.relativePath == QStringLiteral("del_vs_same_size_mod.txt")) {
                delModCrcConflict = (item.effectiveAction == foldersync::Conflict);
            } else if (item.relativePath == QStringLiteral("one_side_same_size.txt")) {
                oneSideCrcCopy = (item.effectiveAction == foldersync::CopyLeftToRight);
            }
        }
        failures += !require(bothCrcConflict && delModCrcConflict && oneSideCrcCopy,
                             "bidirectional sync must use persisted prev.crc32 to flag same-size/same-mtime conflicts and single-side edits");
    }

    if (failures == 0) {
        std::cout << "All folder sync tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
