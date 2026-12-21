#include "sqlite_table_adapter.h"
#include "atomicdocumentwriter.h"
#include "tablecomparer.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QLocale>
#include <QSet>

#include <algorithm>
#include <charconv>
#include <limits>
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
        return sqlitecompare::nullDisplayToken();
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

struct ScopedStmt {
    const SqliteApi* api = nullptr;
    sqlite3_stmt* stmt = nullptr;
    ~ScopedStmt() { if (api && stmt) api->finalize(stmt); }
};

bool openRawReadOnly(const SqliteApi* api, const QString& dbPath, sqlite3** outDb, QString* error)
{
    *outDb = nullptr;
    if (!hasSqliteMagic(dbPath, error)) {
        return false;
    }
    const QByteArray utf8Path = dbPath.toUtf8();
    int rc = api->openV2(utf8Path.constData(), outDb, kSqliteOpenReadOnly, nullptr);
    if (rc != kSqliteOk) {
        if (*outDb) {
            api->close(*outDb);
            *outDb = nullptr;
        }
        // Fallback to immutable read-only URI for databases on read-only media.
        const QByteArray absUtf8 = QFileInfo(dbPath).absoluteFilePath().toUtf8();
        const QByteArray encoded = absUtf8.toPercentEncoding("/:");
        const QByteArray uriUtf8 = "file:///" + encoded + "?immutable=1";
        rc = api->openV2(uriUtf8.constData(), outDb, kSqliteOpenReadOnly | kSqliteOpenUri, nullptr);
    }
    if (rc != kSqliteOk || !*outDb) {
        if (error) {
            const QString msg = *outDb ? QString::fromUtf8(api->errMsg(*outDb)) : QString();
            *error = text("无法以只读方式打开 SQLite 数据库：%1%2")
                .arg(QFileInfo(dbPath).fileName(), msg.isEmpty() ? QString() : text("（%1）").arg(msg));
        }
        if (*outDb) {
            api->close(*outDb);
            *outDb = nullptr;
        }
        return false;
    }
    if (api->busyTimeout) {
        api->busyTimeout(*outDb, 1000);
    }
    return true;
}

struct CachedConnection {
    const SqliteApi* api = nullptr;
    sqlite3* db = nullptr;
    QString normPath;
    qint64 fileSize = -1;
    qint64 modifiedMs = -1;
    QString cursorTable;
    sqlite3_stmt* cursorStmt = nullptr;
    int cursorRow = -1; // 1-based data row (row 2 = first data row)
    quint64 lastUsed = 0;

    void finalizeCursor()
    {
        if (api && cursorStmt) {
            api->finalize(cursorStmt);
        }
        cursorStmt = nullptr;
        cursorTable.clear();
        cursorRow = -1;
    }

    void closeAll()
    {
        finalizeCursor();
        if (api && db) {
            api->close(db);
        }
        db = nullptr;
        api = nullptr;
    }
};

struct ThreadConnectionPool {
    int depth = 0;
    quint64 tick = 0;
    QHash<QString, CachedConnection> entries;

    void clear()
    {
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            it.value().closeAll();
        }
        entries.clear();
        tick = 0;
    }

    ~ThreadConnectionPool()
    {
        clear();
    }
};

thread_local ThreadConnectionPool t_pool;

constexpr int kMaxCachedConnections = 8;

QString normalizeCacheKey(const QString& path)
{
    QString norm = QFileInfo(path).absoluteFilePath();
#ifdef Q_OS_WIN
    norm = norm.toLower();
#endif
    return norm;
}

struct DbLease {
    const SqliteApi* api = nullptr;
    sqlite3* db = nullptr;
    CachedConnection* cached = nullptr;
    bool owned = false;

    ~DbLease()
    {
        if (owned && api && db) {
            api->close(db);
        }
    }
};

