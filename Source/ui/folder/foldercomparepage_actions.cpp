#include "foldercomparepage.h"
#include "foldercomparepage_ui.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "folderactionexecutor.h"
#include "folderfilterbar.h"
#include "folderincremental.h"
#include "folderquickpreviewpane.h"
#include "folderresultmodel.h"
#include "foldersessioncodec.h"
#include "foldersyncpanel.h"
#include "foldertreecontroller.h"
#include "folderwidgets.h"
#include "formatutils.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "sessionrulesdialog.h"
#include "settingsstore.h"
#include "toggleswitch.h"

#include <QAbstractItemDelegate>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <memory>

using namespace foldercommon;

namespace {

FolderComparePage::FileItem toFileItem(const FolderTreeFileItem& item)
{
    return {item.relPath, item.leftPath, item.rightPath, item.status};
}

} // namespace

void FolderComparePage::browseSide(bool rightSide)
{
    const QString path = workflowux::browseExistingDirectory(
        this, rightSide ? text("选择右侧文件夹 B") : text("选择左侧文件夹 A"),
        inputPath(rightSide), inputPath(!rightSide),
        syncFocusedMode_ ? QStringLiteral("foldersync") : QStringLiteral("folder"));
    if (!path.isEmpty() && !busy()) {
        setInputPath(rightSide, path);
        if (!inputPath(!rightSide).isEmpty()) startCompare();
    }
}

void FolderComparePage::setRunning(bool running)
{
    const bool hasEntries = !tree_->entries().isEmpty();
    const foldercomparewidgets::LayoutControls lc{
        this, ui_->leftEdit, ui_->rightEdit, ui_->leftButton, ui_->rightButton, ui_->filterBar, ui_->advancedWidget,
        ui_->includeEdit, ui_->excludeEdit, ui_->exactCheck, ui_->hiddenCheck, ui_->emptyDirsCheck, ui_->modifiedTimeCheck,
        ui_->modifiedTimeToleranceSpin, ui_->ignoreDstCheck, ui_->rulesCompareCheck, ui_->rulesIgnoreWsCheck,
        ui_->rulesIgnoreCaseCheck, ui_->rulesIgnoreEolCheck, ui_->rulesIgnoreCommentsCheck, ui_->rulesStructuredCheck,
        ui_->rulesIgnoreRegexEdit, ui_->expandArchivesCheck, ui_->compareAttributesCheck,
        ui_->compareSymlinksCheck, ui_->compareFileVersionsCheck, ui_->alignOverridesButton,
        ui_->advancedFiltersButton, ui_->startButton, ui_->cancelButton,
        ui_->allButton, ui_->differencesButton, ui_->sameButton, ui_->structureButton, ui_->contentCompareButton,
        ui_->previewToggleButton, ui_->advancedButton, ui_->filtersButton, ui_->expandButton, ui_->collapseButton,
        ui_->refreshButton, ui_->exportButton, ui_->snapshotButton, ui_->copyToLeftButton, ui_->copyToRightButton, ui_->syncButton,
        ui_->pairedResults, ui_->filterCombo, ui_->logView, ui_->statusLabel, ui_->moveToLeftButton, ui_->moveToRightButton,
        ui_->deleteLeftButton, ui_->deleteRightButton, ui_->renameLeftButton, ui_->renameRightButton,
        ui_->touchButton, ui_->pauseOperationsButton, ui_->retryOperationsButton, ui_->resumeOperationsButton,
        ui_->discardRecoveryButton
    };
    foldercomparewidgets::applyRunningControls(lc, running, hasEntries, actions_->isRunning());
    if (menuRefs_.refreshSelectedAction) menuRefs_.refreshSelectedAction->setEnabled(!running && hasEntries);
    if (menuRefs_.expandDiffDirsAction) menuRefs_.expandDiffDirsAction->setEnabled(!running && hasEntries);
    if (menuRefs_.exportCascadeHtmlAction) menuRefs_.exportCascadeHtmlAction->setEnabled(!running && hasEntries);
    if (menuRefs_.exportFolderPatchAction) menuRefs_.exportFolderPatchAction->setEnabled(!running && hasEntries);
    menuRefs_.recompareAction->setEnabled(!running);
    menuRefs_.cancelAction->setEnabled(running);
    for (QAction* action : menuRefs_.filterActions) {
        if (action) action->setEnabled(!running && hasEntries);
    }
    if (menuRefs_.printPreviewAction) menuRefs_.printPreviewAction->setEnabled(canPrint());
    if (menuRefs_.exportPdfAction) menuRefs_.exportPdfAction->setEnabled(canPrint());
    if (ui_->syncPanel) ui_->syncPanel->setControlsEnabled(!running);
    if (!running) updateCopyButtons();
    emit busyChanged();
}

