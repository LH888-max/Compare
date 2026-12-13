#include "workflowfactory.h"
#include "imagecomparedialog.h"

namespace workflowfactory {

QWidget* createImagePage(const QString& initLeft,
                         const QString& initRight,
                         QWidget* parent,
                         const workflowux::AppMenus& menus)
{
    return new ImageCompareDialog(initLeft, initRight, parent, menus);
}

} // namespace workflowfactory
