#ifndef BFC_ARCHIVEWRITEACTIONS_H
#define BFC_ARCHIVEWRITEACTIONS_H

#include <QMenu>
#include <QString>
#include <QWidget>

#include <functional>

namespace archivewriteactions {

struct TargetContext {
    QString leftArchivePath;
    QString rightArchivePath;
    QString entryPath;
    bool isDirectory = false;
    bool hasLeft = false;
    bool hasRight = false;
};

void populateContextMenu(QMenu& menu,
                         QWidget* parent,
                         const TargetContext& ctx,
                         const std::function<void()>& onModified,
                         const std::function<void(bool, const QString&)>& onBusyChanged = {});

} // namespace archivewriteactions

#endif // BFC_ARCHIVEWRITEACTIONS_H
