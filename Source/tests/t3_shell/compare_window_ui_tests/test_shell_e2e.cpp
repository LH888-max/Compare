#include "apptheme.h"
#include "archivecomparepage.h"
#include "bfc_ui_test_support.h"
#include "binarycomparepage.h"
#include "comparesession.h"
#include "comparewindow.h"
#include "executablecomparepage.h"
#include "foldercomparepage.h"
#include "foldermergepage.h"
#include "formatregistry.h"
#include "hexviewwidget.h"
#include "imagecomparepage.h"
#include "iworkflowpage.h"
#include "mediacomparepage.h"
#include "preferencesbus.h"
#include "registrycomparepage.h"
#include "sessiondefaults.h"
#include "settingsdialog.h"
#include "tablecomparepage.h"
#include "textcomparepage.h"
#include "textmergepage.h"
#include "xlsx_table_adapter.h"

#include "third_party/qxlsx/header/xlsxdocument.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QShortcut>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>

namespace {

bool writeBytes(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size();
}

QByteArray readBytes(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void clickNextMessageBox(QMessageBox::StandardButton button)
{
    QTimer::singleShot(0, [button]() {
        for (QWidget* w : QApplication::topLevelWidgets()) {
            if (auto* box = qobject_cast<QMessageBox*>(w)) {
                if (QAbstractButton* btn = box->button(button)) {
                    btn->click();
                    return;
                }
            }
        }
    });
}

} // namespace

class ShellE2ETests : public QObject {
    Q_OBJECT

private slots:
    void folderMergeToTextMergeRoundTrip();
    void backgroundUnsavedTabsCloseGuard();
    void all13ShortcutsRealDispatchAndMultiWindowBroadcast();
    void all11WorkflowPagesContractInShell();
    void shellSessionSaveLoadRoundTripAllWorkflows();
    void alignedLiveEditAdoptUndoSaveE2e();
    void tableGridEditXlsxAndSessionRoundTripE2e();
    void imageAutoAlignSideRotateFlickerAndSessionRoundTripE2e();
    void sessionDefaultsAndCustomMasksE2e();
    void viewersDeepEnhancementsE2e();
    void textPatchRulesAndManualAlignE2e();
    void folderIncrementalCascadePatchAndRulesE2e();
    void binaryNavHistoryAndPatchE2e();
    void v650DebtClearanceShellE2e();
    void textMergePatienceGutterAndSearchE2e();
    void folderExplorerAndMergeUpgradeE2e();
};

void ShellE2ETests::folderMergeToTextMergeRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString baseDir = dir.filePath(QStringLiteral("base"));
    const QString leftDir = dir.filePath(QStringLiteral("left"));
    const QString rightDir = dir.filePath(QStringLiteral("right"));
    const QString outDir = dir.filePath(QStringLiteral("out"));
    QVERIFY(QDir().mkpath(baseDir));
    QVERIFY(QDir().mkpath(leftDir));
    QVERIFY(QDir().mkpath(rightDir));
    QVERIFY(QDir().mkpath(outDir));

    QVERIFY(writeBytes(QDir(baseDir).filePath(QStringLiteral("conflict.txt")),
                       "header\nline-base\nfooter\n"));
    QVERIFY(writeBytes(QDir(leftDir).filePath(QStringLiteral("conflict.txt")),
                       "header\nline-left\nfooter\n"));
    QVERIFY(writeBytes(QDir(rightDir).filePath(QStringLiteral("conflict.txt")),
                       "header\nline-right\nfooter\n"));
    QVERIFY(writeBytes(QDir(leftDir).filePath(QStringLiteral("only_left.txt")),
                       "from-left-only\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("foldermerge"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != nullptr && tabs != nullptr);
    auto* folderMerge = qobject_cast<FolderMergePage*>(stack->currentWidget());
    QVERIFY(folderMerge != nullptr);
    const int folderMergeTabIdx = tabs->currentIndex();

    // FolderMergePage::setInputPath slots: 0=left, 1=base, 2=right, 3=output
    folderMerge->setInputPath(0, leftDir);
    folderMerge->setInputPath(1, baseDir);
    folderMerge->setInputPath(2, rightDir);
    folderMerge->setInputPath(3, outDir);
    folderMerge->analyze();
    QTRY_VERIFY_WITH_TIMEOUT(!folderMerge->busy(), 5000);

    auto* results = folderMerge->findChild<QTableView*>(QStringLiteral("folderMergeResults"));
    QVERIFY(results != nullptr && results->model() != nullptr);
    int conflictRow = -1;
    for (int r = 0; r < results->model()->rowCount(); ++r) {
        if (results->model()->index(r, 0).data().toString().contains(QStringLiteral("conflict.txt"))) {
            conflictRow = r;
            break;
        }
    }
    QVERIFY2(conflictRow >= 0, "conflict.txt row not found in FolderMergePage");
    QVERIFY(results->model()->index(conflictRow, 1).data().toString().contains(QString::fromUtf8("冲突")));

    // Double-click conflict row -> CompareWindow opens TextMergePage with outputPath wired.
    const int tabsBefore = tabs->count();
    emit results->doubleClicked(results->model()->index(conflictRow, 0));
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), tabsBefore + 1);
    auto* textMerge = qobject_cast<TextMergePage*>(stack->currentWidget());
    QVERIFY2(textMerge != nullptr, "Expected TextMergePage tab opened from FolderMergePage");
    QTRY_VERIFY_WITH_TIMEOUT(!textMerge->busy(), 5000);

    // Resolve conflict by choosing Left, then save directly to wired outputPath via saveResult().
    auto* useLeftBtn = textMerge->findChild<QPushButton*>(QStringLiteral("useLeftConflictButton"));
    QVERIFY2(useLeftBtn != nullptr, "useLeftConflictButton not found in TextMergePage");
    QTRY_VERIFY_WITH_TIMEOUT(useLeftBtn->isEnabled(), 5000);
    useLeftBtn->click();
    QCoreApplication::processEvents();

    QSignalSpy savedSpy(textMerge, &TextMergePage::mergedFileSaved);
    QVERIFY(textMerge->saveResult());
    QCOMPARE(savedSpy.count(), 1);
    const QString expectedOutFile = QDir(outDir).filePath(QStringLiteral("conflict.txt"));
    QCOMPARE(QDir::cleanPath(savedSpy.at(0).at(0).toString()), QDir::cleanPath(expectedOutFile));
    const QByteArray mergedDisk = readBytes(expectedOutFile);
    QVERIFY(mergedDisk.contains("line-left"));
    QVERIFY(!mergedDisk.contains("<<<<<<<"));

    // Verify FolderMergePage received callback and updated conflict.txt to Merged status.
    tabs->setCurrentIndex(folderMergeTabIdx);
    QCoreApplication::processEvents();
    int updatedRow = -1;
    for (int r = 0; r < results->model()->rowCount(); ++r) {
        if (results->model()->index(r, 0).data().toString().contains(QStringLiteral("conflict.txt"))) {
            updatedRow = r;
            break;
        }
    }
    QVERIFY(updatedRow >= 0);
    QVERIFY2(results->model()->index(updatedRow, 1).data().toString().contains(QString::fromUtf8("已手动合并")),
             qPrintable(results->model()->index(updatedRow, 1).data().toString()));

    auto* filterCombo = folderMerge->findChild<QComboBox*>(QStringLiteral("folderMergeFilterCombo"));
    QVERIFY(filterCombo != nullptr);
    QCOMPARE(filterCombo->count(), 3); // 全部 / 仅冲突 / 仅可自动合并
    filterCombo->setCurrentIndex(0);
    QCoreApplication::processEvents();
    bool sawMergedConflict = false;
    for (int r = 0; r < results->model()->rowCount(); ++r) {
        if (results->model()->index(r, 0).data().toString().contains(QStringLiteral("conflict.txt"))
            && results->model()->index(r, 1).data().toString().contains(QString::fromUtf8("已手动合并"))) {
            sawMergedConflict = true;
            break;
        }
    }
    QVERIFY(sawMergedConflict);
}

