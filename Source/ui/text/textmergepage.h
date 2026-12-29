#ifndef TEXTMERGEPAGE_H
#define TEXTMERGEPAGE_H

#include "iworkflowpage.h"
#include "textmerger.h"
#include "workflowux.h"

#include <QWidget>
#include <QJsonObject>
#include <memory>
#include <optional>

class QAction;
class QCheckBox;
class QCloseEvent;
class QGridLayout;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QSpinBox;
class QSplitter;
class QStackedWidget;
class QTableView;
class QTimer;
class QToolButton;
class QWidget;
namespace comparetask {
class AsyncTaskHost;
}
class DiffOverviewWidget;
class EmptyStateOverlay;
class SessionRulesDialog;
class StructuredMergePanel;
class MergeCodeEdit;
class MergeConflictTableModel;
class TextFindBar;
class TextMergeStateController;
class TextMergeVisualController;
class TextMinimapWidget;
enum class MergeConflictChoice;

class TextMergePage : public QWidget, public IWorkflowPage, public IMergeWorkflowPage {
    Q_OBJECT

public:
    TextMergePage(const QString& basePath,
                    const QString& leftPath,
                    const QString& rightPath,
                    QWidget* parent = 0,
                    const workflowux::AppMenus& menus = {});
    ~TextMergePage();

    bool hasUnsavedChanges() const override;
    bool saveUnsavedChanges() override { return saveResult(); }
    bool busy() const;
    void cancelMerge();
    QString workflowId() const override { return workflowid::id(workflowid::kTextMerge); }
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
    bool supportsMenuRecompare() const override { return false; }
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
        if (onInputsChanged) connect(this, &TextMergePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
        if (onBusyChanged) connect(this, &TextMergePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
        if (onDirtyChanged) connect(this, &TextMergePage::dirtyChanged, receiver, [onDirtyChanged](bool) { onDirtyChanged(); });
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
            connect(this, &TextMergePage::mergedFileSaved, receiver,
                    [onMergedSaved](const QString& savedPath) { onMergedSaved(savedPath); });
        }
        if (!leftPath.isEmpty() && !rightPath.isEmpty()) startMerge();
        return true;
    }
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error);
    bool addAnchor(bool rightSide, quint64 baseLine, quint64 sideLine, QString* error = nullptr);
    bool pinCurrentLine(bool rightSide);
    void undoAnchor();
    void clearAnchors();
    int anchorCount() const;
    bool saveResult();
    void setOutputPath(const QString& path);
    QString outputPath() const;
    Q_INVOKABLE void startMerge();
    void startTwoWayMerge(const QString& leftPath, const QString& rightPath);
    bool adoptSelectionFrom(bool rightSide);
    bool canPrint() const;
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;
    Q_INVOKABLE void runFind(bool backwards);
    Q_INVOKABLE void runReplace(bool replaceAll);
    Q_INVOKABLE void previousDifference();
    Q_INVOKABLE void nextDifference();
    int currentDifferenceIndex() const { return currentDiffIndex_; }
    bool setStructuredTreeMode(bool enabled);
    bool isStructuredTreeMode() const;
    StructuredMergePanel* structuredMergePanel() const { return structuredMergePanel_; }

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

