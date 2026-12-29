#include "test_textcomparepage.h"

using namespace textui_test;

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) {
        return 1;
    }
    QApplication& app = testApp.app();
    if (qEnvironmentVariableIsSet("TEXT_UI_CAPTURE_LIGHT")) {
        app.setPalette(app.style()->standardPalette());
    }
    {
        TextComparePage contractPage{QString{}, QString{}};
        QString contractError;
        const bool contractOk = bfctest::verifyWorkflowPageContract(&contractPage, &contractPage, &contractError);
        if (!require(contractOk, contractError.toUtf8().constData())) {
            return 1;
        }
    }
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    const QString leftPath = directory.filePath(QStringLiteral("left.pas"));
    const QString rightPath = directory.filePath(QStringLiteral("right.pas"));
    const QByteArray denseTextTailPrefix =
        "unit CompareTextFixture;\n"
        "interface\n"
        "type\n"
        "  TSessionState = (ssIdle, ssScanning, ssComplete);\n"
        "  TCompareSession = class\n"
        "  private\n"
        "    FLeftPath: string;\n"
        "    FRightPath: string;\n"
        "    FDifferenceCount: Integer;\n";
    const QByteArray denseTextTailSuffix =
        "    procedure SetPaths(const ALeft, ARight: string);\n"
        "    function GetHasDifferences: Boolean;\n"
        "  public\n"
        "    constructor Create(const ALeft, ARight: string);\n"
        "    procedure LoadChunk(const APath: string; AOffset: Int64);\n"
        "    procedure AlignVisibleWindow(AFirstLine, ALastLine: Integer);\n"
        "    procedure CopyCurrentSection(AToRight: Boolean);\n"
        "    property HasDifferences: Boolean read GetHasDifferences;\n"
        "  end;\n"
        "\n"
        "implementation\n"
        "procedure TCompareSession.SetPaths(const ALeft, ARight: string);\n"
        "begin\n"
        "  FLeftPath := ALeft;\n"
        "  FRightPath := ARight;\n"
        "end;\n"
        "\n"
        "function TCompareSession.GetHasDifferences: Boolean;\n"
        "begin\n"
        "  Result := FDifferenceCount > 0;\n"
        "end;\n"
        "\n"
        "end.\n";
    const QByteArray leftTextFixture =
        QByteArray("Alpha\ninserted\nlocal-only diagnostics\nlocal-only checksum\nbeta\n")
        + denseTextTailPrefix
        + QByteArray("    FVisibleSectionCount: Integer; // tracks every visible difference section in the current text session\n")
        + QByteArray("    FVisibleWindowFirstLine: Integer; // anchors the first rendered text row in the synchronized panes\n")
        + QByteArray("    FChunkCacheLimit: Int64; // keeps hundred gigabyte files on the streaming path without full document indexing\n")
        + denseTextTailSuffix;
    const QByteArray rightTextFixture =
        QByteArray("Alpha\nbeta\n") + denseTextTailPrefix
        + QByteArray("    FDisplaySectionCount: Integer; // tracks every displayed difference section in the current text session\n")
        + QByteArray("    FDisplayWindowFirstLine: Integer; // anchors the first visible text row in the synchronized panes\n")
        + QByteArray("    FChunkCacheMaximum: Int64; // keeps hundred gigabyte files on the streaming path without full document indexing\n")
        + denseTextTailSuffix;
    const QByteArray expectedRightPreview =
        QByteArray("Alpha\n\n\n\nbeta\n") + denseTextTailPrefix
        + QByteArray("    FDisplaySectionCount: Integer; // tracks every displayed difference section in the current text session\n")
        + QByteArray("    FDisplayWindowFirstLine: Integer; // anchors the first visible text row in the synchronized panes\n")
        + QByteArray("    FChunkCacheMaximum: Int64; // keeps hundred gigabyte files on the streaming path without full document indexing\n")
        + denseTextTailSuffix;
    if (!require(writeFile(leftPath, leftTextFixture)
                 && writeFile(rightPath, rightTextFixture),
                 "text UI fixtures should be written")) {
        return 1;
    }

    TextComparePage dialog(leftPath, rightPath);
    dialog.resize(760, 480);
    dialog.show();
    app.processEvents();
    QComboBox* leftEdit = dialog.findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* rightEdit = dialog.findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QLineEdit* leftPathLine = leftEdit ? leftEdit->lineEdit() : 0;
    QLineEdit* rightPathLine = rightEdit ? rightEdit->lineEdit() : 0;
    QLabel* leftPathSlot = dialog.findChild<QLabel*>(
        QStringLiteral("textLeftPathSideBadge"));
    QLabel* rightPathSlot = dialog.findChild<QLabel*>(
        QStringLiteral("textRightPathSideBadge"));
    QPushButton* leftBrowse = dialog.findChild<QPushButton*>(QStringLiteral("textLeftBrowse"));
    QPushButton* rightBrowse = dialog.findChild<QPushButton*>(QStringLiteral("textRightBrowse"));
    QToolButton* leftPathSave = dialog.findChild<QToolButton*>(
        QStringLiteral("textLeftPathSavePlaceholder"));
    QToolButton* rightPathSave = dialog.findChild<QToolButton*>(
        QStringLiteral("textRightPathSavePlaceholder"));
    QCheckBox* ignoreCase = dialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreCase"));
    QCheckBox* ignoreWhitespace = dialog.findChild<QCheckBox*>(
        QStringLiteral("textIgnoreWhitespace"));
    QCheckBox* ignoreStrings = dialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreStrings"));
    QWidget* importancePanel = dialog.findChild<QWidget*>(QStringLiteral("textImportanceRulesPanel"));
    QTableView* unimportantTable = dialog.findChild<QTableView*>(QStringLiteral("textUnimportantRulesTable"));
    QTableView* replacementsTable = dialog.findChild<QTableView*>(QStringLiteral("textReplacementsTable"));
    if (!require(dialog.findChild<QSpinBox*>(QStringLiteral("textMaxDifferences")) == nullptr
                 && dialog.findChild<QCheckBox*>(QStringLiteral("textStopAtMaxDifferences")) == nullptr
                 && dialog.findChild<QSpinBox*>(QStringLiteral("textSkewTolerance")) == nullptr,
                 "forbidden low-level text engine knobs must not be exposed in UI")) {
        return 1;
    }
    QToolButton* advanced = dialog.findChild<QToolButton*>(
        QStringLiteral("textAdvancedToggle"));
    QWidget* advancedOptions = dialog.findChild<QWidget*>(
        QStringLiteral("textAdvancedOptions"));
    QWidget* customTitleBar = dialog.findChild<QWidget*>(
        QStringLiteral("textCustomTitleBar"));
    QLabel* customTitle = dialog.findChild<QLabel*>(QStringLiteral("textCustomTitle"));
    QLabel* customTitleIcon = dialog.findChild<QLabel*>(
        QStringLiteral("textCustomTitleIcon"));
    QToolButton* titleMinimize = dialog.findChild<QToolButton*>(
        QStringLiteral("textTitleMinimize"));
    QToolButton* titleMaximize = dialog.findChild<QToolButton*>(
        QStringLiteral("textTitleMaximize"));
    QToolButton* titleClose = dialog.findChild<QToolButton*>(
        QStringLiteral("textTitleClose"));
    QToolButton* start = dialog.findChild<QToolButton*>(QStringLiteral("textStartButton"));
    QPushButton* cancel = dialog.findChild<QPushButton*>(QStringLiteral("textCancelButton"));
    QPushButton* exportButton = dialog.findChild<QPushButton*>(QStringLiteral("textExportButton"));
    QPushButton* editButton = dialog.findChild<QPushButton*>(QStringLiteral("textEditButton"));
    QLabel* statusIcon = dialog.findChild<QLabel*>(QStringLiteral("textStatusIcon"));
    QLabel* status = dialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    QLabel* comparisonState = dialog.findChild<QLabel*>(
        QStringLiteral("textComparisonState"));
    QLabel* editMode = dialog.findChild<QLabel*>(QStringLiteral("textEditMode"));
    QLabel* loadTime = dialog.findChild<QLabel*>(QStringLiteral("textLoadTime"));
    QMenuBar* menuBar = dialog.findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
    QProgressBar* progress = dialog.findChild<QProgressBar*>(QStringLiteral("textProgress"));
    QLabel* position = dialog.findChild<QLabel*>(QStringLiteral("textDifferencePosition"));
    QLabel* detail = dialog.findChild<QLabel*>(QStringLiteral("textDifferenceDetail"));
    QLabel* leftMetadata = dialog.findChild<QLabel*>(QStringLiteral("textLeftMetadata"));
    QLabel* rightMetadata = dialog.findChild<QLabel*>(QStringLiteral("textRightMetadata"));
    QLabel* leftPaneTitle = dialog.findChild<QLabel*>(QStringLiteral("textLeftPaneTitle"));
    QLabel* rightPaneTitle = dialog.findChild<QLabel*>(QStringLiteral("textRightPaneTitle"));
    QToolButton* previousDifference = dialog.findChild<QToolButton*>(
        QStringLiteral("textPreviousDifference"));
    QToolButton* nextDifference = dialog.findChild<QToolButton*>(
        QStringLiteral("textNextDifference"));
    QPushButton* differenceList = dialog.findChild<QPushButton*>(
        QStringLiteral("textDifferenceListToggle"));
    QToolButton* overflow = dialog.findChild<QToolButton*>(
        QStringLiteral("textCommandBarOverflow"));
    QTableView* table = dialog.findChild<QTableView*>(QStringLiteral("textResults"));
    QVector<int> beforeRows, afterRows;
    QObject resetObserver;
    if (table) {
        auto* model = table->model();
        QObject::connect(model, &QAbstractItemModel::modelAboutToBeReset, &resetObserver,
                         [&, model] { beforeRows.append(model->rowCount()); });
        QObject::connect(model, &QAbstractItemModel::modelReset, &resetObserver,
                         [&, model] { afterRows.append(model->rowCount()); });
    }
    QPlainTextEdit* leftPreview = dialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textLeftPreview"));
    QPlainTextEdit* rightPreview = dialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textRightPreview"));
    DiffOverviewWidget* overview = dialog.findChild<DiffOverviewWidget*>(
        QStringLiteral("textDifferenceOverview"));
    QWidget* gutter = dialog.findChild<QWidget*>(QStringLiteral("textCenterGutter"));
    QWidget* leftLineNumbers = dialog.findChild<QWidget*>(
        QStringLiteral("textLeftLineNumbers"));
    QWidget* rightLineNumbers = dialog.findChild<QWidget*>(
        QStringLiteral("textRightLineNumbers"));
    QWidget* leftPane = dialog.findChild<QWidget*>(QStringLiteral("textLeftPane"));
    QWidget* rightPane = dialog.findChild<QWidget*>(QStringLiteral("textRightPane"));
    QWidget* mainContent = dialog.findChild<QWidget*>(QStringLiteral("textMainContent"));
    QWidget* topArea = dialog.findChild<QWidget*>(QStringLiteral("sessionHeader"));
    if (!dynamic_cast<workflowux::CompareShellHeader*>(topArea)
        || !dynamic_cast<workflowux::CompareShell*>(topArea->parentWidget())
        || topArea->parentWidget()->parentWidget() != &dialog) {
        qWarning("Text header must belong to the session CompareShell");
        return 1;
    }
    QWidget* commandBar = dialog.findChild<QWidget*>(QStringLiteral("textCommandBar"));
    QWidget* detailArea = dialog.findChild<QWidget*>(QStringLiteral("textDetailArea"));
    QWidget* statusBar = dialog.findChild<QWidget*>(QStringLiteral("sessionStatusBar"));
    QToolButton* filterAll = dialog.findChild<QToolButton*>(QStringLiteral("textFilterAll"));
    QToolButton* filterDifferences = dialog.findChild<QToolButton*>(
        QStringLiteral("textFilterDifferences"));
    QToolButton* filterSame = dialog.findChild<QToolButton*>(
        QStringLiteral("textFilterSame"));
    QToolButton* filterContext = dialog.findChild<QToolButton*>(
        QStringLiteral("textFilterContext"));
    QToolButton* toolbarHome = dialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarHome"));
    QToolButton* toolbarSessions = dialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarSessions"));
    QToolButton* filterMinor = dialog.findChild<QToolButton*>(
        QStringLiteral("textFilterMinor"));
    QLabel* encodingCapsule = dialog.findChild<QLabel*>(
        QStringLiteral("textEncodingCapsule"));
    QToolButton* toolbarCopy = dialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarCopy"));
    QToolButton* copySectionLeftToRight = dialog.findChild<QToolButton*>(
        QStringLiteral("textCopySectionLeftToRight"));
    QToolButton* copySectionRightToLeft = dialog.findChild<QToolButton*>(
        QStringLiteral("textCopySectionRightToLeft"));
    QAction* copyRightAction = dialog.findChild<QAction*>(
        QStringLiteral("textCopySectionToRightAction"));
    QAction* copyLeftAction = dialog.findChild<QAction*>(
        QStringLiteral("textCopySectionToLeftAction"));
    QAction* previousDifferenceAction = dialog.findChild<QAction*>(
        QStringLiteral("textPreviousDifferenceAction"));
    QAction* nextDifferenceAction = dialog.findChild<QAction*>(
        QStringLiteral("textNextDifferenceAction"));
    QAction* hexDetailsAction = dialog.findChild<QAction*>(
        QStringLiteral("textHexDetailsAction"));
    QAction* alignmentDetailsAction = dialog.findChild<QAction*>(
        QStringLiteral("textAlignmentDetailsAction"));
    QAction* toggleBookmark3Action = dialog.findChild<QAction*>(
        QStringLiteral("textToggleBookmark3Action"));
    QAction* goToBookmark3Action = dialog.findChild<QAction*>(
        QStringLiteral("textGoToBookmark3Action"));
    QAction* toggleBookmark4Action = dialog.findChild<QAction*>(
        QStringLiteral("textToggleBookmark4Action"));
    QAction* clearBookmarksAction = dialog.findChild<QAction*>(
        QStringLiteral("textClearBookmarksAction"));
    QAction* alignWithAction = dialog.findChild<QAction*>(
        QStringLiteral("textAlignWithAction"));
    QAction* isolateLinesAction = dialog.findChild<QAction*>(
        QStringLiteral("textIsolateLinesAction"));
    QAction* undoManualAlignmentAction = dialog.findChild<QAction*>(
        QStringLiteral("textUndoManualAlignmentAction"));
    QAction* redoManualAlignmentAction = dialog.findChild<QAction*>(
        QStringLiteral("textRedoManualAlignmentAction"));
    QAction* clearManualAlignmentsAction = dialog.findChild<QAction*>(
        QStringLiteral("textClearManualAlignmentsAction"));
    QAction* fileInfoAction = dialog.findChild<QAction*>(
        QStringLiteral("textFileInfoAction"));
    QAction* thumbnailAction = dialog.findChild<QAction*>(
        QStringLiteral("textThumbnailAction"));
    QAction* lineNumbersAction = dialog.findChild<QAction*>(
        QStringLiteral("textLineNumbersAction"));
    QAction* visibleWhitespaceAction = dialog.findChild<QAction*>(
        QStringLiteral("textVisibleWhitespaceAction"));
    QAction* syntaxHighlightingAction = dialog.findChild<QAction*>(
        QStringLiteral("textSyntaxHighlightingAction"));
    QAction* wordWrapAction = dialog.findChild<QAction*>(
        QStringLiteral("textWordWrapAction"));
    QAction* rulerAction = dialog.findChild<QAction*>(
        QStringLiteral("textRulerAction"));
    QAction* toolbarAction = dialog.findChild<QAction*>(
        QStringLiteral("textToolbarAction"));
    QAction* textDetailsAction = dialog.findChild<QAction*>(
        QStringLiteral("textDetailsAction"));
    QWidget* fileInfoPanel = dialog.findChild<QWidget*>(
        QStringLiteral("textFileInfoPanel"));
    QToolButton* toolbarSwap = dialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarSwap"));
    QLabel* leftLineDetail = dialog.findChild<QLabel*>(QStringLiteral("textLeftLineDetail"));
    QLabel* rightLineDetail = dialog.findChild<QLabel*>(QStringLiteral("textRightLineDetail"));
    QWidget* leftRuler = dialog.findChild<QWidget*>(QStringLiteral("textLeftRuler"));
    QWidget* rightRuler = dialog.findChild<QWidget*>(QStringLiteral("textRightRuler"));
    QLabel* leftRulerPosition = dialog.findChild<QLabel*>(
        QStringLiteral("textLeftRulerPosition"));
    QLabel* rightRulerPosition = dialog.findChild<QLabel*>(
        QStringLiteral("textRightRulerPosition"));
    QLabel* leftRulerFormat = dialog.findChild<QLabel*>(
        QStringLiteral("textLeftRulerFormat"));
    QLabel* rightRulerFormat = dialog.findChild<QLabel*>(
        QStringLiteral("textRightRulerFormat"));
    QObject* leftSyntaxHighlighter = dialog.findChild<QObject*>(
        QStringLiteral("textLeftSyntaxHighlighter"));
    QObject* rightSyntaxHighlighter = dialog.findChild<QObject*>(
        QStringLiteral("textRightSyntaxHighlighter"));
    if (!require(leftEdit && rightEdit && leftPathLine && rightPathLine
                 && leftPathSlot && rightPathSlot
                 && leftBrowse && rightBrowse && leftPathSave && rightPathSave
                 && ignoreCase && ignoreWhitespace && ignoreStrings
                 && importancePanel && unimportantTable && replacementsTable
                 && advanced && advancedOptions
                 && customTitleBar && customTitle && customTitleIcon
                 && titleMinimize && titleMaximize && titleClose
                 && start && cancel && exportButton && editButton
                  && statusIcon && status && comparisonState && editMode && loadTime
                  && menuBar && progress && position && detail && leftMetadata && rightMetadata
                 && leftPaneTitle && rightPaneTitle
                 && previousDifference && nextDifference && differenceList
                 && overflow
                 && table && leftPreview && rightPreview
                 && overview && gutter && leftLineNumbers && rightLineNumbers
                 && lineNumbersAction && visibleWhitespaceAction
                 && syntaxHighlightingAction && wordWrapAction
                 && rulerAction
                 && leftPane && rightPane && mainContent && topArea && commandBar
                 && detailArea && statusBar
                  && filterAll && filterDifferences && filterSame && filterContext
                  && toolbarHome && toolbarSessions && filterMinor
                  && encodingCapsule && toolbarCopy && toolbarSwap
                  && copySectionLeftToRight && copySectionRightToLeft
                  && copyRightAction && copyLeftAction
                  && previousDifferenceAction && nextDifferenceAction
                  && hexDetailsAction && alignmentDetailsAction
                  && toggleBookmark3Action && goToBookmark3Action
                  && toggleBookmark4Action && clearBookmarksAction
                  && alignWithAction && isolateLinesAction
                  && undoManualAlignmentAction && redoManualAlignmentAction
                  && clearManualAlignmentsAction
                  && fileInfoAction && thumbnailAction && toolbarAction
                  && textDetailsAction && fileInfoPanel
                  && leftLineDetail && rightLineDetail
                  && leftRuler && rightRuler
                  && leftRulerPosition && rightRulerPosition
                  && leftRulerFormat && rightRulerFormat
                  && leftSyntaxHighlighter && rightSyntaxHighlighter,
                  "text dialog controls should be discoverable")) {
        return 1;
    }

    TextComparePage contractDialog(leftPath, rightPath);
    QCheckBox* contractIgnoreWhitespace = contractDialog.findChild<QCheckBox*>(
        QStringLiteral("textIgnoreWhitespace"));
    QCheckBox* contractIgnoreCase = contractDialog.findChild<QCheckBox*>(
        QStringLiteral("textIgnoreCase"));
    QCheckBox* contractIgnoreStrings = contractDialog.findChild<QCheckBox*>(
        QStringLiteral("textIgnoreStrings"));
    QCheckBox* contractIgnoreNumbers = contractDialog.findChild<QCheckBox*>(
        QStringLiteral("textIgnoreNumbers"));
    if (!require(contractIgnoreWhitespace && contractIgnoreCase
                     && contractIgnoreStrings && contractIgnoreNumbers,
                 "text typed session controls should be available on a fresh page")) {
        return 1;
    }
    contractIgnoreWhitespace->setChecked(true);
    contractIgnoreCase->setChecked(true);
    contractIgnoreStrings->setChecked(true);
    contractIgnoreNumbers->setChecked(true);
    contractDialog.setTextBookmarks({qMakePair(3, quint64(2))});
    const texttask::TextSessionState snapshot = contractDialog.sessionState();
    if (!require(snapshot.leftPath == leftPath
                     && snapshot.rightPath == rightPath
                     && snapshot.options.ignoreWhitespace
                     && snapshot.options.ignoreCase
                     && snapshot.options.ignoreStrings
                     && snapshot.options.ignoreNumbers
                     && snapshot.options.maxDifferences == 10000
                     && !snapshot.options.stopAfterMaxDifferences
                     && snapshot.bookmarks == QVector<QPair<int, quint64> >{
                            qMakePair(3, quint64(2))}
                     && !snapshot.dirty
                     && snapshot.generation == 0
                     && snapshot.leftInputOrigin == texttask::TextInputOrigin::DirectPage
                     && snapshot.rightInputOrigin == texttask::TextInputOrigin::DirectPage
                     && snapshot.sessionOrigin == texttask::TextSessionOrigin::Live,
                 "text typed session snapshot should retain paths, options and bookmarks")) {
        return 1;
    }
    contractIgnoreWhitespace->setChecked(false);
    contractIgnoreCase->setChecked(false);
    contractIgnoreStrings->setChecked(false);
    contractIgnoreNumbers->setChecked(false);
    contractDialog.setTextBookmarks({});
    QString restoreError;
    if (!require(contractDialog.restoreSessionState(snapshot, &restoreError),
                 "text typed session snapshot should restore through the page contract")) {
        return 1;
    }
    if (!require(contractIgnoreWhitespace->isChecked()
                     && contractIgnoreCase->isChecked()
                     && contractIgnoreStrings->isChecked()
                     && contractIgnoreNumbers->isChecked()
                     && contractDialog.textBookmarks() == snapshot.bookmarks,
                 "text typed session restore should update the real page controls")) {
        return 1;
    }
    texttask::TextSessionState invalidSnapshot = snapshot;
    invalidSnapshot.options.maxDifferences = 0;
    restoreError.clear();
    if (!require(!contractDialog.restoreSessionState(invalidSnapshot, &restoreError)
                     && restoreError.contains(QString::fromUtf8("最大差异数")),
                 "invalid text typed session state should return a Chinese error")) {
        return 1;
    }

    TextComparePage routingDialog(leftPath, rightPath);
    routingDialog.setSession(QStringLiteral("session-current"));
    QLabel* routingStatus = routingDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    if (!require(routingStatus != 0,
                 "text task routing test should find the page status label")) {
        return 1;
    }
    qRegisterMetaType<texttask::TextTaskResult>();
    auto waitForDialogIdle = [](TextComparePage& dlg, int timeoutMs = 5000) {
        QElapsedTimer timer;
        timer.start();
        while (dlg.isComparisonRunning() && timer.elapsed() < timeoutMs) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        QCoreApplication::processEvents();
        return !dlg.isComparisonRunning();
    };
    routingDialog.recompare();
    if (!require(routingDialog.isComparisonRunning(),
                 "text task routing test should expose the active typed task")) {
        return 1;
    }
    const texttask::TextTaskRequest activeRequest = routingDialog.activeTaskRequest();
    texttask::TextTaskResult staleResult;
    staleResult.taskId = QStringLiteral("task-wrong");
    staleResult.sessionId = activeRequest.sessionId;
    staleResult.generation = activeRequest.generation;
    staleResult.comparison.ok = true;
    staleResult.comparison.equal = true;
    if (!require(QMetaObject::invokeMethod(
                     &routingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, staleResult))
                     && routingStatus->text() == QString::fromUtf8("正在流式比较文本..."),
                 "text result with a wrong task id should be discarded")) {
        return 1;
    }
    staleResult.taskId = activeRequest.taskId;
    staleResult.sessionId = QStringLiteral("session-wrong");
    if (!require(QMetaObject::invokeMethod(
                     &routingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, staleResult))
                     && routingStatus->text() == QString::fromUtf8("正在流式比较文本..."),
                 "text result with a wrong session id should be discarded")) {
        return 1;
    }
    staleResult.sessionId = activeRequest.sessionId;
    staleResult.generation = activeRequest.generation + 1;
    if (!require(QMetaObject::invokeMethod(
                     &routingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, staleResult))
                     && routingStatus->text() == QString::fromUtf8("正在流式比较文本..."),
                 "text result with a wrong generation should be discarded")) {
        return 1;
    }
    if (!require(waitForDialogIdle(routingDialog),
                 "active typed text task should finish during routing test")) {
        return 1;
    }
    if (!require(routingStatus->text().contains(QString::fromUtf8("差异段")),
                 "current typed text task result should reach the page")) {
        return 1;
    }
    const texttask::TextSessionState firstTaskState = routingDialog.sessionState();
    if (!require(firstTaskState.generation == 1 && !firstTaskState.dirty,
                 "text typed session snapshot should expose the first task generation")) {
        return 1;
    }

    routingDialog.recompare();
    if (!require(routingDialog.isComparisonRunning(),
                 "second typed text task should expose a running generation")) {
        return 1;
    }
    const texttask::TextTaskRequest secondRequest = routingDialog.activeTaskRequest();
    texttask::TextTaskResult oldGenerationResult;
    oldGenerationResult.taskId = secondRequest.taskId;
    oldGenerationResult.sessionId = secondRequest.sessionId;
    oldGenerationResult.generation = activeRequest.generation;
    oldGenerationResult.comparison.ok = true;
    oldGenerationResult.comparison.equal = true;
    if (!require(QMetaObject::invokeMethod(
                     &routingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, oldGenerationResult))
                     && routingStatus->text() == QString::fromUtf8("正在流式比较文本..."),
                 "a previous generation result should be discarded after recompare")) {
        return 1;
    }
    if (!require(waitForDialogIdle(routingDialog),
                 "second typed text task should finish during generation test")) {
        return 1;
    }
    const QString completedRoutingStatus = routingStatus->text();
    texttask::TextTaskResult duplicateResult;
    duplicateResult.taskId = secondRequest.taskId;
    duplicateResult.sessionId = secondRequest.sessionId;
    duplicateResult.generation = secondRequest.generation;
    duplicateResult.taskSummary.state = comparetask::TaskState::Completed;
    duplicateResult.comparison.ok = true;
    duplicateResult.comparison.equal = true;
    if (!require(QMetaObject::invokeMethod(
                     &routingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, duplicateResult))
                     && routingStatus->text() == completedRoutingStatus,
                 "a duplicate terminal text result should not overwrite the page")) {
        return 1;
    }
    const texttask::TextSessionState secondTaskState = routingDialog.sessionState();
    if (!require(secondTaskState.generation == 2 && !secondTaskState.dirty,
                 "text typed session snapshot should advance its task generation")) {
        return 1;
    }

    TextComparePage standaloneRoutingDialog(leftPath, rightPath);
    QLabel* standaloneStatus = standaloneRoutingDialog.findChild<QLabel*>(
        QStringLiteral("textStatus"));
    if (!require(standaloneStatus != 0,
                 "standalone text task routing should find the page status label")) {
        return 1;
    }
    standaloneRoutingDialog.recompare();
    if (!require(standaloneRoutingDialog.isComparisonRunning(),
                 "standalone text task routing should expose the active typed task")) {
        return 1;
    }
    const texttask::TextTaskRequest standaloneRequest = standaloneRoutingDialog.activeTaskRequest();
    texttask::TextTaskResult standaloneStaleResult;
    standaloneStaleResult.taskId = standaloneRequest.taskId;
    standaloneStaleResult.sessionId = QStringLiteral("session-wrong-standalone");
    standaloneStaleResult.generation = standaloneRequest.generation;
    standaloneStaleResult.comparison.ok = true;
    standaloneStaleResult.comparison.equal = true;
    if (!require(QMetaObject::invokeMethod(
                     &standaloneRoutingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, standaloneStaleResult))
                     && standaloneStatus->text() == QString::fromUtf8("正在流式比较文本..."),
                 "standalone text result with a wrong session id should be discarded")) {
        return 1;
    }
    if (!require(waitForDialogIdle(standaloneRoutingDialog),
                 "standalone typed text task should finish during routing test")) {
        return 1;
    }
    if (!require(standaloneStatus->text().contains(QString::fromUtf8("差异段")),
                 "standalone current typed text task result should reach the page")) {
        return 1;
    }

    TextComparePage fallbackDialog(leftPath, rightPath);
    QLabel* fallbackStatus = fallbackDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    texttask::TextTaskResult fallbackResult;
    fallbackDialog.recompare();
    if (!require(fallbackDialog.isComparisonRunning(), "fallback error should use a live task identity")) return 1;
    const auto fallbackId = fallbackDialog.activeTaskRequest();
    fallbackResult.taskId = fallbackId.taskId;
    fallbackResult.sessionId = fallbackId.sessionId;
    fallbackResult.generation = fallbackId.generation;
    fallbackResult.taskSummary.state = comparetask::TaskState::Failed;
    fallbackResult.taskSummary.error = QStringLiteral("后台任务未返回文本错误。");
    fallbackResult.comparison.ok = false;
    if (!require(fallbackStatus != 0
                     && QMetaObject::invokeMethod(
                            &fallbackDialog, "handleTaskResult", Qt::DirectConnection,
                            Q_ARG(texttask::TextTaskResult, fallbackResult))
                     && fallbackStatus->text().contains(
                            QStringLiteral("后台任务未返回文本错误。")),
                 "text task summary error should reach the page when comparison error is empty")) {
        return 1;
    }
    waitForDialogIdle(fallbackDialog);

    const QString missingTextPath = directory.filePath(QStringLiteral("missing-text-input.txt"));
    QFile::remove(missingTextPath);
    TextComparePage missingInputDialog(missingTextPath, rightPath);
    QLabel* missingStatus = missingInputDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    QLabel* missingState = missingInputDialog.findChild<QLabel*>(
        QStringLiteral("textComparisonState"));
    QLabel* missingPosition = missingInputDialog.findChild<QLabel*>(
        QStringLiteral("textDifferencePosition"));
    QToolButton* missingStart = missingInputDialog.findChild<QToolButton*>(
        QStringLiteral("textStartButton"));
    missingInputDialog.recompare();
    if (!require(!QFileInfo(missingTextPath).exists()
                     && missingInputDialog.isComparisonRunning()
                     && missingStatus != 0
                     && missingState != 0
                     && missingPosition != 0
                     && missingStart != 0,
                 "missing text input should start a real typed task with discoverable controls")) {
        return 1;
    }
    if (!require(waitForDialogIdle(missingInputDialog),
                 "missing text input task should finish without hanging")) {
        return 1;
    }
    if (!require(missingInputDialog.taskState() == comparetask::TaskState::Failed
                     && !missingInputDialog.isComparisonRunning()
                     && missingStart->isEnabled()
                     && missingStatus->text()
                            == QString::fromUtf8("文本比较失败：左右输入必须是存在的普通文本文件。")
                     && missingState->text() == QString::fromUtf8("失败")
                     && missingPosition->text() == QString::fromUtf8("比较失败"),
                 "missing text input should expose a Chinese failure diagnostic and restore retry")) {
        return 1;
    }