void ShellE2ETests::backgroundUnsavedTabsCloseGuard()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString txtLeft = dir.filePath(QStringLiteral("t_left.txt"));
    const QString txtRight = dir.filePath(QStringLiteral("t_right.txt"));
    const QString mBase = dir.filePath(QStringLiteral("m_base.txt"));
    const QString mLeft = dir.filePath(QStringLiteral("m_left.txt"));
    const QString mRight = dir.filePath(QStringLiteral("m_right.txt"));
    const QString mOut = dir.filePath(QStringLiteral("m_out.txt"));
    const QString binLeft = dir.filePath(QStringLiteral("b_left.bin"));
    const QString binRight = dir.filePath(QStringLiteral("b_right.bin"));
    QVERIFY(writeBytes(txtLeft, "orig-left\n"));
    QVERIFY(writeBytes(txtRight, "orig-right\n"));
    QVERIFY(writeBytes(mBase, "base\n"));
    QVERIFY(writeBytes(mLeft, "left\n"));
    QVERIFY(writeBytes(mRight, "right\n"));
    QVERIFY(writeBytes(binLeft, QByteArray::fromHex("0102030405060708")));
    QVERIFY(writeBytes(binRight, QByteArray::fromHex("0102030405060709")));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != nullptr && tabs != nullptr);

    // 1. Background Tab A: TextComparePage with unsaved edit.
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    auto* textPage = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textPage != nullptr);
    textPage->setInputPath(false, txtLeft);
    textPage->setInputPath(true, txtRight);
    textPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);
    auto* editBtn = textPage->findChild<QPushButton*>(QStringLiteral("textEditButton"));
    auto* leftEdit = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    QVERIFY(editBtn != nullptr && leftEdit != nullptr);
    editBtn->click();
    QCoreApplication::processEvents();
    leftEdit->moveCursor(QTextCursor::End);
    leftEdit->insertPlainText(QStringLiteral("bg-text-edit\n"));
    QCoreApplication::processEvents();
    QVERIFY(textPage->hasUnsavedChanges());

    // 2. Background Tab B: TextMergePage with unsaved edit + bound outputPath.
    window.launchWorkflow(QStringLiteral("merge"));
    QCoreApplication::processEvents();
    auto* mergePage = qobject_cast<TextMergePage*>(stack->currentWidget());
    QVERIFY(mergePage != nullptr);
    mergePage->setInputPath(0, mBase);
    mergePage->setInputPath(1, mLeft);
    mergePage->setInputPath(2, mRight);
    mergePage->setOutputPath(mOut);
    mergePage->startMerge();
    QTRY_VERIFY_WITH_TIMEOUT(!mergePage->busy(), 5000);
    auto* outEdit = mergePage->findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
    QVERIFY(outEdit != nullptr);
    outEdit->selectAll();
    outEdit->insertPlainText(QStringLiteral("bg-merged-result\n"));
    QCoreApplication::processEvents();
    QVERIFY(mergePage->hasUnsavedChanges());

    // 3. Background Tab C: BinaryComparePage with unsaved hex edit.
    window.launchWorkflow(QStringLiteral("binary"));
    QCoreApplication::processEvents();
    auto* binPage = qobject_cast<BinaryComparePage*>(stack->currentWidget());
    QVERIFY(binPage != nullptr);
    binPage->openPair(binLeft, binRight, true);
    QTRY_VERIFY_WITH_TIMEOUT(!binPage->busy(), 5000);
    QVERIFY(binPage->leftHexView() != nullptr);
    QVERIFY(binPage->leftHexView()->replaceByte(0, 0xAA));
    QCoreApplication::processEvents();
    QVERIFY(binPage->hasUnsavedEdits());

    // 4. Switch active tab to a clean FolderComparePage so all 3 dirty tabs are in background.
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();
    QVERIFY(qobject_cast<FolderComparePage*>(stack->currentWidget()) != nullptr);

    // Cancel close -> window stays open and all 3 background edits remain intact.
    clickNextMessageBox(QMessageBox::No);
    QVERIFY(!window.close());
    QCoreApplication::processEvents();
    QVERIFY(window.isVisible());
    QVERIFY(textPage->hasUnsavedChanges());
    QVERIFY(mergePage->hasUnsavedChanges());
    QVERIFY(binPage->hasUnsavedEdits());

    // Save & close -> closeEvent asks Save/Discard/Cancel, then BinaryComparePage confirms byte overwrite.
    QTimer modalHandler;
    modalHandler.setInterval(20);
    int modalStep = 0;
    QObject::connect(&modalHandler, &QTimer::timeout, [&modalStep]() {
        for (QWidget* w : QApplication::topLevelWidgets()) {
            if (auto* box = qobject_cast<QMessageBox*>(w); box && box->isVisible()) {
                const QMessageBox::StandardButton btnId =
                    (modalStep == 0) ? QMessageBox::Save : QMessageBox::Yes;
                if (QAbstractButton* btn = box->button(btnId)) {
                    ++modalStep;
                    btn->click();
                    return;
                }
            }
        }
    });
    modalHandler.start();
    QVERIFY(window.close());
    modalHandler.stop();
    QCoreApplication::processEvents();
    QVERIFY(!window.isVisible());
    QCOMPARE(modalStep, 1);
    QVERIFY(readBytes(txtLeft).contains("bg-text-edit"));
    QVERIFY(readBytes(mOut).contains("bg-merged-result"));
    const QByteArray savedBin = readBytes(binLeft);
    QVERIFY(!savedBin.isEmpty());
    QCOMPARE(static_cast<unsigned char>(savedBin.at(0)), static_cast<unsigned char>(0xAA));
}

void ShellE2ETests::all13ShortcutsRealDispatchAndMultiWindowBroadcast()
{
    apptheme::resetCustomShortcuts();
    apptheme::resetDiffColors();
    apptheme::setMode(apptheme::Mode::Light);
    apptheme::setMonoFontSize(10);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString a = dir.filePath(QStringLiteral("s_a.txt"));
    const QString b = dir.filePath(QStringLiteral("s_b.txt"));
    QVERIFY(writeBytes(a, "same-1\ndiff-1-left\nsame-2\ndiff-2-left\nsame-3\n"));
    QVERIFY(writeBytes(b, "same-1\ndiff-1-right\nsame-2\ndiff-2-right\nsame-3\n"));

    CompareWindow win1;
    CompareWindow win2;
    win1.resize(1200, 760);
    win2.resize(1200, 760);
    win1.show();
    win2.show();

    win2.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    auto* stack2 = win2.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack2 != nullptr);
    auto* textPage = qobject_cast<TextComparePage*>(stack2->currentWidget());
    QVERIFY(textPage != nullptr);
    textPage->setInputPath(false, a);
    textPage->setInputPath(true, b);
    textPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);

    // Customize all core shortcuts + theme + mono font and broadcast via PreferencesBus.
    const QVector<apptheme::ShortcutEntry> defs = apptheme::shortcutDefinitions();
    QVERIFY(defs.size() >= 35);
    const QStringList customSeqs = {
        QStringLiteral("Ctrl+Alt+A"), QStringLiteral("Ctrl+Alt+B"), QStringLiteral("Ctrl+Alt+C"),
        QStringLiteral("Ctrl+Alt+D"), QStringLiteral("Ctrl+Alt+E"), QStringLiteral("Ctrl+Alt+F"),
        QStringLiteral("Ctrl+Alt+G"), QStringLiteral("Ctrl+Alt+H"), QStringLiteral("Ctrl+Alt+I"),
        QStringLiteral("Ctrl+Alt+J"), QStringLiteral("Ctrl+Alt+K"), QStringLiteral("Ctrl+Alt+L"),
        QStringLiteral("Ctrl+Alt+M"), QStringLiteral("Ctrl+Alt+N"), QStringLiteral("Ctrl+Alt+O"),
        QStringLiteral("Ctrl+Alt+P"), QStringLiteral("Ctrl+Alt+Q"), QStringLiteral("Ctrl+Alt+R"),
        QStringLiteral("Ctrl+Alt+S"), QStringLiteral("Ctrl+Alt+T"), QStringLiteral("Ctrl+Alt+U"),
        QStringLiteral("Ctrl+Alt+V"), QStringLiteral("Ctrl+Alt+W"), QStringLiteral("Ctrl+Alt+X"),
        QStringLiteral("Ctrl+Alt+Y"), QStringLiteral("Ctrl+Alt+Z"),
        QStringLiteral("Ctrl+Alt+0"), QStringLiteral("Ctrl+Alt+1"), QStringLiteral("Ctrl+Alt+2"),
        QStringLiteral("Ctrl+Alt+3"), QStringLiteral("Ctrl+Alt+4"), QStringLiteral("Ctrl+Alt+5"),
        QStringLiteral("Ctrl+Alt+6"), QStringLiteral("Ctrl+Alt+7"), QStringLiteral("Ctrl+Alt+8"),
        QStringLiteral("Ctrl+Alt+9"), QStringLiteral("Ctrl+F5"), QStringLiteral("Ctrl+F7"),
        QStringLiteral("Ctrl+F8"), QStringLiteral("Ctrl+F9"), QStringLiteral("Ctrl+F10")
    };
    QVERIFY(customSeqs.size() >= defs.size());
    for (int i = 0; i < defs.size(); ++i) {
        apptheme::setCustomShortcut(defs.at(i).id, customSeqs.at(i));
    }
    apptheme::setMode(apptheme::Mode::Dark);
    apptheme::setMonoFontSize(13);
    PreferencesBus::instance().notifyAllChanged();
    QCoreApplication::processEvents();

    // Multi-window broadcast verification.
    QVERIFY(win1.isDarkTheme());
    QVERIFY(win2.isDarkTheme());
    auto* leftPreview = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    QVERIFY(leftPreview != nullptr);
    QCOMPARE(leftPreview->font().pointSize(), 13);

    // Helper to locate and trigger bound shortcut/action by customShortcutId on a window.
    auto triggerBound = [](QWidget* root, const QString& id) -> bool {
        for (QAction* act : root->findChildren<QAction*>()) {
            if (act->property("customShortcutId").toString() == id) {
                Q_ASSERT(act->shortcut() == QKeySequence(apptheme::customShortcut(id)));
                act->trigger();
                return true;
            }
        }
        for (QShortcut* sc : root->findChildren<QShortcut*>()) {
            if (sc->property("customShortcutId").toString() == id) {
                Q_ASSERT(sc->key() == QKeySequence(apptheme::customShortcut(id)));
                emit sc->activated();
                return true;
            }
        }
        return false;
    };

    // Verify all 13/13 IDs are bound with exact customized sequences across win1 + win2.
    QSet<QString> verifiedIds;
    for (CompareWindow* w : {&win1, &win2}) {
        for (QAction* act : w->findChildren<QAction*>()) {
            const QString id = act->property("customShortcutId").toString();
            if (!id.isEmpty()) {
                QCOMPARE(act->shortcut(), QKeySequence(apptheme::customShortcut(id)));
                verifiedIds.insert(id);
            }
        }
        for (QShortcut* sc : w->findChildren<QShortcut*>()) {
            const QString id = sc->property("customShortcutId").toString();
            if (!id.isEmpty()) {
                QCOMPARE(sc->key(), QKeySequence(apptheme::customShortcut(id)));
                verifiedIds.insert(id);
            }
        }
    }
    QCOMPARE(verifiedIds.size(), defs.size());

    // Real dispatch verification of shell & text workflow shortcuts:
    auto* stack1 = win1.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack1 != nullptr);

    // 1. folderCompare
    QVERIFY(triggerBound(&win1, QStringLiteral("folderCompare")));
    QCoreApplication::processEvents();
    QVERIFY(qobject_cast<FolderComparePage*>(stack1->currentWidget()) != nullptr);

    // 2. textCompare
    QVERIFY(triggerBound(&win1, QStringLiteral("textCompare")));
    QCoreApplication::processEvents();
    QVERIFY(qobject_cast<TextComparePage*>(stack1->currentWidget()) != nullptr);

    // 3. clipboardCompare
    QApplication::clipboard()->setText(QStringLiteral("clip-e2e-text"));
    QVERIFY(triggerBound(&win1, QStringLiteral("clipboardCompare")));
    QCoreApplication::processEvents();
    QVERIFY(qobject_cast<TextComparePage*>(stack1->currentWidget()) != nullptr);

    // 4. newWindow
    const int topBefore = QApplication::topLevelWidgets().size();
    QVERIFY(triggerBound(&win1, QStringLiteral("newWindow")));
    QCoreApplication::processEvents();
    CompareWindow* spawned = nullptr;
    for (QWidget* w : QApplication::topLevelWidgets()) {
        if (auto* cw = qobject_cast<CompareWindow*>(w); cw && cw != &win1 && cw != &win2) {
            spawned = cw;
            break;
        }
    }
    QVERIFY2(spawned != nullptr && QApplication::topLevelWidgets().size() > topBefore,
             "newWindow shortcut did not open a new CompareWindow");
    spawned->close();
    delete spawned;
    QCoreApplication::processEvents();

    // 5. cmdPalette (opens modal dialog -> auto-dismiss and assert it appeared)
    bool paletteOpened = false;
    QTimer::singleShot(0, [&paletteOpened]() {
        for (QWidget* w : QApplication::topLevelWidgets()) {
            if (auto* dlg = qobject_cast<QDialog*>(w); dlg && dlg->isVisible()) {
                paletteOpened = true;
                dlg->reject();
                return;
            }
        }
    });
    QVERIFY(triggerBound(&win1, QStringLiteral("cmdPalette")));
    QCoreApplication::processEvents();
    QVERIFY2(paletteOpened, "cmdPalette shortcut did not open command palette dialog");

    // 6-13. Text workflow shortcuts on win2: find, replace, nextDiff, prevDiff, recompare, cancelTask, goToLine, printPreview
    auto* findBar = textPage->findChild<QWidget*>(QStringLiteral("textFindBar"));
    auto* replaceRow = textPage->findChild<QWidget*>(QStringLiteral("textReplaceRow"));
    QVERIFY(findBar != nullptr && replaceRow != nullptr);

    QVERIFY(triggerBound(textPage, QStringLiteral("find")));
    QCoreApplication::processEvents();
    QVERIFY(findBar->isVisible());

    QVERIFY(triggerBound(textPage, QStringLiteral("replace")));
    QCoreApplication::processEvents();
    QVERIFY(findBar->isVisible());
    QVERIFY(replaceRow->isVisible());

    QVERIFY(triggerBound(textPage, QStringLiteral("nextDiff")));
    QCoreApplication::processEvents();
    QVERIFY(triggerBound(textPage, QStringLiteral("prevDiff")));
    QCoreApplication::processEvents();

    QVERIFY(triggerBound(&win2, QStringLiteral("recompare")));
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);

    QVERIFY(triggerBound(&win2, QStringLiteral("cancelTask")));
    QCoreApplication::processEvents();

    // goToLine opens modal input dialog -> auto-dismiss and assert it opened.
    bool goToOpened = false;
    QTimer::singleShot(0, [&goToOpened]() {
        for (QWidget* w : QApplication::topLevelWidgets()) {
            if (auto* dlg = qobject_cast<QDialog*>(w); dlg && dlg->isVisible()) {
                goToOpened = true;
                dlg->reject();
                return;
            }
        }
    });
    QVERIFY(triggerBound(textPage, QStringLiteral("goToLine")));
    QCoreApplication::processEvents();
    QVERIFY2(goToOpened, "goToLine shortcut did not open jump dialog");

    // printPreview shortcut is bound on win2 (verify QShortcut exists with customized sequence).
    QShortcut* printSc = nullptr;
    for (QShortcut* sc : win2.findChildren<QShortcut*>()) {
        if (sc->property("customShortcutId").toString() == QLatin1String("printPreview")) {
            printSc = sc;
            break;
        }
    }
    QVERIFY(printSc != nullptr);
    QCOMPARE(printSc->key(), QKeySequence(apptheme::customShortcut(QStringLiteral("printPreview"))));

    // Clean defaults restore
    apptheme::resetCustomShortcuts();
    apptheme::resetDiffColors();
    apptheme::setMode(apptheme::Mode::Light);
    apptheme::setMonoFontSize(10);
    PreferencesBus::instance().notifyAllChanged();
}

