#ifndef EXECUTABLEREPORT_H
#define EXECUTABLEREPORT_H

#include "executablecomparer.h"

namespace executablecompare {

bool saveExecutableReportCsv(const QString& path,
                             const ExecutableCompareResult& result,
                             QString* error);

} // namespace executablecompare

#endif // EXECUTABLEREPORT_H
