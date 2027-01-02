#include "test_comparewindow.h"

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
    TextComparePage* textPage = qobject_cast<TextComparePage*>(page);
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
    auto* page = window.findChild<TextComparePage*>(QStringLiteral("textWorkflowPage"));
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
    // v6.6.0-1: Dropping 2 folders onto an open Text tab auto-switches to Folder Compare
    QVERIFY(sendDrop(neutral, {dir.path(), dir.path()}));
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != nullptr);
    QCOMPARE(stack->currentWidget()->objectName(), QStringLiteral("folderWorkflowPage"));
    if (auto* folderDlg = qobject_cast<FolderComparePage*>(stack->currentWidget())) {
        QTRY_VERIFY(!folderDlg->busy());
    }
    // Original text tab inputs remain untouched
    QCOMPARE(page->inputPath(false), a);
    QCOMPARE(page->inputPath(true), b);
    // Dropping 2 CSV files onto Folder Compare auto-switches to Table Compare
    const QString csvA = QDir::toNativeSeparators(dir.filePath(QStringLiteral("drop_a.csv")));
    const QString csvB = QDir::toNativeSeparators(dir.filePath(QStringLiteral("drop_b.csv")));
    QVERIFY(writeTestFile(csvA, "k,v\n1,a\n"));
    QVERIFY(writeTestFile(csvB, "k,v\n1,b\n"));
    QVERIFY(sendDrop(stack->currentWidget(), {csvA, csvB}));
    QCOMPARE(stack->currentWidget()->objectName(), QStringLiteral("tableWorkflowPage"));
    if (auto* tableDlg = qobject_cast<TableComparePage*>(stack->currentWidget())) {
        QTRY_VERIFY(!tableDlg->busy());
    }
    // Return to original text tab for remaining single-tab drop tests
    stack->setCurrentWidget(page);
    QCoreApplication::processEvents();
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
    TextComparePage* sourcePage = qobject_cast<TextComparePage*>(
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
    TextComparePage* restoredWorkspacePage = qobject_cast<TextComparePage*>(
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
    TextComparePage* restoredSessionPage = qobject_cast<TextComparePage*>(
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
    TextComparePage* legacyWorkspacePage = qobject_cast<TextComparePage*>(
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
    TextComparePage* legacySessionPage = qobject_cast<TextComparePage*>(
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
    TextComparePage* textPage = qobject_cast<TextComparePage*>(page);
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
    TextComparePage* firstPage = qobject_cast<TextComparePage*>(stack->currentWidget());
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
    QTRY_VERIFY_WITH_TIMEOUT(tabs->tabToolTip(0).contains(QStringLiteral("比较中")), 5000);
    QVERIFY(!tabs->tabText(0).contains(QStringLiteral("[比较中]")));

    window.launchWorkflow(QStringLiteral("text"));
    QVERIFY(stack->currentWidget() != firstPage);
    QCOMPARE(tabs->count(), 2);
    QTRY_VERIFY_WITH_TIMEOUT(!firstPage->isComparisonRunning(), 10000);
    QVERIFY(!status->text().contains(QStringLiteral("文本比较已取消")));
    QTRY_VERIFY_WITH_TIMEOUT(!tabs->tabToolTip(0).contains(QStringLiteral("比较中")), 5000);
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
    TextComparePage* firstPage = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(firstPage != 0);
    QPointer<TextComparePage> pageGuard(firstPage);
    QComboBox* left = firstPage->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* right = firstPage->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QLabel* status = firstPage->findChild<QLabel*>(QStringLiteral("textStatus"));
    QVERIFY(left != 0);
    QVERIFY(right != 0);
    QVERIFY(status != 0);
    left->setCurrentText(leftPath);
    right->setCurrentText(rightPath);
    QSignalSpy taskStates(firstPage, &TextComparePage::taskStateChanged);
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
    TextComparePage* page = qobject_cast<TextComparePage*>(stack->currentWidget());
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
    QTRY_VERIFY_WITH_TIMEOUT(tabs->tabToolTip(0).contains(QStringLiteral("比较中")), 5000);
    QVERIFY(!tabs->tabText(0).contains(QStringLiteral("[比较中]")));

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
    TextComparePage page(left, right);
    TextComparePage other(left, right);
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
    QSignalSpy states(&page, &TextComparePage::taskStateChanged);
    page.recompare();
    other.recompare();
    QVERIFY(page.isComparisonRunning() && other.isComparisonRunning());
    const auto firstId = page.activeTaskRequest();
    const auto foreignId = other.activeTaskRequest();
    QTRY_VERIFY_WITH_TIMEOUT(!page.isComparisonRunning() && !other.isComparisonRunning(), 5000);
    QVERIFY(status->text().contains(QStringLiteral("差异")));
    const QString otherDone = otherStatus->text();

    QVERIFY(writeTestFile(right, "first\n"));
    page.recompare();
    QVERIFY(page.isComparisonRunning());
    const auto id = page.activeTaskRequest();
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
        QVERIFY(QMetaObject::invokeMethod(&page, "handleTaskState", Qt::DirectConnection,
                                          Q_ARG(QString, late.taskId),
                                          Q_ARG(QString, late.sessionId),
                                          Q_ARG(quint64, late.generation),
                                          Q_ARG(comparetask::TaskState, State::Failed)));
        QVERIFY(QMetaObject::invokeMethod(&page, "handleTaskProgress", Qt::DirectConnection,
                                          Q_ARG(QString, late.taskId),
                                          Q_ARG(QString, late.sessionId),
                                          Q_ARG(quint64, late.generation),
                                          Q_ARG(textcompare::TextProgress, textcompare::TextProgress{})));
        QVERIFY(QMetaObject::invokeMethod(&page, "handleTaskResult", Qt::DirectConnection,
                                          Q_ARG(texttask::TextTaskResult, late)));
        QCOMPARE(status->text(), scanning);
        QCOMPARE(bar->value(), progress);
        QCOMPARE(states.count(), count);
    }
    QTRY_VERIFY_WITH_TIMEOUT(!page.isComparisonRunning(), 5000);
    const QString done = status->text();
    const int doneProgress = bar->value();
    QCOMPARE(page.taskState(), State::Completed);
    QCOMPARE(done, QStringLiteral("0 个差异段"));
    QVERIFY(QMetaObject::invokeMethod(&page, "handleTaskProgress", Qt::DirectConnection,
                                      Q_ARG(QString, id.taskId),
                                      Q_ARG(QString, id.sessionId),
                                      Q_ARG(quint64, id.generation),
                                      Q_ARG(textcompare::TextProgress, textcompare::TextProgress{})));
    QVERIFY(QMetaObject::invokeMethod(&page, "handleTaskState", Qt::DirectConnection,
                                      Q_ARG(QString, id.taskId),
                                      Q_ARG(QString, id.sessionId),
                                      Q_ARG(quint64, id.generation),
                                      Q_ARG(comparetask::TaskState, State::Running)));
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
    TextComparePage page(dir.path(), right);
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
    const bool isOffscreen = QGuiApplication::platformName() == QLatin1String("offscreen");
    QVERIFY2(isOffscreen ? (!available.isEmpty() && !client.isEmpty()) : available.contains(client),
             "Text client exceeds the visible working area");

    auto* page = window.findChild<TextComparePage*>(QStringLiteral("textWorkflowPage"));
    QVERIFY(page);
    auto* mainTitle = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
    QVERIFY(mainTitle && mainTitle->isVisible() && mainTitle->height() == 42);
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
    TextComparePage* page = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(page != 0);
    QComboBox* left = page->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* right = page->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QVERIFY(left != 0);
    QVERIFY(right != 0);

    left->setCurrentText(leftPath);
    right->setCurrentText(rightPath);
    qRegisterMetaType<comparetask::TaskState>();
    QSignalSpy taskStates(page, &TextComparePage::taskStateChanged);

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
    QVERIFY(page->isComparisonRunning());
    const quint64 generation = page->activeTaskRequest().generation;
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
    QCOMPARE(page->activeTaskRequest().generation, generation);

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
    TextComparePage* page = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(page);
    QPointer<TextComparePage> pageGuard(page);
    qRegisterMetaType<comparetask::TaskState>();
    QSignalSpy taskStates(page, &TextComparePage::taskStateChanged);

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
    QVERIFY(window.findChildren<TextComparePage*>().isEmpty());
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
    TextComparePage* page = qobject_cast<TextComparePage*>(stack->currentWidget());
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
    TextComparePage* page = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(page != 0);
    QComboBox* left = page->findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* right = page->findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QPushButton* cancel = page->findChild<QPushButton*>(QStringLiteral("textCancelButton"));
    QLabel* status = page->findChild<QLabel*>(QStringLiteral("textStatus"));
    QVERIFY(left != 0);
    QVERIFY(right != 0);
    QVERIFY(cancel != 0);
    QVERIFY(status != 0);
    QSignalSpy taskStates(page, &TextComparePage::taskStateChanged);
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
    TextComparePage* firstPage = qobject_cast<TextComparePage*>(stack->currentWidget());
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
    TextComparePage* secondPage = qobject_cast<TextComparePage*>(stack->currentWidget());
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
    auto* page = window.findChild<FolderComparePage*>();
    QVERIFY(page);
    auto* mainTitle = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
    QVERIFY(mainTitle && mainTitle->isVisible() && mainTitle->height() == 42);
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
    auto* page = window.findChild<FolderComparePage*>();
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
    QVERIFY(tabs->tabToolTip(tabs->currentIndex()).contains(QStringLiteral("比较中")));
    QVERIFY(!tabs->tabText(tabs->currentIndex()).contains(QStringLiteral("[比较中]")));
    QTRY_VERIFY(page->canRecompare());
    QVERIFY(status->text().contains(QStringLiteral("取消")) ||
            status->text().contains(QStringLiteral("完成")));
    page->recompare();
    QTRY_VERIFY(page->canRecompare());
    QVERIFY(status->text().contains(QStringLiteral("完成")));
    QCOMPARE(results->model()->rowCount(), 1);
    QVERIFY(!tabs->tabText(tabs->currentIndex()).contains(QStringLiteral("比较中")));
    results->selectRow(0);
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
    auto* contentBtn = page->findChild<QPushButton*>(QStringLiteral("folderContentCompareButton"));
    QVERIFY(contentBtn);
    if (!contentBtn->isChecked()) {
        contentBtn->click();
        QTRY_VERIFY(page->canRecompare());
    }
    const QString locked = left + QStringLiteral("/shared.txt");
    QVERIFY(writeTestFile(locked, "aa") && writeTestFile(right + QStringLiteral("/shared.txt"), "aa"));
    const HANDLE file = CreateFileW(QFileInfo(locked).filesystemAbsoluteFilePath().c_str(),
        GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    QVERIFY(file != INVALID_HANDLE_VALUE);
    auto release = qScopeGuard([&]() { CloseHandle(file); });
    page->recompare();
    QTRY_VERIFY(page->canRecompare());
    QVERIFY(status->text().contains(QStringLiteral("文件夹比较完成"))
            && status->text().contains(QStringLiteral("读取错误 1")));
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
    auto* page = window.findChild<FolderComparePage*>();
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

    auto* page = window.findChild<TableComparePage*>();
    QVERIFY(page);
    auto* mainTitle = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
    QVERIFY(mainTitle && mainTitle->isVisible() && mainTitle->height() == 42);
    auto* nestedMenus = page->findChild<QMenuBar*>();
    QVERIFY(!nestedMenus || !nestedMenus->isVisible());
    auto* classicMenus = window.centralWidget()->findChild<QMenuBar*>(
        QStringLiteral("sessionMenuBar"), Qt::FindDirectChildrenOnly);
    QVERIFY(classicMenus && !classicMenus->isVisible());
    auto* newSession = window.findChild<QAction*>(QStringLiteral("newSessionRootAction"));
    QVERIFY(newSession && classicMenus->actions().first()->menu()->actions().contains(newSession));

    auto* leftResults = page->findChild<QTableView*>(QStringLiteral("tableGridLeft"));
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
    for (const char* name : {"tableLeftPath", "tableRightPath", "tableGridLeft",
                             "tableGridRight", "tableStatus"}) {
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

    auto* page = window.findChild<TableComparePage*>();
    auto* leftView = page ? page->findChild<QTableView*>(QStringLiteral("tableGridLeft")) : nullptr;
    auto* rightView = page ? page->findChild<QTableView*>(QStringLiteral("tableGridRight")) : nullptr;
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

    // 4. Workspace save & restore roundtrips table options through TableComparePage state API.
    auto* keySpin = page->findChild<QSpinBox*>(QStringLiteral("tableKeyColumn"));
    auto* ignoreCase = page->findChild<QCheckBox*>(QStringLiteral("tableIgnoreCase"));
    QVERIFY(keySpin && ignoreCase);
    keySpin->setValue(0);
    ignoreCase->setChecked(true);
    QTRY_VERIFY_WITH_TIMEOUT(!page->busy(), 5000);
    const QString workspacePath = dir.filePath(QStringLiteral("table.bfcworkspace"));
    QString error;
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    CompareWindow restored;
    QVERIFY2(restored.loadWorkspaceFile(workspacePath, &error), qPrintable(error));
    auto* restoredPage = restored.findChild<TableComparePage*>();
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
        {"archive", "archiveLeftPath", "archiveRightPath", "archiveTreeView", "archiveTreeView", "archiveStatus"},
        {"executable", "executableLeftPath", "executableRightPath", "executableResults", "executableRightResults", "executableStatus"},
        {"media", "mediaLeftPath", "mediaRightPath", "mediaResults", "mediaRightResults", "mediaStatus"},
        {"registry", "registryLeftPath", "registryRightPath", "registryTreeView", "registryTreeView", "registryStatus"}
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
        QVERIFY2(mainTitle && mainTitle->isVisible() && mainTitle->height() == 42, spec.workflow);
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
    auto* imagePage = qobject_cast<ImageComparePage*>(stack->currentWidget());
    QVERIFY(imagePage);
    auto* imgLeft = imagePage->findChild<QWidget*>(QStringLiteral("imageLeftScroll"));
    auto* imgRight = imagePage->findChild<QWidget*>(QStringLiteral("imageRightScroll"));
    auto* imgStatus = imagePage->findChild<QLabel*>(QStringLiteral("imageStatus"));
    QVERIFY(imgLeft && imgRight && imgStatus);
    QVERIFY(sendDrop(imgLeft, {pngA}));
    QCOMPARE(imagePage->inputPath(false), pngA);
    QVERIFY(imagePage->inputPath(true).isEmpty());
    QVERIFY(!tabs->tabText(tabs->currentIndex()).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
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

    // 2. Registry: tree view drop, auto-compare, invalid dir reject.
    window.launchWorkflow(QStringLiteral("registry"));
    auto* regPage = qobject_cast<RegistryComparePage*>(stack->currentWidget());
    QVERIFY(regPage);
    auto* regTree = regPage->findChild<QWidget*>(QStringLiteral("registryTreeView"));
    auto* regStatus = regPage->findChild<QLabel*>(QStringLiteral("registryStatus"));
    QVERIFY(regTree && regStatus);
    QVERIFY(sendDrop(regTree, {regA}, QPoint(qMax(12, regTree->width() / 4), qMax(12, regTree->height() / 2))));
    QVERIFY(sendDrop(regTree, {regB}, QPoint(qMax(24, (regTree->width() * 3) / 4), qMax(12, regTree->height() / 2))));
    QTRY_VERIFY_WITH_TIMEOUT(!regPage->busy() && regStatus->text().contains(QStringLiteral("注册表比较完成")), 5000);
    QVERIFY(sendDrop(regTree, {dir.path()}));
    QVERIFY2(regStatus->text().contains(QStringLiteral("注册表导出文件")), qPrintable(regStatus->text()));
    QVERIFY(regPage->findChild<QSpinBox*>(QStringLiteral("registrySortMemory")) == nullptr);
    regPage->findChild<QCheckBox*>(QStringLiteral("registryIgnoreCase"))->setChecked(true);

    // 3. Archive, Executable, Media: single-side drop + directory reject + options.
    window.launchWorkflow(QStringLiteral("archive"));
    auto* archivePage = qobject_cast<ArchiveComparePage*>(stack->currentWidget());
    QVERIFY(archivePage);
    QVERIFY(sendDrop(archivePage->findChild<QWidget*>(QStringLiteral("archiveTreeView")), {dummyA}));
    QCOMPARE(archivePage->inputPath(false), dummyA);
    QVERIFY(sendDrop(archivePage->findChild<QWidget*>(QStringLiteral("archiveTreeView")), {dir.path()}));
    QVERIFY(archivePage->findChild<QLabel*>(QStringLiteral("archiveStatus"))->text().contains(QStringLiteral("ZIP")));
    archivePage->setInputPath(true, dummyB);
    archivePage->findChild<QCheckBox*>(QStringLiteral("archiveCompareTimestamps"))->setChecked(true);

    window.launchWorkflow(QStringLiteral("executable"));
    auto* execPage = qobject_cast<ExecutableComparePage*>(stack->currentWidget());
    QVERIFY(execPage);
    QVERIFY(sendDrop(execPage->findChild<QWidget*>(QStringLiteral("executableResults")), {dummyA}));
    QCOMPARE(execPage->inputPath(false), dummyA);
    QVERIFY(sendDrop(execPage->findChild<QWidget*>(QStringLiteral("executableResults")), {dir.path()}));
    QVERIFY(execPage->findChild<QLabel*>(QStringLiteral("executableStatus"))->text().contains(QStringLiteral("PE")));
    execPage->setInputPath(true, dummyB);
    execPage->findChild<QCheckBox*>(QStringLiteral("executableDifferencesOnly"))->setChecked(true);

    window.launchWorkflow(QStringLiteral("media"));
    auto* mediaPage = qobject_cast<MediaComparePage*>(stack->currentWidget());
    QVERIFY(mediaPage);
    QVERIFY(sendDrop(mediaPage->findChild<QWidget*>(QStringLiteral("mediaResults")), {dummyA}));
    QCOMPARE(mediaPage->inputPath(false), dummyA);
    QVERIFY(sendDrop(mediaPage->findChild<QWidget*>(QStringLiteral("mediaResults")), {dir.path()}));
    QVERIFY(mediaPage->findChild<QLabel*>(QStringLiteral("mediaStatus"))->text().contains(QStringLiteral("媒体")));
    mediaPage->setInputPath(true, dummyB);
    mediaPage->findChild<QCheckBox*>(QStringLiteral("mediaDifferencesOnly"))->setChecked(true);

    // Wait for any option-triggered background comparisons to finish before saving a stable workspace.
    QTRY_VERIFY_WITH_TIMEOUT(
        !imagePage->busy() && !regPage->busy() && !archivePage->busy()
            && !execPage->busy() && !mediaPage->busy(),
        10000);

    // 4. Multi-tab workspace save & restore across all 5 read-only viewers.
    const QString workspacePath = dir.filePath(QStringLiteral("readonly.bfcworkspace"));
    QString error;
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    CompareWindow restored;
    QVERIFY2(restored.loadWorkspaceFile(workspacePath, &error), qPrintable(error));
    auto* rImage = restored.findChild<ImageComparePage*>();
    auto* rArchive = restored.findChild<ArchiveComparePage*>();
    auto* rExec = restored.findChild<ExecutableComparePage*>();
    auto* rMedia = restored.findChild<MediaComparePage*>();
    auto* rReg = restored.findChild<RegistryComparePage*>();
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
    QVERIFY(rReg->findChild<QCheckBox*>(QStringLiteral("registryIgnoreCase"))->isChecked());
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
        QVERIFY2(mainTitle && mainTitle->isVisible() && mainTitle->height() == 42, spec.first);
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
    auto* mergePage = qobject_cast<TextMergePage*>(stack->currentWidget());
    QVERIFY(mergePage);
    auto* mergeStatus = mergePage->findChild<QLabel*>(QStringLiteral("mergeStatus"));
    auto* mergeOutput = mergePage->findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
    auto* mergeStart = mergePage->findChild<QPushButton*>(QStringLiteral("mergeButton"));
    QVERIFY(mergeStatus && mergeOutput && mergeStart);
    QVERIFY(sendDrop(mergeOutput, {leftTxt, baseTxt, rightTxt}));
    QCOMPARE(mergePage->inputPath(1), leftTxt);
    QCOMPARE(mergePage->inputPath(0), baseTxt);
    QCOMPARE(mergePage->inputPath(2), rightTxt);
    QVERIFY(!tabs->tabText(tabs->currentIndex()).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));
    QTRY_VERIFY_WITH_TIMEOUT(!mergePage->busy(), 5000);
    QVERIFY(sendDrop(mergeOutput, {leftDir}));
    QVERIFY2(mergeStatus->text().contains(QStringLiteral("文本文件")), qPrintable(mergeStatus->text()));
    QCOMPARE(mergePage->inputPath(1), leftTxt);
    mergePage->findChild<QCheckBox*>(QStringLiteral("mergeIgnoreWhitespace"))->setChecked(true);
    mergePage->findChild<QCheckBox*>(QStringLiteral("mergeIgnoreCase"))->setChecked(true);
    mergePage->findChild<QCheckBox*>(QStringLiteral("mergeIgnoreComments"))->setChecked(true);
    QVERIFY(mergePage->findChild<QSpinBox*>(QStringLiteral("mergeLookahead")) == nullptr);

    // 2. FolderMerge: 3-folder drop, invalid file reject, analyze preview & execute enablement.
    window.launchWorkflow(QStringLiteral("foldermerge"));
    auto* fmPage = qobject_cast<FolderMergePage*>(stack->currentWidget());
    QVERIFY(fmPage);
    auto* fmTable = fmPage->findChild<QTableView*>(QStringLiteral("folderMergeResults"));
    auto* fmStatus = fmPage->findChild<QLabel*>(QStringLiteral("folderMergeStatus"));
    auto* fmExec = fmPage->findChild<QPushButton*>(QStringLiteral("folderMergeExecute"));
    QVERIFY(fmTable && fmTable->model() && fmStatus && fmExec);
    QVERIFY(sendDrop(fmTable, {leftDir, baseDir, rightDir}));
    QCOMPARE(fmPage->inputPath(0), leftDir);
    QCOMPARE(fmPage->inputPath(1), baseDir);
    QCOMPARE(fmPage->inputPath(2), rightDir);
    QTRY_VERIFY_WITH_TIMEOUT(!fmPage->busy(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!mergePage->busy(), 5000);
    QVERIFY(sendDrop(fmTable, {leftTxt}));
    QVERIFY2(fmStatus->text().contains(QStringLiteral("文件夹")), qPrintable(fmStatus->text()));
    fmPage->setInputPath(3, outDir);
    fmPage->analyze();
    QTRY_VERIFY_WITH_TIMEOUT(!fmPage->busy() && fmTable->model()->rowCount() == 1, 5000);
    QVERIFY(fmExec->isEnabled());

    // 3. Multi-tab workspace save & restore roundtrips both merge workflows via typed state API.
    const QString workspacePath = dir.filePath(QStringLiteral("merge-both.bfcworkspace"));
    QString error;
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    CompareWindow restored;
    QVERIFY2(restored.loadWorkspaceFile(workspacePath, &error), qPrintable(error));
    auto* rMerge = restored.findChild<TextMergePage*>();
    auto* rFm = restored.findChild<FolderMergePage*>();
    QVERIFY(rMerge && rFm);
    QCOMPARE(rMerge->inputPath(0), baseTxt);
    QCOMPARE(rMerge->inputPath(1), leftTxt);
    QCOMPARE(rMerge->inputPath(2), rightTxt);
    QVERIFY(rMerge->findChild<QCheckBox*>(QStringLiteral("mergeIgnoreWhitespace"))->isChecked());
    QVERIFY(rMerge->findChild<QCheckBox*>(QStringLiteral("mergeIgnoreCase"))->isChecked());
    QVERIFY(rMerge->findChild<QCheckBox*>(QStringLiteral("mergeIgnoreComments"))->isChecked());
    QVERIFY(rMerge->findChild<QSpinBox*>(QStringLiteral("mergeLookahead")) == nullptr);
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

