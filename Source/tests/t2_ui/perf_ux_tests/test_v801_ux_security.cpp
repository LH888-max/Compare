#include "apptheme.h"
#include "archivecomparepage.h"
#include "bfc_ui_test_support.h"
#include "binarycomparepage.h"
#include "comparewindow.h"
#include "configbundle.h"
#include "document_extractor.h"
#include "externalconverter.h"
#include "externaltoolconfig.h"
#include "foldercomparepage.h"
#include "foldermergepage.h"
#include "imagecomparepage.h"
#include "pairedresultview.h"
#include "registrycomparepage.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "settingsdialog.h"
#include "settingsstore.h"
#include "singleinstanceipc.h"
#include "tablecomparepage.h"
#include "textcomparepage.h"
#include "textmergepage.h"
#include "workflowux.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFontMetrics>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonObject>
#include <QListWidget>
#include <QProcess>
#include <QScopeGuard>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableView>
#include <QTemporaryDir>
#include <QTreeView>
#include <QtEndian>
#include <QtTest/QtTest>

namespace {

bool writeBytes(const QString& path, const QByteArray& data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(data) == data.size();
}

quint32 crc32Of(const QByteArray& data)
{
    quint32 crc = 0xFFFFFFFFu;
    for (unsigned char b : data) {
        crc ^= b;
        for (int i = 0; i < 8; ++i) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

// Build a valid deflate ZIP whose raw uncompressed payload exceeds 32 MiB, while
// optionally forging a tiny uncompressed_size header field to test streaming cap defense.
QByteArray buildDeflateZipBomb(const QByteArray& entryName, int uncompressedBytes, bool forgeTinyHeader)
{
    const QByteArray raw(uncompressedBytes, 'A');
    const QByteArray zlibWrapped = qCompress(raw, 9);
    // qCompress format: 4-byte big-endian length + 2-byte zlib header + raw deflate + 4-byte adler32
    const QByteArray deflateData = zlibWrapped.mid(6, zlibWrapped.size() - 10);
    const quint32 crc = crc32Of(raw);
    const quint32 compSize = static_cast<quint32>(deflateData.size());
    const quint32 declaredUncomp = forgeTinyHeader ? 64u : static_cast<quint32>(raw.size());

    auto appendU16 = [](QByteArray& out, quint16 v) {
        char buf[2];
        qToLittleEndian(v, buf);
        out.append(buf, 2);
    };
    auto appendU32 = [](QByteArray& out, quint32 v) {
        char buf[4];
        qToLittleEndian(v, buf);
        out.append(buf, 4);
    };

    QByteArray zip;
    // Local file header
    appendU32(zip, 0x04034B50u);
    appendU16(zip, 20);
    appendU16(zip, 0);
    appendU16(zip, 8); // Deflate
    appendU16(zip, 0);
    appendU16(zip, 0);
    appendU32(zip, crc);
    appendU32(zip, compSize);
    appendU32(zip, declaredUncomp);
    appendU16(zip, static_cast<quint16>(entryName.size()));
    appendU16(zip, 0);
    zip.append(entryName);
    zip.append(deflateData);

    const quint32 cdOffset = static_cast<quint32>(zip.size());
    // Central directory header
    appendU32(zip, 0x02014B50u);
    appendU16(zip, 20);
    appendU16(zip, 20);
    appendU16(zip, 0);
    appendU16(zip, 8);
    appendU16(zip, 0);
    appendU16(zip, 0);
    appendU32(zip, crc);
    appendU32(zip, compSize);
    appendU32(zip, declaredUncomp);
    appendU16(zip, static_cast<quint16>(entryName.size()));
    appendU16(zip, 0);
    appendU16(zip, 0);
    appendU16(zip, 0);
    appendU16(zip, 0);
    appendU32(zip, 0);
    appendU32(zip, 0);
    zip.append(entryName);

    const quint32 cdSize = static_cast<quint32>(zip.size()) - cdOffset;
    // End of central directory
    appendU32(zip, 0x06054B50u);
    appendU16(zip, 0);
    appendU16(zip, 0);
    appendU16(zip, 1);
    appendU16(zip, 1);
    appendU32(zip, cdSize);
    appendU32(zip, cdOffset);
    appendU16(zip, 0);
    return zip;
}

void auditCombosInWidget(QWidget* root, const QString& ownerLabel, int* checkedCount)
{
    const QList<QComboBox*> combos = root->findChildren<QComboBox*>();
    for (QComboBox* combo : combos) {
        if (!combo || !combo->isVisible() || combo->count() == 0) continue;
        combo->showPopup();
        QCoreApplication::processEvents();
        QAbstractItemView* view = combo->view();
        QVERIFY2(view != nullptr, qPrintable(ownerLabel + ": combo view null"));
        QWidget* popup = view->window();
        QVERIFY2(popup && popup->isVisible(),
                 qPrintable(QStringLiteral("%1/%2 popup not visible").arg(ownerLabel, combo->objectName())));
        QVERIFY2(popup->width() >= combo->width() - 2,
                 qPrintable(QStringLiteral("%1/%2 popup width %3 < combo width %4")
                                .arg(ownerLabel, combo->objectName())
                                .arg(popup->width())
                                .arg(combo->width())));
        // Popups with <= maxVisibleItems (default 10) must never clip or show a spurious scrollbar
        if (combo->count() <= combo->maxVisibleItems()) {
            const bool vScrollVisible = view->verticalScrollBar() && view->verticalScrollBar()->isVisible();
            QVERIFY2(!vScrollVisible,
                     qPrintable(QStringLiteral("%1/%2 (%3 items) unexpectedly truncated with vertical scrollbar (popupH=%4, vpH=%5)")
                                    .arg(ownerLabel, combo->objectName())
                                    .arg(combo->count())
                                    .arg(popup->height())
                                    .arg(view->viewport()->height())));
        }
        combo->hidePopup();
        QCoreApplication::processEvents();
        if (checkedCount) ++(*checkedCount);
    }
}

void auditRulesDialogCombos(QWidget* page, const QString& label, int* checkedCount)
{
    page->resize(1280, 780);
    page->show();
    QCoreApplication::processEvents();
    auto* dlg = page->findChild<SessionRulesDialog*>();
    QVERIFY2(dlg != nullptr, qPrintable(label + ": SessionRulesDialog missing"));
    dlg->openRules();
    QCoreApplication::processEvents();
    if (auto* tabs = dlg->findChild<QTabWidget*>()) {
        for (int i = 0; i < tabs->count(); ++i) {
            tabs->setCurrentIndex(i);
            QCoreApplication::processEvents();
            auditCombosInWidget(dlg, QStringLiteral("%1/tab%2").arg(label).arg(i), checkedCount);
        }
    } else {
        auditCombosInWidget(dlg, label, checkedCount);
    }
    dlg->close();
    QCoreApplication::processEvents();
    page->close();
}

} // namespace

class V801UxSecurityTests : public QObject {
    Q_OBJECT

private slots:
    void allRulesDialogsComboPopupsSegmentedAndColumns()
    {
        int totalCombosChecked = 0;
        { BinaryComparePage p; auditRulesDialogCombos(&p, QStringLiteral("Binary"), &totalCombosChecked); }
        { FolderComparePage p; auditRulesDialogCombos(&p, QStringLiteral("Folder"), &totalCombosChecked); }
        { FolderMergePage p; auditRulesDialogCombos(&p, QStringLiteral("FolderMerge"), &totalCombosChecked); }
        { TextComparePage p{QString(), QString()}; auditRulesDialogCombos(&p, QStringLiteral("Text"), &totalCombosChecked); }
        { TextMergePage p{QString(), QString(), QString()}; auditRulesDialogCombos(&p, QStringLiteral("TextMerge"), &totalCombosChecked); }
        { TableComparePage p{QString(), QString()}; auditRulesDialogCombos(&p, QStringLiteral("Table"), &totalCombosChecked); }
        { ImageComparePage p{QString(), QString()}; auditRulesDialogCombos(&p, QStringLiteral("Image"), &totalCombosChecked); }
        { ArchiveComparePage p{QString(), QString()}; auditRulesDialogCombos(&p, QStringLiteral("Archive"), &totalCombosChecked); }
        { RegistryComparePage p; auditRulesDialogCombos(&p, QStringLiteral("Registry"), &totalCombosChecked); }

        // Also sweep SettingsDialog across all tabs & check SegmentedGroup focus policy
        {
            SettingsDialog settings;
            settings.show();
            QCoreApplication::processEvents();
            const QList<SegmentedGroup*> segGroups = settings.findChildren<SegmentedGroup*>();
            QVERIFY2(segGroups.size() >= 2,
                     qPrintable(QStringLiteral("Expected >=2 SegmentedGroups in SettingsDialog, got %1")
                                    .arg(segGroups.size())));
            int checkedSegButtons = 0;
            for (SegmentedGroup* sg : segGroups) {
                for (QAbstractButton* btn : sg->buttons()) {
                    QVERIFY2(btn != nullptr, "Null button in SegmentedGroup");
                    QVERIFY2(btn->property("segmentedItem").toBool(), qPrintable(btn->objectName()));
                    QCOMPARE(btn->focusPolicy(), Qt::TabFocus);
                    ++checkedSegButtons;
                }
            }
            QVERIFY2(checkedSegButtons >= 5,
                     qPrintable(QStringLiteral("Expected >=5 SegmentedGroup buttons audited, got %1")
                                    .arg(checkedSegButtons)));
            if (auto* nav = settings.findChild<QListWidget*>()) {
                for (int i = 0; i < nav->count(); ++i) {
                    nav->setCurrentRow(i);
                    QCoreApplication::processEvents();
                    auditCombosInWidget(&settings, QStringLiteral("Settings/page%1").arg(i), &totalCombosChecked);
                }
            } else if (auto* tabs = settings.findChild<QTabWidget*>()) {
                for (int i = 0; i < tabs->count(); ++i) {
                    tabs->setCurrentIndex(i);
                    QCoreApplication::processEvents();
                    auditCombosInWidget(&settings, QStringLiteral("Settings/tab%1").arg(i), &totalCombosChecked);
                }
            } else {
                auditCombosInWidget(&settings, QStringLiteral("Settings"), &totalCombosChecked);
            }
            settings.close();
        }

        // Verify QSS suppresses outer focus border on SegmentedGroup items (both light & dark)
        for (bool dark : {false, true}) {
            const QString qss = apptheme::buildStyleSheet(dark);
            QVERIFY2(qss.contains(QStringLiteral("QPushButton[segmentedItem=\"true\"]:focus:enabled")),
                     "Missing segmentedItem focus border suppression rule in QSS");
            QVERIFY2(qss.contains(QStringLiteral("border: 0; outline: 0;")),
                     "Missing border/outline zeroing for segmentedItem focus rule in QSS");
        }
        QVERIFY2(totalCombosChecked >= 12,
                 qPrintable(QStringLiteral("Expected >=12 QComboBoxes audited, got %1").arg(totalCombosChecked)));

        // Verify FolderMergePage & RegistryComparePage scroll modes, row heights & column widths
        {
            FolderMergePage fm;
            fm.resize(1280, 760);
            fm.show();
            QCoreApplication::processEvents();
            auto* tv = fm.findChild<QTableView*>(QStringLiteral("folderMergeResults"));
            QVERIFY2(tv != nullptr, "FolderMergePage QTableView#folderMergeResults not found");
            QCOMPARE(tv->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
            QCOMPARE(tv->horizontalScrollMode(), QAbstractItemView::ScrollPerPixel);
            QCOMPARE(tv->verticalHeader()->sectionResizeMode(0), QHeaderView::Fixed);
            QVERIFY(tv->columnWidth(1) >= 136);
            QVERIFY(tv->columnWidth(2) >= 96);
            // Detail columns 3..8 are hidden by default to maximize relative-path width,
            // and restore their full widths when shown via View menu.
            QVERIFY(tv->isColumnHidden(6));
            auto* detailAct = fm.findChild<QAction*>(QStringLiteral("folderMergeDetailColumnsAction"));
            QVERIFY(detailAct != nullptr);
            detailAct->setChecked(true);
            QCoreApplication::processEvents();
            QVERIFY(!tv->isColumnHidden(6));
            QVERIFY(tv->columnWidth(6) >= 164);
        }
        {
            RegistryComparePage reg;
            reg.resize(1280, 760);
            reg.show();
            QCoreApplication::processEvents();
            auto* paired = reg.findChild<PairedResultView*>();
            QVERIFY(paired != nullptr);
            QCOMPARE(paired->leftView()->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
            QVERIFY(paired->leftView()->columnWidth(0) >= 80);
            QVERIFY(paired->leftView()->columnWidth(2) >= 136);
            QVERIFY(paired->leftView()->columnWidth(3) >= 240);
            QVERIFY(paired->leftView()->columnWidth(6) >= 132);
        }
    }

    void securityAdversarialSuite()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // 1. External converter sample presets must not contain shell-injection templates
        const QVector<externalconverter::Rule> presets = externalconverter::samplePresets();
        QVERIFY(!presets.isEmpty());
        for (const externalconverter::Rule& r : presets) {
            QVERIFY2(!r.command.contains(QStringLiteral("Get-Content '%s'")), qPrintable(r.command));
            QVERIFY2(!r.command.contains(QStringLiteral("cmd /c type")), qPrintable(r.command));
        }

        // 2. External converter OS command injection defense with hostile filename
        // Filename embeds NTFS-legal single-quote breakout AND double-quote subexpression payload
        // targeting pwned_marker.txt; naive shell interpolation would execute Set-Content and create it.
        const QString markerFile = dir.filePath(QStringLiteral("pwned_marker.txt"));
        const QString hostileFile = dir.filePath(QStringLiteral("evil';$(Set-Content pwned_marker.txt 1);& %.txt"));
        QVERIFY(writeBytes(hostileFile, QByteArrayLiteral("SAFE_PAYLOAD_LINE\n")));
        externalconverter::Rule safeRule;
        safeRule.id = QStringLiteral("adv_test");
        safeRule.name = QStringLiteral("Safe Echo Test");
        safeRule.masks = {QStringLiteral("*.txt")};
        safeRule.enabled = true;
        const QString winPs = QStandardPaths::findExecutable(QStringLiteral("powershell.exe"));
        QString psDir = dir.path();
        psDir.replace(QLatin1Char('\''), QStringLiteral("''"));
        safeRule.command = QStringLiteral("\"%1\" -NoProfile -InputFormat None -Command \"Set-Location -LiteralPath '%2'; Get-Content -LiteralPath $env:COMPARE_INPUT_FILE -Raw\"")
                               .arg(winPs.isEmpty() ? QStringLiteral("powershell.exe") : winPs, psDir);
        QString outText;
        QString err;
        QVERIFY2(externalconverter::runRule(safeRule, hostileFile, &outText, &err), qPrintable(err));
        QVERIFY2(outText.contains(QStringLiteral("SAFE_PAYLOAD_LINE")), qPrintable(outText));
        QVERIFY2(!QFile::exists(markerFile), "Shell injection marker file was unexpectedly created!");

        // 2b. Verify dangerous shell-interpolation templates (%s inside powershell/cmd) are actively rejected
        externalconverter::Rule unsafePsRule = safeRule;
        unsafePsRule.command = QStringLiteral("powershell -NoProfile -Command \"Get-Content '%s'\"");
        QString rejOut;
        QString rejErr;
        QVERIFY2(!externalconverter::runRule(unsafePsRule, hostileFile, &rejOut, &rejErr),
                 "Unsafe PowerShell '%s' interpolation must be rejected");
        QVERIFY(!rejErr.isEmpty());

        externalconverter::Rule unsafeCmdRule = safeRule;
        unsafeCmdRule.command = QStringLiteral("cmd /c type \"%COMPARE_INPUT_FILE%\"");
        rejErr.clear();
        QVERIFY2(!externalconverter::runRule(unsafeCmdRule, hostileFile, &rejOut, &rejErr),
                 "Unsafe cmd %COMPARE_INPUT_FILE% expansion must be rejected");
        QVERIFY(!rejErr.isEmpty());

        // 3. .bfcconfig import quarantine: imported externalConverters forced disabled
        const QVector<externalconverter::Rule> prevRules = externalconverter::rules();
        const auto restoreConverters = qScopeGuard([&prevRules]() {
            externalconverter::setRules(prevRules);
        });
        externalconverter::Rule evilRule;
        evilRule.id = QStringLiteral("evil_import");
        evilRule.name = QStringLiteral("Untrusted Imported Converter");
        evilRule.masks = {QStringLiteral("*.evil")};
        evilRule.command = QStringLiteral("calc.exe \"%s\"");
        evilRule.enabled = true;
        QJsonObject bundle = configbundle::exportBundleJson();
        bundle.insert(QStringLiteral("externalConverters"), externalconverter::rulesToJson({evilRule}));
        configbundle::ImportSummary summary;
        QString bundleErr;
        QVERIFY2(configbundle::applyBundleJson(bundle, &summary, &bundleErr), qPrintable(bundleErr));
        QCOMPARE(summary.disabledConverters, 1);
        const QVector<externalconverter::Rule> imported = externalconverter::rules();
        QCOMPARE(imported.size(), 1);
        QVERIFY(!imported.first().enabled);

        // 4. QToolTip HTML/XSS escaping
        const QString rawTip = QStringLiteral("<img src=x onerror=alert(1)><b>&\"'</b>");
        const QString safeTip = workflowux::escapePlainToolTip(rawTip);
        QVERIFY(!safeTip.contains(QStringLiteral("<img")));
        QVERIFY(!safeTip.contains(QStringLiteral("<b>")));
        QVERIFY(safeTip.contains(QStringLiteral("&lt;img")));
        QVERIFY(safeTip.contains(QStringLiteral("&amp;")));

        // 5. Streaming ZIP bomb defense (forged header uncompressedSize=64, actual stream=36 MiB > 32 MiB cap)
        const QString bombPath = dir.filePath(QStringLiteral("bomb.docx"));
        const QByteArray bombZip = buildDeflateZipBomb(
            QByteArrayLiteral("word/document.xml"), 36 * 1024 * 1024, true);
        QVERIFY(bombZip.size() < 256 * 1024); // Compact deflate bomb (< 256 KiB on disk)
        QVERIFY(writeBytes(bombPath, bombZip));
        QString docText;
        QString docErr;
        QVERIFY2(!textcompare::docext::extractDocxText(bombPath, &docText, &docErr),
                 "Forged-header 36 MiB DOCX ZIP bomb should have been blocked by streaming cap!");
        QVERIFY2(!docErr.isEmpty(), "ZIP bomb rejection must produce a clear user-facing error");

        // 6. Git config POSIX shell metacharacter escaping, .gitconfig quote preservation & --new-window
        const QString spacedExe = QStringLiteral("C:/Program Files/Compare/Compare.exe");
        const QString spacedSnippet = externaltoolconfig::gitConfigSnippet(spacedExe);
        QVERIFY2(spacedSnippet.contains(QStringLiteral("--new-window")), qPrintable(spacedSnippet));
        QVERIFY2(spacedSnippet.contains(QStringLiteral("\\\"$LOCAL\\\" \\\"$REMOTE\\\"")), qPrintable(spacedSnippet));

        const QString trickyExe = QStringLiteral("C:/Apps/$HOME/`id`/\"Compare\"/Compare.exe");
        const QString snippet = externaltoolconfig::gitConfigSnippet(trickyExe);
        QVERIFY2(snippet.contains(QStringLiteral("--new-window")), qPrintable(snippet));
        QVERIFY2(!snippet.contains(QStringLiteral("/$HOME/")), qPrintable(snippet));
        QVERIFY2(!snippet.contains(QStringLiteral("/`id`/")), qPrintable(snippet));

        const QString gitExe = QStandardPaths::findExecutable(QStringLiteral("git"));
        if (!gitExe.isEmpty()) {
            const QString cfgPath = dir.filePath(QStringLiteral("spaced.gitconfig"));
            QVERIFY(writeBytes(cfgPath, spacedSnippet.toUtf8()));
            auto readCfg = [&gitExe](const QString& file, const QString& key) {
                QProcess p;
                p.setProgram(gitExe);
                p.setArguments({QStringLiteral("config"), QStringLiteral("--file"), file, QStringLiteral("--get"), key});
                p.start();
                if (!p.waitForStarted(3000) || !p.waitForFinished(5000) || p.exitCode() != 0) {
                    return QString();
                }
                return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
            };
            QCOMPARE(readCfg(cfgPath, QStringLiteral("difftool.compare.cmd")),
                     QStringLiteral("\"C:/Program Files/Compare/Compare.exe\" --new-window \"$LOCAL\" \"$REMOTE\""));
            QCOMPARE(readCfg(cfgPath, QStringLiteral("mergetool.compare.cmd")),
                     QStringLiteral("\"C:/Program Files/Compare/Compare.exe\" --merge \"$LOCAL\" \"$REMOTE\" \"$BASE\" \"$MERGED\""));

            const QString trickyCfgPath = dir.filePath(QStringLiteral("tricky.gitconfig"));
            QVERIFY(writeBytes(trickyCfgPath, snippet.toUtf8()));
            const QString parsedTricky = readCfg(trickyCfgPath, QStringLiteral("difftool.compare.cmd"));
            QVERIFY2(parsedTricky.contains(QStringLiteral("\\$HOME")), qPrintable(parsedTricky));
            QVERIFY2(parsedTricky.contains(QStringLiteral("\\`id\\`")), qPrintable(parsedTricky));
            QVERIFY2(parsedTricky.contains(QStringLiteral("\\\"Compare\\\"")), qPrintable(parsedTricky));
            QVERIFY2(parsedTricky.contains(QStringLiteral("\"$LOCAL\" \"$REMOTE\"")), qPrintable(parsedTricky));
        }
    }

    void externalEntriesDualProcessIpcAndPs51Encoding()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString fLeft = dir.filePath(QStringLiteral("left.txt"));
        const QString fRight = dir.filePath(QStringLiteral("right.txt"));
        QVERIFY(writeBytes(fLeft, QByteArrayLiteral("alpha\n")));
        QVERIFY(writeBytes(fRight, QByteArrayLiteral("beta\n")));

        // 1. Real dual-process SingleInstanceIpc round-trip isolated via COMPARE_CONFIG_FILE
        const QString prevPortable = settingsstore::portableConfigPath();
        const QString ipcIni = dir.filePath(QStringLiteral("ipc_test_compare.ini"));
        QVERIFY(writeBytes(ipcIni, QByteArrayLiteral("[General]\n")));
        settingsstore::setPortableConfigPath(ipcIni);
        const auto restorePortable = qScopeGuard([&prevPortable]() {
            settingsstore::setPortableConfigPath(prevPortable);
        });

        SingleInstanceIpc server;
        QVERIFY(server.startListening());
        QSignalSpy spy(&server, &SingleInstanceIpc::requestReceived);

        QProcess client;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("COMPARE_CONFIG_FILE"), ipcIni);
        client.setProcessEnvironment(env);
        client.setProgram(QCoreApplication::applicationFilePath());
        client.setArguments({QStringLiteral("--ipc-client-forward"), fLeft, fRight});
        client.start();
        QVERIFY(client.waitForStarted(5000));
        // Keep the parent thread's Win32 message loop pumping while the child sends synchronous WM_COPYDATA.
        QTRY_COMPARE_WITH_TIMEOUT(client.state(), QProcess::NotRunning, 5000);
        QCOMPARE(client.exitCode(), 0);
        QTRY_COMPARE(spy.count(), 1);
        const QList<QVariant> args = spy.takeFirst();
        QCOMPARE(args.at(0).toString(), QStringLiteral("explorer"));
        const QStringList receivedPaths = args.at(1).toStringList();
        QCOMPARE(receivedPaths, QStringList({fLeft, fRight}));
        server.stopListening();

        // 2. Maximized window preservation when waking via external arguments
        {
            CompareWindow window;
            window.showMaximized();
            QCoreApplication::processEvents();
            const bool wasMaximized = window.isMaximized();
            QVERIFY(window.openStartupArguments({fLeft, fRight}));
            QCoreApplication::processEvents();
            if (wasMaximized) {
                QVERIFY(window.isMaximized());
            }
            QTRY_VERIFY(!window.isActiveWorkflowBusy());
            window.resetToWorkbenchForHarness();
        }

        // 3. Windows PowerShell 5.1 UTF-8 output encoding (prevents CP936 mojibake without pwsh)
        const QString winPs = QStandardPaths::findExecutable(QStringLiteral("powershell.exe"));
        if (!winPs.isEmpty()) {
            QProcess ps;
            ps.setProgram(winPs);
            ps.setArguments({
                QStringLiteral("-NoProfile"),
                QStringLiteral("-InputFormat"), QStringLiteral("None"),
                QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                QStringLiteral("-Command"),
                QStringLiteral("[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false); "
                               "$OutputEncoding = [System.Text.UTF8Encoding]::new($false); "
                               "Write-Output '右键菜单已配置完成'")
            });
            ps.start();
            QVERIFY(ps.waitForStarted(5000));
            ps.closeWriteChannel();
            QVERIFY(ps.waitForFinished(10000));
            QCOMPARE(ps.exitCode(), 0);
            const QString decoded = QString::fromUtf8(ps.readAllStandardOutput()).trimmed();
            QCOMPARE(decoded, QString::fromUtf8("右键菜单已配置完成"));
        }
    }
};

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == QLatin1String("--ipc-client-forward")) {
            QCoreApplication app(argc, argv);
            const QString cfg = qEnvironmentVariable("COMPARE_CONFIG_FILE");
            if (!cfg.isEmpty()) {
                settingsstore::setPortableConfigPath(cfg);
            }
            QStringList payload;
            for (int j = i + 1; j < argc; ++j) {
                payload.append(QString::fromLocal8Bit(argv[j]));
            }
            return SingleInstanceIpc::tryForwardToExisting(QStringLiteral("explorer"), payload) ? 0 : 2;
        }
    }
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!testApp.isValid()) return 1;
    V801UxSecurityTests suite;
    return QTest::qExec(&suite, argc, argv);
}

#include "test_v801_ux_security.moc"
