#include "workflowfactory.h"
#include "binarycomparepage.h"

namespace workflowfactory {

QWidget* createBinaryPage(QWidget* parent,
                          const workflowux::AppMenus& menus,
                          const HostBridge& bridge)
{
    auto* page = new BinaryComparePage(parent, menus);
    if (bridge.receiver && bridge.onAutoSessionRequested) {
        QObject::connect(page, &BinaryComparePage::autoSessionRequested,
                         bridge.receiver, [cb = bridge.onAutoSessionRequested]() { cb(); });
    }
    return page;
}

} // namespace workflowfactory