bool acquireReadOnly(const SqliteApi* api, const QString& dbPath, DbLease* out, QString* error)
{
    out->api = api;
    out->db = nullptr;
    out->cached = nullptr;
    out->owned = false;

    if (t_pool.depth > 0) {
        const QFileInfo info(dbPath);
        const QString key = normalizeCacheKey(dbPath);
        const qint64 sz = info.isFile() ? info.size() : -1;
        const qint64 mtime = info.isFile() ? info.lastModified().toMSecsSinceEpoch() : -1;

        auto it = t_pool.entries.find(key);
        if (it != t_pool.entries.end()) {
            if (it.value().db && it.value().fileSize == sz && it.value().modifiedMs == mtime) {
                it.value().lastUsed = ++t_pool.tick;
                out->db = it.value().db;
                out->cached = &it.value();
                out->owned = false;
                return true;
            }
            it.value().closeAll();
            t_pool.entries.erase(it);
        }

        if (t_pool.entries.size() >= kMaxCachedConnections) {
            QString oldestKey;
            quint64 oldestTick = std::numeric_limits<quint64>::max();
            for (auto p = t_pool.entries.cbegin(); p != t_pool.entries.cend(); ++p) {
                if (p.value().lastUsed < oldestTick) {
                    oldestTick = p.value().lastUsed;
                    oldestKey = p.key();
                }
            }
            if (!oldestKey.isEmpty()) {
                auto drop = t_pool.entries.find(oldestKey);
                if (drop != t_pool.entries.end()) {
                    drop.value().closeAll();
                    t_pool.entries.erase(drop);
                }
            }
        }

        sqlite3* rawDb = nullptr;
        if (!openRawReadOnly(api, dbPath, &rawDb, error)) {
            return false;
        }
        CachedConnection entry;
        entry.api = api;
        entry.db = rawDb;
        entry.normPath = key;
        entry.fileSize = sz;
        entry.modifiedMs = mtime;
        entry.lastUsed = ++t_pool.tick;
        auto inserted = t_pool.entries.insert(key, entry);
        out->db = rawDb;
        out->cached = &inserted.value();
        out->owned = false;
        return true;
    }

    sqlite3* rawDb = nullptr;
    if (!openRawReadOnly(api, dbPath, &rawDb, error)) {
        return false;
    }
    out->db = rawDb;
    out->owned = true;
    return true;
}

QString normalizeSqlForCompare(const QString& raw)
{
    QString s = raw;
    s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    s.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    s = s.trimmed();
    while (s.endsWith(QLatin1Char(';'))) {
        s.chop(1);
        s = s.trimmed();
    }
    return s;
}

QString schemaTypeLabel(const QString& type)
{
    if (type == QLatin1String("table")) return text("表");
    if (type == QLatin1String("index")) return text("索引");
    if (type == QLatin1String("view")) return text("视图");
    if (type == QLatin1String("trigger")) return text("触发器");
    return type;
}

QString schemaObjectKey(const sqlitecompare::SchemaObject& obj)
{
    return obj.type.toLower() + QLatin1Char(':') + obj.name.toLower();
}

