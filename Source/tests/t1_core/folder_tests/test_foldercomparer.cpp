#include "foldercomparer.h"
#include "folderoperation.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

bool setModifiedTime(const QString& path, qint64 milliseconds)
{
    QFile file(path);
    return file.open(QIODevice::ReadWrite)
        && file.setFileTime(QDateTime::fromMSecsSinceEpoch(milliseconds, Qt::UTC),
                            QFileDevice::FileModificationTime);
}

const foldercompare::FolderEntry* findEntry(
    const QVector<foldercompare::FolderEntry>& entries,
    const QString& relativePath)
{
    for (int i = 0; i < entries.size(); ++i) {
        if (entries.at(i).relativePath.compare(relativePath, Qt::CaseInsensitive) == 0) {
            return &entries.at(i);
        }
    }
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    const QString left = directory.filePath(QStringLiteral("left"));
    const QString right = directory.filePath(QStringLiteral("right"));
    QDir().mkpath(left);
    QDir().mkpath(right);
    int failures = 0;
    failures += !require(writeFile(left + QStringLiteral("/same.bin"), QByteArray("0123456789"))
                         && writeFile(right + QStringLiteral("/same.bin"), QByteArray("0123456789")),
                         "equal fixtures should be written");
    const qint64 timestampBase = QDateTime(QDate(2020, 1, 1), QTime(0, 0), Qt::UTC)
        .toMSecsSinceEpoch();
    failures += !require(setModifiedTime(left + QStringLiteral("/same.bin"), timestampBase)
                         && setModifiedTime(right + QStringLiteral("/same.bin"), timestampBase + 6000),
                         "timestamp fixtures should be configured");
    failures += !require(writeFile(left + QStringLiteral("/different.bin"), QByteArray("AAAAAA"))
                         && writeFile(right + QStringLiteral("/different.bin"), QByteArray("AAAABA")),
                         "different fixtures should be written");
    failures += !require(writeFile(left + QStringLiteral("/size.bin"), QByteArray("short"))
                         && writeFile(right + QStringLiteral("/size.bin"), QByteArray("longer")),
                         "size fixtures should be written");
    failures += !require(writeFile(left + QStringLiteral("/only-left.bin"), QByteArray("L"))
                         && writeFile(right + QStringLiteral("/only-right.bin"), QByteArray("R")),
                         "one-sided fixtures should be written");
    failures += !require(writeFile(left + QStringLiteral("/nested/跨块.bin"), QByteArray("abcdefghij"))
                         && writeFile(right + QStringLiteral("/nested/跨块.bin"), QByteArray("abcdefghij")),
                         "nested unicode fixtures should be written");

    // v6.6.0-2: default options use BC5-style Size + Modified Time (2s tolerance) fast compare
    {
        foldercompare::FolderCompareOptions defaultOpts;
        failures += !require(!defaultOpts.compareContent
                             && defaultOpts.compareModifiedTimes
                             && defaultOpts.modifiedTimeToleranceSeconds == 2,
                             "default FolderCompareOptions should use BC5-style size+mtime (2s) fast compare");
        const foldercompare::FolderCompareResult fastRes = foldercompare::compareFolders(
            left, right, defaultOpts);
        const foldercompare::FolderEntry* fastSame = findEntry(fastRes.entries, QStringLiteral("same.bin"));
        const foldercompare::FolderEntry* fastDiff = findEntry(fastRes.entries, QStringLiteral("different.bin"));
        const foldercompare::FolderEntry* fastSize = findEntry(fastRes.entries, QStringLiteral("size.bin"));
        failures += !require(fastRes.ok
                             && fastSame && fastSame->status == foldercompare::RightNewer
                             && fastDiff && fastDiff->status == foldercompare::Equal
                             && fastSize && fastSize->status == foldercompare::Different,
                             "default fast compare should report +6s newer arrow, skip same-size content scan, and catch size diff");
    }

    foldercompare::FolderCompareOptions options;
    options.compareContent = true;
    options.compareModifiedTimes = false;
    options.modifiedTimeToleranceSeconds = 0;
    options.blockSize = 3;
    QVector<foldercompare::FolderProgress> progress;
    const foldercompare::FolderCompareResult result = foldercompare::compareFolders(
        left,
        right,
        options,
        foldercompare::CancelCallback(),
        [&progress](const foldercompare::FolderProgress& value) { progress.append(value); });
    failures += !require(result.ok && !result.canceled && result.entries.size() == 6,
                         "exact recursive comparison should complete with all files");

    const foldercompare::FolderEntry* same = findEntry(result.entries, QStringLiteral("same.bin"));
    const foldercompare::FolderEntry* different = findEntry(result.entries, QStringLiteral("different.bin"));
    const foldercompare::FolderEntry* size = findEntry(result.entries, QStringLiteral("size.bin"));
    const foldercompare::FolderEntry* leftOnly = findEntry(result.entries, QStringLiteral("only-left.bin"));
    const foldercompare::FolderEntry* rightOnly = findEntry(result.entries, QStringLiteral("only-right.bin"));
    const foldercompare::FolderEntry* nested = findEntry(result.entries, QStringLiteral("nested/跨块.bin"));
    failures += !require(same && same->status == foldercompare::Equal,
                         "content-only options should ignore timestamp-only differences");
    failures += !require(same && same->leftModifiedMs >= 0 && same->rightModifiedMs >= 0,
                         "common files should retain both modification timestamps");
    failures += !require(different && different->status == foldercompare::Different,
                         "same-size content difference should be detected");
    failures += !require(size && size->status == foldercompare::Different,
                         "size difference should be detected without content scanning");
    failures += !require(leftOnly && leftOnly->status == foldercompare::LeftOnly,
                         "left-only file should be classified");
    failures += !require(leftOnly && leftOnly->leftModifiedMs >= 0
                         && leftOnly->rightModifiedMs < 0,
                         "left-only files should retain only the available timestamp");
    failures += !require(rightOnly && rightOnly->status == foldercompare::RightOnly,
                         "right-only file should be classified");
    failures += !require(rightOnly && rightOnly->rightModifiedMs >= 0
                         && rightOnly->leftModifiedMs < 0,
                         "right-only files should retain only the available timestamp");
    failures += !require(nested && nested->status == foldercompare::Equal,
                         "nested unicode path should compare across small blocks");
    failures += !require(!progress.isEmpty() && !progress.last().enumerating
                         && progress.last().filesProcessed == progress.last().filesTotal,
                         "progress should cover enumeration and all classified files");

    foldercompare::FolderCompareOptions sizeOnlyOptions;
    sizeOnlyOptions.compareContent = false;
    sizeOnlyOptions.compareModifiedTimes = false;
    const foldercompare::FolderCompareResult sizeOnly = foldercompare::compareFolders(
        left, right, sizeOnlyOptions);
    different = findEntry(sizeOnly.entries, QStringLiteral("different.bin"));
    failures += !require(sizeOnly.ok && different
                         && different->status == foldercompare::Equal,
                         "size-only mode should not scan same-size file contents");

    foldercompare::FolderCompareOptions timestampOptions;
    timestampOptions.compareContent = true;
    timestampOptions.compareModifiedTimes = true;
    timestampOptions.modifiedTimeToleranceSeconds = 0;
    const foldercompare::FolderCompareResult timestampDifferent =
        foldercompare::compareFolders(left, right, timestampOptions);
    same = findEntry(timestampDifferent.entries, QStringLiteral("same.bin"));
    failures += !require(timestampDifferent.ok && same
                         && same->status == foldercompare::RightNewer
                         && same->detail.contains(QString::fromUtf8("修改时间不同")),
                         "enabled timestamp comparison should detect a timestamp-only difference as RightNewer");

    // V5.8-1: Timestamp difference must NOT early-exit and skip content comparison
    failures += !require(setModifiedTime(left + QStringLiteral("/different.bin"), timestampBase + 10000)
                         && setModifiedTime(right + QStringLiteral("/different.bin"), timestampBase),
                         "different.bin timestamps should be configured");
    const foldercompare::FolderCompareResult bothTimeAndContent =
        foldercompare::compareFolders(left, right, timestampOptions);
    different = findEntry(bothTimeAndContent.entries, QStringLiteral("different.bin"));
    failures += !require(bothTimeAndContent.ok && different
                         && different->status == foldercompare::LeftNewer
                         && different->detail.contains(QString::fromUtf8("文件内容不同")),
                         "timestamp comparison must still compare contents and classify LeftNewer");

    // V5.8-1: DST 1-hour ignore
    failures += !require(setModifiedTime(left + QStringLiteral("/same.bin"), timestampBase)
                         && setModifiedTime(right + QStringLiteral("/same.bin"), timestampBase + 3600000),
                         "DST 1h fixtures should be configured");
    foldercompare::FolderCompareOptions dstOptions;
    dstOptions.compareModifiedTimes = true;
    dstOptions.ignoreDstHour = true;
    const foldercompare::FolderCompareResult dstRes =
        foldercompare::compareFolders(left, right, dstOptions);
    same = findEntry(dstRes.entries, QStringLiteral("same.bin"));
    failures += !require(dstRes.ok && same && same->status == foldercompare::Equal,
                         "ignoreDstHour should treat 1-hour timestamp difference as equal");
    // Restore 6s difference for tolerance test below
    failures += !require(setModifiedTime(right + QStringLiteral("/same.bin"), timestampBase + 6000),
                         "restore 6s diff for tolerance test");

    // V5.8-1: Rule-based text content comparison (different byte sizes due to CRLF vs LF)
    {
        const QString rLeft = directory.filePath(QStringLiteral("rleft"));
        const QString rRight = directory.filePath(QStringLiteral("rright"));
        failures += !require(writeFile(rLeft + QStringLiteral("/doc.txt"), "hello world\r\nline 2  \r\n")
                             && writeFile(rRight + QStringLiteral("/doc.txt"), "hello world\nline 2\n"),
                             "rule-based text fixtures should be written");
        foldercompare::FolderCompareOptions ruleOpts;
        ruleOpts.compareContent = true;
        ruleOpts.compareRules = true;
        const auto ruleRes = foldercompare::compareFolders(rLeft, rRight, ruleOpts);
        const auto* doc = findEntry(ruleRes.entries, QStringLiteral("doc.txt"));
        failures += !require(ruleRes.ok && doc && doc->status == foldercompare::Equal,
                             "rule-based content comparison should treat CRLF/trailing-ws differences as equal");
    }

    // V5.8-1: touchFile helper
    {
        const qint64 targetMs = timestampBase + 123000;
        QString touchErr;
        failures += !require(foldercompare::touchFile(left + QStringLiteral("/same.bin"), targetMs, &touchErr),
                             "touchFile should update modification time");
        const qint64 actualMs = QFileInfo(left + QStringLiteral("/same.bin")).lastModified().toMSecsSinceEpoch();
        failures += !require(qAbs(actualMs - targetMs) <= 2000,
                             "touchFile should persist target modification time");
        failures += !require(setModifiedTime(left + QStringLiteral("/same.bin"), timestampBase),
                             "restore same.bin timestamp");
    }

    timestampOptions.modifiedTimeToleranceSeconds = 10;
    const foldercompare::FolderCompareResult timestampWithinTolerance =
        foldercompare::compareFolders(left, right, timestampOptions);
    same = findEntry(timestampWithinTolerance.entries, QStringLiteral("same.bin"));
    failures += !require(timestampWithinTolerance.ok && same
                         && same->status == foldercompare::Equal,
                         "timestamp differences within tolerance should remain equal");

    timestampOptions.modifiedTimeToleranceSeconds = -1;
    const foldercompare::FolderCompareResult negativeTolerance =
        foldercompare::compareFolders(left, right, timestampOptions);
    timestampOptions.modifiedTimeToleranceSeconds = 315360001ll;
    const foldercompare::FolderCompareResult excessiveTolerance =
        foldercompare::compareFolders(left, right, timestampOptions);
    failures += !require(!negativeTolerance.ok && !negativeTolerance.error.isEmpty()
                         && !excessiveTolerance.ok && !excessiveTolerance.error.isEmpty(),
                         "invalid timestamp tolerances should be rejected");

    foldercompare::FolderCompareOptions filteredOptions;
    filteredOptions.includePatterns = QStringList() << QStringLiteral("*.bin");
    filteredOptions.excludePatterns = QStringList() << QStringLiteral("nested/*");
    const foldercompare::FolderCompareResult filtered = foldercompare::compareFolders(
        left, right, filteredOptions);
    failures += !require(filtered.ok && filtered.entries.size() == 5
                         && !findEntry(filtered.entries, QStringLiteral("nested/跨块.bin")),
                         "include and exclude patterns should filter during enumeration");

    const foldercompare::FolderCompareResult canceled = foldercompare::compareFolders(
        left,
        right,
        options,
        []() { return true; });
    failures += !require(canceled.canceled && !canceled.ok,
                         "cancellation should stop folder enumeration or comparison");

    const foldercompare::FolderCompareResult invalid = foldercompare::compareFolders(
        directory.filePath(QStringLiteral("missing")), right, options);
    failures += !require(!invalid.ok && !invalid.error.isEmpty(),
                         "missing folder should be rejected");

    // V5.4-3: Hidden files and empty directories
    {
        const QString hLeft = directory.filePath(QStringLiteral("hleft"));
        const QString hRight = directory.filePath(QStringLiteral("hright"));
        QDir().mkpath(hLeft + QStringLiteral("/empty_left_only"));
        QDir().mkpath(hLeft + QStringLiteral("/empty_both"));
        QDir().mkpath(hRight + QStringLiteral("/empty_both"));
        const QString hiddenLeft = hLeft + QStringLiteral("/.env");
        const QString hiddenRight = hRight + QStringLiteral("/.env");
        failures += !require(writeFile(hiddenLeft, "KEY=1\n")
                             && writeFile(hiddenRight, "KEY=2\n"),
                             "hidden fixtures should be written");
#ifdef Q_OS_WIN
        SetFileAttributesW(reinterpret_cast<LPCWSTR>(hiddenLeft.utf16()), FILE_ATTRIBUTE_HIDDEN);
        SetFileAttributesW(reinterpret_cast<LPCWSTR>(hiddenRight.utf16()), FILE_ATTRIBUTE_HIDDEN);
#endif
        foldercompare::FolderCompareOptions hiddenOn;
        hiddenOn.compareContent = true;
        hiddenOn.compareModifiedTimes = false;
        hiddenOn.includeHidden = true;
        hiddenOn.compareEmptyDirs = true;
        const auto resOn = foldercompare::compareFolders(hLeft, hRight, hiddenOn);
        const foldercompare::FolderEntry* envEntry = findEntry(resOn.entries, QStringLiteral(".env"));
        const foldercompare::FolderEntry* leftEmpty = findEntry(resOn.entries, QStringLiteral("empty_left_only/"));
        const foldercompare::FolderEntry* bothEmpty = findEntry(resOn.entries, QStringLiteral("empty_both/"));
        failures += !require(resOn.ok && envEntry && envEntry->status == foldercompare::Different
                                 && leftEmpty && leftEmpty->isDirectory && leftEmpty->status == foldercompare::LeftOnly
                                 && bothEmpty && bothEmpty->isDirectory && bothEmpty->status == foldercompare::Equal,
                             "includeHidden and compareEmptyDirs should detect hidden files and empty subdirectories");

        foldercompare::FolderCompareOptions emptyExcluded = hiddenOn;
        emptyExcluded.excludePatterns << QStringLiteral("empty_left_*");
        const auto resEx = foldercompare::compareFolders(hLeft, hRight, emptyExcluded);
        failures += !require(resEx.ok && !findEntry(resEx.entries, QStringLiteral("empty_left_only/"))
                                 && findEntry(resEx.entries, QStringLiteral("empty_both/")),
                             "exclude patterns should match empty directories without trailing slash interference");

        foldercompare::FolderCompareOptions hiddenOff;
        hiddenOff.includeHidden = false;
        hiddenOff.compareEmptyDirs = false;
        const auto resOff = foldercompare::compareFolders(hLeft, hRight, hiddenOff);
#ifdef Q_OS_WIN
        failures += !require(resOff.ok && !findEntry(resOff.entries, QStringLiteral(".env"))
                                 && !findEntry(resOff.entries, QStringLiteral("empty_left_only/")),
                             "disabling includeHidden and compareEmptyDirs should skip hidden files and empty dirs");
#else
        failures += !require(resOff.ok && !findEntry(resOff.entries, QStringLiteral("empty_left_only/")),
                             "disabling compareEmptyDirs should skip empty dirs");
#endif
    }

    // V5.9-1: In-place archive expansion (.zip), .bfcsnap snapshots with CRC32,
    // and versioned backup before overwrite
    {
        auto writeStoredZip = [](const QString& zipPath,
                                 const QVector<QPair<QByteArray, QByteArray>>& items) -> bool {
            QByteArray body;
            QByteArray central;
            auto append16 = [](QByteArray& out, quint16 v) {
                out.append(static_cast<char>(v & 0xff));
                out.append(static_cast<char>((v >> 8) & 0xff));
            };
            auto append32 = [](QByteArray& out, quint32 v) {
                out.append(static_cast<char>(v & 0xff));
                out.append(static_cast<char>((v >> 8) & 0xff));
                out.append(static_cast<char>((v >> 16) & 0xff));
                out.append(static_cast<char>((v >> 24) & 0xff));
            };
            auto crc32Simple = [](const QByteArray& d) -> quint32 {
                quint32 c = 0xffffffffu;
                for (unsigned char b : d) {
                    c ^= b;
                    for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
                }
                return ~c;
            };
            for (const auto& item : items) {
                const QByteArray& name = item.first;
                const QByteArray& data = item.second;
                const quint32 crc = crc32Simple(data);
                const quint32 localOff = static_cast<quint32>(body.size());
                append32(body, 0x04034b50u);
                append16(body, 20);
                append16(body, 0);
                append16(body, 0); // store
                append16(body, 0);
                append16(body, 0);
                append32(body, crc);
                append32(body, static_cast<quint32>(data.size()));
                append32(body, static_cast<quint32>(data.size()));
                append16(body, static_cast<quint16>(name.size()));
                append16(body, 0);
                body.append(name);
                body.append(data);

                append32(central, 0x02014b50u);
                append16(central, 20);
                append16(central, 20);
                append16(central, 0);
                append16(central, 0);
                append16(central, 0);
                append16(central, 0);
                append32(central, crc);
                append32(central, static_cast<quint32>(data.size()));
                append32(central, static_cast<quint32>(data.size()));
                append16(central, static_cast<quint16>(name.size()));
                append16(central, 0);
                append16(central, 0);
                append16(central, 0);
                append16(central, 0);
                append32(central, 0);
                append32(central, localOff);
                central.append(name);
            }
            const quint32 cdOffset = static_cast<quint32>(body.size());
            const quint32 cdSize = static_cast<quint32>(central.size());
            body.append(central);
            append32(body, 0x06054b50u);
            append16(body, 0);
            append16(body, 0);
            append16(body, static_cast<quint16>(items.size()));
            append16(body, static_cast<quint16>(items.size()));
            append32(body, cdSize);
            append32(body, cdOffset);
            append16(body, 0);
            return writeFile(zipPath, body);
        };

        const QString zLeft = directory.filePath(QStringLiteral("zleft"));
        const QString zRight = directory.filePath(QStringLiteral("zright"));
        failures += !require(
            writeStoredZip(zLeft + QStringLiteral("/pack.zip"),
                           {{"a.txt", "hello"}, {"b.txt", "1111"}})
                && writeStoredZip(zRight + QStringLiteral("/pack.zip"),
                                  {{"a.txt", "hello"}, {"b.txt", "2222"}, {"c.txt", "new"}}),
            "V5.9-1 zip fixtures should be written");
        foldercompare::FolderCompareOptions archOpts;
        archOpts.compareContent = true;
        archOpts.compareModifiedTimes = false;
        archOpts.expandArchives = true;
        const auto archRes = foldercompare::compareFolders(zLeft, zRight, archOpts);
        const auto* aEntry = findEntry(archRes.entries, QStringLiteral("pack.zip/a.txt"));
        const auto* bEntry = findEntry(archRes.entries, QStringLiteral("pack.zip/b.txt"));
        const auto* cEntry = findEntry(archRes.entries, QStringLiteral("pack.zip/c.txt"));
        failures += !require(
            archRes.ok && aEntry && aEntry->status == foldercompare::Equal
                && bEntry && foldercompare::isDifferentStatus(bEntry->status)
                && cEntry && cEntry->status == foldercompare::RightOnly,
            "expandArchives should expand .zip entries in-place and compare by CRC32");

        // .bfcsnap snapshot save/load/compare + malformed path traversal guard
        const QString snapDirA = directory.filePath(QStringLiteral("snapA"));
        const QString snapDirB = directory.filePath(QStringLiteral("snapB"));
        failures += !require(
            writeFile(snapDirA + QStringLiteral("/same.txt"), "abcdef")
                && writeFile(snapDirA + QStringLiteral("/diff.txt"), "123456")
                && writeFile(snapDirB + QStringLiteral("/same.txt"), "abcdef")
                && writeFile(snapDirB + QStringLiteral("/diff.txt"), "654321"),
            "V5.9-1 snapshot fixture files should be written");
        const QString snapFile = directory.filePath(QStringLiteral("snapA.bfcsnap"));
        QString snapErr;
        failures += !require(
            foldercompare::saveFolderSnapshot(snapDirA, snapFile, foldercompare::FolderCompareOptions(), &snapErr)
                && foldercompare::isSnapshotPath(snapFile),
            "saveFolderSnapshot should create a valid .bfcsnap file");
        foldercompare::FolderCompareOptions snapOpts;
        snapOpts.compareContent = true;
        snapOpts.compareModifiedTimes = false;
        const auto snapCmp = foldercompare::compareFolders(snapFile, snapDirB, snapOpts);
        const auto* snapSame = findEntry(snapCmp.entries, QStringLiteral("same.txt"));
        const auto* snapDiff = findEntry(snapCmp.entries, QStringLiteral("diff.txt"));
        failures += !require(
            snapCmp.ok && snapSame && snapSame->status == foldercompare::Equal
                && snapDiff && foldercompare::isDifferentStatus(snapDiff->status),
            "compareFolders should compare .bfcsnap snapshot against live folder using CRC32");

        const QString badSnap = directory.filePath(QStringLiteral("bad.bfcsnap"));
        writeFile(badSnap, "{\"format\":\"compare-folder-snapshot\",\"version\":1,\"entries\":[{\"relativePath\":\"../evil.txt\",\"size\":\"1\",\"modifiedMs\":\"0\",\"crc32\":\"0\",\"isDirectory\":false}]}");
        QVector<foldercompare::SnapshotEntry> badEntries;
        QString badErr;
        failures += !require(!foldercompare::loadFolderSnapshot(badSnap, &badEntries, &badErr),
                             "loadFolderSnapshot should reject path traversal entries");

        // Versioned backup before overwrite
        const QString bkLeft = directory.filePath(QStringLiteral("bkLeft"));
        const QString bkRight = directory.filePath(QStringLiteral("bkRight"));
        failures += !require(
            writeFile(bkLeft + QStringLiteral("/doc.txt"), "new-version")
                && writeFile(bkRight + QStringLiteral("/doc.txt"), "old-version"),
            "V5.9-1 backup fixture files should be written");
        folderoperation::Plan bkPlan;
        bkPlan.leftRoot = bkLeft;
        bkPlan.rightRoot = bkRight;
        bkPlan.backupBeforeOverwrite = true;
        bkPlan.backupStamp = QStringLiteral("20261207_test");
        folderoperation::Operation bkOp;
#ifdef CopyFile
#undef CopyFile
#endif
        bkOp.type = folderoperation::CopyFile;
        bkOp.sourcePath = bkLeft + QStringLiteral("/doc.txt");
        bkOp.destinationPath = bkRight + QStringLiteral("/doc.txt");
        bkOp.relativePath = QStringLiteral("doc.txt");
        bkPlan.operations.append(bkOp);
        QString prepErr;
        failures += !require(folderoperation::preparePlan(&bkPlan, &prepErr),
                             "preparePlan should succeed for versioned backup test");
        const auto execRes = folderoperation::executePlan(&bkPlan, QString(), 64 * 1024);
        QFile backedUp(bkRight + QStringLiteral("/.compare_backup/20261207_test/doc.txt"));
        QFile overwritten(bkRight + QStringLiteral("/doc.txt"));
        failures += !require(
            execRes.ok && backedUp.open(QIODevice::ReadOnly)
                && backedUp.readAll() == QByteArray("old-version")
                && overwritten.open(QIODevice::ReadOnly)
                && overwritten.readAll() == QByteArray("new-version"),
            "executePlan with backupBeforeOverwrite should archive old target before overwriting");
    }

    // v6.1.0-3: Directory-segment exclusion & enumeration pruning (node_modules, .git)
    {
        const QString pLeft = directory.filePath(QStringLiteral("pruneLeft"));
        const QString pRight = directory.filePath(QStringLiteral("pruneRight"));
        failures += !require(
            writeFile(pLeft + QStringLiteral("/src/app.cpp"), "int main(){return 0;}")
                && writeFile(pRight + QStringLiteral("/src/app.cpp"), "int main(){return 1;}")
                && writeFile(pLeft + QStringLiteral("/sub/node_modules/pkg/index.js"), "left")
                && writeFile(pRight + QStringLiteral("/sub/node_modules/pkg/index.js"), "right")
                && writeFile(pLeft + QStringLiteral("/.git/HEAD"), "ref: refs/heads/main"),
            "directory-pruning fixture files should be written");
        foldercompare::FolderCompareOptions pOpts;
        pOpts.excludePatterns = QStringList{QStringLiteral(".git"), QStringLiteral("node_modules")};
        const auto pRes = foldercompare::compareFolders(pLeft, pRight, pOpts);
        failures += !require(
            pRes.ok && pRes.entries.size() == 1
                && pRes.entries.first().relativePath == QStringLiteral("src/app.cpp"),
            "directory-segment excludePatterns should prune .git and node_modules subtrees cleanly");
    }

    // v6.5.0-4: Multi-threaded concurrent scan/compare + streaming batch callback + directory summary
    {
        const QString mtLeft = directory.filePath(QStringLiteral("mtLeft"));
        const QString mtRight = directory.filePath(QStringLiteral("mtRight"));
        for (int d = 0; d < 8; ++d) {
            for (int f = 0; f < 30; ++f) {
                const QString rel = QStringLiteral("/dir_%1/sub/file_%2.txt").arg(d).arg(f);
                const QByteArray payload = QByteArray("payload-") + QByteArray::number(d * 100 + f);
                if (d == 0) {
                    failures += !require(writeFile(mtLeft + rel, payload)
                                         && writeFile(mtRight + rel, payload),
                                         "mt equal fixture");
                } else if (d == 1) {
                    failures += !require(writeFile(mtLeft + rel, payload), "mt left-only fixture");
                } else if (d == 2) {
                    failures += !require(writeFile(mtRight + rel, payload), "mt right-only fixture");
                } else {
                    failures += !require(writeFile(mtLeft + rel, payload + "-L")
                                         && writeFile(mtRight + rel, payload + "-R"),
                                         "mt diff fixture");
                }
            }
        }
        foldercompare::FolderCompareOptions singleOpts;
        singleOpts.compareContent = true;
        singleOpts.compareModifiedTimes = false;
        singleOpts.maxThreads = 1;
        const auto singleRes = foldercompare::compareFolders(mtLeft, mtRight, singleOpts);

        foldercompare::FolderCompareOptions multiOpts;
        multiOpts.compareContent = true;
        multiOpts.compareModifiedTimes = false;
        multiOpts.maxThreads = 4;
        int batchCallbacks = 0;
        int streamedEntries = 0;
        const auto multiRes = foldercompare::compareFolders(
            mtLeft, mtRight, multiOpts,
            foldercompare::CancelCallback(),
            foldercompare::ProgressCallback(),
            [&](const QVector<foldercompare::FolderEntry>& batch) {
                ++batchCallbacks;
                streamedEntries += batch.size();
            });
        failures += !require(singleRes.ok && multiRes.ok
                             && singleRes.entries.size() == 240
                             && multiRes.entries.size() == 240
                             && batchCallbacks >= 2
                             && streamedEntries == 240,
                             "multi-threaded compare should stream batches and match total count");
        bool orderMatch = (singleRes.entries.size() == multiRes.entries.size());
        for (int i = 0; orderMatch && i < singleRes.entries.size(); ++i) {
            if (singleRes.entries.at(i).relativePath != multiRes.entries.at(i).relativePath
                || singleRes.entries.at(i).status != multiRes.entries.at(i).status) {
                orderMatch = false;
            }
        }
        failures += !require(orderMatch,
                             "multi-threaded compare must produce identical deterministic order and status");

        const auto summaries = foldercompare::summarizeDirectories(multiRes.entries);
        const auto eqDir = summaries.value(QStringLiteral("dir_0"));
        const auto leftOnlyDir = summaries.value(QStringLiteral("dir_1"));
        const auto rightOnlyDir = summaries.value(QStringLiteral("dir_2"));
        const auto diffDir = summaries.value(QStringLiteral("dir_3"));
        failures += !require(eqDir.status == foldercompare::Equal
                             && eqDir.leftFileCount == 30 && eqDir.rightFileCount == 30
                             && eqDir.leftTotalBytes > 0 && eqDir.leftTotalBytes == eqDir.rightTotalBytes
                             && leftOnlyDir.status == foldercompare::LeftOnly
                             && leftOnlyDir.leftFileCount == 30 && leftOnlyDir.rightFileCount == 0
                             && rightOnlyDir.status == foldercompare::RightOnly
                             && rightOnlyDir.rightFileCount == 30 && rightOnlyDir.leftFileCount == 0
                             && diffDir.status == foldercompare::Different
                             && diffDir.diffCount == 30,
                             "summarizeDirectories must aggregate child counts, byte totals, and statuses");

        // v6.5.0-5 audit regression: trailing-slash dir patterns must match nested dirs & globs
        // without falsely excluding a root-level file of the same name.
        const QStringList dirPatterns = {
            QStringLiteral("node_modules/"),
            QStringLiteral("*.cache/"),
            QStringLiteral("sub/[special]/")
        };
        failures += !require(
            foldercompare::matchesPatterns(dirPatterns, QStringLiteral("pkg/node_modules/a.js"))
                && foldercompare::matchesPatterns(dirPatterns, QStringLiteral("pkg/node_modules/"))
                && !foldercompare::matchesPatterns(dirPatterns, QStringLiteral("node_modules"))
                && foldercompare::matchesPatterns(dirPatterns, QStringLiteral("deep/tmp.cache/x.bin"))
                && foldercompare::matchesPatterns(dirPatterns, QStringLiteral("sub/[special]/f.txt"))
                && !foldercompare::matchesPatterns(dirPatterns, QStringLiteral("other/sub/[special]/f.txt")),
            "trailing-slash directory patterns should match nested dirs/globs and anchored subpaths without matching root files");

        // v6.6.0-2: .compare_backup auto-exclude with exact '/' segment boundary
        failures += !require(
            foldercompare::isInternalBackupPath(QStringLiteral(".compare_backup"))
                && foldercompare::isInternalBackupPath(QStringLiteral(".compare_backup/2026/a.txt"))
                && foldercompare::isInternalBackupPath(QStringLiteral("sub/.compare_backup/x.bin"))
                && !foldercompare::isInternalBackupPath(QStringLiteral(".compare_backup_foo"))
                && !foldercompare::isInternalBackupPath(QStringLiteral(".compare_backup_foo/a.txt"))
                && foldercompare::shouldExcludeDirectory(foldercompare::FolderCompareOptions(), QStringLiteral(".compare_backup"))
                && !foldercompare::shouldExcludeDirectory(foldercompare::FolderCompareOptions(), QStringLiteral(".compare_backup_foo")),
            ".compare_backup must be auto-excluded with exact path-segment boundary");

        // v6.6.0-2: single locked file must be localized ReadError without failing result.ok
#ifdef Q_OS_WIN
        const QString lockLeft = directory.filePath(QStringLiteral("lock_left"));
        const QString lockRight = directory.filePath(QStringLiteral("lock_right"));
        failures += !require(writeFile(lockLeft + QStringLiteral("/locked.bin"), "aaaa")
                             && writeFile(lockRight + QStringLiteral("/locked.bin"), "bbbb")
                             && writeFile(lockLeft + QStringLiteral("/ok.bin"), "1111")
                             && writeFile(lockRight + QStringLiteral("/ok.bin"), "1111"),
                             "locked-file regression fixtures");
        const HANDLE hLock = CreateFileW(
            QFileInfo(lockLeft + QStringLiteral("/locked.bin")).filesystemAbsoluteFilePath().c_str(),
            GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hLock != INVALID_HANDLE_VALUE) {
            foldercompare::FolderCompareOptions lockOpts;
            lockOpts.compareContent = true;
            const auto lockRes = foldercompare::compareFolders(lockLeft, lockRight, lockOpts);
            CloseHandle(hLock);
            const auto* lockedEntry = findEntry(lockRes.entries, QStringLiteral("locked.bin"));
            const auto* okEntry = findEntry(lockRes.entries, QStringLiteral("ok.bin"));
            failures += !require(lockRes.ok && lockRes.readErrorCount == 1
                                 && lockedEntry && lockedEntry->status == foldercompare::ReadError
                                 && okEntry && okEntry->status == foldercompare::Equal,
                                 "single locked file must produce localized ReadError while keeping result.ok true");
        }
#endif
        // v6.7.0-4: .gitignore-grade filtering (negation, ** recursive glob, / root anchor, # comments)
        {
            const QStringList giRules = {
                QStringLiteral("# ignore all logs except important.log"),
                QStringLiteral("*.log"),
                QStringLiteral("!important.log"),
                QStringLiteral("**/cache/**"),
                QStringLiteral("/dist/")
            };
            failures += !require(
                foldercompare::matchesPatterns(giRules, QStringLiteral("app/debug.log"))
                    && !foldercompare::matchesPatterns(giRules, QStringLiteral("app/important.log"))
                    && foldercompare::matchesPatterns(giRules, QStringLiteral("a/b/cache/x/y.bin"))
                    && foldercompare::matchesPatterns(giRules, QStringLiteral("dist/out.exe"))
                    && !foldercompare::matchesPatterns(giRules, QStringLiteral("pkg/dist/out.exe")),
                ".gitignore rules must support negation (!), recursive ** globs, root / anchoring, and # comments");
        }
        // v6.9.0-1: Alignment overrides (regex + wildcard, exact-match precedence, invalid regex rejection) & setFileReadOnly
        {
            const QString alLeft = directory.filePath(QStringLiteral("align_left"));
            const QString alRight = directory.filePath(QStringLiteral("align_right"));
            failures += !require(
                writeFile(alLeft + QStringLiteral("/sub/report_v1.json"), "{\"v\":1}")
                    && writeFile(alRight + QStringLiteral("/sub/report_v2.json"), "{\"v\":1}")
                    && writeFile(alLeft + QStringLiteral("/notes_old.txt"), "hello-a")
                    && writeFile(alRight + QStringLiteral("/notes_new.txt"), "hello-b")
                    && writeFile(alLeft + QStringLiteral("/exact_v1.txt"), "same")
                    && writeFile(alRight + QStringLiteral("/exact_v1.txt"), "same")
                    && writeFile(alRight + QStringLiteral("/exact_v2.txt"), "orphan"),
                "alignment override fixtures should be written");

            foldercompare::FolderCompareOptions alOpts;
            alOpts.compareContent = true;
            alOpts.compareModifiedTimes = false;
            alOpts.alignmentOverrides = {
                {QStringLiteral("^(.*)_v1(\\.[^.]+)$"), QStringLiteral("$1_v2$2"), true, true},
                {QStringLiteral("*_old.*"), QStringLiteral("*_new.*"), false, true}
            };
            const auto alRes = foldercompare::compareFolders(alLeft, alRight, alOpts);
            const auto* repEntry = findEntry(alRes.entries, QStringLiteral("sub/report_v1.json"));
            const auto* notesEntry = findEntry(alRes.entries, QStringLiteral("notes_old.txt"));
            const auto* exactEntry = findEntry(alRes.entries, QStringLiteral("exact_v1.txt"));
            const auto* rightOrphan = findEntry(alRes.entries, QStringLiteral("exact_v2.txt"));
            failures += !require(
                alRes.ok
                    && repEntry && repEntry->status == foldercompare::Equal
                    && repEntry->rightRelativePath == QStringLiteral("sub/report_v2.json")
                    && notesEntry && notesEntry->status == foldercompare::Different
                    && notesEntry->rightRelativePath == QStringLiteral("notes_new.txt")
                    && exactEntry && exactEntry->status == foldercompare::Equal
                    && exactEntry->rightRelativePath.isEmpty()
                    && rightOrphan && rightOrphan->status == foldercompare::RightOnly,
                "alignment overrides must pair regex/wildcard orphans while keeping exact matches intact");

            // Invalid regex must fail cleanly with Chinese error
            foldercompare::FolderCompareOptions badAlOpts;
            badAlOpts.alignmentOverrides = {{QStringLiteral("[invalid("), QStringLiteral("$1"), true, true}};
            const auto badAlRes = foldercompare::compareFolders(alLeft, alRight, badAlOpts);
            failures += !require(!badAlRes.ok && !badAlRes.error.isEmpty(),
                                 "invalid alignment override regex must return error");

            // JSON round-trip
            const auto roundTripped = foldercompare::alignmentRulesFromJson(
                foldercompare::alignmentRulesToJson(alOpts.alignmentOverrides));
            failures += !require(roundTripped.size() == 2
                                     && roundTripped.at(0).leftPattern == QStringLiteral("^(.*)_v1(\\.[^.]+)$")
                                     && !roundTripped.at(1).useRegex,
                                 "alignment override rules must round-trip through JSON");

            // setFileReadOnly toggle
            const QString roFile = directory.filePath(QStringLiteral("ro_probe.txt"));
            failures += !require(writeFile(roFile, "readonly-test"), "ro probe file should be created");
            QString roErr;
            failures += !require(foldercompare::setFileReadOnly(roFile, true, &roErr)
                                     && !QFileInfo(roFile).isWritable(),
                                 "setFileReadOnly(true) should mark file read-only");
            failures += !require(foldercompare::setFileReadOnly(roFile, false, &roErr)
                                     && QFileInfo(roFile).isWritable(),
                                 "setFileReadOnly(false) should restore writable permission");
        }
    }

    if (failures == 0) {
        std::cout << "All folder comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
