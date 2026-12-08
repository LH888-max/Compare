#include "comparewindow.h"
#include "apptheme.h"
#include "bfc_ui_test_support.h"
#include "preferencesbus.h"
#include "settingsdialog.h"
#include "comparethread.h"
#include "appversion.h"
#include "binaryreportdialog.h"
#include "comparesession.h"
#include "diffoverviewwidget.h"
#include "diagnosticreport.h"
#include "helpdialog.h"
#include "hexviewwidget.h"
#include "formatregistry.h"
#include "settingsdialog.h"
#include "titlebar.h"
#include "responsivecommandbar.h"
#include "textcomparedialog.h"
#include "textcomparethread.h"
#include "taskframework.h"
#include "foldercomparedialog.h"
#include "tablecomparedialog.h"
#include "imagecomparedialog.h"
#include "archivecomparedialog.h"
#include "executablecomparedialog.h"
#include "mediacomparedialog.h"
#include "registrycomparedialog.h"
#include "textmergedialog.h"
#include "foldermergedialog.h"
#include "workflowux.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QScopeGuard>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QImage>
#include <QJsonArray>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <windowsx.h>
#endif
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QPointer>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStatusBar>
#include <QSpinBox>
#include <QSplitter>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSlider>
#include <QStackedWidget>
#include <QTabBar>
#include <QTest>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTextBrowser>
#include <QTextBlock>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QProcess>
#include <QScopeGuard>
#include <QScreen>
#include <QWindow>
#include <QQuickItem>
#include <QQuickWidget>
#include <QRegularExpression>
#include <QSettings>
#include <QShortcut>
#include <QTextCursor>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

QQuickItem* findQuickItem(QQuickItem* root, const QString& objectName)
{
    if (!root) {
        return 0;
    }
    if (root->objectName() == objectName) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* match = findQuickItem(child, objectName)) {
            return match;
        }
    }
    return 0;
}

void nextMessageBox(QMessageBox::StandardButton button,
                             QString* title = 0,
                             QString* message = 0)
{
    QTimer::singleShot(0, [button, title, message]() {
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            QMessageBox* messageBox = qobject_cast<QMessageBox*>(widget);
            if (!messageBox) {
                continue;
            }
            if (title) {
                *title = messageBox->windowTitle();
            }
            if (message) {
                *message = messageBox->text();
            }
            if (QAbstractButton* target = messageBox->button(button)) {
                target->click();
                return;
            }
        }
    });
}

bool writeTestFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

} // namespace

class WindowTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void exposesComparisonWorkspace();
    void startupRestore();
    void startupPage();
    void workspaceRoundTrip();
    void sessionCrudLock();
    void tabRestore();
    void inlineSave();
    void binaryTabs();
    void binaryClose();
    void sessionLimit();
    void dirtyReplace();
    void lightTheme();
    void pagesFit();
    void recompareWorkflow();
    void messageBar();
    void shellActions();
    void queuedSession();
    void closeQueuedFolder();
    void shellHabits();
    void binaryAutoCompare();
    void dropLoad();
    void binaryDropEvents();
    void binaryRightDrop();
    void tableRightDrop();
    void hexDropEvents();
    void dropRejects();
    void textDropEvents();
    void textDropSides();
    void originDefaults();
    void runningDrop();
    void switchCancel();
    void closeCancelsText();
    void closeInactive();
    void queuedRecompare();
    void closeQueued();
    void recompareState();
    void cancelTask();
    void sessionIsolation();
    void textTaskHistory();
    void textReadErrors();
    void textViewport_data();
    void textViewport();
    void folderDropEvents();
    void folderShell_data();
    void folderShell();
    void folderLifecycle();
    void folderListDrop_data();
    void folderListDrop();
    void tableShell_data();
    void tableShell();
    void tableLifecycle();
    void readonlyShell_data();
    void readonlyShell();
    void readonlyLifecycle();
    void mergeShell_data();
    void mergeShell();
    void mergeLifecycle();
    void structuredDropEvents();
    void dropStatus();
    void dropConfirm();
    void binaryProgress();
    void binaryEnd_data();
    void binaryEnd();
    void binaryStop();
    void longShortDiff();
    void helpContent();
    void settingsScope();
    void commandPalette();
    void binaryReport();
    void hexViewport();
    void diffOnly();
    void binaryEdit();
    void binaryLimit();
    void hexEdit();
    void hexStructure();
    void hexInsert();
    void hexReplace();
    void hexSaveGuard();
    void mergeDirtyGuard();
    void overviewDrag();
    void clipboardCompare();
    void allWorkflowSideDrops();
    void u1VisualPolishRegression();
    void u2ShellSkeletonRegression();
    void folderChildLifecycle();
    void folderChildStepNavigation();
    void folderChildOrphanCopyAndNext();
    void legacyRestore();
    void preferencesBusAndShortcuts();
    void visualShowcase();

private:
    QTemporaryDir settingsDirectory_;
};

void WindowTests::tabRestore()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));

    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(tabs != 0);
    QVERIFY(stack != 0);
    QCOMPARE(tabs->count(), 1);
    QVERIFY(tabs->tabsClosable());
    QVERIFY(tabs->isMovable());

    QWidget* firstPage = stack->currentWidget();
    QVERIFY(firstPage != 0);
    QComboBox* firstLeft = firstPage->findChild<QComboBox*>(
        QStringLiteral("textLeftPath"));
    QVERIFY(firstLeft != 0);
    firstLeft->setCurrentText(QStringLiteral("C:/sessions/first-left.txt"));
    firstLeft->setFocus();
    const QString firstSessionId = tabs->tabData(0).toString();
    QVERIFY(!firstSessionId.isEmpty());

    window.launchWorkflow(QStringLiteral("text"));
    QCOMPARE(tabs->count(), 2);
    QWidget* secondPage = stack->currentWidget();
    QVERIFY(secondPage != 0);
    QVERIFY(secondPage != firstPage);
    QComboBox* secondLeft = secondPage->findChild<QComboBox*>(
        QStringLiteral("textLeftPath"));
    QVERIFY(secondLeft != 0);
    secondLeft->setCurrentText(QStringLiteral("C:/sessions/second-left.txt"));
    const QString secondSessionId = tabs->tabData(1).toString();
    QVERIFY(!secondSessionId.isEmpty());
    QVERIFY(secondSessionId != firstSessionId);

    tabs->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QCOMPARE(stack->currentWidget(), firstPage);
    QCOMPARE(firstLeft->currentText(), QStringLiteral("C:/sessions/first-left.txt"));
    QCOMPARE(QApplication::focusWidget(), firstLeft);

    tabs->moveTab(0, 1);
    QCoreApplication::processEvents();
    QCOMPARE(tabs->tabData(0).toString(), secondSessionId);
    QCOMPARE(tabs->tabData(1).toString(), firstSessionId);

    const QString workspacePath = directory.filePath(
        QStringLiteral("multi-tab.bfcworkspace"));
    QString error;
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(0).endsWith(QLatin1Char('*')));
    QVERIFY(!tabs->tabText(1).endsWith(QLatin1Char('*')));

    firstLeft->setCurrentText(QStringLiteral("C:/sessions/dirty-left.txt"));
    QCoreApplication::processEvents();
    QVERIFY(tabs->tabText(1).endsWith(QLatin1Char('*')));
    nextMessageBox(QMessageBox::No);
    tabs->tabCloseRequested(1);
    QCOMPARE(tabs->count(), 2);
    QCOMPARE(stack->currentWidget(), firstPage);

    nextMessageBox(QMessageBox::Yes);
    tabs->tabCloseRequested(1);
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(tabs->tabData(0).toString(), secondSessionId);
    QCOMPARE(stack->currentWidget(), secondPage);
    window.launchWorkflow(QStringLiteral("text"));
    QCOMPARE(tabs->count(), 2);
    QVERIFY(tabs->tabText(0) != tabs->tabText(1));
    secondLeft->setCurrentText(QStringLiteral("C:/sessions/non-active-dirty.txt"));
    QCoreApplication::processEvents();
    QVERIFY(tabs->tabText(0).endsWith(QLatin1Char('*')));
    nextMessageBox(QMessageBox::No);
    tabs->tabCloseRequested(0);
    QCOMPARE(tabs->count(), 2);
    nextMessageBox(QMessageBox::Yes);
    tabs->tabCloseRequested(0);
    QCOMPARE(tabs->count(), 1);

    CompareWindow restored;
    restored.resize(1200, 760);
    restored.show();
    QVERIFY2(restored.loadWorkspaceFile(workspacePath, &error), qPrintable(error));
    QTabBar* restoredTabs = restored.findChild<QTabBar*>(
        QStringLiteral("sessionTabs"));
    QStackedWidget* restoredStack = restored.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(restoredTabs != 0);
    QVERIFY(restoredStack != 0);
    QCOMPARE(restoredTabs->count(), 2);
    QCOMPARE(restoredTabs->tabData(0).toString(), secondSessionId);
    QCOMPARE(restoredTabs->tabData(1).toString(), firstSessionId);
    QCOMPARE(restoredTabs->currentIndex(), 1);
    QCOMPARE(restoredStack->currentWidget()->findChild<QComboBox*>(
                 QStringLiteral("textLeftPath"))->currentText(),
             QStringLiteral("C:/sessions/first-left.txt"));
    TextCompareDialog* restoredText = qobject_cast<TextCompareDialog*>(
        restoredStack->currentWidget());
    QVERIFY(restoredText != 0);
    const texttask::TextSessionState restoredState = restoredText->sessionState();
    QCOMPARE(restoredState.sessionOrigin, texttask::TextSessionOrigin::WorkspaceRestore);
    QCOMPARE(restoredState.leftInputOrigin, texttask::TextInputOrigin::Unknown);
    QCOMPARE(restoredState.rightInputOrigin, texttask::TextInputOrigin::Unknown);
}

void WindowTests::inlineSave()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("right.txt"));
    {
        QFile left(leftPath);
        QFile right(rightPath);
        QVERIFY(left.open(QIODevice::WriteOnly));
        QVERIFY(right.open(QIODevice::WriteOnly));
        QCOMPARE(left.write("alpha\nbeta\n"), qint64(11));
        QCOMPARE(right.write("alpha\ngamma\n"), qint64(12));
    }

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(tabs != 0);
    QVERIFY(stack != 0);
    TextCompareDialog* page = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(page != 0);
    QComboBox* leftPathEdit = page->findChild<QComboBox*>(
        QStringLiteral("textLeftPath"));
    QComboBox* rightPathEdit = page->findChild<QComboBox*>(
        QStringLiteral("textRightPath"));
    QPushButton* editButton = page->findChild<QPushButton*>(
        QStringLiteral("textEditButton"));
    QPlainTextEdit* leftEditor = page->findChild<QPlainTextEdit*>(
        QStringLiteral("textLeftPreview"));
    QToolButton* saveLeft = page->findChild<QToolButton*>(
        QStringLiteral("textLeftPathSavePlaceholder"));
    QAction* toggleBookmark2 = page->findChild<QAction*>(
        QStringLiteral("textToggleBookmark2Action"));
    QVERIFY(leftPathEdit != 0);
    QVERIFY(rightPathEdit != 0);
    QVERIFY(editButton != 0);
    QVERIFY(leftEditor != 0);
    QVERIFY(saveLeft != 0);
    QVERIFY(toggleBookmark2 != 0);
    leftPathEdit->setCurrentText(leftPath);
    rightPathEdit->setCurrentText(rightPath);

    QString error;
    const QString workspacePath = directory.filePath(QStringLiteral("baseline.bfcworkspace"));
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(0).endsWith(QLatin1Char('*')));

    editButton->click();
    QVERIFY(!leftEditor->isReadOnly());
    leftEditor->setFocus();
    leftEditor->setTextCursor(QTextCursor(leftEditor->document()->firstBlock()));
    toggleBookmark2->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(page->textBookmarks().size(), 1);
    QCOMPARE(page->textBookmarks().constFirst().first, 2);
    QCOMPARE(page->textBookmarks().constFirst().second, quint64(1));
    QVERIFY(tabs->tabText(0).endsWith(QLatin1Char('*')));
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(0).endsWith(QLatin1Char('*')));

    QFile workspaceFile(workspacePath);
    QVERIFY(workspaceFile.open(QIODevice::ReadOnly));
    QJsonObject workspaceRoot = QJsonDocument::fromJson(
        workspaceFile.readAll()).object();
    QJsonArray workflows = workspaceRoot.value(QStringLiteral("workflows")).toArray();
    QCOMPARE(workflows.size(), 1);
    QJsonObject textEntry = workflows.at(0).toObject();
    QJsonObject textState = textEntry.value(QStringLiteral("state")).toObject();
    QJsonArray savedBookmarks = textState.value(
        QStringLiteral("textBookmarks")).toArray();
    QCOMPARE(savedBookmarks.size(), 1);
    QCOMPARE(savedBookmarks.at(0).toObject().value(
                 QStringLiteral("number")).toInt(), 2);
    QCOMPARE(savedBookmarks.at(0).toObject().value(
                 QStringLiteral("line")).toString(), QStringLiteral("1"));

    QJsonObject invalidBookmark = savedBookmarks.at(0).toObject();
    invalidBookmark.insert(QStringLiteral("number"), 10);
    savedBookmarks[0] = invalidBookmark;
    textState.insert(QStringLiteral("textBookmarks"), savedBookmarks);
    textEntry.insert(QStringLiteral("state"), textState);
    workflows[0] = textEntry;
    workspaceRoot.insert(QStringLiteral("workflows"), workflows);
    const QString invalidWorkspacePath = directory.filePath(
        QStringLiteral("invalid-bookmark.bfcworkspace"));
    QFile invalidWorkspace(invalidWorkspacePath);
    QVERIFY(invalidWorkspace.open(QIODevice::WriteOnly));
    QVERIFY(invalidWorkspace.write(QJsonDocument(workspaceRoot).toJson()) > 0);
    invalidWorkspace.close();
    CompareWindow invalidWindow;
    QString invalidError;
    QVERIFY(!invalidWindow.loadWorkspaceFile(invalidWorkspacePath, &invalidError));
    QVERIFY(invalidError.contains(QString::fromUtf8("文本书签")));

    textState.remove(QStringLiteral("textBookmarks"));
    textState.remove(QStringLiteral("textMaxDifferences"));
    textEntry.insert(QStringLiteral("state"), textState);
    workflows[0] = textEntry;
    workspaceRoot.insert(QStringLiteral("workflows"), workflows);
    const QString legacyWorkspacePath = directory.filePath(
        QStringLiteral("legacy-text-workspace.bfcworkspace"));
    QFile legacyWorkspace(legacyWorkspacePath);
    QVERIFY(legacyWorkspace.open(QIODevice::WriteOnly));
    QVERIFY(legacyWorkspace.write(QJsonDocument(workspaceRoot).toJson()) > 0);
    legacyWorkspace.close();
    CompareWindow legacyWindow;
    QString legacyError;
    QVERIFY2(legacyWindow.loadWorkspaceFile(legacyWorkspacePath, &legacyError),
             qPrintable(legacyError));
    QStackedWidget* legacyStack = legacyWindow.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* legacyTabs = legacyWindow.findChild<QTabBar*>(
        QStringLiteral("sessionTabs"));
    QVERIFY(legacyStack != 0);
    QVERIFY(legacyTabs != 0);
    TextCompareDialog* legacyPage = qobject_cast<TextCompareDialog*>(
        legacyStack->currentWidget());
    QVERIFY(legacyPage != 0);
    QVERIFY(legacyPage->textBookmarks().isEmpty());
    QCOMPARE(legacyPage->findChild<QSpinBox*>(QStringLiteral("textMaxDifferences"))
                 ->value(),
             10000);
    QVERIFY(!legacyTabs->tabText(0).endsWith(QLatin1Char('*')));

    window.launchWorkflow(QStringLiteral("text"));
    QCOMPARE(tabs->count(), 2);
    TextCompareDialog* secondPage = qobject_cast<TextCompareDialog*>(
        stack->currentWidget());
    QVERIFY(secondPage != 0);
    QVERIFY(secondPage->textBookmarks().isEmpty());
    tabs->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QCOMPARE(qobject_cast<TextCompareDialog*>(stack->currentWidget()), page);
    QCOMPARE(page->textBookmarks().size(), 1);
    tabs->tabCloseRequested(1);
    QCOMPARE(tabs->count(), 1);

    leftEditor->moveCursor(QTextCursor::End);
    leftEditor->insertPlainText(QString::fromUtf8("主窗格修改"));
    QCoreApplication::processEvents();
    QVERIFY(page->hasUnsavedChanges());
    QVERIFY(tabs->tabText(0).endsWith(QLatin1Char('*')));

    QString promptTitle;
    QString promptMessage;
    nextMessageBox(QMessageBox::No, &promptTitle, &promptMessage);
    tabs->tabCloseRequested(0);
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(promptTitle, QString::fromUtf8("关闭未保存会话"));
    QVERIFY(promptMessage.contains(QString::fromUtf8("未保存")));
    QVERIFY(promptMessage.contains(QString::fromUtf8("文本")));

    saveLeft->click();
    QCoreApplication::processEvents();
    QVERIFY(!page->hasUnsavedChanges());
    QVERIFY(!tabs->tabText(0).endsWith(QLatin1Char('*')));
    QFile saved(leftPath);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QVERIFY(QString::fromUtf8(saved.readAll()).endsWith(QString::fromUtf8("主窗格修改")));

    CompareWindow restored;
    restored.resize(1200, 760);
    restored.show();
    QVERIFY2(restored.loadWorkspaceFile(workspacePath, &error), qPrintable(error));
    QStackedWidget* restoredStack = restored.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(restoredStack != 0);
    TextCompareDialog* restoredPage = qobject_cast<TextCompareDialog*>(
        restoredStack->currentWidget());
    QVERIFY(restoredPage != 0);
    QCOMPARE(restoredPage->textBookmarks().size(), 1);
    QCOMPARE(restoredPage->textBookmarks().constFirst().first, 2);
    QCOMPARE(restoredPage->textBookmarks().constFirst().second, quint64(1));
}

void WindowTests::binaryTabs()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    CompareWindow window;
    window.resize(1100, 720);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != 0);
    QVERIFY(tabs != 0);
    QWidget* page0 = stack->currentWidget();
    QLineEdit* leftPath0 = page0->findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    QVERIFY(leftPath0 != 0);
    leftPath0->setText(QStringLiteral("C:/sessions/binary-first.bin"));

    window.launchWorkflow(QStringLiteral("binary"));
    QCOMPARE(tabs->count(), 2);
    QWidget* page1 = stack->currentWidget();
    QVERIFY(page1 != page0);
    QLineEdit* leftPath1 = page1->findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    QVERIFY(leftPath1 != 0);
    leftPath1->setText(QStringLiteral("C:/sessions/binary-second.bin"));

    tabs->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QCOMPARE(stack->currentWidget(), page0);
    QCOMPARE(leftPath0->text(), QStringLiteral("C:/sessions/binary-first.bin"));
    tabs->setCurrentIndex(1);
    QCoreApplication::processEvents();
    QCOMPARE(stack->currentWidget(), page1);
    QCOMPARE(leftPath1->text(), QStringLiteral("C:/sessions/binary-second.bin"));

    const QString path = directory.filePath(QStringLiteral("binary-tabs.bfcworkspace"));
    QString error;
    QVERIFY2(window.saveWorkspaceFile(path, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(1).endsWith(QLatin1Char('*')));
    HexViewWidget* leftHex = page1->findChild<HexViewWidget*>(QStringLiteral("leftHexView"));
    QVERIFY(leftHex != 0);
    QVERIFY(QMetaObject::invokeMethod(leftHex,
                                      "firstOffsetChanged",
                                      Qt::DirectConnection,
                                      Q_ARG(quint64, 16)));
    QVERIFY(QMetaObject::invokeMethod(page1, "toggleBookmark",
                                      Qt::DirectConnection));
    QVERIFY(tabs->tabText(1).endsWith(QLatin1Char('*')));
    QVERIFY2(window.saveWorkspaceFile(path, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(1).endsWith(QLatin1Char('*')));
    QVERIFY(QMetaObject::invokeMethod(page1, "clearBookmarks",
                                      Qt::DirectConnection));
    QVERIFY(tabs->tabText(1).endsWith(QLatin1Char('*')));
    QVERIFY2(window.saveWorkspaceFile(path, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(1).endsWith(QLatin1Char('*')));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QJsonArray entries = QJsonDocument::fromJson(file.readAll())
        .object().value(QStringLiteral("workflows")).toArray();
    QCOMPARE(entries.size(), 2);
    QCOMPARE(entries.at(0).toObject().value(QStringLiteral("workflowId")).toString(),
             QStringLiteral("binary"));
    QCOMPARE(entries.at(1).toObject().value(QStringLiteral("workflowId")).toString(),
             QStringLiteral("binary"));
    QCOMPARE(entries.at(0).toObject().value(QStringLiteral("state")).toObject()
                 .value(QStringLiteral("binaryLeftPath")).toString(),
             QStringLiteral("C:/sessions/binary-first.bin"));
    QCOMPARE(entries.at(1).toObject().value(QStringLiteral("state")).toObject()
                 .value(QStringLiteral("binaryLeftPath")).toString(),
             QStringLiteral("C:/sessions/binary-second.bin"));

    CompareWindow restored;
    restored.show();
    QVERIFY2(restored.loadWorkspaceFile(path, &error), qPrintable(error));
    QStackedWidget* restoredStack = restored.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* restoredTabs = restored.findChild<QTabBar*>(
        QStringLiteral("sessionTabs"));
    QVERIFY(restoredStack != 0);
    QVERIFY(restoredTabs != 0);
    QCOMPARE(restoredTabs->currentIndex(), 1);
    QLineEdit* restoredLeft1 = restoredStack->currentWidget()->findChild<QLineEdit*>(
        QStringLiteral("binaryLeftPath"));
    QVERIFY(restoredLeft1 != 0);
    QCOMPARE(restoredLeft1->text(),
             QStringLiteral("C:/sessions/binary-second.bin"));
    restoredTabs->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QLineEdit* restoredLeft0 = restoredStack->currentWidget()->findChild<QLineEdit*>(
        QStringLiteral("binaryLeftPath"));
    QVERIFY(restoredLeft0 != 0);
    QCOMPARE(restoredLeft0->text(),
             QStringLiteral("C:/sessions/binary-first.bin"));
}

void WindowTests::binaryClose()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    for (const QString& path : {leftPath, rightPath}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(QByteArray::fromHex("00112233")),
                 static_cast<qint64>(4));
    }

    CompareWindow window;
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != 0);
    QVERIFY(tabs != 0);
    QWidget* binaryPage = stack->currentWidget();
    QLineEdit* binaryLeftPath = binaryPage->findChild<QLineEdit*>(
        QStringLiteral("binaryLeftPath"));
    HexViewWidget* leftHex = binaryPage->findChild<HexViewWidget*>(
        QStringLiteral("leftHexView"));
    QVERIFY(binaryLeftPath != 0);
    QVERIFY(leftHex != 0);
    binaryLeftPath->setText(QStringLiteral("C:/sessions/original.bin"));
    leftHex->setFiles(leftPath, rightPath, 0, 0, 0);
    QVERIFY(leftHex->replaceByte(0, 0xAA));
    QVERIFY(leftHex->hasEdits());

    // Independent binary tabs allow returning to Home or opening another binary session
    // while preserving unsaved edits on tab 0 in the background.
    window.showWorkbench();
    QVERIFY(stack->currentWidget() != binaryPage);
    QVERIFY(leftHex->hasEdits());

    bincompare::CompareSession savedSession;
    savedSession.leftPath = QStringLiteral("C:/sessions/replacement.bin");
    const QString sessionPath = directory.filePath(QStringLiteral("replacement.bfcsession"));
    QString error;
    QVERIFY2(bincompare::saveCompareSession(sessionPath, savedSession, &error),
             qPrintable(error));
    QVERIFY(window.openStartupArguments(QStringList() << sessionPath));
    QCOMPARE(tabs->count(), 2);
    QCOMPARE(binaryLeftPath->text(), QStringLiteral("C:/sessions/original.bin"));
    QVERIFY(leftHex->hasEdits());

    // Closing the window while a background binary tab has unsaved edits must prompt and stay open on Cancel.
    QCloseEvent bgCloseEvent;
    nextMessageBox(QMessageBox::No);
    QCoreApplication::sendEvent(&window, &bgCloseEvent);
    QVERIFY(!bgCloseEvent.isAccepted());
    QVERIFY(leftHex->hasEdits());

    leftHex->clearView();
    window.launchWorkflow(QStringLiteral("text"));
    QWidget* firstTextPage = stack->currentWidget();
    TextCompareDialog* firstTextDialog = qobject_cast<TextCompareDialog*>(firstTextPage);
    QVERIFY(firstTextDialog != 0);
    QPushButton* firstCancelButton = firstTextPage->findChild<QPushButton*>(
        QStringLiteral("textCancelButton"));
    QVERIFY(firstCancelButton != 0);
    QVERIFY(!firstTextDialog->isComparisonRunning());
    window.launchWorkflow(QStringLiteral("text"));
    QWidget* secondTextPage = stack->currentWidget();
    TextCompareDialog* secondTextDialog = qobject_cast<TextCompareDialog*>(secondTextPage);
    QVERIFY(secondTextPage != firstTextPage);
    QVERIFY(secondTextDialog != 0);
    QPushButton* secondCancelButton = secondTextPage->findChild<QPushButton*>(
        QStringLiteral("textCancelButton"));
    QVERIFY(secondCancelButton != 0);
    const QString textLeftPath = directory.filePath(QStringLiteral("running-left.txt"));
    const QString textRightPath = directory.filePath(QStringLiteral("running-right.txt"));
    QByteArray textLeftData(64 * 1024 * 1024, 'a');
    QByteArray textRightData = textLeftData;
    textRightData[textRightData.size() - 1] = 'b';
    QVERIFY(writeTestFile(textLeftPath, textLeftData));
    QVERIFY(writeTestFile(textRightPath, textRightData));
    secondTextDialog->setInputPath(false, textLeftPath);
    secondTextDialog->setInputPath(true, textRightPath);
    secondTextDialog->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(secondTextDialog->isComparisonRunning(), 5000);
    QVERIFY(secondCancelButton->isEnabled());

    const QString workspacePath = directory.filePath(QStringLiteral("running.bfcworkspace"));
    error.clear();
    QVERIFY(!window.saveWorkspaceFile(workspacePath, &error));
    QVERIFY(error.contains(QString::fromUtf8("运行")));
    QVERIFY(!QFileInfo::exists(workspacePath));

    QCloseEvent closeEvent;
    nextMessageBox(QMessageBox::Yes);
    QCoreApplication::sendEvent(&window, &closeEvent);
    QVERIFY(!closeEvent.isAccepted());
    QVERIFY(window.isVisible());
}

void WindowTests::sessionLimit()
{
    CompareWindow window;
    window.show();
    for (int index = 0; index < 64; ++index) {
        window.launchWorkflow(QStringLiteral("binary"));
    }
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != 0);
    QCOMPARE(tabs->count(), 64);

    QString warningTitle;
    QString warningMessage;
    nextMessageBox(QMessageBox::Ok, &warningTitle, &warningMessage);
    window.launchWorkflow(QStringLiteral("binary"));
    QCOMPARE(tabs->count(), 64);
    QCOMPARE(warningTitle, QString::fromUtf8("无法新建会话"));
    QVERIFY(warningMessage.contains(QString::fromUtf8("最多只能打开 64 个会话")));
}

void WindowTests::dirtyReplace()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("replacement.bfcworkspace"));

    CompareWindow source;
    source.launchWorkflow(QStringLiteral("text"));
    QString error;
    QVERIFY2(source.saveWorkspaceFile(path, &error), qPrintable(error));

    CompareWindow target;
    target.show();
    target.launchWorkflow(QStringLiteral("text"));
    QTabBar* tabs = target.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QComboBox* leftPath = target.findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QVERIFY(tabs != 0);
    QVERIFY(leftPath != 0);
    leftPath->setCurrentText(QStringLiteral("C:/sessions/keep-dirty.txt"));
    QVERIFY(tabs->tabText(0).endsWith(QLatin1Char('*')));

    nextMessageBox(QMessageBox::No);
    error = QStringLiteral("not-cleared");
    QVERIFY(!target.loadWorkspaceFile(path, &error));
    QVERIFY(error.isEmpty());
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(leftPath->currentText(), QStringLiteral("C:/sessions/keep-dirty.txt"));

    nextMessageBox(QMessageBox::Yes);
    QVERIFY2(target.loadWorkspaceFile(path, &error), qPrintable(error));
    QCOMPARE(tabs->count(), 1);
    QVERIFY(!tabs->tabText(0).endsWith(QLatin1Char('*')));
    QCOMPARE(target.findChild<QComboBox*>(QStringLiteral("textLeftPath"))
                 ->currentText(),
             QString());
}

void WindowTests::startupRestore()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString leftFile = directory.filePath(QStringLiteral("left.bin"));
    const QString rightFile = directory.filePath(QStringLiteral("right.bin"));
    for (const QString& path : {leftFile, rightFile}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(QByteArray("startup")), static_cast<qint64>(7));
    }

    CompareWindow window;
    window.resize(1200, 720);
    window.show();
    QVERIFY(window.openStartupArguments(QStringList() << leftFile << rightFile));
    QCoreApplication::processEvents();
    QProgressBar* startupProgress = window.findChild<QProgressBar*>(
        QStringLiteral("binaryProgressBar"));
    QVERIFY(startupProgress != 0);
    QTRY_COMPARE(startupProgress->value(), startupProgress->maximum());
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->text(),
             QDir::toNativeSeparators(leftFile));
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->text(),
             QDir::toNativeSeparators(rightFile));
    QCOMPARE(window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))
                 ->currentWidget()->objectName(),
             QStringLiteral("binaryWorkflowPage"));

    const QString captureDirectory = qEnvironmentVariable("BFC_V359_CAPTURE_DIR");
    if (!captureDirectory.isEmpty()) {
        QVERIFY(QDir().mkpath(captureDirectory));
        QVERIFY(window.grab().save(QDir(captureDirectory).filePath(
            QStringLiteral("startup_files.png"))));
    }

    const QString leftFolder = directory.filePath(QStringLiteral("left-folder"));
    const QString rightFolder = directory.filePath(QStringLiteral("right-folder"));
    QVERIFY(QDir().mkpath(leftFolder));
    QVERIFY(QDir().mkpath(rightFolder));
    QVERIFY(window.openStartupArguments(QStringList() << leftFolder << rightFolder));
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("folderLeftPath"))->text(),
             QDir::toNativeSeparators(leftFolder));
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("folderRightPath"))->text(),
             QDir::toNativeSeparators(rightFolder));
    QCoreApplication::processEvents();
    if (!captureDirectory.isEmpty()) {
        QVERIFY(window.grab().save(QDir(captureDirectory).filePath(
            QStringLiteral("startup_folders.png"))));
    }

    bincompare::CompareSession session;
    session.leftPath = leftFile;
    session.rightPath = rightFile;
    session.startOffsetA = 3;
    session.startOffsetB = 5;
    const QString sessionPath = directory.filePath(QStringLiteral("startup.bfcsession"));
    QString error;
    QVERIFY2(bincompare::saveCompareSession(sessionPath, session, &error), qPrintable(error));
    QVERIFY(window.openStartupArguments(QStringList() << sessionPath));
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->text(), leftFile);
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->text(), rightFile);
    QCoreApplication::processEvents();
    if (!captureDirectory.isEmpty()) {
        QVERIFY(window.grab().save(QDir(captureDirectory).filePath(
            QStringLiteral("startup_session.png"))));
    }

    QVERIFY(!window.openStartupArguments(QStringList() << leftFile));
    QVERIFY(!window.openStartupArguments(QStringList() << leftFile << leftFolder));
    QVERIFY(!window.openStartupArguments(QStringList()
                                         << leftFile << rightFile << sessionPath));

    // V5.4-3: Explorer / CLI two-file smart routing by extension
    const QString leftTxt = directory.filePath(QStringLiteral("route_left.txt"));
    const QString rightTxt = directory.filePath(QStringLiteral("route_right.txt"));
    const QString leftCsv = directory.filePath(QStringLiteral("route_left.csv"));
    const QString rightCsv = directory.filePath(QStringLiteral("route_right.csv"));
    for (const QString& p : {leftTxt, rightTxt}) {
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("hello\n");
    }
    for (const QString& p : {leftCsv, rightCsv}) {
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("id,v\n1,a\n");
    }
    QVERIFY(window.openExplorerComparison(QStringList() << leftTxt << rightTxt));
    QCOMPARE(window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))
                 ->currentWidget()->objectName(),
             QStringLiteral("textWorkflowPage"));
    QVERIFY(window.openExplorerComparison(QStringList() << leftCsv << rightCsv));
    QCOMPARE(window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))
                 ->currentWidget()->objectName(),
             QStringLiteral("tableWorkflowPage"));
}

void WindowTests::startupPage()
{
    const QString prevStartup = apptheme::startupPage();
    auto restoreStartup = qScopeGuard([prevStartup]() {
        apptheme::setStartupPage(prevStartup);
    });
    apptheme::setStartupPage(QStringLiteral("home"));

    QSettings settings(QSettings::defaultFormat(),
                       QSettings::UserScope,
                       QStringLiteral("LiHao"),
                       QStringLiteral("Compare"));
    settings.remove(QStringLiteral("home/autoSession"));
    settings.sync();

    CompareWindow freshWindow;
    freshWindow.show();
    QVERIFY(freshWindow.openStartupArguments(QStringList()));
    QStackedWidget* freshStack = freshWindow.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* freshTabs = freshWindow.findChild<QTabBar*>(
        QStringLiteral("sessionTabs"));
    QVERIFY(freshStack != 0);
    QVERIFY(freshTabs != 0);
    QCOMPARE(freshStack->currentWidget()->objectName(),
             QStringLiteral("workbenchPage"));
    QCOMPARE(freshTabs->count(), 0);
    freshWindow.launchWorkflow(QStringLiteral("binary"));
    QCOMPARE(freshStack->currentWidget()->objectName(),
             QStringLiteral("binaryWorkflowPage"));
    QCOMPARE(freshTabs->count(), 1);
    QCOMPARE(freshWindow.findChild<QLineEdit*>(
                 QStringLiteral("binaryLeftPath"))->text(),
             QString());
    QCOMPARE(freshWindow.findChild<QLineEdit*>(
                 QStringLiteral("binaryRightPath"))->text(),
             QString());
    freshWindow.showWorkbench();
    QCOMPARE(freshStack->currentWidget()->objectName(),
             QStringLiteral("workbenchPage"));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftFile = directory.filePath(QStringLiteral("recent-left.bin"));
    const QString rightFile = directory.filePath(QStringLiteral("recent-right.bin"));
    for (const QString& path : {leftFile, rightFile}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(QByteArray("recent")), static_cast<qint64>(6));
    }

    settings.setValue(QStringLiteral("home/autoSession/enabled"), true);
    settings.setValue(QStringLiteral("home/autoSession/leftPath"), leftFile);
    settings.setValue(QStringLiteral("home/autoSession/rightPath"), rightFile);
    settings.setValue(QStringLiteral("home/autoSession/startOffsetA"),
                      QStringLiteral("7"));
    settings.setValue(QStringLiteral("home/autoSession/startOffsetB"),
                      QStringLiteral("9"));
    settings.setValue(QStringLiteral("home/autoSession/compareLength"),
                      QStringLiteral("11"));
    settings.setValue(QStringLiteral("home/autoSession/lineBytes"), 32);
    settings.setValue(QStringLiteral("home/autoSession/blockSizeMb"), 16);
    settings.setValue(QStringLiteral("home/autoSession/maxDifferences"),
                      QStringLiteral("123"));
    settings.setValue(QStringLiteral("home/autoSession/showAllDifferences"), false);
    settings.setValue(QStringLiteral("home/autoSession/stopAtMaxDifferences"), true);
    settings.sync();

    apptheme::setStartupPage(QStringLiteral("binary"));
    CompareWindow recentWindow;
    recentWindow.show();
    QVERIFY(recentWindow.openStartupArguments(QStringList()));
    QStackedWidget* recentStack = recentWindow.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(recentStack != 0);
    QCOMPARE(recentStack->currentWidget()->objectName(),
             QStringLiteral("binaryWorkflowPage"));
    QCOMPARE(recentWindow.findChild<QLineEdit*>(
                 QStringLiteral("binaryLeftPath"))->text(), QString());
    QCOMPARE(recentWindow.findChild<QLineEdit*>(
                 QStringLiteral("binaryRightPath"))->text(), QString());
    const QString recentStatus = recentWindow.findChild<QLabel*>(
        QStringLiteral("binaryStatusLabel"))->text();
    QVERIFY(recentStatus.contains(QString::fromUtf8("请选择左右文件")));
}

