#ifndef BFC_FOLDERCONTEXTMENUBUILDER_H
#define BFC_FOLDERCONTEXTMENUBUILDER_H

#include "shellstatus.h"

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

class FolderTreeController;
class PairedResultView;
class QAction;
class QComboBox;
class QLabel;
class QMenu;
class QPushButton;
class QToolButton;

struct FolderContextMenuCallbacks {
    std::function<bool()> isBusy;
    std::function<void(const QString&)> setSubfolderAsBase;
    std::function<void(const QStringList&, const QStringList&)> refreshRelativePaths;
    std::function<void()> copyRight;
    std::function<void()> copyLeft;
    std::function<void()> moveRight;
    std::function<void()> moveLeft;
    std::function<void(bool)> copyToExternal;
    std::function<void(bool)> moveToExternal;
    std::function<void()> deleteLeft;
    std::function<void()> deleteRight;
    std::function<void(const QString&)> applyQuickExclude;
    std::function<void()> expandDiffDirs;
    std::function<bool()> isExpandArchivesEnabled;
    std::function<void(bool)> setExpandArchivesEnabled;
    std::function<void(bool)> renameSelected;
    std::function<void(int, bool)> beginInlineRename;
    std::function<void()> touchSelected;
    std::function<void(int)> openSelectedFile;
    std::function<void(const QString&, const QString&)> openAsText;
    std::function<QString(const QString&, bool*, QString*)> resolveVirtualPath;
    std::function<void(int, int)> alignWith;
    std::function<void()> compareSelectedContents;
};

struct FolderShellControls {
    QPushButton* leftButton = nullptr;
    QPushButton* rightButton = nullptr;
    QPushButton* startButton = nullptr;
    QPushButton* cancelButton = nullptr;
    QPushButton* exportButton = nullptr;
    QPushButton* copyToLeftButton = nullptr;
    QPushButton* copyToRightButton = nullptr;
    QPushButton* moveToLeftButton = nullptr;
    QPushButton* moveToRightButton = nullptr;
    QPushButton* deleteLeftButton = nullptr;
    QPushButton* deleteRightButton = nullptr;
    QPushButton* renameLeftButton = nullptr;
    QPushButton* renameRightButton = nullptr;
    QPushButton* touchButton = nullptr;
    QPushButton* allButton = nullptr;
    QPushButton* differencesButton = nullptr;
    QPushButton* sameButton = nullptr;
    QPushButton* structureButton = nullptr;
    QPushButton* expandButton = nullptr;
    QPushButton* collapseButton = nullptr;
    QPushButton* refreshButton = nullptr;
    QPushButton* filtersButton = nullptr;
    QToolButton* advancedButton = nullptr;
    QPushButton* syncButton = nullptr;
    QPushButton* pauseOperationsButton = nullptr;
    QPushButton* retryOperationsButton = nullptr;
    QPushButton* resumeOperationsButton = nullptr;
    QPushButton* discardRecoveryButton = nullptr;
    QComboBox* filterCombo = nullptr;
    QPushButton* previewToggleButton = nullptr;
    QToolButton* logToggleButton = nullptr;
};

struct FolderShellMenuRefs {
    QAction* recompareAction = nullptr;
    QAction* cancelAction = nullptr;
    QAction* printPreviewAction = nullptr;
    QAction* exportPdfAction = nullptr;
    QAction* refreshSelectedAction = nullptr;
    QAction* exportCascadeHtmlAction = nullptr;
    QAction* exportFolderPatchAction = nullptr;
    QAction* ignoreStructureAction = nullptr;
    QAction* expandDiffDirsAction = nullptr;
    QAction* findInFilesAction = nullptr;
    QAction* filterActions[8] = {};
};

struct FolderShellCallbacks {
    std::function<void()> startCompare;
    std::function<void()> cancelCompare;
    std::function<void()> printPreview;
    std::function<void()> promptExportPdf;
    std::function<void()> promptExportCascadeHtml;
    std::function<void()> promptExportFolderPatch;
    std::function<void()> refreshSelectedSubset;
    std::function<void(bool)> toggleIgnoreStructure;
    std::function<void()> expandDiffDirs;
    std::function<void(bool)> saveSnapshot;
    std::function<void(bool)> loadSnapshot;
    std::function<void(bool)> selectNewer;
    std::function<void(bool)> selectOrphans;
    std::function<void()> selectDifferences;
    std::function<void()> selectAllNewer;
    std::function<void()> selectAllOrphans;
    std::function<void()> editAdvancedFilters;
    std::function<void()> toggleFindInFiles;
    std::function<void(int)> applyFilter;
};

class FolderContextMenuBuilder : public QObject {
    Q_OBJECT

public:
    explicit FolderContextMenuBuilder(QObject* parent = nullptr);

    void populateContextMenu(QMenu& menu,
                             int row,
                             int viewSide,
                             FolderTreeController* tree,
                             PairedResultView* pairedResults,
                             QLabel* statusLabel,
                             const QString& leftRoot,
                             const QString& rightRoot,
                             const FolderContextMenuCallbacks& cb);

    void installShellMenus(workflowux::CompareShell* shell,
                           QObject* actionOwner,
                           const workflowux::AppMenus& menus,
                           const FolderShellControls& controls,
                           const FolderShellCallbacks& cb,
                           FolderShellMenuRefs* outRefs);
};

#endif // BFC_FOLDERCONTEXTMENUBUILDER_H
