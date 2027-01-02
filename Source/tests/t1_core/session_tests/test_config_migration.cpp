#include "comparesession.h"
#include "compareworkspace.h"
#include "sessionfoldertree.h"
#include "settingsstore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

namespace {

QString fixturePath(const QString& name)
{
    return QDir(QString::fromUtf8(BFC_MIGRATION_FIXTURES_DIR)).filePath(name);
}

QString copyFixtureToTemp(const QString& name, const QTemporaryDir& dir)
{
    const QString src = fixturePath(name);
    const QString dst = dir.filePath(name);
    if (QFile::exists(dst)) {
        QFile::remove(dst);
    }
    return QFile::copy(src, dst) ? dst : QString();
}

} // namespace

class ConfigMigrationTests final : public QObject {
    Q_OBJECT

private slots:
    void frozenV801SessionsAndIniMigrateLosslessly();
    void frozenV900SessionsAndIniMigrateLosslessly();
    void frozenV910WorkspaceAndIniMigrateLosslessly();
    void corruptFixturesFailSafelyWithoutCorruption();
};

void ConfigMigrationTests::frozenV801SessionsAndIniMigrateLosslessly()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QString err;

    // 1. v8.0.1 flat folder session (pre-tree, pre-inheritance fields)
    bincompare::WorkflowSession folderSess;
    QVERIFY2(bincompare::loadWorkflowSession(fixturePath(QStringLiteral("v8_0_1_folder.bfcsession")),
                                             &folderSess, &err),
             qPrintable(err));
    QCOMPARE(folderSess.sessionId, QStringLiteral("v801-folder-legacy-1"));
    QCOMPARE(folderSess.workflowId, QStringLiteral("folder"));
    QCOMPARE(folderSess.title, QString::fromUtf8("v8.0.1 项目目录对比"));
    QVERIFY(!folderSess.locked);
    QVERIFY(folderSess.inheritFolderRules);
    QVERIFY(folderSess.overriddenRuleKeys.isEmpty());
    QCOMPARE(folderSess.state.value(QStringLiteral("folderIncludePatterns")).toString(),
             QStringLiteral("*.cpp;*.h"));
    QCOMPARE(folderSess.state.value(QStringLiteral("folderExcludePatterns")).toString(),
             QStringLiteral("*.obj;*.pdb"));
    QCOMPARE(folderSess.state.value(QStringLiteral("folderExactContent")).toBool(), true);
    QCOMPARE(folderSess.state.value(QStringLiteral("folderModifiedTimeTolerance")).toInt(), 2);

    const QString reSavedFolder = temp.filePath(QStringLiteral("resaved_v8_folder.bfcsession"));
    QVERIFY2(bincompare::saveWorkflowSession(reSavedFolder, folderSess, &err), qPrintable(err));
    bincompare::WorkflowSession reloadedFolder;
    QVERIFY2(bincompare::loadWorkflowSession(reSavedFolder, &reloadedFolder, &err), qPrintable(err));
    QCOMPARE(reloadedFolder.state, folderSess.state);
    QCOMPARE(reloadedFolder.inheritFolderRules, true);

    // 2. v8.0.1 binary session with 64-bit offsets & bookmarks
    bincompare::WorkflowSession binSess;
    QVERIFY2(bincompare::loadWorkflowSession(fixturePath(QStringLiteral("v8_0_1_binary.bfcsession")),
                                             &binSess, &err),
             qPrintable(err));
    QCOMPARE(binSess.workflowId, QStringLiteral("binary"));
    QVERIFY(binSess.locked);
    QCOMPARE(binSess.state.value(QStringLiteral("binaryStartOffsetA")).toString(),
             QStringLiteral("18446744073709551605"));
    QCOMPARE(binSess.state.value(QStringLiteral("binaryStartOffsetB")).toString(),
             QStringLiteral("987654321012345678"));
    QCOMPARE(binSess.state.value(QStringLiteral("binaryCompareLength")).toString(),
             QStringLiteral("107374182400"));
    QCOMPARE(binSess.state.value(QStringLiteral("binaryBookmarks")).toArray().size(), 3);

    // 3. v8.0.1 portable Compare.ini (legacy "default" folder migration + hex/format/theme prefs)
    const QString iniPath = copyFixtureToTemp(QStringLiteral("v8_0_1_Compare.ini"), temp);
    QVERIFY(!iniPath.isEmpty());
    settingsstore::setPortableConfigPath(iniPath);
    settingsstore::invalidateCache();

    QCOMPARE(settingsstore::readLanguage(), QStringLiteral("zh_CN"));
    QCOMPARE(settingsstore::readSingleInstance(), true);
    QCOMPARE(settingsstore::readCachedValue(QString::fromLatin1(settingsstore::kThemeMode)).toString(),
             QStringLiteral("dark"));
    QCOMPARE(settingsstore::readCachedValue(QString::fromLatin1(settingsstore::kAccentMode)).toString(),
             QStringLiteral("graphite"));
    QCOMPARE(settingsstore::readCachedValue(QString::fromLatin1(settingsstore::kClassicMenu)).toBool(), true);
    QCOMPARE(settingsstore::readCachedValue(QString::fromLatin1(settingsstore::kMonoFontFamily)).toString(),
             QStringLiteral("Consolas"));
    QCOMPARE(settingsstore::readCachedValue(QString::fromLatin1(settingsstore::kMonoFontSize)).toInt(), 11);

    const settingsstore::BinaryHexPreferences hex = settingsstore::readBinaryHexPreferences();
    QCOMPARE(hex.fontSize, 12);
    QCOMPARE(hex.bytesPerLine, 32);
    QCOMPARE(hex.showAsciiColumn, false);
    QCOMPARE(settingsstore::readFormatEnabled(QStringLiteral("c_cpp"), false), true);
    QCOMPARE(settingsstore::readFormatEnabled(QStringLiteral("xml_html"), true), false);

    const QStringList savedPaths = settingsstore::readSavedSessionPaths(10);
    QCOMPARE(savedPaths.size(), 2);
    QCOMPARE(settingsstore::readSavedSessionFolder(QStringLiteral("C:/Sessions/v8_folder.bfcsession")),
             QStringLiteral("LegacyProjects"));
    // Legacy "default" folder token migrates cleanly to root (empty string)
    QCOMPARE(settingsstore::readSavedSessionFolder(QStringLiteral("C:/Sessions/v8_default.bfcsession")),
             QString());
    QCOMPARE(settingsstore::readSavedSessionPinned(QStringLiteral("C:/Sessions/v8_folder.bfcsession")), true);

    // Writing a new v9.2 session tree folder must preserve all existing v8.0.1 settings intact
    QVERIFY2(sessionfoldertree::createFolder(QStringLiteral("LegacyProjects/Sub"), &err), qPrintable(err));
    settingsstore::invalidateCache();
    QCOMPARE(settingsstore::readLanguage(), QStringLiteral("zh_CN"));
    QCOMPARE(settingsstore::readBinaryHexPreferences().bytesPerLine, 32);
    QCOMPARE(settingsstore::readSavedSessionFolder(QStringLiteral("C:/Sessions/v8_folder.bfcsession")),
             QStringLiteral("LegacyProjects"));
    const QStringList folders = sessionfoldertree::allFolders(savedPaths);
    QVERIFY(folders.contains(QStringLiteral("LegacyProjects")));
    QVERIFY(folders.contains(QStringLiteral("LegacyProjects/Sub")));
}

