#include "test_comparewindow.h"
#include "bfc_ui_test_support.h"
#include "homepagewidget.h"
#include "sessionrulesdialog.h"
#include "sessionfoldertree.h"
#include "settingsstore.h"
#include <QCryptographicHash>
#include <QFontMetrics>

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
    QVERIFY(!tabs->tabText(0).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
    QVERIFY(!tabs->tabText(1).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));

    firstLeft->setCurrentText(QStringLiteral("C:/sessions/dirty-left.txt"));
    QCoreApplication::processEvents();
    QVERIFY(tabs->tabText(1).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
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
    QVERIFY(tabs->tabText(0).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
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
    TextComparePage* restoredText = qobject_cast<TextComparePage*>(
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
    TextComparePage* page = qobject_cast<TextComparePage*>(stack->currentWidget());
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
    QVERIFY(!tabs->tabText(0).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));

    editButton->click();
    QVERIFY(!leftEditor->isReadOnly());
    leftEditor->setFocus();
    leftEditor->setTextCursor(QTextCursor(leftEditor->document()->firstBlock()));
    toggleBookmark2->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(page->textBookmarks().size(), 1);
    QCOMPARE(page->textBookmarks().constFirst().first, 2);
    QCOMPARE(page->textBookmarks().constFirst().second, quint64(1));
    QVERIFY(tabs->tabText(0).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(0).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));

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
    QJsonObject missingMaxState = textState;
    missingMaxState.remove(QStringLiteral("textMaxDifferences"));
    QJsonObject missingMaxEntry = textEntry;
    missingMaxEntry.insert(QStringLiteral("state"), missingMaxState);
    QJsonArray missingMaxWorkflows = workflows;
    missingMaxWorkflows[0] = missingMaxEntry;
    QJsonObject missingMaxRoot = workspaceRoot;
    missingMaxRoot.insert(QStringLiteral("workflows"), missingMaxWorkflows);
    const QString missingMaxPath = directory.filePath(
        QStringLiteral("missing-text-max.bfcworkspace"));
    QFile missingMaxFile(missingMaxPath);
    QVERIFY(missingMaxFile.open(QIODevice::WriteOnly));
    QVERIFY(missingMaxFile.write(QJsonDocument(missingMaxRoot).toJson()) > 0);
    missingMaxFile.close();
    CompareWindow missingMaxWindow;
    QString missingMaxError;
    QVERIFY(!missingMaxWindow.loadWorkspaceFile(missingMaxPath, &missingMaxError));
    QVERIFY(missingMaxError.contains(QStringLiteral("textMaxDifferences")));

    textEntry.insert(QStringLiteral("state"), textState);
    workflows[0] = textEntry;
    workspaceRoot.insert(QStringLiteral("workflows"), workflows);
    const QString optionalBookmarksPath = directory.filePath(
        QStringLiteral("optional-bookmarks-workspace.bfcworkspace"));
    QFile optionalBookmarksFile(optionalBookmarksPath);
    QVERIFY(optionalBookmarksFile.open(QIODevice::WriteOnly));
    QVERIFY(optionalBookmarksFile.write(QJsonDocument(workspaceRoot).toJson()) > 0);
    optionalBookmarksFile.close();
    CompareWindow optionalBookmarksWindow;
    QString optionalBookmarksError;
    QVERIFY2(optionalBookmarksWindow.loadWorkspaceFile(optionalBookmarksPath, &optionalBookmarksError),
             qPrintable(optionalBookmarksError));
    QStackedWidget* optionalStack = optionalBookmarksWindow.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QTabBar* optionalTabs = optionalBookmarksWindow.findChild<QTabBar*>(
        QStringLiteral("sessionTabs"));
    QVERIFY(optionalStack != 0);
    QVERIFY(optionalTabs != 0);
    TextComparePage* optionalPage = qobject_cast<TextComparePage*>(
        optionalStack->currentWidget());
    QVERIFY(optionalPage != 0);
    QVERIFY(optionalPage->textBookmarks().isEmpty());
    QCOMPARE(optionalPage->sessionState().options.maxDifferences, quint64(10000));
    QVERIFY(!optionalTabs->tabText(0).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));

    window.launchWorkflow(QStringLiteral("text"));
    QCOMPARE(tabs->count(), 2);
    TextComparePage* secondPage = qobject_cast<TextComparePage*>(
        stack->currentWidget());
    QVERIFY(secondPage != 0);
    QVERIFY(secondPage->textBookmarks().isEmpty());
    tabs->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QCOMPARE(qobject_cast<TextComparePage*>(stack->currentWidget()), page);
    QCOMPARE(page->textBookmarks().size(), 1);
    tabs->tabCloseRequested(1);
    QCOMPARE(tabs->count(), 1);

    leftEditor->moveCursor(QTextCursor::End);
    leftEditor->insertPlainText(QString::fromUtf8("主窗格修改"));
    QCoreApplication::processEvents();
    QVERIFY(page->hasUnsavedChanges());
    QVERIFY(tabs->tabText(0).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));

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
    QVERIFY(!tabs->tabText(0).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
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
    TextComparePage* restoredPage = qobject_cast<TextComparePage*>(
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
    QVERIFY(!tabs->tabText(1).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
    HexViewWidget* leftHex = page1->findChild<HexViewWidget*>(QStringLiteral("leftHexView"));
    QVERIFY(leftHex != 0);
    QVERIFY(QMetaObject::invokeMethod(leftHex,
                                      "firstOffsetChanged",
                                      Qt::DirectConnection,
                                      Q_ARG(quint64, 16)));
    QVERIFY(QMetaObject::invokeMethod(page1, "toggleBookmark",
                                      Qt::DirectConnection));
    QVERIFY(tabs->tabText(1).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
    QVERIFY2(window.saveWorkspaceFile(path, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(1).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
    QVERIFY(QMetaObject::invokeMethod(page1, "clearBookmarks",
                                      Qt::DirectConnection));
    QVERIFY(tabs->tabText(1).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
    QVERIFY2(window.saveWorkspaceFile(path, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(1).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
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

    bincompare::WorkflowSession savedSession;
    savedSession.sessionId = QStringLiteral("binary-replacement-1");
    savedSession.workflowId = QStringLiteral("binary");
    savedSession.title = QString::fromUtf8("二进制比较");
    savedSession.state.insert(QStringLiteral("binaryLeftPath"), QStringLiteral("C:/sessions/replacement.bin"));
    savedSession.state.insert(QStringLiteral("binaryRightPath"), QString());
    savedSession.state.insert(QStringLiteral("binaryStartOffsetA"), QStringLiteral("0"));
    savedSession.state.insert(QStringLiteral("binaryStartOffsetB"), QStringLiteral("0"));
    savedSession.state.insert(QStringLiteral("binaryCompareLength"), QStringLiteral("0"));
    savedSession.state.insert(QStringLiteral("binaryLineBytes"), QStringLiteral("16"));
    savedSession.state.insert(QStringLiteral("binaryBlockSizeMb"), QStringLiteral("64"));
    savedSession.state.insert(QStringLiteral("maxDifferences"), QStringLiteral("2000"));
    savedSession.state.insert(QStringLiteral("showAllDifferences"), false);
    savedSession.state.insert(QStringLiteral("stopAtMaxDifferences"), false);
    savedSession.state.insert(QStringLiteral("binaryBookmarks"), QJsonArray());
    const QString sessionPath = directory.filePath(QStringLiteral("replacement.bfcsession"));
    QString error;
    QVERIFY2(bincompare::saveWorkflowSession(sessionPath, savedSession, &error),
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
    TextComparePage* firstTextDialog = qobject_cast<TextComparePage*>(firstTextPage);
    QVERIFY(firstTextDialog != 0);
    QPushButton* firstCancelButton = firstTextPage->findChild<QPushButton*>(
        QStringLiteral("textCancelButton"));
    QVERIFY(firstCancelButton != 0);
    QVERIFY(!firstTextDialog->isComparisonRunning());
    window.launchWorkflow(QStringLiteral("text"));
    QWidget* secondTextPage = stack->currentWidget();
    TextComparePage* secondTextDialog = qobject_cast<TextComparePage*>(secondTextPage);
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
    const QString targetSaved = directory.filePath(QStringLiteral("target-saved.bfcsession"));
    QVERIFY2(target.saveCurrentSessionFile(targetSaved, true, &error), qPrintable(error));
    leftPath->setCurrentText(QStringLiteral("C:/sessions/keep-dirty.txt"));
    QVERIFY(tabs->tabText(0).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));

    nextMessageBox(QMessageBox::No);
    error = QStringLiteral("not-cleared");
    QVERIFY(!target.loadWorkspaceFile(path, &error));
    QVERIFY(error.isEmpty());
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(leftPath->currentText(), QStringLiteral("C:/sessions/keep-dirty.txt"));

    nextMessageBox(QMessageBox::Yes);
    QVERIFY2(target.loadWorkspaceFile(path, &error), qPrintable(error));
    QCOMPARE(tabs->count(), 1);
    QVERIFY(!tabs->tabText(0).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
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

    bincompare::WorkflowSession session;
    session.sessionId = QStringLiteral("binary-startup-1");
    session.workflowId = QStringLiteral("binary");
    session.title = QString::fromUtf8("二进制启动会话");
    session.state.insert(QStringLiteral("binaryLeftPath"), QDir::toNativeSeparators(leftFile));
    session.state.insert(QStringLiteral("binaryRightPath"), QDir::toNativeSeparators(rightFile));
    session.state.insert(QStringLiteral("binaryStartOffsetA"), QStringLiteral("3"));
    session.state.insert(QStringLiteral("binaryStartOffsetB"), QStringLiteral("5"));
    session.state.insert(QStringLiteral("binaryCompareLength"), QStringLiteral("0"));
    session.state.insert(QStringLiteral("binaryLineBytes"), QStringLiteral("16"));
    session.state.insert(QStringLiteral("binaryBlockSizeMb"), QStringLiteral("64"));
    session.state.insert(QStringLiteral("maxDifferences"), QStringLiteral("2000"));
    session.state.insert(QStringLiteral("showAllDifferences"), false);
    session.state.insert(QStringLiteral("stopAtMaxDifferences"), false);
    session.state.insert(QStringLiteral("binaryBookmarks"), QJsonArray());
    const QString sessionPath = directory.filePath(QStringLiteral("startup.bfcsession"));
    QString error;
    QVERIFY2(bincompare::saveWorkflowSession(sessionPath, session, &error), qPrintable(error));
    if (auto* folderPage = window.findChild<FolderComparePage*>()) {
        QTRY_VERIFY(!folderPage->busy());
    }
    QVERIFY(window.openStartupArguments(QStringList() << sessionPath));
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->text(),
             QDir::toNativeSeparators(leftFile));
    QCOMPARE(window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->text(),
             QDir::toNativeSeparators(rightFile));
    QCoreApplication::processEvents();
    if (!captureDirectory.isEmpty()) {
        QVERIFY(window.grab().save(QDir(captureDirectory).filePath(
            QStringLiteral("startup_session.png"))));
    }

    // v8.0.1 Batch 2: existing single local file opens directly into left pane (VS Code tasks.json support);
    // nonexistent single path or mismatched/unsupported multi-arg counts remain rejected.
    QVERIFY(!window.openStartupArguments(QStringList() << directory.filePath(QStringLiteral("missing_single.txt"))));
    QVERIFY(window.openStartupArguments(QStringList() << leftFile));
    QVERIFY(!window.openStartupArguments(QStringList() << leftFile << leftFolder));
    QVERIFY(!window.openStartupArguments(QStringList() << leftFile << rightFile << leftFolder));
    QVERIFY(!window.openStartupArguments(QStringList()
                                         << leftFile << rightFile << sessionPath << leftFile));

    // v6.6.0-1 / v6.7.0-1: 3-path startup arguments launch 3-way Text Merge / Folder Merge
    // using standard left / right / base slot order.
    const QString mergeBase = directory.filePath(QStringLiteral("merge_base.txt"));
    const QString mergeLeft = directory.filePath(QStringLiteral("merge_left.txt"));
    const QString mergeRight = directory.filePath(QStringLiteral("merge_right.txt"));
    QVERIFY(writeTestFile(mergeBase, QByteArray("a\nb\n")));
    QVERIFY(writeTestFile(mergeLeft, QByteArray("a\nb1\n")));
    QVERIFY(writeTestFile(mergeRight, QByteArray("a\nb\nc\n")));
    QVERIFY(window.openStartupArguments(QStringList() << mergeLeft << mergeRight << mergeBase));
    QWidget* mergePage = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))->currentWidget();
    QCOMPARE(mergePage->objectName(), QStringLiteral("mergeWorkflowPage"));
    QCOMPARE(mergePage->findChild<QLineEdit*>(QStringLiteral("basePathEdit"))->text(),
             QDir::toNativeSeparators(mergeBase));
    QCOMPARE(mergePage->findChild<QLineEdit*>(QStringLiteral("leftPathEdit"))->text(),
             QDir::toNativeSeparators(mergeLeft));
    QCOMPARE(mergePage->findChild<QLineEdit*>(QStringLiteral("rightPathEdit"))->text(),
             QDir::toNativeSeparators(mergeRight));
    if (auto* mergeDlg = qobject_cast<TextMergePage*>(mergePage)) {
        QTRY_VERIFY(!mergeDlg->busy());
    }

    const QString thirdFolder = directory.filePath(QStringLiteral("third_folder"));
    QVERIFY(QDir().mkpath(thirdFolder));
    QVERIFY(window.openStartupArguments(QStringList() << leftFolder << rightFolder << thirdFolder));
    QWidget* fmPage = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))->currentWidget();
    QCOMPARE(fmPage->objectName(), QStringLiteral("foldermergeWorkflowPage"));
    QCOMPARE(fmPage->findChild<QLineEdit*>(QStringLiteral("folderMergeLeftPath"))->text(),
             QDir::toNativeSeparators(leftFolder));
    QCOMPARE(fmPage->findChild<QLineEdit*>(QStringLiteral("folderMergeRightPath"))->text(),
             QDir::toNativeSeparators(rightFolder));
    QCOMPARE(fmPage->findChild<QLineEdit*>(QStringLiteral("folderMergeBasePath"))->text(),
             QDir::toNativeSeparators(thirdFolder));
    if (auto* fmDlg = qobject_cast<FolderMergePage*>(fmPage)) {
        QTRY_VERIFY(!fmDlg->busy());
    }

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

    // v6.7.0-1 (P0-1 & P0-7): 3-path launch must follow standard left / right / base order
    // and SessionTabBar must elide right so the leading character is never clipped.
    const QString mLeft = directory.filePath(QStringLiteral("cli_left.txt"));
    const QString mRight = directory.filePath(QStringLiteral("cli_right.txt"));
    const QString mBase = directory.filePath(QStringLiteral("cli_base.txt"));
    for (const QString& p : {mLeft, mRight, mBase}) {
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("line1\n");
    }
    QVERIFY(window.openExplorerComparison(QStringList() << mLeft << mRight << mBase));
    QWidget* cliMergePage = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))->currentWidget();
    QCOMPARE(cliMergePage->objectName(), QStringLiteral("mergeWorkflowPage"));
    QCOMPARE(cliMergePage->findChild<QLineEdit*>(QStringLiteral("leftPathEdit"))->text(),
             QDir::toNativeSeparators(mLeft));
    QCOMPARE(cliMergePage->findChild<QLineEdit*>(QStringLiteral("rightPathEdit"))->text(),
             QDir::toNativeSeparators(mRight));
    QCOMPARE(cliMergePage->findChild<QLineEdit*>(QStringLiteral("basePathEdit"))->text(),
             QDir::toNativeSeparators(mBase));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != nullptr);
    QCOMPARE(tabs->elideMode(), Qt::ElideRight);

    const QString fmLeft = directory.filePath(QStringLiteral("fm_cli_left"));
    const QString fmRight = directory.filePath(QStringLiteral("fm_cli_right"));
    const QString fmBase = directory.filePath(QStringLiteral("fm_cli_base"));
    QVERIFY(QDir().mkpath(fmLeft) && QDir().mkpath(fmRight) && QDir().mkpath(fmBase));
    QVERIFY(window.openExplorerComparison(QStringList() << fmLeft << fmRight << fmBase));
    QWidget* cliFmPage = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"))->currentWidget();
    QCOMPARE(cliFmPage->objectName(), QStringLiteral("foldermergeWorkflowPage"));
    QCOMPARE(cliFmPage->findChild<QLineEdit*>(QStringLiteral("folderMergeLeftPath"))->text(),
             QDir::toNativeSeparators(fmLeft));
    QCOMPARE(cliFmPage->findChild<QLineEdit*>(QStringLiteral("folderMergeRightPath"))->text(),
             QDir::toNativeSeparators(fmRight));
    QCOMPARE(cliFmPage->findChild<QLineEdit*>(QStringLiteral("folderMergeBasePath"))->text(),
             QDir::toNativeSeparators(fmBase));
}

void WindowTests::startupPage()
{
    const QString prevStartup = apptheme::startupPage();
    auto restoreStartup = qScopeGuard([prevStartup]() {
        apptheme::setStartupPage(prevStartup);
    });
    apptheme::setStartupPage(QStringLiteral("home"));

    QSettings settings = settingsstore::open();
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

    QJsonObject autoState;
    autoState.insert(QStringLiteral("binaryLeftPath"), leftFile);
    autoState.insert(QStringLiteral("binaryRightPath"), rightFile);
    autoState.insert(QStringLiteral("binaryStartOffsetA"), QStringLiteral("7"));
    autoState.insert(QStringLiteral("binaryStartOffsetB"), QStringLiteral("9"));
    autoState.insert(QStringLiteral("binaryCompareLength"), QStringLiteral("11"));
    autoState.insert(QStringLiteral("binaryLineBytes"), QStringLiteral("32"));
    autoState.insert(QStringLiteral("binaryBlockSizeMb"), QStringLiteral("16"));
    autoState.insert(QStringLiteral("maxDifferences"), QStringLiteral("123"));
    autoState.insert(QStringLiteral("showAllDifferences"), false);
    autoState.insert(QStringLiteral("stopAtMaxDifferences"), true);
    autoState.insert(QStringLiteral("binaryBookmarks"), QJsonArray());
    settingsstore::AutoSessionRecord autoRec;
    autoRec.workflowId = QStringLiteral("binary");
    autoRec.title = QString::fromUtf8("上次二进制比较");
    autoRec.state = autoState;
    settingsstore::writeAutoSessionRecord(autoRec);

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
    source.findChild<QCheckBox*>(QStringLiteral("textIgnoreStrings"))->setChecked(true);
    QVERIFY(source.findChild<QLineEdit*>(QStringLiteral("binaryBlockSizeMb")) == nullptr);
    QVERIFY(source.findChild<QSpinBox*>(QStringLiteral("textMaxDifferences")) == nullptr);
    QVERIFY(source.findChild<QCheckBox*>(QStringLiteral("textStopAtMaxDifferences")) == nullptr);
    QVERIFY(source.findChild<QSpinBox*>(QStringLiteral("textSkewTolerance")) == nullptr);
    source.findChild<QLineEdit*>(QStringLiteral("basePathEdit"))->setText(
        QStringLiteral("C:/merge/base.txt"));
    QVERIFY(source.findChild<QSpinBox*>(QStringLiteral("mergeLookahead")) == nullptr);
    source.findChild<QCheckBox*>(QStringLiteral("mergeIgnoreComments"))->setChecked(true);
    source.findChild<QSpinBox*>(QStringLiteral("imageTolerance"))->setValue(17);
    source.findChild<QCheckBox*>(QStringLiteral("archiveCompareTimestamps"))
        ->setChecked(false);
    source.findChild<QComboBox*>(QStringLiteral("tableDelimiter"))->setCurrentIndex(3);
    QVERIFY(source.findChild<QSpinBox*>(QStringLiteral("tableMaxDifferences")) == nullptr);
    source.findChild<QCheckBox*>(QStringLiteral("tableIgnoreCase"))->setChecked(true);
    source.findChild<QCheckBox*>(QStringLiteral("executableDifferencesOnly"))
        ->setChecked(true);
    source.findChild<QCheckBox*>(QStringLiteral("mediaDifferencesOnly"))
        ->setChecked(true);
    QVERIFY(source.findChild<QSpinBox*>(QStringLiteral("registrySortMemory")) == nullptr);
    source.findChild<QCheckBox*>(QStringLiteral("registryIgnoreCase"))->setChecked(true);
    sourceTabs->setCurrentIndex(tableSessionIndex);
    QCoreApplication::processEvents();
    QVERIFY(source.styleSheet().isEmpty());
    QVERIFY(qApp->styleSheet().contains(QStringLiteral("QTabBar#sessionTabs")));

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
    QVERIFY(restored.styleSheet().isEmpty());
    QVERIFY(qApp->styleSheet().contains(QStringLiteral("QTabBar#sessionTabs")));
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
    QVERIFY(restored.findChild<QCheckBox*>(QStringLiteral("textIgnoreStrings"))->isChecked());
    QCOMPARE(restored.findChild<QLineEdit*>(QStringLiteral("basePathEdit"))->text(),
             QStringLiteral("C:/merge/base.txt"));
    QVERIFY(restored.findChild<QSpinBox*>(QStringLiteral("mergeLookahead")) == nullptr);
    QVERIFY(restored.findChild<QCheckBox*>(QStringLiteral("mergeIgnoreComments"))->isChecked());
    QCOMPARE(restored.findChild<QSpinBox*>(QStringLiteral("imageTolerance"))->value(), 17);
    QVERIFY(!restored.findChild<QCheckBox*>(
                QStringLiteral("archiveCompareTimestamps"))->isChecked());
    QCOMPARE(restored.findChild<QComboBox*>(QStringLiteral("tableDelimiter"))
                 ->currentIndex(),
             3);
    QVERIFY(restored.findChild<QCheckBox*>(QStringLiteral("tableIgnoreCase"))->isChecked());
    QVERIFY(restored.findChild<QCheckBox*>(
                QStringLiteral("executableDifferencesOnly"))->isChecked());
    QVERIFY(restored.findChild<QCheckBox*>(
                QStringLiteral("mediaDifferencesOnly"))->isChecked());
    QVERIFY(restored.findChild<QCheckBox*>(QStringLiteral("registryIgnoreCase"))->isChecked());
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
    QSettings settings = settingsstore::open();
    settings.clear();
    settings.sync();
}

void WindowTests::sessionCrudLock()
{
    QSettings settings = settingsstore::open();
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
    auto* navigation = qobject_cast<HomePageWidget*>(stack->currentWidget());
    QVERIFY(navigation != 0);
    QCOMPARE(navigation->property("savedSessionCount").toInt(), 1);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSessionSearch")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeRenameSelectedSession")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeLockSelectedSession")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeDeleteSelectedSession")) != 0);
    navigation->setProperty("sessionSearchText", QString::fromUtf8("不存在"));
    QTRY_COMPARE(navigation->property("savedSessionCount").toInt(), 0);
    navigation->setProperty("sessionSearchText", QString::fromUtf8("文本"));
    QTRY_COMPARE(navigation->property("savedSessionCount").toInt(), 1);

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
    TextComparePage* restoredTextPage = qobject_cast<TextComparePage*>(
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
    QVERIFY(titleBar != 0 && titleBar->isVisible() && titleBar->height() == 42);
    QVERIFY(menuBar != 0);
    QVERIFY(binaryBar != 0 && binaryBar->isVisible());

    QVERIFY(window.findChild<QFrame*>(QStringLiteral("legendFrame")) != 0);
    QVERIFY(window.findChild<QFrame*>(QStringLiteral("legendFrame"))->maximumHeight() <= 22);
    QVERIFY(!window.findChild<QFrame*>(QStringLiteral("legendFrame"))->isVisible());
    QVERIFY2(tabs->tabRect(0).width() >= QFontMetrics(tabs->font()).horizontalAdvance(tabs->tabText(0)) + 28,
             "active session tab should reserve generous horizontal padding so first glyph is never clipped");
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
    QCOMPARE(window.findChildren<QLabel*>(QStringLiteral("sideBadge")).size(), 1);
    QCOMPARE(window.findChildren<QLabel*>(QStringLiteral("sideBadgeRight")).size(), 1);
    QVERIFY(window.styleSheet().isEmpty());
    const QString appQss = qApp->styleSheet();
    QVERIFY(appQss.contains(QStringLiteral("QTabBar#sessionTabs")));
    QVERIFY(appQss.contains(QStringLiteral("QLabel#paneInfoLabel")));
    QVERIFY(appQss.contains(QStringLiteral("sectionToggle")));
    QVERIFY(appQss.contains(
        QStringLiteral("QLineEdit:hover:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QLineEdit:focus:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QLineEdit:disabled")));
    QVERIFY(appQss.lastIndexOf(QStringLiteral("QLineEdit:disabled"))
            > appQss.lastIndexOf(
                QStringLiteral("QLineEdit:focus:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QComboBox:hover:enabled, QSpinBox:hover:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QComboBox:focus:enabled, QSpinBox:focus:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QComboBox:disabled, QSpinBox:disabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QCheckBox:hover:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QCheckBox:focus:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QCheckBox:disabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QCheckBox::indicator:checked")));
    QVERIFY(appQss.contains(
        QStringLiteral(":/bfc_qss/check_white.svg")));
    QVERIFY(appQss.lastIndexOf(QStringLiteral("QCheckBox:disabled"))
            > appQss.lastIndexOf(
                QStringLiteral("QCheckBox:focus:enabled")));
    QVERIFY(appQss.lastIndexOf(
                QStringLiteral("QComboBox:disabled, QSpinBox:disabled"))
            > appQss.lastIndexOf(
                QStringLiteral("QComboBox:focus:enabled, QSpinBox:focus:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QWidget#mainTitleBar")));
    QVERIFY(appQss.contains(
        QStringLiteral("QAbstractButton[filterPill=\"true\"]:checked:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QWidget#sessionStatusBar QLabel[statusRole=\"true\"]")));
    QVERIFY(appQss.contains(
        QStringLiteral("QWidget QToolButton { min-height: 24px;")));
    QVERIFY(appQss.contains(
        QStringLiteral("QWidget QToolButton:hover:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QWidget QToolButton:pressed:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QWidget QToolButton:checked:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QWidget QToolButton:disabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QToolButton[sectionToggle=\"true\"]:pressed:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QToolButton[sectionToggle=\"true\"]:checked:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QToolButton[sectionToggle=\"true\"]:disabled")));
    QVERIFY(!appQss.startsWith(QStringLiteral("QToolButton {")));
    QVERIFY(!appQss.contains(QStringLiteral("}QToolButton {")));
    QVERIFY(appQss.lastIndexOf(
                QStringLiteral("QWidget QToolButton:disabled"))
            > appQss.lastIndexOf(
                QStringLiteral("QWidget QToolButton:checked:enabled")));
    QVERIFY(appQss.lastIndexOf(
                QStringLiteral("QToolButton[sectionToggle=\"true\"]:disabled"))
            > appQss.lastIndexOf(
                QStringLiteral("QToolButton[sectionToggle=\"true\"]:checked:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QPushButton#cancelButton:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QPushButton[primaryAction=\"true\"]:enabled")));
    QVERIFY(appQss.contains(
        QStringLiteral("QPushButton[primaryAction=\"true\"]:pressed:enabled")));
    QVERIFY(!appQss.contains(
        QStringLiteral("QPushButton#primaryButton:enabled")));
    QVERIFY(!appQss.contains(
        QStringLiteral("dialogPrimaryAction")));
    QVERIFY(appQss.contains(
        QStringLiteral("QPushButton[dangerAction=\"true\"]:pressed:enabled")));
    QVERIFY(appQss.lastIndexOf(QStringLiteral("QPushButton:disabled"))
            > appQss.lastIndexOf(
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
    QCOMPARE(binaryBar->findChild<QToolButton*>(QStringLiteral("binaryRulesButton")), nullptr);
    QCOMPARE(binaryBar->findChild<QToolButton*>(QStringLiteral("binaryFormatButton")), nullptr);
    QVERIFY(binaryBar->findChild<QToolButton*>(QStringLiteral("parameterToggle")) != 0);
    QVERIFY(binaryBar->findChild<QToolButton*>(QStringLiteral("binaryReloadButton")) != 0);
    QVERIFY(window.findChild<QAction*>(QStringLiteral("replaceAction")) != 0);
    QVERIFY(window.findChild<QAction*>(QStringLiteral("replaceAllAction")) != 0);
    QVERIFY(window.findChild<QStackedWidget*>(QStringLiteral("workflowStack")) != 0);

    const QString binaryLayoutCapturePath = qEnvironmentVariable(
        "COMPARE_BINARY_LAYOUT_CAPTURE");
    if (!binaryLayoutCapturePath.isEmpty()) {
        QTemporaryDir captureDir;
        QVERIFY(captureDir.isValid());
        const QString leftPath = captureDir.filePath(
            QStringLiteral("v36-binary-left.bin"));
        const QString rightPath = captureDir.filePath(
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

    bincompare::WorkflowSession savedSession;
    savedSession.sessionId = QStringLiteral("binary-daily-check");
    savedSession.workflowId = QStringLiteral("binary");
    savedSession.title = QStringLiteral("daily-check");
    savedSession.state.insert(QStringLiteral("binaryLeftPath"), savedLeftPath);
    savedSession.state.insert(QStringLiteral("binaryRightPath"), savedRightPath);
    savedSession.state.insert(QStringLiteral("binaryStartOffsetA"), QStringLiteral("4"));
    savedSession.state.insert(QStringLiteral("binaryStartOffsetB"), QStringLiteral("8"));
    savedSession.state.insert(QStringLiteral("binaryCompareLength"), QStringLiteral("128"));
    savedSession.state.insert(QStringLiteral("binaryLineBytes"), QStringLiteral("16"));
    savedSession.state.insert(QStringLiteral("binaryBlockSizeMb"), QStringLiteral("64"));
    savedSession.state.insert(QStringLiteral("maxDifferences"), QStringLiteral("2000"));
    savedSession.state.insert(QStringLiteral("showAllDifferences"), false);
    savedSession.state.insert(QStringLiteral("stopAtMaxDifferences"), false);
    savedSession.state.insert(QStringLiteral("binaryBookmarks"), QJsonArray{QStringLiteral("16")});
    const QString savedSessionPath = homeSessionDirectory.filePath(
        QStringLiteral("daily-check.bfcsession"));
    QString sessionError;
    QVERIFY2(bincompare::saveWorkflowSession(savedSessionPath,
                                             savedSession,
                                             &sessionError),
             qPrintable(sessionError));
    {
        QSettings settings = settingsstore::open();
        settings.setValue(QStringLiteral("home/savedSessionPaths"),
                          QStringList(savedSessionPath));
        settings.sync();
        QJsonObject autoState;
        autoState.insert(QStringLiteral("binaryLeftPath"), autoLeftPath);
        autoState.insert(QStringLiteral("binaryRightPath"), autoRightPath);
        autoState.insert(QStringLiteral("binaryStartOffsetA"), QStringLiteral("0"));
        autoState.insert(QStringLiteral("binaryStartOffsetB"), QStringLiteral("0"));
        autoState.insert(QStringLiteral("binaryCompareLength"), QStringLiteral("0"));
        autoState.insert(QStringLiteral("binaryLineBytes"), QStringLiteral("16"));
        autoState.insert(QStringLiteral("binaryBlockSizeMb"), QStringLiteral("64"));
        autoState.insert(QStringLiteral("maxDifferences"), QStringLiteral("2000"));
        autoState.insert(QStringLiteral("showAllDifferences"), false);
        autoState.insert(QStringLiteral("stopAtMaxDifferences"), false);
        autoState.insert(QStringLiteral("binaryBookmarks"), QJsonArray());
        settingsstore::AutoSessionRecord autoRec;
        autoRec.workflowId = QStringLiteral("binary");
        autoRec.title = QString::fromUtf8("上次二进制比较");
        autoRec.state = autoState;
        settingsstore::removeCachedKey(QStringLiteral("home/autoSession"), false);
        settingsstore::writeAutoSessionRecord(autoRec);
    }

    CompareWindow window;
    window.show();

    auto* navigation = window.findChild<HomePageWidget*>(
        QStringLiteral("workbenchPage"));
    QVERIFY(navigation != 0);
    QStackedWidget* stack = window.findChild<QStackedWidget*>(
        QStringLiteral("workflowStack"));
    QWidget* workbench = window.findChild<QWidget*>(QStringLiteral("workbenchPage"));
    QVERIFY(stack != 0);
    QVERIFY(workbench != 0);
    QCOMPARE(stack->currentWidget(), workbench);
    QCOMPARE(navigation->property("workflowCount").toInt(), 12);
    QCOMPARE(navigation->property("workflowIds").toString(),
             QStringLiteral(
                 "binary,folder,foldersync,text,merge,foldermerge,image,archive,table,executable,media,registry"));
    QCOMPARE(navigation->property("versionText").toString(),
             QStringLiteral(BINARY_FILE_COMPARER_VERSION)
                 + QString::fromUtf8(" · 会话主页"));
    QCOMPARE(navigation->property("savedSessionCount").toInt(), 1);
    QCOMPARE(navigation->property("autoSavedSessionCount").toInt(), 1);
    QVERIFY(navigation->property("darkMode").isValid());
    {
        const apptheme::Tokens expectedTk = apptheme::tokens(window.isDarkTheme());
        const QColor homeCanvas = navigation->property("bgCanvas").value<QColor>();
        const QColor homeCard = navigation->property("bgCard").value<QColor>();
        const QColor homeRail = navigation->property("bgRail").value<QColor>();
        const QColor homeBorder = navigation->property("borderHairline").value<QColor>();
        const QColor homeText = navigation->property("textPrimary").value<QColor>();
        QCOMPARE(homeCanvas, expectedTk.canvas);
        QCOMPARE(homeCard, expectedTk.surface);
        QCOMPARE(homeRail, expectedTk.sidebar);
        QCOMPARE(homeText, expectedTk.textPrimary);
        QVERIFY(homeBorder.isValid() && homeBorder.alpha() > 0 && homeBorder.alpha() < 255);
        QCOMPARE(homeBorder.alpha(), expectedTk.border.alpha());
    }
    // v9.4.0 BC5 restraint: Home page must not duplicate titlebar theme switcher, brand icon, or Ctrl+K button
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("themeModeSwitcher")) == 0);
    QVERIFY(navigation->findChild<QLabel*>(QStringLiteral("brandIcon")) == 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeDropQuickStartButton")) == 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSessionDetailDock")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSessionRail")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeStartList")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homePrimaryArea")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homePrimaryActions")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeDropHint")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSavedSessionsEmpty")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeAutoSavedSessionsEmpty")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSelectedSessionTitle")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSelectedLeftPath")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSelectedRightPath")) != 0);
    auto* openSelectedSession = navigation->findChild<QPushButton*>(
        QStringLiteral("homeOpenSelectedSession"));
    auto* editSelectedSession = navigation->findChild<QPushButton*>(
        QStringLiteral("homeEditSelectedSession"));
    QVERIFY(openSelectedSession != 0);
    QVERIFY(editSelectedSession != 0);
    QVERIFY(openSelectedSession->isEnabled());
    QVERIFY(openSelectedSession->property("primaryAction").toBool());
    QVERIFY(!editSelectedSession->isEnabled());
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSavedSessionsList")) != 0);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeAutoSavedSessionsList")) != 0);
    auto* binaryCard = navigation->findChild<QAbstractButton*>(
        QStringLiteral("homePrimaryAction_binary"));
    auto* folderCard = navigation->findChild<QAbstractButton*>(
        QStringLiteral("homePrimaryAction_folder"));
    auto* textPrimaryAction = navigation->findChild<QAbstractButton*>(
        QStringLiteral("homePrimaryAction_text"));
    auto* imageCard = navigation->findChild<QAbstractButton*>(
        QStringLiteral("workflowCard_image"));
    auto* savedSessionButton = navigation->findChild<QAbstractButton*>(
        QStringLiteral("homeSavedSession_0"));
    auto* autoSessionButton = navigation->findChild<QAbstractButton*>(
        QStringLiteral("homeAutoSavedSession_0"));
    QVERIFY(binaryCard != 0);
    QVERIFY(folderCard != 0);
    QVERIFY(textPrimaryAction != 0);
    QVERIFY(imageCard != 0);
    QVERIFY(savedSessionButton != 0);
    QVERIFY(autoSessionButton != 0);
    QVERIFY((binaryCard->focusPolicy() & Qt::TabFocus) != 0);
    QVERIFY((folderCard->focusPolicy() & Qt::TabFocus) != 0);
    QVERIFY((textPrimaryAction->focusPolicy() & Qt::TabFocus) != 0);
    QVERIFY((imageCard->focusPolicy() & Qt::TabFocus) != 0);
    QVERIFY((savedSessionButton->focusPolicy() & Qt::TabFocus) != 0);
    QVERIFY((autoSessionButton->focusPolicy() & Qt::TabFocus) != 0);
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

    QSignalSpy workflowSpy(navigation, &HomePageWidget::workflowActivated);
    binaryCard->setFocus();
    QTRY_VERIFY(binaryCard->hasFocus());
    const QString keyboardCapturePath = qEnvironmentVariable("COMPARE_KEYBOARD_CAPTURE");
    if (!keyboardCapturePath.isEmpty()) {
        QCoreApplication::processEvents();
        QVERIFY(window.grab().save(keyboardCapturePath));
    }
    QTest::keyClick(binaryCard, Qt::Key_Return);
    QCOMPARE(workflowSpy.count(), 1);
    QCOMPARE(workflowSpy.first().first().toString(), QStringLiteral("binary"));
    window.showWorkbench();
    folderCard->setFocus();
    QTRY_VERIFY(folderCard->hasFocus());
    QTest::keyClick(folderCard, Qt::Key_Space);
    QCOMPARE(workflowSpy.count(), 2);
    QCOMPARE(workflowSpy.at(1).first().toString(), QStringLiteral("folder"));
    window.showWorkbench();

    savedSessionButton = navigation->findChild<QAbstractButton*>(
        QStringLiteral("homeSavedSession_0"));
    QVERIFY(savedSessionButton != 0);
    savedSessionButton->setFocus();
    QTRY_VERIFY(savedSessionButton->hasFocus());
    QTest::keyClick(savedSessionButton, Qt::Key_Space);
    QCOMPARE(stack->currentWidget(), workbench);
    QCOMPARE(navigation->property("selectedSessionGroup").toString(),
             QStringLiteral("saved"));
    QCOMPARE(navigation->property("selectedSessionIndex").toInt(), 0);
    QVERIFY(editSelectedSession->isEnabled());
    auto* leftPathLbl = navigation->findChild<QLabel*>(QStringLiteral("homeSelectedLeftPath"));
    QVERIFY(leftPathLbl != nullptr);
    QCOMPARE(leftPathLbl->toolTip(),
             QString::fromUtf8("左：") + QDir::toNativeSeparators(savedLeftPath));
    QVERIFY(leftPathLbl->text().startsWith(QString::fromUtf8("左：")));
    const QString migrationCaptureDirectory = qEnvironmentVariable(
        "BFC_V360_CAPTURE_DIR");
    if (!migrationCaptureDirectory.isEmpty()) {
        QVERIFY(QDir().mkpath(migrationCaptureDirectory));
        window.resize(1200, 720);
        QCoreApplication::processEvents();
        QVERIFY(window.grab().save(QDir(migrationCaptureDirectory).filePath(
            QStringLiteral("home_saved_session_selected.png"))));
    }
    // Pressing Return on focused saved session opens it directly (v6.5.0-1)
    savedSessionButton = navigation->findChild<QAbstractButton*>(
        QStringLiteral("homeSavedSession_0"));
    QVERIFY(savedSessionButton != 0);
    savedSessionButton->setFocus();
    QTest::keyClick(savedSessionButton, Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(stack->currentWidget() != workbench, 3000);
    if (QWidget* enterBinaryPage = stack->currentWidget()) {
        if (QAction* binStart = enterBinaryPage->findChild<QAction*>(QStringLiteral("binaryStartAction"))) {
            QTRY_VERIFY_WITH_TIMEOUT(binStart->isEnabled(), 5000);
        }
    }
    window.showWorkbench();
    // v7.3.0-3 keyboard flow: Ctrl+F focuses search, Esc clears, Enter opens selected session
    auto* searchField = navigation->findChild<QLineEdit*>(QStringLiteral("homeSessionSearch"));
    QVERIFY(searchField != 0);
    binaryCard->setFocus();
    QTRY_VERIFY(binaryCard->hasFocus());
    QTest::keyClick(binaryCard, Qt::Key_F, Qt::ControlModifier);
    QTRY_VERIFY(searchField->hasFocus());
    navigation->setProperty("sessionSearchText", QStringLiteral("__nomatch__"));
    QTRY_COMPARE(navigation->property("savedSessionCount").toInt(), 0);
    QTest::keyClick(searchField, Qt::Key_Escape);
    QTRY_COMPARE(navigation->property("sessionSearchText").toString(), QString());
    QTRY_COMPARE(navigation->property("savedSessionCount").toInt(), 1);
    navigation->selectHomeSession(QStringLiteral("saved"), 0);
    QTest::keyClick(searchField, Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(stack->currentWidget() != workbench, 3000);
    if (QWidget* kbBinaryPage = stack->currentWidget()) {
        if (QAction* binStart = kbBinaryPage->findChild<QAction*>(QStringLiteral("binaryStartAction"))) {
            QTRY_VERIFY_WITH_TIMEOUT(binStart->isEnabled(), 5000);
        }
    }
    window.showWorkbench();
    // Search filtering rebuilds row widgets; re-fetch homeSavedSession_0.
    savedSessionButton = navigation->findChild<QAbstractButton*>(QStringLiteral("homeSavedSession_0"));
    QVERIFY(savedSessionButton != 0);
    savedSessionButton->setFocus();
    QTRY_VERIFY(savedSessionButton->hasFocus());
    QTest::keyClick(savedSessionButton, Qt::Key_Space);
    openSelectedSession->click();
    QWidget* binaryPage = stack->currentWidget();
    QVERIFY(binaryPage != 0);
    QCOMPARE(binaryPage->objectName(), QStringLiteral("binaryWorkflowPage"));
    auto* header = dynamic_cast<workflowux::CompareShellHeader*>(
        binaryPage->findChild<QWidget*>(QStringLiteral("sessionHeader")));
    QVERIFY(header);
    QWidget* commands = header->findChild<QWidget*>(QStringLiteral("sessionCommandRow"));
    QWidget* paths = header->findChild<QWidget*>(QStringLiteral("sessionPathBar"));
    QVERIFY(commands && paths);
    QCOMPARE(commands->parentWidget(), header);
    QCOMPARE(paths->parentWidget(), header);
    QVERIFY(paths->isAncestorOf(binaryPage->findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))));
    QVERIFY(paths->isAncestorOf(binaryPage->findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))));
    QCOMPARE(stack->currentWidget(), binaryPage);
    QCOMPARE(binaryPage->findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->text(),
             savedLeftPath);
    QCOMPARE(binaryPage->findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->text(),
             savedRightPath);
    if (QAction* binStart = binaryPage->findChild<QAction*>(QStringLiteral("binaryStartAction"))) {
        QTRY_VERIFY_WITH_TIMEOUT(binStart->isEnabled(), 5000);
    }
    window.showWorkbench();
    editSelectedSession->click();
    QWidget* editBinaryPage = stack->currentWidget();
    QVERIFY(editBinaryPage != 0);
    QCOMPARE(editBinaryPage->objectName(), QStringLiteral("binaryWorkflowPage"));
    QCOMPARE(editBinaryPage->findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->text(),
             savedLeftPath);
    QCOMPARE(editBinaryPage->findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->text(),
             savedRightPath);
    QVERIFY(editBinaryPage->findChild<QLineEdit*>(QStringLiteral("maxDifferences")) == nullptr);
    QCOMPARE(editBinaryPage->findChild<QLineEdit*>(QStringLiteral("binaryLineBytes"))->text(),
             QStringLiteral("16"));
    if (!migrationCaptureDirectory.isEmpty()) {
        QCoreApplication::processEvents();
        QVERIFY(window.grab().save(QDir(migrationCaptureDirectory).filePath(
            QStringLiteral("saved_session_edit.png"))));
    }
    window.showWorkbench();

    window.setThemeMode(QStringLiteral("light"));
    QVERIFY(!window.isDarkTheme());
    QVERIFY(window.styleSheet().isEmpty());
    const apptheme::Tokens lightTk = apptheme::tokens(false);
    const QString lightQss = qApp->styleSheet();
    QVERIFY(lightQss.contains(lightTk.canvas.name(), Qt::CaseInsensitive));
    QVERIFY(lightQss.contains(lightTk.accent.name(), Qt::CaseInsensitive));
    QVERIFY(lightQss.contains(
        QStringLiteral("QCheckBox::indicator:checked")));
    QVERIFY(lightQss.contains(
        QStringLiteral(":/bfc_qss/check_white.svg")));
    QVERIFY(lightQss.contains(
        QStringLiteral("QWidget QToolButton { min-height: 24px;")));
    QVERIFY(!lightQss.startsWith(QStringLiteral("QToolButton {")));
    QVERIFY(!lightQss.contains(QStringLiteral("}QToolButton {")));
    QVERIFY(lightQss.contains(
        QStringLiteral("QAbstractItemView { background: ") + lightTk.surface.name(), Qt::CaseInsensitive));
    QVERIFY(lightQss.contains(
        QStringLiteral("QHeaderView::section { background: ") + lightTk.surface.name(), Qt::CaseInsensitive));
    QVERIFY(lightQss.contains(
        QStringLiteral("QComboBox QAbstractItemView { background: ") + lightTk.elevated.name(), Qt::CaseInsensitive));
    QVERIFY(lightQss.contains(QStringLiteral("QScrollBar:vertical")));

    window.setThemeMode(QStringLiteral("dark"));
    QVERIFY(window.isDarkTheme());
    QVERIFY(window.styleSheet().isEmpty());
    const apptheme::Tokens darkTk = apptheme::tokens(true);
    QVERIFY(qApp->styleSheet().contains(darkTk.canvas.name(), Qt::CaseInsensitive));
    QVERIFY(qApp->styleSheet().contains(darkTk.accent.name(), Qt::CaseInsensitive));
    QCOMPARE(navigation->property("darkMode").toBool(), true);

    window.setThemeMode(QStringLiteral("system"));
    QSettings settings = settingsstore::open();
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
    QVERIFY(!closeConfirmed);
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
    auto* original = qobject_cast<FolderComparePage*>(stack->currentWidget());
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
    auto* current = qobject_cast<FolderComparePage*>(stack->currentWidget());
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
    auto* replacement = qobject_cast<FolderComparePage*>(stack->currentWidget());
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
        QVERIFY(titleBar != 0 && titleBar->isVisible() && titleBar->height() == 42);
        QStatusBar* globalStatusBar = window.findChild<QStatusBar*>();
        QVERIFY(globalStatusBar != 0);
        QVERIFY(!globalStatusBar->isVisible());
        QWidget* cmdBar = page->findChild<QWidget*>(QStringLiteral("sessionCommandRow"));
        QVERIFY(cmdBar != 0);
        int primaryActions = 0;
        int dangerActions = 0;
        for (QAbstractButton* button : cmdBar->findChildren<QAbstractButton*>()) {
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
    QVERIFY(stopAtMax == nullptr);
    QVERIFY(binaryBar->height() <= 42);
    QVERIFY(ruleFrame->height() <= 42);
    QVERIFY(!parameterFrame->isVisible());
    QVERIFY(parameterSummary->text().contains(QString::fromUtf8("全文件")));
    QVERIFY(!parameterSummary->text().contains(QString::fromUtf8("64 MB")));
    QVERIFY(!parameterSummary->text().contains(QString::fromUtf8("上限 2000")));
    QVERIFY(window.findChild<HexViewWidget*>(QStringLiteral("leftHexView"))->height() >= 220);
    parameterToggle->click();
    QCoreApplication::processEvents();
    QVERIFY(parameterFrame->isVisible());
    QVERIFY(ruleFrame->height() <= 42);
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
    QMenu* newSessionMenu = window.findChild<QMenu*>(
        QStringLiteral("newSessionMenu"));
    QVERIFY(newSessionMenu != 0);
    QVERIFY(sessionMenu->actions().contains(newSessionMenu->menuAction()));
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
    QVERIFY(status->text().contains(QString::fromUtf8("差异：")));
    QCOMPARE(leftHex->logicalFileSize(), static_cast<quint64>(8));
    QCOMPARE(rightHex->logicalFileSize(), static_cast<quint64>(8));
}


