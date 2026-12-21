#ifndef TEXTCOMPAREDIALOG_H
#define TEXTCOMPAREDIALOG_H

#include "textcomparer.h"
#include "texttask.h"
#include "texteditfile.h"
#include "iworkflowpage.h"
#include "workflowux.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QPair>

class QAction;
class QEvent;
namespace comparetask {
class AsyncTaskHost;
}
class TextResultModel;
class DiffOverviewWidget;
class TextDiffGutter;
class TextPreviewEdit;
class TextTitle;
class TextSyntaxHighlighter;
class TextFindBar;
class TextAlignController;
struct TextCompareUiCtx;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QFrame;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QShowEvent;
class QSpinBox;
class QStackedWidget;
class StructuredTreePanel;
class QTableView;
class QTimer;
class QToolButton;

struct TextManualAlignment {
    enum Kind {
        AlignLines,
        IsolateLeftLines,
        IsolateRightLines
    };

    Kind kind = AlignLines;
    quint64 firstLineA = 0;
    quint64 lastLineA = 0;
    quint64 firstLineB = 0;
    quint64 lastLineB = 0;

    bool operator==(const TextManualAlignment& other) const
    {
        return kind == other.kind
            && firstLineA == other.firstLineA
            && lastLineA == other.lastLineA
            && firstLineB == other.firstLineB
            && lastLineB == other.lastLineB;
    }
};

class TextCompareDialog : public QDialog, public IWorkflowPage {
    Q_OBJECT

public:
    TextCompareDialog(const QString& leftPath,
                      const QString& rightPath,
                      QWidget* parent = 0,
                      const workflowux::AppMenus& appMenus = {});
    ~TextCompareDialog();
    bool canRecompare() const override;
    bool isComparisonRunning() const;
    void requestCancel() override;
    comparetask::TaskState taskState() const;
    const texttask::TextTaskRequest& activeTaskRequest() const { return activeTaskRequest_; }
    void setDropStatus(const QString& message) override;
    void dropFiles(const QStringList& paths, QWidget* target, const QPointF& position);
    void recompare();
    QString inputPath(bool rightSide) const;
    void setInputPath(bool rightSide, const QString& path);
    void setInputOrigin(bool rightSide, texttask::TextInputOrigin origin);
    void setSessionOrigin(texttask::TextSessionOrigin origin);
    void setSession(const QString& sessionId);
    texttask::TextSessionState sessionState() const;
    bool restoreSessionState(const texttask::TextSessionState& state,
                             QString* error = 0);
    bool hasUnsavedChanges() const override;
    bool saveUnsavedChanges() override { return saveDirty(); }
    QString workflowId() const override { return QStringLiteral("text"); }
    bool isBusy() const override { return isComparisonRunning(); }
    QJsonObject workflowSessionState() const override;
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override;
    void setWorkflowSessionId(const QString& sessionId) override { setSession(sessionId); }
    void onRestoredFromPersistence(bool isWorkspace) override
    {
        setSessionOrigin(isWorkspace
                             ? texttask::TextSessionOrigin::WorkspaceRestore
                             : texttask::TextSessionOrigin::SavedSession);
    }
    void applyPreferences() override;
    bool triggerRecompare() override { recompare(); return true; }
    bool rejectBusyDrop() override;
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override;
    bool supportsPrint() const override { return true; }
    void printWorkflowPreview() override { printPreview(); }
    void promptWorkflowExportPdf() override { promptExportPdf(); }
    void bindHostSignals(QObject* receiver,
                         const std::function<void()>& onInputsChanged,
                         const std::function<void()>& onBusyChanged,
                         const std::function<void()>& onDirtyChanged) override;
    bool openWorkflowPair(const QString& leftPath,
                          const QString& rightPath,
                          bool autoStart = true) override
    {
        Q_UNUSED(autoStart);
        openPair(leftPath, rightPath);
        return true;
    }
    bool previewWorkflowSingleSide(bool rightSide, const QString& path) override
    {
        previewSingleSide(rightSide, path);
        return true;
    }
    bool enterWorkflowClipboardMode() override
    {
        enterClipboardMode();
        return true;
    }
    bool saveDirty();
    void openPair(const QString& leftPath, const QString& rightPath);
    void previewSingleSide(bool rightSide, const QString& path);
    QVector<QPair<int, quint64> > textBookmarks() const;
    void setTextBookmarks(const QVector<QPair<int, quint64> >& bookmarks);
    void stepBookmark(int delta);
    int manualAlignmentCount() const;
    QVector<TextManualAlignment> manualAlignments() const;
    void setManualAlignments(const QVector<TextManualAlignment>& alignments);
    bool exportUnifiedPatchTo(const QString& patchPath,
                              int contextLines = 3,
                              QString* error = nullptr) const;
    bool applyUnifiedPatchFromText(const QString& patchText,
                                   bool targetRightSide,
                                   bool reverse = false,
                                   QString* error = nullptr);
    void enterClipboardMode();
    bool pasteClipboard(bool rightSide);
    void compareClipboard();
    bool setBufferText(bool rightSide,
                       const QString& content,
                       bool fromClipboard = false);
    bool saveInlineTo(bool rightSide, const QString& path);
    bool canPrint() const;
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;
    bool exportNormalizedFiles(const QString& leftOutPath,
                               const QString& rightOutPath,
                               QString* error = nullptr) const;
    void promptExportNormalized();
    void stepInlineDifference(int delta);
    int currentInlineSegmentIndex() const { return currentInlineIndex_; }
    int inlineSegmentCount() const;

signals:
    void openOffsetsRequested(const QString& leftPath,
                              const QString& rightPath,
                              quint64 offsetA,
                              quint64 offsetB);
    void openTextMergeRequested(const QString& leftPath,
                                const QString& rightPath);
    void sessionStateChanged();
    void inlineDirtyChanged(bool dirty);
    void textBookmarksChanged();
    void taskStateChanged(const QString& taskId,
                          const QString& sessionId,
                          quint64 generation,
                          comparetask::TaskState state);
    void recompareAvailabilityChanged();

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void browseLeft();
    void browseRight();
    void openEditor();
    void saveInlineLeft();
    void saveInlineRight();
    void recompareInlineText();
    void recompareInlineAsync();
    void startCompare();
    void cancelCompare();
    void updateTaskState(comparetask::TaskState state);
    void updateProgress(const textcompare::TextProgress& progress);
    void handleTaskState(const QString& taskId,
                         const QString& sessionId,
                         quint64 generation,
                         comparetask::TaskState state);
    void handleTaskProgress(const QString& taskId,
                            const QString& sessionId,
                            quint64 generation,
                            const textcompare::TextProgress& progress);
    void handleTaskResult(const texttask::TextTaskResult& result);
    void comparisonCompleted(bool equal,
                             bool maxDifferencesReached,
                             quint64 differencesFound,
                             const QVector<textcompare::TextDifference>& differences);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);
    void exportReport();
    void openSelectedOffset(int row, int column);

