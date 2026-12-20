#ifndef FOLDERCOMPAREDIALOG_H
#define FOLDERCOMPAREDIALOG_H

#include "foldercomparer.h"
#include "foldercopy.h"
#include "folderoperation.h"
#include "foldersync.h"
#include "iworkflowpage.h"
#include "workflowux.h"

#include <QDialog>
#include <QHash>
#include <QJsonObject>
#include <memory>
#include <optional>

class FolderBreadcrumbBar;
class FolderFilterBar;
class FolderStatusSpine;
class QAction;
class FolderResultModel;
class PairedResultView;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QMenu;
class QProgressBar;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableView;
class QTemporaryDir;
class QToolButton;
class QTreeWidget;

namespace comparetask {
class AsyncTaskHost;
}
namespace workflowux {
class CompareShell;
}

class FolderCompareDialog : public QDialog, public IWorkflowPage {
    Q_OBJECT

public:
    struct FileItem {
        QString relPath;
        QString leftPath;
        QString rightPath;
        foldercompare::EntryStatus status = foldercompare::Equal;
        bool valid() const { return !leftPath.isEmpty() || !rightPath.isEmpty(); }
    };

    explicit FolderCompareDialog(QWidget* parent = nullptr, const workflowux::AppMenus& menus = {});
    ~FolderCompareDialog();
    bool canRecompare() const override;
    void populateContextMenu(QMenu& menu, int row, int viewSide);
    void recompare();
    QString inputPath(bool rightSide) const;
    void setInputPath(bool rightSide, const QString& path);
    bool busy() const;
    bool rejectBusyDrop() override;
    void setDropStatus(const QString& message) override;
    std::optional<bool> dropSide(const QPoint& globalPos) const;
    void dropFolders(const QStringList& paths, std::optional<bool> side);
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error);
    QString workflowId() const override
    {
        return syncFocusedMode_ ? QStringLiteral("foldersync") : QStringLiteral("folder");
    }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelCompare(); }
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override { workflowux::refreshPagePreferences(this); }
    bool triggerRecompare() override { recompare(); return true; }
    bool openWorkflowPair(const QString& leftPath,
                          const QString& rightPath,
                          bool autoStart = true) override
    {
        if (busy()) return false;
        setInputPath(false, leftPath);
        setInputPath(true, rightPath);
        if (autoStart) recompare();
        return true;
    }
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override
    {
        if (rejectBusyDrop()) return true;
        std::optional<bool> side = forcedSide;
        if (!side && target && position.x() >= 0 && position.y() >= 0) {
            side = dropSide(target->mapToGlobal(position.toPoint()));
        }
        dropFolders(paths, side);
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
        Q_UNUSED(onDirtyChanged);
        if (!receiver) return;
        if (onInputsChanged) connect(this, &FolderCompareDialog::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
        if (onBusyChanged) connect(this, &FolderCompareDialog::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    }
    bool supportsFolderChildren() const override { return true; }
    WorkflowChildItem findChildByRel(const QString& relPath) const override
    {
        const FileItem item = findByRel(relPath);
        return {item.relPath, item.leftPath, item.rightPath};
    }
    WorkflowChildItem findChildByPaths(const QString& leftPath,
                                       const QString& rightPath) const override
    {
        const FileItem item = findFile(leftPath, rightPath);
        return {item.relPath, item.leftPath, item.rightPath};
    }
    WorkflowChildItem stepDiffChild(const QString& currentRel, int dir) const override
    {
        const FileItem item = stepDiffFile(currentRel, dir);
        return {item.relPath, item.leftPath, item.rightPath};
    }
    bool selectChildByRel(const QString& relPath) override { return selectRel(relPath); }
    void childDiffPosition(const QString& currentRel, int* pos, int* total) const override
    {
        diffPos(currentRel, pos, total);
    }
    bool copyChildByRel(const QString& relPath, bool toRight, QString* error = nullptr) override
    {
        return copyRel(relPath, toRight, error);
    }
    void cancelCompare();
    FileItem findFile(const QString& leftPath, const QString& rightPath) const;
    FileItem findByRel(const QString& relPath) const;
    FileItem stepDiffFile(const QString& currentRel, int dir) const;
    bool selectRel(const QString& relPath);
    void diffPos(const QString& currentRel, int* pos, int* total) const;
    bool copyRel(const QString& relPath, bool toRight, QString* error = nullptr);
    bool canPrint() const;
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;
    void setSyncFocusedMode(bool enabled);
    bool isSyncFocusedMode() const { return syncFocusedMode_; }
    Q_INVOKABLE int selectNewer(bool rightSide);
    Q_INVOKABLE int selectOrphans(bool rightSide);
    Q_INVOKABLE bool setSubfolderAsBase(const QString& dirRel);
    Q_INVOKABLE bool navigateToBaseLevel(int levelIndex);
    Q_INVOKABLE bool navigateParentBase();
    Q_INVOKABLE bool applyQuickExclude(const QString& pattern);
    Q_INVOKABLE bool beginInlineRename(int row, bool onRight);
    Q_INVOKABLE bool handleCrossSideDrop(int sourceSide, int targetSide, bool moveAction);
    void refreshSelectedSubset();
    bool refreshRelativePaths(const QStringList& fileRels, const QStringList& dirRels);
    bool exportCascadeHtmlReportTo(const QString& path, QString* error = nullptr) const;
    bool exportFolderPatchTo(const QString& path, QString* error = nullptr) const;
    void promptExportCascadeHtml();
    void promptExportFolderPatch();

signals:
    void busyChanged();
    void inputsChanged();
    void resultsReset();
    void openFilesRequested(const QString& leftPath, const QString& rightPath);
    void openAsTextRequested(const QString& leftPath, const QString& rightPath);

private slots:
    void browseLeft();
    void browseRight();
    void startCompare();
    void updateProgress(bool enumerating,
                        quint64 filesTotal,
                        quint64 filesProcessed,
                        quint64 bytesTotal,
                        quint64 bytesCompared);
    void comparisonCompleted(const QVector<foldercompare::FolderEntry>& entries);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);
    void copyLeftSide();
    void copyRightSide();
    void moveLeftSide();
    void moveRightSide();
    void deleteSelectedLeft();
    void deleteSelectedRight();
    void renameSelectedLeft();
    void renameSelectedRight();
    void touchSelected();
    void saveSnapshot(bool rightSide);
    void loadSnapshot(bool rightSide);
    void syncSuggested();
    void updateSyncPreview();
    void acceptSyncPreview();
    void cancelSyncPreview();
    void executeSyncPreview();
    void togglePause();
    void retryOperations();
    void resumeOperations();
    void discardOperationRecovery();
    void updateOperationProgress(quint64 operationsTotal,
                                 quint64 operationsCompleted,
                                 quint64 bytesTotal,
                                 quint64 bytesCompleted,
                                 const QString& currentPath,
                                 const QString& currentAction);
    void operationPauseChanged(bool paused);
    void operationsCompleted();
    void operationsCanceled();
    void operationsFailed(const QString& error);
    void updateCopyButtons();
    void applyFilter(int index);
    void exportReport();
    void openSelectedFile(int row, int column);

private:
    void setRunning(bool running);
    void initSyncPanel(bool standaloneStyle);
    void initShellMenus(workflowux::CompareShell* shell, const workflowux::AppMenus& menus);
    void startCopy(bool toRight);
    void startCopyOperations(const QVector<foldercopy::CopyOperation>& operations,
                             const QString& confirmationText,
                             bool askConfirmation = true);
    void startSelectedOperations(folderoperation::OperationType type, bool onRight);
    void renameSelected(bool onRight);
    void startOperationPlan(folderoperation::Plan plan,
                            const QString& confirmationText,
                            bool askConfirmation,
                            bool prepareNewPlan,
                            bool persistSyncState = false);
    void updateRecoveryButtons();
    void updateSyncButton();
    void refreshTable();
    void updateBreadcrumbBar();
    void installCrossSideDragDrop();
    void commitInlineRename(int entryIndex, bool onRight, const QString& newName);
    void appendStreamingBatch(quint64 generation, const QVector<foldercompare::FolderEntry>& batch);
    void flushStreamingRefresh();
    foldercompare::FolderCompareOptions buildCurrentCompareOptions() const;
    qint64 syncToleranceMs() const;
    QString resolveVirtualPath(const QString& rawPath,
                               bool* isSnapshotOut,
                               QString* error);
    QVector<int> indicesUnderDir(const QString& dirRel) const;
    QVector<int> selectedIndices() const;

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QLineEdit* includeEdit_;
    QLineEdit* excludeEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QCheckBox* exactCheck_;
    QCheckBox* hiddenCheck_;
    QCheckBox* emptyDirsCheck_;
    QCheckBox* modifiedTimeCheck_;
    QCheckBox* ignoreDstCheck_;
    QCheckBox* rulesCompareCheck_;
    QCheckBox* rulesIgnoreWsCheck_ = nullptr;
    QCheckBox* rulesIgnoreCaseCheck_ = nullptr;
    QCheckBox* rulesIgnoreEolCheck_ = nullptr;
    QCheckBox* rulesIgnoreCommentsCheck_ = nullptr;
    QCheckBox* rulesStructuredCheck_ = nullptr;
    QLineEdit* rulesIgnoreRegexEdit_ = nullptr;
    QCheckBox* expandArchivesCheck_;
    QSpinBox* modifiedTimeToleranceSpin_;
    FolderFilterBar* filterBar_ = nullptr;
    QLineEdit* quickFilterEdit_;
    QPushButton* startButton_;
    QAction* recompareAction_ = nullptr;
    QAction* cancelAction_ = nullptr;
    QAction* printPreviewAction_ = nullptr;
    QAction* exportPdfAction_ = nullptr;
    QAction* refreshSelectedAction_ = nullptr;
    QAction* exportCascadeHtmlAction_ = nullptr;
    QAction* exportFolderPatchAction_ = nullptr;
    QAction* filterActions_[3] = {};
    QPushButton* cancelButton_;
    QComboBox* filterCombo_;
    QPushButton* exportButton_;
    QPushButton* copyToLeftButton_;
    QPushButton* copyToRightButton_;
    QPushButton* moveToLeftButton_;
    QPushButton* moveToRightButton_;
    QPushButton* deleteLeftButton_;
    QPushButton* deleteRightButton_;
    QPushButton* renameLeftButton_;
    QPushButton* renameRightButton_;
    QPushButton* touchButton_;
    QPushButton* pauseOperationsButton_;
    QPushButton* retryOperationsButton_;
    QPushButton* resumeOperationsButton_;
    QPushButton* discardRecoveryButton_;
    QPushButton* syncButton_;
    QWidget* syncPanel_;
    QComboBox* syncOperationCombo_;
    QLabel* syncSummaryLabel_;
    QPushButton* syncAcceptButton_;
    QPushButton* syncCancelPreviewButton_;
    QPushButton* syncNowButton_;
    QTreeWidget* syncDecisionTree_;
    QWidget* syncConflictBar_;
    QCheckBox* syncBackupCheck_;
    QHash<QString, foldersync::SyncAction> syncOverrides_;
    QPushButton* allButton_;
    QPushButton* differencesButton_;
    QPushButton* sameButton_;
    QPushButton* contentCompareButton_ = nullptr;
    QPushButton* structureButton_;
    QPushButton* filtersButton_;
    QPushButton* expandButton_;
    QPushButton* collapseButton_;
    QPushButton* refreshButton_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    QToolButton* logToggleButton_ = nullptr;
    QPlainTextEdit* logView_;
    QToolButton* advancedButton_;
    QWidget* advancedWidget_;
    FolderBreadcrumbBar* breadcrumbBar_ = nullptr;
    FolderStatusSpine* statusSpine_ = nullptr;
    PairedResultView* pairedResults_;
    QTableView* table_;
    FolderResultModel* model_;
    QObject* dragDropFilter_ = nullptr;
    QTimer* streamRefreshTimer_ = nullptr;
    quint64 compareGeneration_ = 0;
    bool firstStreamRefreshDone_ = false;
    QString baseAnchorLeft_;
    QString baseAnchorRight_;
    QStringList baseSubSegments_;
    struct OperationPauseGate;
    comparetask::AsyncTaskHost* compareTaskHost_ = nullptr;
    comparetask::AsyncTaskHost* operationTaskHost_ = nullptr;
    std::shared_ptr<OperationPauseGate> operationPause_;
    comparetask::AsyncTaskHost* snapshotTaskHost_ = nullptr;
    std::unique_ptr<QTemporaryDir> virtualExtractDir_;
    QVector<foldercompare::FolderEntry> entries_;
    folderoperation::Plan syncPreviewPlan_;
    QString leftRoot_;
    QString rightRoot_;
    QString pendingPostRefreshStatus_;
    QString pendingSyncLeftRoot_;
    QString pendingSyncRightRoot_;
    bool refreshAfterOperation_;
    bool syncPreviewAccepted_;
    bool operationPaused_;
    bool syncFocusedMode_ = false;
    bool pendingSaveSyncState_ = false;
};

#endif // FOLDERCOMPAREDIALOG_H
