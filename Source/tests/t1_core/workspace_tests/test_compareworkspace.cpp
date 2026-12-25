#include "compareworkspace.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
    const QString path = directory.filePath(QStringLiteral("roundtrip.bfcworkspace"));
    bincompare::CompareWorkspace original;
    original.windowX = -120;
    original.windowY = 85;
    original.windowWidth = 1440;
    original.windowHeight = 900;
    original.maximized = true;
    original.activeSessionId = QStringLiteral("text-2");

    bincompare::WorkspaceEntry binary;
    binary.sessionId = QStringLiteral("binary-1");
    binary.workflowId = QStringLiteral("binary");
    binary.title = QString::fromUtf8("二进制比较");
    binary.state.insert(QStringLiteral("binaryLeftPath"),
                        QString::fromUtf8("C:/数据/左.bin"));
    binary.state.insert(QStringLiteral("binaryBookmarks"),
                        QJsonArray{QStringLiteral("10"), QStringLiteral("900")});
    original.entries.append(binary);

    bincompare::WorkspaceEntry textEntry;
    textEntry.sessionId = QStringLiteral("text-1");
    textEntry.workflowId = QStringLiteral("text");
    textEntry.title = QString::fromUtf8("文本比较");
    textEntry.state.insert(QStringLiteral("textIgnoreCase"), true);
    textEntry.state.insert(QStringLiteral("textMaxDifferences"), 5000);
    textEntry.locked = true;
    original.entries.append(textEntry);

    bincompare::WorkspaceEntry secondTextEntry = textEntry;
    secondTextEntry.sessionId = QStringLiteral("text-2");
    secondTextEntry.title = QString::fromUtf8("文本比较 (2)");
    secondTextEntry.state.insert(QStringLiteral("textMaxDifferences"), 9000);
    original.entries.append(secondTextEntry);

    QString error;
    failures += !require(bincompare::saveCompareWorkspace(path, original, &error),
                         "workspace should save atomically");
    bincompare::CompareWorkspace loaded;
    failures += !require(bincompare::loadCompareWorkspace(path, &loaded, &error),
                         "saved workspace should load");
    failures += !require(loaded.windowX == -120 && loaded.windowY == 85
                         && loaded.windowWidth == 1440 && loaded.windowHeight == 900
                         && loaded.maximized,
                         "window state should round trip");
    failures += !require(loaded.activeSessionId == QStringLiteral("text-2")
                         && loaded.entries.size() == 3
                         && loaded.entries.at(1).sessionId == QStringLiteral("text-1")
                         && loaded.entries.at(2).sessionId == QStringLiteral("text-2")
                         && loaded.entries.at(1).workflowId == QStringLiteral("text")
                         && loaded.entries.at(2).workflowId == QStringLiteral("text")
                         && loaded.entries.at(1).locked
                         && loaded.entries.at(2).locked,
                         "ordered duplicate workflows, locks and active session should round trip");
    failures += !require(loaded.entries.at(0).state.value(
                              QStringLiteral("binaryLeftPath")).toString()
                              == QString::fromUtf8("C:/数据/左.bin"),
                         "unicode page state should round trip");
    QFile savedFile(path);
    failures += !require(savedFile.open(QIODevice::ReadOnly),
                         "saved workspace should be readable for schema audit");
    const QJsonObject savedRoot = QJsonDocument::fromJson(savedFile.readAll()).object();
    failures += !require(savedRoot.value(QStringLiteral("version")).toInt() == 3
                         && savedRoot.value(QStringLiteral("activeSessionId")).toString()
                                == QStringLiteral("text-2")
                          && !savedRoot.contains(QStringLiteral("darkTheme"))
                          && savedRoot.value(QStringLiteral("workflows")).toArray()
                                .at(1).toObject().value(QStringLiteral("locked")).toBool(),
                         "new workspaces should use schema version 3, locks and activeSessionId");

    QJsonObject version2Root = savedRoot;
    version2Root.insert(QStringLiteral("version"), 2);
    QJsonArray version2Entries;
    for (const QJsonValue& value : savedRoot.value(
             QStringLiteral("workflows")).toArray()) {
        QJsonObject entry = value.toObject();
        entry.remove(QStringLiteral("locked"));
        version2Entries.append(entry);
    }
    version2Root.insert(QStringLiteral("workflows"), version2Entries);
    const QString version2Path = directory.filePath(
        QStringLiteral("rejected-v2.bfcworkspace"));
    failures += !require(writeFile(version2Path,
                                   QJsonDocument(version2Root).toJson()),
                         "version 2 fixture should be written");
    failures += !require(!bincompare::loadCompareWorkspace(
                             version2Path, &loaded, &error)
                         && error.contains(QString::fromUtf8("不支持")),
                         "removed version 2 workspace should be rejected");

    const QByteArray preserved("preserved workspace");
    const QString preservedPath = directory.filePath(QStringLiteral("preserved.bfcworkspace"));
    failures += !require(writeFile(preservedPath, preserved),
                         "existing workspace fixture should be written");
    original.entries[1].workflowId = QStringLiteral("unknown");
    failures += !require(!bincompare::saveCompareWorkspace(preservedPath, original, &error),
                         "invalid workspace should be rejected before writing");
    QFile preservedFile(preservedPath);
    failures += !require(preservedFile.open(QIODevice::ReadOnly)
                         && preservedFile.readAll() == preserved,
                         "failed save should preserve the original workspace file");
    original.entries[1].workflowId = QStringLiteral("text");

    original.entries[2].sessionId = QStringLiteral("text-1");
    failures += !require(!bincompare::validateCompareWorkspace(original, &error),
                         "duplicate session identifiers should be rejected");
    original.entries[2].sessionId = QStringLiteral("text-2");
    original.entries[2].sessionId = QStringLiteral("workbench");
    failures += !require(!bincompare::validateCompareWorkspace(original, &error),
                         "reserved workbench identifier should be rejected");
    original.entries[2].sessionId = QStringLiteral("text-2");
    original.activeSessionId = QStringLiteral("missing-session");
    failures += !require(!bincompare::validateCompareWorkspace(original, &error),
                         "unknown active session should be rejected");
    original.activeSessionId = QStringLiteral("text-2");

    bincompare::CompareWorkspace emptyWorkspace;
    const QString emptyPath = directory.filePath(QStringLiteral("empty.bfcworkspace"));
    failures += !require(bincompare::saveCompareWorkspace(
                             emptyPath, emptyWorkspace, &error)
                         && bincompare::loadCompareWorkspace(emptyPath, &loaded, &error)
                         && loaded.entries.isEmpty()
                         && loaded.activeSessionId == QStringLiteral("workbench"),
                         "an empty workbench should round trip in version 3");

    QJsonObject legacyWindow;
    legacyWindow.insert(QStringLiteral("x"), 10);
    legacyWindow.insert(QStringLiteral("y"), 20);
    legacyWindow.insert(QStringLiteral("width"), 1200);
    legacyWindow.insert(QStringLiteral("height"), 700);
    legacyWindow.insert(QStringLiteral("maximized"), false);
    QJsonObject legacyBinary;
    legacyBinary.insert(QStringLiteral("workflowId"), QStringLiteral("binary"));
    legacyBinary.insert(QStringLiteral("title"), QString::fromUtf8("二进制比较"));
    legacyBinary.insert(QStringLiteral("state"), QJsonObject());
    QJsonObject legacyText;
    legacyText.insert(QStringLiteral("workflowId"), QStringLiteral("text"));
    legacyText.insert(QStringLiteral("title"), QString::fromUtf8("文本比较"));
    legacyText.insert(QStringLiteral("state"), QJsonObject());
    QJsonObject legacyRoot;
    legacyRoot.insert(QStringLiteral("format"),
                      QStringLiteral("BinaryFileComparerWorkspace"));
    legacyRoot.insert(QStringLiteral("version"), 1);
    legacyRoot.insert(QStringLiteral("window"), legacyWindow);
    legacyRoot.insert(QStringLiteral("darkTheme"), false);
    legacyRoot.insert(QStringLiteral("activeWorkflowId"), QStringLiteral("text"));
    legacyRoot.insert(QStringLiteral("workflows"), QJsonArray{legacyBinary, legacyText});
    const QString v1Path = directory.filePath(QStringLiteral("rejected-v1.bfcworkspace"));
    failures += !require(writeFile(v1Path, QJsonDocument(legacyRoot).toJson()),
                         "version 1 fixture should be written");
    error.clear();
    failures += !require(!bincompare::loadCompareWorkspace(v1Path, &loaded, &error)
                         && error.contains(QString::fromUtf8("不支持")),
                         "removed version 1 workspace should be rejected");

    QJsonObject missingLockedRoot = savedRoot;
    QJsonArray missingLockedEntries;
    for (const QJsonValue& value : savedRoot.value(QStringLiteral("workflows")).toArray()) {
        QJsonObject entry = value.toObject();
        entry.remove(QStringLiteral("locked"));
        missingLockedEntries.append(entry);
    }
    missingLockedRoot.insert(QStringLiteral("workflows"), missingLockedEntries);
    const QString missingLockedPath = directory.filePath(
        QStringLiteral("v3-missing-locked.bfcworkspace"));
    failures += !require(writeFile(missingLockedPath,
                                   QJsonDocument(missingLockedRoot).toJson()),
                         "v3 missing locked fixture should be written");
    error.clear();
    failures += !require(!bincompare::loadCompareWorkspace(
                             missingLockedPath, &loaded, &error)
                         && error.contains(QString::fromUtf8("缺失")),
                         "v3 workspace entry missing locked should be diagnosed");

    const QString unsupportedPath = directory.filePath(
        QStringLiteral("unsupported.bfcworkspace"));
    failures += !require(writeFile(
                             unsupportedPath,
                             QByteArray("{\"format\":\"BinaryFileComparerWorkspace\",\"version\":4}")),
                         "unsupported workspace fixture should be written");
    failures += !require(!bincompare::loadCompareWorkspace(
                             unsupportedPath, &loaded, &error)
                         && !error.isEmpty(),
                         "unsupported workspace version should be rejected");

    const QString malformedPath = directory.filePath(
        QStringLiteral("malformed.bfcworkspace"));
    failures += !require(writeFile(malformedPath, QByteArray("not json")),
                         "malformed workspace fixture should be written");
    failures += !require(!bincompare::loadCompareWorkspace(
                             malformedPath, &loaded, &error)
                         && !error.isEmpty(),
                         "malformed workspace JSON should be rejected");

    const QString oversizedPath = directory.filePath(
        QStringLiteral("oversized.bfcworkspace"));
    QFile oversized(oversizedPath);
    failures += !require(oversized.open(QIODevice::WriteOnly)
                         && oversized.resize(2 * 1024 * 1024 + 1),
                         "oversized workspace fixture should be created");
    oversized.close();
    failures += !require(!bincompare::loadCompareWorkspace(
                             oversizedPath, &loaded, &error)
                         && error.contains(QString::fromUtf8("安全上限")),
                         "oversized workspace should be rejected before readAll");

    // Modern epoch-ms timestamps (> 1e12, e.g. year 2026) and >1 TiB sizes must round-trip cleanly,
    // while values beyond IEEE-754 max safe integer (2^53 - 1) remain rejected.
    bincompare::CompareWorkspace modernTsWorkspace;
    bincompare::WorkspaceEntry folderEntry;
    folderEntry.sessionId = QStringLiteral("folder-adv-1");
    folderEntry.workflowId = QStringLiteral("folder");
    folderEntry.title = QString::fromUtf8("高级过滤文件夹");
    folderEntry.state.insert(QStringLiteral("folderMinModifiedMs"), static_cast<qint64>(1798179420000ll));
    folderEntry.state.insert(QStringLiteral("folderMaxFileSizeBytes"), static_cast<qint64>(2ll * 1024 * 1024 * 1024 * 1024));
    modernTsWorkspace.entries.append(folderEntry);
    modernTsWorkspace.activeSessionId = folderEntry.sessionId;
    const QString modernPath = directory.filePath(QStringLiteral("modern-ts.bfcworkspace"));
    error.clear();
    failures += !require(bincompare::saveCompareWorkspace(modernPath, modernTsWorkspace, &error)
                         && bincompare::loadCompareWorkspace(modernPath, &loaded, &error)
                         && loaded.entries.size() == 1
                         && loaded.entries.first().state.value(QStringLiteral("folderMinModifiedMs")).toInteger()
                             == 1798179420000ll,
                         "workspace should round-trip modern epoch-ms timestamps (>1e12) and >1 TiB sizes");

    folderEntry.state.insert(QStringLiteral("folderMinModifiedMs"), 1.0e18);
    modernTsWorkspace.entries[0] = folderEntry;
    error.clear();
    failures += !require(!bincompare::validateCompareWorkspace(modernTsWorkspace, &error)
                         && !error.isEmpty(),
                         "workspace should reject numeric state values exceeding IEEE-754 max safe integer");

    if (failures == 0) {
        std::cout << "All compare workspace tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
