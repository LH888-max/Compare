#include "workflowfactory.h"
#include "archivecomparedialog.h"
#include "executablecomparedialog.h"
#include "mediacomparedialog.h"
#include "registrycomparedialog.h"

namespace workflowfactory {

QWidget* createViewerPage(const QString& workflowId,
                          const QString& initLeft,
                          const QString& initRight,
                          QWidget* parent,
                          const workflowux::AppMenus& menus,
                          const HostBridge& bridge)
{
    if (workflowId == QLatin1String("archive")) {
        auto* page = new ArchiveCompareDialog(initLeft, initRight, parent, menus);
        if (bridge.receiver && bridge.onOpenArchiveFilesRequested) {
            QObject::connect(
                page, &ArchiveCompareDialog::openFilesRequested, bridge.receiver,
                [cb = bridge.onOpenArchiveFilesRequested](const QString& l, const QString& r) {
                    cb(l, r);
                });
        }
        return page;
    }
    if (workflowId == QLatin1String("executable")) {
        return new ExecutableCompareDialog(initLeft, initRight, parent, menus);
    }
    if (workflowId == QLatin1String("media")) {
        return new MediaCompareDialog(initLeft, initRight, parent, menus);
    }
    if (workflowId == QLatin1String("registry")) {
        return new RegistryCompareDialog(initLeft, initRight, parent, menus);
    }
    return nullptr;
}

} // namespace workflowfactory