void WindowTests::workspaceRoundTrip()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString workspacePath = directory.filePath(
        QStringLiteral("complete.bfcworkspace"));

    CompareWindow source;
    source.resize(1180, 760);
    source.show();
    QTabBar* sourceTabs = source.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(sourceTabs != 0);
    int tableSessionIndex = -1;
    const QStringList workflows = {
        QStringLiteral("binary"),
        QStringLiteral("folder"),
        QStringLiteral("text"),
        QStringLiteral("merge"),
        QStringLiteral("foldermerge"),
        QStringLiteral("image"),
        QStringLiteral("archive"),
        QStringLiteral("table"),
        QStringLiteral("executable"),
        QStringLiteral("media"),
        QStringLiteral("registry")
    };
    for (const QString& workflow : workflows) {
        source.launchWorkflow(workflow);
        if (workflow == QLatin1String("table")) {
            tableSessionIndex = sourceTabs->currentIndex();
        }
    }
    QVERIFY(tableSessionIndex >= 0);

    sourceTabs->setCurrentIndex(0);
    QCoreApplication::processEvents();
    source.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->setText(
        QString::fromUtf8("C:/数据/左.bin"));
    source.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->setText(
        QString::fromUtf8("D:/数据/右.bin"));
    source.findChild<QLineEdit*>(QStringLiteral("binaryStartOffsetA"))->setText(
        QStringLiteral("123456789012345"));
    source.findChild<QLineEdit*>(QStringLiteral("folderIncludePatterns"))->setText(
        QStringLiteral("*.cpp;*.h"));
    source.findChild<QCheckBox*>(QStringLiteral("folderExactContent"))->setChecked(true);
    source.findChild<QComboBox*>(QStringLiteral("textLeftPath"))->setCurrentText(
        QStringLiteral("C:/text/left.txt"));
    source.findChild<QComboBox*>(QStringLiteral("textRightPath"))->setCurrentText(
        QStringLiteral("D:/text/right.txt"));
    source.findChild<QCheckBox*>(QStringLiteral("textIgnoreWhitespace"))
        ->setChecked(true);
    source.findChild<QCheckBox*>(QStringLiteral("textIgnoreCase"))->setChecked(true);
    source.findChild<QSpinBox*>(QStringLiteral("textMaxDifferences"))->setValue(4321);
    source.findChild<QCheckBox*>(QStringLiteral("textStopAtMaxDifferences"))
        ->setChecked(true);
    source.findChild<QLineEdit*>(QStringLiteral("basePathEdit"))->setText(
        QStringLiteral("C:/merge/base.txt"));
    source.findChild<QSpinBox*>(QStringLiteral("mergeLookahead"))->setValue(300);
    source.findChild<QSpinBox*>(QStringLiteral("imageTolerance"))->setValue(17);
    source.findChild<QCheckBox*>(QStringLiteral("archiveCompareTimestamps"))
        ->setChecked(false);
    source.findChild<QComboBox*>(QStringLiteral("tableDelimiter"))->setCurrentIndex(3);
    source.findChild<QSpinBox*>(QStringLiteral("tableMaxDifferences"))->setValue(4321);
    source.findChild<QCheckBox*>(QStringLiteral("executableDifferencesOnly"))
        ->setChecked(true);
    source.findChild<QCheckBox*>(QStringLiteral("mediaDifferencesOnly"))
        ->setChecked(true);
    source.findChild<QSpinBox*>(QStringLiteral("registrySortMemory"))->setValue(96);
    sourceTabs->setCurrentIndex(tableSessionIndex);
    QCoreApplication::processEvents();
    QVERIFY(source.styleSheet().contains(QStringLiteral("QTabBar#sessionTabs")));

    QString error;
    QVERIFY2(source.saveWorkspaceFile(workspacePath, &error), qPrintable(error));

    CompareWindow restored;
    restored.show();
    QVERIFY2(restored.loadWorkspaceFile(workspacePath, &error), qPrintable(error));
    QStackedWidget* stack = restored.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* restoredTabs = restored.findChild<QTabBar*>(
        QStringLiteral("sessionTabs"));
    QVERIFY(stack != 0);
    QVERIFY(restoredTabs != 0);
    QCOMPARE(stack->count(), workflows.size() + 1);
    QCOMPARE(stack->currentWidget()->objectName(), QStringLiteral("tableWorkflowPage"));
    QVERIFY(restored.styleSheet().contains(QStringLiteral("QTabBar#sessionTabs")));
    restoredTabs->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QCOMPARE(restored.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->text(),
             QString::fromUtf8("C:/数据/左.bin"));
    QCOMPARE(restored.findChild<QLineEdit*>(QStringLiteral("binaryStartOffsetA"))->text(),
             QStringLiteral("123456789012345"));
    restoredTabs->setCurrentIndex(tableSessionIndex);
    QCoreApplication::processEvents();
    QCOMPARE(restored.findChild<QLineEdit*>(QStringLiteral("folderIncludePatterns"))->text(),
             QStringLiteral("*.cpp;*.h"));
    QVERIFY(restored.findChild<QCheckBox*>(QStringLiteral("folderExactContent"))
                ->isChecked());
    QCOMPARE(restored.findChild<QComboBox*>(QStringLiteral("textLeftPath"))->currentText(),
             QStringLiteral("C:/text/left.txt"));
    QCOMPARE(restored.findChild<QComboBox*>(QStringLiteral("textRightPath"))->currentText(),
             QStringLiteral("D:/text/right.txt"));
    QVERIFY(restored.findChild<QCheckBox*>(QStringLiteral("textIgnoreWhitespace"))
                ->isChecked());
    QVERIFY(restored.findChild<QCheckBox*>(QStringLiteral("textIgnoreCase"))->isChecked());
    QCOMPARE(restored.findChild<QSpinBox*>(QStringLiteral("textMaxDifferences"))->value(),
             4321);
    QVERIFY(restored.findChild<QCheckBox*>(QStringLiteral("textStopAtMaxDifferences"))
                ->isChecked());
    QCOMPARE(restored.findChild<QLineEdit*>(QStringLiteral("basePathEdit"))->text(),
             QStringLiteral("C:/merge/base.txt"));
    QCOMPARE(restored.findChild<QSpinBox*>(QStringLiteral("mergeLookahead"))->value(), 300);
    QCOMPARE(restored.findChild<QSpinBox*>(QStringLiteral("imageTolerance"))->value(), 17);
    QVERIFY(!restored.findChild<QCheckBox*>(
                QStringLiteral("archiveCompareTimestamps"))->isChecked());
    QCOMPARE(restored.findChild<QComboBox*>(QStringLiteral("tableDelimiter"))
                 ->currentIndex(),
             3);
    QCOMPARE(restored.findChild<QSpinBox*>(QStringLiteral("tableMaxDifferences"))->value(),
             4321);
    QVERIFY(restored.findChild<QCheckBox*>(
                QStringLiteral("executableDifferencesOnly"))->isChecked());
    QVERIFY(restored.findChild<QCheckBox*>(
                QStringLiteral("mediaDifferencesOnly"))->isChecked());
    QCOMPARE(restored.findChild<QSpinBox*>(QStringLiteral("registrySortMemory"))->value(),
             96);
    QVERIFY(restored.findChild<QAction*>(QStringLiteral("saveWorkspaceAction")) != 0);
    QVERIFY(restored.findChild<QAction*>(QStringLiteral("loadWorkspaceAction")) != 0);

    QFile validFile(workspacePath);
    QVERIFY(validFile.open(QIODevice::ReadOnly));
    QJsonDocument document = QJsonDocument::fromJson(validFile.readAll());
    validFile.close();
    QJsonObject root = document.object();
    QVERIFY(!root.contains(QStringLiteral("darkTheme")));
    QJsonArray entries = root.value(QStringLiteral("workflows")).toArray();
    QJsonObject binaryEntry = entries.at(0).toObject();
    QJsonObject binaryState = binaryEntry.value(QStringLiteral("state")).toObject();
    binaryState.remove(QStringLiteral("binaryLineBytes"));
    binaryEntry.insert(QStringLiteral("state"), binaryState);
    entries.replace(0, binaryEntry);
    root.insert(QStringLiteral("workflows"), entries);
    const QString corruptPath = directory.filePath(
        QStringLiteral("missing-state.bfcworkspace"));
    QFile corruptFile(corruptPath);
    QVERIFY(corruptFile.open(QIODevice::WriteOnly));
    QVERIFY(corruptFile.write(QJsonDocument(root).toJson()) > 0);
    corruptFile.close();

    restored.launchWorkflow(QStringLiteral("folder"));
    restored.findChild<QLineEdit*>(QStringLiteral("folderLeftPath"))->setText(
        QStringLiteral("KEEP-CURRENT-WORKSPACE"));
    const int pageCountBeforeFailure = stack->count();
    QVERIFY(!restored.loadWorkspaceFile(corruptPath, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(stack->count(), pageCountBeforeFailure);
    QCOMPARE(stack->currentWidget()->objectName(), QStringLiteral("folderWorkflowPage"));
    QCOMPARE(restored.findChild<QLineEdit*>(QStringLiteral("folderLeftPath"))->text(),
             QStringLiteral("KEEP-CURRENT-WORKSPACE"));

    CompareWindow startupWindow;
    startupWindow.show();
    QVERIFY(startupWindow.openStartupArguments(QStringList() << workspacePath));
    QCOMPARE(startupWindow.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))
                 ->currentWidget()->objectName(),
             QStringLiteral("tableWorkflowPage"));

    const QString emptyWorkspacePath = directory.filePath(
        QStringLiteral("empty.bfcworkspace"));
    CompareWindow emptySource;
    QVERIFY2(emptySource.saveWorkspaceFile(emptyWorkspacePath, &error),
             qPrintable(error));
    CompareWindow emptyRestored;
    emptyRestored.launchWorkflow(QStringLiteral("text"));
    QVERIFY2(emptyRestored.loadWorkspaceFile(emptyWorkspacePath, &error),
             qPrintable(error));
    QTabBar* emptyTabs = emptyRestored.findChild<QTabBar*>(
        QStringLiteral("sessionTabs"));
    QStackedWidget* emptyStack = emptyRestored.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(emptyTabs != 0);
    QVERIFY(emptyStack != 0);
    QCOMPARE(emptyTabs->count(), 0);
    QCOMPARE(emptyStack->currentWidget()->objectName(), QStringLiteral("workbenchPage"));
    emptyRestored.launchWorkflow(QStringLiteral("binary"));
    QCOMPARE(emptyTabs->count(), 1);
    QCOMPARE(emptyStack->currentWidget()->objectName(),
             QStringLiteral("binaryWorkflowPage"));
}

void WindowTests::initTestCase()
{
    QVERIFY(settingsDirectory_.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,
                       QSettings::UserScope,
                       settingsDirectory_.path());
    QSettings settings(QSettings::defaultFormat(),
                       QSettings::UserScope,
                       QStringLiteral("LiHao"),
                       QStringLiteral("Compare"));
    settings.clear();
    settings.sync();
}

void WindowTests::sessionCrudLock()
{
    QSettings settings(QSettings::defaultFormat(),
                       QSettings::UserScope,
                       QStringLiteral("LiHao"),
                       QStringLiteral("Compare"));
    settings.remove(QStringLiteral("home/savedSessionPaths"));
    settings.sync();

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString sessionPath = directory.filePath(
        QStringLiteral("text-session.bfcsession"));

    CompareWindow window;
    window.launchWorkflow(QStringLiteral("text"));
    QComboBox* leftPath = window.findChild<QComboBox*>(
        QStringLiteral("textLeftPath"));
    QComboBox* rightPath = window.findChild<QComboBox*>(
        QStringLiteral("textRightPath"));
    QVERIFY(leftPath != 0);
    QVERIFY(rightPath != 0);
    leftPath->setCurrentText(QStringLiteral("C:/sessions/left.txt"));
    rightPath->setCurrentText(QStringLiteral("D:/sessions/right.txt"));

    QString error;
    QVERIFY2(window.saveCurrentSessionFile(sessionPath, true, &error),
             qPrintable(error));
    QVERIFY(QFileInfo::exists(sessionPath));
    bincompare::WorkflowSession saved;
    QVERIFY2(bincompare::loadWorkflowSession(sessionPath, &saved, &error),
             qPrintable(error));
    QCOMPARE(saved.workflowId, QStringLiteral("text"));
    QCOMPARE(saved.state.value(QStringLiteral("textLeftPath")).toString(),
             QStringLiteral("C:/sessions/left.txt"));
    QVERIFY(!saved.locked);

    QCOMPARE(window.savedSessionEntries().size(), 1);
    QVERIFY2(window.lockSaved(0, true, &error), qPrintable(error));
    QVERIFY2(bincompare::loadWorkflowSession(sessionPath, &saved, &error),
             qPrintable(error));
    QVERIFY(saved.locked);

    leftPath->setCurrentText(QStringLiteral("C:/sessions/changed.txt"));
    QVERIFY(!window.saveCurrentSessionFile(sessionPath, false, &error));
    QVERIFY(error.contains(QString::fromUtf8("已锁定")));
    QVERIFY(!window.renameSavedSession(0, QString::fromUtf8("重命名文本会话"), &error));
    QVERIFY(error.contains(QString::fromUtf8("已锁定")));
    QVERIFY(!window.removeSavedSession(0, &error));
    QVERIFY(error.contains(QString::fromUtf8("已锁定")));

    QVERIFY2(window.lockSaved(0, false, &error), qPrintable(error));
    QVERIFY2(window.renameSavedSession(0, QString::fromUtf8("重命名文本会话"), &error),
             qPrintable(error));
    QVERIFY2(bincompare::loadWorkflowSession(sessionPath, &saved, &error),
             qPrintable(error));
    QCOMPARE(saved.title, QString::fromUtf8("重命名文本会话"));
    QVERIFY(!saved.locked);

    window.showWorkbench();
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(stack != 0);
    QQuickWidget* navigation = qobject_cast<QQuickWidget*>(stack->currentWidget());
    QVERIFY(navigation != 0);
    QVERIFY(navigation->rootObject() != 0);
    QCOMPARE(navigation->rootObject()->property("savedSessionCount").toInt(), 1);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeSessionSearch")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeRenameSelectedSession")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeLockSelectedSession")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeDeleteSelectedSession")) != 0);
    navigation->rootObject()->setProperty("sessionSearchText",
                                          QString::fromUtf8("不存在"));
    QTRY_COMPARE(navigation->rootObject()->property("savedSessionCount").toInt(), 0);
    navigation->rootObject()->setProperty("sessionSearchText",
                                          QString::fromUtf8("文本"));
    QTRY_COMPARE(navigation->rootObject()->property("savedSessionCount").toInt(), 1);

    CompareWindow restored;
    QVERIFY2(restored.loadSessionFile(sessionPath, &error), qPrintable(error));
    QTabBar* tabs = restored.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != 0);
    QCOMPARE(tabs->count(), 1);
    QVERIFY(tabs->tabText(0).contains(QString::fromUtf8("重命名文本会话")));
    QComboBox* restoredLeft = restored.findChild<QComboBox*>(
        QStringLiteral("textLeftPath"));
    QVERIFY(restoredLeft != 0);
    QCOMPARE(restoredLeft->currentText(), QStringLiteral("C:/sessions/left.txt"));
    TextCompareDialog* restoredTextPage = qobject_cast<TextCompareDialog*>(
        restored.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))
            ->currentWidget());
    QVERIFY(restoredTextPage != 0);
    const texttask::TextSessionState restoredTextState = restoredTextPage->sessionState();
    QCOMPARE(restoredTextState.sessionOrigin, texttask::TextSessionOrigin::SavedSession);
    QCOMPARE(restoredTextState.leftInputOrigin, texttask::TextInputOrigin::Unknown);
    QCOMPARE(restoredTextState.rightInputOrigin, texttask::TextInputOrigin::Unknown);

    QVERIFY2(window.removeSavedSession(0, &error), qPrintable(error));
    QCOMPARE(window.savedSessionEntries().size(), 0);
    QVERIFY(QFileInfo::exists(sessionPath));
}

void WindowTests::exposesComparisonWorkspace()
{
    CompareWindow window;
    window.resize(920, 680);
    window.launchWorkflow(QStringLiteral("binary"));
    window.show();
    QCoreApplication::processEvents();

    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != 0);
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(tabs->tabText(0), QString::fromUtf8("二进制比较"));
    QVERIFY(tabs->isVisible());

    QCOMPARE(window.findChild<QToolBar*>(QStringLiteral("mainToolBar")), nullptr);
    TitleBar* titleBar = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
    QMenuBar* menuBar = window.findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
    ResponsiveCommandBar* binaryBar = window.findChild<ResponsiveCommandBar*>(
        QStringLiteral("binaryCommandBar"));
    QVERIFY(titleBar != 0 && titleBar->isVisible() && titleBar->height() == 38);
    QVERIFY(menuBar != 0);
    QVERIFY(binaryBar != 0 && binaryBar->isVisible());

    QVERIFY(window.findChild<QFrame*>(QStringLiteral("legendFrame")) != 0);
    QVERIFY(window.findChild<QFrame*>(QStringLiteral("legendFrame"))->maximumHeight() <= 22);
    QSplitter* comparisonSplitter = window.findChild<QSplitter*>(
        QStringLiteral("comparisonSplitter"));
    QVERIFY(comparisonSplitter != 0);
    QSplitter* binaryMainSplitter = window.findChild<QSplitter*>(
        QStringLiteral("binaryMainSplitter"));
    QVERIFY(binaryMainSplitter != 0);
    QCOMPARE(binaryMainSplitter->count(), 2);
    QCOMPARE(binaryMainSplitter->widget(0),
             window.findChild<QWidget*>(QStringLiteral("binaryDifferenceOverview")));
    QCOMPARE(binaryMainSplitter->widget(1), comparisonSplitter);
    QVERIFY(binaryMainSplitter->widget(1)->width()
            > binaryMainSplitter->widget(0)->width() * 20);
    QVERIFY(binaryMainSplitter->widget(0)->maximumWidth() <= 30);
    QVERIFY(window.findChild<QWidget*>(QStringLiteral("binaryLeftContentPane")) != 0);
    QVERIFY(window.findChild<QWidget*>(QStringLiteral("binaryRightContentPane")) != 0);
    QCOMPARE(window.findChildren<HexViewWidget*>().size(), 2);
    QCOMPARE(window.findChildren<QLabel*>(QStringLiteral("paneInfoLabel")).size(), 2);
    QCOMPARE(window.findChildren<QLabel*>(QStringLiteral("sideBadge")).size(), 2);
    QVERIFY(window.styleSheet().contains(QStringLiteral("QTabBar#sessionTabs")));
    QVERIFY(window.styleSheet().contains(QStringLiteral("QLabel#paneInfoLabel")));
    QVERIFY(window.styleSheet().contains(QStringLiteral("sectionToggle")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QLineEdit:hover:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QLineEdit:focus:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QLineEdit:disabled")));
    QVERIFY(window.styleSheet().lastIndexOf(QStringLiteral("QLineEdit:disabled"))
            > window.styleSheet().lastIndexOf(
                QStringLiteral("QLineEdit:focus:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QComboBox:hover:enabled, QSpinBox:hover:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QComboBox:focus:enabled, QSpinBox:focus:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QComboBox:disabled, QSpinBox:disabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QCheckBox:hover:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QCheckBox:focus:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QCheckBox:disabled")));
    QVERIFY(!window.styleSheet().contains(QStringLiteral("QCheckBox::indicator")));
    QVERIFY(window.styleSheet().lastIndexOf(QStringLiteral("QCheckBox:disabled"))
            > window.styleSheet().lastIndexOf(
                QStringLiteral("QCheckBox:focus:enabled")));
    QVERIFY(window.styleSheet().lastIndexOf(
                QStringLiteral("QComboBox:disabled, QSpinBox:disabled"))
            > window.styleSheet().lastIndexOf(
                QStringLiteral("QComboBox:focus:enabled, QSpinBox:focus:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QWidget#mainTitleBar")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QAbstractButton[filterPill=\"true\"]:checked:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QWidget#sessionStatusBar QLabel[statusRole=\"true\"]")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QWidget QToolButton { min-height: 24px;")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QWidget QToolButton:hover:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QWidget QToolButton:pressed:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QWidget QToolButton:checked:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QWidget QToolButton:disabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QToolButton[sectionToggle=\"true\"]:pressed:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QToolButton[sectionToggle=\"true\"]:checked:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QToolButton[sectionToggle=\"true\"]:disabled")));
    QVERIFY(!window.styleSheet().startsWith(QStringLiteral("QToolButton {")));
    QVERIFY(!window.styleSheet().contains(QStringLiteral("}QToolButton {")));
    QVERIFY(window.styleSheet().lastIndexOf(
                QStringLiteral("QWidget QToolButton:disabled"))
            > window.styleSheet().lastIndexOf(
                QStringLiteral("QWidget QToolButton:checked:enabled")));
    QVERIFY(window.styleSheet().lastIndexOf(
                QStringLiteral("QToolButton[sectionToggle=\"true\"]:disabled"))
            > window.styleSheet().lastIndexOf(
                QStringLiteral("QToolButton[sectionToggle=\"true\"]:checked:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QPushButton#primaryButton:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QPushButton#primaryButton:pressed:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QPushButton#cancelButton:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QPushButton[primaryAction=\"true\"]:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QPushButton[primaryAction=\"true\"]:pressed:enabled")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QPushButton[dangerAction=\"true\"]:pressed:enabled")));
    QVERIFY(window.styleSheet().lastIndexOf(QStringLiteral("QPushButton:disabled"))
            > window.styleSheet().lastIndexOf(
                QStringLiteral("QPushButton[primaryAction=\"true\"]:enabled")));
    QAction* differencesOnly = window.findChild<QAction*>(QStringLiteral("differencesOnlyAction"));
    QVERIFY(differencesOnly != 0);
    QVERIFY(differencesOnly->isCheckable());
    QAction* allAction = window.findChild<QAction*>(QStringLiteral("binaryAllAction"));
    QAction* rulesAction = window.findChild<QAction*>(QStringLiteral("binaryRulesAction"));
    QAction* formatAction = window.findChild<QAction*>(QStringLiteral("binaryFormatAction"));
    QVERIFY(allAction != 0 && allAction->isChecked());
    QCOMPARE(window.findChild<QAction*>(QStringLiteral("binarySameAction")), nullptr);
    QVERIFY(rulesAction != 0 && rulesAction->isEnabled());
    QVERIFY(formatAction != 0 && formatAction->isEnabled());
    QCOMPARE(window.findChild<QAction*>(QStringLiteral("binaryCopySectionAction")), nullptr);
    QAction* workbenchAction = window.findChild<QAction*>(
        QStringLiteral("workbenchAction"));
    QVERIFY(workbenchAction != 0);
    QVERIFY(titleBar->homeButton() != 0 && titleBar->menuButton() != 0);
    QVERIFY(binaryBar->findChild<QToolButton*>(QStringLiteral("binaryAllButton")) != 0);
    QVERIFY(binaryBar->findChild<QToolButton*>(QStringLiteral("binaryDiffsButton")) != 0);
    QVERIFY(binaryBar->findChild<QToolButton*>(QStringLiteral("binaryNextButton")) != 0);
    QVERIFY(binaryBar->findChild<QToolButton*>(QStringLiteral("binaryPrevButton")) != 0);
    QVERIFY(binaryBar->findChild<QToolButton*>(QStringLiteral("binaryRulesButton")) != 0);
    QVERIFY(binaryBar->findChild<QToolButton*>(QStringLiteral("binaryFormatButton")) != 0);
    QVERIFY(binaryBar->findChild<QToolButton*>(QStringLiteral("binaryReloadButton")) != 0);
    QVERIFY(window.findChild<QAction*>(QStringLiteral("replaceAction")) != 0);
    QVERIFY(window.findChild<QAction*>(QStringLiteral("replaceAllAction")) != 0);
    QVERIFY(window.findChild<QStackedWidget*>(QStringLiteral("workflowStack")) != 0);

    const QString binaryLayoutCapturePath = qEnvironmentVariable(
        "COMPARE_BINARY_LAYOUT_CAPTURE");
    if (!binaryLayoutCapturePath.isEmpty()) {
        const QString leftPath = settingsDirectory_.filePath(
            QStringLiteral("v36-binary-left.bin"));
        const QString rightPath = settingsDirectory_.filePath(
            QStringLiteral("v36-binary-right.bin"));
        QByteArray leftBytes;
        leftBytes.reserve(512);
        for (int i = 0; i < 512; ++i) {
            leftBytes.append(static_cast<char>(i % 256));
        }
        QByteArray rightBytes = leftBytes;
        rightBytes[16] = static_cast<char>(0xFF);
        rightBytes[128] = static_cast<char>(0x7E);
        rightBytes[384] = static_cast<char>(0x11);
        QFile leftFile(leftPath);
        QVERIFY(leftFile.open(QIODevice::WriteOnly));
        QCOMPARE(leftFile.write(leftBytes), static_cast<qint64>(leftBytes.size()));
        leftFile.close();
        QFile rightFile(rightPath);
        QVERIFY(rightFile.open(QIODevice::WriteOnly));
        QCOMPARE(rightFile.write(rightBytes), static_cast<qint64>(rightBytes.size()));
        rightFile.close();

        window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->setText(leftPath);
        window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->setText(rightPath);
        QPushButton* startButton = window.findChild<QPushButton*>(
            QStringLiteral("primaryButton"));
        QVERIFY(startButton != 0);
        startButton->click();
        DiffOverviewWidget* overview = window.findChild<DiffOverviewWidget*>(
            QStringLiteral("binaryDifferenceOverview"));
        QVERIFY(overview != 0);
        QTRY_VERIFY(overview->differenceCount() >= 1);
        QCoreApplication::processEvents();
        QVERIFY(window.grab().save(binaryLayoutCapturePath));
    }
}

void WindowTests::lightTheme()
{
    QTemporaryDir homeSessionDirectory;
    QVERIFY(homeSessionDirectory.isValid());
    const QString savedLeftPath = homeSessionDirectory.filePath(QStringLiteral("saved-left.bin"));
    const QString savedRightPath = homeSessionDirectory.filePath(QStringLiteral("saved-right.bin"));
    const QString autoLeftPath = homeSessionDirectory.filePath(QStringLiteral("auto-left.bin"));
    const QString autoRightPath = homeSessionDirectory.filePath(QStringLiteral("auto-right.bin"));
    for (const QString& path : {savedLeftPath, savedRightPath, autoLeftPath, autoRightPath}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(QByteArray("session")), static_cast<qint64>(7));
    }

    bincompare::CompareSession savedSession;
    savedSession.leftPath = savedLeftPath;
    savedSession.rightPath = savedRightPath;
    savedSession.startOffsetA = 4;
    savedSession.startOffsetB = 8;
    savedSession.compareLength = 128;
    savedSession.bookmarks.append(16);
    const QString savedSessionPath = homeSessionDirectory.filePath(
        QStringLiteral("daily-check.bfcsession"));
    QString sessionError;
    QVERIFY2(bincompare::saveCompareSession(savedSessionPath,
                                            savedSession,
                                            &sessionError),
             qPrintable(sessionError));
    {
        QSettings settings(QSettings::defaultFormat(),
                           QSettings::UserScope,
                           QStringLiteral("LiHao"),
                           QStringLiteral("Compare"));
        settings.setValue(QStringLiteral("home/savedSessionPaths"),
                          QStringList(savedSessionPath));
        settings.setValue(QStringLiteral("home/autoSession/enabled"), true);
        settings.setValue(QStringLiteral("home/autoSession/leftPath"), autoLeftPath);
        settings.setValue(QStringLiteral("home/autoSession/rightPath"), autoRightPath);
        settings.setValue(QStringLiteral("home/autoSession/startOffsetA"),
                          QStringLiteral("0"));
        settings.setValue(QStringLiteral("home/autoSession/startOffsetB"),
                          QStringLiteral("0"));
        settings.setValue(QStringLiteral("home/autoSession/compareLength"),
                          QStringLiteral("0"));
        settings.setValue(QStringLiteral("home/autoSession/lineBytes"), 16);
        settings.setValue(QStringLiteral("home/autoSession/blockSizeMb"), 64);
        settings.setValue(QStringLiteral("home/autoSession/maxDifferences"),
                          QStringLiteral("2000"));
        settings.setValue(QStringLiteral("home/autoSession/showAllDifferences"), false);
        settings.setValue(QStringLiteral("home/autoSession/stopAtMaxDifferences"), false);
        settings.sync();
    }

    CompareWindow window;
    window.show();

    QQuickWidget* navigation = window.findChild<QQuickWidget*>(
        QStringLiteral("workbenchPage"));
    QVERIFY(navigation != 0);
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QWidget* workbench = window.findChild<QWidget*>(QStringLiteral("workbenchPage"));
    QVERIFY(stack != 0);
    QVERIFY(workbench != 0);
    QCOMPARE(stack->currentWidget(), workbench);
    QTRY_COMPARE(navigation->status(), QQuickWidget::Ready);
    QVERIFY(navigation->rootObject() != 0);
    QCOMPARE(navigation->rootObject()->objectName(),
             QStringLiteral("modernNavigationRoot"));
    QCOMPARE(navigation->rootObject()->property("workflowCount").toInt(), 11);
    QCOMPARE(navigation->rootObject()->property("workflowIds").toString(),
             QStringLiteral(
                 "binary,folder,foldersync,text,merge,foldermerge,image,archive,table,executable,media,registry"));
    QCOMPARE(navigation->rootObject()->property("versionText").toString(),
             QStringLiteral(BINARY_FILE_COMPARER_VERSION)
                 + QString::fromUtf8(" · 会话主页"));
    QCOMPARE(navigation->rootObject()->property("savedSessionCount").toInt(), 1);
    QCOMPARE(navigation->rootObject()->property("autoSavedSessionCount").toInt(), 1);
    QVERIFY(navigation->rootObject()->property("darkMode").isValid());
    QVERIFY(findQuickItem(navigation->rootObject(), QStringLiteral("themeModeSwitcher")) != 0);
    QQuickItem* brandIcon = navigation->rootObject()->findChild<QQuickItem*>(
        QStringLiteral("brandIcon"));
    QVERIFY(brandIcon != 0);
    QCOMPARE(brandIcon->property("source").toUrl(),
             QUrl(QStringLiteral("qrc:/app/app_icon_1024.png")));
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeSessionRail")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeStartList")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homePrimaryArea")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homePrimaryActions")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeDropHint")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeSavedSessionsEmpty")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeAutoSavedSessionsEmpty")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeSelectedSessionTitle")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeSelectedLeftPath")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeSelectedRightPath")) != 0);
    QQuickItem* openSelectedSession = findQuickItem(
        navigation->rootObject(), QStringLiteral("homeOpenSelectedSession"));
    QQuickItem* editSelectedSession = findQuickItem(
        navigation->rootObject(), QStringLiteral("homeEditSelectedSession"));
    QVERIFY(openSelectedSession != 0);
    QVERIFY(editSelectedSession != 0);
    QVERIFY(openSelectedSession->property("enabled").toBool());
    QVERIFY(!editSelectedSession->property("enabled").toBool());
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeSavedSessionsList")) != 0);
    QVERIFY(findQuickItem(navigation->rootObject(),
                          QStringLiteral("homeAutoSavedSessionsList")) != 0);
    QQuickItem* binaryCard = findQuickItem(navigation->rootObject(),
                                           QStringLiteral("workflowCard_binary"));
    QQuickItem* folderCard = findQuickItem(navigation->rootObject(),
                                           QStringLiteral("workflowCard_folder"));
    QQuickItem* textPrimaryAction = findQuickItem(navigation->rootObject(),
                                                  QStringLiteral("homePrimaryAction_text"));
    QQuickItem* savedSessionButton = findQuickItem(navigation->rootObject(),
                                                   QStringLiteral("homeSavedSession_0"));
    QQuickItem* autoSessionButton = findQuickItem(navigation->rootObject(),
                                                  QStringLiteral("homeAutoSavedSession_0"));
    QVERIFY(binaryCard != 0);
    QVERIFY(folderCard != 0);
    QVERIFY(textPrimaryAction != 0);
    QVERIFY(savedSessionButton != 0);
    QVERIFY(autoSessionButton != 0);
    QVERIFY(binaryCard->property("activeFocusOnTab").toBool());
    QVERIFY(folderCard->property("activeFocusOnTab").toBool());
    QVERIFY(textPrimaryAction->property("activeFocusOnTab").toBool());
    QVERIFY(savedSessionButton->property("activeFocusOnTab").toBool());
    QVERIFY(autoSessionButton->property("activeFocusOnTab").toBool());
    const QString workbenchCapturePath = qEnvironmentVariable("COMPARE_WORKBENCH_CAPTURE");
    if (!workbenchCapturePath.isEmpty()) {
        window.resize(1365, 890);
        QCoreApplication::processEvents();
        QVERIFY(window.grab().save(workbenchCapturePath));
    }
    const QString compactHomeCapturePath = qEnvironmentVariable("COMPARE_COMPACT_HOME_CAPTURE");
    if (!compactHomeCapturePath.isEmpty()) {
        window.resize(760, 520);
        QCoreApplication::processEvents();
        QVERIFY(window.grab().save(compactHomeCapturePath));
        window.resize(1365, 890);
        QCoreApplication::processEvents();
    }

    QSignalSpy workflowSpy(navigation->rootObject(), SIGNAL(workflowActivated(QString)));
    binaryCard->forceActiveFocus();
    QTRY_VERIFY(binaryCard->hasActiveFocus());
    const QString keyboardCapturePath = qEnvironmentVariable("COMPARE_KEYBOARD_CAPTURE");
    if (!keyboardCapturePath.isEmpty()) {
        QTest::qWait(100);
        QVERIFY(window.grab().save(keyboardCapturePath));
    }
    QTest::keyClick(navigation, Qt::Key_Return);
    QCOMPARE(workflowSpy.count(), 1);
    QCOMPARE(workflowSpy.first().first().toString(), QStringLiteral("binary"));
    window.showWorkbench();
    folderCard->forceActiveFocus();
    QTRY_VERIFY(folderCard->hasActiveFocus());
    QTest::keyClick(navigation, Qt::Key_Space);
    QCOMPARE(workflowSpy.count(), 2);
    QCOMPARE(workflowSpy.at(1).first().toString(), QStringLiteral("folder"));
    window.showWorkbench();

    savedSessionButton->forceActiveFocus();
    QTRY_VERIFY(savedSessionButton->hasActiveFocus());
    QTest::keyClick(navigation, Qt::Key_Return);
    QCOMPARE(stack->currentWidget(), workbench);
    QCOMPARE(navigation->rootObject()->property("selectedSessionGroup").toString(),
             QStringLiteral("saved"));
    QCOMPARE(navigation->rootObject()->property("selectedSessionIndex").toInt(), 0);
    QVERIFY(editSelectedSession->property("enabled").toBool());
    QCOMPARE(findQuickItem(navigation->rootObject(),
                           QStringLiteral("homeSelectedLeftPath"))->property("text").toString(),
             QString::fromUtf8("左：") + QDir::toNativeSeparators(savedLeftPath));
    const QString migrationCaptureDirectory = qEnvironmentVariable(
        "BFC_V360_CAPTURE_DIR");
    if (!migrationCaptureDirectory.isEmpty()) {
        QVERIFY(QDir().mkpath(migrationCaptureDirectory));
        window.resize(1200, 720);
        QCoreApplication::processEvents();
        QVERIFY(window.grab().save(QDir(migrationCaptureDirectory).filePath(
            QStringLiteral("home_saved_session_selected.png"))));
    }
    QVERIFY(QMetaObject::invokeMethod(openSelectedSession, "click"));
    QWidget* binaryPage = window.findChild<QWidget*>(QStringLiteral("binaryWorkflowPage"));
    QVERIFY(binaryPage != 0);
    auto* header = dynamic_cast<workflowux::CompareShellHeader*>(
        binaryPage->findChild<QWidget*>(QStringLiteral("sessionHeader")));
    QVERIFY(header);
    QWidget* commands = header->findChild<QWidget*>(QStringLiteral("sessionCommandRow"));
    QWidget* paths = header->findChild<QWidget*>(QStringLiteral("sessionPathBar"));
    QVERIFY(commands && paths);
    QCOMPARE(commands->parentWidget(), header);
    QCOMPARE(paths->parentWidget(), header);
    QVERIFY(paths->isAncestorOf(window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))));
    QVERIFY(paths->isAncestorOf(window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))));
    QCOMPARE(stack->currentWidget(), binaryPage);
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->text(),
             savedLeftPath);
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->text(),
             savedRightPath);
    window.showWorkbench();
    QVERIFY(QMetaObject::invokeMethod(editSelectedSession, "click"));
    QCOMPARE(stack->currentWidget(), binaryPage);
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->text(),
             savedLeftPath);
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->text(),
             savedRightPath);
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("maxDifferences"))->text(),
             QStringLiteral("2000"));
    if (!migrationCaptureDirectory.isEmpty()) {
        QCoreApplication::processEvents();
        QVERIFY(window.grab().save(QDir(migrationCaptureDirectory).filePath(
            QStringLiteral("saved_session_edit.png"))));
    }
    window.showWorkbench();

    window.setThemeMode(QStringLiteral("light"));
    QVERIFY(!window.isDarkTheme());
    const apptheme::Tokens lightTk = apptheme::tokens(false);
    QVERIFY(window.styleSheet().contains(lightTk.canvas.name(), Qt::CaseInsensitive));
    QVERIFY(window.styleSheet().contains(lightTk.accent.name(), Qt::CaseInsensitive));
    QVERIFY(!window.styleSheet().contains(QStringLiteral("QCheckBox::indicator")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QWidget QToolButton { min-height: 24px;")));
    QVERIFY(!window.styleSheet().startsWith(QStringLiteral("QToolButton {")));
    QVERIFY(!window.styleSheet().contains(QStringLiteral("}QToolButton {")));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QAbstractItemView { background: ") + lightTk.surface.name(), Qt::CaseInsensitive));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QHeaderView::section { background: ") + lightTk.elevated.name(), Qt::CaseInsensitive));
    QVERIFY(window.styleSheet().contains(
        QStringLiteral("QMenu { background: ") + lightTk.elevated.name(), Qt::CaseInsensitive));
    QVERIFY(window.styleSheet().contains(QStringLiteral("QScrollBar:vertical")));

    window.setThemeMode(QStringLiteral("dark"));
    QVERIFY(window.isDarkTheme());
    const apptheme::Tokens darkTk = apptheme::tokens(true);
    QVERIFY(window.styleSheet().contains(darkTk.canvas.name(), Qt::CaseInsensitive));
    QVERIFY(window.styleSheet().contains(darkTk.accent.name(), Qt::CaseInsensitive));
    QCOMPARE(navigation->rootObject()->property("darkMode").toBool(), true);

    window.setThemeMode(QStringLiteral("system"));
    QSettings settings(QSettings::defaultFormat(),
                       QSettings::UserScope,
                       QStringLiteral("LiHao"),
                       QStringLiteral("Compare"));
    settings.sync();
    QCOMPARE(settings.value(QStringLiteral("appearance/themeMode")).toString(),
             QStringLiteral("system"));
    QVERIFY(!settings.contains(QStringLiteral("appearance/darkTheme")));
}

