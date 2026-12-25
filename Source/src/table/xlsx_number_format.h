#ifndef XLSX_NUMBER_FORMAT_H
#define XLSX_NUMBER_FORMAT_H

#include <QString>

namespace xlsxnum {

QString builtinCode(int id);
QString formatNumber(const QString& raw, const QString& code);

} // namespace xlsxnum

#endif // XLSX_NUMBER_FORMAT_H
