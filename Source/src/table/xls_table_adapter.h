#ifndef XLS_TABLE_ADAPTER_H
#define XLS_TABLE_ADAPTER_H

#include "xlsx_table_adapter.h"

namespace xlscompare {

constexpr quint64 kMaxFileBytes = 64ull * 1024ull * 1024ull;
constexpr quint64 kMaxCells = 1000000ull;

bool isXlsPath(const QString& path);

QStringList sheetNames(const QString& path, QString* error);

bool convertSheetToTsv(const QString& path,
                       const QString& sheetName,
                       const QString& tsvPath,
                       QString* error,
                       xlsxcompare::CancelCallback shouldCancel = xlsxcompare::CancelCallback(),
                       const xlsxcompare::ReadOptions& options = xlsxcompare::ReadOptions());

bool sheetDimensionOrigin(const QString& path,
                          const QString& sheetName,
                          int* firstRow1Based,
                          int* firstCol1Based,
                          QString* error = nullptr);

bool readCell(const QString& path,
              const QString& sheetName,
              int row1Based,
              int col1Based,
              QString* valueOut,
              QString* error = nullptr,
              const xlsxcompare::ReadOptions& options = xlsxcompare::ReadOptions());

bool readRow(const QString& path,
             const QString& sheetName,
             int row1Based,
             int maxCols,
             QStringList* rowOut,
             QString* error = nullptr,
             const xlsxcompare::ReadOptions& options = xlsxcompare::ReadOptions());

} // namespace xlscompare

#endif // XLS_TABLE_ADAPTER_H
