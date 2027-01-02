#include "comparesession.h"
#include "sessionfoldertree.h"
#include "settingsstore.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonObject>
#include <QTemporaryDir>

#include <iostream>
#include <limits>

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
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    int failures = 0;
    QString error;

    const QString binaryPath = directory.filePath(QStringLiteral("binary-roundtrip.bfcsession"));
    bincompare::WorkflowSession binarySession;
    binarySession.sessionId = QStringLiteral("binary-saved-1");
    binarySession.workflowId = QStringLiteral("binary");
    binarySession.title = QString::fromUtf8("二进制大文件核对");
    const QString maxOffsetA = QString::number((std::numeric_limits<quint64>::max)() - 10);
    const QString maxOffsetB = QString::number(987654321012345678ull);
    const QString bigLength = QString::number(100ull * 1024ull * 1024ull * 1024ull);
    binarySession.state.insert(QStringLiteral("binaryLeftPath"), QString::fromUtf8("C:/数据/左.bin"));
    binarySession.state.insert(QStringLiteral("binaryRightPath"), QString::fromUtf8("D:/数据/右.bin"));
    binarySession.state.insert(QStringLiteral("binaryStartOffsetA"), maxOffsetA);
    binarySession.state.insert(QStringLiteral("binaryStartOffsetB"), maxOffsetB);
    binarySession.state.insert(QStringLiteral("binaryCompareLength"), bigLength);
    binarySession.state.insert(QStringLiteral("binaryLineBytes"), QStringLiteral("32"));
    binarySession.state.insert(QStringLiteral("binaryBlockSizeMb"), QStringLiteral("256"));
    binarySession.state.insert(QStringLiteral("maxDifferences"), QStringLiteral("5000"));
    binarySession.state.insert(QStringLiteral("showAllDifferences"), false);
    binarySession.state.insert(QStringLiteral("stopAtMaxDifferences"), true);
    binarySession.locked = false;

    failures += !require(bincompare::saveWorkflowSession(binaryPath, binarySession, &error),
                         "binary workflow session should save atomically");

    bincompare::WorkflowSession loadedBinary;
    failures += !require(bincompare::loadWorkflowSession(binaryPath, &loadedBinary, &error),
                         "saved binary workflow session should load");
    failures += !require(loadedBinary.workflowId == QStringLiteral("binary")
                         && loadedBinary.sessionId == binarySession.sessionId
                         && loadedBinary.title == binarySession.title,
                         "binary session metadata should round trip");
    failures += !require(loadedBinary.state.value(QStringLiteral("binaryLeftPath")).toString()
                             == QString::fromUtf8("C:/数据/左.bin")
                         && loadedBinary.state.value(QStringLiteral("binaryRightPath")).toString()
                             == QString::fromUtf8("D:/数据/右.bin"),
                         "unicode paths should round trip");
    failures += !require(loadedBinary.state.value(QStringLiteral("binaryStartOffsetA")).toString() == maxOffsetA
                         && loadedBinary.state.value(QStringLiteral("binaryStartOffsetB")).toString() == maxOffsetB
                         && loadedBinary.state.value(QStringLiteral("binaryCompareLength")).toString() == bigLength,
                         "64-bit values should round trip without JSON precision loss");
    failures += !require(loadedBinary.state.value(QStringLiteral("binaryLineBytes")).toString() == QStringLiteral("32")
                         && loadedBinary.state.value(QStringLiteral("binaryBlockSizeMb")).toString() == QStringLiteral("256")
                         && loadedBinary.state.value(QStringLiteral("maxDifferences")).toString() == QStringLiteral("5000")
                         && !loadedBinary.state.value(QStringLiteral("showAllDifferences")).toBool()
                         && loadedBinary.state.value(QStringLiteral("stopAtMaxDifferences")).toBool(),
                         "comparison settings should round trip");
    failures += !require(!loadedBinary.locked,
                         "unlocked binary workflow session should remain unlocked");

    const QString workflowPath = directory.filePath(
        QStringLiteral("workflow-roundtrip.bfcsession"));
    bincompare::WorkflowSession workflow;
    workflow.sessionId = QStringLiteral("text-saved-1");
    workflow.workflowId = QStringLiteral("text");
    workflow.title = QString::fromUtf8("每日文本核对");
    workflow.state.insert(QStringLiteral("textLeftPath"),
                          QString::fromUtf8("C:/数据/左.txt"));
    workflow.state.insert(QStringLiteral("textRightPath"),
                          QString::fromUtf8("D:/数据/右.txt"));
    workflow.state.insert(QStringLiteral("textIgnoreCase"), true);
    workflow.locked = true;
    failures += !require(bincompare::saveWorkflowSession(
                             workflowPath, workflow, &error),
                         "all-workflow session should save atomically");

    bincompare::WorkflowSession loadedWorkflow;
    failures += !require(bincompare::loadWorkflowSession(
                             workflowPath, &loadedWorkflow, &error),
                         "all-workflow session should load");
    failures += !require(loadedWorkflow.sessionId == workflow.sessionId
                         && loadedWorkflow.workflowId == QStringLiteral("text")
                         && loadedWorkflow.title == workflow.title
                         && loadedWorkflow.state == workflow.state
                         && loadedWorkflow.locked,
                         "workflow, title, state and lock should round trip");

    const QString preservedWorkflowPath = directory.filePath(
        QStringLiteral("preserved-workflow.bfcsession"));
    const QByteArray preservedWorkflow("preserved workflow session");
    failures += !require(writeFile(preservedWorkflowPath, preservedWorkflow),
                         "preserved workflow fixture should be written");
    workflow.workflowId = QStringLiteral("unsupported");
    failures += !require(!bincompare::saveWorkflowSession(
                             preservedWorkflowPath, workflow, &error)
                         && error.contains(QString::fromUtf8("不支持")),
                         "unsupported workflow should fail with Chinese diagnosis");
    QFile preservedWorkflowFile(preservedWorkflowPath);
    failures += !require(preservedWorkflowFile.open(QIODevice::ReadOnly)
                         && preservedWorkflowFile.readAll() == preservedWorkflow,
                         "failed workflow save should preserve the original file");
    workflow.workflowId = QStringLiteral("text");

    const QString unsupportedPath = directory.filePath(QStringLiteral("unsupported.bfcsession"));
    failures += !require(writeFile(unsupportedPath,
                                   QByteArray("{\"format\":\"BinaryFileComparerSession\",\"version\":1}")),
                         "unsupported session fixture should be written");
    failures += !require(!bincompare::loadWorkflowSession(
                             unsupportedPath, &loadedWorkflow, &error)
                         && error.contains(QString::fromUtf8("不支持")),
                         "removed v1 binary session format should be rejected");

    const QString badVersionPath = directory.filePath(QStringLiteral("bad-version.bfcsession"));
    failures += !require(writeFile(badVersionPath,
                                   QByteArray("{\"format\":\"CompareWorkflowSession\",\"version\":99}")),
                         "bad version fixture should be written");
    failures += !require(!bincompare::loadWorkflowSession(
                             badVersionPath, &loadedWorkflow, &error)
                         && error.contains(QString::fromUtf8("不支持")),
                         "unsupported workflow session version should be rejected");

    const QString malformedPath = directory.filePath(QStringLiteral("malformed.bfcsession"));
    failures += !require(writeFile(malformedPath, QByteArray("not json")),
                         "malformed session fixture should be written");
    failures += !require(!bincompare::loadWorkflowSession(malformedPath, &loadedWorkflow, &error)
                         && !error.isEmpty(),
                         "malformed JSON should be rejected");

    const QString oversizedPath = directory.filePath(QStringLiteral("oversized.bfcsession"));
    QFile oversized(oversizedPath);
    failures += !require(oversized.open(QIODevice::WriteOnly)
                         && oversized.resize(2 * 1024 * 1024 + 1),
                         "oversized session fixture should be created");
    oversized.close();
    failures += !require(!bincompare::loadWorkflowSession(oversizedPath, &loadedWorkflow, &error)
                         && error.contains(QString::fromUtf8("安全上限")),
                         "oversized workflow session should be rejected before readAll");

    // v9.2.0 Batch 3: Flat v1 backward compatibility + multi-level session folder tree & rule inheritance
    const QString legacyFlatPath = directory.filePath(QStringLiteral("legacy-flat-v1.bfcsession"));
    const QByteArray legacyFlatJson(
        "{\n"
        "  \"format\": \"CompareWorkflowSession\",\n"
        "  \"version\": 1,\n"
        "  \"sessionId\": \"legacy-1\",\n"
        "  \"workflowId\": \"folder\",\n"
        "  \"title\": \"Legacy Flat Folder Session\",\n"
        "  \"state\": {\n"
        "    \"folderLeftPath\": \"C:/L\",\n"
        "    \"folderRightPath\": \"C:/R\",\n"
        "    \"folderIncludePatterns\": \"\",\n"
        "    \"folderExcludePatterns\": \"\",\n"
        "    \"folderExactContent\": false,\n"
        "    \"folderCompareModifiedTime\": true,\n"
        "    \"folderModifiedTimeTolerance\": 2\n"
        "  },\n"
        "  \"locked\": false\n"
        "}\n");
    failures += !require(writeFile(legacyFlatPath, legacyFlatJson),
                         "legacy flat v1 session fixture should be written");
    bincompare::WorkflowSession loadedLegacy;
    failures += !require(bincompare::loadWorkflowSession(legacyFlatPath, &loadedLegacy, &error),
                         "legacy flat v1 session without inheritance keys should load cleanly");
    failures += !require(loadedLegacy.inheritFolderRules && loadedLegacy.overriddenRuleKeys.isEmpty(),
                         "legacy flat v1 session should default to inheritFolderRules=true and empty overrides");

    bincompare::WorkflowSession customInherit = loadedLegacy;
    customInherit.inheritFolderRules = false;
    customInherit.overriddenRuleKeys = {QStringLiteral("folderExcludePatterns"), QStringLiteral("folderExactContent")};
    const QString customInheritPath = directory.filePath(QStringLiteral("custom-inherit.bfcsession"));
    failures += !require(bincompare::saveWorkflowSession(customInheritPath, customInherit, &error),
                         "session with custom inheritance fields should save");
    bincompare::WorkflowSession loadedCustomInherit;
    failures += !require(bincompare::loadWorkflowSession(customInheritPath, &loadedCustomInherit, &error)
                         && !loadedCustomInherit.inheritFolderRules
                         && loadedCustomInherit.overriddenRuleKeys.size() == 2,
                         "custom inheritance fields should round trip");

    settingsstore::setPortableConfigPath(directory.filePath(QStringLiteral("session-tree.ini")));
    settingsstore::invalidateCache();
    failures += !require(sessionfoldertree::createFolder(QStringLiteral("Projects/Backend/API"), &error),
                         "multi-level session folder creation should succeed");
    failures += !require(sessionfoldertree::createFolder(QStringLiteral("Archive"), &error),
                         "root archive folder creation should succeed");
    const QStringList initFolders = sessionfoldertree::allFolders({});
    failures += !require(initFolders.contains(QStringLiteral("Projects"))
                         && initFolders.contains(QStringLiteral("Projects/Backend"))
                         && initFolders.contains(QStringLiteral("Projects/Backend/API")),
                         "ancestor folders should be materialized in tree");

    sessionfoldertree::FolderRuleConfig rootRule;
    rootRule.excludePatterns = QStringLiteral("*.log;*.tmp");
    rootRule.ignoreCase = true;
    rootRule.ignoreWhitespace = true;
    sessionfoldertree::writeOwnFolderRules(QStringLiteral("Projects"), rootRule);

    sessionfoldertree::FolderRuleConfig backendRule;
    backendRule.includePatterns = QStringLiteral("*.cpp;*.h");
    backendRule.ignoreCase = false; // overrides parent Projects ignoreCase=true
    sessionfoldertree::writeOwnFolderRules(QStringLiteral("Projects/Backend"), backendRule);

    QStringList contributors;
    const QJsonObject effFolder = sessionfoldertree::effectiveWorkflowRules(
        QStringLiteral("Projects/Backend/API"), QStringLiteral("folder"), &contributors);
    failures += !require(effFolder.value(QStringLiteral("folderExcludePatterns")).toString() == QStringLiteral("*.log;*.tmp")
                         && effFolder.value(QStringLiteral("folderIncludePatterns")).toString() == QStringLiteral("*.cpp;*.h")
                         && effFolder.value(QStringLiteral("folderCompareRules")).toBool()
                         && effFolder.value(QStringLiteral("folderRulesIgnoreWs")).toBool()
                         && !effFolder.value(QStringLiteral("folderRulesIgnoreCase")).toBool()
                         && contributors.size() == 2,
                         "child folder should inherit parent rules and override conflicting keys");

    int appliedCount = 0;
    const QJsonObject resolvedState = sessionfoldertree::applyInheritedRules(
        QStringLiteral("folder"), loadedLegacy.state, QStringLiteral("Projects/Backend/API"),
        true, {}, &appliedCount);
    failures += !require(appliedCount >= 4
                         && resolvedState.value(QStringLiteral("folderLeftPath")).toString() == QStringLiteral("C:/L")
                         && resolvedState.value(QStringLiteral("folderExcludePatterns")).toString() == QStringLiteral("*.log;*.tmp")
                         && resolvedState.value(QStringLiteral("folderIncludePatterns")).toString() == QStringLiteral("*.cpp;*.h"),
                         "applyInheritedRules should overlay inherited rules without touching paths");

    const QJsonObject overriddenState = sessionfoldertree::applyInheritedRules(
        QStringLiteral("folder"), loadedLegacy.state, QStringLiteral("Projects/Backend/API"),
        true, {QStringLiteral("folderExcludePatterns")});
    failures += !require(overriddenState.value(QStringLiteral("folderExcludePatterns")).toString().isEmpty()
                         && overriddenState.value(QStringLiteral("folderIncludePatterns")).toString() == QStringLiteral("*.cpp;*.h"),
                         "overriddenRuleKeys should protect session-specific values from parent overwrite");

    const QJsonObject disabledInheritState = sessionfoldertree::applyInheritedRules(
        QStringLiteral("folder"), loadedLegacy.state, QStringLiteral("Projects/Backend/API"),
        false, {});
    failures += !require(disabledInheritState == loadedLegacy.state,
                         "inheritFolderRules=false should leave session state unchanged");

    settingsstore::writeSavedSessionFolder(legacyFlatPath, QStringLiteral("Projects/Backend/API"));
    failures += !require(!sessionfoldertree::renameOrMoveFolder(
                             QStringLiteral("Projects"), QStringLiteral("Projects/Backend"),
                             {legacyFlatPath}, &error),
                         "moving folder into its own descendant must be rejected");
    failures += !require(sessionfoldertree::renameOrMoveFolder(
                             QStringLiteral("Projects/Backend"), QStringLiteral("Archive/Backend"),
                             {legacyFlatPath}, &error),
                         "moving subtree folder to Archive/Backend should succeed");
    failures += !require(settingsstore::readSavedSessionFolder(legacyFlatPath) == QStringLiteral("Archive/Backend/API"),
                         "session inside moved subtree should migrate to new folder path");
    const QJsonObject movedRules = sessionfoldertree::effectiveWorkflowRules(
        QStringLiteral("Archive/Backend/API"), QStringLiteral("folder"));
    failures += !require(movedRules.value(QStringLiteral("folderIncludePatterns")).toString() == QStringLiteral("*.cpp;*.h")
                         && !movedRules.contains(QStringLiteral("folderExcludePatterns")),
                         "moved subtree should keep its own rules and stop inheriting old parent rules");

    // Regression (v9.2.0 P1-4): renameOrMoveFolder must reject collision with existing folder & preserve its rules
    failures += !require(sessionfoldertree::createFolder(QStringLiteral("ConflictTarget"), &error),
                         "create existing destination folder for collision test");
    sessionfoldertree::FolderRuleConfig targetCfg;
    targetCfg.excludePatterns = QStringLiteral("*.keep");
    sessionfoldertree::writeOwnFolderRules(QStringLiteral("ConflictTarget"), targetCfg);
    failures += !require(!sessionfoldertree::renameOrMoveFolder(
                             QStringLiteral("Archive/Backend"), QStringLiteral("ConflictTarget"),
                             {legacyFlatPath}, &error),
                         "renaming/moving folder onto existing destination folder must fail instead of overwriting rules");
    const QJsonObject preservedTarget = sessionfoldertree::effectiveWorkflowRules(
        QStringLiteral("ConflictTarget"), QStringLiteral("folder"));
    failures += !require(preservedTarget.value(QStringLiteral("folderExcludePatterns")).toString() == QStringLiteral("*.keep"),
                         "failed collision rename must leave destination folder rules intact");

    failures += !require(sessionfoldertree::deleteFolder(
                             QStringLiteral("Archive/Backend"), {legacyFlatPath}, true, &error),
                         "deleting folder should succeed");
    failures += !require(settingsstore::readSavedSessionFolder(legacyFlatPath) == QStringLiteral("Archive"),
                         "deleting folder should reparent child sessions to parent folder");

    if (failures == 0) {
        std::cout << "All compare session tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