void ConfigMigrationTests::frozenV900SessionsAndIniMigrateLosslessly()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QString err;

    // 1. v9.0.0 text session (importance regex + replacement rules + minimap)
    bincompare::WorkflowSession textSess;
    QVERIFY2(bincompare::loadWorkflowSession(fixturePath(QStringLiteral("v9_0_0_text.bfcsession")),
                                             &textSess, &err),
             qPrintable(err));
    QCOMPARE(textSess.workflowId, QStringLiteral("text"));
    QCOMPARE(textSess.state.value(QStringLiteral("textIgnoreCase")).toBool(), true);
    QCOMPARE(textSess.state.value(QStringLiteral("textReplacementRules")).toString(),
             QStringLiteral("prod=>stage"));
    QCOMPARE(textSess.state.value(QStringLiteral("textDetectMovedBlocks")).toBool(), true);
    QCOMPARE(textSess.state.value(QStringLiteral("textShowMinimap")).toBool(), true);
    QVERIFY(textSess.inheritFolderRules);

    // 2. v9.0.0 table session (pre-v9.2 relative tolerance / hidden columns / column order)
    bincompare::WorkflowSession tableSess;
    QVERIFY2(bincompare::loadWorkflowSession(fixturePath(QStringLiteral("v9_0_0_table.bfcsession")),
                                             &tableSess, &err),
             qPrintable(err));
    QCOMPARE(tableSess.workflowId, QStringLiteral("table"));
    QCOMPARE(tableSess.state.value(QStringLiteral("tableNumericTolerance")).toDouble(), 0.005);
    QCOMPARE(tableSess.state.value(QStringLiteral("tableColumnMapping")).toString(),
             QStringLiteral("amount=total_amount"));
    QCOMPARE(tableSess.state.value(QStringLiteral("tableColumnRules")).toString(),
             QStringLiteral("3:number:0.01"));
    QVERIFY(!tableSess.state.contains(QStringLiteral("tableNumericRelativeTolerance")));

    // 3. v9.0.0 Compare.ini (en_US, custom palette, custom shortcut, nested folder)
    const QString iniPath = copyFixtureToTemp(QStringLiteral("v9_0_0_Compare.ini"), temp);
    QVERIFY(!iniPath.isEmpty());
    settingsstore::setPortableConfigPath(iniPath);
    settingsstore::invalidateCache();

    QCOMPARE(settingsstore::readLanguage(), QStringLiteral("en_US"));
    QCOMPARE(settingsstore::readSingleInstance(), false);
    QCOMPARE(settingsstore::readCachedValue(QStringLiteral("diffPalette/different")).toString(),
             QStringLiteral("#E11D48"));
    QCOMPARE(settingsstore::readCachedValue(QStringLiteral("shortcuts/recompare")).toString(),
             QStringLiteral("Ctrl+R"));
    QCOMPARE(settingsstore::readSavedSessionFolder(QStringLiteral("C:/Sessions/v90_text.bfcsession")),
             QStringLiteral("Work/Daily"));
    QCOMPARE(settingsstore::readSavedSessionPinned(QStringLiteral("C:/Sessions/v90_text.bfcsession")), true);
    const QStringList allFolders = sessionfoldertree::allFolders(settingsstore::readSavedSessionPaths(10));
    QVERIFY(allFolders.contains(QStringLiteral("Work")));
    QVERIFY(allFolders.contains(QStringLiteral("Work/Daily")));
}