private:
    void setRunning(bool running);
    textcompare::TextCompareOptions currentOptions() const;
    void showDifferencePreview(int row, bool moveCursor = true);
    bool loadPreviewDocuments();
    void applyDifferenceHighlights(int row, bool moveCursor = true);
    void refreshViewportHighlights();
    void invalidateInlineDiffCache();
    void syncLineEndingsToPreviews();
    void scheduleWrapHeightSync();
    void syncSoftWrapHeights();
    void syncWrappedVerticalScroll(TextPreviewEdit* src, TextPreviewEdit* dst);
    void setInlineNavigationPending(bool pending);
    void requestLargeFileWindowForRow(int row);
    void requestLargeFileWindowAtOffset(quint64 offsetA, quint64 offsetB, quint64 lineHintA, quint64 lineHintB, int highlightRow);
    void launchLargeFileWindowWorker(quint64 gen, quint64 offsetA, quint64 offsetB, quint64 lineHintA, quint64 lineHintB, int highlightRow);
    void cancelLargeFileWindow();
    void applyPreviewFilter(int filter);
    void updateOverviewViewport();
    void setLineDetails(int row);
    QPair<int, int> currentDifferenceSection() const;
    void applyCurrentSectionCopy(bool leftToRight);
    void recompareIfReady();
    void syncCursorStatus(TextPreviewEdit* editor);
    void populateEditorContextMenu(TextPreviewEdit* editor, QMenu* menu, int blockNumber);
    bool confirmDiscardInlineEdits(const QString& actionLabel);
    void attachAutoLiveEdit(bool equal);
    void applyHunkInline(int row, bool leftToRight);
    void copySelectedLinesInline(bool leftToRight);
    void showFindBar(bool withReplace = false);
    void runFind(bool backwards);
    void runReplace(bool replaceAll);
    void updateFindMatchSummary();
    void updateStructuredUi();
    void toggleStructuredTreeMode(bool enabled);
    bool reloadStructuredTree();
    bool saveStructuredTreeSide(bool rightSide);
    bool isStructuredTreeActive() const { return structuredTreeMode_ && structuredTreePanel_; }
    void updateInlineNavControls();
    void focusCurrentInlineSegment();
    void copyCurrentInlineSegment(bool leftToRight);
    void editCurrentDetailLine(bool rightSide);
    void saveInlineWithFormat(bool rightSide);
    void goToLinePrompt();
    void updateCopyActions();
    QString pathText(const QComboBox* combo) const;
    void setPathText(QComboBox* combo, const QString& path);
    void updateWindowTitle();
    void rememberPath(QComboBox* combo, const QString& path);
    void rememberCurrentPaths();
    bool loadInlineDocuments();
    void enterInlineBuffers();
    void leaveInline();
    bool saveInlineSide(textedit::TextDocumentSnapshot* snapshot,
                        TextPreviewEdit* editor,
                        const QString& sideName);
    bool hasInlineChanges() const;
    void scheduleInlineRecompare();
    void runInlineRecompare(bool forceRebuildDocs, bool resetUndo, bool preserveCursor);
    void applyInlineCompareResult(const textcompare::TextCompareResult& result,
                                  bool forceRebuildDocs,
                                  bool resetUndo,
                                  bool preserveCursor);
    void invalidateInlineDifferences();
    void setInlineDirty();
    void mapDiff();
    void updateInlineOverview();
    quint64 currentBookmarkLine() const;
    void toggleTextBookmark(int number);
    void goToBookmark(int number);
    void clearTextBookmarks(bool showStatus);
    void syncBookmarks();
    void markBookmarks();
    QPair<quint64, quint64> selectedRange(TextPreviewEdit* preview) const;
    TextPreviewEdit* focusedPreview() const;
    void beginManualAlignment();
    bool completeManualAlignment(bool targetIsLeft, quint64 targetLine);
    void isolateSelectedLines();
    void undoManualAlignment();
    void redoManualAlignment();
    void clearAlignAll();
    void clearAlign();
    bool manualAlignmentConflicts(const TextManualAlignment& alignment) const;
    void buildAlignPreview();
    void syncAlign();
    void markAlign();
    void setupV63Actions(QMenu* fileMenu,
                         QMenu* editMenu,
                         QMenu* searchMenu,
                         QHBoxLayout* advancedRow3);
    void setupEncodingControls(QMenu* fileMenu, workflowux::ShellStatus* statusBar);
    void refreshEncodingLabels();
    void setEncodingOverride(int sideMask, const QString& encodingKey);
    void syncV63RunningState(bool running);
    bool currentTextPairForPatch(QString* leftTextOut,
                                 QString* rightTextOut,
                                 QString* error = nullptr) const;
    void openExportPatchDialog();
    void openApplyPatchDialog();
    void openRulePresetsDialog();
    void updateRulerFormatLabels();
    void saveManualAlignmentsToJson(QJsonObject* state) const;
    void restoreManualAlignmentsFromJson(const QJsonObject& state);
    void maybeClearAlignForCompare();
    void buildWorkspaceLayout(TextCompareUiCtx* ctx, const workflowux::AppMenus& appMenus);
    void buildMenusAndShell(TextCompareUiCtx* ctx, const workflowux::AppMenus& appMenus);
    void connectDialogSignals(const TextCompareUiCtx& ctx);

    QComboBox* leftEdit_;
    QComboBox* rightEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QCheckBox* ignoreWhitespaceCheck_;
    QCheckBox* ignoreLeadWsCheck_;
    QCheckBox* ignoreInnerWsCheck_;
    QCheckBox* ignoreTrailWsCheck_;
    QCheckBox* ignoreCaseCheck_;
    QCheckBox* compareEolCheck_;
    QCheckBox* ignoreCommentsCheck_;
    bool ignoreStrings_ = false;
    bool ignoreNumbers_ = false;
    bool ignoreIdentifiers_ = false;
    bool ignorePreprocessor_ = false;
    QCheckBox* orphansImportantCheck_;
    QLineEdit* ignoreRegexEdit_;
    QLineEdit* replacementRulesEdit_;
    QCheckBox* detectMovedCheck_;
    QComboBox* structuredFormatCombo_;
    QComboBox* alignModeCombo_;
    QSpinBox* skewSpin_;
    QCheckBox* closenessCheck_;
    QCheckBox* neverAlignCheck_;
    QSpinBox* maxDifferencesSpin_;
    QCheckBox* stopAtMaxCheck_;
    TextTitle* titleBar_;
    QToolButton* advancedButton_;
    QWidget* advancedWidget_;
    QToolButton* homeButton_;
    QToolButton* sessionsButton_;
    QToolButton* startButton_;
    QAction* recompareAction_ = nullptr;
    QAction* cancelAction_ = nullptr;
    QAction* previousSectionAction_ = nullptr;
    QAction* nextSectionAction_ = nullptr;
    QAction* swapAction_ = nullptr;
    QAction* filterActions_[4] = {};
    QPushButton* cancelButton_;
    QPushButton* exportButton_;
    QPushButton* editButton_;
    QToolButton* leftSaveButton_;
    QToolButton* rightSaveButton_;
    TextFindBar* findBar_ = nullptr;
    QFrame* detailArea_ = nullptr;
    QPlainTextEdit* detailAlignView_ = nullptr;
    QToolButton* prevInlineDiffButton_ = nullptr;
    QToolButton* nextInlineDiffButton_ = nullptr;
    QToolButton* copyInlineLeftToRightButton_ = nullptr;
    QToolButton* copyInlineRightToLeftButton_ = nullptr;
    QToolButton* editDetailLeftButton_ = nullptr;
    QToolButton* editDetailRightButton_ = nullptr;
    QLabel* inlineDiffPosLabel_ = nullptr;
    QAction* prevInlineDiffAction_ = nullptr;
    QAction* nextInlineDiffAction_ = nullptr;
    QLabel* structuredBadgeLabel_ = nullptr;
    QToolButton* structuredTreeToggle_ = nullptr;
    QAction* structuredTreeToggleAction_ = nullptr;
    QStackedWidget* viewStack_ = nullptr;
    StructuredTreePanel* structuredTreePanel_ = nullptr;
    bool structuredTreeMode_ = false;
    bool structuredTreeSaved_ = false;
    QPushButton* exportNormalizedButton_ = nullptr;
    QAction* exportNormalizedAction_ = nullptr;
    QAction* undoEditAction_ = nullptr;
    QAction* redoEditAction_ = nullptr;
    QAction* copySelectionToRightAction_ = nullptr;
    QAction* copySelectionToLeftAction_ = nullptr;
    QToolButton* previousDifferenceButton_;
    QToolButton* nextDifferenceButton_;
    QPushButton* differenceListButton_;
    QProgressBar* progressBar_;
    QLabel* statusIconLabel_;
    QLabel* statusLabel_;
    QLabel* comparisonStateLabel_;
    QLabel* editModeLabel_;
    QLabel* encodingLabel_;
    QLabel* loadTimeLabel_;
    QLabel* differencePositionLabel_;
    QLabel* differenceDetailLabel_;
    QLabel* leftMetadataLabel_;
    QLabel* rightMetadataLabel_;
    QLabel* leftLineDetailLabel_;
    QLabel* rightLineDetailLabel_;
    QWidget* leftRulerWidget_;
    QWidget* rightRulerWidget_;
    QLabel* leftRulerLabel_;
    QLabel* rightRulerLabel_;
    QLabel* leftRulerFormatLabel_;
    QLabel* rightRulerFormatLabel_;
    QToolButton* allFilterButton_;
    QToolButton* differencesFilterButton_;
    QToolButton* sameFilterButton_;
    QToolButton* contextFilterButton_;
    QToolButton* minorDifferencesButton_;
    QToolButton* copyButton_;
    QAction* copyToRightAction_;
    QAction* copyToLeftAction_;
    QAction* previousDifferenceAction_;
    QAction* nextDifferenceAction_;
    QAction* hexDetailsAction_;
    QAction* alignmentDetailsAction_;
    QVector<QAction*> toggleBookmarkActions_;
    QVector<QAction*> goToBookmarkActions_;
    QAction* clearBookmarksAction_;
    QAction* alignWithAction_;
    QAction* isolateLinesAction_;
    QAction* undoManualAlignmentAction_;
    QAction* redoManualAlignmentAction_;
    QAction* clearManualAlignmentsAction_;
    QAction* pasteLeftAction_ = nullptr;
    QAction* pasteRightAction_ = nullptr;
    QAction* compareClipAction_ = nullptr;
    QToolButton* swapButton_;
    TextPreviewEdit* leftPreview_;
    TextPreviewEdit* rightPreview_;
    TextAlignController* alignController_ = nullptr;
    TextSyntaxHighlighter* leftSyntaxHighlighter_;
    TextSyntaxHighlighter* rightSyntaxHighlighter_;
    DiffOverviewWidget* overview_;
    TextDiffGutter* gutter_;
    QTableView* table_;
    TextResultModel* model_;
    comparetask::AsyncTaskHost* compareTaskHost_;
    texttask::TextTaskRequest activeTaskRequest_;
    QString taskSessionId_;
    texttask::TextInputOrigin leftInputOrigin_ = texttask::TextInputOrigin::Unknown;
    texttask::TextInputOrigin rightInputOrigin_ = texttask::TextInputOrigin::Unknown;
    texttask::TextSessionOrigin sessionOrigin_ = texttask::TextSessionOrigin::Live;
    QString currentTaskSessionId_;
    QString currentTaskId_;
    comparetask::TaskState taskState_ = comparetask::TaskState::Created;
    bool taskResultHandled_ = false;
    quint64 taskGeneration_ = 0;
    QTimer* inlineRecompareTimer_;
    textedit::TextDocumentSnapshot inlineLeftSnapshot_;
    textedit::TextDocumentSnapshot inlineRightSnapshot_;
    QElapsedTimer compareTimer_;
    QString comparedLeftPath_;
    QString comparedRightPath_;
    textcompare::TextCompareOptions comparedOptions_;
    quint64 differencesFound_;
    bool maxDifferencesReached_;
    QVector<textcompare::TextDifference> differences_;
    QVector<int> differenceBlockA_;
    QVector<int> differenceBlockB_;
    QMap<int, quint64> textBookmarks_;
    QVector<TextManualAlignment> manualAlignments_;
    QVector<QVector<TextManualAlignment> > manualAlignmentUndo_;
    QVector<QVector<TextManualAlignment> > manualAlignmentRedo_;
    QPair<quint64, quint64> pendingManualAlignmentRange_;
    bool pendingAlignLeft_;
    bool manualAlignmentPending_;
    bool comparisonAvailable_;
    bool previewDocumentsLoaded_;
    bool overviewUsesPreviewLines_;
    bool synchronizingPreviewScroll_;
    bool inlineEditing_;
    bool applyingInlineDocument_;
    int currentDifference_;
    int previewFilter_;
    bool lastFocusedRight_ = false;
    textcompare::InlineDifference currentInlineDiff_;
    int currentInlineIndex_ = -1;
    textcompare::StructuredFormat activeStructuredFormat_ = textcompare::StructuredFormat::None;
    QString normalizedLeftText_;
    QString normalizedRightText_;
    QAction* printPreviewAction_ = nullptr;
    QAction* exportPdfAction_ = nullptr;
    QAction* exportPatchAction_ = nullptr;
    QAction* applyPatchAction_ = nullptr;
    QAction* rulePresetsAction_ = nullptr;
    QPushButton* rulePresetsButton_ = nullptr;
    QAction* nextBookmarkAction_ = nullptr;
    QAction* prevBookmarkAction_ = nullptr;
    bool preserveManualAlignmentsOnNextCompare_ = false;
    bool navigatingDifference_ = false;
    bool inlineRecomparePending_ = false;
    QHash<int, textcompare::InlineDifference> inlineDiffCache_;
    QVector<quint8> sourceLineEndingsLeft_;
    QVector<quint8> sourceLineEndingsRight_;
    QAction* showLineEndingsAction_ = nullptr;
    QAction* wordWrapAction_ = nullptr;
    QTimer* wrapSyncTimer_ = nullptr;
    struct PendingLargeWindow {
        quint64 offsetA = 0;
        quint64 offsetB = 0;
        quint64 lineHintA = 0;
        quint64 lineHintB = 0;
        int highlightRow = -1;
    };
    comparetask::AsyncTaskHost* largeWindowHost_ = nullptr;
    quint64 largeWindowGen_ = 0;
    bool hasPendingLargeWindow_ = false;
    PendingLargeWindow pendingLargeWindow_;
    int largeWindowHighlightRow_ = -1;
    int largeWindowTargetBlockA_ = -1;
    int largeWindowTargetBlockB_ = -1;
    int lastWrapScrollVal_ = 0;
    QString leftEncodingOverride_;
    QString rightEncodingOverride_;
    bool previewReadOnlyFallback_ = false;
    QToolButton* encodingButton_ = nullptr;
    QAction* fileInfoAction_ = nullptr;
    QToolButton* fileInfoButton_ = nullptr;
};

#endif // TEXTCOMPAREDIALOG_H
