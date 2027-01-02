#include "foldercontextmenubuilder.h"

#include "archivecomparer.h"
#include "folderresultmodel.h"
#include "foldertreecontroller.h"
#include "pairedresultview.h"
#include "winhandle.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QActionGroup>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <shlobj.h>
#endif

namespace {

void invokeOpenWithDialog(QWidget* parentWidget, const QString& filePath)
{
    if (filePath.isEmpty() || !QFileInfo::exists(filePath)) return;
#ifdef Q_OS_WIN
    using OpenWithFn = HRESULT (WINAPI*)(HWND, const OPENASINFO*);
    winraii::ScopedLibrary shell32 = winraii::ScopedLibrary::loadSystem(L"shell32.dll");
    if (shell32) {
        auto* fn = reinterpret_cast<OpenWithFn>(GetProcAddress(shell32.get(), "SHOpenWithDialog"));
        if (fn) {
            const std::wstring wpath = QDir::toNativeSeparators(filePath).toStdWString();
            OPENASINFO info = {};
            info.pcszFile = wpath.c_str();
            info.oaifInFlags = OAIF_ALLOW_REGISTRATION | OAIF_EXEC;
            const HWND hwnd = parentWidget && parentWidget->window()
                ? reinterpret_cast<HWND>(parentWidget->window()->winId()) : nullptr;
            const HRESULT hr = fn(hwnd, &info);
            if (SUCCEEDED(hr) || hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
                return;
            }
        }
    }
    QProcess::startDetached(QStringLiteral("rundll32.exe"),
                            {QStringLiteral("shell32.dll,OpenAs_RunDLL"),
                             QDir::toNativeSeparators(filePath)});
#else
    Q_UNUSED(parentWidget);
#endif
}

} // namespace

using namespace foldercommon;

FolderContextMenuBuilder::FolderContextMenuBuilder(QObject* parent)
    : QObject(parent)
{
}

