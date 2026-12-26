#ifndef TEXTCOMPAREPAGE_H
#define TEXTCOMPAREPAGE_H

#include "iworkflowpage.h"
#include "textcomparer.h"
#include "textcomparemenubar.h"
#include "textcomparewidgets.h"
#include "textsessioncodec.h"
#include "texttask.h"
#include "workflowux.h"

#include <QWidget>
#include <QJsonObject>
#include <QPair>
#include <QVector>
#include <memory>

class DiffOverviewWidget;
class QAction;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QEvent;
class QLabel;
class QLineEdit;
class QMenu;
class QProgressBar;
class QPushButton;
class QShowEvent;
class QSpinBox;
class QTableView;
class QTimer;
class QToolButton;
class TextAlignController;
class TextCompareTaskRunner;
class TextDiffGutter;
class TextEditController;
class TextFindBar;
class TextPreviewEdit;
class TextMinimapWidget;
class TextResultModel;
class TextStructuredBridge;
class TextTitle;
class TextVisualHighlighter;
namespace textwindow { struct TextWindowSlice; }

class TextComparePage : public QWidget, public IWorkflowPage, public IClipboardWorkflowPage {
    Q_OBJECT

public:
    TextComparePage(const QString& leftPath,
                      const QString& rightPath,
                      QWidget* parent = 0,
                      const workflowux::AppMenus& appMenus = {});
    ~TextComparePage();

