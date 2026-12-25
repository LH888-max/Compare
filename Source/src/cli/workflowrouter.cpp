#include "workflowrouter.h"

#include "formatregistry.h"

#include <QFileInfo>

namespace workflowrouter {

QString routeFiles(const QString& leftPath, const QString& rightPath)
{
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const QString routeLeft = leftPath.isEmpty() ? rightPath : leftPath;
    const QString routeRight = rightPath.isEmpty() ? leftPath : rightPath;
    const QString wf = formatregistry::routeWorkflow(routeLeft, routeRight);
    if (singleSide) {
        if (wf == QLatin1String("text") || wf == QLatin1String("image")) {
            return wf;
        }
        if (wf == QLatin1String("registry")) {
            return QStringLiteral("text");
        }
        if (wf == QLatin1String("table")) {
            const QString ext = QFileInfo(routeLeft).suffix().toLower();
            if (ext != QLatin1String("xlsx") && ext != QLatin1String("xlsm")
                && ext != QLatin1String("ods")) {
                return QStringLiteral("text");
            }
        }
        return QStringLiteral("binary");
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
        return QStringLiteral("folder");
    }
    return routeFiles(leftPath, rightPath);
}

} // namespace workflowrouter
