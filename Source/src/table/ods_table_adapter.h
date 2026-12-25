#ifndef ODS_TABLE_ADAPTER_H
#define ODS_TABLE_ADAPTER_H

#include "xlsx_table_adapter.h"

namespace odscompare {

bool isOdsPath(const QString& path);
QStringList sheetNames(const QString& path, QString* error);
bool sheetBounds(const QString& path, const QString& sheetName,
                 int* firstRow, int* lastRow, int* firstCol, int* lastCol,
                 quint64* totalCells, QString* error);

bool convertSheetToTsv(const QString& path, const QString& sheetName, const QString& tsvPath,
                       QString* error, xlsxcompare::CancelCallback shouldCancel = xlsxcompare::CancelCallback(),
                       const xlsxcompare::ReadOptions& options = xlsxcompare::ReadOptions());

bool sheetDimensionOrigin(const QString& path, const QString& sheetName,
                          int* firstRow, int* firstCol, QString* error = nullptr);

bool readCell(const QString& path, const QString& sheetName, int row, int col,
              QString* value, QString* error = nullptr,
              const xlsxcompare::ReadOptions& options = xlsxcompare::ReadOptions());

bool readRow(const QString& path, const QString& sheetName, int row, int maxCols,
             QStringList* values, QString* error = nullptr,
             const xlsxcompare::ReadOptions& options = xlsxcompare::ReadOptions());

} // namespace odscompare

#endif // ODS_TABLE_ADAPTER_H