void FolderComparePage::populateContextMenu(QMenu& menu, int row, int viewSide)
{
    FolderContextMenuCallbacks cb;
    cb.isBusy = [this]() { return busy(); };
    cb.setSubfolderAsBase = [this](const QString& d) { setSubfolderAsBase(d); };
    cb.refreshRelativePaths = [this](const QStringList& f, const QStringList& d) { refreshRelativePaths(f, d); };
    cb.copyRight = [this]() { actions_->startCopy(true); };
    cb.copyLeft = [this]() { actions_->startCopy(false); };
    cb.moveRight = [this]() { actions_->startSelectedOperations(folderoperation::MoveFile, false); };
    cb.moveLeft = [this]() { actions_->startSelectedOperations(folderoperation::MoveFile, true); };
    cb.copyToExternal = [this](bool rightSide) { actions_->startTransferToExternalFolder(false, rightSide); };
    cb.moveToExternal = [this](bool rightSide) { actions_->startTransferToExternalFolder(true, rightSide); };
    cb.deleteLeft = [this]() { actions_->startSelectedOperations(folderoperation::DeleteFile, false); };
    cb.deleteRight = [this]() { actions_->startSelectedOperations(folderoperation::DeleteFile, true); };
    cb.applyQuickExclude = [this](const QString& p) { applyQuickExclude(p); };
    cb.expandDiffDirs = [this]() { expandDiffDirectoriesOnly(); };
    cb.isExpandArchivesEnabled = [this]() { return expandArchives(); };
    cb.setExpandArchivesEnabled = [this](bool en) { setExpandArchives(en); };
    cb.renameSelected = [this](bool r) { actions_->renameSelected(r); };
    cb.beginInlineRename = [this](int r, bool right) { beginInlineRename(r, right); };
    cb.touchSelected = [this]() { actions_->touchSelected(); };
    cb.openSelectedFile = [this](int r) { openSelectedFile(r, 1); };
    cb.openAsText = [this](const QString& l, const QString& r) { emit openAsTextRequested(l, r); };
    cb.resolveVirtualPath = [this](const QString& p, bool* snap, QString* err) {
        return actions_->resolveVirtualPath(p, snap, err);
    };
    menuBuilder_->populateContextMenu(menu, row, viewSide, tree_, ui_->pairedResults,
                                      ui_->statusLabel, leftRoot_, rightRoot_, cb);
}

bool FolderComparePage::busy() const
{
    return (compareTaskHost_ && compareTaskHost_->isRunning())
        || (actions_ && actions_->isRunning())
        || (session_ && session_->isRunning());
}

bool FolderComparePage::canRecompare() const
{
    return menuRefs_.recompareAction && menuRefs_.recompareAction->isEnabled();
}

QString FolderComparePage::inputPath(bool rightSide) const
{
    return (rightSide ? ui_->rightEdit : ui_->leftEdit)->text().trimmed();
}

void FolderComparePage::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? ui_->rightEdit : ui_->leftEdit)->setText(path);
}

QJsonObject FolderComparePage::sessionState() const { return session_->sessionState(); }

bool FolderComparePage::restoreState(const QJsonObject& state, QString* error)
{
    return session_->restoreState(state, busy(), syncFocusedMode_, error);
}

void FolderComparePage::setDropStatus(const QString& message) { ui_->statusLabel->setText(message); }

bool FolderComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("文件夹任务正在运行，请等待任务结束后再替换输入。"));
    return true;
}

std::optional<bool> FolderComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos, {ui_->table, ui_->leftEdit, ui_->leftButton},
        {ui_->pairedResults->rightView(), ui_->rightEdit, ui_->rightButton});
}

void FolderComparePage::dropFolders(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2
        || !std::all_of(paths.cbegin(), paths.cend(), [](const QString& p) { return QFileInfo(p).isDir(); })) {
        setDropStatus(text("请拖入一个或两个本地文件夹。"));
        return;
    }
    if (paths.size() == 2) {
        setInputPath(false, paths.first());
        setInputPath(true, paths.last());
    } else {
        setInputPath(side.value_or(!inputPath(false).isEmpty() && inputPath(true).isEmpty()), paths.first());
    }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

void FolderComparePage::recompare()
{
    if (canRecompare()) menuRefs_.recompareAction->trigger();
}

bool FolderComparePage::canPrint() const { return !busy() && !tree_->entries().isEmpty(); }

bool FolderComparePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的文件夹比较结果。");
        return false;
    }
    return session_->exportPdfReport(tree_->entries(), ui_->model, leftRoot_, rightRoot_, path, error);
}

void FolderComparePage::printPreview()
{
    if (!canPrint()) { ui_->statusLabel->setText(text("请先完成文件夹比较再进行打印预览。")); return; }
    session_->printPreview(tree_->entries(), ui_->model, leftRoot_, rightRoot_);
}

void FolderComparePage::promptExportPdf()
{
    if (!canPrint()) { ui_->statusLabel->setText(text("请先完成文件夹比较再导出 PDF。")); return; }
    session_->promptExportPdf(tree_->entries(), ui_->model, leftRoot_, rightRoot_);
}

QVector<foldercompare::AlignmentOverrideRule> FolderComparePage::alignmentOverrides() const
{
    return session_->alignmentOverrides();
}

