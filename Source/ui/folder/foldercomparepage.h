#ifndef FOLDERCOMPAREPAGE_H
#define FOLDERCOMPAREPAGE_H

#include "folderadvancedfilterdialog.h"
#include "foldercomparer.h"
#include "foldercontextmenubuilder.h"
#include "foldercopy.h"
#include "iworkflowpage.h"
#include "shellstatus.h"

#include <QJsonObject>
#include <QWidget>

#include <memory>
#include <optional>

class FolderActionExecutor;
class FolderSessionCodec;
class FolderTreeController;
class QMenu;
class QTimer;
struct FolderComparePageUi;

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

    QString workflowId() const override;
    bool isBusy() const override;
    void requestCancel() override;
    QJsonObject workflowSessionState() const override;
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override;
    void applyPreferences() override;
    bool triggerRecompare() override;
    bool openWorkflowPair(const QString& leftPath, const QString& rightPath, bool autoStart = true) override;
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override;
    bool supportsPrint() const override;
    void printWorkflowPreview() override;
    void promptWorkflowExportPdf() override;
    void bindHostSignals(QObject* receiver,
                         const std::function<void()>& onInputsChanged,
                         const std::function<void()>& onBusyChanged,
                         const std::function<void()>& onDirtyChanged) override;

    WorkflowChildItem findChildByRel(const QString& relPath) const override;
    WorkflowChildItem findChildByPaths(const QString& leftPath, const QString& rightPath) const override;
    WorkflowChildItem stepDiffChild(const QString& currentRel, int dir) const override;
    bool selectChildByRel(const QString& relPath) override;
    void childDiffPosition(const QString& currentRel, int* pos, int* total) const override;
    bool copyChildByRel(const QString& relPath, bool toRight, QString* error = nullptr) override;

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
    void setInlinePreviewVisible(bool visible, bool persist = false);
    bool isInlinePreviewVisible() const;
    void setFindInFilesVisible(bool visible);
    bool isFindInFilesVisible() const;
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
    Q_INVOKABLE int expandDiffDirectoriesOnly();
    Q_INVOKABLE void setExpandArchives(bool enabled);
    Q_INVOKABLE bool expandArchives() const;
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
    Q_INVOKABLE bool alignEntryWith(const QString& leftRelPath, const QString& rightRelPath);
    Q_INVOKABLE bool compareSelectedContents(bool rulesBased,
                                             const QStringList& fileRelsOverride = {},
                                             const QStringList& dirRelsOverride = {});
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
    void openAsTextAtLineRequested(const QString& leftPath, const QString& rightPath,
                                   bool rightSide, quint64 line1Based);

private slots:
    void startCompare();
    void openSelectedFile(int row, int column);
    void comparisonFailed(const QString& error);

private:
    void startCompareInternal(bool bypassScanCache);
    void reapplyFiltersFromCache();
    void editAdvancedFilters();
    void promptAlignWith(int entryIndex, int viewSide);
    void promptCompareSelectedContents();
    void collectSelectedRelativePaths(QStringList* fileRels, QStringList* dirRels) const;
    void browseSide(bool rightSide);
    void setRunning(bool running);
    void updateCopyButtons();
    void updateSyncButton();
    void updateQuickPreviewForSelection(bool immediate = false);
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
    std::unique_ptr<FolderComparePageUi> ui_;
    QTimer* streamRefreshTimer_ = nullptr;
    comparetask::AsyncTaskHost* compareTaskHost_ = nullptr;
    quint64 compareGeneration_ = 0;
    bool firstStreamRefreshDone_ = false;
    QString leftRoot_;
    QString rightRoot_;
    bool syncFocusedMode_ = false;
    bool syncButtonSnapshotTooltip_ = false;
};

#endif // FOLDERCOMPAREPAGE_H
