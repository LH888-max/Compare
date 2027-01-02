#include "cliautomation.h"
#include "commandline.h"
#include "externaltoolconfig.h"
#include "scriptengine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextStream>
#include <QXmlStreamReader>

#include <iostream>

namespace {

int g_failures = 0;

bool require(bool condition, const char* message)
{
    if (!condition) {
        ++g_failures;
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeTextFile(const QString& path, const QByteArray& content)
{
    QFileInfo info(path);
    QDir().mkpath(info.absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
           && file.write(content) == content.size();
}

QByteArray readAllBytes(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

bool isValidXml(const QByteArray& data, const QString& expectedRoot)
{
    QXmlStreamReader xml(data);
    QString rootName;
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement && rootName.isEmpty()) {
            rootName = xml.name().toString();
        }
    }
    return !xml.hasError() && rootName == expectedRoot;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!require(temp.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    // 1. Tokenizer & variable expansion
    {
        QString err;
        const QStringList toks = scriptengine::tokenizeLine(
            QStringLiteral("load \"C:\\dir with spaces\\左侧\" \"D:\\dir\\右侧\""), &err);
        require(err.isEmpty() && toks.size() == 3
                    && toks.at(0) == QLatin1String("load")
                    && toks.at(1) == QStringLiteral("C:\\dir with spaces\\左侧"),
                "tokenizeLine should preserve quoted paths with spaces and Chinese");

        QString badErr;
        scriptengine::tokenizeLine(QStringLiteral("load \"unterminated"), &badErr);
        require(!badErr.isEmpty(), "unterminated quote should produce error");

        QHash<QString, QString> vars;
        vars.insert(QStringLiteral("1"), QStringLiteral("L_DIR"));
        vars.insert(QStringLiteral("out"), QStringLiteral("R_OUT"));
        const QString expanded = scriptengine::expandVariables(
            QStringLiteral("load %1 ${out} %out%"), vars);
        require(expanded == QLatin1String("load L_DIR R_OUT R_OUT"),
                "expandVariables should expand %1, %name%, and ${name}");
    }

    // 2. --folder-sync with persistent bidirectional state + machine reports (JSON/XML/JUnit/SARIF)
    {
        const QString leftDir = temp.filePath(QStringLiteral("sync_left"));
        const QString rightDir = temp.filePath(QStringLiteral("sync_right"));
        const QString stateFile = temp.filePath(QStringLiteral("sync_state.json"));
        const QString sarifPath = temp.filePath(QStringLiteral("sync_report.sarif"));
        const QString junitPath = temp.filePath(QStringLiteral("sync_report.junit.xml"));
        const QString xmlPath = temp.filePath(QStringLiteral("sync_report.xml"));
        const QString jsonPath = temp.filePath(QStringLiteral("sync_report.json"));

        require(writeTextFile(leftDir + QStringLiteral("/alpha.txt"), "alpha-v1"), "create left alpha");
        require(writeTextFile(rightDir + QStringLiteral("/beta.txt"), "beta-v1"), "create right beta");

        // Dry-run first -> should return DifferentExit (1) and NOT copy files
        QString outBuf, errBuf;
        QTextStream out(&outBuf), err(&errBuf);
        const int dryRc = commandline::run(
            {QStringLiteral("Compare"), QStringLiteral("--folder-sync"),
             QStringLiteral("--sync-mode"), QStringLiteral("update-both"),
             QStringLiteral("--dry-run"),
             QStringLiteral("--sync-state"), stateFile,
             QStringLiteral("--report"), sarifPath,
             leftDir, rightDir},
            &out, &err);
        require(dryRc == commandline::DifferentExit, "folder-sync --dry-run with pending changes should exit 1");
        require(!QFileInfo::exists(rightDir + QStringLiteral("/alpha.txt")), "dry-run must not copy files");
        const QJsonDocument sarifDoc = QJsonDocument::fromJson(readAllBytes(sarifPath));
        require(sarifDoc.isObject()
                    && sarifDoc.object().value(QStringLiteral("version")).toString() == QLatin1String("2.1.0")
                    && !sarifDoc.object().value(QStringLiteral("runs")).toArray().isEmpty(),
                "SARIF 2.1.0 report should be valid JSON");

        // Real bidirectional sync -> copies both ways and persists state
        outBuf.clear();
        errBuf.clear();
        const int syncRc = commandline::run(
            {QStringLiteral("Compare"), QStringLiteral("--folder-sync"),
             QStringLiteral("--sync-mode"), QStringLiteral("update-both"),
             QStringLiteral("--sync-state"), stateFile,
             QStringLiteral("--report"), junitPath,
             leftDir, rightDir},
            &out, &err);
        require(syncRc == commandline::EqualExit, "folder-sync execution should succeed with exit 0");
        require(readAllBytes(rightDir + QStringLiteral("/alpha.txt")) == "alpha-v1",
                "alpha.txt should sync left->right");
        require(readAllBytes(leftDir + QStringLiteral("/beta.txt")) == "beta-v1",
                "beta.txt should sync right->left");
        require(QFileInfo::exists(stateFile), "bidirectional sync state file should be persisted");
        require(isValidXml(readAllBytes(junitPath), QStringLiteral("testsuites")),
                "JUnit XML report should be well-formed");

        // Delete alpha.txt on left -> because stateFile exists, next update-both must propagate delete (not resurrect!)
        require(QFile::remove(leftDir + QStringLiteral("/alpha.txt")), "remove alpha on left");
        outBuf.clear();
        errBuf.clear();
        const int delSyncRc = commandline::run(
            {QStringLiteral("Compare"), QStringLiteral("--folder-sync"),
             QStringLiteral("--sync-mode"), QStringLiteral("update-both"),
             QStringLiteral("--sync-state"), stateFile,
             leftDir, rightDir},
            &out, &err);
        require(delSyncRc == commandline::EqualExit, "delete-propagation sync should succeed");
        require(!QFileInfo::exists(rightDir + QStringLiteral("/alpha.txt")),
                "deleted file should propagate deletion rather than resurrect");

        // Folder compare XML + JSON machine reports
        require(writeTextFile(leftDir + QStringLiteral("/extra.txt"), "only-left"), "create extra");
        outBuf.clear();
        errBuf.clear();
        const int cmpXmlRc = commandline::run(
            {QStringLiteral("Compare"), QStringLiteral("--folder-compare"),
             QStringLiteral("--report"), xmlPath, leftDir, rightDir},
            &out, &err);
        require(cmpXmlRc == commandline::DifferentExit
                    && isValidXml(readAllBytes(xmlPath), QStringLiteral("CompareReport")),
                "folder-compare XML report should be valid");

        outBuf.clear();
        errBuf.clear();
        const int cmpJsonRc = commandline::run(
            {QStringLiteral("Compare"), QStringLiteral("--folder-compare"),
             QStringLiteral("--report"), jsonPath, leftDir, rightDir},
            &out, &err);
        const QJsonDocument jsonRep = QJsonDocument::fromJson(readAllBytes(jsonPath));
        require(cmpJsonRc == commandline::DifferentExit && jsonRep.isObject()
                    && jsonRep.object().value(QStringLiteral("mode")).toString() == QLatin1String("folder"),
                "folder-compare JSON report should be valid");
    }

    // 3. --folder-merge (strict left right base order + ConflictExit=4)
    {
        const QString baseDir = temp.filePath(QStringLiteral("merge_base"));
        const QString leftDir = temp.filePath(QStringLiteral("merge_left"));
        const QString rightDir = temp.filePath(QStringLiteral("merge_right"));
        const QString outDir = temp.filePath(QStringLiteral("merge_out"));

        require(writeTextFile(baseDir + QStringLiteral("/shared.txt"), "base"), "base shared");
        require(writeTextFile(leftDir + QStringLiteral("/shared.txt"), "left-change"), "left shared");
        require(writeTextFile(rightDir + QStringLiteral("/shared.txt"), "right-change"), "right shared");
        require(writeTextFile(leftDir + QStringLiteral("/only_left.txt"), "L"), "only left");
        require(writeTextFile(rightDir + QStringLiteral("/only_right.txt"), "R"), "only right");

        // Default conflict-policy=fail -> must return ConflictExit (4)
        QString outBuf, errBuf;
        QTextStream out(&outBuf), err(&errBuf);
        const int conflictRc = commandline::run(
            {QStringLiteral("Compare"), QStringLiteral("--folder-merge"),
             QStringLiteral("--merge-output"), outDir,
             leftDir, rightDir, baseDir},
            &out, &err);
        require(conflictRc == commandline::ConflictExit,
                "folder-merge with unresolved conflict should exit with ConflictExit (4)");

        // With conflict-policy=left -> resolves conflict and writes output
        outBuf.clear();
        errBuf.clear();
        const int resolvedRc = commandline::run(
            {QStringLiteral("Compare"), QStringLiteral("--folder-merge"),
             QStringLiteral("--merge-output"), outDir,
             QStringLiteral("--conflict-policy"), QStringLiteral("left"),
             leftDir, rightDir, baseDir},
            &out, &err);
        require(resolvedRc == commandline::EqualExit,
                "folder-merge with conflict-policy=left should succeed");
        require(readAllBytes(outDir + QStringLiteral("/shared.txt")) == "left-change"
                    && readAllBytes(outDir + QStringLiteral("/only_left.txt")) == "L"
                    && readAllBytes(outDir + QStringLiteral("/only_right.txt")) == "R",
                "folder-merge output should contain left conflict choice and both added files");
    }

    // 4. @script.txt batch automation engine (variables, filter, load, if-diff, folder-report, sync, log)
    {
        const QString leftDir = temp.filePath(QStringLiteral("scr_left"));
        const QString rightDir = temp.filePath(QStringLiteral("scr_right"));
        const QString reportFile = temp.filePath(QStringLiteral("scr_report.sarif"));
        const QString logFile = temp.filePath(QStringLiteral("scr_run.log"));
        const QString scriptFile = temp.filePath(QStringLiteral("batch.txt"));

        require(writeTextFile(leftDir + QStringLiteral("/keep.txt"), "hello"), "script left keep");
        require(writeTextFile(leftDir + QStringLiteral("/ignore.tmp"), "tmp"), "script left tmp");
        require(QDir().mkpath(rightDir), "script right dir");

        const QByteArray scriptBody =
            "# Compare 自动化批处理脚本\n"
            "log \"%log_out%\"\n"
            "set rep \"%3\"\n"
            "filter \"*.txt;-*.tmp\"\n"
            "load \"%1\" \"%2\"\n"
            "if-diff folder-report layout:sarif output-to:\"${rep}\" only-diffs\n"
            "if-diff sync update-ltr\n";
        require(writeTextFile(scriptFile, scriptBody), "write batch script");

        QString outBuf, errBuf;
        QTextStream out(&outBuf), err(&errBuf);
        const int scriptRc = commandline::run(
            {QStringLiteral("Compare"),
             QStringLiteral("--var"), QStringLiteral("log_out=") + logFile,
             QStringLiteral("@") + scriptFile,
             leftDir, rightDir, reportFile},
            &out, &err);
        require(scriptRc == commandline::DifferentExit || scriptRc == commandline::EqualExit,
                "batch script should complete without errors");
        require(readAllBytes(rightDir + QStringLiteral("/keep.txt")) == "hello",
                "script sync should copy included *.txt file");
        require(!QFileInfo::exists(rightDir + QStringLiteral("/ignore.tmp")),
                "script filter -*.tmp must exclude tmp file from sync");
        require(QFileInfo::exists(reportFile) && QFileInfo::exists(logFile),
                "script should write both SARIF report and log file");

        // Real Compare.exe @script.txt subprocess verification (if Compare.exe sits alongside test binary)
        const QString compareExe = QDir(QCoreApplication::applicationDirPath())
                                       .filePath(QStringLiteral("Compare.exe"));
        if (QFileInfo::exists(compareExe)) {
            QProcess proc;
            proc.start(compareExe,
                       {QStringLiteral("--var"), QStringLiteral("log_out=") + logFile,
                        QStringLiteral("@") + scriptFile,
                        leftDir, rightDir, reportFile});
            require(proc.waitForFinished(30000), "Compare.exe @script.txt process should finish");
            require(proc.exitCode() == commandline::EqualExit,
                    "Compare.exe @script.txt second run (now synced) should exit 0");
            const QJsonDocument cliJson = QJsonDocument::fromJson(proc.readAllStandardOutput());
            require(cliJson.isObject()
                        && cliJson.object().value(QStringLiteral("mode")).toString() == QLatin1String("script"),
                    "Compare.exe @script.txt should emit JSON script summary");
        }
    }

    // 4. @script.txt 2.0: text-report, table-report, hex-report, picture-report, criteria, --dry-run, session generator
    {
        const QString txtL = temp.filePath(QStringLiteral("s2_left.txt"));
        const QString txtR = temp.filePath(QStringLiteral("s2_right.txt"));
        const QString csvL = temp.filePath(QStringLiteral("s2_left.csv"));
        const QString csvR = temp.filePath(QStringLiteral("s2_right.csv"));
        const QString binL = temp.filePath(QStringLiteral("s2_left.bin"));
        const QString binR = temp.filePath(QStringLiteral("s2_right.bin"));
        const QString imgL = temp.filePath(QStringLiteral("s2_left.png"));
        const QString imgR = temp.filePath(QStringLiteral("s2_right.png"));

        require(writeTextFile(txtL, "Hello World\nLine Two\n"), "write text left");
        require(writeTextFile(txtR, "hello   world\nLine Changed\n"), "write text right");
        require(writeTextFile(csvL, "id,name,val\n1,Alpha,100\n2,Beta,200\n"), "write csv left");
        require(writeTextFile(csvR, "id,name,val\n1,Alpha,100\n2,Beta,250\n"), "write csv right");
        require(writeTextFile(binL, QByteArray::fromHex("001122334455")), "write bin left");
        require(writeTextFile(binR, QByteArray::fromHex("0011FF334455")), "write bin right");

        QImage im1(8, 8, QImage::Format_ARGB32);
        im1.fill(Qt::white);
        QImage im2 = im1;
        im2.setPixelColor(3, 3, Qt::red);
        require(im1.save(imgL, "PNG") && im2.save(imgR, "PNG"), "save test images");

        const QString repTxtHtml = temp.filePath(QStringLiteral("rep_text.html"));
        const QString repTxtSarif = temp.filePath(QStringLiteral("rep_text.sarif"));
        const QString repTabHtml = temp.filePath(QStringLiteral("rep_table.html"));
        const QString repHexJson = temp.filePath(QStringLiteral("rep_hex.json"));
        const QString repPicHtml = temp.filePath(QStringLiteral("rep_pic.html"));
        const QString repPicDiff = temp.filePath(QStringLiteral("rep_pic_diff.png"));
        const QString dryScript = temp.filePath(QStringLiteral("s2_reports.txt"));

        const QString script2 = QStringLiteral(
            "criteria ignore-case ignore-whitespace\n"
            "text-report \"%1\" \"%2\" layout:html output-to:\"%3\"\n"
            "text-report \"%1\" \"%2\" layout:sarif output-to:\"%4\"\n"
            "table-report \"%5\" \"%6\" layout:html output-to:\"%7\"\n"
            "hex-report \"%8\" \"%9\" layout:json output-to:\"%10\"\n"
            "picture-report \"%11\" \"%12\" layout:html diff-image:\"%13\" output-to:\"%14\"\n")
            .arg(txtL, txtR, repTxtHtml, repTxtSarif, csvL, csvR, repTabHtml,
                 binL, binR, repHexJson)
            .arg(imgL, imgR, repPicDiff, repPicHtml);
        require(writeTextFile(dryScript, script2.toUtf8()), "write v2 script");

        // Dry-run first: must NOT create any output files, must return plan JSON
        {
            QString outBuf, errBuf;
            QTextStream out(&outBuf), err(&errBuf);
            const int rc = scriptengine::runScriptCli(
                {QStringLiteral("Compare"), QStringLiteral("--dry-run"), QStringLiteral("@") + dryScript},
                &out, &err);
            require(rc == commandline::EqualExit, "script --dry-run should exit 0");
            const QJsonDocument doc = QJsonDocument::fromJson(outBuf.toUtf8());
            require(doc.isObject() && doc.object().value(QStringLiteral("dryRun")).toBool()
                        && doc.object().value(QStringLiteral("plan")).toArray().size() >= 5,
                    "script --dry-run should emit dryRun=true and plan array");
            require(!QFileInfo::exists(repTxtHtml) && !QFileInfo::exists(repTabHtml)
                        && !QFileInfo::exists(repHexJson) && !QFileInfo::exists(repPicHtml)
                        && !QFileInfo::exists(repPicDiff),
                    "script --dry-run must not write any report or diff-image files");
        }

        // Real execution: generates all 5 reports + diff PNG
        {
            QString outBuf, errBuf;
            QTextStream out(&outBuf), err(&errBuf);
            const int rc = scriptengine::runScriptCli(
                {QStringLiteral("Compare"), QStringLiteral("@") + dryScript},
                &out, &err);
            require(rc == commandline::DifferentExit, "v2 report script with diffs should exit 1");
            require(QFileInfo::exists(repTxtHtml) && readAllBytes(repTxtHtml).contains("<html"),
                    "text-report html should be created");
            require(QFileInfo::exists(repTxtSarif)
                        && QJsonDocument::fromJson(readAllBytes(repTxtSarif)).object()
                               .value(QStringLiteral("version")).toString() == QLatin1String("2.1.0"),
                    "text-report sarif should be valid SARIF 2.1.0");
            require(QFileInfo::exists(repTabHtml) && readAllBytes(repTabHtml).contains("<html"),
                    "table-report html should be created");
            require(QFileInfo::exists(repHexJson)
                        && QJsonDocument::fromJson(readAllBytes(repHexJson)).isObject(),
                    "hex-report json should be valid JSON");
            require(QFileInfo::exists(repPicHtml) && QFileInfo::exists(repPicDiff),
                    "picture-report html and diff-image png should be created");
        }

        // Generated session script must read real dialog sessionState() keys and parse cleanly in dry-run mode
        {
            QJsonObject st;
            st.insert(QStringLiteral("textLeftPath"), txtL);
            st.insert(QStringLiteral("textRightPath"), txtR);
            st.insert(QStringLiteral("textIgnoreCase"), true);
            const QString gen = scriptengine::generateSessionScript(QStringLiteral("text"), st);
            require(gen.contains(QStringLiteral("criteria ignore-case"))
                        && gen.contains(txtL) && gen.contains(txtR)
                        && gen.contains(QStringLiteral("text-report")),
                    "generateSessionScript(text) should emit criteria, real paths, and text-report");
            scriptengine::ScriptOptions dryOpts;
            dryOpts.dryRun = true;
            const scriptengine::ScriptResult dryRes = scriptengine::executeScriptText(gen, dryOpts);
            require(dryRes.exitCode == commandline::EqualExit && dryRes.error.isEmpty(),
                    "generated session script must execute cleanly in dry-run mode");
        }

        // v9.1.0 Batch 2: Session @script.txt wizard options (foldersync, parameterized paths, Compare.com CLI)
        {
            const QString syncDirA = temp.filePath(QStringLiteral("wiz_sync_a"));
            const QString syncDirB = temp.filePath(QStringLiteral("wiz_sync_b"));
            QDir().mkpath(syncDirA);
            QDir().mkpath(syncDirB);
            QJsonObject syncSt;
            syncSt.insert(QStringLiteral("folderLeftPath"), syncDirA);
            syncSt.insert(QStringLiteral("folderRightPath"), syncDirB);
            syncSt.insert(QStringLiteral("folderSyncOperation"), 1); // update-left-to-right
            scriptengine::ScriptExportOptions expOpts;
            expOpts.includeReport = true;
            expOpts.includeSyncCommand = true;
            expOpts.parameterizePaths = true;
            expOpts.dryRunCommand = true;
            expOpts.reportLayout = QStringLiteral("json");
            const QString syncScript = scriptengine::generateSessionScript(QStringLiteral("foldersync"), syncSt, expOpts);
            require(syncScript.contains(QStringLiteral("load %1 %2"))
                        && syncScript.contains(QStringLiteral("sync update-ltr"))
                        && syncScript.contains(QStringLiteral("folder-report")),
                    "generateSessionScript(foldersync) with wizard options should emit parameterized load, report, and sync");
            const QString cli = scriptengine::buildSessionCliCommand(QStringLiteral("my_sync.txt"), syncSt, expOpts);
            require(cli.contains(QStringLiteral("Compare.com"))
                        && cli.contains(QStringLiteral("@"))
                        && cli.contains(QStringLiteral("--dry-run")),
                    "buildSessionCliCommand must format Compare.com @script with --dry-run and positional args");
            scriptengine::ScriptOptions dryOpts;
            dryOpts.dryRun = true;
            dryOpts.positionalArgs << syncDirA << syncDirB;
            const scriptengine::ScriptResult dryRes = scriptengine::executeScriptText(syncScript, dryOpts);
            require(dryRes.exitCode == commandline::EqualExit && dryRes.error.isEmpty(),
                    "parameterized foldersync script must execute cleanly in dry-run mode");
        }
    }

    // 5. ExternalToolConfig (isolated temp gitconfig, never touches user's ~/.gitconfig)
    {
        const QString fakeExe = QStringLiteral("D:/Tools/Compare/Compare.exe");
        const QString gitSnip = externaltoolconfig::gitConfigSnippet(fakeExe);
        require(!gitSnip.contains(QStringLiteral("--text-compare"))
                    && gitSnip.contains(QStringLiteral("--new-window \\\"$LOCAL\\\" \\\"$REMOTE\\\""))
                    && gitSnip.contains(QStringLiteral("--merge \\\"$LOCAL\\\" \\\"$REMOTE\\\" \\\"$BASE\\\" \\\"$MERGED\\\"")),
                "git snippet should escape quotes for raw .gitconfig and include --new-window and --merge");
        require(externaltoolconfig::vsCodeSettingsSnippet(fakeExe).contains(fakeExe),
                "vscode snippet should contain exe path");
        require(externaltoolconfig::svnConfigSnippet(fakeExe).contains(QStringLiteral("diff-cmd")),
                "svn snippet should contain diff-cmd");
        require(!externaltoolconfig::svnConfigSnippet(fakeExe).contains(QStringLiteral("包含空格")),
                "svn snippet for space-free path should not emit space warning");
        const QString spacedSvn = externaltoolconfig::svnConfigSnippet(QStringLiteral("C:/Program Files/Compare/Compare.exe"));
        require(spacedSvn.contains(QStringLiteral("包含空格")) && spacedSvn.contains(QStringLiteral(".cmd")),
                "svn snippet for path with spaces should warn and provide .cmd wrapper guidance");
        const QString tgitSnip = externaltoolconfig::tortoiseGitSnippet(fakeExe);
        require(tgitSnip.contains(QStringLiteral("--new-window \"%base\" \"%mine\""))
                    && tgitSnip.contains(QStringLiteral("%merged")),
                "tortoisegit snippet must pass --new-window for diff and include %merged");

        const QString isolatedGitCfg = temp.filePath(QStringLiteral("isolated.gitconfig"));
        const externaltoolconfig::GitIntegrationStatus initSt =
            externaltoolconfig::inspectGitIntegration(QStringLiteral("git"), isolatedGitCfg);
        if (initSt.gitAvailable) {
            QString cfgErr;
            require(externaltoolconfig::configureGitDiffTool(
                        fakeExe, true, &cfgErr, QStringLiteral("git"), isolatedGitCfg),
                    "configureGitDiffTool should succeed on isolated gitconfig");
            require(externaltoolconfig::configureGitMergeTool(
                        fakeExe, true, &cfgErr, QStringLiteral("git"), isolatedGitCfg),
                    "configureGitMergeTool should succeed on isolated gitconfig");
            const externaltoolconfig::GitIntegrationStatus afterSt =
                externaltoolconfig::inspectGitIntegration(QStringLiteral("git"), isolatedGitCfg);
            require(afterSt.compareConfiguredAsDiff && afterSt.compareConfiguredAsMerge,
                    "inspectGitIntegration should report both diff and merge configured");
            require(!afterSt.currentDiffCmd.contains(QStringLiteral("--text-compare"))
                        && afterSt.currentDiffCmd.contains(QStringLiteral("--new-window \"$LOCAL\" \"$REMOTE\""))
                        && afterSt.currentMergeCmd.contains(QStringLiteral("--merge \"$LOCAL\" \"$REMOTE\" \"$BASE\" \"$MERGED\"")),
                    "configured git commands should launch GUI diff with --new-window and --merge");
            require(externaltoolconfig::removeGitIntegration(
                        &cfgErr, QStringLiteral("git"), isolatedGitCfg),
                    "removeGitIntegration should succeed");
            const externaltoolconfig::GitIntegrationStatus cleanedSt =
                externaltoolconfig::inspectGitIntegration(QStringLiteral("git"), isolatedGitCfg);
            require(!cleanedSt.compareConfiguredAsDiff && !cleanedSt.compareConfiguredAsMerge,
                    "removeGitIntegration should clear Compare diff and merge config");
            const QString cleanedCfgRaw = QString::fromUtf8(readAllBytes(isolatedGitCfg));
            require(!cleanedCfgRaw.contains(QStringLiteral("difftool \"compare\""))
                        && !cleanedCfgRaw.contains(QStringLiteral("mergetool \"compare\""))
                        && !cleanedCfgRaw.contains(QStringLiteral("prompt = false")),
                    "removeGitIntegration must clean up prompt keys and compare sections completely");

            // v8.0.1 security: POSIX shell metacharacters ($, `, ") in exe path must be escaped
            const QString metaExe = QStringLiteral("D:/My$Tools/`id`/Compare.exe");
            require(externaltoolconfig::configureGitDiffTool(
                        metaExe, true, &cfgErr, QStringLiteral("git"), isolatedGitCfg)
                        && externaltoolconfig::configureGitMergeTool(
                            metaExe, true, &cfgErr, QStringLiteral("git"), isolatedGitCfg),
                    "configureGit tools should succeed for paths containing POSIX metacharacters");
            const externaltoolconfig::GitIntegrationStatus metaSt =
                externaltoolconfig::inspectGitIntegration(QStringLiteral("git"), isolatedGitCfg);
            require(metaSt.currentDiffCmd.contains(QStringLiteral("\\$Tools"))
                        && metaSt.currentDiffCmd.contains(QStringLiteral("\\`id\\`"))
                        && metaSt.currentMergeCmd.contains(QStringLiteral("\\$Tools"))
                        && metaSt.currentMergeCmd.contains(QStringLiteral("\\`id\\`")),
                    "git difftool/mergetool cmd must escape $ and backtick inside POSIX double quotes");
            const QString metaSnip = externaltoolconfig::gitConfigSnippet(metaExe);
            require(metaSnip.contains(QStringLiteral("\\\\$Tools"))
                        && metaSnip.contains(QStringLiteral("\\\\`id\\\\`")),
                    "gitConfigSnippet must escape POSIX metacharacters for raw gitconfig text");
            require(externaltoolconfig::removeGitIntegration(
                        &cfgErr, QStringLiteral("git"), isolatedGitCfg),
                    "cleanup metacharacter git config should succeed");
        }
    }

    // 6. v9.0.0 Bug 2 regressions: unknown option error, sync full criteria forwarding, folder-merge filter forwarding
    {
        // 6a. Unknown option must fail cleanly instead of being silently swallowed
        {
            const scriptengine::ScriptResult badOpt =
                scriptengine::executeScriptText(QStringLiteral("option unknown-setting yes\n"), scriptengine::ScriptOptions{});
            require(badOpt.exitCode == commandline::ErrorExit && !badOpt.error.isEmpty(),
                    "unknown script option must return ErrorExit with error message");
            const scriptengine::ScriptResult badStop =
                scriptengine::executeScriptText(QStringLiteral("option stop-on-error maybe\n"), scriptengine::ScriptOptions{});
            require(badStop.exitCode == commandline::ErrorExit && !badStop.error.isEmpty(),
                    "invalid stop-on-error value must return ErrorExit");
        }

        // 6b. sync criteria forwarding: binary (ignore mtime-only diff), rules-based ignore-case, tolerance
        {
            const QString sLeft = temp.filePath(QStringLiteral("crit_sync_left"));
            const QString sRight = temp.filePath(QStringLiteral("crit_sync_right"));
            require(writeTextFile(sLeft + QStringLiteral("/same_body.txt"), "exact-same-content")
                        && writeTextFile(sRight + QStringLiteral("/same_body.txt"), "exact-same-content"),
                    "create mtime-diff identical-content files");
            QFile lf(sLeft + QStringLiteral("/same_body.txt"));
            QFile rf(sRight + QStringLiteral("/same_body.txt"));
            require(lf.open(QIODevice::ReadWrite) && rf.open(QIODevice::ReadWrite), "open for mtime set");
            const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
            lf.setFileTime(nowUtc, QFileDevice::FileModificationTime);
            rf.setFileTime(nowUtc.addSecs(-7200), QFileDevice::FileModificationTime);
            lf.close();
            rf.close();

            const QString binScript = QStringLiteral(
                "criteria binary\n"
                "load \"%1\" \"%2\"\n"
                "sync update-ltr dry-run\n").arg(sLeft, sRight);
            const scriptengine::ScriptResult binRes = scriptengine::executeScriptText(binScript, scriptengine::ScriptOptions{});
            require(binRes.exitCode == commandline::EqualExit && binRes.error.isEmpty(),
                    "criteria binary + sync must ignore mtime-only diff on identical content");

            const QString tolScript = QStringLiteral(
                "criteria timestamp tolerance:10800\n"
                "load \"%1\" \"%2\"\n"
                "sync update-ltr dry-run\n").arg(sLeft, sRight);
            const scriptengine::ScriptResult tolRes = scriptengine::executeScriptText(tolScript, scriptengine::ScriptOptions{});
            require(tolRes.exitCode == commandline::EqualExit && tolRes.error.isEmpty(),
                    "criteria timestamp tolerance:<sec> must be forwarded to sync");

            const QString rLeft = temp.filePath(QStringLiteral("rules_sync_left"));
            const QString rRight = temp.filePath(QStringLiteral("rules_sync_right"));
            require(writeTextFile(rLeft + QStringLiteral("/case.txt"), "Hello World\n")
                        && writeTextFile(rRight + QStringLiteral("/case.txt"), "HELLO WORLD\n"),
                    "create case-only diff files");
            const QString rulesScript = QStringLiteral(
                "criteria binary rules-based ignore-case\n"
                "load \"%1\" \"%2\"\n"
                "sync update-ltr dry-run\n").arg(rLeft, rRight);
            const scriptengine::ScriptResult rulesRes = scriptengine::executeScriptText(rulesScript, scriptengine::ScriptOptions{});
            require(rulesRes.exitCode == commandline::EqualExit && rulesRes.error.isEmpty(),
                    "criteria rules-based ignore-case must be forwarded to sync");
        }

        // 6c. folder-merge must preserve filter patterns
        {
            const QString fmBase = temp.filePath(QStringLiteral("fm_filter_base"));
            const QString fmLeft = temp.filePath(QStringLiteral("fm_filter_left"));
            const QString fmRight = temp.filePath(QStringLiteral("fm_filter_right"));
            const QString fmOut = temp.filePath(QStringLiteral("fm_filter_out"));
            require(writeTextFile(fmBase + QStringLiteral("/keep.txt"), "base")
                        && writeTextFile(fmLeft + QStringLiteral("/keep.txt"), "left-new")
                        && writeTextFile(fmRight + QStringLiteral("/keep.txt"), "base")
                        && writeTextFile(fmBase + QStringLiteral("/skip.bak"), "b")
                        && writeTextFile(fmLeft + QStringLiteral("/skip.bak"), "l")
                        && writeTextFile(fmRight + QStringLiteral("/skip.bak"), "r"),
                    "create folder-merge filter fixtures");
            const QString fmScript = QStringLiteral(
                "filter \"*.txt;-*.bak\"\n"
                "folder-merge \"%1\" \"%2\" \"%3\" output:\"%4\"\n").arg(fmLeft, fmRight, fmBase, fmOut);
            const scriptengine::ScriptResult fmRes = scriptengine::executeScriptText(fmScript, scriptengine::ScriptOptions{});
            require(fmRes.exitCode == commandline::EqualExit && fmRes.error.isEmpty(),
                    "folder-merge with filter excluding conflicting .bak must succeed");
            require(readAllBytes(fmOut + QStringLiteral("/keep.txt")) == "left-new"
                        && !QFileInfo::exists(fmOut + QStringLiteral("/skip.bak")),
                    "folder-merge must preserve filter and exclude .bak files");
        }
    }

    // 7. v9.0.0 Bug 3 regression: Compare.iss UninstallAllExisting() must guard MsgBox with WizardSilent
    {
        QDir probeDir(QDir::currentPath());
        QString issPath;
        for (int depth = 0; depth < 6; ++depth) {
            const QString cand = probeDir.filePath(QStringLiteral("Source/installer/Compare.iss"));
            if (QFileInfo::exists(cand)) {
                issPath = cand;
                break;
            }
            if (!probeDir.cdUp()) break;
        }
        require(!issPath.isEmpty(), "Compare.iss should be discoverable from test working directory");
        if (!issPath.isEmpty()) {
            const QString issText = QString::fromUtf8(readAllBytes(issPath));
            const int fnStart = issText.indexOf(QStringLiteral("function UninstallAllExisting"));
            const int fnEnd = issText.indexOf(QStringLiteral("procedure InitializeWizard"), fnStart);
            require(fnStart >= 0 && fnEnd > fnStart, "Compare.iss must contain UninstallAllExisting()");
            if (fnStart >= 0 && fnEnd > fnStart) {
                const QString body = issText.mid(fnStart, fnEnd - fnStart);
                require(body.contains(QStringLiteral("if not WizardSilent then"))
                            && body.indexOf(QStringLiteral("if not WizardSilent then")) < body.indexOf(QStringLiteral("MsgBox(")),
                        "UninstallAllExisting() must guard HKLM MsgBox with 'if not WizardSilent then'");
            }
        }
    }

    // 8. v9.1.0 P1 regression: quoteScriptArg + tokenizeLine round-trip on paths with spaces & trailing backslash
    {
        QJsonObject state;
        state.insert(QStringLiteral("leftPath"), QStringLiteral("C:\\My Folder\\"));
        state.insert(QStringLiteral("rightPath"), QStringLiteral("D:\\Other Folder\\"));
        scriptengine::ScriptExportOptions opts;
        opts.includeReport = false;
        const QString script = scriptengine::generateSessionScript(QStringLiteral("folder"), state, opts);
        const QStringList lines = script.split(QLatin1Char('\n'));
        QString loadLine;
        for (const QString& ln : lines) {
            if (ln.trimmed().startsWith(QStringLiteral("load "))) {
                loadLine = ln.trimmed();
                break;
            }
        }
        QString tokErr;
        const QStringList toks = scriptengine::tokenizeLine(loadLine, &tokErr);
        require(tokErr.isEmpty() && toks.size() == 3
                    && toks.at(1) == QStringLiteral("C:\\My Folder\\")
                    && toks.at(2) == QStringLiteral("D:\\Other Folder\\"),
                "Generated load line with spaces + trailing backslash must tokenize cleanly without unclosed quote error");
    }

    if (g_failures == 0) {
        std::cout << "All script engine & CLI automation tests passed." << std::endl;
    }
    return g_failures == 0 ? 0 : 1;
}
