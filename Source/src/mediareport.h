#ifndef MEDIAREPORT_H
#define MEDIAREPORT_H

#include "mediacomparer.h"

namespace mediacompare {

bool saveMediaReportCsv(const QString& path,
                        const MediaCompareResult& result,
                        QString* error);

} // namespace mediacompare

#endif // MEDIAREPORT_H
