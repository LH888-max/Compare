#include "sqlite_table_adapter.h"
#include "atomicdocumentwriter.h"
#include "tablecomparer.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QLocale>

#include <charconv>
#include <mutex>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

constexpr int kSqliteOk = 0;
constexpr int kSqliteRow = 100;
constexpr int kSqliteDone = 101;
constexpr int kSqliteOpenReadOnly = 0x00000001;
constexpr int kSqliteOpenUri = 0x00000040;
constexpr int kSqliteInteger = 1;
constexpr int kSqliteFloat = 2;
constexpr int kSqliteText = 3;
constexpr int kSqliteBlob = 4;
constexpr int kSqliteNull = 5;

struct sqlite3;
struct sqlite3_stmt;

struct SqliteApi {
    using OpenV2Fn = int (*)(const char*, sqlite3**, int, const char*);
    using CloseFn = int (*)(sqlite3*);
    using PrepareV2Fn = int (*)(sqlite3*, const char*, int, sqlite3_stmt**, const char**);
    using StepFn = int (*)(sqlite3_stmt*);
    using FinalizeFn = int (*)(sqlite3_stmt*);
    using ColumnCountFn = int (*)(sqlite3_stmt*);
    using ColumnNameFn = const char* (*)(sqlite3_stmt*, int);
    using ColumnTypeFn = int (*)(sqlite3_stmt*, int);
    using ColumnTextFn = const unsigned char* (*)(sqlite3_stmt*, int);
    using ColumnInt64Fn = long long (*)(sqlite3_stmt*, int);
    using ColumnDoubleFn = double (*)(sqlite3_stmt*, int);
    using ColumnBytesFn = int (*)(sqlite3_stmt*, int);
    using ColumnBlobFn = const void* (*)(sqlite3_stmt*, int);
    using ErrMsgFn = const char* (*)(sqlite3*);
    using BusyTimeoutFn = int (*)(sqlite3*, int);

    bool loaded = false;
    OpenV2Fn openV2 = nullptr;
    CloseFn close = nullptr;
    PrepareV2Fn prepareV2 = nullptr;
    StepFn step = nullptr;
    FinalizeFn finalize = nullptr;
    ColumnCountFn columnCount = nullptr;
    ColumnNameFn columnName = nullptr;
    ColumnTypeFn columnType = nullptr;
    ColumnTextFn columnText = nullptr;
    ColumnInt64Fn columnInt64 = nullptr;
    ColumnDoubleFn columnDouble = nullptr;
    ColumnBytesFn columnBytes = nullptr;
    ColumnBlobFn columnBlob = nullptr;
    ErrMsgFn errMsg = nullptr;
    BusyTimeoutFn busyTimeout = nullptr;
};

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