void ShellE2ETests::all11WorkflowPagesContractInShell()
{
    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);

    const QStringList workflows = {
        QStringLiteral("binary"),
        QStringLiteral("text"),
        QStringLiteral("merge"),
        QStringLiteral("folder"),
        QStringLiteral("foldermerge"),
        QStringLiteral("table"),
        QStringLiteral("image"),
        QStringLiteral("archive"),
        QStringLiteral("executable"),
        QStringLiteral("media"),
        QStringLiteral("registry")
    };

    for (const QString& wf : workflows) {
        window.launchWorkflow(wf);
        QCoreApplication::processEvents();
        QWidget* pageWidget = stack->currentWidget();
        QVERIFY2(pageWidget != nullptr, qPrintable(QStringLiteral("Null page for ") + wf));
        auto* iface = dynamic_cast<IWorkflowPage*>(pageWidget);
        QVERIFY2(iface != nullptr, qPrintable(QStringLiteral("Page does not implement IWorkflowPage: ") + wf));
        QVERIFY2(!iface->workflowId().isEmpty(), qPrintable(QStringLiteral("Empty workflowId for ") + wf));
        QVERIFY2(iface->supportsPrint(), qPrintable(QStringLiteral("Page does not expose print via IWorkflowPage: ") + wf));
    }

    // Broadcast live preference change across all 11 mounted workflow pages.
    apptheme::setMode(apptheme::Mode::Dark);
    apptheme::setMonoFontSize(12);
    PreferencesBus::instance().notifyAllChanged();
    QCoreApplication::processEvents();

    apptheme::setMode(apptheme::Mode::Light);
    apptheme::setMonoFontSize(10);
    PreferencesBus::instance().notifyAllChanged();
    QCoreApplication::processEvents();
}

