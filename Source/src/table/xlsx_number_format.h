#ifndef XLSX_NUMBER_FORMAT_H
#define XLSX_NUMBER_FORMAT_H

#include <QString>

namespace xlsxnum {

enum class DateKind {
    NotDate,
    Calendar,
    Clock,
    Elapsed
};

QString builtinCode(int id);
DateKind classifyDateFormat(int numFmtId, const QString& rawCode);
QString formatDateSerial(double serial, DateKind kind, bool macEpoch);
QString formatNumber(const QString& raw, const QString& code);

} // namespace xlsxnum

#endif // XLSX_NUMBER_FORMAT_H