void WindowTests::recompareWorkflow()
{
    QString unexpectedDialog;
    bool closing = false;
    bool closeConfirmed = false;
    QTimer dialogGuard;
    connect(&dialogGuard, &QTimer::timeout, [&]() {
        if (auto* message = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            if (closing && message->windowTitle() == QStringLiteral("关闭未保存会话")
                && message->text().contains(QStringLiteral("关闭并放弃这些修改吗"))
                && message->standardButtons() == (QMessageBox::Yes | QMessageBox::No)) {
                closeConfirmed = true;
                message->button(QMessageBox::Yes)->click();
                return;
            }
            unexpectedDialog = message->windowTitle() + QStringLiteral(": ") + message->text();
            message->reject();
        }
    });
    dialogGuard.start(50);
    CompareWindow window;
    window.launchWorkflow(QStringLiteral("binary"));
    QAction* action = window.findChild<QAction*>(QStringLiteral("viewRecompareAction"));
    QVERIFY(action != 0);
    QVERIFY(action->property("viewActionModel").toBool());
    QVERIFY(!action->isVisible());

    window.launchWorkflow(QStringLiteral("folder"));
    QVERIFY(action->isVisible());
    QAbstractButton* folderStart = window.findChild<QAbstractButton*>(
        QStringLiteral("folderStartButton"));
    QVERIFY(folderStart != 0);
    QCOMPARE(action->isEnabled(), folderStart->isEnabled());

    QTemporaryDir inputs;
    QVERIFY(inputs.isValid());
    const QString leftDirectory = inputs.filePath(QStringLiteral("left"));
    const QString rightDirectory = inputs.filePath(QStringLiteral("right"));
    QVERIFY(QDir().mkpath(leftDirectory));
    QVERIFY(QDir().mkpath(rightDirectory));
    auto* leftPath = window.findChild<QLineEdit*>(QStringLiteral("folderLeftPath"));
    auto* rightPath = window.findChild<QLineEdit*>(QStringLiteral("folderRightPath"));
    auto* folderStatus = window.findChild<QLabel*>(QStringLiteral("folderStatus"));
    QVERIFY(leftPath && rightPath && folderStatus);
    leftPath->setText(leftDirectory);
    rightPath->setText(rightDirectory);
    action->trigger();
    QTRY_VERIFY(folderStatus->text().contains(QStringLiteral("文件夹比较完成")));
    QVERIFY2(unexpectedDialog.isEmpty(), qPrintable(unexpectedDialog));
    QTRY_VERIFY(folderStart->isEnabled());
    QVERIFY(folderStatus->text().contains(QStringLiteral("不同或单侧 0")));

    QFile addedFile(leftDirectory + QStringLiteral("/added.bin"));
    QVERIFY(addedFile.open(QIODevice::WriteOnly));
    QCOMPARE(addedFile.write("changed", 7), qint64(7));
    addedFile.close();
    action->trigger();
    QTRY_VERIFY(folderStatus->text().contains(QStringLiteral("不同或单侧 1")));
    QTRY_VERIFY(folderStart->isEnabled());

    window.launchWorkflow(QStringLiteral("merge"));
    QVERIFY(!action->isVisible());
    closing = true;
    QVERIFY(window.close());
    QVERIFY(closeConfirmed);
    QVERIFY2(unexpectedDialog.isEmpty(), qPrintable(unexpectedDialog));
}

void WindowTests::messageBar()
{
    CompareWindow window;
    window.showWorkbench();
    window.show();
    QStatusBar* messages = window.statusBar();
    QTRY_COMPARE(messages->height(), 0);
    messages->showMessage(QStringLiteral("工作区已保存"));
    QTRY_VERIFY(messages->isVisible() && messages->height() > 0 && messages->height() <= 26);
    QCOMPARE(messages->currentMessage(), QStringLiteral("工作区已保存"));
    messages->clearMessage();
    QTRY_VERIFY(!messages->isVisible());
    QCOMPARE(messages->maximumHeight(), 0);

    window.launchWorkflow(QStringLiteral("binary"));
    QCoreApplication::processEvents();
    QVERIFY(!messages->isVisible());
    QCOMPARE(messages->height(), 0);
    QLabel* binaryStatus = window.findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    QVERIFY(binaryStatus != 0 && binaryStatus->isVisible());
}

void WindowTests::shellActions()
{
    CompareWindow window;
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack);
    for (const QString& kind : {QStringLiteral("binary"), QStringLiteral("folder"), QStringLiteral("text")}) {
        window.launchWorkflow(kind);
        QWidget* page = stack->currentWidget();
        QWidget* shell = page->findChild<QWidget*>(QStringLiteral("compareSessionShell"));
        QVERIFY(dynamic_cast<workflowux::CompareShell*>(shell));
        QStringList names = kind == QStringLiteral("binary")
            ? QStringList{QStringLiteral("binaryStartAction"), QStringLiteral("binaryCancelAction"),
                          QStringLiteral("binaryPreviousDifferenceAction"), QStringLiteral("binaryNextDifferenceAction"),
                          QStringLiteral("binarySwapAction"), QStringLiteral("binaryAllAction"),
                          QStringLiteral("differencesOnlyAction")}
            : QStringList{kind + QStringLiteral("StartButtonMenuAction"), kind + QStringLiteral("CancelButtonMenuAction")};
        if (kind == QStringLiteral("text")) {
            names << QStringLiteral("textSwapAction")
                  << QStringLiteral("textFilterAllMenuAction")
                  << QStringLiteral("textFilterDifferencesMenuAction")
                  << QStringLiteral("textFilterSameMenuAction")
                  << QStringLiteral("textFilterContextMenuAction")
                  << QStringLiteral("textPreviousDifferenceMenuAction")
                  << QStringLiteral("textNextDifferenceMenuAction");
        }
        for (const QString& name : names) {
            const auto actions = page->findChildren<QAction*>(name);
            QCOMPARE(actions.size(), 1);
            QVERIFY(actions.first()->parent() == shell || actions.first()->parent() == page);
        }
        if (kind == QStringLiteral("text")) {
            struct ShellActionExpectation {
                const char* objectName;
                const char* stableName;
                const char* shortcut;
            };
            const ShellActionExpectation expectations[] = {
                {"textStartButtonMenuAction", "reload", "F5"},
                {"textSwapAction", "swap", ""},
                {"textPreviousDifferenceAction", "previousDifference", "F7"},
                {"textNextDifferenceAction", "nextDifference", "F8"},
                {"textFilterAllMenuAction", "all", ""},
                {"textFilterDifferencesMenuAction", "differences", ""},
                {"textFilterSameMenuAction", "same", ""}
            };
            for (const ShellActionExpectation& expectation : expectations) {
                QAction* action = page->findChild<QAction*>(
                    QString::fromLatin1(expectation.objectName));
                QVERIFY(action != 0);
                QCOMPARE(action->property("compareShellAction").toString(),
                         QString::fromLatin1(expectation.stableName));
                QCOMPARE(action->property("compareShellActionOwner").toString(),
                         QStringLiteral("CompareShell"));
                QCOMPARE(action->property("compareShellActionPageSpecific").toBool(),
                         false);
                QCOMPARE(action->property("compareShellActionShortcut").toString(),
                         QString::fromLatin1(expectation.shortcut));
            }
        }
        if (kind == QStringLiteral("text")) {
            QObject* textShell = shell;
            window.launchWorkflow(QStringLiteral("folder"));
            QVERIFY(textShell->parent() != 0);
            QCOMPARE(textShell->objectName(), QStringLiteral("compareSessionShell"));
        }
    }
}

void WindowTests::queuedSession()
{
    QTemporaryDir inputs;
    QVERIFY(inputs.isValid());
    const QString left = inputs.filePath(QStringLiteral("left"));
    const QString right = inputs.filePath(QStringLiteral("right"));
    QVERIFY(QDir().mkpath(left));
    QVERIFY(QDir().mkpath(right));
    QFile onlyLeft(left + QStringLiteral("/only-left.bin"));
    QVERIFY(onlyLeft.open(QIODevice::WriteOnly));
    QCOMPARE(onlyLeft.write("a", 1), qint64(1));
    onlyLeft.close();

    CompareWindow window;
    window.launchWorkflow(QStringLiteral("folder"));
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack);
    auto* original = qobject_cast<FolderCompareDialog*>(stack->currentWidget());
    QVERIFY(original);
    original->setInputPath(false, left);
    original->setInputPath(true, right);
    auto* originalStatus = original->findChild<QLabel*>(QStringLiteral("folderStatus"));
    auto* recompare = window.findChild<QAction*>(QStringLiteral("viewRecompareAction"));
    QVERIFY(originalStatus && recompare);
    QVERIFY(recompare->isEnabled());
    recompare->trigger();

    // Switch before delivering the queued command: it must keep its receiver.
    window.launchWorkflow(QStringLiteral("folder"));
    auto* current = qobject_cast<FolderCompareDialog*>(stack->currentWidget());
    QVERIFY(current && current != original);
    auto* currentStatus = current->findChild<QLabel*>(QStringLiteral("folderStatus"));
    QVERIFY(currentStatus);
    const QString untouchedStatus = currentStatus->text();
    QTRY_VERIFY(originalStatus->text().contains(QStringLiteral("不同或单侧 1")));
    QTRY_VERIFY(original->canRecompare());
    QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(current));
    QCOMPARE(current->inputPath(false), QString());
    QCOMPARE(current->inputPath(true), QString());
    QCOMPARE(currentStatus->text(), untouchedStatus);
    QCOMPARE(original->inputPath(false), left);
    QCOMPARE(original->inputPath(true), right);
}

void WindowTests::closeQueuedFolder()
{
    CompareWindow window;
    window.launchWorkflow(QStringLiteral("folder"));
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    auto* action = window.findChild<QAction*>(QStringLiteral("viewRecompareAction"));
    QVERIFY(stack && tabs && action);
    QPointer<QWidget> original = stack->currentWidget();
    const int closingIndex = tabs->currentIndex();
    const int previousCount = tabs->count();
    QVERIFY(action->isEnabled());
    action->trigger();
    tabs->tabCloseRequested(closingIndex);
    QVERIFY(original.isNull());
    QCOMPARE(tabs->count(), previousCount - 1);

    window.launchWorkflow(QStringLiteral("folder"));
    auto* replacement = qobject_cast<FolderCompareDialog*>(stack->currentWidget());
    QVERIFY(replacement);
    auto* status = replacement->findChild<QLabel*>(QStringLiteral("folderStatus"));
    QVERIFY(status);
    const QString initialStatus = status->text();
    bool unexpectedModal = false;
    QTimer guard;
    connect(&guard, &QTimer::timeout, [&]() {
        if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            unexpectedModal = true;
            dialog->reject();
        }
    });
    guard.start(10);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
    QCoreApplication::processEvents();
    QVERIFY(!unexpectedModal);
    QCOMPARE(status->text(), initialStatus);
    QVERIFY(replacement->inputPath(false).isEmpty());
    QVERIFY(replacement->inputPath(true).isEmpty());
    QVERIFY(replacement->canRecompare());
}

void WindowTests::pagesFit()
{
    CompareWindow window;
    window.resize(760, 520);
    window.show();
    QCoreApplication::processEvents();

    QCOMPARE(window.size(), QSize(760, 520));

    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QWidget* workbench = window.findChild<QWidget*>(QStringLiteral("workbenchPage"));
    QVERIFY(stack != 0);
    QVERIFY(workbench != 0);
    QCOMPARE(stack->currentWidget(), workbench);

    const QStringList workflowIds = {
        QStringLiteral("folder"),
        QStringLiteral("text"),
        QStringLiteral("merge"),
        QStringLiteral("image"),
        QStringLiteral("archive"),
        QStringLiteral("table"),
        QStringLiteral("executable"),
        QStringLiteral("media"),
        QStringLiteral("registry")
    };
    for (const QString& workflowId : workflowIds) {
        window.showWorkbench();
        QCOMPARE(stack->currentWidget(), workbench);
        window.launchWorkflow(workflowId);
        QWidget* page = window.findChild<QWidget*>(
            workflowId + QStringLiteral("WorkflowPage"));
        QTRY_VERIFY(page != 0);
        QCOMPARE(stack->currentWidget(), page);
        QVERIFY(!page->isWindow());
        const QList<QSize> shellSizes = {
            QSize(760, 520), QSize(920, 680), QSize(1200, 720)
        };
        for (const QSize& shellSize : shellSizes) {
            window.resize(shellSize);
            QCoreApplication::processEvents();
            QCOMPARE(window.size(), shellSize);

            QWidget* commandRow = page->findChild<QWidget*>(
                QStringLiteral("sessionCommandRow"));
            QWidget* pathBar = page->findChild<QWidget*>(
                QStringLiteral("sessionPathBar"));
            QWidget* content = page->findChild<QWidget*>(
                QStringLiteral("sessionContent"));
            QWidget* sessionStatus = page->findChild<QWidget*>(
                QStringLiteral("sessionStatusBar"));
            QVERIFY(commandRow != 0 && pathBar != 0 && content != 0 && sessionStatus != 0);

            const auto pageRect = [page](QWidget* widget) {
                return QRect(widget->mapTo(page, QPoint(0, 0)), widget->size());
            };
            const QList<QPair<QString, QWidget*> > shellSections = {
                {QStringLiteral("command"), commandRow},
                {QStringLiteral("path"), pathBar},
                {QStringLiteral("content"), content},
                {QStringLiteral("status"), sessionStatus}
            };
            for (int section = 0; section < shellSections.size(); ++section) {
                const QRect current = pageRect(shellSections.at(section).second);
                QVERIFY2(page->rect().contains(current),
                         qPrintable(workflowId + QLatin1Char(' ')
                                    + shellSections.at(section).first
                                    + QStringLiteral(" section exceeds embedded page")));
                for (int earlier = 0; earlier < section; ++earlier) {
                    QVERIFY2(!current.intersects(pageRect(shellSections.at(earlier).second)),
                             qPrintable(workflowId + QLatin1Char(' ')
                                        + shellSections.at(section).first
                                        + QStringLiteral(" overlaps ")
                                        + shellSections.at(earlier).first));
                }
            }

            QLayout* rootLayout = page->layout();
            QVERIFY(rootLayout != 0);
            for (QWidget* child : page->findChildren<QWidget*>(
                     QString(), Qt::FindDirectChildrenOnly)) {
                if (!child->isVisible()) {
                    continue;
                }
                QVERIFY2(rootLayout->indexOf(child) >= 0 || rootLayout->menuBar() == child,
                         qPrintable(workflowId
                                    + QStringLiteral(" visible direct child is unmanaged: ")
                                    + child->objectName()));
            }
        }
        window.resize(760, 520);
        QCoreApplication::processEvents();
        QCOMPARE(window.size(), QSize(760, 520));
        const QString compactCaptureDir = qEnvironmentVariable("COMPARE_COMPACT_CAPTURE_DIR");
        if (!compactCaptureDir.isEmpty()) {
            QCoreApplication::processEvents();
            QVERIFY(window.grab().save(compactCaptureDir + QStringLiteral("/")
                                       + workflowId + QStringLiteral(".png")));
        }
        QCOMPARE(window.findChild<QToolBar*>(QStringLiteral("mainToolBar")), nullptr);
        TitleBar* titleBar = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
        QVERIFY(titleBar != 0 && titleBar->isVisible() && titleBar->height() == 38);
        QStatusBar* globalStatusBar = window.findChild<QStatusBar*>();
        QVERIFY(globalStatusBar != 0);
        QVERIFY(!globalStatusBar->isVisible());
        int primaryActions = 0;
        int dangerActions = 0;
        for (QAbstractButton* button : page->findChildren<QAbstractButton*>()) {
            primaryActions += button->property("primaryAction").toBool() ? 1 : 0;
            dangerActions += button->property("dangerAction").toBool() ? 1 : 0;
        }
        int statusLabels = 0;
        for (QLabel* label : page->findChildren<QLabel*>()) {
            statusLabels += label->property("statusRole").toBool() ? 1 : 0;
        }
        const int expectedPrimaryActions = (workflowId == QLatin1String("merge")
                                            || workflowId == QLatin1String("foldermerge"))
            ? 1 : 0;
        QCOMPARE(primaryActions, expectedPrimaryActions);
        QCOMPARE(dangerActions, workflowId == QLatin1String("foldermerge") ? 0 : 1);
        QCOMPARE(statusLabels, 1);

        window.showWorkbench();
        QCOMPARE(stack->currentWidget(), workbench);
        window.launchWorkflow(workflowId);
        QAction* binaryNextAction = stack->currentWidget()->findChild<QAction*>(
            QStringLiteral("binaryNextDifferenceAction"));
        if (workflowId == QLatin1String("binary")) {
            QVERIFY(binaryNextAction != 0);
            QVERIFY(binaryNextAction->isVisible());
        } else {
            QCOMPARE(binaryNextAction, nullptr);
        }
        QCOMPARE(window.findChildren<QWidget*>(
                     workflowId + QStringLiteral("WorkflowPage")).size(), 2);
        QVERIFY(stack->currentWidget() != page);
        QCOMPARE(stack->currentWidget()->objectName(),
                 workflowId + QStringLiteral("WorkflowPage"));
    }

    window.launchWorkflow(QStringLiteral("binary"));
    QCOMPARE(stack->currentWidget(),
             window.findChild<QWidget*>(QStringLiteral("binaryWorkflowPage")));
    QCOMPARE(window.findChild<QToolBar*>(QStringLiteral("mainToolBar")), nullptr);
    ResponsiveCommandBar* binaryBar = window.findChild<ResponsiveCommandBar*>(
        QStringLiteral("binaryCommandBar"));
    QFrame* ruleFrame = window.findChild<QFrame*>(QStringLiteral("ruleFrame"));
    QFrame* parameterFrame = window.findChild<QFrame*>(QStringLiteral("parameterFrame"));
    QToolButton* parameterToggle = window.findChild<QToolButton*>(
        QStringLiteral("parameterToggle"));
    QLabel* parameterSummary = window.findChild<QLabel*>(QStringLiteral("parameterSummary"));
    QCheckBox* stopAtMax = window.findChild<QCheckBox*>(
        QStringLiteral("stopAtMaxDifferences"));
    QVERIFY(binaryBar != 0);
    QVERIFY(binaryBar->isVisible());
    QVERIFY(ruleFrame != 0);
    QVERIFY(parameterFrame != 0);
    QVERIFY(parameterToggle != 0);
    QVERIFY(parameterSummary != 0);
    QVERIFY(stopAtMax != 0);
    QVERIFY(binaryBar->height() <= 42);
    QVERIFY(ruleFrame->height() <= 42);
    QVERIFY(!parameterFrame->isVisible());
    QVERIFY(parameterSummary->text().contains(QString::fromUtf8("自动显示差异")));
    QVERIFY(!parameterSummary->text().contains(QString::fromUtf8("上限 2000")));
    QVERIFY(!stopAtMax->isChecked());
    QVERIFY(window.findChild<HexViewWidget*>(QStringLiteral("leftHexView"))->height() >= 220);
    parameterToggle->click();
    QCoreApplication::processEvents();
    QVERIFY(parameterFrame->isVisible());
    QVERIFY(ruleFrame->height() > 42);
    parameterToggle->click();
    QCoreApplication::processEvents();
    QVERIFY(!parameterFrame->isVisible());
    const QString compactCaptureDir = qEnvironmentVariable("COMPARE_COMPACT_CAPTURE_DIR");
    if (!compactCaptureDir.isEmpty()) {
        QVERIFY(window.grab().save(compactCaptureDir + QStringLiteral("/binary.png")));
    }
}

void WindowTests::shellHabits()
{
    CompareWindow window;
    window.resize(920, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    QCoreApplication::processEvents();

    QMenuBar* menuBar = window.findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
    QCOMPARE(window.findChild<QToolBar*>(QStringLiteral("mainToolBar")), nullptr);
    TitleBar* titleBar = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
    QVERIFY(menuBar != 0);
    QVERIFY(titleBar != 0 && titleBar->isVisible());

    const QStringList expectedMenus = {
        QString::fromUtf8("会话"), QString::fromUtf8("文件"),
        QString::fromUtf8("编辑"), QString::fromUtf8("搜索"),
        QString::fromUtf8("视图"), QString::fromUtf8("工具"),
        QString::fromUtf8("帮助")
    };
    QCOMPARE(menuBar->actions().size(), expectedMenus.size());
    for (int index = 0; index < expectedMenus.size(); ++index) {
        QVERIFY(menuBar->actions().at(index)->text().startsWith(expectedMenus.at(index)));
    }

    QMenu* sessionMenu = menuBar->actions().at(0)->menu();
    QVERIFY(sessionMenu != 0);
    QMenu* newSessionMenu = sessionMenu->findChild<QMenu*>(
        QStringLiteral("newSessionMenu"));
    QVERIFY(newSessionMenu != 0);
    QVERIFY(newSessionMenu->menuAction()->text().startsWith(QString::fromUtf8("新建会话")));
    QVERIFY(newSessionMenu->menuAction()->toolTip().contains(QString::fromUtf8("按比较类型")));

    QStringList newSessionActionNames;
    for (QAction* action : newSessionMenu->actions()) {
        if (!action->isSeparator()) {
            newSessionActionNames.append(action->objectName());
        }
    }
    const QStringList expectedNewSessionActions = {
        QStringLiteral("binaryCompareAction"),
        QStringLiteral("folderCompareAction"),
        QStringLiteral("folderMergeAction"),
        QStringLiteral("textCompareAction"),
        QStringLiteral("textMergeAction"),
        QStringLiteral("tableCompareAction"),
        QStringLiteral("imageCompareAction"),
        QStringLiteral("archiveCompareAction"),
        QStringLiteral("executableCompareAction"),
        QStringLiteral("mediaCompareAction"),
        QStringLiteral("registryCompareAction")
    };
    for (const QString& name : expectedNewSessionActions) {
        QVERIFY2(newSessionActionNames.contains(name),
                 qPrintable(name + QStringLiteral(" missing from New Session menu")));
        QAction* action = window.findChild<QAction*>(name);
        QVERIFY2(action != 0, qPrintable(name + QStringLiteral(" action missing")));
        QVERIFY2(!action->toolTip().trimmed().isEmpty(),
                 qPrintable(name + QStringLiteral(" tooltip missing")));
        QCOMPARE(action->statusTip(), action->toolTip());
        QCOMPARE(action->whatsThis(), action->toolTip());
        QVERIFY2(action->toolTip().contains(QRegularExpression(QStringLiteral("[\\x{4e00}-\\x{9fff}]"))),
                 qPrintable(name + QStringLiteral(" tooltip should be Chinese")));
    }
    QCOMPARE(window.findChild<QAction*>(QStringLiteral("folderSyncSessionAction")), nullptr);
    QAction* workbenchAction = window.findChild<QAction*>(
        QStringLiteral("workbenchAction"));
    QVERIFY(workbenchAction != 0);
    QVERIFY(sessionMenu->actions().contains(workbenchAction));

    const QStringList requiredActions = {
        QStringLiteral("saveSessionAction"),
        QStringLiteral("loadSessionAction"),
        QStringLiteral("saveWorkspaceAction"),
        QStringLiteral("loadWorkspaceAction"),
        QStringLiteral("binaryAllAction"),
        QStringLiteral("differencesOnlyAction"),
        QStringLiteral("binaryNextDifferenceAction"),
        QStringLiteral("binaryPreviousDifferenceAction"),
        QStringLiteral("binaryRecompareAction"),
        QStringLiteral("binaryExportAction")
    };
    for (const QString& name : requiredActions) {
        QAction* action = window.findChild<QAction*>(name);
        QVERIFY2(action != 0, qPrintable(name + QStringLiteral(" missing")));
        QVERIFY2(!action->text().trimmed().isEmpty(),
                 qPrintable(name + QStringLiteral(" text missing")));
        QVERIFY2(!action->toolTip().trimmed().isEmpty(),
                 qPrintable(name + QStringLiteral(" tooltip missing")));
        QVERIFY2(action->toolTip().contains(QRegularExpression(QStringLiteral("[\\x{4e00}-\\x{9fff}]"))),
                 qPrintable(name + QStringLiteral(" tooltip should be Chinese")));
        QCOMPARE(action->statusTip(), action->toolTip());
        QCOMPARE(action->whatsThis(), action->toolTip());
    }

    QCOMPARE(window.findChild<QAction*>(QStringLiteral("binaryRecompareAction"))->text(),
             QString::fromUtf8("重新比较"));
    QVERIFY(window.findChild<QAction*>(QStringLiteral("binaryNextDifferenceAction"))
                ->toolTip().contains(QStringLiteral("F8")));
    QVERIFY(window.findChild<QAction*>(QStringLiteral("binaryPreviousDifferenceAction"))
                ->toolTip().contains(QStringLiteral("F7")));
    QMenu* searchMenu = menuBar->actions().at(3)->menu();
    QVERIFY(searchMenu != 0);
    QVERIFY(searchMenu->actions().size() >= 2);
    QCOMPARE(searchMenu->actions().at(0),
             window.findChild<QAction*>(QStringLiteral("binaryNextDifferenceAction")));
    QCOMPARE(searchMenu->actions().at(1),
             window.findChild<QAction*>(QStringLiteral("binaryPreviousDifferenceAction")));

    QCOMPARE(window.findChild<QAction*>(QStringLiteral("binarySameAction")), nullptr);
    QVERIFY(titleBar->findChild<QToolButton*>(QStringLiteral("homeTabButton")) != 0);
    QVERIFY(titleBar->findChild<QToolButton*>(QStringLiteral("mainMenuButton")) != 0);
    QVERIFY(titleBar->findChild<QToolButton*>(QStringLiteral("newTabButton")) != 0);
    QVERIFY(titleBar->findChild<QToolButton*>(QStringLiteral("titleSearchButton")) != 0);
    QVERIFY(titleBar->findChild<QToolButton*>(QStringLiteral("titleThemeButton")) != 0);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("binaryReloadButton")) != 0);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("binaryNextButton")) != 0);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("binaryPrevButton")) != 0);
}

void WindowTests::binaryAutoCompare()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(left.write(QByteArray::fromHex("0011223344556677")) > 0);
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QVERIFY(right.write(QByteArray::fromHex("00112233AA556677")) > 0);
    right.close();

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    QLineEdit* leftEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    QLineEdit* rightEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    HexViewWidget* leftHex = window.findChild<HexViewWidget*>(QStringLiteral("leftHexView"));
    HexViewWidget* rightHex = window.findChild<HexViewWidget*>(QStringLiteral("rightHexView"));
    QLabel* status = window.findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    QVERIFY(leftEdit != 0);
    QVERIFY(rightEdit != 0);
    QVERIFY(leftHex != 0);
    QVERIFY(rightHex != 0);
    QVERIFY(status != 0);

    leftEdit->setText(leftPath);
    QVERIFY(QMetaObject::invokeMethod(leftEdit, "returnPressed", Qt::DirectConnection));
    QTRY_COMPARE(leftHex->logicalFileSize(), static_cast<quint64>(8));
    QCOMPARE(rightHex->logicalFileSize(), static_cast<quint64>(0));
    QVERIFY(status->text().contains(QString::fromUtf8("等待右侧文件")));

    rightEdit->setText(rightPath);
    QVERIFY(QMetaObject::invokeMethod(rightEdit, "returnPressed", Qt::DirectConnection));
    QProgressBar* progress = window.findChild<QProgressBar*>(
        QStringLiteral("binaryProgressBar"));
    QVERIFY(progress != 0);
    QTRY_COMPARE(progress->value(), progress->maximum());
    QVERIFY(status->text().contains(QString::fromUtf8("当前差异")));
    QCOMPARE(leftHex->logicalFileSize(), static_cast<quint64>(8));
    QCOMPARE(rightHex->logicalFileSize(), static_cast<quint64>(8));
}

void WindowTests::dropLoad()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(left.write(QByteArray::fromHex("0011223344556677")) > 0);
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QVERIFY(right.write(QByteArray::fromHex("00112233AA556677")) > 0);
    right.close();

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    QVERIFY(window.acceptDrops());

    QVariantList urls;
    urls.append(QUrl::fromLocalFile(leftPath));
    urls.append(QUrl::fromLocalFile(rightPath));
    window.openDroppedUrls(urls);

    QLineEdit* leftEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    QLineEdit* rightEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    HexViewWidget* leftHex = window.findChild<HexViewWidget*>(QStringLiteral("leftHexView"));
    HexViewWidget* rightHex = window.findChild<HexViewWidget*>(QStringLiteral("rightHexView"));
    QProgressBar* progress = window.findChild<QProgressBar*>(
        QStringLiteral("binaryProgressBar"));
    QVERIFY(leftEdit != 0);
    QVERIFY(rightEdit != 0);
    QVERIFY(leftHex != 0);
    QVERIFY(rightHex != 0);
    QVERIFY(progress != 0);
    QCOMPARE(leftEdit->text(), QDir::toNativeSeparators(leftPath));
    QCOMPARE(rightEdit->text(), QDir::toNativeSeparators(rightPath));
    QTRY_COMPARE(progress->value(), progress->maximum());
    QCOMPARE(leftHex->logicalFileSize(), static_cast<quint64>(8));
    QCOMPARE(rightHex->logicalFileSize(), static_cast<quint64>(8));
}

namespace {

bool sendDrop(QObject* target, const QStringList& paths,
                       const QPoint& dropPoint = QPoint(4, 4))
{
    if (!target) {
        return false;
    }
    QList<QUrl> urls;
    for (const QString& path : paths) {
        urls.append(QUrl::fromLocalFile(path));
    }
    QMimeData mimeData;
    mimeData.setUrls(urls);
    QDragEnterEvent enterEvent(dropPoint, Qt::CopyAction, &mimeData,
                               Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &enterEvent);
    if (!enterEvent.isAccepted()) {
        return false;
    }
    QDropEvent dropEvent(QPointF(dropPoint), Qt::CopyAction, &mimeData,
                         Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &dropEvent);
    return dropEvent.isAccepted();
}

bool sendUrlDrop(QWidget* target, const QList<QUrl>& urls)
{
    if (!target) {
        return false;
    }
    QMimeData mimeData;
    mimeData.setUrls(urls);
    QDragEnterEvent enterEvent(QPoint(4, 4), Qt::CopyAction, &mimeData,
                               Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &enterEvent);
    if (!enterEvent.isAccepted()) {
        return false;
    }
    QDropEvent dropEvent(QPointF(4, 4), Qt::CopyAction, &mimeData,
                         Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &dropEvent);
    return dropEvent.isAccepted();
}

} // namespace

void WindowTests::binaryDropEvents()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    QVERIFY(writeTestFile(leftPath, QByteArray::fromHex("0011223344556677")));
    QVERIFY(writeTestFile(rightPath, QByteArray::fromHex("00112233AA556677")));

    CompareWindow window;
    window.resize(1000, 680);
    window.launchWorkflow(QStringLiteral("binary"));
    window.show();
    QCoreApplication::processEvents();
    QLineEdit* leftEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    QLineEdit* rightEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    QVERIFY(leftEdit != 0);
    QVERIFY(rightEdit != 0);

    QVERIFY(sendDrop(leftEdit, QStringList() << leftPath));
    QCOMPARE(leftEdit->text(), QDir::toNativeSeparators(leftPath));
    QVERIFY(sendDrop(rightEdit, QStringList() << rightPath));
    QCOMPARE(rightEdit->text(), QDir::toNativeSeparators(rightPath));
    QProgressBar* progress = window.findChild<QProgressBar*>(
        QStringLiteral("binaryProgressBar"));
    QVERIFY(progress != 0);
    QTRY_COMPARE(progress->value(), progress->maximum());
}

void WindowTests::binaryRightDrop()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString rightPath = directory.filePath(QStringLiteral("right-pane.bin"));
    QVERIFY(writeTestFile(rightPath, QByteArray::fromHex("00112233")));
    CompareWindow window;
    window.launchWorkflow(QStringLiteral("binary"));
    window.show();
    QCoreApplication::processEvents();
    QWidget* rightPane = window.findChild<QWidget*>(QStringLiteral("rightPathPane"));
    QLineEdit* leftEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    QLineEdit* rightEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    QVERIFY(rightPane && leftEdit && rightEdit);
    QVERIFY(sendDrop(rightPane, QStringList() << rightPath));
    QCOMPARE(rightEdit->text(), QDir::toNativeSeparators(rightPath));
    QCOMPARE(leftEdit->text(), QString());
}

void WindowTests::tableRightDrop()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString rightPath = directory.filePath(QStringLiteral("right-table.dat"));
    QVERIFY(writeTestFile(rightPath, QByteArray("right")));
    CompareWindow window;
    window.launchWorkflow(QStringLiteral("table"));
    window.show();
    QCoreApplication::processEvents();
    QLineEdit* leftEdit = window.findChild<QLineEdit*>(QStringLiteral("tableLeftPath"));
    QLineEdit* rightEdit = window.findChild<QLineEdit*>(QStringLiteral("tableRightPath"));
    QWidget* pathBar = rightEdit;
    while (pathBar && pathBar->objectName() != QStringLiteral("sessionPathBar")) {
        pathBar = pathBar->parentWidget();
    }
    QVERIFY(pathBar && leftEdit && rightEdit);
    QVERIFY(sendDrop(pathBar, QStringList() << rightPath,
                              rightEdit->mapTo(pathBar, rightEdit->rect().center())));
    QCOMPARE(rightEdit->text(), QDir::toNativeSeparators(rightPath));
    QCOMPARE(leftEdit->text(), QString());
}

