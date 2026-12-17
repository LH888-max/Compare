#ifndef XLSX_STREAM_READER_H
#define XLSX_STREAM_READER_H

#include "xlsx_table_adapter.h"

#include <QString>
#include <QStringList>

namespace xlsxstream {

QStringList sheetNamesFast(const QString& xlsxPath, QString* error);

bool sheetOriginStreaming(const QString& xlsxPath,
                          const QString& sheetName,
                          int* firstRow1Based,
                          int* firstCol1Based,
                          QString* error);

bool convertSheetStreaming(const QString& xlsxPath,
                           const QString& sheetName,
                           const QString& tsvPath,
                           QString* error,
                           xlsxcompare::CancelCallback shouldCancel,
                           const xlsxcompare::ReadOptions& options);

} // namespace xlsxstream

#endif // XLSX_STREAM_READER_H