void ShellE2ETests::shellSessionSaveLoadRoundTripAllWorkflows()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString leftFile = dir.filePath(QStringLiteral("left.txt"));
    const QString rightFile = dir.filePath(QStringLiteral("right.txt"));
    QVERIFY(writeBytes(leftFile, "alpha\nbeta\n"));
    QVERIFY(writeBytes(rightFile, "alpha\ngamma\n"));

    const QStringList workflows = {
        QStringLiteral("binary"),
        QStringLiteral("text"),
        QStringLiteral("merge"),
        QStringLiteral("folder"),
        QStringLiteral("foldersync"),
        QStringLiteral("foldermerge"),
        QStringLiteral("table"),
        QStringLiteral("image"),
        QStringLiteral("archive"),
        QStringLiteral("executable"),
        QStringLiteral("media"),
        QStringLiteral("registry")
    };

    CompareWindow saveWin;
    saveWin.resize(1200, 760);
    CompareWindow loadWin;
    loadWin.resize(1200, 760);

    for (const QString& wf : workflows) {
        saveWin.launchWorkflow(wf);
        QCoreApplication::processEvents();

        auto* saveStack = saveWin.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
        QVERIFY(saveStack != nullptr);
        QWidget* pageWidget = saveStack->currentWidget();
        auto* iface = dynamic_cast<IWorkflowPage*>(pageWidget);
        QVERIFY2(iface != nullptr, qPrintable(QStringLiteral("Missing IWorkflowPage for ") + wf));

        if (wf == QLatin1String("text")) {
            auto* textPage = qobject_cast<TextComparePage*>(pageWidget);
            QVERIFY(textPage != nullptr);
            textPage->setInputPath(false, leftFile);
            textPage->setInputPath(true, rightFile);
            textPage->setInputOrigin(false, texttask::TextInputOrigin::FileDrop);
            textPage->setInputOrigin(true, texttask::TextInputOrigin::DirectPage);
            if (auto* cb = textPage->findChild<QCheckBox*>(QStringLiteral("textIgnoreCase"))) {
                cb->setChecked(true);
            }
            QCoreApplication::processEvents();
        }

        const QJsonObject expectedState = iface->workflowSessionState();
        if (wf == QLatin1String("text")) {
            QCOMPARE(expectedState.value(QStringLiteral("textLeftInputOrigin")).toString(),
                     QStringLiteral("file-drop"));
            QCOMPARE(expectedState.value(QStringLiteral("textRightInputOrigin")).toString(),
                     QStringLiteral("direct-page"));
            QCOMPARE(expectedState.value(QStringLiteral("textIgnoreCase")).toBool(), true);
        }

        const QString sessionPath = dir.filePath(wf + QStringLiteral(".bfcsession"));
        QString error;
        QVERIFY2(saveWin.saveCurrentSessionFile(sessionPath, true, &error),
                 qPrintable(QStringLiteral("saveCurrentSessionFile failed for %1: %2").arg(wf, error)));

        // Verify on-disk serialized state matches page->workflowSessionState() field-for-field.
        bincompare::WorkflowSession diskSession;
        QVERIFY2(bincompare::loadWorkflowSession(sessionPath, &diskSession, &error),
                 qPrintable(QStringLiteral("loadWorkflowSession failed for %1: %2").arg(wf, error)));
        QCOMPARE(diskSession.workflowId, wf);
        QVERIFY2(diskSession.state == expectedState,
                 qPrintable(QStringLiteral("Shell-saved JSON diverged from page workflowSessionState for %1:\ndisk=%2\npage=%3")
                                .arg(wf,
                                     QString::fromUtf8(QJsonDocument(diskSession.state).toJson(QJsonDocument::Compact)),
                                     QString::fromUtf8(QJsonDocument(expectedState).toJson(QJsonDocument::Compact)))));

        // Reload through a separate CompareWindow and verify restored page state matches field-for-field.
        QVERIFY2(loadWin.loadSessionFile(sessionPath, &error),
                 qPrintable(QStringLiteral("loadSessionFile failed for %1: %2").arg(wf, error)));
        QCoreApplication::processEvents();

        auto* loadStack = loadWin.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
        QVERIFY(loadStack != nullptr);
        auto* restoredIface = dynamic_cast<IWorkflowPage*>(loadStack->currentWidget());
        QVERIFY2(restoredIface != nullptr, qPrintable(QStringLiteral("Restored page missing IWorkflowPage for ") + wf));
        const QJsonObject restoredState = restoredIface->workflowSessionState();
        QVERIFY2(restoredState == expectedState,
                 qPrintable(QStringLiteral("Restored state mismatch for %1:\nexpected=%2\nrestored=%3")
                                .arg(wf,
                                     QString::fromUtf8(QJsonDocument(expectedState).toJson(QJsonDocument::Compact)),
                                     QString::fromUtf8(QJsonDocument(restoredState).toJson(QJsonDocument::Compact)))));

        if (auto* saveTabs = saveWin.findChild<QTabBar*>(QStringLiteral("sessionTabs")); saveTabs && saveTabs->count() > 0) {
            emit saveTabs->tabCloseRequested(saveTabs->currentIndex());
        }
        if (auto* loadTabs = loadWin.findChild<QTabBar*>(QStringLiteral("sessionTabs")); loadTabs && loadTabs->count() > 0) {
            emit loadTabs->tabCloseRequested(loadTabs->currentIndex());
        }
        QCoreApplication::processEvents();
    }
}

void ShellE2ETests::alignedLiveEditAdoptUndoSaveE2e()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftFile = dir.filePath(QStringLiteral("shell_align_left.txt"));
    const QString rightFile = dir.filePath(QStringLiteral("shell_align_right.txt"));
    QVERIFY(writeBytes(leftFile, "alpha\nadded-1\nadded-2\nbeta\nstill-left\ngamma\n"));
    QVERIFY(writeBytes(rightFile, "alpha\nbeta\ngamma\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);
    auto* textPage = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textPage != nullptr);
    textPage->setInputPath(false, leftFile);
    textPage->setInputPath(true, rightFile);
    textPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);

    auto* editBtn = textPage->findChild<QPushButton*>(QStringLiteral("textEditButton"));
    auto* leftEdit = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    auto* rightEdit = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
    auto* copyToRight = textPage->findChild<QAction*>(QStringLiteral("textCopySectionToRightAction"));
    auto* saveRight = textPage->findChild<QToolButton*>(QStringLiteral("textRightPathSavePlaceholder"));
    auto* filterDiff = textPage->findChild<QToolButton*>(QStringLiteral("textFilterDifferences"));
    QVERIFY(editBtn && leftEdit && rightEdit && copyToRight && saveRight && filterDiff);

    editBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(textPage->property("textInlineEditing").toBool());
    QCOMPARE(leftEdit->document()->blockCount(), rightEdit->document()->blockCount());
    QVERIFY(filterDiff->isEnabled());
    QVERIFY(copyToRight->isEnabled());

    // Adopt first LeftOnly hunk into Right, verify Ctrl+Z restores clean state, Ctrl+Y redoes, save strips remaining placeholder
    copyToRight->trigger();
    QCoreApplication::processEvents();
    QVERIFY(textPage->hasUnsavedChanges());
    QCOMPARE(rightEdit->document()->findBlockByNumber(1).text(), QStringLiteral("added-1"));

    rightEdit->setFocus();
    QTest::keyClick(rightEdit, Qt::Key_Z, Qt::ControlModifier);
    QCoreApplication::processEvents();
    QVERIFY(!textPage->hasUnsavedChanges());
    QVERIFY(rightEdit->document()->findBlockByNumber(1).text().isEmpty());

    QTest::keyClick(rightEdit, Qt::Key_Y, Qt::ControlModifier);
    QCoreApplication::processEvents();
    QVERIFY(textPage->hasUnsavedChanges());
    saveRight->click();
    QCoreApplication::processEvents();
    QVERIFY(!textPage->hasUnsavedChanges());
    QCOMPARE(QString::fromUtf8(readBytes(rightFile)),
             QStringLiteral("alpha\nadded-1\nadded-2\nbeta\ngamma\n"));
}

void ShellE2ETests::tableGridEditXlsxAndSessionRoundTripE2e()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftXlsx = dir.filePath(QStringLiteral("shell_left.xlsx"));
    const QString rightXlsx = dir.filePath(QStringLiteral("shell_right.xlsx"));
    const auto makeBook = [](const QString& path, const QString& price) {
        QXlsx::Document doc;
        doc.addSheet(QStringLiteral("Inventory"));
        doc.selectSheet(QStringLiteral("Inventory"));
        doc.write(1, 1, QStringLiteral("sku"));
        doc.write(1, 2, QStringLiteral("price"));
        doc.write(2, 1, QStringLiteral("A-01"));
        doc.write(2, 2, price);
        doc.addSheet(QStringLiteral("Meta"));
        doc.selectSheet(QStringLiteral("Meta"));
        doc.write(1, 1, QStringLiteral("keep-meta"));
        return doc.saveAs(path);
    };
    QVERIFY(makeBook(leftXlsx, QStringLiteral("100")));
    QVERIFY(makeBook(rightXlsx, QStringLiteral("120")));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("table"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);
    auto* tablePage = qobject_cast<TableComparePage*>(stack->currentWidget());
    QVERIFY(tablePage != nullptr);
    QVERIFY(tablePage->isGridMode());
    tablePage->setInputPath(false, leftXlsx);
    tablePage->setInputPath(true, rightXlsx);
    tablePage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!tablePage->busy(), 5000);

    auto* gRight = tablePage->findChild<QTableView*>(QStringLiteral("tableGridRight"));
    auto* status = tablePage->findChild<QLabel*>(QStringLiteral("tableStatus"));
    auto* summaryBtn = tablePage->findChild<QToolButton*>(QStringLiteral("tableSummaryViewButton"));
    QVERIFY(gRight && status && summaryBtn);
    QCOMPARE(gRight->model()->index(0, 2).data().toString(), QStringLiteral("120"));

    // Edit .xlsx cell directly via dual-pane grid inside CompareWindow (v9.3.0: staged in dirty buffer until Ctrl+S / save)
    gRight->model()->setData(gRight->model()->index(0, 2), QStringLiteral("100"), Qt::EditRole);
    QCoreApplication::processEvents();
    QVERIFY(tablePage->hasUnsavedChanges());
    QString val, meta, err;
    QVERIFY(xlsxcompare::readCellFromXlsx(rightXlsx, QStringLiteral("Inventory"), 2, 2, &val, &err));
    QCOMPARE(val, QStringLiteral("120")); // disk untouched until atomic batch save
    auto* saveEditsBtn = tablePage->findChild<QToolButton*>(QStringLiteral("tableGridSaveEditsBtn"));
    QVERIFY(saveEditsBtn != nullptr && saveEditsBtn->isVisible() && saveEditsBtn->isEnabled());
    saveEditsBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!tablePage->busy() && !tablePage->hasUnsavedChanges()
                                 && status->text().contains(QStringLiteral("内容相同")),
                             5000);
    QVERIFY(xlsxcompare::readCellFromXlsx(rightXlsx, QStringLiteral("Inventory"), 2, 2, &val, &err));
    QCOMPARE(val, QStringLiteral("100"));
    QVERIFY(xlsxcompare::readCellFromXlsx(rightXlsx, QStringLiteral("Meta"), 1, 1, &meta, &err));
    QCOMPARE(meta, QStringLiteral("keep-meta"));

    // Switch to summary view, save .bfcsession via CompareWindow, reload into fresh CompareWindow and verify view mode round-trip
    summaryBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(!tablePage->isGridMode());
    const QString sessionPath = dir.filePath(QStringLiteral("table_viewmode.bfcsession"));
    QVERIFY2(window.saveCurrentSessionFile(sessionPath, true, &err), qPrintable(err));
    CompareWindow reloaded;
    reloaded.resize(1200, 760);
    QVERIFY2(reloaded.loadSessionFile(sessionPath, &err), qPrintable(err));
    QCoreApplication::processEvents();
    auto* reloadedTable = reloaded.findChild<TableComparePage*>();
    QVERIFY(reloadedTable != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(!reloadedTable->busy(), 5000);
    QVERIFY(!reloadedTable->isGridMode());
}

