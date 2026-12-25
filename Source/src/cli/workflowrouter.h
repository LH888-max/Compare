#ifndef WORKFLOWROUTER_H
#define WORKFLOWROUTER_H

#include <QString>

namespace workflowrouter {

QString routeFiles(const QString& leftPath, const QString& rightPath);
QString routePaths(const QString& leftPath, const QString& rightPath);

} // namespace workflowrouter

#endif // WORKFLOWROUTER_H
