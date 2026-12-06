#ifndef TABLEREPORT_H
#define TABLEREPORT_H

#include "tablecomparer.h"

namespace tablecompare {

bool saveTableReportCsv(const QString& path,
                        const QString& leftPath,
                        const QString& rightPath,
                        const TableCompareOptions& options,
                        const TableCompareResult& result,
                        QString* error);

QString buildTableReportHtml(const QString& leftPath,
                             const QString& rightPath,
                             const TableCompareOptions& options,
                             const TableCompareResult& result);

bool saveTableReportHtml(const QString& path,
                         const QString& leftPath,
                         const QString& rightPath,
                         const TableCompareOptions& options,
                         const TableCompareResult& result,
                         QString* error);

} // namespace tablecompare

#endif // TABLEREPORT_H