void ShellE2ETests::imageAutoAlignSideRotateFlickerAndSessionRoundTripE2e()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QImage baseImg(90, 60, QImage::Format_ARGB32);
    baseImg.fill(qRgba(24, 30, 44, 255));
    for (int y = 8; y < 32; ++y) {
        for (int x = 10; x < 46; ++x) {
            baseImg.setPixel(x, y, qRgba(35 + x * 4, 55 + y * 5, 190, 255));
        }
    }
    const QImage rot90 = imagecompare::applySideTransform(baseImg, 90, false, false);
    const QString leftPng = dir.filePath(QStringLiteral("shell_img_a.png"));
    const QString rightPng = dir.filePath(QStringLiteral("shell_img_b.png"));
    QVERIFY(baseImg.save(leftPng, "PNG"));
    QVERIFY(rot90.save(rightPng, "PNG"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("image"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);
    auto* imagePage = qobject_cast<ImageComparePage*>(stack->currentWidget());
    QVERIFY(imagePage != nullptr);
    imagePage->setInputPath(false, leftPng);
    imagePage->setInputPath(true, rightPng);
    imagePage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!imagePage->busy(), 5000);
    QVERIFY(imagePage->property("imageDifferingPixels").toULongLong() > 0);

    // Apply single-side 270 deg rotation on right side -> real pixel diff drops to 0
    imagePage->setSideTransform(true, 270, false, false, true);
    QTRY_VERIFY_WITH_TIMEOUT(!imagePage->busy()
                             && imagePage->property("imageDifferingPixels").toULongLong() == 0, 5000);

    // Configure flicker interval + switch to Flicker mode + open metadata panel
    imagePage->setFlickerIntervalMs(250);
    auto* flickerBtn = imagePage->findChild<QPushButton*>(QStringLiteral("imageFlickerMode"));
    QVERIFY(flickerBtn != nullptr);
    flickerBtn->click();
    QCoreApplication::processEvents();
    QCOMPARE(imagePage->property("imageViewMode").toInt(), 3);

    // Save .bfcsession through CompareWindow and reload into a fresh CompareWindow
    const QString sessionPath = dir.filePath(QStringLiteral("image_pro.bfcsession"));
    QString err;
    QVERIFY2(window.saveCurrentSessionFile(sessionPath, true, &err), qPrintable(err));
    CompareWindow reloaded;
    reloaded.resize(1200, 760);
    QVERIFY2(reloaded.loadSessionFile(sessionPath, &err), qPrintable(err));
    QCoreApplication::processEvents();
    auto* reloadedImg = reloaded.findChild<ImageComparePage*>();
    QVERIFY(reloadedImg != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(!reloadedImg->busy(), 5000);
    const QJsonObject restoredState = reloadedImg->sessionState();
    QCOMPARE(restoredState.value(QStringLiteral("imageRightRotation")).toInt(), 270);
    QCOMPARE(restoredState.value(QStringLiteral("imageFlickerIntervalMs")).toInt(), 250);
}

void ShellE2ETests::sessionDefaultsAndCustomMasksE2e()
{
    sessiondefaults::clearAllDefaults();
    formatregistry::reset();

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString txtA = dir.filePath(QStringLiteral("def_a.txt"));
    const QString txtB = dir.filePath(QStringLiteral("def_b.txt"));
    const QString csvA = dir.filePath(QStringLiteral("mask_a.mycsv"));
    const QString csvB = dir.filePath(QStringLiteral("mask_b.mycsv"));
    QVERIFY(writeBytes(txtA, "Alpha\n"));
    QVERIFY(writeBytes(txtB, "alpha\n"));
    QVERIFY(writeBytes(csvA, "col1,col2\n1,10\n"));
    QVERIFY(writeBytes(csvB, "col1,col2\n1,20\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != nullptr && tabs != nullptr);
    auto* text1 = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(text1 != nullptr);
    text1->setInputPath(false, txtA);
    text1->setInputPath(true, txtB);
    auto* ignoreCase1 = text1->findChild<QCheckBox*>(QStringLiteral("textIgnoreCase"));
    auto* ignoreWs1 = text1->findChild<QCheckBox*>(QStringLiteral("textIgnoreWhitespace"));
    QVERIFY(ignoreCase1 != nullptr && ignoreWs1 != nullptr);
    ignoreCase1->setChecked(true);
    ignoreWs1->setChecked(true);
    QCoreApplication::processEvents();

    // Save active text rules as new-session default template
    QVERIFY(window.saveActiveSessionAsDefault());
    QVERIFY(sessiondefaults::hasDefaultState(QStringLiteral("text")));

    // Open a brand-new text session: rules auto-applied, transient paths stripped, tab starts clean
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    auto* text2 = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(text2 != nullptr && text2 != text1);
    const QJsonObject st2 = text2->workflowSessionState();
    QCOMPARE(st2.value(QStringLiteral("textIgnoreCase")).toBool(), true);
    QCOMPARE(st2.value(QStringLiteral("textIgnoreWhitespace")).toBool(), true);
    QVERIFY(st2.value(QStringLiteral("textLeftPath")).toString().trimmed().isEmpty());
    QVERIFY(st2.value(QStringLiteral("textRightPath")).toString().trimmed().isEmpty());
    QVERIFY2(!tabs->tabText(tabs->currentIndex()).endsWith(QString::fromUtf8(" \xE2\x97\x8F")),
             qPrintable(QStringLiteral("New tab with default template should start clean, got: ")
                        + tabs->tabText(tabs->currentIndex())));

    // Open SettingsDialog via menu action: clear text default & add custom *.mycsv mask to table
    auto* settingsAct = window.findChild<QAction*>(QStringLiteral("settingsAction"));
    QVERIFY(settingsAct != nullptr);
    settingsAct->trigger();
    SettingsDialog* dlg = window.findChild<SettingsDialog*>(QStringLiteral("settingsDialog"));
    QTRY_VERIFY(dlg != nullptr);

    auto* clearTextDefaultBtn = dlg->findChild<QPushButton*>(QStringLiteral("clearDefault_text"));
    auto* tableMaskEdit = dlg->findChild<QLineEdit*>(QStringLiteral("formatMasks_table"));
    QVERIFY(clearTextDefaultBtn != nullptr && tableMaskEdit != nullptr);
    QVERIFY(clearTextDefaultBtn->isEnabled());
    clearTextDefaultBtn->click();
    QVERIFY(!sessiondefaults::hasDefaultState(QStringLiteral("text")));

    tableMaskEdit->setText(tableMaskEdit->text() + QStringLiteral(" *.mycsv"));
    dlg->accept();
    QCoreApplication::processEvents();

    // Next new text session reverts to factory defaults (ignoreCase == false)
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    auto* text3 = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(text3 != nullptr);
    QCOMPARE(text3->workflowSessionState().value(QStringLiteral("textIgnoreCase")).toBool(), false);

    // Routing two *.mycsv files through CompareWindow opens TableComparePage
    QVERIFY(window.openExplorerComparison(QStringList() << csvA << csvB));
    QCoreApplication::processEvents();
    auto* routedTable = qobject_cast<TableComparePage*>(stack->currentWidget());
    QVERIFY2(routedTable != nullptr, "Custom *.mycsv mask saved in SettingsDialog should route to TableComparePage");
    QTRY_VERIFY_WITH_TIMEOUT(!routedTable->busy(), 5000);

    // Clean up persisted state
    formatregistry::reset();
    sessiondefaults::clearAllDefaults();
}

void ShellE2ETests::viewersDeepEnhancementsE2e()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);

    // 1. Archive: compare two TARs in CompareWindow and extract subtree asynchronously
    auto buildTar = [](const QVector<QPair<QString, QByteArray>>& items) {
        QByteArray tar;
        for (const auto& entry : items) {
            QByteArray header(512, '\0');
            const QByteArray name = entry.first.toUtf8();
            header.replace(0, qMin(name.size(), 99), name.left(99));
            header.replace(100, 8, QByteArray("0000644\0", 8));
            header.replace(108, 8, QByteArray("0000000\0", 8));
            header.replace(116, 8, QByteArray("0000000\0", 8));
            header.replace(124, 12, QByteArray::number(entry.second.size(), 8).rightJustified(11, '0') + '\0');
            header.replace(136, 12, QByteArray("14500000000\0", 12));
            header.replace(148, 8, QByteArray("        ", 8));
            header[156] = '0';
            header.replace(257, 6, QByteArray("ustar\0", 6));
            header.replace(263, 2, QByteArray("00", 2));
            quint32 sum = 0;
            for (int i = 0; i < 512; ++i) sum += static_cast<unsigned char>(header[i]);
            header.replace(148, 8, QByteArray::number(sum, 8).rightJustified(6, '0') + QByteArray("\0 ", 2));
            tar += header;
            tar += entry.second;
            const int pad = (512 - (entry.second.size() % 512)) % 512;
            if (pad > 0) tar += QByteArray(pad, '\0');
        }
        tar += QByteArray(1024, '\0');
        return tar;
    };
    const QString tarA = dir.filePath(QStringLiteral("shell_a.tar"));
    const QString tarB = dir.filePath(QStringLiteral("shell_b.tar"));
    QVERIFY(writeBytes(tarA, buildTar({{QStringLiteral("pkg/readme.txt"), "from-shell-left"}})));
    QVERIFY(writeBytes(tarB, buildTar({{QStringLiteral("pkg/readme.txt"), "from-shell-right"}})));

    window.launchWorkflow(QStringLiteral("archive"));
    QCoreApplication::processEvents();
    auto* archPage = qobject_cast<ArchiveComparePage*>(stack->currentWidget());
    QVERIFY(archPage != nullptr);
    archPage->setInputPath(false, tarA);
    archPage->setInputPath(true, tarB);
    archPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!archPage->busy(), 5000);
    const QString extDir = dir.filePath(QStringLiteral("shell_ext"));
    QVERIFY(archPage->extractPathTo(false, QStringLiteral("pkg"), true, extDir));
    QTRY_VERIFY_WITH_TIMEOUT(!archPage->busy(), 5000);
    QCOMPARE(readBytes(extDir + QStringLiteral("/pkg/readme.txt")), QByteArray("from-shell-left"));

    // 2. Media: embedded PNG cover art visual comparison in CompareWindow
    auto makeCoverMp3 = [](const QColor& c) {
        QImage img(10, 10, QImage::Format_ARGB32);
        img.fill(c);
        QByteArray png;
        QBuffer b(&png);
        b.open(QIODevice::WriteOnly);
        img.save(&b, "PNG");
        auto be32 = [](quint32 v) {
            QByteArray a;
            a.append(static_cast<char>((v >> 24) & 0xff));
            a.append(static_cast<char>((v >> 16) & 0xff));
            a.append(static_cast<char>((v >> 8) & 0xff));
            a.append(static_cast<char>(v & 0xff));
            return a;
        };
        QByteArray apicPayload;
        apicPayload.append('\0');
        apicPayload.append("image/png");
        apicPayload.append('\0');
        apicPayload.append('\3');
        apicPayload.append('\0');
        apicPayload += png;
        QByteArray frame("APIC", 4);
        frame += be32(static_cast<quint32>(apicPayload.size()));
        frame += QByteArray(2, '\0') + apicPayload;
        QByteArray mp3("ID3\3\0\0", 6);
        mp3.append(static_cast<char>((frame.size() >> 21) & 0x7f));
        mp3.append(static_cast<char>((frame.size() >> 14) & 0x7f));
        mp3.append(static_cast<char>((frame.size() >> 7) & 0x7f));
        mp3.append(static_cast<char>(frame.size() & 0x7f));
        mp3 += frame;
        return mp3;
    };
    const QString mp3A = dir.filePath(QStringLiteral("shell_a.mp3"));
    const QString mp3B = dir.filePath(QStringLiteral("shell_b.mp3"));
    QVERIFY(writeBytes(mp3A, makeCoverMp3(QColor(200, 30, 30))));
    QVERIFY(writeBytes(mp3B, makeCoverMp3(QColor(30, 120, 220))));
    window.launchWorkflow(QStringLiteral("media"));
    QCoreApplication::processEvents();
    auto* mediaPage = qobject_cast<MediaComparePage*>(stack->currentWidget());
    QVERIFY(mediaPage != nullptr);
    mediaPage->setInputPath(false, mp3A);
    mediaPage->setInputPath(true, mp3B);
    mediaPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!mediaPage->busy(), 5000);
    auto* coverPanel = mediaPage->findChild<QWidget*>(QStringLiteral("mediaCoverPanel"));
    auto* coverBadge = mediaPage->findChild<QLabel*>(QStringLiteral("mediaCoverDiffBadge"));
    QVERIFY(coverPanel != nullptr && !coverPanel->isVisible());
    // Cover panel is an OptionalPanel (default hidden); toggling via View menu reveals it.
    auto* mediaViewMenu = mediaPage->findChild<QMenu*>(QStringLiteral("viewMenu"));
    QVERIFY(mediaViewMenu != nullptr);
    for (QAction* act : mediaViewMenu->actions()) {
        if (act && act->property("bfcOptionalPanelAction").toBool()) {
            act->trigger();
            break;
        }
    }
    QCoreApplication::processEvents();
    QVERIFY(coverPanel->isVisible());
    QVERIFY(coverBadge != nullptr && coverBadge->text().contains(QString::fromUtf8("封面不同")));

    // 3. Registry: live read-only Windows key comparison & .bfcsession round-trip