void WindowTests::hexDropEvents()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    QVERIFY(writeTestFile(leftPath, QByteArray::fromHex("0011223344556677")));
    QVERIFY(writeTestFile(rightPath, QByteArray::fromHex("00112233AA556677")));

    CompareWindow window;
    window.resize(1000, 680);
    window.launchWorkflow(QStringLiteral("binary"));
    window.show();
    QCoreApplication::processEvents();
    HexViewWidget* content = window.findChild<HexViewWidget*>(QStringLiteral("leftHexView"));
    QLineEdit* leftEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    QLineEdit* rightEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    QVERIFY(content != 0);
    QVERIFY(leftEdit != 0);
    QVERIFY(rightEdit != 0);

    QVERIFY(sendDrop(content, QStringList() << leftPath << rightPath));
    QCOMPARE(leftEdit->text(), QDir::toNativeSeparators(leftPath));
    QCOMPARE(rightEdit->text(), QDir::toNativeSeparators(rightPath));
    QProgressBar* progress = window.findChild<QProgressBar*>(
        QStringLiteral("binaryProgressBar"));
    QVERIFY(progress != 0);
    QTRY_COMPARE(progress->value(), progress->maximum());
}

void WindowTests::dropRejects()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString filePath = directory.filePath(QStringLiteral("one.bin"));
    const QString filePathTwo = directory.filePath(QStringLiteral("two.bin"));
    const QString filePathThree = directory.filePath(QStringLiteral("three.bin"));
    const QString folderPath = directory.filePath(QStringLiteral("folder"));
    QVERIFY(writeTestFile(filePath, QByteArray("one")));
    QVERIFY(writeTestFile(filePathTwo, QByteArray("two")));
    QVERIFY(writeTestFile(filePathThree, QByteArray("three")));
    QVERIFY(QDir().mkpath(folderPath));

    CompareWindow window;
    window.resize(1000, 680);
    window.launchWorkflow(QStringLiteral("binary"));
    window.show();
    QCoreApplication::processEvents();
    HexViewWidget* content = window.findChild<HexViewWidget*>(QStringLiteral("leftHexView"));
    QLabel* status = window.findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    QVERIFY(content != 0);
    QVERIFY(status != 0);

    QVERIFY(sendDrop(content, QStringList() << filePath << folderPath));
    QVERIFY(status->text().contains(QStringLiteral("同为文件或同为文件夹")));
    QVERIFY(sendDrop(content,
                              QStringList() << filePath << filePathTwo << filePathThree));
    QVERIFY(status->text().contains(QStringLiteral("最多只能比较两个")));

    QVERIFY(sendUrlDrop(content,
                        QList<QUrl>() << QUrl(QStringLiteral("https://example.com/file.bin"))));
    QVERIFY(status->text().contains(QStringLiteral("只支持本地")));
}

void WindowTests::textDropEvents()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("right.txt"));
    QVERIFY(writeTestFile(leftPath, QByteArray("left\n")));
    QVERIFY(writeTestFile(rightPath, QByteArray("right\n")));

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    QWidget* page = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))
        ->currentWidget();
    TextCompareDialog* textPage = qobject_cast<TextCompareDialog*>(page);
    QComboBox* left = page ? page->findChild<QComboBox*>(QStringLiteral("textLeftPath")) : 0;
    QComboBox* right = page ? page->findChild<QComboBox*>(QStringLiteral("textRightPath")) : 0;
    QWidget* content = page ? page->findChild<QWidget*>(QStringLiteral("textLeftPane")) : 0;
    QVERIFY(textPage != 0);
    QLabel* status = page ? page->findChild<QLabel*>(QStringLiteral("textStatus")) : 0;
    QVERIFY(left != 0);
    QVERIFY(right != 0);
    QVERIFY(content != 0);
    QVERIFY(status != 0);
    QVERIFY(sendDrop(content, QStringList() << leftPath << rightPath));
    QCOMPARE(left->currentText(), QDir::toNativeSeparators(leftPath));
    QCOMPARE(right->currentText(), QDir::toNativeSeparators(rightPath));
    QTRY_VERIFY(!textPage->isComparisonRunning());
    const texttask::TextSessionState droppedState = textPage->sessionState();
    QCOMPARE(droppedState.leftInputOrigin, texttask::TextInputOrigin::FileDrop);
    QCOMPARE(droppedState.rightInputOrigin, texttask::TextInputOrigin::FileDrop);
    QCOMPARE(droppedState.sessionOrigin, texttask::TextSessionOrigin::Live);

    const QString thirdPath = directory.filePath(QStringLiteral("third.txt"));
    const QString folderPath = directory.filePath(QStringLiteral("text-folder"));
    QVERIFY(writeTestFile(thirdPath, QByteArray("third\n")));
    QVERIFY(QDir().mkpath(folderPath));
    QVERIFY(sendDrop(content, QStringList() << leftPath << folderPath));
    QVERIFY(status->text().contains(QStringLiteral("同为文件或同为文件夹")));
    QVERIFY(sendDrop(content,
                              QStringList() << leftPath << rightPath << thirdPath));
    QVERIFY(status->text().contains(QStringLiteral("最多只能比较两个")));
    QVERIFY(sendUrlDrop(content,
                        QList<QUrl>() << QUrl(QStringLiteral("https://example.com/text.txt"))));
    QVERIFY(status->text().contains(QStringLiteral("只支持本地")));
}

void WindowTests::textDropSides()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString a = QDir::toNativeSeparators(dir.filePath(QStringLiteral("a.txt")));
    const QString b = QDir::toNativeSeparators(dir.filePath(QStringLiteral("b.txt")));
    QVERIFY(writeTestFile(a, "one\n"));
    QVERIFY(writeTestFile(b, "two\n"));
    CompareWindow window;
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    auto* page = window.findChild<TextCompareDialog*>(QStringLiteral("textWorkflowPage"));
    QVERIFY(page);
    auto* left = page->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    auto* right = page->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    auto* body = page->findChild<QWidget*>(QStringLiteral("textLeftPane"));
    auto* neutral = page->findChild<QLabel*>(QStringLiteral("textStatus"));
    QVERIFY(left && right && body && neutral);
    right->setObjectName(QStringLiteral("inputB"));
    right->lineEdit()->setObjectName(QStringLiteral("editorB"));
    QVERIFY(sendDrop(right->lineEdit(), {b}));
    QCOMPARE(page->inputPath(true), b);
    QVERIFY(page->inputPath(false).isEmpty());
    QVERIFY(sendDrop(body, {a}));
    QTRY_COMPARE(page->taskState(), comparetask::TaskState::Completed);
    QTRY_VERIFY(!page->isComparisonRunning());
    QCOMPARE(page->inputPath(false), a);

    page->setInputPath(false, {});
    page->setInputPath(true, {});
    QVERIFY(sendDrop(neutral, {a}));
    QCOMPARE(page->inputPath(false), a);
    QVERIFY(sendDrop(neutral, {b}));
    QCOMPARE(page->inputPath(false), a);
    QCOMPARE(page->inputPath(true), b);
    QTRY_VERIFY(!page->isComparisonRunning());
    QCOMPARE(page->sessionState().rightInputOrigin, texttask::TextInputOrigin::FileDrop);
    QVERIFY(sendDrop(neutral, {dir.filePath(QStringLiteral("private-missing.txt"))}));
    QVERIFY(neutral->isVisible() && neutral->text().contains(QStringLiteral("不存在")));
    QVERIFY(!neutral->text().contains(QStringLiteral("private-missing")) && !neutral->text().contains(dir.path()));
    QVERIFY(sendDrop(neutral, {dir.path(), dir.path()}));
    QVERIFY(neutral->text().contains(QStringLiteral("文件夹")));
    QCOMPARE(page->inputPath(false), a);
    QCOMPARE(page->inputPath(true), b);
    QVERIFY(sendDrop(body, {b, a}));
    QTRY_VERIFY(!page->isComparisonRunning());
    QCOMPARE(page->inputPath(false), b);
    QCOMPARE(page->inputPath(true), a);
    auto* edit = page->findChild<QAbstractButton*>(QStringLiteral("textEditButton"));
    auto* buffer = page->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    QVERIFY(edit && edit->isEnabled() && buffer);
    edit->click();
    QVERIFY(!buffer->isReadOnly());
    buffer->insertPlainText(QStringLiteral("unsaved"));
    QVERIFY(page->hasUnsavedChanges());
    QVERIFY(sendDrop(body, {a}));
    QVERIFY(neutral->text().contains(QStringLiteral("编辑模式")));
    QCOMPARE(page->inputPath(false), b);
    QVERIFY(buffer->toPlainText().contains(QStringLiteral("unsaved")));
}

void WindowTests::originDefaults()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("right.txt"));
    QVERIFY(writeTestFile(leftPath, QByteArray("left\n")));
    QVERIFY(writeTestFile(rightPath, QByteArray("right\n")));

    CompareWindow source;
    source.resize(1000, 680);
    source.show();
    source.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    QStackedWidget* sourceStack = source.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(sourceStack != 0);
    TextCompareDialog* sourcePage = qobject_cast<TextCompareDialog*>(
        sourceStack->currentWidget());
    QWidget* sourceContent = sourcePage
        ? sourcePage->findChild<QWidget*>(QStringLiteral("textLeftPane")) : 0;
    QVERIFY(sourcePage != 0);
    QVERIFY(sourceContent != 0);
    QVERIFY(sendDrop(sourceContent, QStringList() << leftPath << rightPath));
    QTRY_VERIFY(!sourcePage->isComparisonRunning());
    QCOMPARE(sourcePage->sessionState().leftInputOrigin,
             texttask::TextInputOrigin::FileDrop);
    QCOMPARE(sourcePage->sessionState().rightInputOrigin,
             texttask::TextInputOrigin::FileDrop);

    QString error;
    const QString workspacePath = directory.filePath(QStringLiteral("origins.bfcworkspace"));
    QVERIFY2(source.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    QFile workspaceFile(workspacePath);
    QVERIFY(workspaceFile.open(QIODevice::ReadOnly));
    const QJsonObject workspaceRoot = QJsonDocument::fromJson(
        workspaceFile.readAll()).object();
    const QJsonArray workflows = workspaceRoot.value(QStringLiteral("workflows")).toArray();
    QCOMPARE(workflows.size(), 1);
    const QJsonObject textEntry = workflows.at(0).toObject();
    const QJsonObject textState = textEntry.value(QStringLiteral("state")).toObject();
    QCOMPARE(textState.value(QStringLiteral("textLeftInputOrigin")).toString(),
             QStringLiteral("file-drop"));
    QCOMPARE(textState.value(QStringLiteral("textRightInputOrigin")).toString(),
             QStringLiteral("file-drop"));

    const QString sessionPath = directory.filePath(QStringLiteral("origins.bfcsession"));
    QVERIFY2(source.saveCurrentSessionFile(sessionPath, true, &error), qPrintable(error));
    bincompare::WorkflowSession savedSession;
    QVERIFY2(bincompare::loadWorkflowSession(sessionPath, &savedSession, &error),
             qPrintable(error));
    QCOMPARE(savedSession.state.value(QStringLiteral("textLeftInputOrigin")).toString(),
             QStringLiteral("file-drop"));
    QCOMPARE(savedSession.state.value(QStringLiteral("textRightInputOrigin")).toString(),
             QStringLiteral("file-drop"));

    CompareWindow restoredWorkspace;
    QVERIFY2(restoredWorkspace.loadWorkspaceFile(workspacePath, &error), qPrintable(error));
    QStackedWidget* restoredWorkspaceStack = restoredWorkspace.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(restoredWorkspaceStack != 0);
    TextCompareDialog* restoredWorkspacePage = qobject_cast<TextCompareDialog*>(
        restoredWorkspaceStack->currentWidget());
    QVERIFY(restoredWorkspacePage != 0);
    QCOMPARE(restoredWorkspacePage->sessionState().leftInputOrigin,
             texttask::TextInputOrigin::FileDrop);
    QCOMPARE(restoredWorkspacePage->sessionState().rightInputOrigin,
             texttask::TextInputOrigin::FileDrop);
    QCOMPARE(restoredWorkspacePage->sessionState().sessionOrigin,
             texttask::TextSessionOrigin::WorkspaceRestore);

    CompareWindow restoredSession;
    QVERIFY2(restoredSession.loadSessionFile(sessionPath, &error), qPrintable(error));
    QStackedWidget* restoredSessionStack = restoredSession.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(restoredSessionStack != 0);
    TextCompareDialog* restoredSessionPage = qobject_cast<TextCompareDialog*>(
        restoredSessionStack->currentWidget());
    QVERIFY(restoredSessionPage != 0);
    QCOMPARE(restoredSessionPage->sessionState().leftInputOrigin,
             texttask::TextInputOrigin::FileDrop);
    QCOMPARE(restoredSessionPage->sessionState().rightInputOrigin,
             texttask::TextInputOrigin::FileDrop);
    QCOMPARE(restoredSessionPage->sessionState().sessionOrigin,
             texttask::TextSessionOrigin::SavedSession);

    QJsonObject legacyState = textState;
    legacyState.remove(QStringLiteral("textLeftInputOrigin"));
    legacyState.remove(QStringLiteral("textRightInputOrigin"));
    QJsonObject legacyEntry = textEntry;
    legacyEntry.insert(QStringLiteral("state"), legacyState);
    QJsonArray legacyWorkflows;
    legacyWorkflows.append(legacyEntry);
    QJsonObject legacyRoot = workspaceRoot;
    legacyRoot.insert(QStringLiteral("workflows"), legacyWorkflows);
    const QString legacyWorkspacePath = directory.filePath(
        QStringLiteral("origins-legacy.bfcworkspace"));
    QFile legacyWorkspaceFile(legacyWorkspacePath);
    QVERIFY(legacyWorkspaceFile.open(QIODevice::WriteOnly));
    QVERIFY(legacyWorkspaceFile.write(QJsonDocument(legacyRoot).toJson()) > 0);
    legacyWorkspaceFile.close();

    CompareWindow legacyWorkspace;
    QVERIFY2(legacyWorkspace.loadWorkspaceFile(legacyWorkspacePath, &error),
             qPrintable(error));
    QStackedWidget* legacyWorkspaceStack = legacyWorkspace.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(legacyWorkspaceStack != 0);
    TextCompareDialog* legacyWorkspacePage = qobject_cast<TextCompareDialog*>(
        legacyWorkspaceStack->currentWidget());
    QVERIFY(legacyWorkspacePage != 0);
    QCOMPARE(legacyWorkspacePage->sessionState().leftInputOrigin,
             texttask::TextInputOrigin::Unknown);
    QCOMPARE(legacyWorkspacePage->sessionState().rightInputOrigin,
             texttask::TextInputOrigin::Unknown);

    bincompare::WorkflowSession legacySession = savedSession;
    legacySession.state.remove(QStringLiteral("textLeftInputOrigin"));
    legacySession.state.remove(QStringLiteral("textRightInputOrigin"));
    const QString legacySessionPath = directory.filePath(
        QStringLiteral("origins-legacy.bfcsession"));
    QVERIFY2(bincompare::saveWorkflowSession(legacySessionPath,
                                             legacySession,
                                             &error),
             qPrintable(error));
    CompareWindow legacySessionWindow;
    QVERIFY2(legacySessionWindow.loadSessionFile(legacySessionPath, &error),
             qPrintable(error));
    QStackedWidget* legacySessionStack = legacySessionWindow.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(legacySessionStack != 0);
    TextCompareDialog* legacySessionPage = qobject_cast<TextCompareDialog*>(
        legacySessionStack->currentWidget());
    QVERIFY(legacySessionPage != 0);
    QCOMPARE(legacySessionPage->sessionState().leftInputOrigin,
             texttask::TextInputOrigin::Unknown);
    QCOMPARE(legacySessionPage->sessionState().rightInputOrigin,
             texttask::TextInputOrigin::Unknown);

    QJsonObject invalidState = textState;
    invalidState.insert(QStringLiteral("textLeftInputOrigin"),
                        QStringLiteral("invalid-origin"));
    QJsonObject invalidEntry = textEntry;
    invalidEntry.insert(QStringLiteral("state"), invalidState);
    QJsonArray invalidWorkflows;
    invalidWorkflows.append(invalidEntry);
    QJsonObject invalidRoot = workspaceRoot;
    invalidRoot.insert(QStringLiteral("workflows"), invalidWorkflows);
    const QString invalidWorkspacePath = directory.filePath(
        QStringLiteral("origins-invalid.bfcworkspace"));
    QFile invalidWorkspaceFile(invalidWorkspacePath);
    QVERIFY(invalidWorkspaceFile.open(QIODevice::WriteOnly));
    QVERIFY(invalidWorkspaceFile.write(QJsonDocument(invalidRoot).toJson()) > 0);
    invalidWorkspaceFile.close();
    CompareWindow invalidWindow;
    error.clear();
    QVERIFY(!invalidWindow.loadWorkspaceFile(invalidWorkspacePath, &error));
    QVERIFY(error.contains(QString::fromUtf8("输入来源")));
}

void WindowTests::runningDrop()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("running-left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("running-right.txt"));
    const QString replacementPath = directory.filePath(QStringLiteral("replacement.txt"));
    QByteArray runningLeft(4 * 1024 * 1024, 'a');
    QByteArray runningRight = runningLeft;
    runningRight[runningRight.size() - 1] = 'b';
    QVERIFY(writeTestFile(leftPath, runningLeft));
    QVERIFY(writeTestFile(rightPath, runningRight));
    QVERIFY(writeTestFile(replacementPath, QByteArray("replacement\n")));

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    QWidget* page = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))
        ->currentWidget();
    TextCompareDialog* textPage = qobject_cast<TextCompareDialog*>(page);
    QWidget* content = page ? page->findChild<QWidget*>(QStringLiteral("textLeftPane")) : 0;
    QComboBox* left = page ? page->findChild<QComboBox*>(QStringLiteral("textLeftPath")) : 0;
    QComboBox* right = page ? page->findChild<QComboBox*>(QStringLiteral("textRightPath")) : 0;
    QVERIFY(textPage != 0);
    QVERIFY(content != 0);
    QVERIFY(left != 0);
    QVERIFY(right != 0);

    QVERIFY(sendDrop(content, QStringList() << leftPath << rightPath));
    QVERIFY(textPage->isComparisonRunning());
    QVERIFY(!sendDrop(content, QStringList() << replacementPath));
    QCOMPARE(left->currentText(), QDir::toNativeSeparators(leftPath));
    QCOMPARE(right->currentText(), QDir::toNativeSeparators(rightPath));
    auto* status = textPage->findChild<QLabel*>(QStringLiteral("textStatus"));
    QVERIFY(status && status->isVisible());
    QVERIFY2(status->text().contains(QStringLiteral("文本比较正在运行")), qPrintable(status->text()));
    QVERIFY(status->text().contains(QStringLiteral("暂不能替换输入")));
}

void WindowTests::switchCancel()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("switch-left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("switch-right.txt"));
    QByteArray leftData(64 * 1024 * 1024, 'a');
    QByteArray rightData = leftData;
    rightData[rightData.size() - 1] = 'b';
    QVERIFY(writeTestFile(leftPath, leftData));
    QVERIFY(writeTestFile(rightPath, rightData));

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != 0);
    QVERIFY(tabs != 0);
    TextCompareDialog* firstPage = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(firstPage != 0);
    QComboBox* left = firstPage->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* right = firstPage->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QLabel* status = firstPage->findChild<QLabel*>(QStringLiteral("textStatus"));
    QVERIFY(left != 0);
    QVERIFY(right != 0);
    QVERIFY(status != 0);
    left->setCurrentText(leftPath);
    right->setCurrentText(rightPath);
    firstPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(firstPage->isComparisonRunning(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(tabs->tabText(0).contains(QStringLiteral("[比较中]")), 5000);

    window.launchWorkflow(QStringLiteral("text"));
    QVERIFY(stack->currentWidget() != firstPage);
    QCOMPARE(tabs->count(), 2);
    QTRY_VERIFY_WITH_TIMEOUT(!firstPage->isComparisonRunning(), 5000);
    QVERIFY(status->text().contains(QStringLiteral("文本比较已取消")));
    QTRY_VERIFY_WITH_TIMEOUT(!tabs->tabText(0).contains(QStringLiteral("[比较中]")), 5000);
    QCOMPARE(firstPage->inputPath(false), leftPath);
    QCOMPARE(firstPage->inputPath(true), rightPath);
}

void WindowTests::closeCancelsText()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("close-left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("close-right.txt"));
    QByteArray leftData(64 * 1024 * 1024, 'a');
    QByteArray rightData = leftData;
    rightData[rightData.size() - 1] = 'b';
    QVERIFY(writeTestFile(leftPath, leftData));
    QVERIFY(writeTestFile(rightPath, rightData));

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != 0);
    QVERIFY(tabs != 0);
    TextCompareDialog* firstPage = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(firstPage != 0);
    QPointer<TextCompareDialog> pageGuard(firstPage);
    QComboBox* left = firstPage->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* right = firstPage->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QLabel* status = firstPage->findChild<QLabel*>(QStringLiteral("textStatus"));
    QVERIFY(left != 0);
    QVERIFY(right != 0);
    QVERIFY(status != 0);
    left->setCurrentText(leftPath);
    right->setCurrentText(rightPath);
    QSignalSpy taskStates(firstPage, &TextCompareDialog::taskStateChanged);
    qRegisterMetaType<comparetask::TaskState>();
    firstPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(firstPage->isComparisonRunning(), 5000);

    tabs->tabCloseRequested(0);
    QCOMPARE(tabs->count(), 1);
    QVERIFY(pageGuard != 0);
    QTRY_VERIFY_WITH_TIMEOUT(!firstPage->isComparisonRunning(), 5000);
    QVERIFY(status->text().contains(QStringLiteral("文本比较已取消")));
    bool sawCancelRequested = false;
    bool sawCanceled = false;
    for (int index = 0; index < taskStates.size(); ++index) {
        const comparetask::TaskState state = qvariant_cast<comparetask::TaskState>(
            taskStates.at(index).at(3));
        sawCancelRequested = sawCancelRequested
            || state == comparetask::TaskState::CancelRequested;
        sawCanceled = sawCanceled || state == comparetask::TaskState::Canceled;
    }
    QVERIFY(sawCancelRequested);
    QVERIFY(sawCanceled);

    nextMessageBox(QMessageBox::Yes);
    tabs->tabCloseRequested(0);
    QTRY_VERIFY_WITH_TIMEOUT(pageGuard.isNull(), 5000);
    QCOMPARE(tabs->count(), 0);
}

void WindowTests::closeInactive()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("window-close-left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("window-close-right.txt"));
    const QByteArray leftData(64 * 1024 * 1024, 'a');
    QByteArray rightData = leftData;
    rightData[rightData.size() - 1] = 'b';
    QVERIFY(writeTestFile(leftPath, leftData));
    QVERIFY(writeTestFile(rightPath, rightData));

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != 0);
    QVERIFY(tabs != 0);
    TextCompareDialog* page = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(page != 0);
    QComboBox* left = page->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* right = page->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QLabel* status = page->findChild<QLabel*>(QStringLiteral("textStatus"));
    QVERIFY(left != 0);
    QVERIFY(right != 0);
    QVERIFY(status != 0);
    left->setCurrentText(leftPath);
    right->setCurrentText(rightPath);
    page->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(page->isComparisonRunning(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(tabs->tabText(0).contains(QStringLiteral("[比较中]")), 5000);

    window.showWorkbench();
    QCOMPARE(stack->currentWidget()->objectName(), QStringLiteral("workbenchPage"));

    QTimer responseTimer;
    QObject::connect(&responseTimer, &QTimer::timeout, [&]() {
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            QMessageBox* messageBox = qobject_cast<QMessageBox*>(widget);
            if (!messageBox) {
                continue;
            }
            const QMessageBox::StandardButton button =
                messageBox->windowTitle().contains(QStringLiteral("比较仍在进行"))
                    ? QMessageBox::No : QMessageBox::Yes;
            if (QAbstractButton* target = messageBox->button(button)) {
                target->click();
            }
        }
    });
    responseTimer.start(10);
    window.close();
    QTRY_VERIFY_WITH_TIMEOUT(!page->isComparisonRunning(), 5000);
    QVERIFY(status->text().contains(QStringLiteral("文本比较已取消")));
    QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 5000);
    responseTimer.stop();
}

void WindowTests::textTaskHistory()
{
    using State = comparetask::TaskState;
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString left = dir.filePath(QStringLiteral("left.txt"));
    const QString right = dir.filePath(QStringLiteral("right.txt"));
    QVERIFY(writeTestFile(left, "first\n"));
    QVERIFY(writeTestFile(right, "different\n"));
    TextCompareDialog page(left, right);
    TextCompareDialog other(left, right);
    page.setSession(QStringLiteral("history-a"));
    other.setSession(QStringLiteral("history-b"));
    auto* status = page.findChild<QLabel*>(QStringLiteral("textStatus"));
    auto* otherStatus = other.findChild<QLabel*>(QStringLiteral("textStatus"));
    auto* bar = page.findChild<QProgressBar*>();
    QVERIFY(status && otherStatus && bar);
    const QString idle = status->text();
    texttask::TextTaskResult unsolicited;
    unsolicited.taskId = QStringLiteral("closed-task");
    unsolicited.taskSummary.state = State::Failed;
    QVERIFY(QMetaObject::invokeMethod(&page, "handleTaskResult",
                                      Q_ARG(texttask::TextTaskResult, unsolicited)));
    QCOMPARE(status->text(), idle);
    QSignalSpy states(&page, &TextCompareDialog::taskStateChanged);
    page.recompare();
    other.recompare();
    auto* first = page.findChild<TextCompareThread*>();
    auto* foreign = other.findChild<TextCompareThread*>();
    QVERIFY(first && foreign);
    const auto firstId = first->request();
    const auto foreignId = foreign->request();
    QVERIFY(first->wait(5000) && foreign->wait(5000));
    QCoreApplication::sendPostedEvents(&page, QEvent::MetaCall);
    QCoreApplication::sendPostedEvents(&other, QEvent::MetaCall);
    QVERIFY(status->text().contains(QStringLiteral("差异")));
    const QString otherDone = otherStatus->text();

    QVERIFY(writeTestFile(right, "first\n"));
    page.recompare();
    auto* current = page.findChildren<TextCompareThread*>().last();
    QVERIFY(current != first);
    const auto id = current->request();
    QCOMPARE(id.generation, firstId.generation + 1);
    QVERIFY(id.taskId != firstId.taskId && id.sessionId != foreignId.sessionId);
    const QString scanning = status->text();
    const int progress = bar->value();
    const qsizetype count = states.count();
    // Deliver combinations before processing the real worker's queued callbacks.
    for (int mask = 1; mask < 8; ++mask) {
        texttask::TextTaskResult late;
        late.taskId = (mask & 1) ? firstId.taskId : id.taskId;
        late.sessionId = (mask & 2) ? foreignId.sessionId : id.sessionId;
        late.generation = (mask & 4) ? firstId.generation : id.generation;
        late.taskSummary.state = State::Failed;
        late.comparison.error = QStringLiteral("旧任务错误");
        current->taskStateChanged(late.taskId, late.sessionId, late.generation, State::Failed);
        current->progressUpdated(late.taskId, late.sessionId, late.generation, {});
        current->resultReady(late);
        QCOMPARE(status->text(), scanning);
        QCOMPARE(bar->value(), progress);
        QCOMPARE(states.count(), count);
    }
    QVERIFY(current->wait(5000));
    QCoreApplication::sendPostedEvents(&page, QEvent::MetaCall);
    const QString done = status->text();
    const int doneProgress = bar->value();
    QCOMPARE(page.taskState(), State::Completed);
    QCOMPARE(done, QStringLiteral("0 个差异段"));
    current->progressUpdated(id.taskId, id.sessionId, id.generation, {});
    current->taskStateChanged(id.taskId, id.sessionId, id.generation, State::Running);
    QCOMPARE(page.taskState(), State::Completed);
    QCOMPARE(status->text(), done);
    QCOMPARE(bar->value(), doneProgress);
    QCOMPARE(otherStatus->text(), otherDone);
    const QList<State> expected{State::Created, State::Queued, State::Running, State::Completed};
    QCOMPARE(states.count(), expected.size() * 2);
    for (qsizetype i = 0; i < states.count(); ++i) {
        const auto& request = i < expected.size() ? firstId : id;
        const auto& event = states.at(i);
        QCOMPARE(event.at(0).toString(), request.taskId);
        QCOMPARE(event.at(1).toString(), request.sessionId);
        QCOMPARE(event.at(2).toULongLong(), request.generation);
        QCOMPARE(qvariant_cast<State>(event.at(3)), expected.at(i % expected.size()));
    }
}

void WindowTests::textReadErrors()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("private-input.txt"));
    const QString right = dir.filePath(QStringLiteral("right.txt"));
    QVERIFY(writeTestFile(right, "sensitive fixture\n"));
    TextCompareDialog page(dir.path(), right);
    auto* status = page.findChild<QLabel*>(QStringLiteral("textStatus"));
    auto* retry = page.findChild<QToolButton*>(QStringLiteral("textStartButton"));
    QVERIFY(status && retry);
    page.recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!page.isComparisonRunning(), 5000);
    QCOMPARE(page.taskState(), comparetask::TaskState::Failed);
    QVERIFY(status->text().contains(QStringLiteral("普通文本文件")));
    QVERIFY(!status->text().contains(dir.path()) && retry->isEnabled());
    QVERIFY(writeTestFile(input, "sensitive fixture\n"));
    auto snapshot = page.sessionState();
    snapshot.leftPath = input;
    QString error;
    QVERIFY(page.restoreSessionState(snapshot, &error));
#ifdef Q_OS_WIN
    const QString acl = QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("System32/icacls.exe"));
    const QString native = QDir::toNativeSeparators(input);
    const QString sid = QStringLiteral("*S-1-1-0");
    const auto setAcl = [&](const QString& action, const QString& rule) {
        QProcess tool;
        tool.start(acl, {native, action, rule});
        return tool.waitForFinished(10000) && tool.exitStatus() == QProcess::NormalExit
            && tool.exitCode() == 0;
    };
    QVERIFY(setAcl(QStringLiteral("/deny"), sid + QStringLiteral(":(RD)")));
    auto restore = qScopeGuard([&] { setAcl(QStringLiteral("/remove:d"), sid); });
    QFile denied(input);
    QVERIFY(!denied.open(QIODevice::ReadOnly));
    page.recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!page.isComparisonRunning(), 5000);
    QCOMPARE(page.taskState(), comparetask::TaskState::Failed);
    QVERIFY2(status->text().contains(QStringLiteral("读取权限")), qPrintable(status->text()));
    QVERIFY(!status->text().contains(dir.path()) && !status->text().contains(native));
    QVERIFY(!status->text().contains(QStringLiteral("sensitive fixture")));
    QVERIFY(retry->isEnabled());
    QVERIFY(setAcl(QStringLiteral("/remove:d"), sid));
    restore.dismiss();
#endif
    retry->click();
    QTRY_VERIFY_WITH_TIMEOUT(!page.isComparisonRunning(), 5000);
    QCOMPARE(page.taskState(), comparetask::TaskState::Completed);
    QCOMPARE(status->text(), QStringLiteral("0 个差异段"));
}

void WindowTests::textViewport_data()
{
    QTest::addColumn<QSize>("requested");
    QTest::newRow("compact") << QSize(760, 520);
    QTest::newRow("wide") << QSize(1200, 720);
    QTest::newRow("maximized") << QSize();
}

void WindowTests::textViewport()
{
    QFETCH(QSize, requested);
    CompareWindow window;
    window.launchWorkflow(QStringLiteral("text"));
    if (requested.isValid()) {
        window.resize(requested);
        window.move(window.screen()->availableGeometry().topLeft() + QPoint(12, 12));
        window.show();
    } else {
        window.showMaximized();
    }
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    if (requested.isValid()) {
        QCOMPARE(window.size(), requested);
    } else {
        QVERIFY(window.isMaximized());
    }
    const QRect available = window.screen()->availableGeometry();
    const QRect client(window.mapToGlobal(QPoint()), window.size());
    const qreal dpr = window.windowHandle()->devicePixelRatio();
    qInfo() << "platform" << QGuiApplication::platformName() << "DPR" << dpr
            << "work" << available << "client" << client;
    const QString expected = qEnvironmentVariable("BFC_EXPECTED_DEVICE_PIXEL_RATIO");
    if (!expected.isEmpty()) {
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("windows"));
        QVERIFY(qAbs(dpr - expected.toDouble()) < 0.01);
    }
    QVERIFY2(available.contains(client), "Text client exceeds the visible working area");

    auto* page = window.findChild<TextCompareDialog*>(QStringLiteral("textWorkflowPage"));
    QVERIFY(page);
    auto* mainTitle = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
    QVERIFY(mainTitle && mainTitle->isVisible() && mainTitle->height() == 38);
    QMenuBar* classicMenus = window.centralWidget()->findChild<QMenuBar*>(
        QStringLiteral("sessionMenuBar"), Qt::FindDirectChildrenOnly);
    QVERIFY(classicMenus && !classicMenus->isVisible());
    for (auto* bar : window.findChildren<QMenuBar*>()) {
        QVERIFY(!bar->isVisible());
    }
    auto* newSession = window.findChild<QAction*>(QStringLiteral("newSessionRootAction"));
    QVERIFY(!classicMenus->actions().isEmpty());
    auto* session = classicMenus->actions().first()->menu();
    QVERIFY(session && newSession && newSession->isVisible()
            && session->actions().count(newSession) == 1);
    QList<QWidget*> controls = {mainTitle};
    for (const char* name : {"textLeftPath", "textRightPath", "textLeftBrowse", "textRightBrowse",
                             "textLeftPathSavePlaceholder", "textRightPathSavePlaceholder",
                             "textLeftPane", "textRightPane", "textStatus"}) {
        auto* control = page->findChild<QWidget*>(QLatin1String(name));
        QVERIFY2(control, name);
        controls.append(control);
    }
    QList<QRect> bounds;
    for (QWidget* control : controls) {
        const QRect rect(control->mapTo(&window, QPoint()), control->size());
        QVERIFY2(control->isVisible() && !rect.isEmpty() && window.rect().contains(rect),
                 qPrintable(control->objectName()));
        for (auto* owner = control->parentWidget(); owner; owner = owner->parentWidget()) {
            const QRect local(control->mapTo(owner, QPoint()), control->size());
            if (!owner->rect().contains(local)) {
                qInfo() << control->objectName() << local << "in" << owner->metaObject()->className()
                        << owner->objectName() << owner->rect() << "hint" << owner->sizeHint()
                        << "control min/max" << control->minimumSize() << control->maximumSize();
            }
            QVERIFY2(owner->rect().contains(local),
                     qPrintable(control->objectName() + " clipped by " + owner->objectName()));
        }
        for (const QRect& earlier : bounds) {
            QVERIFY2(!rect.intersects(earlier), qPrintable(control->objectName()));
        }
        bounds.append(rect);
    }
    const QString dir = qEnvironmentVariable("BFC_TEXT_CAPTURE_DIR");
    if (!dir.isEmpty()) {
        QVERIFY(window.grab().save(QDir(dir).filePath(QString::fromLatin1(QTest::currentDataTag())
                                                      + QStringLiteral(".png"))));
    }
    window.showWorkbench();
    QVERIFY(mainTitle->isVisible() && !classicMenus->isVisible());
}

