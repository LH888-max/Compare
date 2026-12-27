#include "foldercomparer.h"
#include "filecontentpipeline.h"
#include "folderoperation.h"
#include "folderscancache.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>

#include <atomic>
#include <iostream>
#include <memory>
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

        // v7.8.0: NTFS attributes comparison, PE version callback, symlinks/junctions/hardlinks,
        // advanced metadata filters (size/date/attributes), session scan cache, and MT cancellation.
        {
            const QString v78Left = directory.filePath(QStringLiteral("v78_left"));
            const QString v78Right = directory.filePath(QStringLiteral("v78_right"));
            QDir().mkpath(v78Left);
            QDir().mkpath(v78Right);

            // 1. PE file version callback comparison
            failures += !require(
                writeFile(v78Left + QStringLiteral("/mod_newer.dll"), "same-bytes")
                    && writeFile(v78Right + QStringLiteral("/mod_newer.dll"), "same-bytes")
                    && writeFile(v78Left + QStringLiteral("/mod_older.dll"), "same-bytes")
                    && writeFile(v78Right + QStringLiteral("/mod_older.dll"), "same-bytes")
                    && writeFile(v78Left + QStringLiteral("/mod_same.dll"), "same-bytes")
                    && writeFile(v78Right + QStringLiteral("/mod_same.dll"), "same-bytes"),
                "v7.8.0 PE version callback fixtures");
            const qint64 tsSame = timestampBase + 50000;
            for (const QString& n : {QStringLiteral("/mod_newer.dll"),
                                     QStringLiteral("/mod_older.dll"),
                                     QStringLiteral("/mod_same.dll")}) {
                failures += !require(setModifiedTime(v78Left + n, tsSame)
                                     && setModifiedTime(v78Right + n, tsSame),
                                     "v7.8.0 PE version equal timestamps");
            }
            foldercompare::FolderCompareOptions verOpts;
            verOpts.compareContent = false;
            verOpts.compareModifiedTimes = true;
            verOpts.compareFileVersions = true;
            verOpts.versionExtractor = [&](const QString& path, QString* out) -> bool {
                const bool isLeft = path.contains(QStringLiteral("v78_left"), Qt::CaseInsensitive);
                if (path.endsWith(QStringLiteral("mod_newer.dll"), Qt::CaseInsensitive)) {
                    *out = isLeft ? QStringLiteral("2.4.0.1") : QStringLiteral("2.3.9.9");
                    return true;
                }
                if (path.endsWith(QStringLiteral("mod_older.dll"), Qt::CaseInsensitive)) {
                    *out = isLeft ? QStringLiteral("1.0.0.1") : QStringLiteral("1.0.1.0");
                    return true;
                }
                if (path.endsWith(QStringLiteral("mod_same.dll"), Qt::CaseInsensitive)) {
                    *out = QStringLiteral("3.1.4.15");
                    return true;
                }
                return false;
            };
            const auto verRes = foldercompare::compareFolders(v78Left, v78Right, verOpts);
            const auto* vn = findEntry(verRes.entries, QStringLiteral("mod_newer.dll"));
            const auto* vo = findEntry(verRes.entries, QStringLiteral("mod_older.dll"));
            const auto* vs = findEntry(verRes.entries, QStringLiteral("mod_same.dll"));
            failures += !require(verRes.ok
                                 && vn && vn->status == foldercompare::LeftNewer
                                 && vn->leftVersion() == QStringLiteral("2.4.0.1")
                                 && vn->rightVersion() == QStringLiteral("2.3.9.9")
                                 && vn->detail.contains(QStringLiteral("文件版本不同"))
                                 && vo && vo->status == foldercompare::RightNewer
                                 && vs && vs->status == foldercompare::Equal
                                 && vs->leftVersion() == QStringLiteral("3.1.4.15"),
                                 "compareFileVersions callback must classify newer/older/equal PE versions");

            // 2. NTFS file attributes comparison & attribute filter (R/H/S/A)
#ifdef Q_OS_WIN
            const QString aLeft = directory.filePath(QStringLiteral("attr_left"));
            const QString aRight = directory.filePath(QStringLiteral("attr_right"));
            QDir().mkpath(aLeft);
            QDir().mkpath(aRight);
            const QString attrDiffL = aLeft + QStringLiteral("/attr_diff.txt");
            const QString attrDiffR = aRight + QStringLiteral("/attr_diff.txt");
            const QString attrRoOnlyL = aLeft + QStringLiteral("/ro_only.txt");
            const QString attrRoOnlyR = aRight + QStringLiteral("/ro_only.txt");
            const QString attrRoHiddenL = aLeft + QStringLiteral("/ro_hidden.txt");
            const QString attrRoHiddenR = aRight + QStringLiteral("/ro_hidden.txt");
            failures += !require(
                writeFile(attrDiffL, "attr-body") && writeFile(attrDiffR, "attr-body")
                    && writeFile(attrRoOnlyL, "ro-body") && writeFile(attrRoOnlyR, "ro-body")
                    && writeFile(attrRoHiddenL, "rh-body") && writeFile(attrRoHiddenR, "rh-body"),
                "v7.8.0 NTFS attribute fixtures");
            SetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(attrDiffL).utf16()),
                               FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN);
            SetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(attrDiffR).utf16()),
                               FILE_ATTRIBUTE_ARCHIVE);
            SetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(attrRoOnlyL).utf16()),
                               FILE_ATTRIBUTE_READONLY);
            SetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(attrRoOnlyR).utf16()),
                               FILE_ATTRIBUTE_READONLY);
            SetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(attrRoHiddenL).utf16()),
                               FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN);
            SetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(attrRoHiddenR).utf16()),
                               FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN);

            foldercompare::FolderCompareOptions attrOff;
            attrOff.compareModifiedTimes = false;
            attrOff.compareAttributes = false;
            const auto attrOffRes = foldercompare::compareFolders(aLeft, aRight, attrOff);
            const auto* adOff = findEntry(attrOffRes.entries, QStringLiteral("attr_diff.txt"));
            failures += !require(attrOffRes.ok && adOff && adOff->status == foldercompare::Equal,
                                 "compareAttributes=false should treat attribute-only diff as Equal");

            foldercompare::FolderCompareOptions attrOn = attrOff;
            attrOn.compareAttributes = true;
            const auto attrOnRes = foldercompare::compareFolders(aLeft, aRight, attrOn);
            const auto* adOn = findEntry(attrOnRes.entries, QStringLiteral("attr_diff.txt"));
            failures += !require(attrOnRes.ok && adOn && adOn->status == foldercompare::Different
                                 && (adOn->leftAttributes & foldercompare::AttrReadOnly) != 0
                                 && (adOn->leftAttributes & foldercompare::AttrHidden) != 0
                                 && adOn->detail.contains(QStringLiteral("属性不同"))
                                 && foldercompare::formatAttributes(adOn->leftAttributes) == QStringLiteral("RH"),
                                 "compareAttributes=true must detect NTFS R/H/S/A attribute difference");

            foldercompare::FolderCompareOptions attrFilt = attrOff;
            attrFilt.attributeFilter.includeMask = foldercompare::AttrReadOnly;
            attrFilt.attributeFilter.excludeMask = foldercompare::AttrHidden;
            const auto attrFiltRes = foldercompare::compareFolders(aLeft, aRight, attrFilt);
            failures += !require(attrFiltRes.ok
                                 && findEntry(attrFiltRes.entries, QStringLiteral("ro_only.txt")) != nullptr
                                 && findEntry(attrFiltRes.entries, QStringLiteral("ro_hidden.txt")) == nullptr
                                 && findEntry(attrFiltRes.entries, QStringLiteral("attr_diff.txt")) == nullptr,
                                 "attributeFilter includeMask=R excludeMask=H must keep R-only and exclude R+H/A");

            for (const QString& p : {attrDiffL, attrDiffR, attrRoOnlyL, attrRoOnlyR, attrRoHiddenL, attrRoHiddenR}) {
                SetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(p).utf16()),
                                   FILE_ATTRIBUTE_NORMAL);
            }

            // 3. Symlinks / Directory Junctions / Dangling Junctions / Hard Links / Cycle Prevention
            const QString symLeft = directory.filePath(QStringLiteral("sym_left"));
            const QString symRight = directory.filePath(QStringLiteral("sym_right"));
            const QString targetA = directory.filePath(QStringLiteral("sym_target_a"));
            const QString targetB = directory.filePath(QStringLiteral("sym_target_b"));
            const QString doomedDir = directory.filePath(QStringLiteral("sym_doomed"));
            QDir().mkpath(symLeft);
            QDir().mkpath(symRight);
            QDir().mkpath(targetA);
            QDir().mkpath(targetB);
            QDir().mkpath(doomedDir);
            failures += !require(writeFile(targetA + QStringLiteral("/secret_outside.txt"), "outside-a")
                                 && writeFile(targetB + QStringLiteral("/secret_outside.txt"), "outside-b")
                                 && writeFile(symLeft + QStringLiteral("/hardlink.dat"), "hardlink-shared-payload"),
                                 "v7.8.0 link target fixtures");

            const QString jSameL = QDir::toNativeSeparators(symLeft + QStringLiteral("/j_same"));
            const QString jSameR = QDir::toNativeSeparators(symRight + QStringLiteral("/j_same"));
            const QString jDiffL = QDir::toNativeSeparators(symLeft + QStringLiteral("/j_diff"));
            const QString jDiffR = QDir::toNativeSeparators(symRight + QStringLiteral("/j_diff"));
            const QString jBrokenL = QDir::toNativeSeparators(symLeft + QStringLiteral("/j_broken"));
            const QString jLoopL = QDir::toNativeSeparators(symLeft + QStringLiteral("/loop_to_root"));
            const QString tANat = QDir::toNativeSeparators(targetA);
            const QString tBNat = QDir::toNativeSeparators(targetB);
            const QString doomedNat = QDir::toNativeSeparators(doomedDir);
            const QString symLeftNat = QDir::toNativeSeparators(symLeft);
            QProcess::execute(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"), jSameL, tANat});
            QProcess::execute(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"), jSameR, tANat});
            QProcess::execute(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"), jDiffL, tANat});
            QProcess::execute(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"), jDiffR, tBNat});
            QProcess::execute(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"), jBrokenL, doomedNat});
            QProcess::execute(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"), jLoopL, symLeftNat});
            QDir().rmdir(doomedDir);

            const QString hlRightNat = QDir::toNativeSeparators(symRight + QStringLiteral("/hardlink.dat"));
            const QString hlLeftNat = QDir::toNativeSeparators(symLeft + QStringLiteral("/hardlink.dat"));
            const BOOL hlCreated = CreateHardLinkW(
                reinterpret_cast<LPCWSTR>(hlRightNat.utf16()),
                reinterpret_cast<LPCWSTR>(hlLeftNat.utf16()),
                nullptr);

            foldercompare::FolderCompareOptions symOn;
            symOn.compareContent = true;
            symOn.compareModifiedTimes = false;
            symOn.compareSymlinks = true;
            const auto symRes = foldercompare::compareFolders(symLeft, symRight, symOn);
            const auto* jSameEntry = findEntry(symRes.entries, QStringLiteral("j_same"));
            const auto* jDiffEntry = findEntry(symRes.entries, QStringLiteral("j_diff"));
            const auto* jBrokenEntry = findEntry(symRes.entries, QStringLiteral("j_broken"));
            const auto* hlEntry = findEntry(symRes.entries, QStringLiteral("hardlink.dat"));
            const auto* leaked = findEntry(symRes.entries, QStringLiteral("j_same/secret_outside.txt"));
            failures += !require(symRes.ok && leaked == nullptr
                                 && jSameEntry && jSameEntry->status == foldercompare::Equal
                                 && jSameEntry->leftLinkKind == foldercompare::LinkKind::DirectoryJunction
                                 && jSameEntry->leftLinkTarget().contains(QStringLiteral("sym_target_a"), Qt::CaseInsensitive)
                                 && jDiffEntry && jDiffEntry->status == foldercompare::Different
                                 && jDiffEntry->detail.contains(QStringLiteral("目标不同"))
                                 && jBrokenEntry && jBrokenEntry->status == foldercompare::LeftOnly
                                 && jBrokenEntry->leftLinkBroken(),
                                 "compareSymlinks=true must compare junction targets without recursing cycles or escaping root");
            if (hlCreated) {
                failures += !require(hlEntry && hlEntry->status == foldercompare::Equal
                                     && hlEntry->leftLinkKind == foldercompare::LinkKind::HardLink
                                     && hlEntry->leftHardLinkCount() >= 2
                                     && hlEntry->detail.contains(QStringLiteral("硬链接相同节点")),
                                     "compareSymlinks=true must detect shared-inode NTFS hard links");
            }

            foldercompare::FolderCompareOptions symOff;
            symOff.compareSymlinks = false;
            const auto symOffRes = foldercompare::compareFolders(symLeft, symRight, symOff);
            const auto* jBrokenOff = findEntry(symOffRes.entries, QStringLiteral("j_broken"));
            failures += !require(symOffRes.ok
                                 && jBrokenOff && jBrokenOff->status == foldercompare::ReadError
                                 && findEntry(symOffRes.entries, QStringLiteral("j_same/secret_outside.txt")) == nullptr,
                                 "compareSymlinks=false must flag dangling junction as ReadError and never follow junctions");

            for (const QString& jp : {jSameL, jSameR, jDiffL, jDiffR, jBrokenL, jLoopL}) {
                QProcess::execute(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), QStringLiteral("rmdir"), jp});
            }
#endif

            // 4. Advanced Size Range & Modified Date Range Filtering + Validation
            const QString fLeft = directory.filePath(QStringLiteral("flt_left"));
            const QString fRight = directory.filePath(QStringLiteral("flt_right"));
            QDir().mkpath(fLeft);
            QDir().mkpath(fRight);
            failures += !require(
                writeFile(fLeft + QStringLiteral("/tiny.bin"), QByteArray(4, 't'))
                    && writeFile(fRight + QStringLiteral("/tiny.bin"), QByteArray(4, 't'))
                    && writeFile(fLeft + QStringLiteral("/mid.bin"), QByteArray(25, 'm'))
                    && writeFile(fRight + QStringLiteral("/mid.bin"), QByteArray(25, 'm'))
                    && writeFile(fLeft + QStringLiteral("/big.bin"), QByteArray(200, 'b'))
                    && writeFile(fRight + QStringLiteral("/big.bin"), QByteArray(200, 'b'))
                    && writeFile(fLeft + QStringLiteral("/straddle.bin"), QByteArray(5, 's'))
                    && writeFile(fRight + QStringLiteral("/straddle.bin"), QByteArray(30, 'S')),
                "v7.8.0 metadata filter fixtures");
            const qint64 tOld = QDateTime(QDate(2020, 1, 1), QTime(0, 0), Qt::UTC).toMSecsSinceEpoch();
            const qint64 tMid = QDateTime(QDate(2023, 6, 15), QTime(12, 0), Qt::UTC).toMSecsSinceEpoch();
            const qint64 tNew = QDateTime(QDate(2026, 1, 1), QTime(0, 0), Qt::UTC).toMSecsSinceEpoch();
            failures += !require(
                setModifiedTime(fLeft + QStringLiteral("/tiny.bin"), tOld)
                    && setModifiedTime(fRight + QStringLiteral("/tiny.bin"), tOld)
                    && setModifiedTime(fLeft + QStringLiteral("/mid.bin"), tMid)
                    && setModifiedTime(fRight + QStringLiteral("/mid.bin"), tMid)
                    && setModifiedTime(fLeft + QStringLiteral("/big.bin"), tNew)
                    && setModifiedTime(fRight + QStringLiteral("/big.bin"), tNew)
                    && setModifiedTime(fLeft + QStringLiteral("/straddle.bin"), tMid)
                    && setModifiedTime(fRight + QStringLiteral("/straddle.bin"), tMid),
                "v7.8.0 date filter timestamps");

            foldercompare::FolderCompareOptions sizeRangeOpts;
            sizeRangeOpts.compareModifiedTimes = false;
            sizeRangeOpts.minFileSizeBytes = 10;
            sizeRangeOpts.maxFileSizeBytes = 50;
            const auto szRes = foldercompare::compareFolders(fLeft, fRight, sizeRangeOpts);
            const auto* straddle = findEntry(szRes.entries, QStringLiteral("straddle.bin"));
            failures += !require(szRes.ok && szRes.entries.size() == 2
                                 && findEntry(szRes.entries, QStringLiteral("mid.bin")) != nullptr
                                 && straddle && straddle->status == foldercompare::Different
                                 && straddle->leftSize == 5 && straddle->rightSize == 30,
                                 "size range filter must exclude out-of-range pairs and keep straddling pair intact");

            foldercompare::FolderCompareOptions dateRangeOpts;
            dateRangeOpts.compareModifiedTimes = false;
            dateRangeOpts.minModifiedMs = tMid - 60000;
            dateRangeOpts.maxModifiedMs = tMid + 60000;
            const auto dtRes = foldercompare::compareFolders(fLeft, fRight, dateRangeOpts);
            failures += !require(dtRes.ok && dtRes.entries.size() == 2
                                 && findEntry(dtRes.entries, QStringLiteral("tiny.bin")) == nullptr
                                 && findEntry(dtRes.entries, QStringLiteral("big.bin")) == nullptr,
                                 "modified date range filter must keep only entries within [minModifiedMs, maxModifiedMs]");

            foldercompare::FolderCompareOptions badSizeRange;
            badSizeRange.minFileSizeBytes = 100;
            badSizeRange.maxFileSizeBytes = 50;
            const auto badSzRes = foldercompare::compareFolders(fLeft, fRight, badSizeRange);
            foldercompare::FolderCompareOptions badDateRange;
            badDateRange.minModifiedMs = tNew;
            badDateRange.maxModifiedMs = tOld;
            const auto badDtRes = foldercompare::compareFolders(fLeft, fRight, badDateRange);
            failures += !require(!badSzRes.ok && !badSzRes.error.isEmpty()
                                 && !badDtRes.ok && !badDtRes.error.isEmpty(),
                                 "invalid min > max size/date ranges must return clean Chinese error");

            // 5. Session-level Memory Scan Cache (hit on filter switch, bypass on F5 manual refresh)
            auto cache = std::make_shared<foldercompare::FolderScanCache>();
            foldercompare::FolderCompareOptions cacheOpts;
            cacheOpts.compareModifiedTimes = false;
            cacheOpts.scanCache = cache;
            cacheOpts.bypassScanCache = false;
            const auto c1 = foldercompare::compareFolders(fLeft, fRight, cacheOpts);
            const auto s1 = cache->stats();
            failures += !require(c1.ok && c1.entries.size() == 4
                                 && s1.misses == 2 && s1.hits == 0 && s1.cachedSides == 2,
                                 "first cached compare should populate both sides with 2 misses and 0 hits");

            // Write a probe file on disk AND switch size filter -> must hit cache without disk rescan
            failures += !require(writeFile(fLeft + QStringLiteral("/after_cache_probe.bin"), QByteArray(25, 'p')),
                                 "write post-cache disk probe");
            cacheOpts.minFileSizeBytes = 10;
            cacheOpts.maxFileSizeBytes = 50;
            const auto c2 = foldercompare::compareFolders(fLeft, fRight, cacheOpts);
            const auto s2 = cache->stats();
            failures += !require(c2.ok && c2.entries.size() == 2
                                 && s2.hits == 2 && s2.misses == 2
                                 && findEntry(c2.entries, QStringLiteral("after_cache_probe.bin")) == nullptr,
                                 "filter switch must reuse memory scan cache without re-walking disk");

            // Manual F5 refresh (bypassScanCache = true) must bypass cache and discover new disk file
            cacheOpts.bypassScanCache = true;
            const auto c3 = foldercompare::compareFolders(fLeft, fRight, cacheOpts);
            failures += !require(c3.ok && c3.entries.size() == 3
                                 && findEntry(c3.entries, QStringLiteral("after_cache_probe.bin")) != nullptr,
                                 "bypassScanCache=true (F5) must re-walk disk and refresh memory scan cache");

            // 6. Multi-threaded mid-run cancellation stress
            const QString cnLeft = directory.filePath(QStringLiteral("cn_left"));
            const QString cnRight = directory.filePath(QStringLiteral("cn_right"));
            for (int d = 0; d < 10; ++d) {
                for (int f = 0; f < 40; ++f) {
                    const QString rel = QStringLiteral("/b%1/item_%2.dat").arg(d).arg(f);
                    failures += !require(writeFile(cnLeft + rel, QByteArray(128, 'X'))
                                         && writeFile(cnRight + rel, QByteArray(128, 'X')),
                                         "mt cancel fixture");
                }
            }
            std::atomic<int> cancelChecks{0};
            std::atomic<bool> triggerCancel{false};
            foldercompare::FolderCompareOptions cancelOpts;
            cancelOpts.compareContent = true;
            cancelOpts.compareModifiedTimes = false;
            cancelOpts.maxThreads = 4;
            const auto cancelRes = foldercompare::compareFolders(
                cnLeft, cnRight, cancelOpts,
                [&cancelChecks, &triggerCancel]() {
                    return triggerCancel.load(std::memory_order_acquire)
                        || cancelChecks.fetch_add(1, std::memory_order_acq_rel) >= 2;
                },
                [&triggerCancel](const foldercompare::FolderProgress& p) {
                    if (p.filesProcessed >= 1) {
                        triggerCancel.store(true, std::memory_order_release);
                    }
                });
            failures += !require(cancelRes.canceled && !cancelRes.ok,
                                 "multi-threaded folder compare must stop promptly on mid-run cancellation");

            // 7. Empty directory NTFS attributes must be preserved across PendingDir queue
#ifdef Q_OS_WIN
            {
                const QString edLeft = directory.filePath(QStringLiteral("empty_attr_left"));
                const QString edRight = directory.filePath(QStringLiteral("empty_attr_right"));
                const QString subL = edLeft + QStringLiteral("/empty_ro");
                const QString subR = edRight + QStringLiteral("/empty_ro");
                QDir().mkpath(subL);
                QDir().mkpath(subR);
                failures += !require(foldercompare::setFileReadOnly(subL, true),
                                     "set ReadOnly attribute on empty directory fixture");
                foldercompare::FolderCompareOptions edOpts;
                edOpts.compareEmptyDirs = true;
                edOpts.compareAttributes = true;
                edOpts.compareModifiedTimes = false;
                const auto edRes = foldercompare::compareFolders(edLeft, edRight, edOpts);
                const auto* emptyEnt = findEntry(edRes.entries, QStringLiteral("empty_ro/"));
                failures += !require(edRes.ok && emptyEnt != nullptr
                                         && emptyEnt->status == foldercompare::Different
                                         && (emptyEnt->leftAttributes & foldercompare::AttrReadOnly) != 0u
                                         && (emptyEnt->rightAttributes & foldercompare::AttrReadOnly) == 0u,
                                     "empty directory ReadOnly attribute diff must be preserved and detected");
                foldercompare::setFileReadOnly(subL, false);
            }
#endif

            // 8. v7.9.0 Batch 2B: Ignore Folder Structure (Flatten cross-directory pairing by filename)
            {
                const QString flLeft = directory.filePath(QStringLiteral("flat_left"));
                const QString flRight = directory.filePath(QStringLiteral("flat_right"));
                QDir().mkpath(flLeft + QStringLiteral("/alpha/nested"));
                QDir().mkpath(flLeft + QStringLiteral("/dup1"));
                QDir().mkpath(flLeft + QStringLiteral("/dup2"));
                QDir().mkpath(flRight + QStringLiteral("/beta/deep"));
                QDir().mkpath(flRight + QStringLiteral("/other"));
                failures += !require(
                    writeFile(flLeft + QStringLiteral("/alpha/nested/shared.txt"), "same-content")
                        && writeFile(flRight + QStringLiteral("/beta/deep/shared.txt"), "same-content")
                        && writeFile(flLeft + QStringLiteral("/alpha/changed.txt"), "left-v1")
                        && writeFile(flRight + QStringLiteral("/other/changed.txt"), "right-v2")
                        && writeFile(flLeft + QStringLiteral("/dup1/item.dat"), "d1")
                        && writeFile(flLeft + QStringLiteral("/dup2/item.dat"), "d2")
                        && writeFile(flRight + QStringLiteral("/other/item.dat"), "d1"),
                    "flatten pairing fixtures");

                foldercompare::FolderCompareOptions flatOpts;
                flatOpts.compareContent = true;
                flatOpts.compareModifiedTimes = false;
                flatOpts.ignoreFolderStructure = true;
                const auto flatRes = foldercompare::compareFolders(flLeft, flRight, flatOpts);
                int equalShared = 0;
                int diffChanged = 0;
                int itemEntries = 0;
                int pairedItems = 0;
                for (const auto& e : flatRes.entries) {
                    if (e.relativePath.endsWith(QStringLiteral("shared.txt"))
                        && !e.leftPath.isEmpty() && !e.rightPath.isEmpty()
                        && e.status == foldercompare::Equal) {
                        ++equalShared;
                    }
                    if (e.relativePath.endsWith(QStringLiteral("changed.txt"))
                        && !e.leftPath.isEmpty() && !e.rightPath.isEmpty()
                        && e.status == foldercompare::Different) {
                        ++diffChanged;
                    }
                    if (e.relativePath.endsWith(QStringLiteral("item.dat"))) {
                        ++itemEntries;
                        if (!e.leftPath.isEmpty() && !e.rightPath.isEmpty()) ++pairedItems;
                    }
                }
                failures += !require(flatRes.ok && equalShared == 1 && diffChanged == 1
                                         && itemEntries == 2 && pairedItems == 1,
                                     "ignoreFolderStructure must pair same-named files across directories without dropping duplicates");

                // Deterministic exact-relativePath-first pairing for duplicate filenames
                const QString detLeft = directory.filePath(QStringLiteral("det_left"));
                const QString detRight = directory.filePath(QStringLiteral("det_right"));
                QDir().mkpath(detLeft + QStringLiteral("/a"));
                QDir().mkpath(detLeft + QStringLiteral("/b"));
                QDir().mkpath(detRight + QStringLiteral("/a"));
                QDir().mkpath(detRight + QStringLiteral("/b"));
                failures += !require(
                    writeFile(detLeft + QStringLiteral("/a/cfg.ini"), "alpha-content")
                        && writeFile(detLeft + QStringLiteral("/b/cfg.ini"), "beta-content")
                        && writeFile(detRight + QStringLiteral("/a/cfg.ini"), "alpha-content")
                        && writeFile(detRight + QStringLiteral("/b/cfg.ini"), "beta-content"),
                    "deterministic flatten fixtures");
                const auto detRes = foldercompare::compareFolders(detLeft, detRight, flatOpts);
                int detEqual = 0;
                for (const auto& e : detRes.entries) {
                    if (e.status == foldercompare::Equal && e.rightRelativePath.isEmpty()) ++detEqual;
                }
                failures += !require(detRes.ok && detRes.entries.size() == 2 && detEqual == 2,
                                     "ignoreFolderStructure must deterministically pair identical relativePaths first");
            }

            // 9. v7.11.0 Batch 1: BC5 defaults, FileContentPipeline rules dispatch, and progressive onBatch streaming
            {
                const foldercompare::FolderCompareOptions defaults;
                failures += !require(defaults.ignoreDstHour && defaults.rulesStructuredNormalize,
                                     "BC5 defaults must enable ignoreDstHour and rulesStructuredNormalize");

                const QString pipeLeft = directory.filePath(QStringLiteral("pipe_left"));
                const QString pipeRight = directory.filePath(QStringLiteral("pipe_right"));
                QDir().mkpath(pipeLeft);
                QDir().mkpath(pipeRight);
                failures += !require(
                    writeFile(pipeLeft + QStringLiteral("/cfg.json"), "{\"b\":2,\"a\":1}\n")
                        && writeFile(pipeRight + QStringLiteral("/cfg.json"), "{\n  \"a\": 1,\n  \"b\": 2\n}\n")
                        && writeFile(pipeLeft + QStringLiteral("/note.rtf"), "{\\rtf1\\ansi Hello World\\par}")
                        && writeFile(pipeRight + QStringLiteral("/note.rtf"), "{\\rtf1\\ansi\\b0 Hello   World\\par}")
                        && writeFile(pipeLeft + QStringLiteral("/code.cpp"), "int x = 1; // left comment\n")
                        && writeFile(pipeRight + QStringLiteral("/code.cpp"), "int x = 1; // right comment\n")
                        && writeFile(pipeLeft + QStringLiteral("/raw.bin"), QByteArray("\x00\x01\x02\x03", 4))
                        && writeFile(pipeRight + QStringLiteral("/raw.bin"), QByteArray("\x00\x01\x02\x04", 4))
                        && writeFile(pipeLeft + QStringLiteral("/scan_same.pdf"),
                                     QByteArray("%PDF-1.4\n1 0 obj << /Type /Catalog >> endobj\n%%EOF\n"))
                        && writeFile(pipeRight + QStringLiteral("/scan_same.pdf"),
                                     QByteArray("%PDF-1.4\n1 0 obj << /Type /Catalog >> endobj\n%%EOF\n"))
                        && writeFile(pipeLeft + QStringLiteral("/scan_diff.pdf"),
                                     QByteArray("%PDF-1.4\n1 0 obj << /Type /Catalog >> endobj\n%%EOF\n"))
                        && writeFile(pipeRight + QStringLiteral("/scan_diff.pdf"),
                                     QByteArray("%PDF-1.4\n1 0 obj << /Type /Catalog /Extra 1 >> endobj\n%%EOF\n")),
                    "FileContentPipeline folder rules fixtures should be written");

                failures += !require(
                    contentpipeline::classifyPath(pipeLeft + QStringLiteral("/note.rtf"), true)
                        == contentpipeline::ContentKind::DocumentExtract
                    && contentpipeline::classifyPath(pipeLeft + QStringLiteral("/cfg.json"), true)
                        == contentpipeline::ContentKind::StructuredData
                    && contentpipeline::classifyPath(pipeLeft + QStringLiteral("/code.cpp"), true)
                        == contentpipeline::ContentKind::SourceCode
                    && contentpipeline::classifyPath(pipeLeft + QStringLiteral("/raw.bin"), true)
                        == contentpipeline::ContentKind::Binary,
                    "FileContentPipeline::classifyPath must dispatch document/structured/source/binary accurately");

                foldercompare::FolderCompareOptions pipeOpts;
                pipeOpts.compareContent = true;
                pipeOpts.compareRules = true;
                pipeOpts.compareModifiedTimes = false;
                pipeOpts.rulesIgnoreWhitespace = true;
                pipeOpts.rulesIgnoreComments = true;
                pipeOpts.rulesStructuredNormalize = true;

                int batchCalls = 0;
                int streamedCount = 0;
                const auto pipeRes = foldercompare::compareFolders(
                    pipeLeft, pipeRight, pipeOpts, {}, {},
                    [&](const QVector<foldercompare::FolderEntry>& batch) {
                        ++batchCalls;
                        streamedCount += batch.size();
                    });
                const auto* cfg = findEntry(pipeRes.entries, QStringLiteral("cfg.json"));
                const auto* rtf = findEntry(pipeRes.entries, QStringLiteral("note.rtf"));
                const auto* cpp = findEntry(pipeRes.entries, QStringLiteral("code.cpp"));
                const auto* raw = findEntry(pipeRes.entries, QStringLiteral("raw.bin"));
                const auto* pdfSame = findEntry(pipeRes.entries, QStringLiteral("scan_same.pdf"));
                const auto* pdfDiff = findEntry(pipeRes.entries, QStringLiteral("scan_diff.pdf"));
                failures += !require(
                    pipeRes.ok && batchCalls >= 1 && streamedCount == pipeRes.entries.size()
                    && cfg && cfg->status == foldercompare::Equal
                    && rtf && rtf->status == foldercompare::Equal
                    && cpp && cpp->status == foldercompare::Equal
                    && raw && raw->status == foldercompare::Different
                    && pdfSame && pdfSame->status == foldercompare::Equal
                    && pdfDiff && pdfDiff->status == foldercompare::Different,
                    "FileContentPipeline rules compare must normalize JSON, extract RTF, strip C++ comments, fallback unextractable PDFs to byte compare, and stream via onBatch");
            }
        }
    }

    if (failures == 0) {
        std::cout << "All folder comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
