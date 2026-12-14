#include "comparesession.h"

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

    if (failures == 0) {
        std::cout << "All compare session tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