void FolderContextMenuBuilder::populateContextMenu(QMenu& menu,
                                                   int row,
                                                   int viewSide,
                                                   FolderTreeController* tree,
                                                   PairedResultView* pairedResults,
                                                   QLabel* statusLabel,
                                                   const QString& leftRoot,
                                                   const QString& rightRoot,
                                                   const FolderContextMenuCallbacks& cb)
{
    if (!tree || !tree->model() || !pairedResults || !pairedResults->leftView()) return;
    FolderResultModel* model = tree->model();
    const auto& entries = tree->entries();
    const bool isBusy = cb.isBusy && cb.isBusy();

    const auto ensureRowSelected = [pairedResults](int targetRow) {
        QTableView* table = pairedResults->leftView();
        if (!table || !table->selectionModel()) return;
        const QModelIndexList selected = table->selectionModel()->selectedRows();
        for (const QModelIndex& sel : selected) {
            if (sel.row() == targetRow) return;
        }
        pairedResults->selectRow(targetRow);
    };

    const bool leftIsSnap = foldercompare::isSnapshotPath(leftRoot);
    const bool rightIsSnap = foldercompare::isSnapshotPath(rightRoot);
    const bool anySnap = leftIsSnap || rightIsSnap;
    const bool expandArchOn = cb.isExpandArchivesEnabled && cb.isExpandArchivesEnabled();

    const QModelIndex idx = model->index(row, 0);
    const int entryIndex = idx.isValid() ? idx.data(Qt::UserRole).toInt() : -1;
    if (entryIndex < 0) {
        const QString dirRel = idx.isValid() ? idx.data(Qt::UserRole + 2).toString() : QString();
        if (dirRel.isEmpty()) return;
        const QVector<int> dirEntries = tree->indicesUnderDir(dirRel);
        int leftCount = 0;
        int rightCount = 0;
        for (int ei : dirEntries) {
            if (!entries.at(ei).leftPath.isEmpty()) ++leftCount;
            if (!entries.at(ei).rightPath.isEmpty()) ++rightCount;
        }
        const QString leftDir = QDir(leftRoot).filePath(dirRel);
        const QString rightDir = QDir(rightRoot).filePath(dirRel);
        const bool isArchiveDir = expandArchOn && archivecompare::isSupportedArchivePath(dirRel);
        QAction* setBaseAct = menu.addAction(i18n::tr("设为基准文件夹"));
        setBaseAct->setEnabled(!isBusy && !anySnap && !isArchiveDir && QFileInfo(leftDir).isDir() && QFileInfo(rightDir).isDir());
        connect(setBaseAct, &QAction::triggered, this, [cb, dirRel]() {
            if (cb.setSubfolderAsBase) cb.setSubfolderAsBase(dirRel);
        });
        QAction* toggleAct = menu.addAction(i18n::tr("展开 / 折叠此目录 (Space)"));
        connect(toggleAct, &QAction::triggered, this, [model, pairedResults, row]() {
            if (model->toggleDirectory(row)) pairedResults->refreshNavigation();
        });
        if (isArchiveDir && cb.setExpandArchivesEnabled) {
            QAction* collapseArchAct = menu.addAction(i18n::tr("收起树内归档展开"));
            collapseArchAct->setObjectName(QStringLiteral("folderCollapseArchiveInTreeAction"));
            collapseArchAct->setEnabled(!isBusy);
            connect(collapseArchAct, &QAction::triggered, this, [cb]() {
                cb.setExpandArchivesEnabled(false);
            });
        }
        QAction* refreshDirAct = menu.addAction(i18n::tr("局部刷新此目录"));
        refreshDirAct->setEnabled(!isBusy && !anySnap && !isArchiveDir);
        connect(refreshDirAct, &QAction::triggered, this, [cb, dirRel]() {
            if (cb.refreshRelativePaths) cb.refreshRelativePaths({}, {dirRel});
        });
        QAction* compareDirContentsAct = menu.addAction(i18n::tr("仅对选中项按内容比较..."));
        compareDirContentsAct->setObjectName(QStringLiteral("folderCompareContentsAction"));
        compareDirContentsAct->setEnabled(!isBusy && !anySnap && !isArchiveDir && (leftCount > 0 && rightCount > 0));
        connect(compareDirContentsAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
            ensureRowSelected(row);
            if (cb.compareSelectedContents) cb.compareSelectedContents();
        });
        menu.addSeparator();
        QAction* toRightAct = menu.addAction(i18n::tr("复制目录到右侧"));
        toRightAct->setEnabled(!isBusy && !anySnap && leftCount > 0);
        connect(toRightAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
            ensureRowSelected(row);
            if (cb.copyRight) cb.copyRight();
        });
        QAction* toLeftAct = menu.addAction(i18n::tr("复制目录到左侧"));
        toLeftAct->setEnabled(!isBusy && !anySnap && rightCount > 0);
        connect(toLeftAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
            ensureRowSelected(row);
            if (cb.copyLeft) cb.copyLeft();
        });
        QAction* copyDirExtAct = menu.addAction(i18n::tr("复制到外部文件夹..."));
        copyDirExtAct->setObjectName(QStringLiteral("folderCopyToExternalAction"));
        copyDirExtAct->setEnabled(!isBusy && !anySnap && (viewSide == 2 ? rightCount > 0 : leftCount > 0 || rightCount > 0));
        connect(copyDirExtAct, &QAction::triggered, this, [cb, row, viewSide, ensureRowSelected]() {
            ensureRowSelected(row);
            if (cb.copyToExternal) cb.copyToExternal(viewSide == 2);
        });
        QAction* moveDirExtAct = menu.addAction(i18n::tr("移动到外部文件夹..."));
        moveDirExtAct->setObjectName(QStringLiteral("folderMoveToExternalAction"));
        moveDirExtAct->setEnabled(!isBusy && !anySnap && (viewSide == 2 ? rightCount > 0 : leftCount > 0 || rightCount > 0));
        connect(moveDirExtAct, &QAction::triggered, this, [cb, row, viewSide, ensureRowSelected]() {
            ensureRowSelected(row);
            if (cb.moveToExternal) cb.moveToExternal(viewSide == 2);
        });
        QString cleanDirRel = QDir::fromNativeSeparators(dirRel).trimmed();
        while (cleanDirRel.startsWith(QLatin1Char('/'))) cleanDirRel.remove(0, 1);
        while (cleanDirRel.endsWith(QLatin1Char('/'))) cleanDirRel.chop(1);
        QAction* excludeDirAct = menu.addAction(
            cleanDirRel.isEmpty()
                ? i18n::tr("排除此目录...")
                : i18n::tr("排除此目录 (%1)").arg(cleanDirRel));
        excludeDirAct->setObjectName(QStringLiteral("folderExcludeDirAction"));
        excludeDirAct->setEnabled(!isBusy && !cleanDirRel.isEmpty());
        connect(excludeDirAct, &QAction::triggered, this, [cb, cleanDirRel]() {
            if (cb.applyQuickExclude) cb.applyQuickExclude(cleanDirRel + QLatin1Char('/'));
        });
        menu.addSeparator();
        QAction* renLeftAct = menu.addAction(i18n::tr("批量重命名左侧目录文件..."));
        renLeftAct->setEnabled(!isBusy && !leftIsSnap && leftCount > 0);
        connect(renLeftAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
            ensureRowSelected(row);
            if (cb.renameSelected) cb.renameSelected(false);
        });
        QAction* renRightAct = menu.addAction(i18n::tr("批量重命名右侧目录文件..."));
        renRightAct->setEnabled(!isBusy && !rightIsSnap && rightCount > 0);
        connect(renRightAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
            ensureRowSelected(row);
            if (cb.renameSelected) cb.renameSelected(true);
        });
        QAction* touchDirAct = menu.addAction(i18n::tr("批量修改时间与属性..."));
        touchDirAct->setEnabled(!isBusy && !anySnap && (leftCount > 0 || rightCount > 0));
        connect(touchDirAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
            ensureRowSelected(row);
            if (cb.touchSelected) cb.touchSelected();
        });
        menu.addSeparator();
        QAction* expandDiffAct = menu.addAction(i18n::tr("仅展开含差异目录"));
        expandDiffAct->setObjectName(QStringLiteral("folderExpandDiffDirsAction"));
        connect(expandDiffAct, &QAction::triggered, this, [cb, model, pairedResults]() {
            if (cb.expandDiffDirs) cb.expandDiffDirs();
            else {
                model->expandDiffDirectoriesOnly();
                pairedResults->refreshNavigation();
            }
        });
        menu.addAction(i18n::tr("展开全部目录"), this, [model, pairedResults]() {
            model->expandAll();
            pairedResults->refreshNavigation();
        });
        menu.addAction(i18n::tr("折叠全部目录"), this, [model, pairedResults]() {
            model->collapseAll();
            pairedResults->refreshNavigation();
        });
        const QString revealDir = (viewSide == 2 && QFileInfo::exists(rightDir))
            ? rightDir : (QFileInfo::exists(leftDir) ? leftDir : rightDir);
        QAction* revealAct = menu.addAction(i18n::tr("在资源管理器中显示"));
        revealAct->setEnabled(!revealDir.isEmpty() && QFileInfo::exists(revealDir));
        connect(revealAct, &QAction::triggered, this, [revealDir]() {
            workflowux::revealInExplorer(revealDir);
        });
        return;
    }

    if (entryIndex >= entries.size()) return;
    const foldercompare::FolderEntry entry = entries.at(entryIndex);
    if (entry.isDirectory || (entry.leftPath.isEmpty() && entry.rightPath.isEmpty())) return;
    QAction* openAct = menu.addAction(i18n::tr("打开比较 / 查看内容 (Enter)"));
    connect(openAct, &QAction::triggered, this, [cb, row]() {
        if (cb.openSelectedFile) cb.openSelectedFile(row);
    });
    const bool isArchiveFile = archivecompare::isSupportedArchivePath(entry.relativePath)
        || (!entry.leftPath.isEmpty() && archivecompare::isSupportedArchivePath(entry.leftPath))
        || (!entry.rightPath.isEmpty() && archivecompare::isSupportedArchivePath(entry.rightPath));
    const bool isInsideArchive = isVirtualPath(entry.leftPath) || isVirtualPath(entry.rightPath);
    if (cb.setExpandArchivesEnabled && (isArchiveFile || isInsideArchive)) {
        const bool nextExpand = !expandArchOn;
        QAction* archToggleAct = menu.addAction(
            nextExpand ? i18n::tr("在树内原地展开归档并重新比对") : i18n::tr("收起树内归档展开"));
        archToggleAct->setObjectName(nextExpand
            ? QStringLiteral("folderExpandArchiveInTreeAction")
            : QStringLiteral("folderCollapseArchiveInTreeAction"));
        archToggleAct->setEnabled(!isBusy);
        connect(archToggleAct, &QAction::triggered, this, [cb, nextExpand]() {
            cb.setExpandArchivesEnabled(nextExpand);
        });
    }
    QAction* openTextAct = menu.addAction(i18n::tr("以文本方式打开"));
    connect(openTextAct, &QAction::triggered, this, [cb, statusLabel, entry]() {
        if (!cb.resolveVirtualPath || !cb.openAsText) return;
        bool ls = false, rs = false;
        QString err;
        const QString rl = cb.resolveVirtualPath(entry.leftPath, &ls, &err);
        if (!err.isEmpty()) { if (statusLabel) statusLabel->setText(err); return; }
        const QString rr = cb.resolveVirtualPath(entry.rightPath, &rs, &err);
        if (!err.isEmpty()) { if (statusLabel) statusLabel->setText(err); return; }
        cb.openAsText(rl, rr);
    });
    QAction* refreshFileAct = menu.addAction(i18n::tr("局部刷新此文件"));
    refreshFileAct->setEnabled(!isBusy && !isVirtualPath(entry.leftPath) && !isVirtualPath(entry.rightPath));
    connect(refreshFileAct, &QAction::triggered, this, [cb, entry]() {
        if (!cb.refreshRelativePaths) return;
        QStringList rels{entry.relativePath};
        if (!entry.rightRelativePath.isEmpty()) rels.append(entry.rightRelativePath);
        cb.refreshRelativePaths(rels, {});
    });
    QAction* compareContentsAct = menu.addAction(i18n::tr("仅对选中项按内容比较..."));
    compareContentsAct->setObjectName(QStringLiteral("folderCompareContentsAction"));
    compareContentsAct->setEnabled(!isBusy && !anySnap && !isInsideArchive
                                   && !entry.leftPath.isEmpty() && !entry.rightPath.isEmpty());
    connect(compareContentsAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.compareSelectedContents) cb.compareSelectedContents();
    });
    QAction* alignWithAct = menu.addAction(i18n::tr("与对侧文件对齐..."));
    alignWithAct->setObjectName(QStringLiteral("folderAlignWithAction"));
    alignWithAct->setEnabled(!isBusy && !anySnap && !isInsideArchive
                             && (!entry.leftPath.isEmpty() || !entry.rightPath.isEmpty()));
    connect(alignWithAct, &QAction::triggered, this, [cb, entryIndex, viewSide]() {
        if (cb.alignWith) cb.alignWith(entryIndex, viewSide);
    });
    menu.addSeparator();
    QAction* toRightAct = menu.addAction(i18n::tr("复制到右侧 (Ctrl+Alt+Right)"));
    toRightAct->setEnabled(!isBusy && !anySnap && !entry.leftPath.isEmpty());
    connect(toRightAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.copyRight) cb.copyRight();
    });
    QAction* toLeftAct = menu.addAction(i18n::tr("复制到左侧 (Ctrl+Alt+Left)"));
    toLeftAct->setEnabled(!isBusy && !anySnap && !entry.rightPath.isEmpty());
    connect(toLeftAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.copyLeft) cb.copyLeft();
    });
    QAction* moveRightAct = menu.addAction(i18n::tr("移动到右侧"));
    moveRightAct->setEnabled(!isBusy && !anySnap && !entry.leftPath.isEmpty());
    connect(moveRightAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.moveRight) cb.moveRight();
    });
    QAction* moveLeftAct = menu.addAction(i18n::tr("移动到左侧"));
    moveLeftAct->setEnabled(!isBusy && !anySnap && !entry.rightPath.isEmpty());
    connect(moveLeftAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.moveLeft) cb.moveLeft();
    });
    QAction* copyExtAct = menu.addAction(i18n::tr("复制到外部文件夹..."));
    copyExtAct->setObjectName(QStringLiteral("folderCopyToExternalAction"));
    copyExtAct->setEnabled(!isBusy && !anySnap && ((!entry.leftPath.isEmpty() && !isVirtualPath(entry.leftPath))
                                       || (!entry.rightPath.isEmpty() && !isVirtualPath(entry.rightPath))));
    connect(copyExtAct, &QAction::triggered, this, [cb, row, viewSide, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.copyToExternal) cb.copyToExternal(viewSide == 2);
    });
    QAction* moveExtAct = menu.addAction(i18n::tr("移动到外部文件夹..."));
    moveExtAct->setObjectName(QStringLiteral("folderMoveToExternalAction"));
    moveExtAct->setEnabled(!isBusy && !anySnap && ((!entry.leftPath.isEmpty() && !isVirtualPath(entry.leftPath))
                                       || (!entry.rightPath.isEmpty() && !isVirtualPath(entry.rightPath))));
    connect(moveExtAct, &QAction::triggered, this, [cb, row, viewSide, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.moveToExternal) cb.moveToExternal(viewSide == 2);
    });
    QAction* delLeftAct = menu.addAction(i18n::tr("删除左侧选中项..."));
    delLeftAct->setEnabled(!isBusy && !leftIsSnap && !entry.leftPath.isEmpty());
    connect(delLeftAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.deleteLeft) cb.deleteLeft();
    });
    QAction* delRightAct = menu.addAction(i18n::tr("删除右侧选中项..."));
    delRightAct->setEnabled(!isBusy && !rightIsSnap && !entry.rightPath.isEmpty());
    connect(delRightAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.deleteRight) cb.deleteRight();
    });
    menu.addSeparator();
    const QFileInfo relInfo(entry.relativePath);
    QAction* excludeFileAct = menu.addAction(i18n::tr("排除此文件 (%1)").arg(relInfo.fileName()));
    excludeFileAct->setObjectName(QStringLiteral("folderExcludeFileAction"));
    excludeFileAct->setEnabled(!isBusy);
    connect(excludeFileAct, &QAction::triggered, this, [cb, relInfo]() {
        if (cb.applyQuickExclude) cb.applyQuickExclude(relInfo.fileName());
    });
    if (!relInfo.suffix().isEmpty()) {
        const QString extPat = QStringLiteral("*.") + relInfo.suffix();
        QAction* excludeExtAct = menu.addAction(i18n::tr("排除所有 %1 文件").arg(extPat));
        excludeExtAct->setObjectName(QStringLiteral("folderExcludeExtAction"));
        excludeExtAct->setEnabled(!isBusy);
        connect(excludeExtAct, &QAction::triggered, this, [cb, extPat]() {
            if (cb.applyQuickExclude) cb.applyQuickExclude(extPat);
        });
    }
    const QString normRel = QDir::fromNativeSeparators(entry.relativePath);
    const qsizetype lastSlash = normRel.lastIndexOf(QLatin1Char('/'));
    if (lastSlash > 0) {
        const QString parentDirRel = normRel.left(lastSlash);
        QAction* excludeParentAct = menu.addAction(i18n::tr("排除所在目录 (%1/)").arg(parentDirRel));
        excludeParentAct->setObjectName(QStringLiteral("folderExcludeParentDirAction"));
        excludeParentAct->setEnabled(!isBusy);
        connect(excludeParentAct, &QAction::triggered, this, [cb, parentDirRel]() {
            if (cb.applyQuickExclude) cb.applyQuickExclude(parentDirRel + QLatin1Char('/'));
        });
    }
    QAction* expandDiffFileAct = menu.addAction(i18n::tr("仅展开含差异目录"));
    expandDiffFileAct->setObjectName(QStringLiteral("folderExpandDiffDirsAction"));
    connect(expandDiffFileAct, &QAction::triggered, this, [cb, model, pairedResults]() {
        if (cb.expandDiffDirs) cb.expandDiffDirs();
        else {
            model->expandDiffDirectoriesOnly();
            pairedResults->refreshNavigation();
        }
    });
    const bool sideHasLocal = (viewSide == 2)
        ? (!entry.rightPath.isEmpty() && !isVirtualPath(entry.rightPath))
        : (!entry.leftPath.isEmpty() && !isVirtualPath(entry.leftPath));
    QAction* inlineRenAct = menu.addAction(i18n::tr("原地重命名 (F2)"));
    inlineRenAct->setEnabled(!isBusy && sideHasLocal);
    connect(inlineRenAct, &QAction::triggered, this, [cb, row, viewSide]() {
        if (cb.beginInlineRename) cb.beginInlineRename(row, viewSide == 2);
    });
    QAction* renAct = menu.addAction(viewSide == 2 ? i18n::tr("重命名右侧...") : i18n::tr("重命名左侧..."));
    renAct->setEnabled(!isBusy && sideHasLocal);
    connect(renAct, &QAction::triggered, this, [cb, row, viewSide, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.renameSelected) cb.renameSelected(viewSide == 2);
    });
    QAction* touchAct = menu.addAction(i18n::tr("修改时间与属性..."));
    touchAct->setEnabled(!isBusy);
    connect(touchAct, &QAction::triggered, this, [cb, row, ensureRowSelected]() {
        ensureRowSelected(row);
        if (cb.touchSelected) cb.touchSelected();
    });
    const QString revealPath = (viewSide == 2 && !entry.rightPath.isEmpty())
        ? entry.rightPath : (!entry.leftPath.isEmpty() ? entry.leftPath : entry.rightPath);
    QAction* openWithAct = menu.addAction(i18n::tr("使用外部程序打开..."));
    openWithAct->setObjectName(QStringLiteral("folderOpenWithAction"));
    openWithAct->setEnabled(!revealPath.isEmpty() && !isVirtualPath(revealPath) && QFileInfo::exists(revealPath));
    connect(openWithAct, &QAction::triggered, this, [pairedResults, revealPath]() {
        invokeOpenWithDialog(pairedResults, revealPath);
    });
    QAction* revealAct = menu.addAction(i18n::tr("在资源管理器中显示"));
    revealAct->setEnabled(!revealPath.isEmpty() && !isVirtualPath(revealPath));
    connect(revealAct, &QAction::triggered, this, [revealPath]() {
        workflowux::revealInExplorer(revealPath);
    });
}

