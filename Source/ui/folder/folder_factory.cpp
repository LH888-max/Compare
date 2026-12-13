#include "workflowfactory.h"
#include "foldercomparedialog.h"
#include "foldermergedialog.h"

namespace workflowfactory {

QWidget* createFolderPage(const QString& workflowId,
                          const QString& initLeft,
                          const QString& initRight,
                          QWidget* parent,
                          const workflowux::AppMenus& menus,
                          const HostBridge& bridge)
{
    if (workflowId == QLatin1String("foldermerge")) {
        auto* page = new FolderMergeDialog(QString(), initLeft, initRight, parent, menus);
        if (bridge.receiver && bridge.onOpenThreeWayMergeRequested) {
            QObject::connect(
                page, &FolderMergeDialog::openTextMergeRequested, bridge.receiver,
                [page, cb = bridge.onOpenThreeWayMergeRequested](
                    const QString& basePath, const QString& leftPath,
                    const QString& rightPath, const QString& outputPath,
                    const QString& relPath) {
                    cb(page, basePath, leftPath, rightPath, outputPath, relPath);
                });
        }
        return page;
    }

    auto* page = new FolderCompareDialog(parent, menus);
    if (workflowId == QLatin1String("foldersync")) {
        page->setSyncFocusedMode(true);
    }
    if (bridge.receiver) {
        if (bridge.onOpenFilesRequested) {
            QObject::connect(
                page, &FolderCompareDialog::openFilesRequested, bridge.receiver,
                [page, cb = bridge.onOpenFilesRequested](const QString& l, const QString& r) {
                    cb(page, l, r);
                });
        }
        if (bridge.onOpenAsTextRequested) {
            QObject::connect(
                page, &FolderCompareDialog::openAsTextRequested, bridge.receiver,
                [page, cb = bridge.onOpenAsTextRequested](const QString& l, const QString& r) {
                    cb(page, l, r);
                });
        }
        if (bridge.onFolderResultsReset) {
            QObject::connect(
                page, &FolderCompareDialog::resultsReset, bridge.receiver,
                [page, cb = bridge.onFolderResultsReset]() { cb(page); });
        }
    }
    return page;
}

} // namespace workflowfactory
