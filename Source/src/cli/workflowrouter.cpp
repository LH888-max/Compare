#include "workflowrouter.h"

#include "formatregistry.h"
#include "workflowid.h"

#include <QFileInfo>

namespace workflowrouter {

QString routeFiles(const QString& leftPath, const QString& rightPath)
{
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const QString routeLeft = leftPath.isEmpty() ? rightPath : leftPath;
    const QString routeRight = rightPath.isEmpty() ? leftPath : rightPath;
    const QString wf = formatregistry::routeWorkflow(routeLeft, routeRight);
    if (singleSide) {
        if (wf == QLatin1String(workflowid::kText) || wf == QLatin1String(workflowid::kImage)) {
            return wf;
        }
        if (wf == QLatin1String(workflowid::kRegistry)) {
            return workflowid::id(workflowid::kText);
        }
        if (wf == QLatin1String(workflowid::kTable)) {
            const QString ext = QFileInfo(routeLeft).suffix().toLower();
            if (ext != QLatin1String("xlsx") && ext != QLatin1String("xlsm")
                && ext != QLatin1String("xls") && ext != QLatin1String("ods")) {
                return workflowid::id(workflowid::kText);
            }
        }
        return workflowid::id(workflowid::kBinary);
    }
    return wf;
}

QString routePaths(const QString& leftPath, const QString& rightPath)
{
    const QFileInfo leftInfo(leftPath);
    const QFileInfo rightInfo(rightPath);
    const bool leftIsDir = !leftPath.isEmpty() && leftInfo.exists() && leftInfo.isDir();
    const bool rightIsDir = !rightPath.isEmpty() && rightInfo.exists() && rightInfo.isDir();
    if ((leftIsDir && rightIsDir)
        || (leftIsDir && rightPath.isEmpty())
        || (rightIsDir && leftPath.isEmpty())) {
        return workflowid::id(workflowid::kFolder);
    }
    return routeFiles(leftPath, rightPath);
}

} // namespace workflowrouter