void WindowTests::fluentExperience()
{
    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    QCoreApplication::processEvents();

    // 1. Fluent 2.0 QSS tokens: single-layer global QSS (CompareWindow itself stays empty)
    QVERIFY(window.styleSheet().isEmpty());
    const QString qss = qApp->styleSheet();
    QVERIFY(qss.contains(QStringLiteral("QScrollBar::handle:vertical:hover")));
    QVERIFY(qss.contains(QStringLiteral("min-height: 22px; max-height: 22px; border-radius: 11px;")));
    QVERIFY(qss.contains(QStringLiteral("QFrame#textFindBar, QFrame#hexSearchBar")));

    // 2. DropOverlay & ToastWidget exist
    QWidget* dropOverlay = window.findChild<QWidget*>(QStringLiteral("compareDropOverlay"));
    QFrame* toast = window.findChild<QFrame*>(QStringLiteral("compareToast"));
    QPushButton* toastUndo = window.findChild<QPushButton*>(QStringLiteral("compareToastAction"));
    QVERIFY(dropOverlay != nullptr);
    QVERIFY(toast != nullptr);
    QVERIFY(toastUndo != nullptr);
    QVERIFY(toast->graphicsEffect() != nullptr);

    // 3. Path history action installed on workflow path fields
    window.launchWorkflow(QStringLiteral("binary"));
    QCoreApplication::processEvents();
    QLineEdit* leftPath = window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    QVERIFY(leftPath != nullptr);
    QVERIFY(leftPath->findChild<QAction*>(QStringLiteral("pathHistoryAction")) != nullptr);

    // 4. Closing a tab shows undoable Toast; clicking Undo reopens the tab
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != nullptr && tabs->count() == 1);
    emit tabs->tabCloseRequested(0);
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), 0);
    QVERIFY(toast->isVisible());
    QVERIFY(toastUndo->isVisible());
    toastUndo->click();
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), 1);
    QVERIFY(!toast->isVisible());

    // 5. SettingsDialog smooth scrolling toggle persists via apptheme::smoothScrolling()
    const bool prevSmooth = apptheme::smoothScrolling();
    apptheme::setSmoothScrolling(!prevSmooth);
    QCOMPARE(apptheme::smoothScrolling(), !prevSmooth);
    apptheme::setSmoothScrolling(prevSmooth);
    QCOMPARE(apptheme::smoothScrolling(), prevSmooth);
}