const SqliteApi* loadSqliteApi(QString* error)
{
    static SqliteApi api;
    static std::once_flag initFlag;
    std::call_once(initFlag, []() {
#ifdef Q_OS_WIN
        HMODULE mod = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!mod) {
            mod = LoadLibraryExW(L"sqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        }
        if (!mod) {
            return;
        }
        auto bind = [mod](const char* name) { return GetProcAddress(mod, name); };
        api.openV2 = reinterpret_cast<SqliteApi::OpenV2Fn>(bind("sqlite3_open_v2"));
        api.close = reinterpret_cast<SqliteApi::CloseFn>(bind("sqlite3_close"));
        api.prepareV2 = reinterpret_cast<SqliteApi::PrepareV2Fn>(bind("sqlite3_prepare_v2"));
        api.step = reinterpret_cast<SqliteApi::StepFn>(bind("sqlite3_step"));
        api.finalize = reinterpret_cast<SqliteApi::FinalizeFn>(bind("sqlite3_finalize"));
        api.columnCount = reinterpret_cast<SqliteApi::ColumnCountFn>(bind("sqlite3_column_count"));
        api.columnName = reinterpret_cast<SqliteApi::ColumnNameFn>(bind("sqlite3_column_name"));
        api.columnType = reinterpret_cast<SqliteApi::ColumnTypeFn>(bind("sqlite3_column_type"));
        api.columnText = reinterpret_cast<SqliteApi::ColumnTextFn>(bind("sqlite3_column_text"));
        api.columnInt64 = reinterpret_cast<SqliteApi::ColumnInt64Fn>(bind("sqlite3_column_int64"));
        api.columnDouble = reinterpret_cast<SqliteApi::ColumnDoubleFn>(bind("sqlite3_column_double"));
        api.columnBytes = reinterpret_cast<SqliteApi::ColumnBytesFn>(bind("sqlite3_column_bytes"));
        api.columnBlob = reinterpret_cast<SqliteApi::ColumnBlobFn>(bind("sqlite3_column_blob"));
        api.errMsg = reinterpret_cast<SqliteApi::ErrMsgFn>(bind("sqlite3_errmsg"));
        api.busyTimeout = reinterpret_cast<SqliteApi::BusyTimeoutFn>(bind("sqlite3_busy_timeout"));
        api.loaded = api.openV2 && api.close && api.prepareV2 && api.step && api.finalize
            && api.columnCount && api.columnName && api.columnType && api.columnText
            && api.columnInt64 && api.columnDouble && api.columnBytes && api.columnBlob && api.errMsg;
#endif
    });
    if (!api.loaded && error) {
        *error = text("未找到可用的 SQLite 读取组件（winsqlite3.dll）。");
    }
    return api.loaded ? &api : nullptr;
}

bool hasSqliteMagic(const QString& path, QString* error)
{
    const QFileInfo info(path);
    if (!info.isFile()) {
        if (error) *error = text("SQLite 数据库文件不存在：") + path;
        return false;
    }
    if (info.size() == 0) {
        if (error) *error = text("SQLite 数据库文件为空：") + path;
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开 SQLite 数据库文件：") + path;
        return false;
    }
    const QByteArray header = file.read(16);
    static const QByteArray kMagic("SQLite format 3\0", 16);
    if (header != kMagic) {
        if (error) *error = text("不是有效的 SQLite 3 数据库文件：") + info.fileName();
        return false;
    }
    return true;
}

QString quoteIdent(const QString& name)
{
    QString out = name;
    out.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + out + QLatin1Char('"');
}

QString tsvField(const QString& value)
{
    QString clipped = value;
    if (clipped.size() > tablecompare::kMaxGridCellChars) {
        clipped = clipped.left(tablecompare::kMaxGridCellChars) + QChar(0x2026);
    }
    const bool quoted = clipped.contains(QLatin1Char('\t'))
        || clipped.contains(QLatin1Char('\r'))
        || clipped.contains(QLatin1Char('\n'))
        || clipped.contains(QLatin1Char('"'));
    if (!quoted) {
        return clipped;
    }
    clipped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + clipped + QLatin1Char('"');
}

QString readColumnString(const SqliteApi* api, sqlite3_stmt* stmt, int col)
{
    switch (api->columnType(stmt, col)) {
    case kSqliteNull:
        return QString();
    case kSqliteInteger:
        return QString::number(static_cast<qint64>(api->columnInt64(stmt, col)));
    case kSqliteFloat: {
        const double d = api->columnDouble(stmt, col);
        char buf[64];
        const auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), d);
        if (ec == std::errc{}) {
            return QString::fromLatin1(buf, static_cast<qsizetype>(ptr - buf));
        }
        return QLocale::c().toString(d, 'g', 15);
    }
    case kSqliteBlob: {
        const void* ptr = api->columnBlob(stmt, col);
        const int bytes = api->columnBytes(stmt, col);
        if (!ptr || bytes <= 0) {
            return text("[二进制 0 字节]");
        }
        const QByteArray digest = QCryptographicHash::hash(
            QByteArrayView(static_cast<const char*>(ptr), bytes),
            QCryptographicHash::Sha1).toHex().left(8);
        return text("[二进制 %1 字节 #%2]").arg(bytes).arg(QString::fromLatin1(digest));
    }
    case kSqliteText:
    default: {
        const unsigned char* ptr = api->columnText(stmt, col);
        const int bytes = api->columnBytes(stmt, col);
        if (!ptr || bytes <= 0) return QString();
        return QString::fromUtf8(reinterpret_cast<const char*>(ptr), bytes);
    }
    }
}

struct ScopedDb {
    const SqliteApi* api = nullptr;
    sqlite3* db = nullptr;
    ~ScopedDb() { if (api && db) api->close(db); }
};

struct ScopedStmt {
    const SqliteApi* api = nullptr;
    sqlite3_stmt* stmt = nullptr;
    ~ScopedStmt() { if (api && stmt) api->finalize(stmt); }
};

