#ifndef ARCHIVEREPORT_H
#define ARCHIVEREPORT_H

#include "archivecomparer.h"

#include <QJsonObject>

namespace archivecompare {

bool archiveResultEqual(const ArchiveCompareResult& result);
QJsonObject archiveResultJson(const ArchiveCompareResult& result, int maxEntries = 0);
bool saveArchiveReportJson(const QString& path,
                           const QString& leftPath,
                           const QString& rightPath,
                           const ArchiveCompareResult& result,
                           QString* error);

} // namespace archivecompare

#endif // ARCHIVEREPORT_H
