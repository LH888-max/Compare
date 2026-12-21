#ifndef BFC_SQLITE_TABLE_ADAPTER_H
#define BFC_SQLITE_TABLE_ADAPTER_H

#include <QString>
#include <QStringList>

#include <functional>

namespace sqlitecompare {

using CancelCallback = std::function<bool()>;

bool isSqlitePath(const QString& path);
bool isAvailable(QString* error = nullptr);

QStringList tableNames(const QString& dbPath, QString* error = nullptr);

bool tableBounds(const QString& dbPath,
                 const QString& tableName,
                 int* firstRow,
                 int* lastRow,
                 int* firstCol,
                 int* lastCol,
                 quint64* totalCells,
                 QString* error = nullptr);

bool convertTableToTsv(const QString& dbPath,
                       const QString& tableName,
                       const QString& tsvPath,
                       QString* error = nullptr,
                       CancelCallback shouldCancel = CancelCallback());

bool readCell(const QString& dbPath,
              const QString& tableName,
              int row,
              int col,
              QString* value,
              QString* error = nullptr);

bool readRow(const QString& dbPath,
             const QString& tableName,
             int row,
             int maxCols,
             QStringList* values,
             QString* error = nullptr);

} // namespace sqlitecompare

#endif // BFC_SQLITE_TABLE_ADAPTER_H