#ifdef Q_OS_WIN
    window.launchWorkflow(QStringLiteral("registry"));
    QCoreApplication::processEvents();
    auto* regPage = qobject_cast<RegistryComparePage*>(stack->currentWidget());
    QVERIFY(regPage != nullptr);
    regPage->setInputPath(false, QStringLiteral("reg://HKCU\\Environment"));
    regPage->setInputPath(true, QStringLiteral("reg://HKCU\\Environment"));
    regPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!regPage->busy(), 10000);
    auto* regStatus = regPage->findChild<QLabel*>(QStringLiteral("registryStatus"));
    QVERIFY(regStatus != nullptr && regStatus->text().contains(QString::fromUtf8("相同")));
    const QString regSessPath = dir.filePath(QStringLiteral("live_reg.bfcsession"));
    QString sessErr;
    QVERIFY2(window.saveCurrentSessionFile(regSessPath, true, &sessErr), qPrintable(sessErr));
    CompareWindow reloaded;
    reloaded.resize(1200, 760);
    QVERIFY2(reloaded.loadSessionFile(regSessPath, &sessErr), qPrintable(sessErr));
    auto* reloadedReg = reloaded.findChild<RegistryComparePage*>();
    QVERIFY(reloadedReg != nullptr);
    QCOMPARE(reloadedReg->inputPath(false), QStringLiteral("reg://HKCU\\Environment"));

    // 4. Executable: PE Export SHA-256 digest & Authenticode metadata inside CompareWindow
    const QString kernel32 = QStringLiteral("C:/Windows/System32/kernel32.dll");
    if (QFileInfo::exists(kernel32)) {
        window.launchWorkflow(QStringLiteral("executable"));
        QCoreApplication::processEvents();
        auto* exePage = qobject_cast<ExecutableComparePage*>(stack->currentWidget());
        QVERIFY(exePage != nullptr);
        exePage->setInputPath(false, kernel32);
        exePage->setInputPath(true, kernel32);
        exePage->recompare();
        QTRY_VERIFY_WITH_TIMEOUT(!exePage->busy(), 10000);
        auto* exeTable = exePage->findChild<QTableView*>(QStringLiteral("executableResults"));
        QVERIFY(exeTable != nullptr && exeTable->model() != nullptr && exeTable->model()->rowCount() > 10);
        bool foundExportDigest = false;
        bool foundExportGroup = false;
        for (int r = 0; r < exeTable->model()->rowCount(); ++r) {
            const QString label = exeTable->model()->index(r, 0).data().toString();
            if (label == QString::fromUtf8("导出符号摘要 SHA-256")) {
                foundExportDigest = true;
            }
            if (label.contains(QString::fromUtf8("导出符号（共"))) {
                foundExportGroup = true;
            }
        }
        QVERIFY2(foundExportDigest && foundExportGroup,
                 "ExecutableComparePage should display clean export SHA-256 digest and collapsible export symbols group");
    }
#endif
}

void ShellE2ETests::textPatchRulesAndManualAlignE2e()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftPath = dir.filePath(QStringLiteral("shell_patch_left.txt"));
    const QString rightPath = dir.filePath(QStringLiteral("shell_patch_right.txt"));
    const QString patchPath = dir.filePath(QStringLiteral("shell_exported.patch"));
    const QString sessionPath = dir.filePath(QStringLiteral("shell_text_v63.bfcsession"));

    const QByteArray leftData = QByteArray("alpha\n[2026-12-13 08:00:00] code=1\ngamma\ndelta\n");
    const QByteArray rightData = QByteArray("alpha\n[2026-12-13 09:30:00] code=2\ngamma\ndelta\n");
    QVERIFY(writeBytes(leftPath, leftData));
    QVERIFY(writeBytes(rightPath, rightData));

    CompareWindow window;
    window.resize(1200, 760);
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);
    auto* textPage = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textPage != nullptr);

    textPage->setInputPath(false, leftPath);
    textPage->setInputPath(true, rightPath);
    textPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);

    // 1. Export unified patch & apply via Shell-hosted TextComparePage
    QString err;
    QVERIFY2(textPage->exportUnifiedPatchTo(patchPath, 2, &err), qPrintable(err));
    const QString patchContent = QString::fromUtf8(readBytes(patchPath));
    QVERIFY(patchContent.contains(QStringLiteral("@@ ")));
    QVERIFY2(textPage->applyUnifiedPatchFromText(patchContent, false, false, &err), qPrintable(err));
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);
    QCOMPARE(readBytes(leftPath), rightData);
    QVERIFY2(textPage->applyUnifiedPatchFromText(patchContent, false, true, &err), qPrintable(err));
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);
    QCOMPARE(readBytes(leftPath), leftData);

    // 2. Set bookmarks, unimportant regex rule, and manual alignment -> save/reload via CompareWindow .bfcsession
    auto* ignoreRegexEdit = textPage->findChild<QLineEdit*>(QStringLiteral("textIgnoreRegex"));
    QVERIFY(ignoreRegexEdit != nullptr);
    const QString isoRegex = QStringLiteral("\\b\\d{4}-\\d{2}-\\d{2}[T ]\\d{2}:\\d{2}:\\d{2}\\b");
    ignoreRegexEdit->setText(isoRegex);
    textPage->setTextBookmarks({qMakePair(1, quint64(1)), qMakePair(2, quint64(3))});
    TextManualAlignment ma;
    ma.kind = TextManualAlignment::AlignLines;
    ma.firstLineA = 2;
    ma.lastLineA = 2;
    ma.firstLineB = 2;
    ma.lastLineB = 2;
    textPage->setManualAlignments({ma});
    QCoreApplication::processEvents();

    // Verify manual alignments are stripped when saving SessionDefaults (transient key)
    const QJsonObject stripped = sessiondefaults::stripTransientKeys(textPage->workflowSessionState());
    QVERIFY(!stripped.contains(QStringLiteral("textManualAlignments")));
    QVERIFY(stripped.contains(QStringLiteral("textIgnoreRegex")));

    QVERIFY2(window.saveCurrentSessionFile(sessionPath, true, &err), qPrintable(err));

    CompareWindow reloaded;
    reloaded.resize(1200, 760);
    QVERIFY2(reloaded.loadSessionFile(sessionPath, &err), qPrintable(err));
    auto* reloadedText = reloaded.findChild<TextComparePage*>();
    QVERIFY(reloadedText != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(!reloadedText->isComparisonRunning(), 5000);
    auto* reloadedRegex = reloadedText->findChild<QLineEdit*>(QStringLiteral("textIgnoreRegex"));
    QVERIFY(reloadedRegex != nullptr);
    QCOMPARE(reloadedRegex->text(), isoRegex);
    QCOMPARE(reloadedText->textBookmarks().size(), 2);
    QCOMPARE(reloadedText->manualAlignmentCount(), 1);
    QVERIFY(reloadedText->manualAlignments().first() == ma);
}