void FolderContextMenuBuilder::installShellMenus(workflowux::CompareShell* shell,
                                                 QObject* actionOwner,
                                                 const workflowux::AppMenus& menus,
                                                 const FolderShellControls& c,
                                                 const FolderShellCallbacks& cb,
                                                 FolderShellMenuRefs* outRefs)
{
    if (!shell || !outRefs) return;
    auto* recompareAction = new QAction(i18n::tr("重新比较"), shell);
    recompareAction->setObjectName(QStringLiteral("folderStartButtonMenuAction"));
    connect(recompareAction, &QAction::triggered, actionOwner, [cb]() {
        if (cb.startCompare) cb.startCompare();
    });
    connect(recompareAction, &QAction::changed, c.startButton, [recompareAction, btn = c.startButton]() {
        if (btn) btn->setEnabled(recompareAction->isEnabled());
    });
    outRefs->recompareAction = recompareAction;

    auto* cancelAction = new QAction(i18n::tr("取消"), shell);
    cancelAction->setObjectName(QStringLiteral("folderCancelButtonMenuAction"));
    connect(cancelAction, &QAction::triggered, actionOwner, [cb]() {
        if (cb.cancelCompare) cb.cancelCompare();
    });
    connect(cancelAction, &QAction::changed, c.cancelButton, [cancelAction, btn = c.cancelButton]() {
        if (btn) btn->setEnabled(cancelAction->isEnabled());
    });
    outRefs->cancelAction = cancelAction;

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{i18n::tr("重新比较"), nullptr, recompareAction},
                             {i18n::tr("取消"), nullptr, cancelAction}};

    auto* printPreviewAction = new QAction(i18n::tr("打印预览..."), shell);
    printPreviewAction->setObjectName(QStringLiteral("folderPrintPreviewAction"));
    printPreviewAction->setEnabled(false);
    connect(printPreviewAction, &QAction::triggered, actionOwner, [cb]() {
        if (cb.printPreview) cb.printPreview();
    });
    outRefs->printPreviewAction = printPreviewAction;

    auto* exportPdfAction = new QAction(i18n::tr("导出 PDF..."), shell);
    exportPdfAction->setObjectName(QStringLiteral("folderExportPdfAction"));
    exportPdfAction->setEnabled(false);
    connect(exportPdfAction, &QAction::triggered, actionOwner, [cb]() {
        if (cb.promptExportPdf) cb.promptExportPdf();
    });
    outRefs->exportPdfAction = exportPdfAction;

    auto* exportCascadeHtmlAction = new QAction(i18n::tr("导出级联 HTML 报告 (含子文件差异)..."), shell);
    exportCascadeHtmlAction->setObjectName(QStringLiteral("folderExportCascadeHtmlAction"));
    exportCascadeHtmlAction->setEnabled(false);
    connect(exportCascadeHtmlAction, &QAction::triggered, actionOwner, [cb]() {
        if (cb.promptExportCascadeHtml) cb.promptExportCascadeHtml();
    });
    outRefs->exportCascadeHtmlAction = exportCascadeHtmlAction;

    auto* exportFolderPatchAction = new QAction(i18n::tr("导出多文件差异补丁 (.patch)..."), shell);
    exportFolderPatchAction->setObjectName(QStringLiteral("folderExportPatchAction"));
    exportFolderPatchAction->setEnabled(false);
    connect(exportFolderPatchAction, &QAction::triggered, actionOwner, [cb]() {
        if (cb.promptExportFolderPatch) cb.promptExportFolderPatch();
    });
    outRefs->exportFolderPatchAction = exportFolderPatchAction;

    auto* refreshSelectedAction = new QAction(i18n::tr("刷新选中项/子目录"), shell);
    refreshSelectedAction->setObjectName(QStringLiteral("folderRefreshSelectedAction"));
    refreshSelectedAction->setShortcut(QKeySequence(QStringLiteral("Shift+F5")));
    refreshSelectedAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    refreshSelectedAction->setEnabled(false);
    connect(refreshSelectedAction, &QAction::triggered, actionOwner, [cb]() {
        if (cb.refreshSelectedSubset) cb.refreshSelectedSubset();
    });
    outRefs->refreshSelectedAction = refreshSelectedAction;

    auto* saveLeftSnapAct = new QAction(i18n::tr("保存左侧目录快照 (.bfcsnap)..."), actionOwner);
    saveLeftSnapAct->setObjectName(QStringLiteral("folderSaveLeftSnapshotAction"));
    connect(saveLeftSnapAct, &QAction::triggered, actionOwner, [cb]() { if (cb.saveSnapshot) cb.saveSnapshot(false); });
    auto* saveRightSnapAct = new QAction(i18n::tr("保存右侧目录快照 (.bfcsnap)..."), actionOwner);
    saveRightSnapAct->setObjectName(QStringLiteral("folderSaveRightSnapshotAction"));
    connect(saveRightSnapAct, &QAction::triggered, actionOwner, [cb]() { if (cb.saveSnapshot) cb.saveSnapshot(true); });
    auto* loadLeftSnapAct = new QAction(i18n::tr("加载快照到左侧 (.bfcsnap)..."), actionOwner);
    loadLeftSnapAct->setObjectName(QStringLiteral("folderLoadLeftSnapshotAction"));
    connect(loadLeftSnapAct, &QAction::triggered, actionOwner, [cb]() { if (cb.loadSnapshot) cb.loadSnapshot(false); });
    auto* loadRightSnapAct = new QAction(i18n::tr("加载快照到右侧 (.bfcsnap)..."), actionOwner);
    loadRightSnapAct->setObjectName(QStringLiteral("folderLoadRightSnapshotAction"));
    connect(loadRightSnapAct, &QAction::triggered, actionOwner, [cb]() { if (cb.loadSnapshot) cb.loadSnapshot(true); });

    shellCommands.file = {{i18n::tr("选择左侧文件夹..."), c.leftButton},
                          {i18n::tr("选择右侧文件夹..."), c.rightButton},
                          {QString(), nullptr, saveLeftSnapAct},
                          {QString(), nullptr, saveRightSnapAct},
                          {QString(), nullptr, loadLeftSnapAct},
                          {QString(), nullptr, loadRightSnapAct},
                          {i18n::tr("导出报告..."), c.exportButton},
                          {QString(), nullptr, exportCascadeHtmlAction},
                          {QString(), nullptr, exportFolderPatchAction},
                          {QString(), nullptr, printPreviewAction},
                          {QString(), nullptr, exportPdfAction}};

    auto* selectDiffAct = new QAction(i18n::tr("选中全部差异项"), actionOwner);
    selectDiffAct->setObjectName(QStringLiteral("folderSelectDifferencesAction"));
    connect(selectDiffAct, &QAction::triggered, actionOwner, [cb]() { if (cb.selectDifferences) cb.selectDifferences(); });
    auto* selectAllNewerAct = new QAction(i18n::tr("选中全部较新项"), actionOwner);
    selectAllNewerAct->setObjectName(QStringLiteral("folderSelectAllNewerAction"));
    connect(selectAllNewerAct, &QAction::triggered, actionOwner, [cb]() { if (cb.selectAllNewer) cb.selectAllNewer(); });
    auto* selectLeftNewerAct = new QAction(i18n::tr("选中左侧较新文件"), actionOwner);
    selectLeftNewerAct->setObjectName(QStringLiteral("folderSelectLeftNewerAction"));
    connect(selectLeftNewerAct, &QAction::triggered, actionOwner, [cb]() { if (cb.selectNewer) cb.selectNewer(false); });
    auto* selectRightNewerAct = new QAction(i18n::tr("选中右侧较新文件"), actionOwner);
    selectRightNewerAct->setObjectName(QStringLiteral("folderSelectRightNewerAction"));
    connect(selectRightNewerAct, &QAction::triggered, actionOwner, [cb]() { if (cb.selectNewer) cb.selectNewer(true); });
    auto* selectAllOrphanAct = new QAction(i18n::tr("选中全部仅单侧项"), actionOwner);
    selectAllOrphanAct->setObjectName(QStringLiteral("folderSelectAllOrphansAction"));
    connect(selectAllOrphanAct, &QAction::triggered, actionOwner, [cb]() { if (cb.selectAllOrphans) cb.selectAllOrphans(); });
    auto* selectLeftOrphanAct = new QAction(i18n::tr("选中仅左侧项"), actionOwner);
    selectLeftOrphanAct->setObjectName(QStringLiteral("folderSelectLeftOrphansAction"));
    connect(selectLeftOrphanAct, &QAction::triggered, actionOwner, [cb]() { if (cb.selectOrphans) cb.selectOrphans(false); });
    auto* selectRightOrphanAct = new QAction(i18n::tr("选中仅右侧项"), actionOwner);
    selectRightOrphanAct->setObjectName(QStringLiteral("folderSelectRightOrphansAction"));
    connect(selectRightOrphanAct, &QAction::triggered, actionOwner, [cb]() { if (cb.selectOrphans) cb.selectOrphans(true); });

    shellCommands.edit = {{i18n::tr("复制到左侧"), c.copyToLeftButton},
                          {i18n::tr("复制到右侧"), c.copyToRightButton},
                          {i18n::tr("移动到左侧"), c.moveToLeftButton},
                          {i18n::tr("移动到右侧"), c.moveToRightButton},
                          {i18n::tr("删除左侧"), c.deleteLeftButton},
                          {i18n::tr("删除右侧"), c.deleteRightButton},
                          {i18n::tr("重命名左侧"), c.renameLeftButton},
                          {i18n::tr("重命名右侧"), c.renameRightButton},
                          {i18n::tr("修改时间与属性..."), c.touchButton},
                          {QString(), nullptr, selectDiffAct},
                          {QString(), nullptr, selectAllNewerAct},
                          {QString(), nullptr, selectLeftNewerAct},
                          {QString(), nullptr, selectRightNewerAct},
                          {QString(), nullptr, selectAllOrphanAct},
                          {QString(), nullptr, selectLeftOrphanAct},
                          {QString(), nullptr, selectRightOrphanAct}};

    auto* filterGroup = new QActionGroup(shell);
    filterGroup->setExclusive(true);
    const QList<QPushButton*> shellFilterButtons = {c.allButton, c.differencesButton, c.sameButton};
    for (int i = 0; i < shellFilterButtons.size(); ++i) {
        auto* button = shellFilterButtons.at(i);
        auto* action = new QAction(button->text(), shell);
        outRefs->filterActions[i] = action;
        action->setObjectName(button->objectName() + QStringLiteral("MenuAction"));
        action->setCheckable(true);
        action->setChecked(c.filterCombo && i == c.filterCombo->currentIndex());
        action->setToolTip(button->toolTip());
        filterGroup->addAction(action);
        connect(action, &QAction::changed, button, [action, button]() {
            button->setEnabled(action->isEnabled());
            button->setChecked(action->isChecked());
        });
        connect(button, &QPushButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::triggered, actionOwner, [combo = c.filterCombo, cb, i]() {
            if (!combo) return;
            if (combo->currentIndex() == i) {
                if (cb.applyFilter) cb.applyFilter(i);
            } else {
                combo->setCurrentIndex(i);
            }
        });
    }

    const QList<QPair<int, QString>> advFilterSpecs = {
        {3, i18n::tr("仅左侧")},
        {4, i18n::tr("仅右侧")},
        {5, i18n::tr("仅读取错误")},
        {6, i18n::tr("仅左侧较新")},
        {7, i18n::tr("仅右侧较新")}
    };
    for (const auto& spec : advFilterSpecs) {
        const int idx = spec.first;
        auto* act = new QAction(spec.second, shell);
        act->setObjectName(QStringLiteral("folderViewFilterAction_%1").arg(idx));
        act->setCheckable(true);
        act->setChecked(c.filterCombo && c.filterCombo->currentIndex() == idx);
        filterGroup->addAction(act);
        outRefs->filterActions[idx] = act;
        connect(act, &QAction::triggered, actionOwner, [combo = c.filterCombo, cb, idx]() {
            if (!combo) return;
            if (combo->currentIndex() == idx) {
                if (cb.applyFilter) cb.applyFilter(idx);
            } else {
                combo->setCurrentIndex(idx);
            }
        });
    }

    auto* ignoreStructAct = new QAction(i18n::tr("忽略文件夹结构（扁平对比）"), shell);
    ignoreStructAct->setObjectName(QStringLiteral("folderIgnoreStructureAction"));
    ignoreStructAct->setCheckable(true);
    ignoreStructAct->setToolTip(i18n::tr("忽略子目录层级，按纯文件名跨目录配对并扁平展示所有文件"));
    connect(ignoreStructAct, &QAction::toggled, actionOwner, [cb](bool checked) {
        if (cb.toggleIgnoreStructure) cb.toggleIgnoreStructure(checked);
    });
    outRefs->ignoreStructureAction = ignoreStructAct;

    auto* expandDiffViewAct = new QAction(i18n::tr("仅展开含差异目录"), shell);
    expandDiffViewAct->setObjectName(QStringLiteral("folderViewExpandDiffDirsAction"));
    expandDiffViewAct->setToolTip(i18n::tr("折叠所有完全相同的子目录，仅展开包含差异或仅单侧文件的目录"));
    expandDiffViewAct->setEnabled(false);
    connect(expandDiffViewAct, &QAction::triggered, actionOwner, [cb]() {
        if (cb.expandDiffDirs) cb.expandDiffDirs();
    });
    outRefs->expandDiffDirsAction = expandDiffViewAct;

    auto* quickPreviewMenuAct = new QAction(i18n::tr("底部快速预览栏"), shell);
    quickPreviewMenuAct->setObjectName(QStringLiteral("folderViewQuickPreviewAction"));
    quickPreviewMenuAct->setCheckable(true);
    if (c.previewToggleButton) {
        quickPreviewMenuAct->setChecked(c.previewToggleButton->isChecked());
        connect(quickPreviewMenuAct, &QAction::toggled, c.previewToggleButton, [btn = c.previewToggleButton](bool on) {
            if (btn && btn->isChecked() != on) btn->click();
        });
        connect(c.previewToggleButton, &QPushButton::toggled, quickPreviewMenuAct, [quickPreviewMenuAct](bool on) {
            if (quickPreviewMenuAct->isChecked() != on) {
                QSignalBlocker b(quickPreviewMenuAct);
                quickPreviewMenuAct->setChecked(on);
            }
        });
    }

    auto* logViewMenuAct = new QAction(i18n::tr("操作日志面板"), shell);
    logViewMenuAct->setObjectName(QStringLiteral("folderViewLogAction"));
    logViewMenuAct->setCheckable(true);
    if (c.logToggleButton) {
        logViewMenuAct->setChecked(c.logToggleButton->isChecked());
        connect(logViewMenuAct, &QAction::toggled, c.logToggleButton, [btn = c.logToggleButton](bool on) {
            if (btn && btn->isChecked() != on) btn->setChecked(on);
        });
        connect(c.logToggleButton, &QToolButton::toggled, logViewMenuAct, [logViewMenuAct](bool on) {
            if (logViewMenuAct->isChecked() != on) {
                QSignalBlocker b(logViewMenuAct);
                logViewMenuAct->setChecked(on);
            }
        });
    }

    shellCommands.view = {{i18n::tr("全部"), nullptr, outRefs->filterActions[0]},
                          {i18n::tr("差异"), nullptr, outRefs->filterActions[1]},
                          {i18n::tr("相同"), nullptr, outRefs->filterActions[2]},
                          {QString(), nullptr, nullptr},
                          {QString(), nullptr, outRefs->filterActions[3]},
                          {QString(), nullptr, outRefs->filterActions[4]},
                          {QString(), nullptr, outRefs->filterActions[5]},
                          {QString(), nullptr, outRefs->filterActions[6]},
                          {QString(), nullptr, outRefs->filterActions[7]},
                          {QString(), nullptr, nullptr},
                          {i18n::tr("结构"), c.structureButton},
                          {QString(), nullptr, ignoreStructAct},
                          {i18n::tr("展开全部"), c.expandButton},
                          {QString(), nullptr, expandDiffViewAct},
                          {i18n::tr("折叠全部"), c.collapseButton},
                          {QString(), nullptr, refreshSelectedAction},
                          {QString(), nullptr, nullptr},
                          {QString(), nullptr, quickPreviewMenuAct},
                          {QString(), nullptr, logViewMenuAct}};
    auto* findInFilesAct = new QAction(i18n::tr("在差异文件中搜索内容..."), actionOwner);
    findInFilesAct->setObjectName(QStringLiteral("folderFindInFilesMenuAction"));
    findInFilesAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F")));
    findInFilesAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    findInFilesAct->setEnabled(false);
    connect(findInFilesAct, &QAction::triggered, actionOwner, [cb]() {
        if (cb.toggleFindInFiles) cb.toggleFindInFiles();
    });
    outRefs->findInFilesAction = findInFilesAct;

    auto* advFilterMenuAct = new QAction(i18n::tr("高级过滤（大小 / 日期 / 属性）..."), actionOwner);
    advFilterMenuAct->setObjectName(QStringLiteral("folderAdvancedFilterMenuAction"));
    connect(advFilterMenuAct, &QAction::triggered, actionOwner, [cb]() {
        if (cb.editAdvancedFilters) cb.editAdvancedFilters();
    });
    shellCommands.tools = {{QString(), nullptr, findInFilesAct},
                           {i18n::tr("高级规则"), c.advancedButton}, {i18n::tr("名称过滤"), c.filtersButton},
                           {QString(), nullptr, advFilterMenuAct},
                           {i18n::tr("文件夹同步"), c.syncButton}, {i18n::tr("暂停/继续操作"), c.pauseOperationsButton},
                           {i18n::tr("重试失败项"), c.retryOperationsButton}, {i18n::tr("恢复未完成任务"), c.resumeOperationsButton},
                           {i18n::tr("放弃恢复"), c.discardRecoveryButton}};
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell, i18n::tr("递归文件夹比较"), shellCommands, menus);
}