void WindowTests::sessionTreeGroupingAndPinning()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftA = dir.filePath(QStringLiteral("a1.txt"));
    const QString rightA = dir.filePath(QStringLiteral("a2.txt"));
    const QString leftB = dir.filePath(QStringLiteral("b1.txt"));
    const QString rightB = dir.filePath(QStringLiteral("b2.txt"));
    for (const QString& p : {leftA, rightA, leftB, rightB}) {
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("hello\n");
    }

    // Create 3 real .bfcsession files via production CompareWindow::saveCurrentSessionFile.
    QString saveErr;
    CompareWindow saver;
    auto saveRealSession = [&](const QString& fileName, const QString& l, const QString& r) -> QString {
        saver.launchWorkflow(QStringLiteral("text"));
        QComboBox* lp = saver.findChild<QComboBox*>(QStringLiteral("textLeftPath"));
        QComboBox* rp = saver.findChild<QComboBox*>(QStringLiteral("textRightPath"));
        Q_ASSERT(lp && rp);
        lp->setCurrentText(l);
        rp->setCurrentText(r);
        const QString path = QDir::toNativeSeparators(dir.filePath(fileName));
        const bool ok = saver.saveCurrentSessionFile(path, true, &saveErr);
        Q_ASSERT(ok);
        return path;
    };

    const QString s1 = saveRealSession(QStringLiteral("s1.bfcsession"), leftA, rightA);
    const QString s2 = saveRealSession(QStringLiteral("s2.bfcsession"), leftB, rightB);
    const QString s3 = saveRealSession(QStringLiteral("s3.bfcsession"), leftA, rightB);
    settingsstore::writeSavedSessionPaths({s1, s2, s3});

    CompareWindow window;
    window.resize(1280, 760);
    window.show();
    QCoreApplication::processEvents();

    window.setHomeSessionFolder(0, QStringLiteral(" 项目\\后端 / API "));
    window.setHomeSessionFolder(1, QStringLiteral("项目/前端"));
    window.setHomeSessionFolder(2, QStringLiteral("个人"));
    window.togglePinHomeSession(1);
    QCoreApplication::processEvents();

    const QVariantList entries = window.savedSessionEntries();
    QCOMPARE(entries.size(), 3);
    QCOMPARE(entries.at(0).toMap().value(QStringLiteral("folder")).toString(),
             QStringLiteral("项目/后端/API"));
    QCOMPARE(entries.at(0).toMap().value(QStringLiteral("pinned")).toBool(), false);
    QCOMPARE(entries.at(1).toMap().value(QStringLiteral("folder")).toString(),
             QStringLiteral("项目/前端"));
    QCOMPARE(entries.at(1).toMap().value(QStringLiteral("pinned")).toBool(), true);

    auto* navigation = window.findChild<HomePageWidget*>(QStringLiteral("workbenchPage"));
    QVERIFY(navigation != nullptr);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSessionFolderNode_项目")) != nullptr);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSessionFolderNode_项目/后端")) != nullptr);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSessionFolderNode_项目/后端/API")) != nullptr);
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSessionPinButton")) != nullptr);

    // v7.1.0-3: Windows session folder/pin key normalization across separator/case/dot variants
    const QString s1Variant = QDir::toNativeSeparators(s1).replace(QStringLiteral("\\s1.bfcsession"),
                                                                   QStringLiteral("\\.\\s1.bfcsession")).toUpper();
    const QString s2Variant = QString(s2).replace(QLatin1Char('\\'), QLatin1Char('/')).toLower();
    QCOMPARE(settingsstore::readSavedSessionFolder(s1Variant), QStringLiteral("项目/后端/API"));
    QCOMPARE(settingsstore::readSavedSessionPinned(s2Variant), true);

    // v7.7.1 P2: Pre-v7.1.0 unnormalized raw-path SHA-1 legacy keys are retired; only canonical keys apply
    const QString canonicalPath = QStringLiteral("C:\\CanonicalDir\\MySession.bfcsession");
    const QByteArray rawOnlyHash = QCryptographicHash::hash(canonicalPath.toUtf8(), QCryptographicHash::Sha1).toHex();
    {
        QSettings raw = settingsstore::open();
        raw.setValue(QString::fromLatin1(settingsstore::kSavedSessionFoldersPrefix) + QString::fromLatin1(rawOnlyHash),
                     QStringLiteral("旧分类/子组"));
        raw.setValue(QString::fromLatin1(settingsstore::kSavedSessionPinnedPrefix) + QString::fromLatin1(rawOnlyHash),
                     true);
        raw.sync();
    }
    QCOMPARE(settingsstore::readSavedSessionFolder(canonicalPath), QString());
    QCOMPARE(settingsstore::readSavedSessionPinned(canonicalPath), false);
    settingsstore::writeSavedSessionFolder(canonicalPath, QStringLiteral("新分类"));
    settingsstore::writeSavedSessionPinned(canonicalPath, true);
    QCOMPARE(settingsstore::readSavedSessionFolder(canonicalPath), QStringLiteral("新分类"));
    QCOMPARE(settingsstore::readSavedSessionPinned(canonicalPath), true);

    // Batch open all sessions under "项目" (should open s1 + s2, skipping "个人").
    const int opened = window.openHomeSessionFolder(QStringLiteral("项目"));
    QCOMPARE(opened, 2);
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != nullptr);
    QCOMPARE(tabs->count(), 2);

    // v9.2.0 Batch 3: empty nested folder creation, drag-move subtree & rule inheritance on open
    window.showWorkbench();
    QCoreApplication::processEvents();
    QString folderErr;
    QVERIFY(window.createHomeSessionFolder(QStringLiteral("项目/空目录/子目录"), &folderErr));
    QCoreApplication::processEvents();
    QVERIFY(navigation->findChild<QWidget*>(QStringLiteral("homeSessionFolderNode_项目/空目录/子目录")) != nullptr);

    sessionfoldertree::FolderRuleConfig parentRules;
    parentRules.excludePatterns = QStringLiteral("*.tmp;*.bak");
    parentRules.ignoreWhitespace = true;
    sessionfoldertree::writeOwnFolderRules(QStringLiteral("项目"), parentRules);
    sessionfoldertree::FolderRuleConfig childRules;
    childRules.includePatterns = QStringLiteral("*.txt");
    sessionfoldertree::writeOwnFolderRules(QStringLiteral("项目/后端"), childRules);

    const QString folderSessPath = dir.filePath(QStringLiteral("inherited-folder.bfcsession"));
    bincompare::WorkflowSession folderSess;
    folderSess.sessionId = QStringLiteral("inh-folder-1");
    folderSess.workflowId = QStringLiteral("folder");
    folderSess.title = QStringLiteral("InheritedFolder");
    folderSess.state = QJsonObject{
        {QStringLiteral("folderLeftPath"), QString()},
        {QStringLiteral("folderRightPath"), QString()},
        {QStringLiteral("folderIncludePatterns"), QString()},
        {QStringLiteral("folderExcludePatterns"), QString()},
        {QStringLiteral("folderExactContent"), false},
        {QStringLiteral("folderCompareModifiedTime"), true},
        {QStringLiteral("folderModifiedTimeTolerance"), 2}
    };
    QVERIFY(bincompare::saveWorkflowSession(folderSessPath, folderSess, &folderErr));
    settingsstore::writeSavedSessionPaths({s1, s2, s3, folderSessPath});
    settingsstore::writeSavedSessionFolder(folderSessPath, QStringLiteral("项目/后端/API"));

    QVERIFY(window.loadSessionFile(folderSessPath, &folderErr));
    QCoreApplication::processEvents();
    QLineEdit* incEdit = window.findChild<QLineEdit*>(QStringLiteral("folderIncludePatterns"));
    QLineEdit* excEdit = window.findChild<QLineEdit*>(QStringLiteral("folderExcludePatterns"));
    QVERIFY(incEdit != nullptr && excEdit != nullptr);
    QCOMPARE(incEdit->text(), QStringLiteral("*.txt"));
    QCOMPARE(excEdit->text(), QStringLiteral("*.tmp;*.bak"));

    // Drag-reparent subtree "项目/后端" under "个人" and verify cycle rejection
    QVERIFY(!window.moveHomeSessionFolder(QStringLiteral("项目"), QStringLiteral("项目/后端")));
    QVERIFY(window.moveHomeSessionFolder(QStringLiteral("项目/后端"), QStringLiteral("个人")));
    QCOMPARE(settingsstore::readSavedSessionFolder(folderSessPath), QStringLiteral("个人/后端/API"));
}