bool openReadOnly(const SqliteApi* api, const QString& dbPath, ScopedDb* out, QString* error)
{
    if (!hasSqliteMagic(dbPath, error)) {
        return false;
    }
    out->api = api;
    const QByteArray utf8Path = dbPath.toUtf8();
    int rc = api->openV2(utf8Path.constData(), &out->db, kSqliteOpenReadOnly, nullptr);
    if (rc != kSqliteOk) {
        if (out->db) {
            api->close(out->db);
            out->db = nullptr;
        }
        // Fallback to immutable read-only URI for databases on read-only media.
        const QByteArray absUtf8 = QFileInfo(dbPath).absoluteFilePath().toUtf8();
        const QByteArray encoded = absUtf8.toPercentEncoding("/:");
        const QByteArray uriUtf8 = "file:///" + encoded + "?immutable=1";
        rc = api->openV2(uriUtf8.constData(), &out->db, kSqliteOpenReadOnly | kSqliteOpenUri, nullptr);
    }
    if (rc != kSqliteOk || !out->db) {
        if (error) {
            const QString msg = out->db ? QString::fromUtf8(api->errMsg(out->db)) : QString();
            *error = text("无法以只读方式打开 SQLite 数据库：%1%2")
                .arg(QFileInfo(dbPath).fileName(), msg.isEmpty() ? QString() : text("（%1）").arg(msg));
        }
        if (out->db) {
            api->close(out->db);
            out->db = nullptr;
        }
        return false;
    }
    if (api->busyTimeout) {
        api->busyTimeout(out->db, 1000);
    }
    return true;
}

bool prepareQuery(const SqliteApi* api, sqlite3* db, const QString& sql, ScopedStmt* out, QString* error)
{
    out->api = api;
    const QByteArray utf8Sql = sql.toUtf8();
    const int rc = api->prepareV2(db, utf8Sql.constData(), utf8Sql.size(), &out->stmt, nullptr);
    if (rc != kSqliteOk || !out->stmt) {
        if (error) {
            *error = text("无法读取 SQLite 数据表：%1").arg(QString::fromUtf8(api->errMsg(db)));
        }
        return false;
    }
    return true;
}

} // namespace

namespace sqlitecompare {

bool isSqlitePath(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("db")
        || suffix == QLatin1String("sqlite")
        || suffix == QLatin1String("sqlite3");
}

bool isAvailable(QString* error)
{
    return loadSqliteApi(error) != nullptr;
}

QStringList tableNames(const QString& dbPath, QString* error)
{
    const SqliteApi* api = loadSqliteApi(error);
    if (!api) return {};

    ScopedDb db;
    if (!openReadOnly(api, dbPath, &db, error)) return {};

    ScopedStmt stmt;
    const QString sql = QStringLiteral(
        "SELECT name FROM sqlite_master "
        "WHERE type IN ('table','view') AND name NOT LIKE 'sqlite\\_%' ESCAPE '\\' "
        "ORDER BY CASE type WHEN 'table' THEN 0 ELSE 1 END, name COLLATE NOCASE");
    if (!prepareQuery(api, db.db, sql, &stmt, error)) return {};

    QStringList names;
    while (api->step(stmt.stmt) == kSqliteRow) {
        const QString name = readColumnString(api, stmt.stmt, 0);
        if (!name.isEmpty()) {
            names.append(name);
        }
    }
    return names;
}

bool tableBounds(const QString& dbPath,
                 const QString& tableName,
                 int* firstRow,
                 int* lastRow,
                 int* firstCol,
                 int* lastCol,
                 quint64* totalCells,
                 QString* error)
{
    if (tableName.isEmpty()) {
        if (error) *error = text("未指定 SQLite 数据表名称。");
        return false;
    }
    const SqliteApi* api = loadSqliteApi(error);
    if (!api) return false;

    ScopedDb db;
    if (!openReadOnly(api, dbPath, &db, error)) return false;

    const QString quoted = quoteIdent(tableName);
    int colCount = 0;
    {
        ScopedStmt schemaStmt;
        if (!prepareQuery(api, db.db, QStringLiteral("SELECT * FROM %1 LIMIT 0").arg(quoted),
                          &schemaStmt, error)) {
            return false;
        }
        colCount = api->columnCount(schemaStmt.stmt);
    }

    qint64 dataRows = 0;
    {
        ScopedStmt countStmt;
        if (!prepareQuery(api, db.db, QStringLiteral("SELECT COUNT(*) FROM %1").arg(quoted),
                          &countStmt, error)) {
            return false;
        }
        const int rc = api->step(countStmt.stmt);
        if (rc != kSqliteRow) {
            if (error) *error = text("读取 SQLite 数据表行数失败：") + tableName;
            return false;
        }
        dataRows = static_cast<qint64>(api->columnInt64(countStmt.stmt, 0));
    }
    const int totalRows = static_cast<int>(qMin<qint64>(dataRows + 1, 2000000));
    if (firstRow) *firstRow = 1;
    if (lastRow) *lastRow = qMax(1, totalRows);
    if (firstCol) *firstCol = 1;
    if (lastCol) *lastCol = qMax(1, colCount);
    if (totalCells) {
        *totalCells = static_cast<quint64>(qMax(0LL, dataRows + 1))
            * static_cast<quint64>(qMax(0, colCount));
    }
    return true;
}

bool convertTableToTsv(const QString& dbPath,
                       const QString& tableName,
                       const QString& tsvPath,
                       QString* error,
                       CancelCallback shouldCancel)
{
    if (tableName.isEmpty()) {
        if (error) *error = text("未指定 SQLite 数据表名称。");
        return false;
    }
    const SqliteApi* api = loadSqliteApi(error);
    if (!api) return false;

    ScopedDb db;
    if (!openReadOnly(api, dbPath, &db, error)) return false;

    ScopedStmt stmt;
    const QString sql = QStringLiteral("SELECT * FROM %1").arg(quoteIdent(tableName));
    if (!prepareQuery(api, db.db, sql, &stmt, error)) return false;

    const int rawCols = api->columnCount(stmt.stmt);
    const int colCount = qMin(rawCols, tablecompare::kMaxGridColumns);
    if (colCount <= 0) {
        return atomicwriter::writeBytes(tsvPath, QByteArray(), error);
    }

    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        tsvPath,
        [&](QIODevice& out, QString* writerErr) -> bool {
            QByteArray header;
            for (int c = 0; c < colCount; ++c) {
                if (c > 0) header.append('\t');
                const char* cname = api->columnName(stmt.stmt, c);
                header.append(tsvField(cname ? QString::fromUtf8(cname) : QString()).toUtf8());
            }
            header.append('\n');
            if (out.write(header) != header.size()) {
                if (writerErr) *writerErr = text("写入 SQLite 临时表格表头失败。");
                return false;
            }

            quint64 rowCount = 0;
            QByteArray line;
            line.reserve(256);
            while (true) {
                if ((rowCount & 1023ull) == 0 && shouldCancel && shouldCancel()) {
                    return false;
                }
                const int rc = api->step(stmt.stmt);
                if (rc == kSqliteDone) break;
                if (rc != kSqliteRow) {
                    if (writerErr) {
                        *writerErr = text("读取 SQLite 数据行失败：%1")
                            .arg(QString::fromUtf8(api->errMsg(db.db)));
                    }
                    return false;
                }
                line.clear();
                for (int c = 0; c < colCount; ++c) {
                    if (c > 0) line.append('\t');
                    line.append(tsvField(readColumnString(api, stmt.stmt, c)).toUtf8());
                }
                line.append('\n');
                if (out.write(line) != line.size()) {
                    if (writerErr) *writerErr = text("写入 SQLite 临时表格记录失败。");
                    return false;
                }
                ++rowCount;
            }
            return true;
        },
        nullptr,
        &writeErr);

