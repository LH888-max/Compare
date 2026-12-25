#ifndef FOLDERCOMPAREPAGE_H
#define FOLDERCOMPAREPAGE_H

#include "folderadvancedfilterdialog.h"
#include "foldercomparer.h"
#include "foldercontextmenubuilder.h"
#include "foldercopy.h"
#include "iworkflowpage.h"
#include "workflowux.h"

#include <QWidget>
#include <QJsonObject>
#include <optional>

class FolderActionExecutor;
class FolderBreadcrumbBar;
class FolderFilterBar;
class FolderResultModel;
class FolderSessionCodec;
class FolderStatusSpine;
class FolderSyncPanel;
class FolderTreeController;
class PairedResultView;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableView;
class QTimer;
class QToolButton;
class SessionRulesDialog;

namespace comparetask {
class AsyncTaskHost;
}

class FolderComparePage : public QWidget, public IWorkflowPage, public IFolderChildHost {
    Q_OBJECT

public:
    struct FileItem {
        QString relPath;
        QString leftPath;
        QString rightPath;
        foldercompare::EntryStatus status = foldercompare::Equal;
        bool valid() const { return !leftPath.isEmpty() || !rightPath.isEmpty(); }
    };

    explicit FolderComparePage(QWidget* parent = nullptr, const workflowux::AppMenus& menus = {});
    ~FolderComparePage() override;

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
        return syncFocusedMode_ ? workflowid::id(workflowid::kFolderSync)
                                : workflowid::id(workflowid::kFolder);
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
    bool openWorkflowPair(const QString& leftPath, const QString& rightPath, bool autoStart = true) override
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
        if (onInputsChanged) connect(this, &FolderComparePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
        if (onBusyChanged) connect(this, &FolderComparePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    }

    WorkflowChildItem findChildByRel(const QString& relPath) const override;
    WorkflowChildItem findChildByPaths(const QString& leftPath, const QString& rightPath) const override;
    WorkflowChildItem stepDiffChild(const QString& currentRel, int dir) const override;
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
    QVector<foldercompare::AlignmentOverrideRule> alignmentOverrides() const;
    void setAlignmentOverrides(const QVector<foldercompare::AlignmentOverrideRule>& rules);
    FolderAdvancedFilterConfig advancedFilterConfig() const;
    void setAdvancedFilterConfig(const FolderAdvancedFilterConfig& config);
    Q_INVOKABLE int selectNewer(bool rightSide);
    Q_INVOKABLE int selectOrphans(bool rightSide);
    Q_INVOKABLE int selectDifferences();
    Q_INVOKABLE int selectAllNewer();
    Q_INVOKABLE int selectAllOrphans();
    Q_INVOKABLE int scanCacheHits() const;
    Q_INVOKABLE int scanCacheMisses() const;
    Q_INVOKABLE bool setSubfolderAsBase(const QString& dirRel);
    Q_INVOKABLE bool navigateToBaseLevel(int levelIndex);
    Q_INVOKABLE bool navigateParentBase();
    Q_INVOKABLE bool applyQuickExclude(const QString& pattern);
    Q_INVOKABLE bool beginInlineRename(int row, bool onRight);
    Q_INVOKABLE bool handleCrossSideDrop(int sourceSide, int targetSide, bool moveAction);
    Q_INVOKABLE void setIgnoreFolderStructure(bool enabled);
    Q_INVOKABLE bool ignoreFolderStructure() const;
    Q_INVOKABLE bool transferSelectedToExternalFolder(const QString& destFolder,
                                                      bool moveAction,
                                                      bool rightSide,
                                                      bool keepStructure);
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
    void startCompare();
    void openSelectedFile(int row, int column);
    void comparisonFailed(const QString& error);

private:
    void startCompareInternal(bool bypassScanCache);
    void reapplyFiltersFromCache();
    void editAdvancedFilters();
    void browseSide(bool rightSide);
    void setRunning(bool running);
    void updateCopyButtons();
    void updateSyncButton();
    void syncSuggested();
    void updateSyncPreview();
    void appendStreamingBatch(quint64 generation, const QVector<foldercompare::FolderEntry>& batch);
    void flushStreamingRefresh();
    void updateProgress(bool enumerating,
                        quint64 filesTotal,
                        quint64 filesProcessed,
                        quint64 bytesTotal,
                        quint64 bytesCompared);
    void comparisonCompleted(const QVector<foldercompare::FolderEntry>& entries);
    void comparisonCanceled();
    qint64 syncToleranceMs() const;

    FolderTreeController* tree_ = nullptr;
    FolderActionExecutor* actions_ = nullptr;
    FolderContextMenuBuilder* menuBuilder_ = nullptr;
    FolderSessionCodec* session_ = nullptr;
    FolderShellMenuRefs menuRefs_;

    QLineEdit* leftEdit_ = nullptr;
    QLineEdit* rightEdit_ = nullptr;
    QLineEdit* includeEdit_ = nullptr;
    QLineEdit* excludeEdit_ = nullptr;
    QPushButton* leftButton_ = nullptr;
    QPushButton* rightButton_ = nullptr;
    QCheckBox* exactCheck_ = nullptr;
    QCheckBox* hiddenCheck_ = nullptr;
    QCheckBox* emptyDirsCheck_ = nullptr;
    QCheckBox* ignoreFolderStructureCheck_ = nullptr;
    QCheckBox* modifiedTimeCheck_ = nullptr;
    QCheckBox* ignoreDstCheck_ = nullptr;
    QCheckBox* rulesCompareCheck_ = nullptr;
    QCheckBox* rulesIgnoreWsCheck_ = nullptr;
    QCheckBox* rulesIgnoreCaseCheck_ = nullptr;
    QCheckBox* rulesIgnoreEolCheck_ = nullptr;
    QCheckBox* rulesIgnoreCommentsCheck_ = nullptr;
    QCheckBox* rulesStructuredCheck_ = nullptr;
    QLineEdit* rulesIgnoreRegexEdit_ = nullptr;
    QCheckBox* expandArchivesCheck_ = nullptr;
    QCheckBox* compareAttributesCheck_ = nullptr;
    QCheckBox* compareSymlinksCheck_ = nullptr;
    QCheckBox* compareFileVersionsCheck_ = nullptr;
    QPushButton* alignOverridesButton_ = nullptr;
    QPushButton* advancedFiltersButton_ = nullptr;
    QSpinBox* modifiedTimeToleranceSpin_ = nullptr;
    FolderFilterBar* filterBar_ = nullptr;
    QLineEdit* quickFilterEdit_ = nullptr;
    QPushButton* startButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QComboBox* filterCombo_ = nullptr;
    QPushButton* exportButton_ = nullptr;
    QPushButton* copyToLeftButton_ = nullptr;
    QPushButton* copyToRightButton_ = nullptr;
    QPushButton* moveToLeftButton_ = nullptr;
    QPushButton* moveToRightButton_ = nullptr;
    QPushButton* deleteLeftButton_ = nullptr;
    QPushButton* deleteRightButton_ = nullptr;
    QPushButton* renameLeftButton_ = nullptr;
    QPushButton* renameRightButton_ = nullptr;
    QPushButton* touchButton_ = nullptr;
    QPushButton* pauseOperationsButton_ = nullptr;
    QPushButton* retryOperationsButton_ = nullptr;
    QPushButton* resumeOperationsButton_ = nullptr;
    QPushButton* discardRecoveryButton_ = nullptr;
    QPushButton* syncButton_ = nullptr;
    FolderSyncPanel* syncPanel_ = nullptr;
    QPushButton* allButton_ = nullptr;
    QPushButton* differencesButton_ = nullptr;
    QPushButton* sameButton_ = nullptr;
    QPushButton* contentCompareButton_ = nullptr;
    QPushButton* structureButton_ = nullptr;
    QPushButton* filtersButton_ = nullptr;
    QPushButton* expandButton_ = nullptr;
    QPushButton* collapseButton_ = nullptr;
    QPushButton* refreshButton_ = nullptr;
    QProgressBar* progressBar_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QToolButton* logToggleButton_ = nullptr;
    QPlainTextEdit* logView_ = nullptr;
    QToolButton* advancedButton_ = nullptr;
    QWidget* advancedWidget_ = nullptr;
    SessionRulesDialog* rulesDialog_ = nullptr;
    FolderBreadcrumbBar* breadcrumbBar_ = nullptr;
    FolderStatusSpine* statusSpine_ = nullptr;
    PairedResultView* pairedResults_ = nullptr;
    QTableView* table_ = nullptr;
    FolderResultModel* model_ = nullptr;
    QTimer* streamRefreshTimer_ = nullptr;
    comparetask::AsyncTaskHost* compareTaskHost_ = nullptr;
    quint64 compareGeneration_ = 0;
    bool firstStreamRefreshDone_ = false;
    QString leftRoot_;
    QString rightRoot_;
    bool syncFocusedMode_ = false;
};

#endif // FOLDERCOMPAREPAGE_H