void FolderComparePage::setAlignmentOverrides(const QVector<foldercompare::AlignmentOverrideRule>& rules)
{
    session_->setAlignmentOverrides(rules);
}

FolderAdvancedFilterConfig FolderComparePage::advancedFilterConfig() const
{
    return session_->advancedFilter();
}

void FolderComparePage::setAdvancedFilterConfig(const FolderAdvancedFilterConfig& config)
{
    session_->setAdvancedFilter(config);
    emit inputsChanged();
}

void FolderComparePage::editAdvancedFilters()
{
    if (session_->editAdvancedFilters(busy())) {
        emit inputsChanged();
        if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            reapplyFiltersFromCache();
        }
    }
}

int FolderComparePage::scanCacheHits() const
{
    return session_ && session_->scanCache()
        ? static_cast<int>(session_->scanCache()->stats().hits) : 0;
}

int FolderComparePage::scanCacheMisses() const
{
    return session_ && session_->scanCache()
        ? static_cast<int>(session_->scanCache()->stats().misses) : 0;
}

WorkflowChildItem FolderComparePage::findChildByRel(const QString& relPath) const
{
    const FileItem i = findByRel(relPath); return {i.relPath, i.leftPath, i.rightPath};
}

WorkflowChildItem FolderComparePage::findChildByPaths(const QString& l, const QString& r) const
{
    const FileItem i = findFile(l, r); return {i.relPath, i.leftPath, i.rightPath};
}

WorkflowChildItem FolderComparePage::stepDiffChild(const QString& cur, int dir) const
{
    const FileItem i = stepDiffFile(cur, dir); return {i.relPath, i.leftPath, i.rightPath};
}

FolderComparePage::FileItem FolderComparePage::findFile(const QString& l, const QString& r) const
{
    return toFileItem(tree_->findFile(l, r));
}

FolderComparePage::FileItem FolderComparePage::findByRel(const QString& rel) const
{
    return toFileItem(tree_->findByRel(rel));
}

FolderComparePage::FileItem FolderComparePage::stepDiffFile(const QString& cur, int dir) const
{
    return toFileItem(tree_->stepDiffFile(cur, dir));
}

bool FolderComparePage::selectRel(const QString& rel) { return tree_->selectRel(rel); }
void FolderComparePage::diffPos(const QString& cur, int* pos, int* total) const { tree_->diffPos(cur, pos, total); }
bool FolderComparePage::copyRel(const QString& rel, bool toRight, QString* error) { return actions_->copyRel(rel, toRight, error); }
int FolderComparePage::selectNewer(bool rightSide) { return tree_->selectNewer(rightSide, syncToleranceMs(), ui_->ignoreDstCheck && ui_->ignoreDstCheck->isChecked()); }
int FolderComparePage::selectOrphans(bool rightSide) { return tree_->selectOrphans(rightSide); }
int FolderComparePage::selectDifferences() { return tree_->selectDifferences(); }
int FolderComparePage::selectAllNewer() { return tree_->selectAllNewer(syncToleranceMs(), ui_->ignoreDstCheck && ui_->ignoreDstCheck->isChecked()); }
int FolderComparePage::selectAllOrphans() { return tree_->selectAllOrphans(); }
bool FolderComparePage::beginInlineRename(int row, bool onRight) { return actions_->beginInlineRename(row, onRight); }

bool FolderComparePage::exportCascadeHtmlReportTo(const QString& path, QString* error) const
{
    return session_->exportCascadeHtmlReportTo(tree_->entries(), ui_->model, leftRoot_, rightRoot_, path, error);
}

bool FolderComparePage::exportFolderPatchTo(const QString& path, QString* error) const
{
    return session_->exportFolderPatchTo(tree_->entries(), ui_->model, leftRoot_, rightRoot_, path, error);
}

void FolderComparePage::promptExportCascadeHtml()
{
    session_->promptExportCascadeHtml(tree_->entries(), ui_->model, leftRoot_, rightRoot_, busy(),
                                      [this](bool r) { setRunning(r); });
}

void FolderComparePage::promptExportFolderPatch()
{
    session_->promptExportFolderPatch(tree_->entries(), ui_->model, leftRoot_, rightRoot_, busy(),
                                      [this](bool r) { setRunning(r); });
}

void FolderComparePage::setIgnoreFolderStructure(bool enabled)
{
    if (ui_->ignoreFolderStructureCheck && ui_->ignoreFolderStructureCheck->isChecked() != enabled) {
        ui_->ignoreFolderStructureCheck->setChecked(enabled);
    }
}

bool FolderComparePage::ignoreFolderStructure() const
{
    return ui_->ignoreFolderStructureCheck && ui_->ignoreFolderStructureCheck->isChecked();
}

bool FolderComparePage::transferSelectedToExternalFolder(const QString& destFolder,
                                                         bool moveAction,
                                                         bool rightSide,
                                                         bool keepStructure)
{
    return actions_ && actions_->transferSelectedToExternalFolder(
        destFolder, moveAction, rightSide, keepStructure, false, nullptr);
}