void ConfigMigrationTests::frozenV910WorkspaceAndIniMigrateLosslessly()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QString err;

    // 1. v9.1.0 multi-tab workspace
    bincompare::CompareWorkspace ws;
    QVERIFY2(bincompare::loadCompareWorkspace(fixturePath(QStringLiteral("v9_1_0_workspace.bfcworkspace")),
                                              &ws, &err),
             qPrintable(err));
    QCOMPARE(ws.windowWidth, 1360);
    QCOMPARE(ws.windowHeight, 840);
    QCOMPARE(ws.activeSessionId, QStringLiteral("v910-ws-text"));
    QCOMPARE(ws.entries.size(), 3);
    QCOMPARE(ws.entries.at(0).workflowId, QStringLiteral("folder"));
    QCOMPARE(ws.entries.at(1).workflowId, QStringLiteral("text"));
    QVERIFY(ws.entries.at(1).locked);
    QCOMPARE(ws.entries.at(2).workflowId, QStringLiteral("table"));

    const QString reSavedWs = temp.filePath(QStringLiteral("resaved_v910.bfcworkspace"));
    QVERIFY2(bincompare::saveCompareWorkspace(reSavedWs, ws, &err), qPrintable(err));
    bincompare::CompareWorkspace reloadedWs;
    QVERIFY2(bincompare::loadCompareWorkspace(reSavedWs, &reloadedWs, &err), qPrintable(err));
    QCOMPARE(reloadedWs.entries.size(), 3);
    QCOMPARE(reloadedWs.activeSessionId, ws.activeSessionId);

    // 2. v9.1.0 Compare.ini
    const QString iniPath = copyFixtureToTemp(QStringLiteral("v9_1_0_Compare.ini"), temp);
    QVERIFY(!iniPath.isEmpty());
    settingsstore::setPortableConfigPath(iniPath);
    settingsstore::invalidateCache();

    QCOMPARE(settingsstore::readLanguage(), QStringLiteral("zh_CN"));
    QCOMPARE(settingsstore::readCleanExitFlag(), true);
    QCOMPARE(settingsstore::readCachedValue(QString::fromLatin1(settingsstore::kFolderInlinePreview)).toBool(), true);
    QCOMPARE(settingsstore::readCachedValue(QString::fromLatin1(settingsstore::kMonoFontFamily)).toString(),
             QStringLiteral("Cascadia Mono"));
    QCOMPARE(settingsstore::readSavedSessionFolder(QStringLiteral("C:/Sessions/v91_table.bfcsession")),
             QStringLiteral("Release/v9.1/QA"));
    QCOMPARE(settingsstore::readSavedSessionPinned(QStringLiteral("C:/Sessions/v91_table.bfcsession")), false);
}

void ConfigMigrationTests::corruptFixturesFailSafelyWithoutCorruption()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString badPath = temp.filePath(QStringLiteral("corrupt.bfcsession"));
    const QByteArray raw("{ truncated json");
    {
        QFile f(badPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(raw), raw.size());
    }
    bincompare::WorkflowSession sess;
    QString err;
    QVERIFY(!bincompare::loadWorkflowSession(badPath, &sess, &err));
    QVERIFY(!err.isEmpty());
    QFile check(badPath);
    QVERIFY(check.open(QIODevice::ReadOnly));
    QCOMPARE(check.readAll(), raw);
}

QTEST_GUILESS_MAIN(ConfigMigrationTests)
#include "test_config_migration.moc"