void WindowTests::queuedRecompare()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("queued-left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("queued-right.txt"));
    const QByteArray leftData(64 * 1024 * 1024, 'a');
    QByteArray rightData = leftData;
    rightData[rightData.size() - 1] = 'b';
    QVERIFY(writeTestFile(leftPath, leftData));
    QVERIFY(writeTestFile(rightPath, rightData));

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QAction* recompareAction = window.findChild<QAction*>(
        QStringLiteral("viewRecompareAction"));
    QVERIFY(stack != 0);
    QVERIFY(recompareAction != 0);
    TextCompareDialog* page = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(page != 0);
    QComboBox* left = page->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* right = page->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QVERIFY(left != 0);
    QVERIFY(right != 0);

    left->setCurrentText(leftPath);
    right->setCurrentText(rightPath);
    qRegisterMetaType<comparetask::TaskState>();
    QSignalSpy taskStates(page, &TextCompareDialog::taskStateChanged);

    QVERIFY(recompareAction->isEnabled());
    recompareAction->trigger();
    // dispatchViewAction posts the Text recompare call; no task may start
    // until the receiver's event loop delivers that queued invocation.
    QCOMPARE(taskStates.count(), 0);
    QVERIFY(!page->isComparisonRunning());

    QTRY_VERIFY_WITH_TIMEOUT(page->isComparisonRunning(), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(page->taskState(), comparetask::TaskState::Running, 5000);
    int queuedCount = 0;
    int runningCount = 0;
    for (int index = 0; index < taskStates.size(); ++index) {
        const comparetask::TaskState state = qvariant_cast<comparetask::TaskState>(
            taskStates.at(index).at(3));
        if (state == comparetask::TaskState::Queued) {
            ++queuedCount;
        } else if (state == comparetask::TaskState::Running) {
            ++runningCount;
        }
    }
    QCOMPARE(queuedCount, 1);
    QCOMPARE(runningCount, 1);
    QVERIFY(!recompareAction->isEnabled());
    const QList<TextCompareThread*> runningThreads =
        page->findChildren<TextCompareThread*>();
    QCOMPARE(runningThreads.size(), 1);
    const quint64 generation = runningThreads.constFirst()->request().generation;
    QCOMPARE(generation, quint64(1));

    // A repeated request while the task is running is ignored and must not
    // create a second task or advance the Text generation.
    const int statesBeforeRepeatedRequest = taskStates.count();
    recompareAction->trigger();
    page->recompare();
    QCOMPARE(taskStates.count(), statesBeforeRepeatedRequest);
    queuedCount = 0;
    runningCount = 0;
    for (int index = 0; index < taskStates.size(); ++index) {
        const comparetask::TaskState state = qvariant_cast<comparetask::TaskState>(
            taskStates.at(index).at(3));
        if (state == comparetask::TaskState::Queued) {
            ++queuedCount;
        } else if (state == comparetask::TaskState::Running) {
            ++runningCount;
        }
    }
    QCOMPARE(queuedCount, 1);
    QCOMPARE(runningCount, 1);
    const QList<TextCompareThread*> repeatedRequestThreads =
        page->findChildren<TextCompareThread*>();
    QCOMPARE(repeatedRequestThreads.size(), 1);
    QCOMPARE(repeatedRequestThreads.constFirst()->request().generation, generation);

    page->requestCancel();
    QTRY_VERIFY_WITH_TIMEOUT(!page->isComparisonRunning(), 5000);
}

void WindowTests::closeQueued()
{
    CompareWindow window;
    window.launchWorkflow(QStringLiteral("text"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QAction* recompareAction = window.findChild<QAction*>(
        QStringLiteral("viewRecompareAction"));
    QVERIFY(stack && tabs && recompareAction);
    TextCompareDialog* page = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(page);
    QPointer<TextCompareDialog> pageGuard(page);
    qRegisterMetaType<comparetask::TaskState>();
    QSignalSpy taskStates(page, &TextCompareDialog::taskStateChanged);

    QVERIFY(recompareAction->isEnabled());
    recompareAction->trigger();
    // dispatchViewAction queues the Text callback. Close before MetaCall delivery.
    QCOMPARE(taskStates.count(), 0);
    const int closingIndex = tabs->currentIndex();
    const int previousCount = tabs->count();
    tabs->tabCloseRequested(closingIndex);
    QVERIFY(pageGuard.isNull());
    QCOMPARE(tabs->count(), previousCount - 1);

    QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
    QCoreApplication::processEvents();
    QVERIFY(window.findChildren<TextCompareThread*>().isEmpty());
    QCOMPARE(taskStates.count(), 0);
}

void WindowTests::recompareState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("action-left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("action-right.txt"));
    const QByteArray leftData(64 * 1024 * 1024, 'a');
    QByteArray rightData = leftData;
    rightData[rightData.size() - 1] = 'b';
    QVERIFY(writeTestFile(leftPath, leftData));
    QVERIFY(writeTestFile(rightPath, rightData));

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QAction* recompareAction = window.findChild<QAction*>(
        QStringLiteral("viewRecompareAction"));
    QVERIFY(stack != 0);
    QVERIFY(recompareAction != 0);
    TextCompareDialog* page = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(page != 0);
    QComboBox* left = page->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* right = page->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QVERIFY(left != 0);
    QVERIFY(right != 0);
    left->setCurrentText(leftPath);
    right->setCurrentText(rightPath);
    page->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(page->isComparisonRunning(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!recompareAction->isEnabled(), 5000);

    page->requestCancel();
    QTRY_VERIFY_WITH_TIMEOUT(!page->isComparisonRunning(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(recompareAction->isEnabled(), 5000);
}

void WindowTests::cancelTask()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("button-left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("button-right.txt"));
    const QByteArray leftData(64 * 1024 * 1024, 'a');
    QByteArray rightData = leftData;
    rightData[rightData.size() - 1] = 'b';
    QVERIFY(writeTestFile(leftPath, leftData));
    QVERIFY(writeTestFile(rightPath, rightData));

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QVERIFY(stack != 0);
    TextCompareDialog* page = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(page != 0);
    QComboBox* left = page->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* right = page->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QPushButton* cancel = page->findChild<QPushButton*>(QStringLiteral("textCancelButton"));
    QLabel* status = page->findChild<QLabel*>(QStringLiteral("textStatus"));
    QVERIFY(left != 0);
    QVERIFY(right != 0);
    QVERIFY(cancel != 0);
    QVERIFY(status != 0);
    QSignalSpy taskStates(page, &TextCompareDialog::taskStateChanged);
    qRegisterMetaType<comparetask::TaskState>();
    left->setCurrentText(leftPath);
    right->setCurrentText(rightPath);
    page->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(page->isComparisonRunning(), 5000);
    QVERIFY(cancel->isEnabled());
    cancel->click();
    QTRY_VERIFY_WITH_TIMEOUT(!page->isComparisonRunning(), 5000);
    QVERIFY(status->text().contains(QStringLiteral("文本比较已取消")));
    bool sawCancelRequested = false;
    bool sawCanceled = false;
    for (int index = 0; index < taskStates.size(); ++index) {
        const comparetask::TaskState state = qvariant_cast<comparetask::TaskState>(
            taskStates.at(index).at(3));
        sawCancelRequested = sawCancelRequested
            || state == comparetask::TaskState::CancelRequested;
        sawCanceled = sawCanceled || state == comparetask::TaskState::Canceled;
    }
    QVERIFY(sawCancelRequested);
    QVERIFY(sawCanceled);
}

void WindowTests::sessionIsolation()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString firstLeftPath = directory.filePath(QStringLiteral("first-left.txt"));
    const QString firstRightPath = directory.filePath(QStringLiteral("first-right.txt"));
    const QString secondLeftPath = directory.filePath(QStringLiteral("second-left.txt"));
    const QString secondRightPath = directory.filePath(QStringLiteral("second-right.txt"));
    const QByteArray firstLeftData(8 * 1024 * 1024, 'a');
    QByteArray firstRightData = firstLeftData;
    firstRightData[firstRightData.size() - 1] = 'b';
    const QByteArray secondPayloadData(8 * 1024 * 1024, 'c');
    QVERIFY(writeTestFile(firstLeftPath, firstLeftData));
    QVERIFY(writeTestFile(firstRightPath, firstRightData));
    QVERIFY(writeTestFile(secondLeftPath, secondPayloadData));
    QVERIFY(writeTestFile(secondRightPath, secondPayloadData));

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("text"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != 0);
    QVERIFY(tabs != 0);
    TextCompareDialog* firstPage = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(firstPage != 0);
    QComboBox* firstLeft = firstPage->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* firstRight = firstPage->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QLabel* firstStatus = firstPage->findChild<QLabel*>(QStringLiteral("textStatus"));
    QVERIFY(firstLeft != 0);
    QVERIFY(firstRight != 0);
    QVERIFY(firstStatus != 0);
    firstLeft->setCurrentText(firstLeftPath);
    firstRight->setCurrentText(firstRightPath);
    firstPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!firstPage->isComparisonRunning(), 10000);

    window.launchWorkflow(QStringLiteral("text"));
    QVERIFY(stack->currentWidget() != firstPage);
    QCOMPARE(tabs->count(), 2);
    TextCompareDialog* secondPage = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(secondPage != 0);
    QComboBox* secondLeft = secondPage->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* secondRight = secondPage->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QLabel* secondStatus = secondPage->findChild<QLabel*>(QStringLiteral("textStatus"));
    QVERIFY(secondLeft != 0);
    QVERIFY(secondRight != 0);
    QVERIFY(secondStatus != 0);
    secondLeft->setCurrentText(secondLeftPath);
    secondRight->setCurrentText(secondRightPath);
    secondPage->recompare();

    QTRY_VERIFY_WITH_TIMEOUT(!firstPage->isComparisonRunning(), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(!secondPage->isComparisonRunning(), 10000);
    QVERIFY2(firstStatus->text().contains(QStringLiteral("1 个差异段")),
             qPrintable(QStringLiteral("first=%1 | second=%2")
                            .arg(firstStatus->text(), secondStatus->text())));
    QVERIFY2(secondStatus->text().contains(QStringLiteral("0 个差异段")),
             qPrintable(QStringLiteral("first=%1 | second=%2")
                            .arg(firstStatus->text(), secondStatus->text())));
    QCOMPARE(firstPage->inputPath(false), firstLeftPath);
    QCOMPARE(firstPage->inputPath(true), firstRightPath);
    QCOMPARE(secondPage->inputPath(false), secondLeftPath);
    QCOMPARE(secondPage->inputPath(true), secondRightPath);
}

void WindowTests::folderDropEvents()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left"));
    const QString rightPath = directory.filePath(QStringLiteral("right"));
    QVERIFY(QDir().mkpath(leftPath));
    QVERIFY(QDir().mkpath(rightPath));
    QVERIFY(writeTestFile(leftPath + QStringLiteral("/same.txt"), QByteArray("same")));
    QVERIFY(writeTestFile(rightPath + QStringLiteral("/same.txt"), QByteArray("same")));

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();
    QWidget* page = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))
        ->currentWidget();
    QLineEdit* left = page ? page->findChild<QLineEdit*>(QStringLiteral("folderLeftPath")) : 0;
    QLineEdit* right = page ? page->findChild<QLineEdit*>(QStringLiteral("folderRightPath")) : 0;
    QWidget* content = page ? page->findChild<QWidget*>(QStringLiteral("folderResults")) : 0;
    QVERIFY(left != 0);
    QVERIFY(right != 0);
    QVERIFY(content != 0);
    QVERIFY(sendDrop(content, QStringList() << leftPath << rightPath));
    QCOMPARE(left->text(), QDir::toNativeSeparators(leftPath));
    QCOMPARE(right->text(), QDir::toNativeSeparators(rightPath));
}

void WindowTests::folderShell_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("compact") << QSize(760, 520);
    QTest::newRow("standard") << QSize(1200, 720);
    QTest::newRow("maximized") << QSize();
}

void WindowTests::folderShell()
{
    QFETCH(QSize, size);
    QTemporaryDir dir;
    const QString left = dir.filePath(QStringLiteral("left"));
    const QString right = dir.filePath(QStringLiteral("right"));
    QVERIFY(QDir().mkpath(left) && QDir().mkpath(right));
    QVERIFY(writeTestFile(left + QStringLiteral("/only.txt"), "left"));
    CompareWindow window;
    QVERIFY(window.openStartupArguments({left, right}));
    if (size.isValid()) {
        window.resize(size);
        window.move(window.screen()->availableGeometry().topLeft() + QPoint(6, 6));
        window.show();
    } else {
        window.showMaximized();
    }
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const QRect client(window.mapToGlobal(QPoint()), window.size());
    const auto dpr = window.windowHandle()->devicePixelRatio();
    qInfo() << "Folder client" << client << "work" << window.screen()->availableGeometry()
            << "DPR" << dpr << "platform" << QGuiApplication::platformName();
    if (size.isValid()) QCOMPARE(window.size(), size);
    else QVERIFY(window.isMaximized());
    const QString scale = qEnvironmentVariable("BFC_EXPECTED_DEVICE_PIXEL_RATIO");
    if (!scale.isEmpty()) {
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("windows"));
        QVERIFY(qAbs(scale.toDouble() - dpr) < 0.01);
        QVERIFY(window.screen()->availableGeometry().contains(client));
    }
    auto* page = window.findChild<FolderCompareDialog*>();
    QVERIFY(page);
    auto* mainTitle = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
    QVERIFY(mainTitle && mainTitle->isVisible() && mainTitle->height() == 38);
    auto* nestedMenus = page->findChild<QMenuBar*>();
    QVERIFY(!nestedMenus || !nestedMenus->isVisible());
    auto* classicMenus = window.centralWidget()->findChild<QMenuBar*>(
        QStringLiteral("sessionMenuBar"), Qt::FindDirectChildrenOnly);
    QVERIFY(classicMenus && !classicMenus->isVisible());
    auto* newSession = window.findChild<QAction*>(QStringLiteral("newSessionRootAction"));
    QVERIFY(newSession && classicMenus->actions().first()->menu()->actions().contains(newSession));
    auto* results = page->findChild<QTableView*>(QStringLiteral("folderResults"));
    auto* status = page->findChild<QLabel*>(QStringLiteral("folderStatus"));
    QVERIFY(results && status);
    QTRY_VERIFY(status->text().contains(QStringLiteral("比较完成")));
    QCOMPARE(results->model()->rowCount(), 1);
    QVERIFY2(status->contentsRect().width() >= status->fontMetrics().horizontalAdvance(status->text()),
             qPrintable(status->text()));
    for (const char* name : {"folderLeftPath", "folderRightPath", "folderResults",
                             "folderRightResults", "folderStatus"}) {
        auto* control = page->findChild<QWidget*>(QLatin1String(name));
        QVERIFY2(control && control->isVisible() && !control->visibleRegion().isEmpty(), name);
        QVERIFY2(window.rect().contains(QRect(control->mapTo(&window, QPoint()), control->size())), name);
    }
    const QString evidence = qEnvironmentVariable("BFC_FOLDER_EVIDENCE");
    if (!evidence.isEmpty()) {
        QVERIFY(window.grab().save(QDir(evidence).filePath(
            QString::fromLatin1(QTest::currentDataTag()) + QStringLiteral(".png"))));
    }
}

void WindowTests::folderLifecycle()
{
    QTemporaryDir dir;
    const QString left = dir.filePath(QStringLiteral("A"));
    const QString right = dir.filePath(QStringLiteral("B"));
    QVERIFY(QDir().mkpath(left) && QDir().mkpath(right));
    QVERIFY(writeTestFile(left + QStringLiteral("/only.txt"), "left"));
    CompareWindow window;
    window.launchWorkflow(QStringLiteral("folder"));
    window.show();
    auto* page = window.findChild<FolderCompareDialog*>();
    QVERIFY(page);
    auto* status = page->findChild<QLabel*>(QStringLiteral("folderStatus"));
    auto* results = page->findChild<QTableView*>(QStringLiteral("folderResults"));
    auto* cancel = page->findChild<QPushButton*>(QStringLiteral("folderCancelButton"));
    QVERIFY(status && results && cancel);
    auto* editMenu = page->findChild<QMenu*>(QStringLiteral("editMenu"));
    auto* copy = page->findChild<QAction*>(QStringLiteral("folderCopyToRightButtonMenuAction"));
    QVERIFY(editMenu && copy);
    emit editMenu->aboutToShow();
    QVERIFY(!copy->isEnabled());
    page->setInputPath(false, left);
    page->setInputPath(true, right);
    page->recompare();
    // The UI has not yet processed the completion, even for tiny fixtures.
    QVERIFY(!page->canRecompare());
    window.openDroppedUrls({QUrl::fromLocalFile(right), QUrl::fromLocalFile(left)});
    QCOMPARE(page->inputPath(false), left);
    QCOMPARE(page->inputPath(true), right);
    QVERIFY(status->text().contains(QStringLiteral("等待")));
    cancel->click();
    QVERIFY(!page->canRecompare());
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs);
    const int count = tabs->count();
    tabs->tabCloseRequested(tabs->currentIndex());
    QCOMPARE(tabs->count(), count);
    QVERIFY(tabs->tabText(tabs->currentIndex()).contains(QStringLiteral("比较中")));
    QTRY_VERIFY(page->canRecompare());
    QVERIFY(status->text().contains(QStringLiteral("取消")) ||
            status->text().contains(QStringLiteral("完成")));
    page->recompare();
    QTRY_VERIFY(page->canRecompare());
    QVERIFY(status->text().contains(QStringLiteral("完成")));
    QCOMPARE(results->model()->rowCount(), 1);
    QVERIFY(!tabs->tabText(tabs->currentIndex()).contains(QStringLiteral("比较中")));
    emit editMenu->aboutToShow();
    QVERIFY(copy->isEnabled());
    window.openDroppedUrls({QUrl::fromLocalFile(left + QStringLiteral("/only.txt"))});
    QVERIFY(status->text().contains(QStringLiteral("本地文件夹")));
    QCOMPARE(page->inputPath(false), left);
    page->setInputPath(true, dir.filePath(QStringLiteral("missing")));
    page->recompare();
    QTRY_VERIFY(page->canRecompare());
    QVERIFY(status->text().contains(QStringLiteral("失败")));
    QCOMPARE(results->model()->rowCount(), 0);
    page->setInputPath(true, right);
    page->recompare();
    QTRY_VERIFY(page->canRecompare());
    QCOMPARE(results->model()->rowCount(), 1);
#ifdef Q_OS_WIN
    const QString locked = left + QStringLiteral("/shared.txt");
    QVERIFY(writeTestFile(locked, "aa") && writeTestFile(right + QStringLiteral("/shared.txt"), "aa"));
    const HANDLE file = CreateFileW(QFileInfo(locked).filesystemAbsoluteFilePath().c_str(),
        GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    QVERIFY(file != INVALID_HANDLE_VALUE);
    auto release = qScopeGuard([&]() { CloseHandle(file); });
    page->recompare();
    QTRY_VERIFY(page->canRecompare());
    QVERIFY(status->text().contains(QStringLiteral("读取文件失败")));
    QCOMPARE(results->model()->rowCount(), 2);
    CloseHandle(file);
    release.dismiss();
    page->recompare();
    QTRY_VERIFY(page->canRecompare());
    QVERIFY(status->text().contains(QStringLiteral("相同 1")));
#endif
}

void WindowTests::folderListDrop_data()
{
    QTest::addColumn<bool>("right");
    QTest::addColumn<bool>("occupied");
    QTest::addColumn<bool>("confirm");
    QTest::newRow("fill-B") << true << false << false;
    QTest::newRow("fill-A") << false << false << false;
    QTest::newRow("keep-B") << true << true << false;
    QTest::newRow("replace-B") << true << true << true;
    QTest::newRow("keep-A") << false << true << false;
    QTest::newRow("replace-A") << false << true << true;
}

void WindowTests::folderListDrop()
{
    QFETCH(bool, right);
    QFETCH(bool, occupied);
    QFETCH(bool, confirm);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString other = QDir::toNativeSeparators(dir.filePath(QStringLiteral("other")));
    const QString old = QDir::toNativeSeparators(dir.filePath(QStringLiteral("old")));
    const QString fresh = QDir::toNativeSeparators(dir.filePath(QStringLiteral("new")));
    QVERIFY(QDir().mkpath(other) && QDir().mkpath(old) && QDir().mkpath(fresh));
    CompareWindow window;
    window.resize(900, 560);
    window.show();
    window.launchWorkflow(QStringLiteral("folder"));
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* page = window.findChild<FolderCompareDialog*>();
    QVERIFY(page);
    auto* view = page->findChild<QTableView*>(right ? QStringLiteral("folderRightResults")
                                                   : QStringLiteral("folderResults"));
    QVERIFY(view && view->isVisible());
    page->setInputPath(!right, other);
    if (occupied) page->setInputPath(right, old);
    auto* body = view->viewport();
    const QPoint pos = body->mapTo(&window, body->rect().center());
    QCOMPARE(window.childAt(pos), body);
    QString message;
    QTimer answer;
    connect(&answer, &QTimer::timeout, &window, [&] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            message = box->text();
            if (auto* button = box->button(confirm ? QMessageBox::Yes : QMessageBox::No)) {
                button->click();
            } else {
                box->reject();
            }
        }
    });
    answer.start(10);
    QVERIFY(sendDrop(window.windowHandle(), {fresh}, pos));
    answer.stop();
    QVERIFY(message.isEmpty());
    QCOMPARE(page->inputPath(!right), other);
    QCOMPARE(page->inputPath(right), fresh);
    QTRY_VERIFY(page->canRecompare());
}

void WindowTests::tableShell_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("compact") << QSize(760, 520);
    QTest::newRow("standard") << QSize(1200, 720);
    QTest::newRow("maximized") << QSize();
}

void WindowTests::tableShell()
{
    QFETCH(QSize, size);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString left = QDir::toNativeSeparators(dir.filePath(QStringLiteral("left.csv")));
    const QString right = QDir::toNativeSeparators(dir.filePath(QStringLiteral("right.csv")));
    QVERIFY(writeTestFile(left, "id,val\n1,alpha\n2,beta\n"));
    QVERIFY(writeTestFile(right, "id,val\n1,alpha\n2,gamma\n"));

    CompareWindow window;
    window.launchWorkflow(QStringLiteral("table"));
    if (size.isValid()) {
        window.resize(size);
        window.move(window.screen()->availableGeometry().topLeft() + QPoint(6, 6));
        window.show();
    } else {
        window.showMaximized();
    }
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const QRect client(window.mapToGlobal(QPoint()), window.size());
    const auto dpr = window.windowHandle()->devicePixelRatio();
    if (size.isValid()) QCOMPARE(window.size(), size);
    else QVERIFY(window.isMaximized());
    const QString scale = qEnvironmentVariable("BFC_EXPECTED_DEVICE_PIXEL_RATIO");
    if (!scale.isEmpty()) {
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("windows"));
        QVERIFY(qAbs(scale.toDouble() - dpr) < 0.01);
        QVERIFY(window.screen()->availableGeometry().contains(client));
    }

    auto* page = window.findChild<TableCompareDialog*>();
    QVERIFY(page);
    auto* mainTitle = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
    QVERIFY(mainTitle && mainTitle->isVisible() && mainTitle->height() == 38);
    auto* nestedMenus = page->findChild<QMenuBar*>();
    QVERIFY(!nestedMenus || !nestedMenus->isVisible());
    auto* classicMenus = window.centralWidget()->findChild<QMenuBar*>(
        QStringLiteral("sessionMenuBar"), Qt::FindDirectChildrenOnly);
    QVERIFY(classicMenus && !classicMenus->isVisible());
    auto* newSession = window.findChild<QAction*>(QStringLiteral("newSessionRootAction"));
    QVERIFY(newSession && classicMenus->actions().first()->menu()->actions().contains(newSession));

    auto* leftResults = page->findChild<QTableView*>(QStringLiteral("tableResults"));
    auto* status = page->findChild<QLabel*>(QStringLiteral("tableStatus"));
    QVERIFY(leftResults && status);
    QVERIFY(sendDrop(leftResults, {left, right}));
    QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("表格比较完成")), 5000);
    QTRY_VERIFY(!page->busy());
    QCOMPARE(leftResults->model()->rowCount(), 2);
    auto* diffFilter = page->findChild<QToolButton*>(QStringLiteral("tableDifferencesButton"));
    QVERIFY(diffFilter != 0);
    diffFilter->click();
    QCoreApplication::processEvents();
    QCOMPARE(leftResults->model()->rowCount(), 1);
    QVERIFY2(status->contentsRect().width() >= status->fontMetrics().horizontalAdvance(status->text()),
             qPrintable(status->text()));
    for (const char* name : {"tableLeftPath", "tableRightPath", "tableResults",
                             "tableRightResults", "tableStatus"}) {
        auto* control = page->findChild<QWidget*>(QLatin1String(name));
        QVERIFY2(control && control->isVisible() && !control->visibleRegion().isEmpty(), name);
        QVERIFY2(window.rect().contains(QRect(control->mapTo(&window, QPoint()), control->size())), name);
    }
}

void WindowTests::tableLifecycle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString a = QDir::toNativeSeparators(dir.filePath(QStringLiteral("a.csv")));
    const QString b = QDir::toNativeSeparators(dir.filePath(QStringLiteral("b.csv")));
    const QString c = QDir::toNativeSeparators(dir.filePath(QStringLiteral("c.csv")));
    const QString html = QDir::toNativeSeparators(dir.filePath(QStringLiteral("x.html")));
    QVERIFY(writeTestFile(a, "id,v\n1,10\n"));
    QVERIFY(writeTestFile(b, "id,v\n1,20\n"));
    QVERIFY(writeTestFile(c, "id,v\n1,10\n"));
    QVERIFY(writeTestFile(html, "<table><tr><td>1</td></tr></table>"));

    CompareWindow window;
    window.resize(1100, 700);
    window.show();
    window.launchWorkflow(QStringLiteral("table"));
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto* page = window.findChild<TableCompareDialog*>();
    auto* leftView = page ? page->findChild<QTableView*>(QStringLiteral("tableResults")) : nullptr;
    auto* rightView = page ? page->findChild<QTableView*>(QStringLiteral("tableRightResults")) : nullptr;
    auto* status = page ? page->findChild<QLabel*>(QStringLiteral("tableStatus")) : nullptr;
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(page && leftView && rightView && status && tabs);

    // 1. Single-side drop onto left then right list fills each side without asking to replace left.
    QVERIFY(sendDrop(leftView, {a}));
    QCOMPARE(page->inputPath(false), a);
    QVERIFY(page->inputPath(true).isEmpty());
    QVERIFY(sendDrop(rightView, {b}));
    QCOMPARE(page->inputPath(false), a);
    QCOMPARE(page->inputPath(true), b);
    QTRY_VERIFY_WITH_TIMEOUT(!page->busy() && status->text().contains(QStringLiteral("表格比较完成")), 5000);
    QCOMPARE(leftView->model()->rowCount(), 1);

    // 2. Occupied right-side drop replaces immediately and auto-recompares when clean.
    QVERIFY(sendDrop(rightView, {c}));
    QTRY_VERIFY_WITH_TIMEOUT(!page->busy() && status->text().contains(QStringLiteral("内容相同")), 5000);
    QCOMPARE(page->inputPath(true), c);

    // 3. Invalid directory drop shows Chinese status; CSV + HTML cross-format drop compares directly.
    QVERIFY(sendDrop(leftView, {dir.path()}));
    QVERIFY2(status->text().contains(QStringLiteral("表格文件")), qPrintable(status->text()));
    QCOMPARE(page->inputPath(false), a);
    QVERIFY(sendDrop(leftView, {a, html}));
    QTRY_VERIFY_WITH_TIMEOUT(!page->busy() && status->text().contains(QStringLiteral("表格比较完成")), 5000);
    QCOMPARE(page->inputPath(false), a);
    QCOMPARE(page->inputPath(true), html);

    // 4. Workspace save & restore roundtrips table options through TableCompareDialog state API.
    auto* keySpin = page->findChild<QSpinBox*>(QStringLiteral("tableKeyColumn"));
    auto* ignoreCase = page->findChild<QCheckBox*>(QStringLiteral("tableIgnoreCase"));
    QVERIFY(keySpin && ignoreCase);
    keySpin->setValue(0);
    ignoreCase->setChecked(true);
    const QString workspacePath = dir.filePath(QStringLiteral("table.bfcworkspace"));
    QString error;
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    CompareWindow restored;
    QVERIFY2(restored.loadWorkspaceFile(workspacePath, &error), qPrintable(error));
    auto* restoredPage = restored.findChild<TableCompareDialog*>();
    QVERIFY(restoredPage);
    QCOMPARE(restoredPage->inputPath(false), a);
    QCOMPARE(restoredPage->inputPath(true), html);
    QCOMPARE(restoredPage->findChild<QSpinBox*>(QStringLiteral("tableKeyColumn"))->value(), 0);
    QVERIFY(restoredPage->findChild<QCheckBox*>(QStringLiteral("tableIgnoreCase"))->isChecked());

    // 5. Running task rejects busy drop and tab-close cancels instead of destroying live worker.
    const QString bigA = QDir::toNativeSeparators(dir.filePath(QStringLiteral("bigA.csv")));
    const QString bigB = QDir::toNativeSeparators(dir.filePath(QStringLiteral("bigB.csv")));
    QByteArray bigData;
    bigData.reserve(10 * 1024 * 1024);
    bigData.append("id,val\n");
    for (int i = 0; i < 200000; ++i) {
        bigData.append(QByteArray::number(i));
        bigData.append(",abcdefghijklmnopqrstuvwxyz0123456789\n");
    }
    QVERIFY(writeTestFile(bigA, bigData));
    bigData[bigData.size() - 2] = 'Z';
    QVERIFY(writeTestFile(bigB, bigData));
    page->setInputPath(false, bigA);
    page->setInputPath(true, bigB);
    page->recompare();
    QVERIFY(page->busy());
    QVERIFY(!sendDrop(leftView, {a}));
    QVERIFY2(status->text().contains(QStringLiteral("正在运行")), qPrintable(status->text()));
    QCOMPARE(page->inputPath(false), bigA);
    tabs->tabCloseRequested(tabs->currentIndex());
    QCOMPARE(tabs->count(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(!page->busy(), 10000);
    QVERIFY2(status->text().contains(QStringLiteral("已取消")) || status->text().contains(QStringLiteral("比较完成")),
             qPrintable(status->text()));
}

void WindowTests::readonlyShell_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("compact") << QSize(760, 520);
    QTest::newRow("standard") << QSize(1200, 720);
    QTest::newRow("maximized") << QSize();
}

void WindowTests::readonlyShell()
{
    QFETCH(QSize, size);
    struct Spec {
        const char* workflow;
        const char* leftPath;
        const char* rightPath;
        const char* leftView;
        const char* rightView;
        const char* status;
    };
    const QList<Spec> specs = {
        {"image", "imageLeftPath", "imageRightPath", "imageLeftScroll", "imageRightScroll", "imageStatus"},
        {"archive", "archiveLeftPath", "archiveRightPath", "archiveResults", "archiveRightResults", "archiveStatus"},
        {"executable", "executableLeftPath", "executableRightPath", "executableResults", "executableRightResults", "executableStatus"},
        {"media", "mediaLeftPath", "mediaRightPath", "mediaResults", "mediaRightResults", "mediaStatus"},
        {"registry", "registryLeftPath", "registryRightPath", "registryResults", "registryRightResults", "registryStatus"}
    };

    CompareWindow window;
    if (size.isValid()) {
        window.resize(size);
        window.move(window.screen()->availableGeometry().topLeft() + QPoint(6, 6));
        window.show();
    } else {
        window.showMaximized();
    }
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const QRect client(window.mapToGlobal(QPoint()), window.size());
    const auto dpr = window.windowHandle()->devicePixelRatio();
    if (size.isValid()) QCOMPARE(window.size(), size);
    else QVERIFY(window.isMaximized());
    const QString scale = qEnvironmentVariable("BFC_EXPECTED_DEVICE_PIXEL_RATIO");
    if (!scale.isEmpty()) {
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("windows"));
        QVERIFY(qAbs(scale.toDouble() - dpr) < 0.01);
        QVERIFY(window.screen()->availableGeometry().contains(client));
    }

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* newSession = window.findChild<QAction*>(QStringLiteral("newSessionRootAction"));
    QVERIFY(stack && newSession);
    for (const Spec& spec : specs) {
        window.launchWorkflow(QLatin1String(spec.workflow));
        QCoreApplication::processEvents();
        QWidget* page = stack->currentWidget();
        QVERIFY2(page != nullptr, spec.workflow);
        auto* mainTitle = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
        QVERIFY2(mainTitle && mainTitle->isVisible() && mainTitle->height() == 38, spec.workflow);
        auto* nestedMenus = page->findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
        QVERIFY2(!nestedMenus || !nestedMenus->isVisible(), spec.workflow);
        auto* classicMenus = window.centralWidget()->findChild<QMenuBar*>(
            QStringLiteral("sessionMenuBar"), Qt::FindDirectChildrenOnly);
        QVERIFY2(classicMenus && !classicMenus->isVisible(), spec.workflow);
        QVERIFY2(classicMenus->actions().first()->menu()->actions().contains(newSession), spec.workflow);
        QCOMPARE(page->findChildren<QWidget*>(QStringLiteral("sessionCommandRow")).size(), 1);
        QCOMPARE(page->findChildren<QWidget*>(QStringLiteral("sessionPathBar")).size(), 1);
        for (const char* name : {spec.leftPath, spec.rightPath, spec.leftView, spec.rightView, spec.status}) {
            auto* control = page->findChild<QWidget*>(QLatin1String(name));
            QVERIFY2(control && control->isVisible() && !control->visibleRegion().isEmpty(), name);
            QVERIFY2(window.rect().contains(QRect(control->mapTo(&window, QPoint()), control->size())), name);
        }
    }
}