int schemaTypeOrder(const QString& type)
{
    const QString lower = type.toLower();
    if (lower == QLatin1String("table")) return 0;
    if (lower == QLatin1String("view")) return 1;
    if (lower == QLatin1String("index")) return 2;
    if (lower == QLatin1String("trigger")) return 3;
    return 4;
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

ConnectionScope::ConnectionScope()
    : active_(true)
{
    ++t_pool.depth;
}

ConnectionScope::~ConnectionScope()
{
    if (!active_) return;
    if (t_pool.depth > 0) {
        --t_pool.depth;
    }
    if (t_pool.depth == 0) {
        t_pool.clear();
    }
}

bool isSqlitePath(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("db")
        || suffix == QLatin1String("sqlite")
        || suffix == QLatin1String("sqlite3");
}

bool hasSqliteMagicHeader(const QString& path, QString* error)
{
    return hasSqliteMagic(path, error);
}

bool isAvailable(QString* error)
{
    return loadSqliteApi(error) != nullptr;
}

QStringList tableNames(const QString& dbPath, QString* error)
{
    const SqliteApi* api = loadSqliteApi(error);
    if (!api) return {};

    DbLease db;
    if (!acquireReadOnly(api, dbPath, &db, error)) return {};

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

QVector<SchemaObject> readSchema(const QString& dbPath, QString* error)
{
    const SqliteApi* api = loadSqliteApi(error);
    if (!api) return {};

    DbLease db;
    if (!acquireReadOnly(api, dbPath, &db, error)) return {};

    ScopedStmt stmt;
    const QString sql = QStringLiteral(
        "SELECT type, name, tbl_name, sql FROM sqlite_master "
        "WHERE type IN ('table','view','index','trigger') "
        "AND name NOT LIKE 'sqlite\\_%' ESCAPE '\\' "
        "AND sql IS NOT NULL "
        "ORDER BY CASE type WHEN 'table' THEN 0 WHEN 'view' THEN 1 WHEN 'index' THEN 2 ELSE 3 END, "
        "name COLLATE NOCASE");
    if (!prepareQuery(api, db.db, sql, &stmt, error)) return {};

    QVector<SchemaObject> out;
    while (api->step(stmt.stmt) == kSqliteRow) {
        SchemaObject obj;
        obj.type = readColumnString(api, stmt.stmt, 0);
        obj.name = readColumnString(api, stmt.stmt, 1);
        obj.tblName = readColumnString(api, stmt.stmt, 2);
        obj.sql = readColumnString(api, stmt.stmt, 3);
        if (!obj.name.isEmpty()) {
            out.append(obj);
        }
    }
    return out;
}

QVector<SchemaDiffItem> diffSchemas(const QString& leftDbPath,
                                    const QString& rightDbPath,
                                    QString* error)
{
    if (error) error->clear();
    const QVector<SchemaObject> leftObjs = readSchema(leftDbPath, error);
    if (error && !error->isEmpty()) return {};
    const QVector<SchemaObject> rightObjs = readSchema(rightDbPath, error);
    if (error && !error->isEmpty()) return {};

    QHash<QString, SchemaObject> rightMap;
    for (const SchemaObject& obj : rightObjs) {
        rightMap.insert(schemaObjectKey(obj), obj);
    }

    QVector<SchemaDiffItem> diffs;
    QSet<QString> seen;
    for (const SchemaObject& l : leftObjs) {
        const QString key = schemaObjectKey(l);
        seen.insert(key);
        auto it = rightMap.constFind(key);
        if (it == rightMap.cend()) {
            SchemaDiffItem item;
            item.kind = SchemaDiffItem::LeftOnly;
            item.type = l.type;
            item.name = l.name;
            item.leftTblName = l.tblName;
            item.leftSql = l.sql;
            diffs.append(item);
        } else {
            const SchemaObject& r = it.value();
            if (normalizeSqlForCompare(l.sql) != normalizeSqlForCompare(r.sql)
                || l.tblName != r.tblName) {
                SchemaDiffItem item;
                item.kind = SchemaDiffItem::Modified;
                item.type = l.type;
                item.name = l.name;
                item.leftTblName = l.tblName;
                item.rightTblName = r.tblName;
                item.leftSql = l.sql;
                item.rightSql = r.sql;
                diffs.append(item);
            }
        }
    }
    for (const SchemaObject& r : rightObjs) {
        if (seen.contains(schemaObjectKey(r))) continue;
        SchemaDiffItem item;
        item.kind = SchemaDiffItem::RightOnly;
        item.type = r.type;
        item.name = r.name;
        item.rightTblName = r.tblName;
        item.rightSql = r.sql;
        diffs.append(item);
    }

    std::sort(diffs.begin(), diffs.end(), [](const SchemaDiffItem& a, const SchemaDiffItem& b) {
        const int ta = schemaTypeOrder(a.type);
        const int tb = schemaTypeOrder(b.type);
        if (ta != tb) return ta < tb;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return diffs;
}

tablecompare::TableCompareResult buildSchemaDiffResult(const QString& leftDbPath,
                                                       const QString& rightDbPath,
                                                       QString* error)
{
    tablecompare::TableCompareResult result;
    QString err;
    const QVector<SchemaObject> leftObjs = readSchema(leftDbPath, &err);
    if (!err.isEmpty()) {
        if (error) *error = err;
        result.error = err;
        return result;
    }
    const QVector<SchemaObject> rightObjs = readSchema(rightDbPath, &err);
    if (!err.isEmpty()) {
        if (error) *error = err;
        result.error = err;
        return result;
    }

    QHash<QString, SchemaObject> rightMap;
    for (const SchemaObject& obj : rightObjs) {
        rightMap.insert(schemaObjectKey(obj), obj);
    }

    struct PairedObj {
        bool hasLeft = false;
        bool hasRight = false;
        SchemaObject left;
        SchemaObject right;
    };
    QVector<PairedObj> paired;
    QSet<QString> seen;
    for (const SchemaObject& l : leftObjs) {
        const QString key = schemaObjectKey(l);
        seen.insert(key);
        PairedObj p;
        p.hasLeft = true;
        p.left = l;
        auto it = rightMap.constFind(key);
        if (it != rightMap.cend()) {
            p.hasRight = true;
            p.right = it.value();
        }
        paired.append(p);
    }
    for (const SchemaObject& r : rightObjs) {
        if (seen.contains(schemaObjectKey(r))) continue;
        PairedObj p;
        p.hasRight = true;
        p.right = r;
        paired.append(p);
    }
    std::sort(paired.begin(), paired.end(), [](const PairedObj& a, const PairedObj& b) {
        const SchemaObject& oa = a.hasLeft ? a.left : a.right;
        const SchemaObject& ob = b.hasLeft ? b.left : b.right;
        const int ta = schemaTypeOrder(oa.type);
        const int tb = schemaTypeOrder(ob.type);
        if (ta != tb) return ta < tb;
        return oa.name.compare(ob.name, Qt::CaseInsensitive) < 0;
    });

    result.headerA = {text("类型"), text("对象名"), text("所属表"), text("DDL 定义")};
    result.headerB = result.headerA;
    result.rightColumnOrder = {0, 1, 2, 3};

    quint64 rowA = 1;
    quint64 rowB = 1;
    for (const PairedObj& p : paired) {
        tablecompare::TableDifference row;
        row.fieldCountA = p.hasLeft ? 4 : 0;
        row.fieldCountB = p.hasRight ? 4 : 0;
        const SchemaObject& primary = p.hasLeft ? p.left : p.right;
        row.key = schemaTypeLabel(primary.type) + QLatin1Char(':') + primary.name;
        if (p.hasLeft) {
            row.rowA = rowA++;
            row.gridCellsA = {schemaTypeLabel(p.left.type), p.left.name, p.left.tblName, p.left.sql};
            row.previewA = p.left.sql;
        }
        if (p.hasRight) {
            row.rowB = rowB++;
            row.gridCellsB = {schemaTypeLabel(p.right.type), p.right.name, p.right.tblName, p.right.sql};
            row.previewB = p.right.sql;
        }
        if (p.hasLeft && !p.hasRight) {
            row.kind = tablecompare::LeftOnly;
            row.changedColumns = {0, 1, 2, 3};
            result.differences.append(row);
        } else if (!p.hasLeft && p.hasRight) {
            row.kind = tablecompare::RightOnly;
            row.changedColumns = {0, 1, 2, 3};
            result.differences.append(row);
        } else {
            QVector<int> changed;
            if (p.left.tblName != p.right.tblName) changed.append(2);
            if (normalizeSqlForCompare(p.left.sql) != normalizeSqlForCompare(p.right.sql)) {
                changed.append(3);
            }
            if (changed.isEmpty()) {
                row.kind = tablecompare::Equal;
                result.equalRows.append(row);
            } else {
                row.kind = tablecompare::Modified;
                row.changedColumns = changed;
                result.differences.append(row);
            }
        }
    }
    result.ok = true;
    result.equal = result.differences.isEmpty();
    result.equalRowsFound = static_cast<quint64>(result.equalRows.size());
    result.progress.differencesFound = static_cast<quint64>(result.differences.size());
    return result;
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

    DbLease db;
    if (!acquireReadOnly(api, dbPath, &db, error)) return false;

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

    DbLease db;
    if (!acquireReadOnly(api, dbPath, &db, error)) return false;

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

    DbLease db;
    if (!acquireReadOnly(api, dbPath, &db, error)) return false;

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

    // Fast path: reuse sequential cursor when reading consecutive rows inside a ConnectionScope.
    if (db.cached) {
        CachedConnection& cc = *db.cached;
        if (cc.cursorStmt && cc.cursorTable == tableName && row == cc.cursorRow + 1) {
            const int rc = api->step(cc.cursorStmt);
            if (rc != kSqliteRow) {
                cc.finalizeCursor();
                return false;
            }
            cc.cursorRow = row;
            const int cols = qMin(api->columnCount(cc.cursorStmt),
                                  maxCols > 0 ? maxCols : tablecompare::kMaxGridColumns);
            for (int c = 0; c < cols; ++c) {
                values->append(readColumnString(api, cc.cursorStmt, c));
            }
            return true;
        }
        if (row <= 64) {
            cc.finalizeCursor();
            const QByteArray utf8Sql = QStringLiteral("SELECT * FROM %1").arg(quoted).toUtf8();
            sqlite3_stmt* cursor = nullptr;
            if (api->prepareV2(db.db, utf8Sql.constData(), utf8Sql.size(), &cursor, nullptr) == kSqliteOk && cursor) {
                cc.cursorStmt = cursor;
                cc.cursorTable = tableName;
                cc.cursorRow = 1;
                int rc = kSqliteRow;
                while (cc.cursorRow < row) {
                    rc = api->step(cc.cursorStmt);
                    if (rc != kSqliteRow) {
                        cc.finalizeCursor();
                        return false;
                    }
                    ++cc.cursorRow;
                }
                const int cols = qMin(api->columnCount(cc.cursorStmt),
                                      maxCols > 0 ? maxCols : tablecompare::kMaxGridColumns);
                for (int c = 0; c < cols; ++c) {
                    values->append(readColumnString(api, cc.cursorStmt, c));
                }
                return true;
            }
        }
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
