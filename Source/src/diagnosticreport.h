#ifndef DIAGNOSTICREPORT_H
#define DIAGNOSTICREPORT_H

#include <QString>

namespace diagnostics {

QString reportText();
bool saveReport(const QString& path, QString* error = 0);

} // namespace diagnostics

#endif // DIAGNOSTICREPORT_H