#ifdef Q_OS_WIN
    const QString lockedTextPath = directory.filePath(QStringLiteral("locked-text-input.txt"));
    if (!require(writeFile(lockedTextPath, QByteArray("locked input\n")),
                 "locked text fixture should be written")) {
        return 1;
    }
    const HANDLE lockHandle = CreateFileW(
        reinterpret_cast<LPCWSTR>(lockedTextPath.utf16()),
        GENERIC_READ,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (!require(lockHandle != INVALID_HANDLE_VALUE,
                 "locked text fixture should acquire an exclusive Windows handle")) {
        return 1;
    }
    TextComparePage lockedInputDialog(lockedTextPath, rightPath);
    QLabel* lockedStatus = lockedInputDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    QLabel* lockedState = lockedInputDialog.findChild<QLabel*>(
        QStringLiteral("textComparisonState"));
    QToolButton* lockedStart = lockedInputDialog.findChild<QToolButton*>(
        QStringLiteral("textStartButton"));
    lockedInputDialog.recompare();
    const bool lockedFinished = waitForDialogIdle(lockedInputDialog);
    CloseHandle(lockHandle);
    if (!require(lockedFinished
                     && lockedStatus != 0
                     && lockedState != 0
                     && lockedStart != 0
                     && lockedInputDialog.taskState() == comparetask::TaskState::Failed
                     && !lockedInputDialog.isComparisonRunning()
                     && lockedStart->isEnabled()
                     && lockedStatus->text().startsWith(
                            QString::fromUtf8("文本比较失败：无法打开文本内容："))
                     && lockedState->text() == QString::fromUtf8("失败"),
                 "an exclusively locked text input should expose a Chinese open failure and restore retry")) {
        return 1;
    }
#endif

    const QStringList expectedMenuTitles = {
        QString::fromUtf8("会话(&S)"),
        QString::fromUtf8("文件(&F)"),
        QString::fromUtf8("编辑(&E)"),
        QString::fromUtf8("搜索(&R)"),
        QString::fromUtf8("视图(&V)"),
        QString::fromUtf8("工具(&T)"),
        QString::fromUtf8("帮助(&H)")
    };
    QStringList actualMenuTitles;
    for (QAction* menuAction : menuBar->actions()) {
        actualMenuTitles.append(menuAction->text());
    }
    if (!require(actualMenuTitles == expectedMenuTitles,
                 "text session shell should keep the fixed menu titles and order")) {
        return 1;
    }
    QMenu* editMenu = 0;
    for (QAction* menuAction : menuBar->actions()) {
        if (menuAction->text() == QString::fromUtf8("编辑(&E)")) {
            editMenu = menuAction->menu();
            break;
        }
    }
    const QList<QAction*> editActions = editMenu ? editMenu->actions() : QList<QAction*>();
    if (!require(editMenu
                     && alignWithAction->text() == QString::fromUtf8("与另一侧对齐...")
                     && isolateLinesAction->text() == QString::fromUtf8("隔离选中行")
                     && editActions.contains(alignWithAction)
                     && editActions.contains(isolateLinesAction)
                     && editActions.contains(undoManualAlignmentAction)
                     && editActions.contains(redoManualAlignmentAction)
                     && editActions.contains(clearManualAlignmentsAction)
                     && editActions.indexOf(alignWithAction)
                            < editActions.indexOf(isolateLinesAction)
                     && editActions.indexOf(isolateLinesAction)
                            < editActions.indexOf(undoManualAlignmentAction)
                     && editActions.indexOf(undoManualAlignmentAction)
                            < editActions.indexOf(redoManualAlignmentAction)
                     && editActions.indexOf(redoManualAlignmentAction)
                            < editActions.indexOf(clearManualAlignmentsAction),
                 "manual alignment commands should use Chinese labels and the expected Edit menu order")) {
        return 1;
    }
    if (!require(syntaxHighlightingAction->isCheckable()
                     && syntaxHighlightingAction->isChecked()
                     && leftSyntaxHighlighter->property("syntaxHighlightingEnabled").toBool()
                     && rightSyntaxHighlighter->property("syntaxHighlightingEnabled").toBool(),
                 "Syntax Highlighting should be visible and enabled by default")) {
        return 1;
    }
    if (!require(dialog.findChild<QTableWidget*>() == 0
                     && table->model()->objectName() == QStringLiteral("textResultsModel"),
                 "text results should use the virtual table model")) {
        return 1;
    }
    if (!require(position->text() == QString::fromUtf8("尚未比较"),
                 "text difference position should distinguish the not-started state")) {
        return 1;
    }
    const apptheme::Tokens lightTk = apptheme::tokens(false);
    const QColor winColor = dialog.palette().color(QPalette::Window);
    const QColor editorBase = leftPreview->palette().color(QPalette::Base);
    if (!require((winColor == lightTk.canvas || winColor == QColor(240, 240, 240))
                     && (editorBase == lightTk.surface || editorBase == QColor(Qt::white)),
                 "text dialog should use the active Fluent Light or neutral palette")) {
        return 1;
    }
    const int defaultHeaderHeight = menuBar->height() + topArea->height() + 2;
    if (!require(fileInfoAction->isCheckable() && fileInfoAction->isChecked()
                     && fileInfoPanel->isVisible()
                     && defaultHeaderHeight == 128,
                 "File Info should default visible like the official Text Compare header")) {
        std::cerr << "  checked=" << fileInfoAction->isChecked()
                  << " fileInfoVisible=" << fileInfoPanel->isVisible()
                  << " menuBarHeight=" << menuBar->height()
                  << " topAreaHeight=" << topArea->height()
                  << " headerHeight=" << defaultHeaderHeight << std::endl;
        return 1;
    }
    fileInfoAction->setChecked(false);
    app.processEvents();
    if (!require(!fileInfoAction->isChecked() && !fileInfoPanel->isVisible()
                     && menuBar->height() + topArea->height() + 2 == 110,
                 "File Info should return its height to the text workspace when hidden")) {
        return 1;
    }
    fileInfoAction->setChecked(true);
    app.processEvents();
    if (!require(fileInfoAction->isChecked() && fileInfoPanel->isVisible()
                     && menuBar->height() + topArea->height() + 2 == 128,
                 "File Info should restore after optional review")) {
        return 1;
    }
    if (!require(textDetailsAction->isCheckable() && textDetailsAction->isChecked()
                     && detailArea->isVisible() && detailArea->height() >= 50
                     && dialog.findChild<QPlainTextEdit*>(QStringLiteral("textDetailAlignView")) != nullptr,
                 "Text Details should default visible with aligned char-diff bar")) {
        return 1;
    }
    textDetailsAction->setChecked(false);
    app.processEvents();
    if (!require(!textDetailsAction->isChecked() && !detailArea->isVisible(),
                 "Text Details should hide when toggled off")) {
        return 1;
    }
    textDetailsAction->setChecked(true);
    app.processEvents();
    if (!require(textDetailsAction->isChecked() && detailArea->isVisible(),
                 "Text Details should restore when toggled back on")) {
        return 1;
    }
    const int paneWidthWithThumbnail = leftPane->width() + rightPane->width();
    thumbnailAction->setChecked(false);
    app.processEvents();
    if (!require(thumbnailAction->isCheckable() && !thumbnailAction->isChecked()
                     && !overview->isVisible()
                     && leftPane->width() + rightPane->width()
                         >= paneWidthWithThumbnail + 16,
                 "Thumbnail should hide the 16 px overview and return its width to the text panes")) {
        return 1;
    }
    thumbnailAction->setChecked(true);
    app.processEvents();
    if (!require(thumbnailAction->isChecked() && overview->isVisible()
                     && overview->width() == 16
                     && leftPane->width() + rightPane->width() == paneWidthWithThumbnail,
                 "Thumbnail should restore the measured default overview width")) {
        return 1;
    }
    const int viewportWidth = leftPreview->viewport()->width()
        + rightPreview->viewport()->width();
    const int lineWidth = leftLineNumbers->width()
        + rightLineNumbers->width();
    lineNumbersAction->setChecked(false);
    app.processEvents();
    const int compactMarkerAreaWidth = leftLineNumbers->width()
        + rightLineNumbers->width();
    if (!require(lineNumbersAction->isCheckable() && !lineNumbersAction->isChecked()
                     && !leftLineNumbers->property("lineNumbersVisible").toBool()
                     && !rightLineNumbers->property("lineNumbersVisible").toBool()
                     && compactMarkerAreaWidth < lineWidth
                     && leftPreview->viewport()->width()
                            + rightPreview->viewport()->width()
                         >= viewportWidth
                             + lineWidth - compactMarkerAreaWidth,
                 "Line Numbers should hide both number columns and return their width while preserving the copy-marker strip")) {
        return 1;
    }
    lineNumbersAction->setChecked(true);
    app.processEvents();
    if (!require(lineNumbersAction->isChecked()
                     && leftLineNumbers->property("lineNumbersVisible").toBool()
                     && rightLineNumbers->property("lineNumbersVisible").toBool()
                     && leftLineNumbers->width() + rightLineNumbers->width()
                         == lineWidth
                     && leftPreview->viewport()->width()
                            + rightPreview->viewport()->width()
                         == viewportWidth,
                 "Line Numbers should restore both number columns and the original viewport geometry")) {
        return 1;
    }
    if (!require(visibleWhitespaceAction->isCheckable()
                     && !visibleWhitespaceAction->isChecked()
                     && !leftPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces)
                     && !rightPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces),
                 "Visible Whitespace should be off by default on both text panes")) {
        return 1;
    }
    visibleWhitespaceAction->setChecked(true);
    app.processEvents();
    if (!require(leftPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces)
                     && rightPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces),
                 "Visible Whitespace should show spaces and tabs on both text panes")) {
        return 1;
    }
    visibleWhitespaceAction->setChecked(false);
    app.processEvents();
    if (!require(!leftPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces)
                     && !rightPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces),
                 "Visible Whitespace should restore both text panes when disabled")) {
        return 1;
    }
    if (!require(wordWrapAction->isCheckable() && !wordWrapAction->isChecked()
                     && leftPreview->lineWrapMode() == QPlainTextEdit::NoWrap
                     && rightPreview->lineWrapMode() == QPlainTextEdit::NoWrap,
                 "Word Wrap should be off by default on both text panes")) {
        return 1;
    }
    wordWrapAction->setChecked(true);
    app.processEvents();
    if (!require(leftPreview->lineWrapMode() == QPlainTextEdit::WidgetWidth
                     && rightPreview->lineWrapMode() == QPlainTextEdit::WidgetWidth,
                 "Word Wrap should wrap long lines in both text panes")) {
        return 1;
    }
    wordWrapAction->setChecked(false);
    app.processEvents();
    if (!require(leftPreview->lineWrapMode() == QPlainTextEdit::NoWrap
                     && rightPreview->lineWrapMode() == QPlainTextEdit::NoWrap,
                 "Word Wrap should restore both text panes when disabled")) {
        return 1;
    }
    const int leftPreviewHeight = leftPreview->height();
    const int rightPreviewHeight = rightPreview->height();
    rulerAction->setChecked(false);
    app.processEvents();
    if (!require(rulerAction->isCheckable() && !rulerAction->isChecked()
                     && !leftRuler->isVisible() && !rightRuler->isVisible()
                     && leftPreview->height() >= leftPreviewHeight + 18
                     && rightPreview->height() >= rightPreviewHeight + 18,
                 "Ruler should hide both line detail strips and return their height to the text panes")) {
        return 1;
    }
    rulerAction->setChecked(true);
    app.processEvents();
    if (!require(rulerAction->isChecked()
                     && leftRuler->isVisible() && rightRuler->isVisible()
                     && leftRuler->height() >= 22 && rightRuler->height() >= 22
                     && leftPreview->height() == leftPreviewHeight
                     && rightPreview->height() == rightPreviewHeight,
                 "Ruler should restore the measured default line detail strips")) {
        return 1;
    }
    const int measuredToolbarHeight = commandBar->sizeHint().height();
    toolbarAction->setChecked(false);
    app.processEvents();
    if (!require(toolbarAction->isCheckable() && !toolbarAction->isChecked()
                     && !commandBar->isVisible() && measuredToolbarHeight > 0
                     && menuBar->height() + topArea->height() + 2
                         == 128 - measuredToolbarHeight,
                 "Toolbar should hide the command bar and return its measured height to the text workspace")) {
        return 1;
    }
    fileInfoAction->setChecked(false);
    app.processEvents();
    if (!require(menuBar->height() + topArea->height() + 2
                     == 110 - measuredToolbarHeight,
                 "hidden Toolbar and File Info should compose without reserving either row")) {
        return 1;
    }
    fileInfoAction->setChecked(true);
    app.processEvents();
    toolbarAction->setChecked(true);
    app.processEvents();
    if (!require(toolbarAction->isChecked() && commandBar->isVisible()
                     && menuBar->height() + topArea->height() + 2 == 128,
                 "Toolbar should restore the measured default command area")) {
        return 1;
    }
    ignoreCase->setChecked(true);
    if (!require(!advancedOptions->isVisible()
                     && !copySectionLeftToRight->isVisible()
                     && !copySectionRightToLeft->isVisible()
                     && !toolbarCopy->isEnabled(),
                 "automatic text mode should keep rules collapsed by default")) {
        return 1;
    }
    advanced->click();
    app.processEvents();
    if (!require(advancedOptions->isVisible() && ignoreCase->isVisible(),
                 "text rules dialog should show general options when opened")) {
        return 1;
    }
    advanced->click();
    app.processEvents();
    int failures = 0;
    failures += !require(start->text() == QString::fromUtf8("重新比较"),
                         "text compare should expose the unified Recompare action");
    failures += !require(toolbarHome->toolButtonStyle() == Qt::ToolButtonTextBesideIcon
                              && toolbarSessions->toolButtonStyle() == Qt::ToolButtonTextBesideIcon
                              && toolbarSwap->toolButtonStyle() == Qt::ToolButtonTextBesideIcon,
                          "text toolbar should use the horizontal Beyond Compare button layout");
    failures += !require(toggleBookmark3Action->shortcut()
                             == QKeySequence(QStringLiteral("Ctrl+Shift+3"))
                         && goToBookmark3Action->shortcut()
                             == QKeySequence(QStringLiteral("Ctrl+3"))
                         && !toggleBookmark3Action->isEnabled()
                         && !goToBookmark3Action->isEnabled()
                         && !clearBookmarksAction->isEnabled()
                         && !alignWithAction->isEnabled()
                         && !isolateLinesAction->isEnabled()
                         && !undoManualAlignmentAction->isEnabled()
                         && !redoManualAlignmentAction->isEnabled()
                         && !clearManualAlignmentsAction->isEnabled(),
                         "numbered bookmarks and manual alignment actions should stay disabled before a document is loaded");
    const QString leftHistoryPath = directory.filePath(QStringLiteral("left_history.txt"));
    const QString rightHistoryPath = directory.filePath(QStringLiteral("right_history.txt"));
    failures += !require(writeFile(leftHistoryPath, QByteArray("Alpha\nhistory\nbeta\n"))
                         && writeFile(rightHistoryPath, QByteArray("alpha\nhistory\nbeta\n")),
                         "path history fixtures should be written");
    leftEdit->setEditText(leftHistoryPath);
    QMetaObject::invokeMethod(leftPathLine, "editingFinished", Qt::DirectConnection);
    rightEdit->setEditText(rightHistoryPath);
    QMetaObject::invokeMethod(rightPathLine, "editingFinished", Qt::DirectConnection);
    failures += !require(leftEdit->itemText(0) == leftHistoryPath
                         && rightEdit->itemText(0) == rightHistoryPath
                         && leftEdit->findText(leftPath, Qt::MatchFixedString) >= 0
                         && rightEdit->findText(rightPath, Qt::MatchFixedString) >= 0
                         && leftPathLine->cursorPosition() == 0
                         && rightPathLine->cursorPosition() == 0,
                         "manual edits should enter the bounded in-window path history");
    leftEdit->setEditText(leftPath);
    QMetaObject::invokeMethod(leftPathLine, "editingFinished", Qt::DirectConnection);
    rightEdit->setEditText(rightPath);
    QMetaObject::invokeMethod(rightPathLine, "editingFinished", Qt::DirectConnection);
    toolbarSwap->click();
    app.processEvents();
    failures += !require(leftEdit->currentText() == rightPath
                         && rightEdit->currentText() == leftPath
                         && leftEdit->findText(rightPath, Qt::MatchFixedString) >= 0
                         && rightEdit->findText(leftPath, Qt::MatchFixedString) >= 0
                         && dialog.windowTitle().startsWith(QStringLiteral("right.pas - ")),
                         "Swap Sides should update both editable path histories");
    toolbarSwap->click();
    app.processEvents();
    failures += !require(leftEdit->currentText() == leftPath
                         && rightEdit->currentText() == rightPath
                         && dialog.windowTitle().startsWith(QStringLiteral("left.pas - ")),
                         "second Swap Sides should restore the original text fixtures");
    if (!require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                 "text comparison should start through the dialog")) {
        return 1;
    }
    failures += !require(position->text() == QString::fromUtf8("正在比较"),
                         "text difference position should distinguish the running state");
    QMetaObject::invokeMethod(overflow->parent(), "syncOverflowActions", Qt::DirectConnection);
    bool hasRulesAction = false;
    bool hasCopyAction = false;
    for (QAction* action : overflow->menu()->actions()) {
        hasRulesAction = hasRulesAction
            || (action->isVisible() && action->text().contains(QString::fromUtf8("规则")));
        hasCopyAction = hasCopyAction
            || (action->isVisible() && action->text().contains(QString::fromUtf8("复制")));
    }
    const bool windowFrameCaptureMode = qEnvironmentVariableIsSet(
        "TEXT_UI_CAPTURE_WINDOW_FRAME");
    if (!windowFrameCaptureMode
        && (dialog.width() != 760 || dialog.height() != 480)) {
        std::cerr << "size: " << dialog.width() << "x" << dialog.height() << std::endl;
    }
    if (!windowFrameCaptureMode) {
        failures += !require(dialog.width() == 760 && dialog.height() == 480,
                              "text dialog should retain the requested 760x480 size");
    }
    failures += !require(dialog.windowTitle().startsWith(QStringLiteral("left.pas - "))
                          && dialog.windowTitle().contains(QString::fromUtf8("文本比较"))
                          && !dialog.windowTitle().contains(QStringLiteral("Compare"))
                          && !dialog.windowTitle().contains(QStringLiteral("Beyond Compare")),
                          "text dialog title should identify the left file and Compare view without copying Beyond Compare branding");
    failures += !require(!dialog.windowIcon().isNull(),
                          "text dialog title bar should reuse the Compare application icon");
    failures += !require(dialog.windowFlags().testFlag(Qt::FramelessWindowHint)
                          && customTitleBar->height() == 30
                          && customTitleBar->geometry().top() == 0
                          && customTitle->text() == dialog.windowTitle()
                          && customTitle->toolTip() == dialog.windowTitle()
                          && !customTitleIcon->pixmap().isNull()
                          && titleMinimize->text() == QString::fromUtf8("─")
                          && !titleClose->icon().isNull()
                          && titleMinimize->size() == QSize(46, 30)
                          && titleMaximize->size() == QSize(46, 30)
                          && titleClose->size() == QSize(46, 30)
                          && titleMinimize->geometry().left()
                              < titleMaximize->geometry().left()
                          && titleMaximize->geometry().left()
                              < titleClose->geometry().left()
                          && customTitleBar->styleSheet().isEmpty(),
                          "text dialog should replace the blue native caption with a themed custom title bar");
