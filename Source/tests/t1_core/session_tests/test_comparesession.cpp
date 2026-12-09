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
    const QString path = directory.filePath(QStringLiteral("roundtrip.bfcsession"));
    bincompare::CompareSession original;
    failures += !require(original.blockSizeMb == 64,
                         "new sessions should use the measured 64 MiB default buffer");
    failures += !require(!original.stopAtMaxDifferences,
                         "new sessions should scan the full range by default");
    original.leftPath = QString::fromUtf8("C:/数据/左.bin");
    original.rightPath = QString::fromUtf8("D:/数据/右.bin");
    original.startOffsetA = (std::numeric_limits<quint64>::max)() - 10;
    original.startOffsetB = 987654321012345678ull;
    original.compareLength = 100ull * 1024ull * 1024ull * 1024ull;
    original.lineBytes = 32;
    original.blockSizeMb = 256;
    original.maxDifferences = 5000;
    original.showAllDifferences = false;
    original.stopAtMaxDifferences = true;
    original.bookmarks << 900 << 100 << 900 << 500;

    QString error;
    failures += !require(bincompare::saveCompareSession(path, original, &error),
                         "session should save atomically");

    bincompare::CompareSession loaded;
    failures += !require(bincompare::loadCompareSession(path, &loaded, &error),
                         "saved session should load");
    failures += !require(loaded.leftPath == original.leftPath
                         && loaded.rightPath == original.rightPath,
                         "unicode paths should round trip");
    failures += !require(loaded.startOffsetA == original.startOffsetA
                         && loaded.startOffsetB == original.startOffsetB
                         && loaded.compareLength == original.compareLength,
                         "64-bit values should round trip without JSON precision loss");
    failures += !require(loaded.lineBytes == 32 && loaded.blockSizeMb == 256
                         && loaded.maxDifferences == 5000
                         && !loaded.showAllDifferences && loaded.stopAtMaxDifferences,
                         "comparison settings should round trip");
    failures += !require(loaded.bookmarks == (QVector<quint64>() << 100 << 500 << 900),
                         "bookmarks should load sorted and deduplicated");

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
                                   QByteArray("{\"format\":\"BinaryFileComparerSession\",\"version\":2}")),
                         "unsupported session fixture should be written");
    failures += !require(!bincompare::loadCompareSession(unsupportedPath, &loaded, &error)
                         && !error.isEmpty(),
                         "unsupported session version should be rejected");

    failures += !require(!bincompare::loadWorkflowSession(
                             unsupportedPath, &loadedWorkflow, &error)
                         && error.contains(QString::fromUtf8("不支持")),
                         "legacy binary file should not be misread as workflow session");

    const QString malformedPath = directory.filePath(QStringLiteral("malformed.bfcsession"));
    failures += !require(writeFile(malformedPath, QByteArray("not json")),
                         "malformed session fixture should be written");
    failures += !require(!bincompare::loadCompareSession(malformedPath, &loaded, &error)
                         && !error.isEmpty(),
                         "malformed JSON should be rejected");

    const QString oversizedPath = directory.filePath(QStringLiteral("oversized.bfcsession"));
    QFile oversized(oversizedPath);
    failures += !require(oversized.open(QIODevice::WriteOnly)
                         && oversized.resize(1024 * 1024 + 1),
                         "oversized session fixture should be created");
    oversized.close();
    failures += !require(!bincompare::loadCompareSession(oversizedPath, &loaded, &error)
                         && error.contains(QString::fromUtf8("安全上限")),
                         "oversized session should be rejected before readAll");

    if (failures == 0) {
        std::cout << "All compare session tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
