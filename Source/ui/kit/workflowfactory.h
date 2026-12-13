#ifndef WORKFLOWFACTORY_H
#define WORKFLOWFACTORY_H

#include "workflowux.h"

#include <QString>
#include <QtGlobal>
#include <functional>

class QObject;
class QWidget;

namespace workflowfactory {

struct HostBridge {
    QObject* receiver = nullptr;
    std::function<void()> onAutoSessionRequested;
    std::function<void(QWidget*, const QString&, const QString&)> onOpenFilesRequested;
    std::function<void(QWidget*, const QString&, const QString&)> onOpenAsTextRequested;
    std::function<void(QWidget*)> onFolderResultsReset;
    std::function<void(const QString&, const QString&, quint64, quint64)> onOpenOffsetsRequested;
    std::function<void(const QString&, const QString&)> onOpenTwoWayMergeRequested;
    std::function<void(QWidget*, const QString&, const QString&, const QString&, const QString&, const QString&)>
        onOpenThreeWayMergeRequested;
    std::function<void(const QString&, const QString&)> onOpenArchiveFilesRequested;
};

QWidget* createBinaryPage(QWidget* parent,
                          const workflowux::AppMenus& menus,
                          const HostBridge& bridge);
QWidget* createFolderPage(const QString& workflowId,
                          const QString& initLeft,
                          const QString& initRight,
                          QWidget* parent,
                          const workflowux::AppMenus& menus,
                          const HostBridge& bridge);
QWidget* createTextPage(const QString& workflowId,
                        const QString& initLeft,
                        const QString& initRight,
                        QWidget* parent,
                        const workflowux::AppMenus& menus,
                        const HostBridge& bridge);
QWidget* createTablePage(const QString& initLeft,
                         const QString& initRight,
                         QWidget* parent,
                         const workflowux::AppMenus& menus);
QWidget* createImagePage(const QString& initLeft,
                         const QString& initRight,
                         QWidget* parent,
                         const workflowux::AppMenus& menus);
QWidget* createViewerPage(const QString& workflowId,
                          const QString& initLeft,
                          const QString& initRight,
                          QWidget* parent,
                          const workflowux::AppMenus& menus,
                          const HostBridge& bridge);

} // namespace workflowfactory

#endif // WORKFLOWFACTORY_H
