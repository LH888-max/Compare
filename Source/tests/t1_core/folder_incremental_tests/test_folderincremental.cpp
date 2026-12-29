#include "executablecomparer.h"
#include "foldercomparer.h"
#include "folderincremental.h"
#include "folderpatch.h"
#include "textpatch.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

bool writeFile(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size();
}

QByteArray readFile(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

const foldercompare::FolderEntry* findEntry(const QVector<foldercompare::FolderEntry>& entries,
                                            const QString& relPath)
{
    for (const auto& e : entries) {
        if (e.relativePath.compare(relPath, Qt::CaseInsensitive) == 0) {
            return &e;
        }
    }
    return nullptr;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    if (!require(dir.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    int failures = 0;

    const QString leftRoot = dir.filePath(QStringLiteral("left"));
    const QString rightRoot = dir.filePath(QStringLiteral("right"));

    // 1. Rules compare: structured JSON normalization + unimportant regex pattern
    failures += !require(writeFile(leftRoot + QStringLiteral("/cfg/app.json"),
                                   QByteArray("{\"b\":2,\"a\":1}\n"))
                         && writeFile(rightRoot + QStringLiteral("/cfg/app.json"),
                                      QByteArray("{\n  \"a\": 1,\n  \"b\": 2\n}\n"))
                         && writeFile(leftRoot + QStringLiteral("/logs/run.log"),
                                      QByteArray("[2026-12-13 10:00:00] ok\n"))
                         && writeFile(rightRoot + QStringLiteral("/logs/run.log"),
                                      QByteArray("[2026-12-13 15:45:12] ok\n"))
                         && writeFile(leftRoot + QStringLiteral("/src/main.txt"),
                                      QByteArray("line1\noldValue\nline3\n"))
                         && writeFile(rightRoot + QStringLiteral("/src/main.txt"),
                                      QByteArray("line1\nnewValue\nline3\n"))
                         && writeFile(leftRoot + QStringLiteral("/bin/data.bin"),
                                      QByteArray("\x89PNG\0\0\x01\x02", 8))
                         && writeFile(rightRoot + QStringLiteral("/bin/data.bin"),
                                      QByteArray("\x89PNG\0\0\x03\x04", 8))
                         && writeFile(leftRoot + QStringLiteral("/extra/only_left.txt"),
                                      QByteArray("orphan\n")),
                         "fixtures should be written");

    foldercompare::FolderCompareOptions ruleOpts;
    ruleOpts.compareContent = true;
    ruleOpts.compareRules = true;
    ruleOpts.rulesStructuredNormalize = true;
    ruleOpts.rulesIgnorePatterns = {QStringLiteral("\\b\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}:\\d{2}\\b")};

    const foldercompare::FolderCompareResult ruleRes = foldercompare::compareFolders(
        leftRoot, rightRoot, ruleOpts);
    const auto* jsonEntry = findEntry(ruleRes.entries, QStringLiteral("cfg/app.json"));
    const auto* logEntry = findEntry(ruleRes.entries, QStringLiteral("logs/run.log"));
    const auto* srcEntry = findEntry(ruleRes.entries, QStringLiteral("src/main.txt"));
    const auto* binEntry = findEntry(ruleRes.entries, QStringLiteral("bin/data.bin"));
    failures += !require(ruleRes.ok
                         && jsonEntry && jsonEntry->status == foldercompare::Equal
                         && logEntry && logEntry->status == foldercompare::Equal
                         && srcEntry && srcEntry->status == foldercompare::Different
                         && binEntry && binEntry->status == foldercompare::Different,
                         "rules compare with structured JSON & ignore regex should classify json/log Equal and src/bin Different");

    // 2. Folder multi-file Unified Patch & Cascade HTML Report (skip binary cleanly)
    const QString patchOut = dir.filePath(QStringLiteral("folder.patch"));
    foldercompare::FolderPatchSummary patchSummary;
    QString err;
    failures += !require(foldercompare::saveFolderUnifiedPatch(
                             patchOut, ruleRes.entries, foldercompare::FolderPatchOptions(),
                             &patchSummary, &err)
                         && patchSummary.patchedFiles == 2
                         && patchSummary.skippedBinaryFiles == 1,
                         "saveFolderUnifiedPatch should export 2 text diffs (src/main.txt + only_left.txt) and skip 1 binary");
    const textpatch::ParsedPatch parsedFolderPatch = textpatch::parseUnifiedPatch(
        QString::fromUtf8(readFile(patchOut)));
    failures += !require(parsedFolderPatch.ok && parsedFolderPatch.files.size() == 2,
                         "exported multi-file folder patch should parse cleanly into 2 file entries");

    const QString htmlOut = dir.filePath(QStringLiteral("cascade.html"));
    foldercompare::CascadeHtmlSummary htmlSummary;
    failures += !require(foldercompare::saveFolderCascadeReportHtml(
                             htmlOut, leftRoot, rightRoot, ruleRes.entries,
                             foldercompare::CascadeHtmlOptions(), &htmlSummary, &err)
                         && htmlSummary.embeddedFileDiffs == 1
                         && htmlSummary.skippedBinaryFiles == 1,
                         "saveFolderCascadeReportHtml should embed 1 text file diff and skip 1 binary");
    const QString htmlContent = QString::fromUtf8(readFile(htmlOut));
    failures += !require(htmlContent.contains(QStringLiteral("<details class=\"filediff\""))
                         && htmlContent.contains(QStringLiteral("src/main.txt"))
                         && htmlContent.contains(QStringLiteral("+newValue"))
                         && htmlContent.contains(QStringLiteral("#diff-1")),
                         "cascade HTML report should include clickable anchor and collapsible file diff block");

    // 3. Incremental subset refresh: single file becomes Equal, subdir adds a new file, untouched entry preserved
    failures += !require(writeFile(leftRoot + QStringLiteral("/src/main.txt"),
                                   QByteArray("line1\nnewValue\nline3\n"))
                         && writeFile(rightRoot + QStringLiteral("/extra/added_right.txt"),
                                      QByteArray("fresh\n")),
                         "disk mutations for incremental refresh should succeed");

    foldercompare::IncrementalRefreshRequest req;
    req.relativeFilePaths = {QStringLiteral("src/main.txt")};
    req.relativeDirPrefixes = {QStringLiteral("extra")};
    const foldercompare::IncrementalRefreshResult incRes = foldercompare::refreshFolderSubset(
        leftRoot, rightRoot, ruleRes.entries, req, ruleOpts);
    const auto* refreshedSrc = findEntry(incRes.mergedEntries, QStringLiteral("src/main.txt"));
    const auto* addedRight = findEntry(incRes.mergedEntries, QStringLiteral("extra/added_right.txt"));
    const auto* keptJson = findEntry(incRes.mergedEntries, QStringLiteral("cfg/app.json"));
    failures += !require(incRes.ok
                         && incRes.refreshedItems == 2
                         && incRes.addedItems == 1
                         && incRes.removedItems == 0
                         && refreshedSrc && refreshedSrc->status == foldercompare::Equal
                         && addedRight && addedRight->status == foldercompare::RightOnly
                         && keptJson && keptJson->status == foldercompare::Equal,
                         "refreshFolderSubset should update targeted file & subdir in-place while preserving untouched entries");

    // 4. Deleting a file on both sides removes it on incremental refresh
    failures += !require(QFile::remove(leftRoot + QStringLiteral("/extra/only_left.txt")),
                         "remove left orphan should succeed");
    foldercompare::IncrementalRefreshRequest rmReq;
    rmReq.relativeFilePaths = {QStringLiteral("extra/only_left.txt")};
    const foldercompare::IncrementalRefreshResult rmRes = foldercompare::refreshFolderSubset(
        leftRoot, rightRoot, incRes.mergedEntries, rmReq, ruleOpts);
    failures += !require(rmRes.ok
                         && rmRes.removedItems == 1
                         && findEntry(rmRes.mergedEntries, QStringLiteral("extra/only_left.txt")) == nullptr,
                         "incremental refresh should remove entries deleted from both sides");

    // 5. Snapshot mode rejects incremental refresh cleanly
    const foldercompare::IncrementalRefreshResult snapReject = foldercompare::refreshFolderSubset(
        dir.filePath(QStringLiteral("a.bfcsnap")), rightRoot, rmRes.mergedEntries, rmReq, ruleOpts);
    failures += !require(!snapReject.ok && !snapReject.error.isEmpty(),
                         "incremental refresh should reject .bfcsnap snapshot paths with Chinese error");

    // 6. v7.8.0: Real PE version comparison wired via decoupled executablecompare::readPeFileVersionFast
#ifdef Q_OS_WIN
    {
        const QDir sys32(QDir(qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows")))
                             .filePath(QStringLiteral("System32")));
        const QString kernel32 = sys32.filePath(QStringLiteral("kernel32.dll"));
        const QString selfExe = QCoreApplication::applicationFilePath();
        if (QFileInfo::exists(kernel32) && QFileInfo::exists(selfExe)) {
            const QString peLeft = dir.filePath(QStringLiteral("pe_left"));
            const QString peRight = dir.filePath(QStringLiteral("pe_right"));
            QDir().mkpath(peLeft);
            QDir().mkpath(peRight);
            failures += !require(QFile::copy(kernel32, peLeft + QStringLiteral("/sys.dll"))
                                 && QFile::copy(kernel32, peRight + QStringLiteral("/sys.dll"))
                                 && QFile::copy(kernel32, peLeft + QStringLiteral("/mixed.bin"))
                                 && QFile::copy(selfExe, peRight + QStringLiteral("/mixed.bin")),
                                 "real PE fixtures should be copied");
            foldercompare::FolderCompareOptions peOpts;
            peOpts.compareContent = false;
            peOpts.compareModifiedTimes = false;
            peOpts.compareFileVersions = true;
            peOpts.versionExtractor = executablecompare::readPeFileVersionFast;
            const auto peRes = foldercompare::compareFolders(peLeft, peRight, peOpts);
            const auto* sameDll = findEntry(peRes.entries, QStringLiteral("sys.dll"));
            const auto* mixedPe = findEntry(peRes.entries, QStringLiteral("mixed.bin"));
            failures += !require(peRes.ok
                                 && sameDll && sameDll->status == foldercompare::Equal
                                 && !sameDll->leftVersion().isEmpty()
                                 && sameDll->leftVersion() == sameDll->rightVersion()
                                 && mixedPe && mixedPe->status != foldercompare::Equal
                                 && !mixedPe->leftVersion().isEmpty(),
                                 "real PE readPeFileVersionFast callback should extract matching/differing versions in folder compare");

            // 6b. Incremental refresh preserves PE versions, metadata filters, and special '#' names
            failures += !require(QFile::copy(kernel32, peLeft + QStringLiteral("/left_only.dll"))
                                 && writeFile(peLeft + QStringLiteral("/#sharp.txt"), "left-v1")
                                 && writeFile(peRight + QStringLiteral("/#sharp.txt"), "right-v2"),
                                 "incremental audit fixtures should be created");
            foldercompare::IncrementalRefreshRequest auditReq;
            auditReq.relativeFilePaths = {QStringLiteral("left_only.dll"), QStringLiteral("#sharp.txt")};
            const auto auditInc = foldercompare::refreshFolderSubset(
                peLeft, peRight, peRes.entries, auditReq, peOpts);
            const auto* loDll = findEntry(auditInc.mergedEntries, QStringLiteral("left_only.dll"));
            const auto* sharpTxt = findEntry(auditInc.mergedEntries, QStringLiteral("#sharp.txt"));
            failures += !require(auditInc.ok && loDll != nullptr && !loDll->leftVersion().isEmpty()
                                     && sharpTxt != nullptr && sharpTxt->status == foldercompare::Different,
                                 "incremental refresh must preserve single-side PE version and '#'-prefixed filenames");
        }
    }
#endif

    // 7. Regression: refreshFolderSubset must preserve aligned overrides (rightRelativePath)
    //    and Flatten-mode (ignoreFolderStructure) pairs when running Compare Selected Contents.
    {
        const QString alLeft = dir.filePath(QStringLiteral("align_left"));
        const QString alRight = dir.filePath(QStringLiteral("align_right"));
        QDir().mkpath(alLeft + QStringLiteral("/subA"));
        QDir().mkpath(alRight + QStringLiteral("/subB"));
        failures += !require(writeFile(alLeft + QStringLiteral("/alpha.txt"), "same-bytes-123")
                             && writeFile(alRight + QStringLiteral("/beta.txt"), "same-bytes-123")
                             && writeFile(alLeft + QStringLiteral("/subA/leaf.txt"), "flat-left")
                             && writeFile(alRight + QStringLiteral("/subB/leaf.txt"), "flat-right"),
                             "align & flatten fixtures should be created");

        // 7a. Aligned override row
        foldercompare::FolderCompareOptions alOpts;
        alOpts.compareContent = false;
        alOpts.compareModifiedTimes = false;
        alOpts.alignmentOverrides = {
            foldercompare::AlignmentOverrideRule{QStringLiteral("alpha.txt"), QStringLiteral("beta.txt"), false}
        };
        const auto alRes = foldercompare::compareFolders(alLeft, alRight, alOpts);
        const auto* alEntry = findEntry(alRes.entries, QStringLiteral("alpha.txt"));
        failures += !require(alRes.ok && alEntry != nullptr && alEntry->rightRelativePath == QStringLiteral("beta.txt"),
                             "initial aligned compare should pair alpha.txt with beta.txt");

        foldercompare::FolderCompareOptions contentOpts = alOpts;
        contentOpts.compareContent = true;
        foldercompare::IncrementalRefreshRequest alReq;
        alReq.relativeFilePaths = {QStringLiteral("alpha.txt")};
        const auto alInc = foldercompare::refreshFolderSubset(alLeft, alRight, alRes.entries, alReq, contentOpts);
        const auto* alUpdated = findEntry(alInc.mergedEntries, QStringLiteral("alpha.txt"));
        failures += !require(alInc.ok && alUpdated != nullptr
                                 && alUpdated->rightRelativePath == QStringLiteral("beta.txt")
                                 && alUpdated->status == foldercompare::Equal,
                             "refreshFolderSubset must preserve aligned row rightRelativePath and evaluate content");

        // 7b. Flatten mode (ignoreFolderStructure)
        foldercompare::FolderCompareOptions flatOpts;
        flatOpts.ignoreFolderStructure = true;
        flatOpts.compareContent = false;
        flatOpts.compareModifiedTimes = false;
        const auto flatRes = foldercompare::compareFolders(alLeft, alRight, flatOpts);
        const auto* flatEntry = findEntry(flatRes.entries, QStringLiteral("subA/leaf.txt"));
        failures += !require(flatRes.ok && flatEntry != nullptr
                                 && flatEntry->rightRelativePath == QStringLiteral("subB/leaf.txt")
                                 && !flatEntry->leftPath.isEmpty() && !flatEntry->rightPath.isEmpty(),
                             "initial flattened compare should pair subA/leaf.txt with subB/leaf.txt");

        foldercompare::FolderCompareOptions flatContentOpts = flatOpts;
        flatContentOpts.compareContent = true;
        foldercompare::IncrementalRefreshRequest flatReq;
        flatReq.relativeFilePaths = {QStringLiteral("subA/leaf.txt")};
        const auto flatInc = foldercompare::refreshFolderSubset(
            alLeft, alRight, flatRes.entries, flatReq, flatContentOpts);
        const auto* flatUpdated = findEntry(flatInc.mergedEntries, QStringLiteral("subA/leaf.txt"));
        failures += !require(flatInc.ok && flatUpdated != nullptr
                                 && flatUpdated->rightRelativePath == QStringLiteral("subB/leaf.txt")
                                 && flatUpdated->status == foldercompare::Different,
                             "refreshFolderSubset must preserve Flatten-mode pair and detect content difference");
    }

    if (failures == 0) {
        std::cout << "All folder incremental refresh, cascade report, and patch tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