#ifdef Q_OS_WIN
    COLORREF captionColor = 0;
    COLORREF titleTextColor = 0;
    if (!dialog.windowFlags().testFlag(Qt::FramelessWindowHint)
        && readDwmColor(dialog, 35, &captionColor)
        && readDwmColor(dialog, 36, &titleTextColor)) {
        failures += !require(captionColor == RGB(240, 240, 240)
                              && titleTextColor == RGB(0, 0, 0),
                              "text dialog title bar should request the measured light native caption colors");
    }
#endif
    failures += !require(isInside(dialog, start) && isInside(dialog, overflow),
                          "760px text toolbar should keep Reload and overflow inside the dialog");
    failures += !require(!ignoreCase->isVisible(),
                          "760px text toolbar should keep advanced rules collapsed");
    failures += !require(leftBrowse->text().isEmpty() && rightBrowse->text().isEmpty()
                         && !leftBrowse->icon().isNull() && !rightBrowse->icon().isNull()
                         && leftBrowse->width() >= 24 && leftBrowse->width() <= 28
                         && leftBrowse->height() >= 22 && leftBrowse->height() <= 28
                         && rightBrowse->width() >= 24 && rightBrowse->width() <= 28
                         && rightBrowse->height() >= 22 && rightBrowse->height() <= 28
                         && leftPathSave->width() >= 20 && leftPathSave->width() <= 24
                         && leftPathSave->height() >= 22 && leftPathSave->height() <= 28
                         && rightPathSave->width() >= 20 && rightPathSave->width() <= 24
                         && rightPathSave->height() >= 22 && rightPathSave->height() <= 28
                         && !leftPathSave->isEnabled()
                         && !rightPathSave->isEnabled()
                         && !leftPathSave->icon().isNull()
                         && !rightPathSave->icon().isNull()
                         && leftPathSave->toolTip().contains(QString::fromUtf8("保存"))
                         && rightPathSave->toolTip().contains(QString::fromUtf8("保存"))
                         && leftPathSlot->text() == QStringLiteral("A")
                         && rightPathSlot->text() == QStringLiteral("B")
                         && leftPathSlot->width() >= 22 && leftPathSlot->width() <= 24
                         && rightPathSlot->width() >= 22 && rightPathSlot->width() <= 24
                         && leftEdit->height() >= 22 && leftEdit->height() <= 28
                         && rightEdit->height() >= 22 && rightEdit->height() <= 28
                         && leftEdit->isEditable()
                         && rightEdit->isEditable()
                         && leftEdit->count() >= 1
                         && rightEdit->count() >= 1
                         && leftEdit->itemText(0) == leftPath
                         && rightEdit->itemText(0) == rightPath
                         && leftEdit->maxCount() == 12
                         && rightEdit->maxCount() == 12
                         && leftEdit->property("compactPathCombo").toBool()
                         && rightEdit->property("compactPathCombo").toBool()
                         && leftEdit->styleSheet().isEmpty()
                         && rightEdit->styleSheet().isEmpty()
                         && leftPathLine->cursorPosition() == 0
                         && rightPathLine->cursorPosition() == 0
                         && leftMetadata->text().contains(QStringLiteral("Pascal Source"))
                         && rightMetadata->text().contains(QStringLiteral("Pascal Source"))
                         && leftMetadata->text().contains(QStringLiteral("· UTF-8 ·"))
                         && rightMetadata->text().contains(QStringLiteral("· UTF-8 ·"))
                         && leftMetadata->text().endsWith(QStringLiteral("· Unix"))
                         && rightMetadata->text().endsWith(QStringLiteral("· Unix"))
                         && leftPaneTitle->isHidden() && rightPaneTitle->isHidden(),
                         "text file headers should expose Beyond Compare style path slots and bounded file info");
    failures += !require(!editButton->isVisible(),
                          "760px text toolbar should keep legacy Edit outside the toolbar");
    failures += !require(hasRulesAction && hasCopyAction,
                          "collapsed Rules and Copy commands should remain in overflow");
    failures += !require(!leftEdit->isEnabled() && !rightEdit->isEnabled()
                         && !start->isEnabled() && cancel->isEnabled()
                         && !exportButton->isEnabled() && !editButton->isEnabled()
                         && progress->isVisible(),
                         "text inputs should lock while the worker is running");

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(5000);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QTimer poll;
    poll.setInterval(20);
    QObject::connect(&poll, &QTimer::timeout, [&]() {
        if (table->model()->rowCount() == 6 && start->isEnabled()) {
            loop.quit();
        }
    });
    timeout.start();
    poll.start();
    loop.exec();

    failures += !require(table->model()->rowCount() == 6 && start->isEnabled(),
                         "background text result should reach the table");
    failures += !require(!beforeRows.isEmpty() && beforeRows.size() == afterRows.size()
                         && beforeRows.last() == 0 && afterRows.last() == 6,
                         "model reset must expose old rows before installing comparison results");
    failures += !require(!progress->isVisible()
                         && statusIcon->isVisible()
                         && statusIcon->text() == QString::fromUtf8("≠")
                         && status->text() == QString::fromUtf8("2 个差异段")
                         && comparisonState->text() == QString::fromUtf8("差异")
                         && editMode->text() == QString::fromUtf8("实时编辑")
                         && loadTime->text().startsWith(QString::fromUtf8("用时 "))
                         && loadTime->text().endsWith(QString::fromUtf8(" 秒"))
                         && isInside(*statusBar, statusIcon)
                         && isInside(*statusBar, status)
                         && isInside(*statusBar, comparisonState)
                         && isInside(*statusBar, editMode)
                         && isInside(*statusBar, loadTime)
                         && statusIcon->geometry().right() < status->geometry().left()
                         && status->fontMetrics().horizontalAdvance(status->text())
                             <= status->contentsRect().width()
                         && comparisonState->fontMetrics().horizontalAdvance(
                                comparisonState->text())
                             <= comparisonState->contentsRect().width()
                         && editMode->fontMetrics().horizontalAdvance(editMode->text())
                             <= editMode->contentsRect().width()
                         && loadTime->fontMetrics().horizontalAdvance(loadTime->text())
                             <= loadTime->contentsRect().width()
                         && status->toolTip().contains(QString::fromUtf8("左右文本存在差异"))
                         && statusIcon->toolTip() == status->toolTip()
                         && statusIcon->accessibleDescription() == status->toolTip()
                         && status->accessibleDescription() == status->toolTip(),
                         "completed text status should use honest Beyond Compare style segments while preserving the full explanation");
    const QImage statusIconImage = statusIcon->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int statusIconRedPixels = 0;
    for (int y = 0; y < statusIconImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            statusIconImage.constScanLine(y));
        for (int x = 0; x < statusIconImage.width(); ++x) {
            const QColor pixelColor(pixels[x]);
            if (pixelColor.red() >= 180
                && pixelColor.green() <= 80
                && pixelColor.blue() <= 80) {
                ++statusIconRedPixels;
            }
        }
    }
    failures += !require(statusIconRedPixels > 0,
                          "text status should expose a red difference marker before the section count");
    const QImage statusImage = statusBar->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int statusBackgroundPixels = 0;
    for (int y = 0; y < statusImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            statusImage.constScanLine(y));
        for (int x = 0; x < statusImage.width(); ++x) {
            if (pixels[x] == lightTk.canvas.rgb() || pixels[x] == qRgb(240, 240, 240)) {
                ++statusBackgroundPixels;
            }
        }
    }
    failures += !require(statusBackgroundPixels
                              > statusImage.width() * statusImage.height() / 2,
                          "text status bar should use the measured light-gray segmented background");
    const bool darkMainPalette = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor expectedLeftOnlyBg = apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, darkMainPalette);
    bool leftDifferenceFullWidth = false;
    for (const QTextEdit::ExtraSelection& selection : leftPreview->extraSelections()) {
        leftDifferenceFullWidth = leftDifferenceFullWidth
            || (selection.cursor.blockNumber() == 1
                && selection.format.property(QTextFormat::FullWidthSelection).toBool()
                && selection.format.background().color() == expectedLeftOnlyBg
                && !selection.format.hasProperty(QTextFormat::ForegroundBrush));
    }
    bool rightMissingHatched = false;
    for (const QTextEdit::ExtraSelection& selection : rightPreview->extraSelections()) {
        rightMissingHatched = rightMissingHatched
            || (selection.cursor.blockNumber() == 1
                && selection.format.property(QTextFormat::FullWidthSelection).toBool()
                && selection.format.background().style() == Qt::BDiagPattern);
    }
    failures += !require(!leftPreview->isReadOnly() && !rightPreview->isReadOnly()
                         && leftPreview->toPlainText() == QString::fromUtf8(leftTextFixture)
                         && rightPreview->toPlainText() == QString::fromUtf8(expectedRightPreview)
                         && !leftPreview->extraSelections().isEmpty()
                         && !rightPreview->extraSelections().isEmpty()
                         && leftDifferenceFullWidth && rightMissingHatched
                         && leftPreview->textCursor().blockNumber() == 1
                         && position->text().contains(QString::fromUtf8("差异 1 / 6")),
                         "main text workspace should enter live-edit mode with full-width differences and hatched missing-side row");

    textui_test::TextNavContext navCtx{
        app,
        dialog,
        leftPath,
        rightPath,
        leftTextFixture,
        rightTextFixture,
        windowFrameCaptureMode,
        advanced,
        start,
        exportButton,
        editButton,
        status,
        comparisonState,
        editMode,
        loadTime,
        menuBar,
        position,
        detail,
        previousDifference,
        nextDifference,
        differenceList,
        overflow,
        table,
        leftPreview,
        rightPreview,
        overview,
        gutter,
        leftLineNumbers,
        rightLineNumbers,
        leftPane,
        rightPane,
        mainContent,
        topArea,
        detailArea,
        statusBar,
        filterAll,
        filterDifferences,
        filterSame,
        filterContext,
        filterMinor,
        toolbarHome,
        toolbarSessions,
        toolbarSwap,
        toolbarCopy,
        copySectionLeftToRight,
        copySectionRightToLeft,
        encodingCapsule,
        copyRightAction,
        copyLeftAction,
        previousDifferenceAction,
        nextDifferenceAction,
        hexDetailsAction,
        alignmentDetailsAction,
        toggleBookmark3Action,
        goToBookmark3Action,
        toggleBookmark4Action,
        clearBookmarksAction,
        alignWithAction,
        isolateLinesAction,
        undoManualAlignmentAction,
        redoManualAlignmentAction,
        clearManualAlignmentsAction,
        fileInfoAction,
        thumbnailAction,
        lineNumbersAction,
        visibleWhitespaceAction,
        syntaxHighlightingAction,
        wordWrapAction,
        rulerAction,
        toolbarAction,
        textDetailsAction,
        leftLineDetail,
        rightLineDetail,
        leftRuler,
        rightRuler,
        leftRulerPosition,
        rightRulerPosition,
        leftRulerFormat,
        rightRulerFormat,
        leftSyntaxHighlighter,
        rightSyntaxHighlighter,
        beforeRows,
        afterRows
    };
    textui_test::runTextNavAndAlignmentTests(navCtx, failures);
    textui_test::runTextEditingAndPatchTests(app, directory, leftPath, rightPath, windowFrameCaptureMode, failures);
    textui_test::runTextAdvancedAndSemanticTests(app, directory, failures);

    if (failures == 0) {
        std::cout << "All text compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
