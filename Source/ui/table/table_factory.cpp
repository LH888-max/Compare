#include "workflowfactory.h"
#include "tablecomparedialog.h"

namespace workflowfactory {

QWidget* createTablePage(const QString& initLeft,
                         const QString& initRight,
                         QWidget* parent,
                         const workflowux::AppMenus& menus)
{
    return new TableCompareDialog(initLeft, initRight, parent, menus);
}

} // namespace workflowfactory