void WindowTests::splitViewAndUiSurfaceAudit()
{
    const auto restoreTheme = qScopeGuard([]() {
        apptheme::setMode(apptheme::Mode::System);
    });

    CompareWindow window;
    window.resize(1360, 820);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    // 1. Split view requires >= 2 sessions
    QVERIFY(!window.isSplitViewActive());
    QVERIFY(!window.toggleSplitSession());
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    QVERIFY(!window.toggleSplitSession());

    // 2. Open a second session and split side-by-side
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != nullptr);
    QCOMPARE(tabs->count(), 2);
    QVERIFY(window.toggleSplitSession(0));
    QCoreApplication::processEvents();
    QVERIFY(window.isSplitViewActive());

    QWidget* splitHost = window.findChild<QWidget*>(QStringLiteral("splitSecondaryHost"));
    QVERIFY(splitHost != nullptr && splitHost->isVisible());
    auto* promoteBtn = window.findChild<QToolButton*>(QStringLiteral("splitPromoteButton"));
    auto* closeSplitBtn = window.findChild<QToolButton*>(QStringLiteral("splitCloseButton"));
    QVERIFY(promoteBtn != nullptr && closeSplitBtn != nullptr);

    // Promoting secondary swaps active tab cleanly while keeping split open
    const int beforeActive = tabs->currentIndex();
    promoteBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(tabs->currentIndex() != beforeActive);
    QVERIFY(window.isSplitViewActive());

    // Closing split preserves both tabs
    closeSplitBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(!window.isSplitViewActive());
    QCOMPARE(tabs->count(), 2);

    // Re-split and verify Bug 6a: printActivePage targets focused secondary pane in split view
    window.launchWorkflow(QStringLiteral("table"));
    QCoreApplication::processEvents();
    QVERIFY(window.toggleSplitSession(0)); // primary=table, secondary=text
    QCoreApplication::processEvents();
    QVERIFY(window.isSplitViewActive());
    // Promote text so primary=text and secondary=table (whose printPreview updates its statusLabel without modal dialogs)
    promoteBtn->click();
    QCoreApplication::processEvents();
    QWidget* secHost = window.findChild<QWidget*>(QStringLiteral("splitSecondaryHost"));
    QVERIFY(secHost != nullptr);
    QLineEdit* secTableInput = nullptr;
    for (QLineEdit* ed : secHost->findChildren<QLineEdit*>()) {
        if (ed->isVisible() && ed->isEnabled()) {
            secTableInput = ed;
            break;
        }
    }
    QVERIFY(secTableInput != nullptr);
    QLabel* secStatus = nullptr;
    for (QLabel* lbl : secHost->findChildren<QLabel*>()) {
        if (lbl->property("statusRole").toBool()) {
            secStatus = lbl;
            break;
        }
    }
    QVERIFY(secStatus != nullptr);
    window.activateWindow();
    QApplication::setActiveWindow(&window);
    secTableInput->setFocus(Qt::OtherFocusReason);
    QCoreApplication::processEvents();
    QVERIFY(QApplication::focusWidget() == secTableInput);
    QVERIFY(QMetaObject::invokeMethod(&window, "printActivePage", Qt::DirectConnection, Q_ARG(bool, false)));
    QCoreApplication::processEvents();
    QVERIFY2(secStatus->text().contains(QString::fromUtf8("请先完成表格比较再进行打印预览")),
             qPrintable(secStatus->text()));

    // Verify showWorkbench() clears split safely
    window.showWorkbench();
    QCoreApplication::processEvents();
    QVERIFY(!window.isSplitViewActive());

    // 3. Automated full clickable UI surface traversal & bfctest::auditWidgetTree()
    const QString captureRoot = qEnvironmentVariable("BFC_UI_SURFACE_AUDIT_DIR");
    const bool capture = !captureRoot.isEmpty();
    if (capture) {
        QVERIFY(QDir().mkpath(captureRoot));
    }
    const auto saveShot = [&](const QString& name, QWidget* target) {
        if (!capture || !target) return;
        QCoreApplication::processEvents();
        QVERIFY2(target->grab().save(QDir(captureRoot).filePath(name + QStringLiteral(".png"))),
                 qPrintable(name));
    };

    const QStringList themes = {QStringLiteral("light"), QStringLiteral("dark")};
    const QStringList workflows = {
        QStringLiteral("text"), QStringLiteral("folder"), QStringLiteral("foldersync"),
        QStringLiteral("binary"), QStringLiteral("table"), QStringLiteral("image"),
        QStringLiteral("merge"), QStringLiteral("foldermerge"), QStringLiteral("archive"),
        QStringLiteral("executable"), QStringLiteral("media"), QStringLiteral("registry")
    };

    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);

    for (const QString& theme : themes) {
        window.setThemeMode(theme);
        window.showWorkbench();
        QCoreApplication::processEvents();
        QWidget* homeWidget = window.findChild<QWidget*>(QStringLiteral("workbenchPage"));
        QVERIFY(homeWidget != nullptr);
        const auto homeAudit = bfctest::auditWidgetTree(homeWidget);
        QVERIFY2(homeAudit.ok(), qPrintable(theme + QStringLiteral("/home: ") + homeAudit.summary()));
        saveShot(theme + QStringLiteral("_00_home"), &window);

        if (theme == QLatin1String("light")) {
            // Open every workflow page once and audit in light mode
            for (int wi = 0; wi < workflows.size(); ++wi) {
                const QString& wf = workflows.at(wi);
                window.launchWorkflow(wf);
                QCoreApplication::processEvents();
                QWidget* page = stack->currentWidget();
                QVERIFY(page != nullptr);
                const auto pageAudit = bfctest::auditWidgetTree(page);
                QVERIFY2(pageAudit.ok(), qPrintable(theme + QLatin1Char('/') + wf + QStringLiteral(": ") + pageAudit.summary()));
                saveShot(QStringLiteral("%1_%2_%3").arg(theme).arg(wi + 1, 2, 10, QLatin1Char('0')).arg(wf), &window);

                // Audit SessionRulesDialog tabs when present on core pages
                if (wf == QLatin1String("text") || wf == QLatin1String("folder")
                    || wf == QLatin1String("binary") || wf == QLatin1String("table")) {
                    if (auto* rulesDlg = page->findChild<SessionRulesDialog*>(wf + QStringLiteral("RulesDialog"))) {
                        rulesDlg->openRules();
                        QCoreApplication::processEvents();
                        if (auto* dlgStack = rulesDlg->findChild<QStackedWidget*>()) {
                            for (int ti = 0; ti < dlgStack->count(); ++ti) {
                                rulesDlg->setCurrentTab(ti);
                                QCoreApplication::processEvents();
                                const auto dlgAudit = bfctest::auditWidgetTree(rulesDlg);
                                QVERIFY2(dlgAudit.ok(), qPrintable(wf + QStringLiteral("/rules_tab") + QString::number(ti) + QStringLiteral(": ") + dlgAudit.summary()));
                                if (ti == 0) {
                                    saveShot(QStringLiteral("%1_rules_%2").arg(theme, wf), rulesDlg);
                                }
                            }
                        }
                        rulesDlg->reject();
                        QCoreApplication::processEvents();
                    }
                }
            }
            // Capture split view in light mode
            QVERIFY(window.toggleSplitSession(0));
            QCoreApplication::processEvents();
            QWidget* splitHostWidget = window.findChild<QWidget*>(QStringLiteral("sessionSplitView"));
            QVERIFY(splitHostWidget != nullptr);
            const auto splitAudit = bfctest::auditWidgetTree(splitHostWidget);
            QVERIFY2(splitAudit.ok(), qPrintable(QStringLiteral("light/split: ") + splitAudit.summary()));
            saveShot(QStringLiteral("light_split_view"), &window);
            window.toggleSplitSession();
            QCoreApplication::processEvents();
        } else {
            // In dark mode, audit key already-open pages + SettingsDialog (incl. Win11 Explorer card) + HelpDialog
            for (int ti = 0; ti < tabs->count(); ++ti) {
                tabs->setCurrentIndex(ti);
                QCoreApplication::processEvents();
                QWidget* page = stack->currentWidget();
                QVERIFY(page != nullptr);
                const auto pageAudit = bfctest::auditWidgetTree(page);
                QVERIFY2(pageAudit.ok(), qPrintable(QStringLiteral("dark/tab") + QString::number(ti) + QStringLiteral(": ") + pageAudit.summary()));
                if (ti == 0 || ti == 1 || ti == 3 || ti == 4 || ti == 5) {
                    saveShot(QStringLiteral("dark_tab_%1").arg(ti, 2, 10, QLatin1Char('0')), &window);
                }
            }
            QVERIFY(window.toggleSplitSession(0));
            QCoreApplication::processEvents();
            saveShot(QStringLiteral("dark_split_view"), &window);
            window.toggleSplitSession();
            QCoreApplication::processEvents();

            window.launchWorkflow(QStringLiteral("settings"));
            QCoreApplication::processEvents();
            if (auto* settingsDlg = window.findChild<QDialog*>(QStringLiteral("settingsDialog"))) {
                if (auto* nav = settingsDlg->findChild<QListWidget*>(QStringLiteral("settingsNav"))) {
                    for (int row = 0; row < nav->count(); ++row) {
                        nav->setCurrentRow(row);
                        QCoreApplication::processEvents();
                        const auto sAudit = bfctest::auditWidgetTree(settingsDlg);
                        QVERIFY2(sAudit.ok(), qPrintable(QStringLiteral("dark/settings_") + QString::number(row) + QStringLiteral(": ") + sAudit.summary()));
                        if (row == 0 || row == nav->count() - 1) {
                            saveShot(QStringLiteral("dark_settings_%1").arg(row), settingsDlg);
                        }
                    }
                }
                QVERIFY(settingsDlg->findChild<QPushButton*>(QStringLiteral("settingsExplorerWin11Btn")) != nullptr);
                settingsDlg->reject();
                QCoreApplication::processEvents();
            }
        }
    }
}

int main(int argc, char** argv)
{
    bfctest::BfcUiTestApp uiApp(argc, argv);
    if (!uiApp.isValid()) {
        return 1;
    }
    WindowTests tc;
    return bfctest::runShardedQTest(tc, argc, argv);
}
