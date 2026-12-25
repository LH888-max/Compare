#ifndef BFC_SQLITE_TABLE_ADAPTER_H
#define BFC_SQLITE_TABLE_ADAPTER_H

#include "tablecomparer.h"

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace sqlitecompare {

using CancelCallback = std::function<bool()>;

// Display/TSV token distinguishing SQL NULL from empty TEXT ("").
inline const QString& nullDisplayToken()
{
    static const QString kToken = QStringLiteral("<NULL>");
    return kToken;
}

inline const QString& schemaTabName()
{
    static const QString kName = QStringLiteral("结构差异");
    return kName;
}

struct SchemaObject {
    QString type;     // table / index / view / trigger
    QString name;
    QString tblName;
    QString sql;
};

struct SchemaDiffItem {
    enum Kind {
        LeftOnly,
        RightOnly,
        Modified
    };
    Kind kind = Modified;
    QString type;
    QString name;
    QString leftTblName;
    QString rightTblName;
    QString leftSql;
    QString rightSql;
};

// Thread-local RAII scope keeping read-only SQLite handles & sequential row
// cursors open across a batch of calls, releasing all Windows file locks
// deterministically on scope exit.
class ConnectionScope {
public:
    ConnectionScope();
    ~ConnectionScope();
    ConnectionScope(const ConnectionScope&) = delete;
    ConnectionScope& operator=(const ConnectionScope&) = delete;
private:
    bool active_ = false;
};

bool isSqlitePath(const QString& path);
bool hasSqliteMagicHeader(const QString& path, QString* error = nullptr);
bool isAvailable(QString* error = nullptr);

QStringList tableNames(const QString& dbPath, QString* error = nullptr);

QVector<SchemaObject> readSchema(const QString& dbPath, QString* error = nullptr);

QVector<SchemaDiffItem> diffSchemas(const QString& leftDbPath,
                                    const QString& rightDbPath,
                                    QString* error = nullptr);

tablecompare::TableCompareResult buildSchemaDiffResult(const QString& leftDbPath,
                                                       const QString& rightDbPath,
                                                       QString* error = nullptr);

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