void WindowTests::readonlyLifecycle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pngA = QDir::toNativeSeparators(dir.filePath(QStringLiteral("a.png")));
    const QString pngB = QDir::toNativeSeparators(dir.filePath(QStringLiteral("b.png")));
    const QString pngC = QDir::toNativeSeparators(dir.filePath(QStringLiteral("c.png")));
    QImage img(16, 16, QImage::Format_ARGB32);
    img.fill(Qt::red);
    QVERIFY(img.save(pngA));
    QVERIFY(img.save(pngC));
    img.fill(Qt::blue);
    QVERIFY(img.save(pngB));

    const QString regA = QDir::toNativeSeparators(dir.filePath(QStringLiteral("a.reg")));
    const QString regB = QDir::toNativeSeparators(dir.filePath(QStringLiteral("b.reg")));
    const QString regC = QDir::toNativeSeparators(dir.filePath(QStringLiteral("c.reg")));
    QVERIFY(writeTestFile(regA, "Windows Registry Editor Version 5.00\r\n\r\n[HKEY_CURRENT_USER\\Software\\CompareTest]\r\n\"Val\"=\"1\"\r\n"));
    QVERIFY(writeTestFile(regB, "Windows Registry Editor Version 5.00\r\n\r\n[HKEY_CURRENT_USER\\Software\\CompareTest]\r\n\"Val\"=\"2\"\r\n"));
    QVERIFY(writeTestFile(regC, "Windows Registry Editor Version 5.00\r\n\r\n[HKEY_CURRENT_USER\\Software\\CompareTest]\r\n\"Val\"=\"1\"\r\n"));

    const QString dummyA = QDir::toNativeSeparators(dir.filePath(QStringLiteral("a.bin")));
    const QString dummyB = QDir::toNativeSeparators(dir.filePath(QStringLiteral("b.bin")));
    QVERIFY(writeTestFile(dummyA, "A"));
    QVERIFY(writeTestFile(dummyB, "B"));

    CompareWindow window;
    window.resize(1100, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack && tabs);

    // 1. Image: left/right scroll drop, auto-compare, replace confirm, invalid dir reject.
    window.launchWorkflow(QStringLiteral("image"));
    auto* imagePage = qobject_cast<ImageCompareDialog*>(stack->currentWidget());
    QVERIFY(imagePage);
    auto* imgLeft = imagePage->findChild<QWidget*>(QStringLiteral("imageLeftScroll"));
    auto* imgRight = imagePage->findChild<QWidget*>(QStringLiteral("imageRightScroll"));
    auto* imgStatus = imagePage->findChild<QLabel*>(QStringLiteral("imageStatus"));
    QVERIFY(imgLeft && imgRight && imgStatus);
    QVERIFY(sendDrop(imgLeft, {pngA}));
    QCOMPARE(imagePage->inputPath(false), pngA);
    QVERIFY(imagePage->inputPath(true).isEmpty());
    QVERIFY(tabs->tabText(tabs->currentIndex()).endsWith(QLatin1Char('*')));
    QVERIFY(sendDrop(imgRight, {pngB}));
    QCOMPARE(imagePage->inputPath(true), pngB);
    QTRY_VERIFY_WITH_TIMEOUT(!imagePage->busy() && imgStatus->text().contains(QStringLiteral("图像比较完成")), 5000);
    QVERIFY(sendDrop(imgRight, {pngC}));
    QTRY_VERIFY_WITH_TIMEOUT(!imagePage->busy() && imgStatus->text().contains(QStringLiteral("差异像素 0")), 5000);
    QVERIFY(sendDrop(imgLeft, {dir.path()}));
    QVERIFY2(imgStatus->text().contains(QStringLiteral("图片文件")), qPrintable(imgStatus->text()));
    QCOMPARE(imagePage->inputPath(false), pngA);
    imagePage->findChild<QSpinBox*>(QStringLiteral("imageTolerance"))->setValue(12);
    imagePage->findChild<QCheckBox*>(QStringLiteral("imageCompareAlpha"))->setChecked(false);

    // 2. Registry: left/right view drop, auto-compare, invalid dir reject.
    window.launchWorkflow(QStringLiteral("registry"));
    auto* regPage = qobject_cast<RegistryCompareDialog*>(stack->currentWidget());
    QVERIFY(regPage);
    auto* regLeft = regPage->findChild<QWidget*>(QStringLiteral("registryResults"));
    auto* regRight = regPage->findChild<QWidget*>(QStringLiteral("registryRightResults"));
    auto* regStatus = regPage->findChild<QLabel*>(QStringLiteral("registryStatus"));
    QVERIFY(regLeft && regRight && regStatus);
    QVERIFY(sendDrop(regLeft, {regA}));
    QVERIFY(sendDrop(regRight, {regB}));
    QTRY_VERIFY_WITH_TIMEOUT(!regPage->busy() && regStatus->text().contains(QStringLiteral("注册表比较完成")), 5000);
    QVERIFY(sendDrop(regLeft, {dir.path()}));
    QVERIFY2(regStatus->text().contains(QStringLiteral("注册表导出文件")), qPrintable(regStatus->text()));
    regPage->findChild<QSpinBox*>(QStringLiteral("registrySortMemory"))->setValue(32);

    // 3. Archive, Executable, Media: single-side drop + directory reject + options.
    window.launchWorkflow(QStringLiteral("archive"));
    auto* archivePage = qobject_cast<ArchiveCompareDialog*>(stack->currentWidget());
    QVERIFY(archivePage);
    QVERIFY(sendDrop(archivePage->findChild<QWidget*>(QStringLiteral("archiveResults")), {dummyA}));
    QCOMPARE(archivePage->inputPath(false), dummyA);
    QVERIFY(sendDrop(archivePage->findChild<QWidget*>(QStringLiteral("archiveResults")), {dir.path()}));
    QVERIFY(archivePage->findChild<QLabel*>(QStringLiteral("archiveStatus"))->text().contains(QStringLiteral("ZIP")));
    archivePage->setInputPath(true, dummyB);
    archivePage->findChild<QCheckBox*>(QStringLiteral("archiveCompareTimestamps"))->setChecked(true);

    window.launchWorkflow(QStringLiteral("executable"));
    auto* execPage = qobject_cast<ExecutableCompareDialog*>(stack->currentWidget());
    QVERIFY(execPage);
    QVERIFY(sendDrop(execPage->findChild<QWidget*>(QStringLiteral("executableResults")), {dummyA}));
    QCOMPARE(execPage->inputPath(false), dummyA);
    QVERIFY(sendDrop(execPage->findChild<QWidget*>(QStringLiteral("executableResults")), {dir.path()}));
    QVERIFY(execPage->findChild<QLabel*>(QStringLiteral("executableStatus"))->text().contains(QStringLiteral("PE")));
    execPage->setInputPath(true, dummyB);
    execPage->findChild<QCheckBox*>(QStringLiteral("executableDifferencesOnly"))->setChecked(true);

    window.launchWorkflow(QStringLiteral("media"));
    auto* mediaPage = qobject_cast<MediaCompareDialog*>(stack->currentWidget());
    QVERIFY(mediaPage);
    QVERIFY(sendDrop(mediaPage->findChild<QWidget*>(QStringLiteral("mediaResults")), {dummyA}));
    QCOMPARE(mediaPage->inputPath(false), dummyA);
    QVERIFY(sendDrop(mediaPage->findChild<QWidget*>(QStringLiteral("mediaResults")), {dir.path()}));
    QVERIFY(mediaPage->findChild<QLabel*>(QStringLiteral("mediaStatus"))->text().contains(QStringLiteral("媒体")));
    mediaPage->setInputPath(true, dummyB);
    mediaPage->findChild<QCheckBox*>(QStringLiteral("mediaDifferencesOnly"))->setChecked(true);

    // 4. Multi-tab workspace save & restore across all 5 read-only viewers.
    const QString workspacePath = dir.filePath(QStringLiteral("readonly.bfcworkspace"));
    QString error;
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    CompareWindow restored;
    QVERIFY2(restored.loadWorkspaceFile(workspacePath, &error), qPrintable(error));
    auto* rImage = restored.findChild<ImageCompareDialog*>();
    auto* rArchive = restored.findChild<ArchiveCompareDialog*>();
    auto* rExec = restored.findChild<ExecutableCompareDialog*>();
    auto* rMedia = restored.findChild<MediaCompareDialog*>();
    auto* rReg = restored.findChild<RegistryCompareDialog*>();
    QVERIFY(rImage && rArchive && rExec && rMedia && rReg);
    QCOMPARE(rImage->inputPath(false), pngA);
    QCOMPARE(rImage->inputPath(true), pngC);
    QCOMPARE(rImage->findChild<QSpinBox*>(QStringLiteral("imageTolerance"))->value(), 12);
    QVERIFY(!rImage->findChild<QCheckBox*>(QStringLiteral("imageCompareAlpha"))->isChecked());
    QCOMPARE(rArchive->inputPath(false), dummyA);
    QCOMPARE(rArchive->inputPath(true), dummyB);
    QVERIFY(rArchive->findChild<QCheckBox*>(QStringLiteral("archiveCompareTimestamps"))->isChecked());
    QCOMPARE(rExec->inputPath(false), dummyA);
    QCOMPARE(rExec->inputPath(true), dummyB);
    QVERIFY(rExec->findChild<QCheckBox*>(QStringLiteral("executableDifferencesOnly"))->isChecked());
    QCOMPARE(rMedia->inputPath(false), dummyA);
    QCOMPARE(rMedia->inputPath(true), dummyB);
    QVERIFY(rMedia->findChild<QCheckBox*>(QStringLiteral("mediaDifferencesOnly"))->isChecked());
    QCOMPARE(rReg->inputPath(false), regA);
    QCOMPARE(rReg->inputPath(true), regB);
    QCOMPARE(rReg->findChild<QSpinBox*>(QStringLiteral("registrySortMemory"))->value(), 32);
}

void WindowTests::mergeShell_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("compact") << QSize(760, 520);
    QTest::newRow("standard") << QSize(1200, 720);
    QTest::newRow("maximized") << QSize();
}

void WindowTests::mergeShell()
{
    QFETCH(QSize, size);
    CompareWindow window;
    if (size.isValid()) {
        window.resize(size);
        window.move(window.screen()->availableGeometry().topLeft() + QPoint(6, 6));
        window.show();
    } else {
        window.showMaximized();
    }
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const QRect client(window.mapToGlobal(QPoint()), window.size());
    const auto dpr = window.windowHandle()->devicePixelRatio();
    if (size.isValid()) QCOMPARE(window.size(), size);
    else QVERIFY(window.isMaximized());
    const QString scale = qEnvironmentVariable("BFC_EXPECTED_DEVICE_PIXEL_RATIO");
    if (!scale.isEmpty()) {
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("windows"));
        QVERIFY(qAbs(scale.toDouble() - dpr) < 0.01);
        QVERIFY(window.screen()->availableGeometry().contains(client));
    }

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* newSession = window.findChild<QAction*>(QStringLiteral("newSessionRootAction"));
    QVERIFY(stack && newSession);

    const QList<QPair<const char*, QStringList>> specs = {
        {"merge", {QStringLiteral("basePathEdit"), QStringLiteral("leftPathEdit"),
                   QStringLiteral("rightPathEdit"), QStringLiteral("mergeOutputEdit"),
                   QStringLiteral("mergeStatus")}},
        {"foldermerge", {QStringLiteral("folderMergeLeftPath"), QStringLiteral("folderMergeBasePath"),
                         QStringLiteral("folderMergeRightPath"), QStringLiteral("folderMergeOutputPath"),
                         QStringLiteral("folderMergeResults"), QStringLiteral("folderMergeStatus")}}
    };
    for (const auto& spec : specs) {
        window.launchWorkflow(QLatin1String(spec.first));
        QCoreApplication::processEvents();
        QWidget* page = stack->currentWidget();
        QVERIFY2(page != nullptr, spec.first);
        auto* mainTitle = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
        QVERIFY2(mainTitle && mainTitle->isVisible() && mainTitle->height() == 38, spec.first);
        auto* nestedMenus = page->findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
        QVERIFY2(!nestedMenus || !nestedMenus->isVisible(), spec.first);
        auto* classicMenus = window.centralWidget()->findChild<QMenuBar*>(
            QStringLiteral("sessionMenuBar"), Qt::FindDirectChildrenOnly);
        QVERIFY2(classicMenus && !classicMenus->isVisible(), spec.first);
        QVERIFY2(classicMenus->actions().first()->menu()->actions().contains(newSession), spec.first);
        QCOMPARE(page->findChildren<QWidget*>(QStringLiteral("sessionCommandRow")).size(), 1);
        QCOMPARE(page->findChildren<QWidget*>(QStringLiteral("sessionPathBar")).size(), 1);
        for (const QString& name : spec.second) {
            auto* control = page->findChild<QWidget*>(name);
            QVERIFY2(control && control->isVisible() && !control->visibleRegion().isEmpty(), qPrintable(name));
            QVERIFY2(window.rect().contains(QRect(control->mapTo(&window, QPoint()), control->size())), qPrintable(name));
        }
    }
}

void WindowTests::mergeLifecycle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftTxt = QDir::toNativeSeparators(dir.filePath(QStringLiteral("left.txt")));
    const QString baseTxt = QDir::toNativeSeparators(dir.filePath(QStringLiteral("base.txt")));
    const QString rightTxt = QDir::toNativeSeparators(dir.filePath(QStringLiteral("right.txt")));
    const QString bigTxt = QDir::toNativeSeparators(dir.filePath(QStringLiteral("big.txt")));
    QVERIFY(writeTestFile(leftTxt, "a\nleft\nz\n"));
    QVERIFY(writeTestFile(baseTxt, "a\nbase\nz\n"));
    QVERIFY(writeTestFile(rightTxt, "a\nright\nz\n"));
    QVERIFY(writeTestFile(bigTxt, QByteArray("line content for merge cancel\n").repeated(120000)));

    const QString leftDir = QDir::toNativeSeparators(dir.filePath(QStringLiteral("f_left")));
    const QString baseDir = QDir::toNativeSeparators(dir.filePath(QStringLiteral("f_base")));
    const QString rightDir = QDir::toNativeSeparators(dir.filePath(QStringLiteral("f_right")));
    const QString outDir = QDir::toNativeSeparators(dir.filePath(QStringLiteral("f_out")));
    QVERIFY(QDir().mkpath(leftDir) && QDir().mkpath(baseDir) && QDir().mkpath(rightDir));
    QVERIFY(writeTestFile(baseDir + QStringLiteral("/item.txt"), "base"));
    QVERIFY(writeTestFile(leftDir + QStringLiteral("/item.txt"), "left"));
    QVERIFY(writeTestFile(rightDir + QStringLiteral("/item.txt"), "base"));

    CompareWindow window;
    window.resize(1100, 720);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack && tabs);

    // 1. TextMerge: 3-file drop, invalid directory reject, busy drop reject + tab-close cancel.
    window.launchWorkflow(QStringLiteral("merge"));
    auto* mergePage = qobject_cast<TextMergeDialog*>(stack->currentWidget());
    QVERIFY(mergePage);
    auto* mergeStatus = mergePage->findChild<QLabel*>(QStringLiteral("mergeStatus"));
    auto* mergeOutput = mergePage->findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
    auto* mergeStart = mergePage->findChild<QPushButton*>(QStringLiteral("mergeButton"));
    QVERIFY(mergeStatus && mergeOutput && mergeStart);
    QVERIFY(sendDrop(mergeOutput, {leftTxt, baseTxt, rightTxt}));
    QCOMPARE(mergePage->inputPath(1), leftTxt);
    QCOMPARE(mergePage->inputPath(0), baseTxt);
    QCOMPARE(mergePage->inputPath(2), rightTxt);
    QVERIFY(tabs->tabText(tabs->currentIndex()).endsWith(QLatin1Char('*')));
    QVERIFY(sendDrop(mergeOutput, {leftDir}));
    QVERIFY2(mergeStatus->text().contains(QStringLiteral("文本文件")), qPrintable(mergeStatus->text()));
    QCOMPARE(mergePage->inputPath(1), leftTxt);
    mergePage->findChild<QCheckBox*>(QStringLiteral("mergeIgnoreWhitespace"))->setChecked(true);
    mergePage->findChild<QCheckBox*>(QStringLiteral("mergeIgnoreCase"))->setChecked(true);
    mergePage->findChild<QSpinBox*>(QStringLiteral("mergeLookahead"))->setValue(128);

    // 2. FolderMerge: 3-folder drop, invalid file reject, analyze preview & execute enablement.
    window.launchWorkflow(QStringLiteral("foldermerge"));
    auto* fmPage = qobject_cast<FolderMergeDialog*>(stack->currentWidget());
    QVERIFY(fmPage);
    auto* fmTable = fmPage->findChild<QTableWidget*>(QStringLiteral("folderMergeResults"));
    auto* fmStatus = fmPage->findChild<QLabel*>(QStringLiteral("folderMergeStatus"));
    auto* fmExec = fmPage->findChild<QPushButton*>(QStringLiteral("folderMergeExecute"));
    QVERIFY(fmTable && fmStatus && fmExec);
    QVERIFY(sendDrop(fmTable, {leftDir, baseDir, rightDir}));
    QCOMPARE(fmPage->inputPath(0), leftDir);
    QCOMPARE(fmPage->inputPath(1), baseDir);
    QCOMPARE(fmPage->inputPath(2), rightDir);
    QVERIFY(sendDrop(fmTable, {leftTxt}));
    QVERIFY2(fmStatus->text().contains(QStringLiteral("文件夹")), qPrintable(fmStatus->text()));
    fmPage->setInputPath(3, outDir);
    fmPage->analyze();
    QTRY_VERIFY_WITH_TIMEOUT(!fmPage->busy() && fmTable->rowCount() == 1, 5000);
    QVERIFY(fmExec->isEnabled());

    // 3. Multi-tab workspace save & restore roundtrips both merge workflows via typed state API.
    const QString workspacePath = dir.filePath(QStringLiteral("merge-both.bfcworkspace"));
    QString error;
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    CompareWindow restored;
    QVERIFY2(restored.loadWorkspaceFile(workspacePath, &error), qPrintable(error));
    auto* rMerge = restored.findChild<TextMergeDialog*>();
    auto* rFm = restored.findChild<FolderMergeDialog*>();
    QVERIFY(rMerge && rFm);
    QCOMPARE(rMerge->inputPath(0), baseTxt);
    QCOMPARE(rMerge->inputPath(1), leftTxt);
    QCOMPARE(rMerge->inputPath(2), rightTxt);
    QVERIFY(rMerge->findChild<QCheckBox*>(QStringLiteral("mergeIgnoreWhitespace"))->isChecked());
    QVERIFY(rMerge->findChild<QCheckBox*>(QStringLiteral("mergeIgnoreCase"))->isChecked());
    QCOMPARE(rMerge->findChild<QSpinBox*>(QStringLiteral("mergeLookahead"))->value(), 128);
    QCOMPARE(rFm->inputPath(0), leftDir);
    QCOMPARE(rFm->inputPath(1), baseDir);
    QCOMPARE(rFm->inputPath(2), rightDir);
    QCOMPARE(rFm->inputPath(3), outDir);

    // 4. Active TextMerge rejects busy drop and tab-close cancels instead of closing.
    tabs->setCurrentIndex(tabs->currentIndex() - 1);
    QCoreApplication::processEvents();
    QCOMPARE(stack->currentWidget(), static_cast<QWidget*>(mergePage));
    mergePage->setInputPath(2, bigTxt);
    mergeStart->click();
    if (mergePage->busy()) {
        QVERIFY(!sendDrop(mergeOutput, {leftTxt}));
        QVERIFY2(mergeStatus->text().contains(QStringLiteral("正在运行")), qPrintable(mergeStatus->text()));
        const int beforeCount = tabs->count();
        tabs->tabCloseRequested(tabs->currentIndex());
        QCOMPARE(tabs->count(), beforeCount);
    }
    QTRY_VERIFY_WITH_TIMEOUT(!mergePage->busy(), 10000);
}

void WindowTests::structuredDropEvents()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("input.dat"));
    QVERIFY(writeTestFile(path, QByteArray("input")));

    const QList<QString> workflows = {
        QStringLiteral("table"), QStringLiteral("image"),
        QStringLiteral("archive"), QStringLiteral("executable"),
        QStringLiteral("media"), QStringLiteral("registry")
    };
    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    for (const QString& workflow : workflows) {
        window.launchWorkflow(workflow);
        QCoreApplication::processEvents();
        QStackedWidget* stack = window.findChild<QStackedWidget*>(
            QStringLiteral("workflowStack"));
        QVERIFY(stack != 0);
        QWidget* page = stack->currentWidget();
        QVERIFY(page != 0);
        const QString contentName = workflow == QLatin1String("image")
            ? QStringLiteral("imageLeftPreview")
            : workflow + QStringLiteral("Results");
        QWidget* content = page->findChild<QWidget*>(contentName);
        QVERIFY2(content != 0, qPrintable(workflow + QStringLiteral(" content missing")));
        QVERIFY(sendDrop(content, QStringList() << path));
        QWidget* left = page->findChild<QWidget*>(workflow + QStringLiteral("LeftPath"));
        QVERIFY2(left != 0, qPrintable(workflow + QStringLiteral(" left path missing")));
        if (QLineEdit* edit = qobject_cast<QLineEdit*>(left)) {
            QCOMPARE(edit->text(), QDir::toNativeSeparators(path));
        } else if (QComboBox* combo = qobject_cast<QComboBox*>(left)) {
            QCOMPARE(combo->currentText(), QDir::toNativeSeparators(path));
        } else {
            QFAIL("structured workflow left path must be a line edit or combo box");
        }
    }
}

void WindowTests::dropStatus()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("input.bin"));
    QVERIFY(writeTestFile(path, QByteArray("input")));

    CompareWindow window;
    window.resize(1000, 680);
    window.launchWorkflow(QStringLiteral("binary"));
    window.show();
    QCoreApplication::processEvents();
    HexViewWidget* content = window.findChild<HexViewWidget*>(QStringLiteral("leftHexView"));
    QLabel* binaryStatus = window.findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    QVERIFY(content != 0);
    QVERIFY(binaryStatus != 0);

    QMimeData mimeData;
    mimeData.setUrls(QList<QUrl>() << QUrl::fromLocalFile(path));
    QDragEnterEvent enterEvent(QPoint(4, 4), Qt::CopyAction, &mimeData,
                               Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(content, &enterEvent);
    QVERIFY(enterEvent.isAccepted());
    QVERIFY(binaryStatus->text().contains(QStringLiteral("可以")));
    QVERIFY(!window.statusBar()->isVisible());

    QDragMoveEvent moveEvent(QPoint(4, 4), Qt::CopyAction, &mimeData,
                             Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(content, &moveEvent);
    QVERIFY(moveEvent.isAccepted());
    QVERIFY(binaryStatus->text().contains(QStringLiteral("松开")));
    QVERIFY(!window.statusBar()->isVisible());

    QDragLeaveEvent leaveEvent;
    QApplication::sendEvent(content, &leaveEvent);
    QVERIFY(!binaryStatus->text().contains(QStringLiteral("松开")));
    QVERIFY(!window.statusBar()->isVisible());
}

void WindowTests::dropConfirm()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString firstPath = directory.filePath(QStringLiteral("first.bin"));
    const QString secondPath = directory.filePath(QStringLiteral("second.bin"));
    QVERIFY(writeTestFile(firstPath, QByteArray("first")));
    QVERIFY(writeTestFile(secondPath, QByteArray("second")));

    CompareWindow window;
    window.resize(1000, 680);
    window.launchWorkflow(QStringLiteral("binary"));
    window.show();
    QCoreApplication::processEvents();
    QLineEdit* left = window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    HexViewWidget* content = window.findChild<HexViewWidget*>(QStringLiteral("leftHexView"));
    QVERIFY(left != 0);
    QVERIFY(content != 0);
    QVERIFY(sendDrop(content, QStringList() << firstPath));
    QCOMPARE(left->text(), QDir::toNativeSeparators(firstPath));

    QVERIFY(sendDrop(content, QStringList() << secondPath));
    QCOMPARE(left->text(), QDir::toNativeSeparators(secondPath));
}

void WindowTests::binaryProgress()
{
    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != 0 && stack->currentWidget() != 0);
    QWidget* binPage = stack->currentWidget();

    QProgressBar* progress = binPage->findChild<QProgressBar*>(
        QStringLiteral("binaryProgressBar"));
    QLabel* status = binPage->findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    QLabel* compared = binPage->findChild<QLabel*>(QStringLiteral("binaryComparedLabel"));
    QLabel* speed = binPage->findChild<QLabel*>(QStringLiteral("binarySpeedLabel"));
    QLabel* differences = binPage->findChild<QLabel*>(QStringLiteral("binaryDiffCountLabel"));
    QLabel* elapsed = binPage->findChild<QLabel*>(QStringLiteral("binaryElapsedLabel"));
    QVERIFY(progress != 0);
    QVERIFY(status != 0);
    QVERIFY(compared != 0);
    QVERIFY(speed != 0);
    QVERIFY(differences != 0);
    QVERIFY(elapsed != 0);
    QVERIFY(progress->parentWidget() != 0);
    auto* commonStatus = dynamic_cast<workflowux::ShellStatus*>(progress->parentWidget());
    QVERIFY(commonStatus);
    QCOMPARE(commonStatus->progressBar(), progress);
    QCOMPARE(commonStatus->messageLabel(), status);
    QVERIFY(progress->y() >= 0);
    QVERIFY(progress->isTextVisible());

    QVERIFY(QMetaObject::invokeMethod(binPage,
                                      "updateCompareProgress",
                                      Qt::DirectConnection,
                                      Q_ARG(quint64, 8ull * 1024ull * 1024ull),
                                      Q_ARG(quint64, 2ull * 1024ull * 1024ull),
                                      Q_ARG(quint64, 3)));
    QVERIFY(progress->value() > 0);
    QVERIFY(status->text().contains(QString::fromUtf8("正在比较文件，请勿关闭窗口")));
    QVERIFY(!status->text().contains(QString::fromUtf8("速度")));
    QVERIFY(progress->toolTip().contains(QString::fromUtf8("速度")));
    QVERIFY(progress->toolTip().contains(QString::fromUtf8("差异")));
    QVERIFY(progress->toolTip().contains(QString::fromUtf8("耗时")));
    QVERIFY(status->rect().contains(progress->geometry()));
    QVERIFY(progress->format().contains(QString::fromUtf8("比较中 %p%"))
            || progress->format().contains(QString::fromUtf8("已完成 %p%")));
    QVERIFY(progress->toolTip().contains(QString::fromUtf8("进度 25%")));
    QVERIFY(compared->text().contains(QStringLiteral(" / ")));
    QVERIFY(speed->text().contains(QStringLiteral("MB/s")));
    QCOMPARE(differences->text(), QStringLiteral("3"));
    QVERIFY(elapsed->text().contains(QStringLiteral("s")));
}

void WindowTests::binaryEnd_data()
{
    QTest::addColumn<int>("sizeA");
    QTest::addColumn<int>("sizeB");
    QTest::newRow("long-short") << 58720256 << 89600;
    QTest::newRow("equal") << 89600 << 89600;
    QTest::newRow("empty") << 0 << 0;
}

void WindowTests::binaryEnd()
{
    QFETCH(int, sizeA);
    QFETCH(int, sizeB);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile a(dir.filePath(QStringLiteral("A.dat"))), b(dir.filePath(QStringLiteral("B.dat")));
    QVERIFY(a.open(QIODevice::WriteOnly) && a.resize(sizeA));
    QVERIFY(b.open(QIODevice::WriteOnly) && b.resize(sizeB));
    a.close();
    b.close();
    CompareWindow window;
    window.resize(900, 560);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    bool hasDpr = false;
    const double expected = qEnvironmentVariable("BFC_EXPECTED_DEVICE_PIXEL_RATIO").toDouble(&hasDpr);
    if (hasDpr) QVERIFY(qAbs(window.windowHandle()->devicePixelRatio() - expected) < 0.01);
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack && stack->currentWidget());
    QWidget* binPage = stack->currentWidget();
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    auto* bar = binPage->findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
    auto* left = binPage->findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    auto* right = binPage->findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    QVERIFY(tabs && bar && left && right);
    left->setText(a.fileName());
    right->setText(b.fileName());
    QVERIFY(QMetaObject::invokeMethod(binPage, "startCompare", Qt::DirectConnection));
    const int tab = tabs->currentIndex();
    const QString started = tabs->tabText(tab);
    QPointer<CompareThread> worker = binPage->findChild<CompareThread*>();
    QVERIFY(worker);
    QTRY_VERIFY_WITH_TIMEOUT(worker.isNull(), 10000);
    const QString observed = tabs->tabText(tab) + QStringLiteral(" / ") + bar->text();
    QVERIFY2(!tabs->tabText(tab).contains(QStringLiteral("比较中"))
             && bar->text() == QStringLiteral("已完成 100%"), qPrintable(observed));
    QVERIFY(!tabs->tabToolTip(tab).contains(QStringLiteral("比较中")));
    QVERIFY(bar->toolTip().contains(QStringLiteral("进度 100%")));
    QVERIFY(!bar->toolTip().contains(QStringLiteral("将在完成时标记")));
    QVERIFY2(started.contains(QStringLiteral("[比较中]")), qPrintable(started));
}

void WindowTests::binaryStop()
{
    CompareWindow window;
    window.launchWorkflow(QStringLiteral("binary"));
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack && stack->currentWidget());
    QWidget* binPage = stack->currentWidget();
    auto* bar = binPage->findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
    QVERIFY(bar);
    const QVector<bincompare::DifferenceRange> ranges;
    QVERIFY(QMetaObject::invokeMethod(binPage, "compareCompleted", Qt::DirectConnection,
            Q_ARG(quint64, 100), Q_ARG(quint64, 25), Q_ARG(bool, false),
            Q_ARG(bool, false), Q_ARG(bool, true), Q_ARG(QVector<bincompare::DifferenceRange>, ranges)));
    QCOMPARE(bar->text(), QStringLiteral("已提前停止 25%"));
    QVERIFY(QMetaObject::invokeMethod(binPage, "compareCanceled", Qt::DirectConnection,
            Q_ARG(quint64, 100), Q_ARG(quint64, 25), Q_ARG(QVector<bincompare::DifferenceRange>, ranges)));
    QCOMPARE(bar->text(), QStringLiteral("已取消 25%"));
    QVERIFY(QMetaObject::invokeMethod(binPage, "compareFailed", Qt::DirectConnection,
            Q_ARG(QString, QStringLiteral("读取失败")), Q_ARG(quint64, 100), Q_ARG(quint64, 25),
            Q_ARG(QVector<bincompare::DifferenceRange>, ranges)));
    QCOMPARE(bar->text(), QStringLiteral("比较失败 25%"));
}

void WindowTests::longShortDiff()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString leftPath = directory.filePath(QStringLiteral("long-left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("short-right.bin"));
    const QByteArray leftBytes(2 * 1024 * 1024 + 123, char(0x11));
    const QByteArray rightBytes(256 * 1024 + 17, char(0x22));

    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(leftBytes), static_cast<qint64>(leftBytes.size()));
    left.close();

    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(rightBytes), static_cast<qint64>(rightBytes.size()));
    right.close();

    bincompare::CompareOptions options;
    options.bufferSize = 64 * 1024;
    options.progressIntervalBytes = 64 * 1024;
    options.maxDifferences = 0;
    options.stopAfterMaxDifferences = false;

    QVector<bincompare::CompareProgress> progressEvents;
    const QByteArray leftUtf8 = leftPath.toUtf8();
    const QByteArray rightUtf8 = rightPath.toUtf8();
    const bincompare::CompareResult result = bincompare::compareFiles(
        leftUtf8.constData(),
        rightUtf8.constData(),
        options,
        bincompare::CancelCallback(),
        [&progressEvents](const bincompare::CompareProgress& progress) {
            progressEvents.append(progress);
        });

    QVERIFY(result.ok);
    QVERIFY(result.sizeDifferent);
    QCOMPARE(result.totalBytes, static_cast<quint64>(rightBytes.size()));
    QCOMPARE(result.bytesCompared, static_cast<quint64>(rightBytes.size()));
    QVERIFY(!progressEvents.isEmpty());
    QCOMPARE(progressEvents.last().totalBytes, static_cast<quint64>(rightBytes.size()));
    QCOMPARE(progressEvents.last().bytesCompared, static_cast<quint64>(rightBytes.size()));
    QVERIFY(!result.differences.empty());
    const bincompare::DifferenceRange tail = result.differences.back();
    QCOMPARE(tail.lengthA, static_cast<quint64>(leftBytes.size() - rightBytes.size()));
    QCOMPARE(tail.lengthB, quint64(0));

    HexViewWidget leftView;
    leftView.resize(640, 160);
    leftView.setFiles(leftPath, rightPath, 0, 0, 0);
    leftView.show();
    QTest::qWait(10);

    QCOMPARE(leftView.logicalFileSize(), static_cast<quint64>(leftBytes.size()));
    QVERIFY(leftView.verticalScrollBar()->maximum() > 0);
    leftView.scrollOffset(static_cast<quint64>(leftBytes.size() - 1));
    QVERIFY(leftView.firstOffset() + leftView.visibleByteCount()
            >= static_cast<quint64>(leftBytes.size()));
    QVERIFY(leftView.firstOffset()
            > static_cast<quint64>(rightBytes.size()));
}

void WindowTests::helpContent()
{
    CompareWindow window;
    window.show();

    QAction* helpAction = window.findChild<QAction*>(QStringLiteral("helpAction"));
    QAction* aboutAction = window.findChild<QAction*>(QStringLiteral("aboutAction"));
    QVERIFY(helpAction != 0);
    QVERIFY(aboutAction != 0);

    helpAction->trigger();
    HelpDialog* help = window.findChild<HelpDialog*>(QStringLiteral("helpDialog"));
    QTRY_VERIFY(help != 0);
    QVERIFY(help->width() <= 860);
    QVERIFY(help->height() <= 600);
    QTabWidget* tabs = help->findChild<QTabWidget*>(QStringLiteral("helpTabs"));
    QVERIFY(tabs != 0);
    QCOMPARE(tabs->count(), 5);
    QCOMPARE(tabs->currentIndex(), static_cast<int>(HelpDialog::QuickStartPage));
    const QString helpCapturePath = qEnvironmentVariable("COMPARE_HELP_CAPTURE");
    if (!helpCapturePath.isEmpty()) {
        QCoreApplication::processEvents();
        QVERIFY(help->grab().save(helpCapturePath));
    }

    QTextBrowser* features = help->findChild<QTextBrowser*>(QStringLiteral("featuresHelp"));
    QVERIFY(features != 0);
    const QString featureText = features->toPlainText();
    QVERIFY(featureText.contains(QString::fromUtf8("二进制 / 十六进制比较")));
    QVERIFY(featureText.contains(QString::fromUtf8("递归文件夹比较")));
    QVERIFY(featureText.contains(QString::fromUtf8("流式文本比较与双栏编辑")));
    QVERIFY(featureText.contains(QString::fromUtf8("三方文本合并")));
    QVERIFY(featureText.contains(QString::fromUtf8("图像像素比较")));
    QVERIFY(featureText.contains(QString::fromUtf8("ZIP / ZIP64")));
    QVERIFY(featureText.contains(QString::fromUtf8("CSV / TSV")));
    QVERIFY(featureText.contains(QString::fromUtf8("EXE / DLL")));
    QVERIFY(featureText.contains(QString::fromUtf8("音频媒体标签比较")));
    QVERIFY(featureText.contains(QString::fromUtf8(".reg 注册表导出比较")));
    QVERIFY(featureText.contains(QString::fromUtf8("入口：")));
    QVERIFY(featureText.contains(QString::fromUtf8("操作：")));
    help->close();
    QCoreApplication::sendPostedEvents(help, QEvent::DeferredDelete);

    aboutAction->trigger();
    HelpDialog* about = window.findChild<HelpDialog*>(QStringLiteral("helpDialog"));
    QTRY_VERIFY(about != 0);
    tabs = about->findChild<QTabWidget*>(QStringLiteral("helpTabs"));
    QVERIFY(tabs != 0);
    QCOMPARE(tabs->currentIndex(), static_cast<int>(HelpDialog::SoftwareInformationPage));
    QTextBrowser* information = about->findChild<QTextBrowser*>(QStringLiteral("softwareInformation"));
    QVERIFY(information != 0);
    const QString informationText = information->toPlainText();
    QVERIFY(informationText.contains(QString::fromUtf8("作者")));
    QVERIFY(informationText.contains(QString::fromUtf8("李昊")));
    QVERIFY(informationText.contains(QString::fromUtf8("Windows 10 / 11 64 位")));
    QVERIFY2(informationText.contains(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION)),
             qPrintable(informationText));
    QVERIFY(informationText.contains(QString::fromUtf8("当前版本")));
    QVERIFY(informationText.contains(QString::fromUtf8("编译时间")));
    QVERIFY(informationText.contains(QString::fromUtf8("主要用途")));
    QVERIFY(informationText.contains(QString::fromUtf8("不会自动上传")));
    QVERIFY(!informationText.contains(QString::fromUtf8("构建号")));
    QVERIFY(!informationText.contains(QString::fromUtf8("技术栈")));
    QVERIFY(!informationText.contains(QString::fromUtf8("Qt 运行库")));
    QVERIFY(!informationText.contains(QString::fromUtf8("本 EXE 编译时间")));
    QVERIFY(!informationText.contains(QString::fromUtf8("主版本")));
    QVERIFY(!informationText.contains(QString::fromUtf8("次版本")));
    QVERIFY(information->toHtml().contains(QStringLiteral("#ffffff")));


    QPushButton* copyButton = about->findChild<QPushButton*>(
        QStringLiteral("copySoftwareInformationButton"));
    QPushButton* diagnosticButton = about->findChild<QPushButton*>(
        QStringLiteral("saveDiagnosticReportButton"));
    QVERIFY(copyButton != 0);
    QVERIFY(diagnosticButton != 0);
    copyButton->click();
    QVERIFY(QApplication::clipboard()->text().contains(QString::fromUtf8("作者：李昊")));
    QVERIFY(QApplication::clipboard()->text().contains(
        QString::fromLatin1(BINARY_FILE_COMPARER_VERSION)));
    QVERIFY(QApplication::clipboard()->text().contains(QString::fromUtf8("编译时间")));
    QVERIFY(!QApplication::clipboard()->text().contains(QString::fromUtf8("构建号")));
    QVERIFY(!QApplication::clipboard()->text().contains(QString::fromUtf8("技术栈")));
    QVERIFY(!QApplication::clipboard()->text().contains(QString::fromUtf8("Qt 运行库")));

    const QString diagnosticText = diagnostics::reportText();
    QVERIFY(diagnosticText.contains(QString::fromUtf8("Compare 诊断报告")));
    QVERIFY(diagnosticText.contains(QString::fromUtf8("逻辑处理器")));
    QVERIFY(diagnosticText.contains(QString::fromUtf8("不会自动上传")));
    QVERIFY(diagnosticText.contains(QString::fromUtf8("文件大小（请注明 GB 或 GiB）")));
    QTemporaryDir diagnosticDirectory;
    QVERIFY(diagnosticDirectory.isValid());
    const QString diagnosticPath = diagnosticDirectory.filePath(
        QString::fromUtf8("诊断 报告.txt"));
    QString diagnosticError;
    QVERIFY2(diagnostics::saveReport(diagnosticPath, &diagnosticError),
             qPrintable(diagnosticError));
    QFile diagnosticFile(diagnosticPath);
    QVERIFY(diagnosticFile.open(QIODevice::ReadOnly));
    const QByteArray diagnosticBytes = diagnosticFile.readAll();
    QVERIFY(diagnosticBytes.startsWith(QByteArray::fromHex("EFBBBF")));
    QVERIFY(QString::fromUtf8(diagnosticBytes).contains(QString::fromUtf8("隐私边界")));

    about->close();
    QCoreApplication::sendPostedEvents(about, QEvent::DeferredDelete);
    QQuickWidget* navigation = window.findChild<QQuickWidget*>(QStringLiteral("workbenchPage"));
    QVERIFY(navigation != 0);
    QVERIFY(navigation->rootObject() != 0);
    window.setThemeMode(QStringLiteral("light"));
    aboutAction->trigger();
    about = window.findChild<HelpDialog*>(QStringLiteral("helpDialog"));
    QTRY_VERIFY(about != 0);
    information = about->findChild<QTextBrowser*>(QStringLiteral("softwareInformation"));
    QVERIFY(information != 0);
    const QString lightThemeInformationHtml = information->toHtml();
    QVERIFY(lightThemeInformationHtml.contains(QStringLiteral("#ffffff")));
    QVERIFY(lightThemeInformationHtml.contains(QStringLiteral("#20252b")));
    QVERIFY(!lightThemeInformationHtml.contains(QStringLiteral("#20242b")));
    window.setThemeMode(QStringLiteral("system"));
}