    bool canRecompare() const override;
    bool isComparisonRunning() const;
    void requestCancel() override;
    comparetask::TaskState taskState() const;
    const texttask::TextTaskRequest& activeTaskRequest() const;
    void setDropStatus(const QString& message) override;
    void dropFiles(const QStringList& paths, QWidget* target, const QPointF& position);
    void recompare();
    QString inputPath(bool rightSide) const;
    void setInputPath(bool rightSide, const QString& path);
    void setInputOrigin(bool rightSide, texttask::TextInputOrigin origin);
    void setSessionOrigin(texttask::TextSessionOrigin origin);
    void setSession(const QString& sessionId);
    texttask::TextSessionState sessionState() const;
    bool restoreSessionState(const texttask::TextSessionState& state, QString* error = 0);
    bool hasUnsavedChanges() const override;
    bool saveUnsavedChanges() override { return saveDirty(); }
    QString workflowId() const override { return workflowid::id(workflowid::kText); }
    bool isBusy() const override { return isComparisonRunning(); }
    QJsonObject workflowSessionState() const override;
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override;
    void setWorkflowSessionId(const QString& sessionId) override { setSession(sessionId); }
    void onRestoredFromPersistence(bool isWorkspace) override
    {
        setSessionOrigin(isWorkspace ? texttask::TextSessionOrigin::WorkspaceRestore
                                     : texttask::TextSessionOrigin::SavedSession);
    }
    void applyPreferences() override;
    bool triggerRecompare() override { recompare(); return true; }
    bool rejectBusyDrop() override;
    bool handleDropPaths(const QStringList& paths, QWidget* target, const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override;
    bool supportsPrint() const override { return true; }
    void printWorkflowPreview() override { printPreview(); }
    void promptWorkflowExportPdf() override { promptExportPdf(); }
    void bindHostSignals(QObject* receiver,
                         const std::function<void()>& onInputsChanged,
                         const std::function<void()>& onBusyChanged,
                         const std::function<void()>& onDirtyChanged) override;
    void bindDocumentSavedSignal(QObject* receiver,
                                 const std::function<void()>& onSaved) override;
    bool openWorkflowPair(const QString& leftPath, const QString& rightPath, bool autoStart = true) override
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
    bool enterWorkflowClipboardMode() override { enterClipboardMode(); return true; }
    bool saveDirty();
    void openPair(const QString& leftPath, const QString& rightPath);
    void previewSingleSide(bool rightSide, const QString& path);
    QVector<QPair<int, quint64>> textBookmarks() const;
    void setTextBookmarks(const QVector<QPair<int, quint64>>& bookmarks);
    void stepBookmark(int delta);
    int manualAlignmentCount() const;
    QVector<TextManualAlignment> manualAlignments() const;
    void setManualAlignments(const QVector<TextManualAlignment>& alignments);
    bool exportUnifiedPatchTo(const QString& patchPath, int contextLines = 3, QString* error = nullptr) const;
    bool applyUnifiedPatchFromText(const QString& patchText, bool targetRightSide,
                                   bool reverse = false, QString* error = nullptr);
    void enterClipboardMode();
    bool pasteClipboard(bool rightSide);
    void compareClipboard();
    bool setBufferText(bool rightSide, const QString& content, bool fromClipboard = false);
    bool saveInlineTo(bool rightSide, const QString& path);
    bool canPrint() const;
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;
    Q_INVOKABLE void handleTaskState(const QString& taskId, const QString& sessionId,
                                     quint64 generation, comparetask::TaskState state);
    Q_INVOKABLE void handleTaskProgress(const QString& taskId, const QString& sessionId,
                                        quint64 generation, const textcompare::TextProgress& progress);
    Q_INVOKABLE void handleTaskResult(const texttask::TextTaskResult& result);
    Q_INVOKABLE void comparisonFailed(const QString& error);
    bool exportNormalizedFiles(const QString& leftOutPath, const QString& rightOutPath,
                               QString* error = nullptr) const;
    void promptExportNormalized();
    void stepInlineDifference(int delta);
    int currentInlineSegmentIndex() const;
    int inlineSegmentCount() const;

signals:
    void openOffsetsRequested(const QString& leftPath, const QString& rightPath,
                              quint64 offsetA, quint64 offsetB);
    void openTextMergeRequested(const QString& leftPath, const QString& rightPath);
    void sessionStateChanged();
    void inlineDirtyChanged(bool dirty);
    void documentSaved();
    void textBookmarksChanged();
    void taskStateChanged(const QString& taskId, const QString& sessionId,
                          quint64 generation, comparetask::TaskState state);
    void recompareAvailabilityChanged();

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void browseLeft();
    void browseRight();
    void openEditor();
    void startCompare();
    void cancelCompare();
    void exportReport();
    void openSelectedOffset(int row, int column);

private:
    void setRunning(bool running);
    textcompare::TextCompareOptions currentOptions() const;
    void showDifferencePreview(int row, bool moveCursor = true);
    bool loadPreviewDocuments(bool deferPopulateIfEditable = false,
                              bool* deferredForAutoLive = nullptr);
    void applyDifferenceHighlights(int row, bool moveCursor = true);
    void refreshViewportHighlights();
    void scheduleWrapHeightSync();
    void setInlineNavigationPending(bool pending);
    void applyPreviewFilter(int filter);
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
    void copyCurrentInlineSegment(bool leftToRight);
    void editCurrentDetailLine(bool rightSide);
    void saveInlineSideWithUi(bool rightSide);
    void saveInlineWithFormat(bool rightSide);
    void toggleStructuredTreeMode(bool enabled);
    bool reloadStructuredTree();
    bool saveStructuredTreeSide(bool rightSide);
    bool loadInlineDocumentsWithUi();
    void leaveInline();
    void setInlineDirty();
    void scheduleInlineRecompare();
    void runInlineRecompare(bool forceRebuildDocs, bool resetUndo, bool preserveCursor);
    void applyInlineCompareResult(const textcompare::TextCompareResult& result,
                                  bool forceRebuildDocs, bool resetUndo, bool preserveCursor,
                                  bool keepInlineCache = false);
    void invalidateInlineDifferences();
    void updateInlineOverview();
    void updateCopyActions();
    void syncBookmarks();
    void goToBookmark(int number);
    void clearTextBookmarks(bool showStatus);
    void syncAlign();
    void buildAlignPreview();
    void refreshEncodingLabels();
    void setEncodingOverride(int sideMask, const QString& encodingKey);
    QString pathText(const QComboBox* combo) const;
    void setPathText(QComboBox* combo, const QString& path);
    void updateWindowTitle();
    void rememberCurrentPaths();
    void handleComparisonCompleted(bool equal, bool maxDiffReached, quint64 diffFound,
                                   const QVector<textcompare::TextDifference>& diffs,
                                   const QString& notice);
    void handleLargeWindowLoaded(const textwindow::TextWindowSlice& leftSlice,
                                 const textwindow::TextWindowSlice& rightSlice,
                                 int highlightRow);

    TextCompareTaskRunner* taskRunner_ = nullptr;
    std::unique_ptr<TextEditController> edit_;
    std::unique_ptr<TextVisualHighlighter> visual_;
    std::unique_ptr<TextStructuredBridge> structured_;

    QComboBox *leftEdit_ = nullptr, *rightEdit_ = nullptr,
              *structuredFormatCombo_ = nullptr, *alignModeCombo_ = nullptr;
    QPushButton *leftButton_ = nullptr, *rightButton_ = nullptr,
                *cancelButton_ = nullptr, *exportButton_ = nullptr, *editButton_ = nullptr,
                *differenceListButton_ = nullptr, *exportNormalizedButton_ = nullptr,
                *rulePresetsButton_ = nullptr;
    QCheckBox *ignoreWhitespaceCheck_ = nullptr, *ignoreLeadWsCheck_ = nullptr,
              *ignoreInnerWsCheck_ = nullptr, *ignoreTrailWsCheck_ = nullptr,
              *ignoreCaseCheck_ = nullptr, *compareEolCheck_ = nullptr,
              *ignoreCommentsCheck_ = nullptr, *orphansImportantCheck_ = nullptr,
              *detectMovedCheck_ = nullptr, *closenessCheck_ = nullptr,
              *neverAlignCheck_ = nullptr, *stopAtMaxCheck_ = nullptr;
    bool ignoreStrings_ = false, ignoreNumbers_ = false,
         ignoreIdentifiers_ = false, ignorePreprocessor_ = false;
    QLineEdit *ignoreRegexEdit_ = nullptr, *replacementRulesEdit_ = nullptr;
    QSpinBox *skewSpin_ = nullptr, *maxDifferencesSpin_ = nullptr;
    TextTitle* titleBar_ = nullptr;
    QWidget* advancedWidget_ = nullptr;
    SessionRulesDialog* rulesDialog_ = nullptr;
    EmptyStateOverlay* emptyOverlay_ = nullptr;
    textcomparewidgets::MetaBarChips metaChips_;
    QToolButton *advancedButton_ = nullptr, *structuredTreeToggle_ = nullptr,
                *homeButton_ = nullptr, *sessionsButton_ = nullptr, *startButton_ = nullptr,
                *leftSaveButton_ = nullptr, *rightSaveButton_ = nullptr,
                *previousDifferenceButton_ = nullptr, *nextDifferenceButton_ = nullptr,
                *allFilterButton_ = nullptr, *differencesFilterButton_ = nullptr,
                *sameFilterButton_ = nullptr, *contextFilterButton_ = nullptr,
                *minorDifferencesButton_ = nullptr, *copyButton_ = nullptr,
                *swapButton_ = nullptr, *encodingButton_ = nullptr, *fileInfoButton_ = nullptr;
    TextCompareMenuActions acts_;
    TextCompareMenuBar* menuBar_ = nullptr;
    TextFindBar* findBar_ = nullptr;
    QProgressBar* progressBar_ = nullptr;
    QLabel *statusIconLabel_ = nullptr, *statusLabel_ = nullptr, *comparisonStateLabel_ = nullptr,
           *editModeLabel_ = nullptr, *encodingLabel_ = nullptr, *loadTimeLabel_ = nullptr,
           *differencePositionLabel_ = nullptr, *differenceDetailLabel_ = nullptr,
           *leftMetadataLabel_ = nullptr, *rightMetadataLabel_ = nullptr,
           *leftLineDetailLabel_ = nullptr, *rightLineDetailLabel_ = nullptr,
           *structuredBadgeLabel_ = nullptr;
    TextPreviewEdit *leftPreview_ = nullptr, *rightPreview_ = nullptr;
    TextMinimapWidget *leftMinimap_ = nullptr, *rightMinimap_ = nullptr;
    TextAlignController* alignController_ = nullptr;
    DiffOverviewWidget* overview_ = nullptr;
    TextDiffGutter* gutter_ = nullptr;
    QTableView* table_ = nullptr;
    TextResultModel* model_ = nullptr;
    QTimer *inlineRecompareTimer_ = nullptr, *wrapSyncTimer_ = nullptr;
    texttask::TextInputOrigin leftInputOrigin_ = texttask::TextInputOrigin::Unknown;
    texttask::TextInputOrigin rightInputOrigin_ = texttask::TextInputOrigin::Unknown;
    texttask::TextSessionOrigin sessionOrigin_ = texttask::TextSessionOrigin::Live;
    QString comparedLeftPath_, comparedRightPath_;
    textcompare::TextCompareOptions comparedOptions_;
    quint64 differencesFound_ = 0;
    bool maxDifferencesReached_ = false, comparisonAvailable_ = false,
         previewDocumentsLoaded_ = false, synchronizingPreviewScroll_ = false,
         navigatingDifference_ = false;
    QVector<textcompare::TextDifference> differences_;
    QVector<int> differenceBlockA_, differenceBlockB_;
    int currentDifference_ = -1, previewFilter_ = 0;
};

#endif // TEXTCOMPAREPAGE_H
