#ifndef TEXTMERGEDIALOG_H
#define TEXTMERGEDIALOG_H

#include "textmerger.h"
#include "iworkflowpage.h"
#include "workflowux.h"

#include <QDialog>
#include <QJsonObject>
#include <QTextCursor>
#include <optional>

class QCheckBox;
class QAction;
class QCloseEvent;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QSplitter;
class QSpinBox;
class QTableWidget;
class QToolButton;
class QWidget;
namespace comparetask {
class AsyncTaskHost;
}
class DiffOverviewWidget;
class TextSyntaxHighlighter;
class MergeCodeEdit;
class TextFindBar;

class TextMergeDialog : public QDialog, public IWorkflowPage {
    Q_OBJECT

public:
    TextMergeDialog(const QString& basePath,
                    const QString& leftPath,
                    const QString& rightPath,
                    QWidget* parent = 0,
                    const workflowux::AppMenus& menus = {});
    ~TextMergeDialog();

    bool hasUnsavedChanges() const override;
    bool saveUnsavedChanges() override { return saveResult(); }
    bool busy() const;
    void cancelMerge();
    QString workflowId() const override { return QStringLiteral("merge"); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelMerge(); }
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void onRestoredFromPersistence(bool isWorkspace) override
    {
        Q_UNUSED(isWorkspace);
        scheduleAutoMerge();
    }
    bool canRecompare() const override;
    bool triggerRecompare() override;
    void applyPreferences() override { workflowux::refreshPagePreferences(this); }
    int maxDropCount() const override { return 3; }
    QString inputPath(int slot) const;
    void setInputPath(int slot, const QString& path);
    bool rejectBusyDrop() override;
    void setDropStatus(const QString& message) override;
    std::optional<int> dropSlot(const QPoint& globalPos) const;
    void dropFiles(const QStringList& paths, std::optional<int> slot);
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override
    {
        if (forcedSide.has_value()) return false;
        const auto globalPos = (target && position.x() >= 0 && position.y() >= 0)
            ? std::optional<QPoint>(target->mapToGlobal(position.toPoint()))
            : std::nullopt;
        dropFiles(paths, globalPos ? dropSlot(*globalPos) : std::nullopt);
        return true;
    }
    bool supportsPrint() const override { return true; }
    void printWorkflowPreview() override { printPreview(); }
    void promptWorkflowExportPdf() override { promptExportPdf(); }
    void bindHostSignals(QObject* receiver,
                         const std::function<void()>& onInputsChanged,
                         const std::function<void()>& onBusyChanged,
                         const std::function<void()>& onDirtyChanged) override
    {
        if (!receiver) return;
        if (onInputsChanged) connect(this, &TextMergeDialog::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
        if (onBusyChanged) connect(this, &TextMergeDialog::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
        if (onDirtyChanged) connect(this, &TextMergeDialog::dirtyChanged, receiver, [onDirtyChanged](bool) { onDirtyChanged(); });
    }
    bool startWorkflowTwoWayMerge(const QString& leftPath, const QString& rightPath) override
    {
        startTwoWayMerge(leftPath, rightPath);
        return true;
    }
    bool startWorkflowThreeWayMerge(
        const QString& basePath,
        const QString& leftPath,
        const QString& rightPath,
        const QString& outputPath,
        QObject* receiver,
        const std::function<void(const QString&)>& onMergedSaved) override
    {
        if (!basePath.isEmpty()) setInputPath(0, basePath);
        if (!leftPath.isEmpty()) setInputPath(1, leftPath);
        if (!rightPath.isEmpty()) setInputPath(2, rightPath);
        if (!outputPath.isEmpty()) setOutputPath(outputPath);
        if (receiver && onMergedSaved) {
            connect(this, &TextMergeDialog::mergedFileSaved, receiver,
                    [onMergedSaved](const QString& savedPath) { onMergedSaved(savedPath); });
        }
        if (!leftPath.isEmpty() && !rightPath.isEmpty()) {
            startMerge();
        }
        return true;
    }
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error);
    bool addAnchor(bool rightSide, quint64 baseLine, quint64 sideLine, QString* error = nullptr);
    bool pinCurrentLine(bool rightSide);
    void undoAnchor();
    void clearAnchors();
    int anchorCount() const { return anchors_.size(); }
    bool saveResult();
    void setOutputPath(const QString& path);
    QString outputPath() const { return outputPath_; }
    Q_INVOKABLE void startMerge();
    void startTwoWayMerge(const QString& leftPath, const QString& rightPath);
    bool adoptSelectionFrom(bool rightSide);
    bool canPrint() const;
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;

signals:
    void dirtyChanged(bool dirty);
    void busyChanged();
    void inputsChanged();
    void mergedFileSaved(const QString& savedPath);

protected:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private slots:
    void browseBase();
    void browseLeft();
    void browseRight();
    void updateProgress(quint64 totalInputBytes,
                        quint64 inputBytesRead,
                        quint64 conflictsFound);
    void mergeCompleted(bool clean,
                        const QByteArray& mergedText,
                        const QVector<textmerge::TextMergeConflict>& conflicts);
    void mergeCanceled();
    void mergeFailed(const QString& error);
    void jumpToConflict(int row, int column);
    void previousConflict();
    void nextConflict();
    void useBaseConflict();
    void useLeftConflict();
    void useRightConflict();
    void useBothConflict();
    void useBothRightFirstConflict();
    void openFindBar(bool withReplace = false);
    void runFind(bool backwards);
    void runReplace(bool replaceAll);
    void updateFindSummary();

private:
    enum ConflictChoice { UseBase, UseLeft, UseRight, UseBoth, UseBothRightFirst };

    struct TrackedConflict {
        textmerge::TextMergeConflict data;
        int startPos = 0;
        int endPos = 0;
        bool active = true;
    };

    struct TrackedSection {
        textmerge::TextMergeSection data;
        int startPos = 0;
        int endPos = 0;
        ConflictChoice lastChoice = UseLeft;
        bool hasManualChoice = false;
    };

    void setRunning(bool running);
    bool shouldAutoRunMerge() const;
    void scheduleAutoMerge();
    void loadSourcePreview(const QString& path, MergeCodeEdit* preview);
    void updatePathLayout();
    void rebuildConflictTable();
    void updateConflictControls();
    void selectConflict(int index);
    void applyConflictChoice(ConflictChoice choice);
    bool applySectionChoice(int sectionIndex, ConflictChoice choice);
    void handleOutputGutterClick(int blockNumber, int column);
    void showOutputGutterMenu(int blockNumber, const QPoint& globalPos);
    void onOutputContentsChange(int position, int charsRemoved, int charsAdded);
    void syncConflictsAfterEdit();
    void syncSectionsAfterEdit();
    void rebuildSourceDiffTags();
    void rebuildOutputSectionMetas();
    void updateMergeOverview();
    void updateMergeSummaryLabel();
    void syncSourceScrollFrom(MergeCodeEdit* source);
    void syncSourceHScrollFrom(MergeCodeEdit* source);
    void clearSearchHighlights();
    void highlightSourceConflict(const textmerge::TextMergeConflict& conflict);
    void clearSourceConflictHighlights();
    void notifyDirty();
    void notifyInputsChanged();
    void updateAnchorMarks();
    void syncAnchorActions();
    QByteArray buildChoiceReplacement(const QByteArray& baseTxt,
                                      const QByteArray& leftTxt,
                                      const QByteArray& rightTxt,
                                      ConflictChoice choice) const;

    workflowux::CompareShell* shell_;
    workflowux::ShellStatus* statusBar_;
    QLineEdit* baseEdit_;
    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QPushButton* baseButton_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QWidget* basePathField_;
    QWidget* leftPathField_;
    QWidget* rightPathField_;
    QGridLayout* pathLayout_;
    QCheckBox* ignoreWhitespaceCheck_;
    QCheckBox* ignoreCaseCheck_;
    QCheckBox* ignoreCommentsCheck_;
    QSpinBox* lookaheadSpin_;
    QToolButton* rulesButton_;
    QWidget* rulesWidget_;
    QPushButton* mergeButton_;
    QPushButton* cancelButton_;
    QPushButton* saveButton_;
    QAction* mergeAction_;
    QAction* cancelAction_;
    QAction* baseBrowseAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* saveAction_;
    QAction* pinLeftAction_;
    QAction* pinRightAction_;
    QAction* undoAlignAction_;
    QAction* clearAlignAction_;
    QAction* findAction_;
    QAction* replaceAction_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    QLabel* mergeSummaryLabel_;
    QCheckBox* syncScrollCheck_;
    TextFindBar* findBar_;
    QWidget* conflictActionsWidget_;
    QPushButton* previousConflictButton_;
    QPushButton* nextConflictButton_;
    QLabel* conflictPositionLabel_;
    QPushButton* useBaseButton_;
    QPushButton* useLeftButton_;
    QPushButton* useRightButton_;
    QPushButton* useBothButton_;
    QPushButton* useBothRightFirstButton_;
    QPushButton* adoptLeftSelectionButton_;
    QPushButton* adoptRightSelectionButton_;
    QTableWidget* conflictTable_;
    MergeCodeEdit* basePreview_;
    MergeCodeEdit* leftPreview_;
    MergeCodeEdit* rightPreview_;
    MergeCodeEdit* outputEdit_;
    TextSyntaxHighlighter* baseSyntax_ = nullptr;
    TextSyntaxHighlighter* leftSyntax_ = nullptr;
    TextSyntaxHighlighter* rightSyntax_ = nullptr;
    TextSyntaxHighlighter* outputSyntax_ = nullptr;
    QSplitter* sourceSplitter_ = nullptr;
    QSplitter* contentSplitter_;
    DiffOverviewWidget* mergeOverview_ = nullptr;
    QVector<int> overviewSectionBlocks_;
    comparetask::AsyncTaskHost* taskHost_;
    comparetask::AsyncTaskHost* previewHosts_[3] = {nullptr, nullptr, nullptr};
    QByteArray originalMergedText_;
    textcodec::Encoding detectedEncoding_ = textcodec::Encoding::Utf8;
    bool detectedBom_ = false;
    QByteArray detectedLineEnding_ = QByteArray("\n");
    QVector<textmerge::TextMergeConflict> conflicts_;
    QVector<textmerge::TextMergeSection> sections_;
    textmerge::TextMergeSummary mergeSummary_;
    QVector<TrackedConflict> trackedConflicts_;
    QVector<TrackedSection> trackedSections_;
    QVector<int> activeConflictIndices_;
    QVector<textmerge::MergeAnchor> anchors_;
    QVector<QVector<textmerge::MergeAnchor> > anchorUndo_;
    int currentConflict_;
    bool conflictNavigationValid_;
    bool choicesModified_ = false;
    bool lastDirty_ = false;
    bool updatingOutput_;
    bool restoring_ = false;
    bool autoMergeScheduled_ = false;
    bool pathFieldsPlaced_ = false;
    bool syncingSourceScroll_ = false;
    bool hasSourceConflictHighlight_ = false;
    MergeCodeEdit* lastFindPane_ = nullptr;
    int lastFindStart_ = -1;
    int lastFindEnd_ = -1;
    textmerge::TextMergeConflict highlightedConflict_;
    QString outputPath_;
    atomicwriter::FileSnapshot outputSnapshot_;
};

#endif // TEXTMERGEDIALOG_H