void WindowTests::settingsScope()
{
    const auto restoreSettings = qScopeGuard([]() {
        apptheme::setMode(apptheme::Mode::System);
        apptheme::setAccentMode(apptheme::AccentMode::Brand);
        apptheme::setStartupPage(QStringLiteral("home"));
        apptheme::setClassicMenu(false);
        apptheme::setMonoFontFamily(QString());
        apptheme::setMonoFontSize(10);
        formatregistry::reset();
    });

    CompareWindow window;
    window.setThemeMode(QStringLiteral("light"));
    window.show();

    QAction* settingsAction = window.findChild<QAction*>(QStringLiteral("settingsAction"));
    QVERIFY(settingsAction != 0);
    settingsAction->trigger();
    SettingsDialog* dialog = window.findChild<SettingsDialog*>(QStringLiteral("settingsDialog"));
    QTRY_VERIFY(dialog != 0);

    QListWidget* nav = dialog->findChild<QListWidget*>(QStringLiteral("settingsNav"));
    QStackedWidget* pages = dialog->findChild<QStackedWidget*>(QStringLiteral("settingsPages"));
    QComboBox* themeCombo = dialog->findChild<QComboBox*>(QStringLiteral("settingsThemeMode"));
    QComboBox* accentCombo = dialog->findChild<QComboBox*>(QStringLiteral("settingsAccentMode"));
    QComboBox* startupCombo = dialog->findChild<QComboBox*>(QStringLiteral("settingsStartupPage"));
    QComboBox* monoFamily = dialog->findChild<QComboBox*>(QStringLiteral("settingsMonoFamily"));
    QSlider* monoSize = dialog->findChild<QSlider*>(QStringLiteral("settingsMonoSize"));
    QPlainTextEdit* fontPreview = dialog->findChild<QPlainTextEdit*>(QStringLiteral("settingsFontPreview"));
    QVERIFY(nav != 0 && pages != 0);
    QCOMPARE(nav->count(), 5);
    QCOMPARE(pages->count(), 5);
    QVERIFY(themeCombo != 0 && accentCombo != 0 && startupCombo != 0);
    QVERIFY(monoFamily != 0 && monoSize != 0 && fontPreview != 0);
    QCOMPARE(themeCombo->count(), 3);
    QTableWidget* formatTable = dialog->findChild<QTableWidget*>(
        QStringLiteral("settingsFormatTable"));
    QCheckBox* archiveFormat = dialog->findChild<QCheckBox*>(
        QStringLiteral("formatEnabled_archive"));
    QPushButton* resetFormats = dialog->findChild<QPushButton*>(
        QStringLiteral("settingsFormatReset"));
    QAction* archiveAction = window.findChild<QAction*>(
        QStringLiteral("archiveCompareAction"));
    QVERIFY(formatTable != 0);
    QCOMPARE(formatTable->rowCount(), 8);
    QVERIFY(archiveFormat != 0);
    QVERIFY(archiveFormat->isChecked());
    QVERIFY(resetFormats != 0);
    QVERIFY(archiveAction != 0);
    const QString settingsCapturePath = qEnvironmentVariable("COMPARE_SETTINGS_CAPTURE");
    if (!settingsCapturePath.isEmpty()) {
        QCoreApplication::processEvents();
        QVERIFY(dialog->grab().save(settingsCapturePath));
    }

    themeCombo->setCurrentIndex(themeCombo->findData(QStringLiteral("dark")));
    accentCombo->setCurrentIndex(accentCombo->findData(QStringLiteral("system")));
    startupCombo->setCurrentIndex(startupCombo->findData(QStringLiteral("text")));
    monoSize->setValue(12);
    QCOMPARE(fontPreview->font().pointSize(), 12);
    archiveFormat->setChecked(false);
    resetFormats->click();
    QVERIFY(archiveFormat->isChecked());
    archiveFormat->setChecked(false);
    dialog->accept();
    QTRY_VERIFY(window.isDarkTheme());
    QTRY_VERIFY(window.styleSheet().contains(
        apptheme::tokens(true).canvas.name(), Qt::CaseInsensitive));
    QSettings settings(QSettings::defaultFormat(),
                       QSettings::UserScope,
                       QStringLiteral("LiHao"),
                       QStringLiteral("Compare"));
    settings.sync();
    QCOMPARE(settings.value(QStringLiteral("appearance/themeMode")).toString(),
             QStringLiteral("dark"));
    QCOMPARE(settings.value(QStringLiteral("appearance/accentMode")).toString(),
             QStringLiteral("system"));
    QCOMPARE(settings.value(QStringLiteral("appearance/startupPage")).toString(),
             QStringLiteral("text"));
    QCOMPARE(settings.value(QStringLiteral("appearance/monoFontSize")).toInt(), 12);
    QVERIFY(!settings.contains(QStringLiteral("appearance/darkTheme")));
    QVERIFY(!archiveAction->isEnabled());
    QVERIFY(archiveAction->toolTip().contains(QString::fromUtf8("设置中禁用")));
    window.setThemeMode(QStringLiteral("system"));
}

void WindowTests::commandPalette()
{
    CompareWindow window;
    window.resize(1024, 680);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QAction* cmdAction = window.findChild<QAction*>(QStringLiteral("cmdPaletteAction"));
    QVERIFY(cmdAction != nullptr);
    QCOMPARE(cmdAction->shortcut(), QKeySequence(QStringLiteral("Ctrl+K")));

    // 1. Trigger and dismiss via Esc
    cmdAction->trigger();
    QDialog* palette = window.findChild<QDialog*>(QStringLiteral("cmdPaletteDialog"));
    QTRY_VERIFY(palette != nullptr && palette->isVisible());
    QLineEdit* search = palette->findChild<QLineEdit*>(QStringLiteral("cmdPaletteSearch"));
    QListWidget* list = palette->findChild<QListWidget*>(QStringLiteral("cmdPaletteList"));
    QVERIFY(search != nullptr && list != nullptr);
    QVERIFY(list->count() >= 12);
    QTest::keyClick(search, Qt::Key_Escape);
    QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("cmdPaletteDialog")) == nullptr);

    // 2. Trigger, filter "文本比较" and execute with Enter
    cmdAction->trigger();
    palette = window.findChild<QDialog*>(QStringLiteral("cmdPaletteDialog"));
    QTRY_VERIFY(palette != nullptr && palette->isVisible());
    search = palette->findChild<QLineEdit*>(QStringLiteral("cmdPaletteSearch"));
    list = palette->findChild<QListWidget*>(QStringLiteral("cmdPaletteList"));
    QVERIFY(search != nullptr && list != nullptr);
    search->setText(QStringLiteral("wb"));
    QCoreApplication::processEvents();
    QVERIFY(list->count() >= 1);
    QTest::keyClick(search, Qt::Key_Return);
    QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("cmdPaletteDialog")) == nullptr);
    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QTRY_VERIFY(stack != nullptr && stack->currentWidget() != nullptr
                && stack->currentWidget()->objectName() != QStringLiteral("workbenchPage"));
}

void WindowTests::binaryReport()
{
    binaryreport::Data data;
    data.status = binaryreport::CompletedDifferent;
    data.leftPath = QStringLiteral("D:/data/left.bin");
    data.rightPath = QStringLiteral("D:/data/right.bin");
    data.sizeA = 300ULL * 1024ULL * 1024ULL * 1024ULL;
    data.sizeB = data.sizeA + 4;
    data.bytesCompared = data.sizeA;
    data.totalBytes = data.sizeA;
    data.elapsedMs = 450000;

    bincompare::DifferenceRange replacement;
    replacement.offsetA = 16;
    replacement.offsetB = 16;
    replacement.lengthA = 2;
    replacement.lengthB = 2;
    replacement.sampleA = {0x10, 0x11};
    replacement.sampleB = {0x20, 0x21};
    data.differences.append(replacement);

    bincompare::DifferenceRange insertion;
    insertion.offsetA = 32;
    insertion.offsetB = 32;
    insertion.lengthA = 0;
    insertion.lengthB = 4;
    insertion.sampleB = {0x30, 0x31, 0x32, 0x33};
    data.differences.append(insertion);

    CompareWindow window;
    BinaryReportDialog dialog(data, &window);
    QTableView* table = dialog.findChild<QTableView*>(
        QStringLiteral("reportDifferenceTable"));
    QComboBox* filter = dialog.findChild<QComboBox*>(QStringLiteral("reportFilter"));
    QVERIFY(table != 0);
    QVERIFY(filter != 0);
    QCOMPARE(table->model()->rowCount(), 2);
    QCOMPARE(table->model()->index(0, 1).data().toString(), QString::fromUtf8("替换"));
    QCOMPARE(table->model()->index(1, 1).data().toString(), QString::fromUtf8("仅右侧/插入"));
    QVERIFY(dialog.findChild<QLabel*>(QStringLiteral("reportSpeedValue"))
                ->text().contains(QStringLiteral("MiB/s")));
    QLabel* scope = dialog.findChild<QLabel*>(QStringLiteral("reportExportScope"));
    QVERIFY(scope != 0);
    QVERIFY(scope->text().contains(QString::fromUtf8("当前有界保留")));
    QVERIFY(scope->text().contains(QString::fromUtf8("浏览器")));
    QCOMPARE(dialog.findChild<QPushButton*>(QStringLiteral("printReportButton")), nullptr);

    filter->setCurrentText(QString::fromUtf8("替换"));
    QCOMPARE(table->model()->rowCount(), 1);

    QSignalSpy activated(&dialog, SIGNAL(differenceActivated(int)));
    QVERIFY(QMetaObject::invokeMethod(&dialog, "activateCurrentDifference",
                                      Q_ARG(QModelIndex, table->model()->index(0, 0))));
    QCOMPARE(activated.count(), 1);
    QCOMPARE(activated.first().first().toInt(), 0);

    const QString capturePath = qEnvironmentVariable("COMPARE_REPORT_CAPTURE");
    if (!capturePath.isEmpty()) {
        filter->setCurrentIndex(0);
        dialog.show();
        QTest::qWait(20);
        QVERIFY(dialog.grab().save(capturePath));
    }
}

void WindowTests::diffOnly()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    QByteArray leftBytes(1024 * 1024, '\0');
    QByteArray rightBytes = leftBytes;
    rightBytes[4096] = '\x11';
    rightBytes[900000] = '\x22';
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(leftBytes), static_cast<qint64>(leftBytes.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(rightBytes), static_cast<qint64>(rightBytes.size()));
    right.close();

    HexViewWidget view;
    view.resize(640, 64);
    view.setFiles(leftPath, rightPath, 0, 0, 0);
    view.show();
    QTest::qWait(10);
    const int completeMaximum = view.verticalScrollBar()->maximum();

    QVector<QPair<quint64, quint64> > ranges;
    ranges.append(qMakePair(static_cast<quint64>(4096), static_cast<quint64>(1)));
    ranges.append(qMakePair(static_cast<quint64>(900000), static_cast<quint64>(1)));
    view.setDifferenceRanges(ranges);
    view.setDifferencesOnly(true);

    QVERIFY(view.differencesOnly());
    QVERIFY(view.verticalScrollBar()->maximum() > 0);
    QVERIFY(view.verticalScrollBar()->maximum() < completeMaximum);
    view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum());
    QVERIFY(view.firstOffset() + view.visibleByteCount() > 800000);
    view.setDifferencesOnly(false);
    QVERIFY(!view.differencesOnly());
    QCOMPARE(view.verticalScrollBar()->maximum(), completeMaximum);
}

void WindowTests::binaryEdit()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    const QByteArray original = QByteArray::fromHex("0011223344556677");
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(original), static_cast<qint64>(original.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(original), static_cast<qint64>(original.size()));
    right.close();

    CompareWindow window;
    window.resize(1100, 700);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    QLineEdit* leftPathEdit = window.findChild<QLineEdit*>(
        QStringLiteral("binaryLeftPath"));
    QLineEdit* rightPathEdit = window.findChild<QLineEdit*>(
        QStringLiteral("binaryRightPath"));
    QPushButton* startButton = window.findChild<QPushButton*>(
        QStringLiteral("primaryButton"));
    QLabel* status = window.findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    HexViewWidget* leftHex = window.findChild<HexViewWidget*>(
        QStringLiteral("leftHexView"));
    QAction* differencesOnly = window.findChild<QAction*>(
        QStringLiteral("differencesOnlyAction"));
    QAction* rulesAction = window.findChild<QAction*>(
        QStringLiteral("binaryRulesAction"));
    QAction* formatAction = window.findChild<QAction*>(
        QStringLiteral("binaryFormatAction"));
    QToolButton* parameterToggle = window.findChild<QToolButton*>(
        QStringLiteral("parameterToggle"));
    QLineEdit* lineBytes = window.findChild<QLineEdit*>(
        QStringLiteral("binaryLineBytes"));
    QVERIFY(leftPathEdit != 0);
    QVERIFY(rightPathEdit != 0);
    QVERIFY(startButton != 0);
    QVERIFY(status != 0);
    QVERIFY(leftHex != 0);
    QVERIFY(differencesOnly != 0);
    QVERIFY(rulesAction != 0);
    QVERIFY(formatAction != 0);
    QVERIFY(parameterToggle != 0);
    QVERIFY(lineBytes != 0);

    leftPathEdit->setText(leftPath);
    rightPathEdit->setText(rightPath);
    startButton->click();
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("完全相同")));

    QVERIFY(leftHex->replaceByte(1, 0xFE));
    QVERIFY(status->text().contains(QString::fromUtf8("旧差异已失效")));
    QVERIFY(!differencesOnly->isEnabled());
    QElapsedTimer dynamicWait;
    dynamicWait.start();
    while (!status->text().contains(QString::fromUtf8("动态重比完成（当前未保存内容）"))
           && dynamicWait.elapsed() < 10000) {
        QTest::qWait(20);
    }
    QVERIFY2(status->text().contains(QString::fromUtf8("动态重比完成（当前未保存内容）")),
             qPrintable(status->text()));
    QVERIFY(status->text().contains(QString::fromUtf8("内容不同")));
    QVERIFY(differencesOnly->isEnabled());
    QFile unchangedAfterReplace(leftPath);
    QVERIFY(unchangedAfterReplace.open(QIODevice::ReadOnly));
    QCOMPARE(unchangedAfterReplace.readAll(), original);

    QVERIFY(leftHex->undoEdit());
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("动态重比完成")));
    QVERIFY(status->text().contains(QString::fromUtf8("完全相同")));
    QVERIFY(!leftHex->hasEdits());

    QVERIFY(leftHex->insertBytes(2, QByteArray::fromHex("A5")));
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("动态重比完成（当前未保存内容）")));
    QVERIFY(status->text().contains(QString::fromUtf8("内容或长度不同")));
    QVERIFY(leftHex->undoEdit());
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("完全相同")));

    QVERIFY(leftHex->removeBytes(2));
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("动态重比完成（当前未保存内容）")));
    QVERIFY(status->text().contains(QString::fromUtf8("内容或长度不同")));
    QVERIFY(leftHex->undoEdit());
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("完全相同")));

    QVERIFY2(rulesAction->toolTip().contains(QString::fromUtf8("不提供内容转换")),
             qPrintable(rulesAction->toolTip()));
    rulesAction->trigger();
    QVERIFY(parameterToggle->isChecked());
    QVERIFY(status->text().contains(QString::fromUtf8("规则仅包括")));
    QVERIFY(formatAction->toolTip().contains(QString::fromUtf8("1–256 字节")));
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    formatAction->trigger();
    QTRY_COMPARE(QApplication::focusWidget(), lineBytes);
    QVERIFY(status->text().contains(QString::fromUtf8("格式仅控制")));

    QFile unchangedAtEnd(leftPath);
    QVERIFY(unchangedAtEnd.open(QIODevice::ReadOnly));
    QCOMPARE(unchangedAtEnd.readAll(), original);
    // 退出当前作用域也是回归项：带编辑历史的视图必须安全析构。
}

void WindowTests::binaryLimit()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("large-left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("large-right.bin"));
    const QByteArray original(2 * 1024 * 1024 + 1, '\0');
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(original), static_cast<qint64>(original.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(original), static_cast<qint64>(original.size()));
    right.close();

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->setText(leftPath);
    window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->setText(rightPath);
    QPushButton* startButton = window.findChild<QPushButton*>(
        QStringLiteral("primaryButton"));
    QLabel* status = window.findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    HexViewWidget* leftHex = window.findChild<HexViewWidget*>(
        QStringLiteral("leftHexView"));
    QAction* differencesOnly = window.findChild<QAction*>(
        QStringLiteral("differencesOnlyAction"));
    QVERIFY(startButton != 0);
    QVERIFY(status != 0);
    QVERIFY(leftHex != 0);
    QVERIFY(differencesOnly != 0);

    startButton->click();
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("完全相同")));
    QVERIFY(leftHex->replaceByte(0, 0x7F));
    QVERIFY(status->text().contains(QString::fromUtf8("超过 4 MiB")));
    QVERIFY(status->text().contains(QString::fromUtf8("请先保存修改，再按 F5")));
    QVERIFY(!differencesOnly->isEnabled());
    QTest::qWait(500);
    QVERIFY(status->text().contains(QString::fromUtf8("不自动重比")));

    QFile unchanged(leftPath);
    QVERIFY(unchanged.open(QIODevice::ReadOnly));
    QCOMPARE(unchanged.read(1), QByteArray(1, '\0'));
}

void WindowTests::hexEdit()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("editable.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("reference.bin"));
    QByteArray bytes(8192, '\0');
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(bytes), static_cast<qint64>(bytes.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(bytes), static_cast<qint64>(bytes.size()));
    right.close();

    HexViewWidget view;
    view.resize(640, 160);
    view.setFiles(leftPath, rightPath, 100, 100, 0);
    view.show();
    view.selectLogicalOffset(4096);
    QTest::keyClicks(&view, QStringLiteral("AB"));
    QCOMPARE(view.editedByteCount(), 1);
    QVERIFY(view.hasEdits());
    QVERIFY(view.undoEdit());
    QCOMPARE(view.editedByteCount(), 0);
    QVERIFY(view.redoEdit());
    QCOMPARE(view.editedByteCount(), 1);
    QVERIFY(view.replaceByte(8091, 0xCD));
    QCOMPARE(view.editedByteCount(), 2);

    QString error;
    QVERIFY2(view.saveEdits(&error), qPrintable(error));
    QVERIFY(!view.hasEdits());
    QFile saved(leftPath);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QVERIFY(saved.seek(4196));
    QCOMPARE(static_cast<unsigned char>(saved.read(1).at(0)), static_cast<unsigned char>(0xAB));
    QVERIFY(saved.seek(8191));
    QCOMPARE(static_cast<unsigned char>(saved.read(1).at(0)), static_cast<unsigned char>(0xCD));
}

void WindowTests::hexStructure()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("editable.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("reference.bin"));
    const QByteArray bytes = QByteArray::fromHex("1020304050607080");
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(bytes), static_cast<qint64>(bytes.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(bytes), static_cast<qint64>(bytes.size()));
    right.close();

    HexViewWidget view;
    view.setFiles(leftPath, rightPath, 2, 1, 0);
    view.selectLogicalOffset(2);
    QVERIFY(view.insertBytes(2, QByteArray(1, char(0))));
    QVERIFY(view.hasEdits());
    QVERIFY(view.canUndoEdit());
    QVERIFY(view.removeBytes(4));
    QVERIFY(view.undoEdit());
    QVERIFY(view.undoEdit());
    QVERIFY(!view.hasEdits());
    QVERIFY(view.canRedoEdit());
    QVERIFY(view.redoEdit());
    QVERIFY(view.redoEdit());

    QString error;
    QVERIFY2(view.saveEdits(&error), qPrintable(error));
    QFile saved(leftPath);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), QByteArray::fromHex("1020304000507080"));
}

void WindowTests::hexInsert()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString emptyPath = directory.filePath(QStringLiteral("empty.bin"));
    const QString referencePath = directory.filePath(QStringLiteral("reference.bin"));
    QFile empty(emptyPath);
    QVERIFY(empty.open(QIODevice::WriteOnly));
    empty.close();
    QFile reference(referencePath);
    QVERIFY(reference.open(QIODevice::WriteOnly));
    reference.close();

    HexViewWidget view;
    view.setFiles(emptyPath, referencePath, 0, 0, 0);
    QVERIFY(view.insertBytes(0, QByteArray::fromHex("A55A")));
    QVERIFY(view.hasEdits());
    QCOMPARE(view.editedByteCount(), 2);
    QString error;
    QVERIFY2(view.saveEdits(&error), qPrintable(error));
    QFile saved(emptyPath);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), QByteArray::fromHex("A55A"));
}

void WindowTests::hexReplace()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("editable.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("reference.bin"));
    const QByteArray bytes = QByteArray::fromHex("0011223344556677");
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(bytes), static_cast<qint64>(bytes.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(bytes), static_cast<qint64>(bytes.size()));
    right.close();

    HexViewWidget view;
    view.setFiles(leftPath, rightPath, 2, 2, 0);
    QVERIFY(view.replaceBytes(1, QByteArray::fromHex("A1B2C3")));
    QCOMPARE(view.editedByteCount(), 3);
    QVERIFY(view.undoEdit());
    QVERIFY(!view.hasEdits());
    QCOMPARE(view.editedByteCount(), 0);
    QVERIFY(view.redoEdit());
    QCOMPARE(view.editedByteCount(), 3);
    QString error;
    QVERIFY2(view.saveEdits(&error), qPrintable(error));
    QFile saved(leftPath);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), QByteArray::fromHex("001122A1B2C36677"));
}

void WindowTests::hexSaveGuard()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString truncPath = directory.filePath(QStringLiteral("trunc.bin"));
    const QString refPath = directory.filePath(QStringLiteral("ref.bin"));
    QByteArray original(8192, 'A');
    QVERIFY(writeTestFile(truncPath, original));
    QVERIFY(writeTestFile(refPath, original));

    HexViewWidget shortReadView;
    shortReadView.setFiles(truncPath, refPath, 0, 0, 0);
    QVERIFY(shortReadView.replaceByte(0, 'B'));
    QVERIFY(shortReadView.hasEdits());
    QByteArray externalTail(100, 'Z');
    QVERIFY(writeTestFile(truncPath, externalTail));
    QString error;
    QVERIFY(!shortReadView.saveEdits(&error));
    QVERIFY2(error.contains(QStringLiteral("源文件读取不完整")), qPrintable(error));
    QFile afterFail(truncPath);
    QVERIFY(afterFail.open(QIODevice::ReadOnly));
    QCOMPARE(afterFail.readAll(), externalTail);
    afterFail.close();

    const QString limitPath = directory.filePath(QStringLiteral("undo-limit.bin"));
    const QByteArray baseBytes(16, '\x00');
    QVERIFY(writeTestFile(limitPath, baseBytes));
    HexViewWidget limitView;
    limitView.setFiles(limitPath, refPath, 0, 0, 0);
    QSignalSpy editSpy(&limitView, &HexViewWidget::editStateChanged);
    QVERIFY(limitView.replaceByte(0, 0x5A));
    for (int i = 0; i < 1005; ++i) {
        const quint64 offset = (i % 2 == 0) ? 1 : 2;
        QVERIFY(limitView.replaceByte(offset, static_cast<unsigned char>((i & 0x7F) + 1)));
    }
    while (limitView.canUndoEdit()) {
        QVERIFY(limitView.undoEdit());
    }
    QVERIFY(limitView.hasEdits());
    error.clear();
    QVERIFY2(limitView.saveEdits(&error), qPrintable(error));
    QVERIFY(!limitView.hasEdits());
    QVERIFY(editSpy.count() > 0);
    QCOMPARE(editSpy.last().at(0).toBool(), false);
    QFile savedLimit(limitPath);
    QVERIFY(savedLimit.open(QIODevice::ReadOnly));
    const QByteArray persisted = savedLimit.readAll();
    QCOMPARE(persisted.size(), 16);
    QCOMPARE(static_cast<unsigned char>(persisted.at(0)), static_cast<unsigned char>(0x5A));
}

void WindowTests::mergeDirtyGuard()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString base = directory.filePath(QStringLiteral("base.txt"));
    const QString left = directory.filePath(QStringLiteral("left.txt"));
    const QString right = directory.filePath(QStringLiteral("right.txt"));
    QVERIFY(writeTestFile(base, "a\nbase\nz\n"));
    QVERIFY(writeTestFile(left, "a\nleft\nz\n"));
    QVERIFY(writeTestFile(right, "a\nright\nz\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("merge"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(tabs != 0 && stack != 0);
    QWidget* mergePage = stack->currentWidget();
    QVERIFY(mergePage != 0);
    const int mergeIndex = tabs->currentIndex();
    mergePage->findChild<QLineEdit*>(QStringLiteral("basePathEdit"))->setText(base);
    mergePage->findChild<QLineEdit*>(QStringLiteral("leftPathEdit"))->setText(left);
    mergePage->findChild<QLineEdit*>(QStringLiteral("rightPathEdit"))->setText(right);

    const QString workspacePath = directory.filePath(QStringLiteral("clean-merge.bfcworkspace"));
    QString error;
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(mergeIndex).endsWith(QLatin1Char('*')));

    QPushButton* mergeButton = mergePage->findChild<QPushButton*>(QStringLiteral("mergeButton"));
    QPushButton* useLeft = mergePage->findChild<QPushButton*>(QStringLiteral("useLeftConflictButton"));
    QVERIFY(mergeButton != 0 && useLeft != 0);
    mergeButton->click();
    QTRY_VERIFY_WITH_TIMEOUT(useLeft->isEnabled(), 5000);
    useLeft->click();
    QTRY_VERIFY_WITH_TIMEOUT(tabs->tabText(mergeIndex).endsWith(QLatin1Char('*')), 2000);

    const int tabCount = tabs->count();
    nextMessageBox(QMessageBox::No);
    tabs->tabCloseRequested(mergeIndex);
    QCOMPARE(tabs->count(), tabCount);

    nextMessageBox(QMessageBox::No);
    QVERIFY(!window.loadWorkspaceFile(workspacePath, &error));
    QCOMPARE(tabs->count(), tabCount);

    nextMessageBox(QMessageBox::No);
    QVERIFY(!window.close());
    QVERIFY(window.isVisible());

    nextMessageBox(QMessageBox::Yes);
    tabs->tabCloseRequested(mergeIndex);
    QCOMPARE(tabs->count(), tabCount - 1);
}

void WindowTests::hexViewport()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    QByteArray leftBytes(4096, '\0');
    QByteArray rightBytes = leftBytes;
    rightBytes[2048] = '\x7f';
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(leftBytes), static_cast<qint64>(leftBytes.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(rightBytes), static_cast<qint64>(rightBytes.size()));
    right.close();

    HexViewWidget view;
    view.resize(640, 200);
    view.setFiles(leftPath, rightPath, 0, 0, 0);
    view.show();
    QTest::qWait(10);

    QCOMPARE(view.bytesPerLine(), 16);
    QCOMPARE(view.offsetText(0x68debull), QStringLiteral("00068DEB"));
    QCOMPARE(view.offsetText(0x174876e800ull), QStringLiteral("174876E800"));
    QVERIFY(view.visibleByteCount() < static_cast<quint64>(leftBytes.size()));
    QVERIFY(view.verticalScrollBar()->maximum() > 0);

    QSignalSpy spy(&view, &HexViewWidget::firstOffsetChanged);
    view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum());
    QVERIFY(spy.count() > 0);
    QVERIFY(view.firstOffset() > 0);
}

void WindowTests::overviewDrag()
{
    DiffOverviewWidget overview;
    overview.resize(40, 400);
    bincompare::CompareOptions options;
    QVector<bincompare::DifferenceRange> differences;
    bincompare::DifferenceRange difference;
    difference.offsetA = 500000;
    difference.offsetB = 500000;
    difference.length = 16;
    differences.append(difference);
    overview.setDifferences(differences, options, 1000000);
    overview.setViewport(0, 100000);
    QPalette darkPalette = overview.palette();
    darkPalette.setColor(QPalette::Base, QColor(15, 23, 42));
    darkPalette.setColor(QPalette::AlternateBase, QColor(30, 41, 59));
    darkPalette.setColor(QPalette::Mid, QColor(71, 85, 105));
    darkPalette.setColor(QPalette::Highlight, QColor(56, 189, 248));
    overview.setPalette(darkPalette);
    overview.show();
    QTest::qWait(10);

    QImage overviewImage(overview.size(), QImage::Format_RGB32);
    overview.render(&overviewImage);
    QCOMPARE(overviewImage.pixelColor(0, 0), QColor(15, 23, 42));
    QCOMPARE(overviewImage.pixelColor(12, 60), QColor(30, 41, 59));

    QSignalSpy spy(&overview, &DiffOverviewWidget::logicalOffsetActivated);
    QTest::mousePress(&overview, Qt::LeftButton, Qt::NoModifier, QPoint(20, 20));
    QTest::mouseMove(&overview, QPoint(20, 300), 10);
    QTest::mouseRelease(&overview, Qt::LeftButton, Qt::NoModifier, QPoint(20, 300));
    QVERIFY(spy.count() > 0);
    QVERIFY(spy.last().at(0).toULongLong() > 0);
}

void WindowTests::visualShowcase()
{
    const QString outDir = qEnvironmentVariable("COMPARE_VISUAL_SHOWCASE_DIR");
    if (outDir.isEmpty()) {
        return;
    }
    QVERIFY(QDir().mkpath(outDir));
    QTemporaryDir samples;
    QVERIFY(samples.isValid());

    const QString binA = samples.filePath(QStringLiteral("firmware_v51.bin"));
    const QString binB = samples.filePath(QStringLiteral("firmware_v52.bin"));
    QByteArray bytesA(1024, '\0');
    for (int i = 0; i < bytesA.size(); ++i) bytesA[i] = static_cast<char>(i & 0xFF);
    QByteArray bytesB = bytesA;
    bytesB[16] = static_cast<char>(0xFF);
    bytesB[17] = static_cast<char>(0xEE);
    bytesB[64] = static_cast<char>(0x7E);
    bytesB[65] = static_cast<char>(0xA5);
    bytesB[128] = static_cast<char>(0x42);
    QVERIFY(writeTestFile(binA, bytesA));
    QVERIFY(writeTestFile(binB, bytesB));

    const QString txtA = samples.filePath(QStringLiteral("theme_old.pas"));
    const QString txtB = samples.filePath(QStringLiteral("theme_new.pas"));
    QVERIFY(writeTestFile(txtA, QByteArray(
        "unit CompareTheme;\n"
        "interface\n"
        "// Legacy V5.1 light theme\n"
        "function ThemeName: string;\n"
        "implementation\n"
        "function ThemeName: string;\n"
        "begin\n"
        "  Result := 'ClassicLight';\n"
        "end;\n"
        "end.\n")));
    QVERIFY(writeTestFile(txtB, QByteArray(
        "unit CompareTheme;\n"
        "interface\n"
        "// Modern V5.2 Win11 Fluent theme\n"
        "function ThemeName: string;\n"
        "implementation\n"
        "function ThemeName: string;\n"
        "begin\n"
        "  Result := 'FluentAdaptive';\n"
        "end;\n"
        "end.\n")));

    const QString dirA = samples.filePath(QStringLiteral("release_v51"));
    const QString dirB = samples.filePath(QStringLiteral("release_v52"));
    QVERIFY(QDir().mkpath(dirA));
    QVERIFY(QDir().mkpath(dirB));
    QVERIFY(writeTestFile(QDir(dirA).filePath(QStringLiteral("README.md")), QByteArray("same content\n")));
    QVERIFY(writeTestFile(QDir(dirB).filePath(QStringLiteral("README.md")), QByteArray("same content\n")));
    QVERIFY(writeTestFile(QDir(dirA).filePath(QStringLiteral("config.json")), QByteArray("{\"theme\":\"light\"}\n")));
    QVERIFY(writeTestFile(QDir(dirB).filePath(QStringLiteral("config.json")), QByteArray("{\"theme\":\"system\"}\n")));
    QVERIFY(writeTestFile(QDir(dirA).filePath(QStringLiteral("legacy.txt")), QByteArray("old file\n")));
    QVERIFY(writeTestFile(QDir(dirB).filePath(QStringLiteral("fluent_icons.svg")), QByteArray("<svg/>\n")));

    CompareWindow window;
    window.resize(1240, 760);
    window.show();
    QTest::qWait(250);

    const auto capture = [&](const QString& fileName) {
        QCoreApplication::processEvents();
        QTest::qWait(180);
        QVERIFY(window.grab().save(QDir(outDir).filePath(fileName)));
    };

    // 1. Home Light & Dark
    window.showWorkbench();
    window.setThemeMode(QStringLiteral("light"));
    capture(QStringLiteral("01_home_light.png"));
    window.setThemeMode(QStringLiteral("dark"));
    capture(QStringLiteral("02_home_dark.png"));

    // 2. Binary Light & Dark
    window.launchWorkflow(QStringLiteral("binary"));
    window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->setText(binA);
    window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->setText(binB);
    QAction* startAction = window.findChild<QAction*>(QStringLiteral("binaryStartAction"));
    QVERIFY(startAction != 0);
    startAction->trigger();
    QTest::qWait(500);
    window.setThemeMode(QStringLiteral("light"));
    capture(QStringLiteral("03_binary_light.png"));
    window.setThemeMode(QStringLiteral("dark"));
    capture(QStringLiteral("04_binary_dark.png"));

    // 3. Text Compare Light & Dark
    window.setThemeMode(QStringLiteral("light"));
    window.launchWorkflow(QStringLiteral("text"));
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* textPage = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(textPage != 0);
    textPage->findChild<QComboBox*>(QStringLiteral("textLeftPath"))->setCurrentText(txtA);
    textPage->findChild<QComboBox*>(QStringLiteral("textRightPath"))->setCurrentText(txtB);
    textPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);
    capture(QStringLiteral("05_text_light.png"));

    window.setThemeMode(QStringLiteral("dark"));
    window.launchWorkflow(QStringLiteral("text"));
    auto* textPageDark = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(textPageDark != 0);
    textPageDark->findChild<QComboBox*>(QStringLiteral("textLeftPath"))->setCurrentText(txtA);
    textPageDark->findChild<QComboBox*>(QStringLiteral("textRightPath"))->setCurrentText(txtB);
    textPageDark->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!textPageDark->isComparisonRunning(), 5000);
    capture(QStringLiteral("06_text_dark.png"));

    // 4. Folder Compare Light & Dark
    window.setThemeMode(QStringLiteral("light"));
    window.launchWorkflow(QStringLiteral("folder"));
    auto* folderPage = qobject_cast<FolderCompareDialog*>(stack->currentWidget());
    QVERIFY(folderPage != 0);
    folderPage->findChild<QLineEdit*>(QStringLiteral("folderLeftPath"))->setText(dirA);
    folderPage->findChild<QLineEdit*>(QStringLiteral("folderRightPath"))->setText(dirB);
    folderPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);
    capture(QStringLiteral("07_folder_light.png"));
    window.setThemeMode(QStringLiteral("dark"));
    capture(QStringLiteral("08_folder_dark.png"));

    // 5. Settings Dialog Dark
    QAction* settingsAction = window.findChild<QAction*>(QStringLiteral("settingsAction"));
    QVERIFY(settingsAction != 0);
    settingsAction->trigger();
    SettingsDialog* settingsDlg = window.findChild<SettingsDialog*>(QStringLiteral("settingsDialog"));
    QTRY_VERIFY(settingsDlg != 0);
    QTest::qWait(150);
    QVERIFY(settingsDlg->grab().save(QDir(outDir).filePath(QStringLiteral("09_settings_dark.png"))));
    settingsDlg->reject();

    window.setThemeMode(QStringLiteral("system"));
}

