#ifndef REGISTRYREPORT_H
#define REGISTRYREPORT_H

#include "registrycomparer.h"

namespace registrycompare {

bool saveRegistryReportCsv(const QString& path,
                           const RegistryCompareResult& result,
                           QString* error = 0);

} // namespace registrycompare

#endif // REGISTRYREPORT_H
