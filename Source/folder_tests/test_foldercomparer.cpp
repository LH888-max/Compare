#include "foldercomparer.h"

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

    foldercompare::FolderCompareOptions options;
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
                         "default options should ignore timestamp-only differences");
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
    const foldercompare::FolderCompareResult sizeOnly = foldercompare::compareFolders(
        left, right, sizeOnlyOptions);
    different = findEntry(sizeOnly.entries, QStringLiteral("different.bin"));
    failures += !require(sizeOnly.ok && different
                         && different->status == foldercompare::Equal,
                         "size-only mode should not scan same-size file contents");

    foldercompare::FolderCompareOptions timestampOptions;
    timestampOptions.compareModifiedTimes = true;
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

    if (failures == 0) {
        std::cout << "All folder comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