void WindowTests::clipboardCompare()
{
    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.showWorkbench();
    QCoreApplication::processEvents();

    auto* navigation = window.findChild<QQuickWidget*>(QStringLiteral("workbenchPage"));
    QVERIFY(navigation != 0);
    QTRY_COMPARE(navigation->status(), QQuickWidget::Ready);
    QVERIFY(navigation->rootObject() != 0);
    QCOMPARE(navigation->rootObject()->property("workflowCount").toInt(), 11);
    QObject* homeClipBtn = navigation->rootObject()->findChild<QObject*>(
        QStringLiteral("homeClipboardCompareButton"));
    QVERIFY(homeClipBtn != 0);

    QAction* menuClipAction = window.findChild<QAction*>(
        QStringLiteral("clipboardCompareAction"));
    QVERIFY(menuClipAction != 0);

    QClipboard* clipboard = QApplication::clipboard();
    const QString previousClip = clipboard ? clipboard->text() : QString();
    const auto restoreClipboard = qScopeGuard([clipboard, previousClip]() {
        if (clipboard) clipboard->setText(previousClip);
    });
    if (clipboard) {
        clipboard->setText(QStringLiteral("line-1\nline-2\n"));
    }

    window.launchWorkflow(QStringLiteral("clipboard"));
    QCoreApplication::processEvents();
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != 0);
    auto* textPage = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(textPage != 0);
    QVERIFY(textPage->property("textClipboardMode").toBool());
    QVERIFY(textPage->property("textInlineEditing").toBool());
    auto* leftPreview = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    auto* rightPreview = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
    QVERIFY(leftPreview != 0 && rightPreview != 0);
    QCOMPARE(leftPreview->toPlainText(), QStringLiteral("line-1\nline-2\n"));
    QVERIFY(rightPreview->toPlainText().isEmpty());

    if (clipboard) {
        clipboard->setText(QStringLiteral("line-1\nline-2-changed\n"));
    }
    textPage->compareClipboard();
    QCoreApplication::processEvents();
    QCOMPARE(rightPreview->toPlainText(), QStringLiteral("line-1\nline-2-changed\n"));
    auto* stateLabel = textPage->findChild<QLabel*>(QStringLiteral("textComparisonState"));
    QVERIFY(stateLabel != 0);
    QVERIFY(stateLabel->text().contains(QString::fromUtf8("差异")));
}

void WindowTests::allWorkflowSideDrops()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftFile = dir.filePath(QStringLiteral("left.txt"));
    const QString rightFile = dir.filePath(QStringLiteral("right.txt"));
    QVERIFY(writeTestFile(leftFile, "left-line\n"));
    QVERIFY(writeTestFile(rightFile, "right-line\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    QCoreApplication::processEvents();

    const QPoint leftHalf(window.width() / 4, (window.height() * 3) / 4);
    const QPoint rightHalf((window.width() * 3) / 4, (window.height() * 3) / 4);

    struct Case {
        const char* workflow;
        const char* leftObj;
        const char* rightObj;
    };
    const Case cases[] = {
        {"text", "textLeftPath", "textRightPath"},
        {"table", "tableLeftPath", "tableRightPath"},
        {"image", "imageLeftPath", "imageRightPath"},
        {"archive", "archiveLeftPath", "archiveRightPath"},
        {"executable", "executableLeftPath", "executableRightPath"},
        {"media", "mediaLeftPath", "mediaRightPath"},
        {"registry", "registryLeftPath", "registryRightPath"},
        {"binary", "binaryLeftPath", "binaryRightPath"}
    };

    auto readInput = [](QWidget* root, const char* name) {
        if (auto* edit = root->findChild<QLineEdit*>(QString::fromLatin1(name))) {
            return edit->text();
        }
        if (auto* combo = root->findChild<QComboBox*>(QString::fromLatin1(name))) {
            return combo->currentText();
        }
        return QString();
    };

    for (const Case& c : cases) {
        window.launchWorkflow(QString::fromLatin1(c.workflow));
        QCoreApplication::processEvents();
        QWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
        QVERIFY(stack != nullptr);
        QWidget* page = qobject_cast<QStackedWidget*>(stack)->currentWidget();
        QVERIFY(page != nullptr);

        QVERIFY2(sendDrop(&window, {rightFile}, rightHalf), c.workflow);
        QTRY_COMPARE(readInput(page, c.rightObj), QDir::toNativeSeparators(rightFile));
        QVERIFY2(readInput(page, c.leftObj).isEmpty(), c.workflow);

        QVERIFY2(sendDrop(&window, {leftFile}, leftHalf), c.workflow);
        QTRY_COMPARE(readInput(page, c.leftObj), QDir::toNativeSeparators(leftFile));
        QCOMPARE(readInput(page, c.rightObj), QDir::toNativeSeparators(rightFile));

        if (QString::fromLatin1(c.workflow) == QLatin1String("binary")) {
            QTRY_VERIFY_WITH_TIMEOUT(window.findChild<CompareThread*>() == nullptr, 10000);
        } else if (auto* text = qobject_cast<TextCompareDialog*>(page)) {
            QTRY_VERIFY_WITH_TIMEOUT(!text->isComparisonRunning(), 10000);
        } else if (auto* table = qobject_cast<TableCompareDialog*>(page)) {
            QTRY_VERIFY_WITH_TIMEOUT(!table->busy(), 10000);
        } else if (auto* image = qobject_cast<ImageCompareDialog*>(page)) {
            QTRY_VERIFY_WITH_TIMEOUT(!image->busy(), 10000);
        } else if (auto* archive = qobject_cast<ArchiveCompareDialog*>(page)) {
            QTRY_VERIFY_WITH_TIMEOUT(!archive->busy(), 10000);
        } else if (auto* executable = qobject_cast<ExecutableCompareDialog*>(page)) {
            QTRY_VERIFY_WITH_TIMEOUT(!executable->busy(), 10000);
        } else if (auto* media = qobject_cast<MediaCompareDialog*>(page)) {
            QTRY_VERIFY_WITH_TIMEOUT(!media->busy(), 10000);
        } else if (auto* registry = qobject_cast<RegistryCompareDialog*>(page)) {
            QTRY_VERIFY_WITH_TIMEOUT(!registry->busy(), 10000);
        }
    }
}

void WindowTests::u1VisualPolishRegression()
{
    const apptheme::AccentMode previousAccent = apptheme::currentAccentMode();
    auto restoreAccent = qScopeGuard([previousAccent]() {
        apptheme::setAccentMode(previousAccent);
    });

    QVERIFY(apptheme::monoFont().fixedPitch());
    apptheme::setAccentMode(apptheme::AccentMode::System);
    QCOMPARE(apptheme::currentAccentMode(), apptheme::AccentMode::System);
    QVERIFY(apptheme::tokens(false).accent.isValid());
    QVERIFY(apptheme::tokens(true).accent.isValid());
    apptheme::setAccentMode(apptheme::AccentMode::Brand);
    QCOMPARE(apptheme::currentAccentMode(), apptheme::AccentMode::Brand);

    CompareWindow window;
    window.launchWorkflow(QStringLiteral("folder"));
    QCOMPARE(window.windowTitle(), QString::fromUtf8("文件夹比较"));
    QVERIFY(!window.windowTitle().contains(QStringLiteral("Compare")));

    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != nullptr);
    QVERIFY(tabs->count() >= 1);
    auto* tabClose = qobject_cast<QToolButton*>(tabs->tabButton(0, QTabBar::RightSide));
    QVERIFY(tabClose != nullptr);
    QCOMPARE(tabClose->objectName(), QStringLiteral("sessionTabCloseButton"));

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString leftFile = tempDir.filePath(QStringLiteral("left.bin"));
    const QString rightFile = tempDir.filePath(QStringLiteral("right.bin"));
    {
        QFile f(leftFile);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(16, 'A'));
    }
    {
        QFile f(rightFile);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(4, 'A'));
    }
    HexViewWidget hexView;
    QPalette pal = hexView.palette();
    pal.setColor(QPalette::Base, Qt::white);
    hexView.setPalette(pal);
    hexView.resize(680, 180);
    hexView.setFiles(rightFile, leftFile, 0, 0, 0);
    hexView.setCurrentRange(0, 16);
    const QImage rendered = hexView.grab().toImage();
    for (int y = 0; y < rendered.height(); ++y) {
        for (int x = 0; x < rendered.width(); ++x) {
            const QColor px = rendered.pixelColor(x, y);
            QVERIFY2(px != QColor(255, 210, 115) && px != QColor(98, 62, 18),
                     "HexViewWidget must not flood missing tail cells with legacy yellow");
        }
    }
}

void WindowTests::u2ShellSkeletonRegression()
{
    const bool prevClassic = apptheme::classicMenu();
    const QString prevStartup = apptheme::startupPage();
    auto restore = qScopeGuard([prevClassic, prevStartup]() {
        apptheme::setClassicMenu(prevClassic);
        apptheme::setStartupPage(prevStartup);
    });
    apptheme::setClassicMenu(false);
    apptheme::setStartupPage(QStringLiteral("home"));

    CompareWindow window;
    window.resize(1120, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    TitleBar* titleBar = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
    QVERIFY(titleBar != 0 && titleBar->isVisible() && titleBar->height() == 38);
    QCOMPARE(window.findChild<QToolBar*>(QStringLiteral("mainToolBar")), nullptr);
    QMenuBar* classicMenus = window.centralWidget()->findChild<QMenuBar*>(
        QStringLiteral("sessionMenuBar"), Qt::FindDirectChildrenOnly);
    QVERIFY(classicMenus != 0 && !classicMenus->isVisible());

    QToolButton* maxBtn = titleBar->maxButton();
    QVERIFY(maxBtn != 0 && maxBtn->isVisible());
    const QPoint maxCenter = maxBtn->geometry().center();
    QCOMPARE(titleBar->hitTestLocal(maxCenter), TitleBar::HitZone::MaxButton);
    QCOMPARE(titleBar->hitTestLocal(titleBar->homeButton()->geometry().center()),
             TitleBar::HitZone::Client);
    const QPoint blankCaption(
        (titleBar->addButton()->geometry().right() + titleBar->searchButton()->geometry().left()) / 2,
        titleBar->height() / 2);
    if (titleBar->searchButton()->geometry().left() - titleBar->addButton()->geometry().right() > 12) {
        QCOMPARE(titleBar->hitTestLocal(blankCaption), TitleBar::HitZone::Caption);
    }

#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QLatin1String("windows")) {
        const qreal dpr = window.devicePixelRatioF();
        const QPoint globalLogical = maxBtn->mapToGlobal(maxBtn->rect().center());
        const int physX = qRound(globalLogical.x() * dpr);
        const int physY = qRound(globalLogical.y() * dpr);
        const LRESULT hit = ::SendMessageW(
            reinterpret_cast<HWND>(window.winId()),
            WM_NCHITTEST,
            0,
            MAKELPARAM(physX, physY));
        QCOMPARE(hit, static_cast<LRESULT>(HTMAXBUTTON));
    }
#endif

    QCOMPARE(window.findChild<QAction*>(QStringLiteral("classicMenuToggleAction")), nullptr);
    QMenu* mainPopup = window.findChild<QMenu*>(QStringLiteral("mainMenuPopup"));
    QVERIFY(mainPopup != 0);
    QMetaObject::invokeMethod(mainPopup, "aboutToShow");
    QVERIFY(!mainPopup->actions().isEmpty());
    for (QAction* topAct : mainPopup->actions()) {
        QVERIFY(topAct && topAct->isVisible());
        if (QMenu* sub = topAct->menu()) {
            bool anyVisible = false;
            for (QAction* subAct : sub->actions()) {
                if (subAct && !subAct->isSeparator() && subAct->isVisible()) {
                    anyVisible = true;
                    break;
                }
            }
            QVERIFY2(anyVisible, qPrintable(QStringLiteral("Empty menu exposed: %1").arg(topAct->text())));
        }
    }
    QVERIFY(!classicMenus->isVisible());

    SettingsDialog settingsDialog;
    auto* startupCombo = settingsDialog.findChild<QComboBox*>(QStringLiteral("settingsStartupPage"));
    QVERIFY(startupCombo != 0);
    QCOMPARE(settingsDialog.findChild<QCheckBox*>(QStringLiteral("settingsClassicMenu")), nullptr);
    QCOMPARE(startupCombo->count(), 4);

    const QStringList zombies = {
        QStringLiteral("binarySameAction"),
        QStringLiteral("binaryCopySectionAction"),
        QStringLiteral("folderSyncSessionAction"),
        QStringLiteral("textToolbarFormat"),
        QStringLiteral("imageRangeMode"),
        QStringLiteral("imageBlendMode"),
        QStringLiteral("imageMinor"),
        QStringLiteral("imageMetadata"),
        QStringLiteral("tableMinorButton"),
        QStringLiteral("tableCopyButton"),
        QStringLiteral("archiveCopy"),
        QStringLiteral("executableSame"),
        QStringLiteral("executableCopy"),
        QStringLiteral("mediaSame"),
        QStringLiteral("mediaCopy"),
        QStringLiteral("registryAll"),
        QStringLiteral("registrySame"),
        QStringLiteral("registryCopy"),
        QStringLiteral("printReportButton")
    };
    const QStringList workflows = {
        QStringLiteral("binary"), QStringLiteral("text"), QStringLiteral("folder"),
        QStringLiteral("table"), QStringLiteral("image"), QStringLiteral("archive"),
        QStringLiteral("executable"), QStringLiteral("media"), QStringLiteral("registry")
    };
    for (const QString& wf : workflows) {
        window.launchWorkflow(wf);
        QCoreApplication::processEvents();
        for (const QString& z : zombies) {
            QVERIFY2(window.findChild<QObject*>(z) == nullptr,
                     qPrintable(wf + QStringLiteral(" still exposes zombie ") + z));
        }
    }
}

void WindowTests::folderChildLifecycle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftDir = dir.filePath(QStringLiteral("left"));
    const QString rightDir = dir.filePath(QStringLiteral("right"));
    QVERIFY(QDir().mkpath(leftDir));
    QVERIFY(QDir().mkpath(rightDir));
    QVERIFY(writeTestFile(QDir(leftDir).filePath(QStringLiteral("a.txt")), "alpha-left\n"));
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("a.txt")), "alpha-right\n"));
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("only_right.txt")), "orphan-body\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != 0 && tabs != 0);
    auto* folderPage = qobject_cast<FolderCompareDialog*>(stack->currentWidget());
    QVERIFY(folderPage != 0);
    folderPage->setInputPath(false, leftDir);
    folderPage->setInputPath(true, rightDir);
    folderPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);

    const int folderTabIdx = tabs->currentIndex();
    auto* results = folderPage->findChild<QTableView*>(QStringLiteral("folderResults"));
    QVERIFY(results != 0 && results->model() != 0);

    auto findRow = [&](const QString& name) {
        for (int r = 0; r < results->model()->rowCount(); ++r) {
            if (results->model()->index(r, 1).data(Qt::DisplayRole).toString().contains(name)) {
                return r;
            }
        }
        return -1;
    };
    const int rowA = findRow(QStringLiteral("a.txt"));
    const int rowOrphan = findRow(QStringLiteral("only_right.txt"));
    QVERIFY(rowA >= 0 && rowOrphan >= 0);

    const int baseTabs = tabs->count();
    emit results->doubleClicked(results->model()->index(rowA, 1));
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    const int childAIdx = tabs->currentIndex();
    auto* textA = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(textA != 0);
    QTRY_VERIFY_WITH_TIMEOUT(!textA->isComparisonRunning(), 5000);
    QTRY_COMPARE(tabs->tabText(childAIdx), QStringLiteral("a.txt"));
    QVERIFY(tabs->tabToolTip(childAIdx).contains(QString::fromUtf8("来自")));
    QVERIFY(tabs->tabToolTip(childAIdx).contains(QStringLiteral("a.txt")));

    // Re-activating same file from parent folder reuses existing child tab.
    tabs->setCurrentIndex(folderTabIdx);
    QCoreApplication::processEvents();
    emit results->doubleClicked(results->model()->index(rowA, 1));
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    QCOMPARE(tabs->currentIndex(), childAIdx);

    // Activating single-side orphan file opens semantic child tab with right content.
    tabs->setCurrentIndex(folderTabIdx);
    QCoreApplication::processEvents();
    emit results->doubleClicked(results->model()->index(rowOrphan, 1));
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 2);
    const int childOrphanIdx = tabs->currentIndex();
    QCOMPARE(tabs->tabText(childOrphanIdx), QStringLiteral("only_right.txt"));
    QVERIFY(tabs->tabToolTip(childOrphanIdx).contains(QString::fromUtf8("来自")));
    auto* textOrphan = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(textOrphan != 0);
    auto* rightPreview = textOrphan->findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
    auto* leftPreview = textOrphan->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    QVERIFY(leftPreview != 0 && rightPreview != 0);
    QVERIFY(leftPreview->toPlainText().isEmpty());
    QVERIFY(rightPreview->toPlainText().contains(QStringLiteral("orphan-body")));

    // Closing parent folder detaches child tabs safely.
    nextMessageBox(QMessageBox::Yes);
    emit tabs->tabCloseRequested(folderTabIdx);
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    for (int i = 0; i < tabs->count(); ++i) {
        QVERIFY(!tabs->tabToolTip(i).contains(QString::fromUtf8("来自")));
    }
}

void WindowTests::folderChildStepNavigation()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftDir = dir.filePath(QStringLiteral("left"));
    const QString rightDir = dir.filePath(QStringLiteral("right"));
    QVERIFY(QDir().mkpath(leftDir));
    QVERIFY(QDir().mkpath(rightDir));
    QVERIFY(writeTestFile(QDir(leftDir).filePath(QStringLiteral("00_same.txt")), "same\n"));
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("00_same.txt")), "same\n"));
    QVERIFY(writeTestFile(QDir(leftDir).filePath(QStringLiteral("01_a.txt")), "a-left\n"));
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("01_a.txt")), "a-right\n"));
    QImage png(16, 16, QImage::Format_ARGB32);
    png.fill(Qt::red);
    QVERIFY(png.save(QDir(rightDir).filePath(QStringLiteral("02_only.png"))));
    QVERIFY(writeTestFile(QDir(leftDir).filePath(QStringLiteral("03_b.txt")), "b-left\n"));
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("03_b.txt")), "b-right\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    auto* nextAct = window.findChild<QAction*>(QStringLiteral("nextDiffFileAction"));
    auto* prevAct = window.findChild<QAction*>(QStringLiteral("prevDiffFileAction"));
    auto* parentAct = window.findChild<QAction*>(QStringLiteral("parentFolderAction"));
    QVERIFY(stack != 0 && tabs != 0 && nextAct != 0 && prevAct != 0 && parentAct != 0);
    QVERIFY(!nextAct->isEnabled() && !prevAct->isEnabled() && !parentAct->isEnabled());

    auto* folderPage = qobject_cast<FolderCompareDialog*>(stack->currentWidget());
    QVERIFY(folderPage != 0);
    folderPage->setInputPath(false, leftDir);
    folderPage->setInputPath(true, rightDir);
    folderPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);

    auto* results = folderPage->findChild<QTableView*>(QStringLiteral("folderResults"));
    QVERIFY(results != 0 && results->model() != 0);
    results->sortByColumn(1, Qt::AscendingOrder);
    QCoreApplication::processEvents();

    int rowA = -1;
    for (int r = 0; r < results->model()->rowCount(); ++r) {
        if (results->model()->index(r, 1).data(Qt::DisplayRole).toString().contains(QStringLiteral("01_a.txt"))) {
            rowA = r;
            break;
        }
    }
    QVERIFY(rowA >= 0);

    const int folderTabIdx = tabs->currentIndex();
    const int baseTabs = tabs->count();
    emit results->doubleClicked(results->model()->index(rowA, 1));
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    QVERIFY(nextAct->isEnabled() && prevAct->isEnabled() && parentAct->isEnabled());
    auto* textPage = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(textPage != 0);
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);
    QTRY_COMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("01_a.txt"));

    // Ctrl+M steps in-place across types: Text -> Image (same tab count!).
    nextAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    QVERIFY(qobject_cast<ImageCompareDialog*>(stack->currentWidget()) != 0);
    QCOMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("02_only.png"));

    // Ctrl+M steps in-place Image -> Text.
    nextAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    auto* textB = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(textB != 0);
    QTRY_VERIFY_WITH_TIMEOUT(!textB->isComparisonRunning(), 5000);
    QTRY_COMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("03_b.txt"));

    // Dirty edit guard: edit textB, Cancel keeps 03_b.txt, Discard steps back to 02_only.png.
    auto* editBtn = textB->findChild<QPushButton*>(QStringLiteral("textEditButton"));
    auto* leftPreview = textB->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    QVERIFY(editBtn != 0 && leftPreview != 0);
    editBtn->click();
    QCoreApplication::processEvents();
    leftPreview->insertPlainText(QStringLiteral("unsaved-"));
    QCoreApplication::processEvents();
    QVERIFY(textB->hasUnsavedChanges());

    nextMessageBox(QMessageBox::No);
    prevAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(qobject_cast<TextCompareDialog*>(stack->currentWidget()), textB);
    QVERIFY(tabs->tabText(tabs->currentIndex()).contains(QStringLiteral("03_b.txt")));

    nextMessageBox(QMessageBox::Yes);
    prevAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    QVERIFY(qobject_cast<ImageCompareDialog*>(stack->currentWidget()) != 0);
    QCOMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("02_only.png"));

    // Alt+Up returns to parent folder tab with 02_only.png selected.
    parentAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabs->currentIndex(), folderTabIdx);
    const QModelIndex cur = results->currentIndex();
    QVERIFY(cur.isValid());
    QVERIFY(results->model()->index(cur.row(), 1).data(Qt::DisplayRole).toString().contains(QStringLiteral("02_only.png")));
}

void WindowTests::folderChildOrphanCopyAndNext()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftDir = dir.filePath(QStringLiteral("left"));
    const QString rightDir = dir.filePath(QStringLiteral("right"));
    QVERIFY(QDir().mkpath(leftDir));
    QVERIFY(QDir().mkpath(rightDir));
    const QByteArray regBody = "Windows Registry Editor Version 5.00\r\n[HKEY_CURRENT_USER\\Software\\CompareTest]\r\n\"K\"=\"V\"\r\n";
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("01_only_right.reg")), regBody));
    QVERIFY(writeTestFile(QDir(leftDir).filePath(QStringLiteral("02_only_left.txt")), "left-orphan-text\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    auto* copyRightNext = window.findChild<QAction*>(QStringLiteral("copyToRightNextAction"));
    auto* copyLeftNext = window.findChild<QAction*>(QStringLiteral("copyToLeftNextAction"));
    QVERIFY(stack != 0 && tabs != 0 && copyRightNext != 0 && copyLeftNext != 0);

    auto* folderPage = qobject_cast<FolderCompareDialog*>(stack->currentWidget());
    QVERIFY(folderPage != 0);
    folderPage->setInputPath(false, leftDir);
    folderPage->setInputPath(true, rightDir);
    folderPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);

    auto* results = folderPage->findChild<QTableView*>(QStringLiteral("folderResults"));
    QVERIFY(results != 0 && results->model() != 0);
    results->sortByColumn(1, Qt::AscendingOrder);
    QCoreApplication::processEvents();

    int rowReg = -1;
    for (int r = 0; r < results->model()->rowCount(); ++r) {
        if (results->model()->index(r, 1).data(Qt::DisplayRole).toString().contains(QStringLiteral("01_only_right.reg"))) {
            rowReg = r;
            break;
        }
    }
    QVERIFY(rowReg >= 0);

    // Single-side .reg routes to readable TextCompareDialog with hatched empty left side.
    emit results->doubleClicked(results->model()->index(rowReg, 1));
    QCoreApplication::processEvents();
    auto* textPage = qobject_cast<TextCompareDialog*>(stack->currentWidget());
    QVERIFY(textPage != 0);
    QCOMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("01_only_right.reg"));
    auto* leftPreview = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    auto* rightPreview = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
    QVERIFY(leftPreview != 0 && rightPreview != 0);
    QVERIFY(leftPreview->property("emptySide").toBool());
    QVERIFY(!rightPreview->property("emptySide").toBool());
    QVERIFY(rightPreview->toPlainText().contains(QStringLiteral("CompareTest")));
    QVERIFY(copyLeftNext->isEnabled());
    QVERIFY(!copyRightNext->isEnabled());

    // Copy to left and open next difference file (02_only_left.txt).
    copyLeftNext->trigger();
    QCoreApplication::processEvents();
    QVERIFY(QFileInfo::exists(QDir(leftDir).filePath(QStringLiteral("01_only_right.reg"))));
    QCOMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("02_only_left.txt"));
    QVERIFY(!leftPreview->property("emptySide").toBool());
    QVERIFY(rightPreview->property("emptySide").toBool());
    QVERIFY(leftPreview->toPlainText().contains(QStringLiteral("left-orphan-text")));
    QVERIFY(copyRightNext->isEnabled());
    QVERIFY(!copyLeftNext->isEnabled());

    // Copy to right on last diff file creates right file and reloads paired comparison.
    copyRightNext->trigger();
    QCoreApplication::processEvents();
    QVERIFY(QFileInfo::exists(QDir(rightDir).filePath(QStringLiteral("02_only_left.txt"))));
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);
    QVERIFY(!leftPreview->property("emptySide").toBool());
    QVERIFY(!rightPreview->property("emptySide").toBool());
}

void WindowTests::legacyRestore()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString binA = dir.filePath(QStringLiteral("legacy_a.bin"));
    const QString binB = dir.filePath(QStringLiteral("legacy_b.bin"));
    const QString txtA = dir.filePath(QStringLiteral("legacy_a.txt"));
    const QString txtB = dir.filePath(QStringLiteral("legacy_b.txt"));
    QVERIFY(writeTestFile(binA, "ABCD1234"));
    QVERIFY(writeTestFile(binB, "ABXD1234"));
    QVERIFY(writeTestFile(txtA, "line1\nline2\n"));
    QVERIFY(writeTestFile(txtB, "line1\nLINE2\n"));

    // 1. Legacy v2 workspace with Binary + Text (omitting textMaxDifferences) restores directly.
    QJsonObject binState;
    binState.insert(QStringLiteral("binaryLeftPath"), binA);
    binState.insert(QStringLiteral("binaryRightPath"), binB);
    binState.insert(QStringLiteral("binaryStartOffsetA"), QStringLiteral("0"));
    binState.insert(QStringLiteral("binaryStartOffsetB"), QStringLiteral("0"));
    binState.insert(QStringLiteral("binaryCompareLength"), QStringLiteral("0"));
    binState.insert(QStringLiteral("binaryLineBytes"), QStringLiteral("16"));
    binState.insert(QStringLiteral("binaryBlockSizeMb"), QStringLiteral("64"));
    binState.insert(QStringLiteral("maxDifferences"), QStringLiteral("2000"));
    binState.insert(QStringLiteral("showAllDifferences"), true);
    binState.insert(QStringLiteral("stopAtMaxDifferences"), false);
    binState.insert(QStringLiteral("binaryBookmarks"), QJsonArray{QStringLiteral("64"), QStringLiteral("16")});

    QJsonObject txtState;
    txtState.insert(QStringLiteral("textLeftPath"), txtA);
    txtState.insert(QStringLiteral("textRightPath"), txtB);
    txtState.insert(QStringLiteral("textIgnoreWhitespace"), false);
    txtState.insert(QStringLiteral("textIgnoreCase"), true);
    txtState.insert(QStringLiteral("textStopAtMaxDifferences"), false);

    QJsonObject winObj;
    winObj.insert(QStringLiteral("x"), 60);
    winObj.insert(QStringLiteral("y"), 60);
    winObj.insert(QStringLiteral("width"), 1180);
    winObj.insert(QStringLiteral("height"), 740);
    winObj.insert(QStringLiteral("maximized"), false);

    QJsonObject binEntry;
    binEntry.insert(QStringLiteral("sessionId"), QStringLiteral("binary-legacy"));
    binEntry.insert(QStringLiteral("workflowId"), QStringLiteral("binary"));
    binEntry.insert(QStringLiteral("title"), QStringLiteral("旧版二进制"));
    binEntry.insert(QStringLiteral("state"), binState);

    QJsonObject txtEntry;
    txtEntry.insert(QStringLiteral("sessionId"), QStringLiteral("text-legacy"));
    txtEntry.insert(QStringLiteral("workflowId"), QStringLiteral("text"));
    txtEntry.insert(QStringLiteral("title"), QStringLiteral("旧版文本"));
    txtEntry.insert(QStringLiteral("state"), txtState);

    QJsonObject wsRoot;
    wsRoot.insert(QStringLiteral("format"), QStringLiteral("BinaryFileComparerWorkspace"));
    wsRoot.insert(QStringLiteral("version"), 2);
    wsRoot.insert(QStringLiteral("window"), winObj);
    wsRoot.insert(QStringLiteral("activeSessionId"), QStringLiteral("binary-legacy"));
    wsRoot.insert(QStringLiteral("workflows"), QJsonArray{binEntry, txtEntry});

    const QString wsPath = dir.filePath(QStringLiteral("legacy-v2.bfcworkspace"));
    QVERIFY(writeTestFile(wsPath, QJsonDocument(wsRoot).toJson()));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    QString error;
    QVERIFY2(window.loadWorkspaceFile(wsPath, &error), qPrintable(error));
    auto* leftEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    auto* rightEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    auto* showAll = window.findChild<QCheckBox*>(QStringLiteral("showAllDifferences"));
    QVERIFY(leftEdit != 0 && rightEdit != 0 && showAll != 0);
    QCOMPARE(leftEdit->text(), binA);
    QCOMPARE(rightEdit->text(), binB);
    QVERIFY(showAll->isChecked());

    // 2. Legacy v1 standalone Binary .bfcsession also loads into CompareWindow cleanly.
    bincompare::CompareSession legacySession;
    legacySession.leftPath = binB;
    legacySession.rightPath = binA;
    legacySession.lineBytes = 32;
    legacySession.blockSizeMb = 128;
    legacySession.maxDifferences = 1234;
    legacySession.showAllDifferences = false;
    legacySession.stopAtMaxDifferences = true;
    const QString sessPath = dir.filePath(QStringLiteral("legacy-bin.bfcsession"));
    QVERIFY2(bincompare::saveCompareSession(sessPath, legacySession, &error), qPrintable(error));
    QVERIFY2(window.loadSessionFile(sessPath, &error), qPrintable(error));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack && stack->currentWidget());
    QWidget* sessPage = stack->currentWidget();
    auto* sessLeftEdit = sessPage->findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    auto* sessRightEdit = sessPage->findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    QVERIFY(sessLeftEdit != 0 && sessRightEdit != 0);
    QCOMPARE(sessLeftEdit->text(), binB);
    QCOMPARE(sessRightEdit->text(), binA);
    auto* lineBytesEdit = sessPage->findChild<QLineEdit*>(QStringLiteral("binaryLineBytes"));
    auto* stopCheck = sessPage->findChild<QCheckBox*>(QStringLiteral("stopAtMaxDifferences"));
    QVERIFY(lineBytesEdit != 0 && stopCheck != 0);
    QCOMPARE(lineBytesEdit->text(), QStringLiteral("32"));
    QVERIFY(stopCheck->isChecked());
}

void WindowTests::preferencesBusAndShortcuts()
{
    apptheme::resetCustomShortcuts();
    apptheme::resetDiffColors();
    apptheme::setMode(apptheme::Mode::Light);
    apptheme::setMonoFontSize(10);

    // 1. SettingsDialog theme switch must not cross-contaminate Dark diff palette with Light colors.
    const QColor expectedDarkDiff = apptheme::defaultDiffColor(apptheme::DiffColorRole::Different, true);
    const QColor expectedLightDiff = apptheme::defaultDiffColor(apptheme::DiffColorRole::Different, false);
    QVERIFY(expectedDarkDiff != expectedLightDiff);
    {
        SettingsDialog dlg;
        auto* themeCombo = dlg.findChild<QComboBox*>(QStringLiteral("settingsThemeMode"));
        QVERIFY(themeCombo != nullptr);
        const int darkIdx = themeCombo->findData(QStringLiteral("dark"));
        QVERIFY(darkIdx >= 0);
        themeCombo->setCurrentIndex(darkIdx);
        dlg.accept();
    }
    QCOMPARE(apptheme::diffColor(apptheme::DiffColorRole::Different, true), expectedDarkDiff);
    QCOMPARE(apptheme::diffColor(apptheme::DiffColorRole::Different, false), expectedLightDiff);

    // 2. Multi-window PreferencesBus broadcast + live mono font + all 13/13 custom shortcuts.
    CompareWindow win1;
    CompareWindow win2;
    win2.launchWorkflow(QStringLiteral("text"));

    const QVector<apptheme::ShortcutEntry> defs = apptheme::shortcutDefinitions();
    QCOMPARE(defs.size(), 13);
    const QStringList customSeqs = {
        QStringLiteral("Ctrl+Alt+K"),
        QStringLiteral("Ctrl+Alt+N"),
        QStringLiteral("Ctrl+F5"),
        QStringLiteral("Ctrl+Shift+Esc"),
        QStringLiteral("Ctrl+F8"),
        QStringLiteral("Ctrl+F7"),
        QStringLiteral("Ctrl+Alt+F"),
        QStringLiteral("Ctrl+Alt+H"),
        QStringLiteral("Ctrl+Alt+G"),
        QStringLiteral("Ctrl+Alt+P"),
        QStringLiteral("Ctrl+Alt+D"),
        QStringLiteral("Ctrl+Alt+T"),
        QStringLiteral("Ctrl+Alt+C")
    };
    for (int i = 0; i < defs.size(); ++i) {
        apptheme::setCustomShortcut(defs.at(i).id, customSeqs.at(i));
    }
    apptheme::setMonoFontSize(14);
    PreferencesBus::instance().notifyAllChanged();
    QCoreApplication::processEvents();

    // Verify all 13/13 shortcut IDs are bound and updated across windows + Text tab.
    QSet<QString> boundIds;
    for (CompareWindow* w : {&win1, &win2}) {
        for (QShortcut* sc : w->findChildren<QShortcut*>()) {
            const QString id = sc->property("customShortcutId").toString();
            if (!id.isEmpty()) {
                QCOMPARE(sc->key(), QKeySequence(apptheme::customShortcut(id)));
                boundIds.insert(id);
            }
        }
        for (QAction* act : w->findChildren<QAction*>()) {
            const QString id = act->property("customShortcutId").toString();
            if (!id.isEmpty()) {
                QCOMPARE(act->shortcut(), QKeySequence(apptheme::customShortcut(id)));
                boundIds.insert(id);
            }
        }
    }
    for (const apptheme::ShortcutEntry& def : defs) {
        QVERIFY2(boundIds.contains(def.id), qPrintable(QStringLiteral("Unbound shortcut id: ") + def.id));
    }

    // Verify mono font hot-refreshed on TextCompareDialog editor in win2.
    auto* textLeft = win2.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    QVERIFY(textLeft != nullptr);
    QCOMPARE(textLeft->font().pointSize(), 14);

    // Restore clean defaults for subsequent tests.
    apptheme::resetCustomShortcuts();
    apptheme::resetDiffColors();
    apptheme::setMode(apptheme::Mode::Light);
    apptheme::setMonoFontSize(10);
    PreferencesBus::instance().notifyAllChanged();
}

QTEST_MAIN(WindowTests)
#include "test_comparewindow.moc"