    if (!ok && error && error->isEmpty()) {
        *error = writeErr.isEmpty() ? text("导出 SQLite 数据表失败。") : writeErr;
    }
    return ok;
}

bool readRow(const QString& dbPath,
             const QString& tableName,
             int row,
             int maxCols,
             QStringList* values,
             QString* error)
{
    if (!values) return false;
    values->clear();
    if (row < 1 || tableName.isEmpty()) {
        if (error) *error = text("SQLite 行号或表名无效。");
        return false;
    }
    const SqliteApi* api = loadSqliteApi(error);
    if (!api) return false;

    ScopedDb db;
    if (!openReadOnly(api, dbPath, &db, error)) return false;

    const QString quoted = quoteIdent(tableName);
    if (row == 1) {
        ScopedStmt stmt;
        if (!prepareQuery(api, db.db, QStringLiteral("SELECT * FROM %1 LIMIT 0").arg(quoted),
                          &stmt, error)) {
            return false;
        }
        const int cols = qMin(api->columnCount(stmt.stmt), maxCols > 0 ? maxCols : tablecompare::kMaxGridColumns);
        for (int c = 0; c < cols; ++c) {
            const char* cname = api->columnName(stmt.stmt, c);
            values->append(cname ? QString::fromUtf8(cname) : QString());
        }
        return true;
    }

    ScopedStmt stmt;
    const QString sql = QStringLiteral("SELECT * FROM %1 LIMIT 1 OFFSET %2")
        .arg(quoted)
        .arg(row - 2);
    if (!prepareQuery(api, db.db, sql, &stmt, error)) return false;
    if (api->step(stmt.stmt) != kSqliteRow) {
        return false;
    }
    const int cols = qMin(api->columnCount(stmt.stmt), maxCols > 0 ? maxCols : tablecompare::kMaxGridColumns);
    for (int c = 0; c < cols; ++c) {
        values->append(readColumnString(api, stmt.stmt, c));
    }
    return true;
}

bool readCell(const QString& dbPath,
              const QString& tableName,
              int row,
              int col,
              QString* value,
              QString* error)
{
    if (!value || col < 1) return false;
    value->clear();
    QStringList cols;
    if (!readRow(dbPath, tableName, row, col, &cols, error)) {
        return false;
    }
    if (col - 1 < cols.size()) {
        *value = cols.at(col - 1);
    }
    return true;
}

} // namespace sqlitecompare