private:
    void setRunning(bool running);
    bool shouldAutoRunMerge() const;
    void scheduleAutoMerge();
    void loadSourcePreview(const QString& path, MergeCodeEdit* preview);
    void launchSourcePreviewWorker(int slot, quint64 gen, const QString& path, MergeCodeEdit* preview);
    void updatePathLayout();
    void rebuildConflictTable();
    void updateConflictControls();
    void selectConflict(int index);
    QVector<int> differenceSectionIndices() const;
    void selectDifference(int diffOrderIndex);
    void applyConflictChoice(MergeConflictChoice choice);
    bool applySectionChoice(int sectionIndex, MergeConflictChoice choice);
    void handleOutputGutterClick(int blockNumber, int column);
    void showOutputGutterMenu(int blockNumber, const QPoint& globalPos);
    void syncUiAfterOutputEdit();
    void notifyDirty();
    void notifyInputsChanged();
    void syncAnchorActions();
    void syncStructuredTreeMergedText(const QString& mergedText, int remainingConflicts);
    void updateStructuredTreeAvailability();

    std::unique_ptr<TextMergeStateController> state_;
    std::unique_ptr<TextMergeVisualController> visual_;

    workflowux::CompareShell* shell_ = nullptr;
    workflowux::ShellStatus* statusBar_ = nullptr;
    QLineEdit* baseEdit_ = nullptr;
    QLineEdit* leftEdit_ = nullptr;
    QLineEdit* rightEdit_ = nullptr;
    QPushButton* baseButton_ = nullptr;
    QPushButton* leftButton_ = nullptr;
    QPushButton* rightButton_ = nullptr;
    QWidget* basePathField_ = nullptr;
    QWidget* leftPathField_ = nullptr;
    QWidget* rightPathField_ = nullptr;
    QGridLayout* pathLayout_ = nullptr;
    QCheckBox* ignoreWhitespaceCheck_ = nullptr;
    QCheckBox* ignoreCaseCheck_ = nullptr;
    QCheckBox* ignoreCommentsCheck_ = nullptr;
    QLineEdit* ignoreRegexEdit_ = nullptr;
    QLineEdit* replacementRulesEdit_ = nullptr;
    QToolButton* rulesButton_ = nullptr;
    QToolButton* structuredTreeButton_ = nullptr;
    QToolButton* minimapButton_ = nullptr;
    QWidget* rulesWidget_ = nullptr;
    QPushButton* mergeButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QPushButton* saveButton_ = nullptr;
    QAction* mergeAction_ = nullptr;
    QAction* cancelAction_ = nullptr;
    QAction* baseBrowseAction_ = nullptr;
    QAction* leftBrowseAction_ = nullptr;
    QAction* rightBrowseAction_ = nullptr;
    QAction* saveAction_ = nullptr;
    QAction* pinLeftAction_ = nullptr;
    QAction* pinRightAction_ = nullptr;
    QAction* undoAlignAction_ = nullptr;
    QAction* clearAlignAction_ = nullptr;
    QAction* findAction_ = nullptr;
    QAction* replaceAction_ = nullptr;
    QAction* structuredTreeAction_ = nullptr;
    QProgressBar* progressBar_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QLabel* mergeSummaryLabel_ = nullptr;
    QCheckBox* syncScrollCheck_ = nullptr;
    TextFindBar* findBar_ = nullptr;
    QPushButton* previousDiffButton_ = nullptr;
    QPushButton* nextDiffButton_ = nullptr;
    QLabel* diffPositionLabel_ = nullptr;
    QWidget* conflictActionsWidget_ = nullptr;
    QPushButton* previousConflictButton_ = nullptr;
    QPushButton* nextConflictButton_ = nullptr;
    QLabel* conflictPositionLabel_ = nullptr;
    QPushButton* useBaseButton_ = nullptr;
    QPushButton* useLeftButton_ = nullptr;
    QPushButton* useRightButton_ = nullptr;
    QPushButton* useBothButton_ = nullptr;
    QPushButton* useBothRightFirstButton_ = nullptr;
    QPushButton* adoptLeftSelectionButton_ = nullptr;
    QPushButton* adoptRightSelectionButton_ = nullptr;
    QTableView* conflictTable_ = nullptr;
    MergeConflictTableModel* conflictModel_ = nullptr;
    MergeCodeEdit* basePreview_ = nullptr;
    MergeCodeEdit* leftPreview_ = nullptr;
    MergeCodeEdit* rightPreview_ = nullptr;
    MergeCodeEdit* outputEdit_ = nullptr;
    QSplitter* sourceSplitter_ = nullptr;
    QSplitter* contentSplitter_ = nullptr;
    QStackedWidget* mergeViewStack_ = nullptr;
    StructuredMergePanel* structuredMergePanel_ = nullptr;
    DiffOverviewWidget* mergeOverview_ = nullptr;
    TextMinimapWidget* outputMinimap_ = nullptr;
    SessionRulesDialog* rulesDialog_ = nullptr;
    EmptyStateOverlay* emptyOverlay_ = nullptr;
    QTimer* outputEditSyncTimer_ = nullptr;
    comparetask::AsyncTaskHost* taskHost_ = nullptr;
    comparetask::AsyncTaskHost* previewHosts_[3] = {nullptr, nullptr, nullptr};
    quint64 previewGen_[3] = {0, 0, 0};
    QString pendingPreviewPaths_[3];
    int currentDiffIndex_ = -1;
    bool restoring_ = false;
    bool autoMergeScheduled_ = false;
    bool pathFieldsPlaced_ = false;
    bool boundOutputUnsaved_ = false;
};

#endif // TEXTMERGEPAGE_H