void ShellE2ETests::folderIncrementalCascadePatchAndRulesE2e()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftDir = dir.filePath(QStringLiteral("shell_fleft"));
    const QString rightDir = dir.filePath(QStringLiteral("shell_fright"));
    const QString cascadePath = dir.filePath(QStringLiteral("shell_cascade.html"));
    const QString patchPath = dir.filePath(QStringLiteral("shell_folder.patch"));
    const QString sessionPath = dir.filePath(QStringLiteral("shell_folder_v63.bfcsession"));

    QVERIFY(writeBytes(leftDir + QStringLiteral("/config.json"), QByteArray("{\"k2\":2,\"k1\":1}\n")));
    QVERIFY(writeBytes(rightDir + QStringLiteral("/config.json"), QByteArray("{\"k1\": 1, \"k2\": 2}\n")));
    QVERIFY(writeBytes(leftDir + QStringLiteral("/src/app.txt"), QByteArray("v1\nline2\n")));
    QVERIFY(writeBytes(rightDir + QStringLiteral("/src/app.txt"), QByteArray("v2\nline2\n")));

    CompareWindow window;
    window.resize(1200, 760);
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);
    auto* folderPage = qobject_cast<FolderComparePage*>(stack->currentWidget());
    QVERIFY(folderPage != nullptr);

    folderPage->setInputPath(false, leftDir);
    folderPage->setInputPath(true, rightDir);
    auto* rulesChk = folderPage->findChild<QCheckBox*>(QStringLiteral("folderCompareRules"));
    auto* structChk = folderPage->findChild<QCheckBox*>(QStringLiteral("folderRulesStructured"));
    auto* regexEd = folderPage->findChild<QLineEdit*>(QStringLiteral("folderRulesIgnoreRegex"));
    QVERIFY(rulesChk && structChk && regexEd);
    rulesChk->setChecked(true);
    structChk->setChecked(true);
    const QString tsRegex = QStringLiteral("\\b\\d{2}:\\d{2}:\\d{2}\\b");
    regexEd->setText(tsRegex);

    folderPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);
    QCOMPARE(folderPage->findByRel(QStringLiteral("config.json")).status, foldercompare::Equal);
    QCOMPARE(folderPage->findByRel(QStringLiteral("src/app.txt")).status, foldercompare::Different);

    // Export cascade HTML & multi-file patch from Shell-hosted FolderComparePage
    QString err;
    QVERIFY2(folderPage->exportCascadeHtmlReportTo(cascadePath, &err), qPrintable(err));
    QVERIFY(QString::fromUtf8(readBytes(cascadePath)).contains(QStringLiteral("<details class=\"filediff\"")));
    QVERIFY2(folderPage->exportFolderPatchTo(patchPath, &err), qPrintable(err));
    QVERIFY(QString::fromUtf8(readBytes(patchPath)).contains(QStringLiteral("diff --git a/src/app.txt b/src/app.txt")));

    // Mutate file on disk -> incremental refresh updates status in-place (align mtime to avoid >2s load flake)
    QVERIFY(writeBytes(leftDir + QStringLiteral("/src/app.txt"), QByteArray("v2\nline2\n")));
    {
        QFile lf(leftDir + QStringLiteral("/src/app.txt"));
        if (lf.open(QIODevice::ReadWrite)) {
            lf.setFileTime(QFileInfo(rightDir + QStringLiteral("/src/app.txt")).lastModified(),
                           QFileDevice::FileModificationTime);
            lf.close();
        }
    }
    QVERIFY(folderPage->refreshRelativePaths({QStringLiteral("src/app.txt")}, {}));
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);
    QCOMPARE(folderPage->findByRel(QStringLiteral("src/app.txt")).status, foldercompare::Equal);

    // Save & reload via CompareWindow .bfcsession to verify Shell validation & round-trip
    QVERIFY2(window.saveCurrentSessionFile(sessionPath, true, &err), qPrintable(err));
    CompareWindow reloaded;
    reloaded.resize(1200, 760);
    QVERIFY2(reloaded.loadSessionFile(sessionPath, &err), qPrintable(err));
    auto* reloadedFolder = reloaded.findChild<FolderComparePage*>();
    QVERIFY(reloadedFolder != nullptr);
    auto* reloadedStruct = reloadedFolder->findChild<QCheckBox*>(QStringLiteral("folderRulesStructured"));
    auto* reloadedRegex = reloadedFolder->findChild<QLineEdit*>(QStringLiteral("folderRulesIgnoreRegex"));
    QVERIFY(reloadedStruct && reloadedStruct->isChecked());
    QVERIFY(reloadedRegex && reloadedRegex->text() == tsRegex);
}

void ShellE2ETests::binaryNavHistoryAndPatchE2e()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString binA = dir.filePath(QStringLiteral("shell_a.bin"));
    const QString binB = dir.filePath(QStringLiteral("shell_b.bin"));
    const QString patchPath = dir.filePath(QStringLiteral("shell_bin.bfcpatch"));

    QByteArray bytesA(128, char(0x20));
    QByteArray bytesB = bytesA;
    bytesB[8] = char(0xDE);
    bytesB[9] = char(0xAD);
    bytesB[48] = char(0xCA);
    bytesB[49] = char(0xFE);
    bytesB[96] = char(0xBE);
    bytesB[97] = char(0xEF);
    QVERIFY(writeBytes(binA, bytesA));
    QVERIFY(writeBytes(binB, bytesB));

    CompareWindow window;
    window.resize(1200, 760);
    window.launchWorkflow(QStringLiteral("binary"));
    QCoreApplication::processEvents();
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);
    auto* binPage = qobject_cast<BinaryComparePage*>(stack->currentWidget());
    QVERIFY(binPage != nullptr);

    binPage->openPair(binA, binB, true);
    QTRY_VERIFY_WITH_TIMEOUT(!binPage->busy(), 8000);

    // Compare lands on diff #0 (8); trigger next diff twice (48 -> 96) and verify back/forward
    auto* nextAct = binPage->findChild<QAction*>(QStringLiteral("binaryNextDifferenceAction"));
    auto* backAct = binPage->findChild<QAction*>(QStringLiteral("binaryNavBackAction"));
    auto* fwdAct = binPage->findChild<QAction*>(QStringLiteral("binaryNavForwardAction"));
    QVERIFY(nextAct && backAct && fwdAct);
    const quint64 zeroOff = binPage->currentLogicalOffset();
    nextAct->trigger();
    QCoreApplication::processEvents();
    const quint64 firstOff = binPage->currentLogicalOffset();
    nextAct->trigger();
    QCoreApplication::processEvents();
    const quint64 secondOff = binPage->currentLogicalOffset();
    QVERIFY(zeroOff != firstOff && firstOff != secondOff);
    QVERIFY(backAct->isEnabled());
    backAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(binPage->currentLogicalOffset(), firstOff);
    QVERIFY(fwdAct->isEnabled());
    fwdAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(binPage->currentLogicalOffset(), secondOff);

    // Export .bfcpatch & apply forward + reverse via CompareWindow-hosted BinaryComparePage
    QString err;
    QVERIFY2(binPage->exportBinaryPatchTo(patchPath, &err), qPrintable(err));
    QVERIFY2(binPage->applyBinaryPatchFile(patchPath, false, false, &err), qPrintable(err));
    QTRY_VERIFY_WITH_TIMEOUT(!binPage->busy(), 8000);
    QCOMPARE(readBytes(binA), bytesB);
    QVERIFY2(binPage->applyBinaryPatchFile(patchPath, false, true, &err), qPrintable(err));
    QTRY_VERIFY_WITH_TIMEOUT(!binPage->busy(), 8000);
    QCOMPARE(readBytes(binA), bytesA);
}

