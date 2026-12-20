#include "cliautomation.h"
#include "commandline.h"
#include "scriptengine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

    if (g_failures == 0) {
        std::cout << "All script engine & CLI automation tests passed." << std::endl;
    }
    return g_failures == 0 ? 0 : 1;
}