void ShellE2ETests::v650DebtClearanceShellE2e()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fA = dir.filePath(QStringLiteral("alpha.txt"));
    const QString fB = dir.filePath(QStringLiteral("beta.txt"));
    QVERIFY(writeBytes(fA, "hello\n"));
    QVERIFY(writeBytes(fB, "world\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack && tabs);
    auto* textPage = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textPage != nullptr);

    textPage->openWorkflowPair(fA, fB, true);
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isBusy(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(tabs->tabText(0).contains(QStringLiteral("alpha.txt"))
                                 && tabs->tabText(0).contains(QStringLiteral("beta.txt")),
                             3000);
    QVERIFY(tabs->tabToolTip(0).contains(QDir::toNativeSeparators(fA)));

    // Settings dialog exposes every system fixed-pitch monospace font beyond hardcoded shortlist
    SettingsDialog settings(&window);
    auto* monoCombo = settings.findChild<QComboBox*>(QStringLiteral("settingsMonoFamily"));
    QVERIFY(monoCombo != nullptr);
    QSet<QString> expectedFixed;
    for (const QString& fam : QFontDatabase::families()) {
        if (!fam.startsWith(QLatin1Char('@')) && QFontDatabase::isFixedPitch(fam)) {
            expectedFixed.insert(fam.toLower());
        }
    }
    QSet<QString> comboLower;
    for (int i = 1; i < monoCombo->count(); ++i) {
        comboLower.insert(monoCombo->itemData(i).toString().toLower());
    }
    for (const QString& fam : expectedFixed) {
        QVERIFY2(comboLower.contains(fam),
                 qPrintable(QStringLiteral("Settings mono font combo missing fixed-pitch font: ") + fam));
    }
    QVERIFY(monoCombo->count() >= 1 + expectedFixed.size());
}

void ShellE2ETests::textMergePatienceGutterAndSearchE2e()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QByteArray baseData;
    QByteArray leftData;
    QByteArray rightData;
    for (int i = 0; i < 40; ++i) baseData += "line-" + QByteArray::number(i) + "\n";
    baseData += "conflict-target\nfooter\n";

    leftData += "line-0\n";
    for (int i = 0; i < 120; ++i) leftData += "left-big-insert-" + QByteArray::number(i) + "\n";
    for (int i = 1; i < 40; ++i) leftData += "line-" + QByteArray::number(i) + "\n";
    leftData += "conflict-left\nfooter\n";

    for (int i = 0; i < 40; ++i) rightData += "line-" + QByteArray::number(i) + "\n";
    rightData += "conflict-right\nfooter\n";

    const QString bPath = dir.filePath(QStringLiteral("m_base.txt"));
    const QString lPath = dir.filePath(QStringLiteral("m_left.txt"));
    const QString rPath = dir.filePath(QStringLiteral("m_right.txt"));
    const QString outPath = dir.filePath(QStringLiteral("m_out.txt"));
    QVERIFY(writeBytes(bPath, baseData) && writeBytes(lPath, leftData) && writeBytes(rPath, rightData));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("merge"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);
    auto* mergePage = qobject_cast<TextMergePage*>(stack->currentWidget());
    QVERIFY(mergePage != nullptr);
    mergePage->setInputPath(0, bPath);
    mergePage->setInputPath(1, lPath);
    mergePage->setInputPath(2, rPath);
    mergePage->setOutputPath(outPath);
    mergePage->startMerge();
    QTRY_VERIFY_WITH_TIMEOUT(!mergePage->busy(), 8000);

    auto* outEdit = mergePage->findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
    auto* summary = mergePage->findChild<QLabel*>(QStringLiteral("mergeSummaryLabel"));
    auto* rightFirstBtn = mergePage->findChild<QPushButton*>(
        QStringLiteral("useBothRightFirstConflictButton"));
    auto* findAct = mergePage->findChild<QAction*>(QStringLiteral("mergeFindAction"));
    QVERIFY(outEdit && summary && rightFirstBtn && findAct);
    QVERIFY(outEdit->toPlainText().contains(QStringLiteral("left-big-insert-119\nline-1\n")));
    QVERIFY(summary->text().contains(QStringLiteral("自动合并 1")));
    QVERIFY(summary->text().contains(QStringLiteral("待解 1")));

    // Resolve via "Right then Left" button and verify real persisted output
    rightFirstBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(outEdit->toPlainText().contains(QStringLiteral("conflict-right\nconflict-left\nfooter\n")));
    QVERIFY(summary->text().contains(QStringLiteral("待解 0")));

    // Ctrl+F find inside CompareWindow-hosted TextMergePage
    findAct->trigger();
    QCoreApplication::processEvents();
    auto* findBar = mergePage->findChild<QWidget*>(QStringLiteral("mergeFindBar"));
    QVERIFY(findBar && findBar->isVisible());

    QVERIFY(mergePage->saveResult());
    const QByteArray disk = readBytes(outPath);
    QVERIFY(disk.contains("left-big-insert-119\nline-1\n"));
    QVERIFY(disk.contains("conflict-right\nconflict-left\nfooter\n"));
    QVERIFY(!disk.contains("<<<<<<<"));
}

void ShellE2ETests::folderExplorerAndMergeUpgradeE2e()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fLeft = dir.filePath(QStringLiteral("f_left"));
    const QString fRight = dir.filePath(QStringLiteral("f_right"));
    QVERIFY(QDir().mkpath(fLeft + QStringLiteral("/sub")));
    QVERIFY(QDir().mkpath(fRight + QStringLiteral("/sub")));
    QVERIFY(writeBytes(fLeft + QStringLiteral("/sub/item.txt"), "left-v1")
            && writeBytes(fRight + QStringLiteral("/sub/item.txt"), "right-v2")
            && writeBytes(fLeft + QStringLiteral("/sub/temp.tmp"), "t1")
            && writeBytes(fRight + QStringLiteral("/sub/temp.tmp"), "t2"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);
    auto* folderPage = qobject_cast<FolderComparePage*>(stack->currentWidget());
    QVERIFY(folderPage != nullptr);
    folderPage->setInputPath(false, fLeft);
    folderPage->setInputPath(true, fRight);
    folderPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);

    auto* spine = folderPage->findChild<QWidget*>(QStringLiteral("folderStatusSpine"));
    auto* crumbBar = folderPage->findChild<QWidget*>(QStringLiteral("folderBreadcrumbBar"));
    QVERIFY(spine && spine->isVisible() && crumbBar && !crumbBar->isVisible());

    QString dirSym;
    QVERIFY(QMetaObject::invokeMethod(spine, "symbolAtRow", Qt::DirectConnection,
                                      Q_RETURN_ARG(QString, dirSym), Q_ARG(int, 0)));
    QCOMPARE(dirSym, QString::fromUtf8("≠"));

    QVERIFY(folderPage->setSubfolderAsBase(QStringLiteral("sub")));
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);
    QVERIFY(crumbBar->isVisible());
    QVERIFY(folderPage->findByRel(QStringLiteral("item.txt")).valid());
    QVERIFY(folderPage->applyQuickExclude(QStringLiteral("*.tmp")));
    QVERIFY(!folderPage->findByRel(QStringLiteral("temp.tmp")).valid());
    QVERIFY(folderPage->navigateToBaseLevel(0));
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);
    QVERIFY(!crumbBar->isVisible());
    QVERIFY(folderPage->findByRel(QStringLiteral("sub/item.txt")).valid());

    // Launch foldermerge inside CompareWindow and verify filter + session round-trip
    const QString mBase = dir.filePath(QStringLiteral("m_base"));
    const QString mLeft = dir.filePath(QStringLiteral("m_left"));
    const QString mRight = dir.filePath(QStringLiteral("m_right"));
    const QString mOut = dir.filePath(QStringLiteral("m_out"));
    QVERIFY(writeBytes(mBase + QStringLiteral("/keep.txt"), "same")
            && writeBytes(mLeft + QStringLiteral("/keep.txt"), "same")
            && writeBytes(mRight + QStringLiteral("/keep.txt"), "same")
            && writeBytes(mLeft + QStringLiteral("/drop.tmp"), "drop"));

    window.launchWorkflow(QStringLiteral("foldermerge"));
    QCoreApplication::processEvents();
    auto* fmPage = qobject_cast<FolderMergePage*>(stack->currentWidget());
    QVERIFY(fmPage != nullptr);
    fmPage->setInputPath(0, mLeft);
    fmPage->setInputPath(1, mBase);
    fmPage->setInputPath(2, mRight);
    fmPage->setInputPath(3, mOut);
    auto* fmExc = fmPage->findChild<QLineEdit*>(QStringLiteral("folderMergeExcludePatterns"));
    QVERIFY(fmExc != nullptr);
    fmExc->setText(QStringLiteral("*.tmp"));
    fmPage->analyze();
    QTRY_VERIFY_WITH_TIMEOUT(!fmPage->busy(), 5000);
    auto* fmTable = fmPage->findChild<QTableView*>(QStringLiteral("folderMergeResults"));
    QVERIFY(fmTable && fmTable->model() && fmTable->model()->rowCount() == 1);

    const QString sessionPath = dir.filePath(QStringLiteral("v6504_foldermerge.bfcsession"));
    QString err;
    QVERIFY2(window.saveCurrentSessionFile(sessionPath, true, &err), qPrintable(err));
    CompareWindow reloaded;
    reloaded.resize(1200, 760);
    QVERIFY2(reloaded.loadSessionFile(sessionPath, &err), qPrintable(err));
    QCoreApplication::processEvents();
    auto* reloadedFm = reloaded.findChild<FolderMergePage*>();
    QVERIFY(reloadedFm != nullptr);
    auto* reloadedExc = reloadedFm->findChild<QLineEdit*>(QStringLiteral("folderMergeExcludePatterns"));
    QVERIFY(reloadedExc && reloadedExc->text() == QStringLiteral("*.tmp"));
}

int main(int argc, char** argv)
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!testApp.isValid()) {
        return 1;
    }
    ShellE2ETests suite;
    return bfctest::runShardedQTest(suite, argc, argv);
}

#include "test_shell_e2e.moc"
