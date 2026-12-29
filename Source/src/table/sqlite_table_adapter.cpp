#include "sqlite_table_adapter.h"
#include "atomicdocumentwriter.h"
#include "tablecomparer.h"

#include "sqlite3.h"
#include "i18n.h"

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

namespace {


bool hasSqliteMagic(const QString& path, QString* error)
{
    const QFileInfo info(path);
    if (!info.isFile()) {
        if (error) *error = i18n::tr("SQLite 数据库文件不存在：") + path;
        return false;
    }
    if (info.size() == 0) {
        if (error) *error = i18n::tr("SQLite 数据库文件为空：") + path;
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = i18n::tr("无法打开 SQLite 数据库文件：") + path;
        return false;
    }
    const QByteArray header = file.read(16);
    static const QByteArray kMagic("SQLite format 3\0", 16);
    if (header != kMagic) {
        if (error) *error = i18n::tr("不是有效的 SQLite 3 数据库文件：") + info.fileName();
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

QString readColumnString(sqlite3_stmt* stmt, int col)
{
    switch (sqlite3_column_type(stmt, col)) {
    case SQLITE_NULL:
        return sqlitecompare::nullDisplayToken();
    case SQLITE_INTEGER:
        return QString::number(static_cast<qint64>(sqlite3_column_int64(stmt, col)));
    case SQLITE_FLOAT: {
        const double d = sqlite3_column_double(stmt, col);
        char buf[64];
        const auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), d);
        if (ec == std::errc{}) {
            return QString::fromLatin1(buf, static_cast<qsizetype>(ptr - buf));
        }
        return QLocale::c().toString(d, 'g', 15);
    }
    case SQLITE_BLOB: {
        const void* ptr = sqlite3_column_blob(stmt, col);
        const int bytes = sqlite3_column_bytes(stmt, col);
        if (!ptr || bytes <= 0) {
            return i18n::tr("[二进制 0 字节]");
        }
        const QByteArray digest = QCryptographicHash::hash(
            QByteArrayView(static_cast<const char*>(ptr), bytes),
            QCryptographicHash::Sha1).toHex().left(8);
        return i18n::tr("[二进制 %1 字节 #%2]").arg(bytes).arg(QString::fromLatin1(digest));
    }
    case SQLITE_TEXT:
    default: {
        const unsigned char* ptr = sqlite3_column_text(stmt, col);
        const int bytes = sqlite3_column_bytes(stmt, col);
        if (!ptr || bytes <= 0) return QString();
        return QString::fromUtf8(reinterpret_cast<const char*>(ptr), bytes);
    }
    }
}

struct ScopedStmt {
    sqlite3_stmt* stmt = nullptr;
    ~ScopedStmt() { if (stmt) sqlite3_finalize(stmt); }
};

bool openRawReadOnly(const QString& dbPath, sqlite3** outDb, QString* error)
{
    *outDb = nullptr;
    if (!hasSqliteMagic(dbPath, error)) {
        return false;
    }
    const QByteArray utf8Path = dbPath.toUtf8();
    int rc = sqlite3_open_v2(utf8Path.constData(), outDb, SQLITE_OPEN_READONLY, nullptr);
    if (rc != SQLITE_OK) {
        if (*outDb) {
            sqlite3_close(*outDb);
            *outDb = nullptr;
        }
        // Fallback to immutable read-only URI for databases on read-only media.
        const QByteArray absUtf8 = QFileInfo(dbPath).absoluteFilePath().toUtf8();
        const QByteArray encoded = absUtf8.toPercentEncoding("/:");
        const QByteArray uriUtf8 = "file:///" + encoded + "?immutable=1";
        rc = sqlite3_open_v2(uriUtf8.constData(), outDb, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr);
    }
    if (rc != SQLITE_OK || !*outDb) {
        if (error) {
            const QString msg = *outDb ? QString::fromUtf8(sqlite3_errmsg(*outDb)) : QString();
            *error = i18n::tr("无法以只读方式打开 SQLite 数据库：%1%2")
                .arg(QFileInfo(dbPath).fileName(), msg.isEmpty() ? QString() : i18n::tr("（%1）").arg(msg));
        }
        if (*outDb) {
            sqlite3_close(*outDb);
            *outDb = nullptr;
        }
        return false;
    }
    sqlite3_busy_timeout(*outDb, 1000);
    return true;
}

struct CachedConnection {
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
        if (cursorStmt) {
            sqlite3_finalize(cursorStmt);
        }
        cursorStmt = nullptr;
        cursorTable.clear();
        cursorRow = -1;
    }

    void closeAll()
    {
        finalizeCursor();
        if (db) {
            sqlite3_close(db);
        }
        db = nullptr;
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
    sqlite3* db = nullptr;
    CachedConnection* cached = nullptr;
    bool owned = false;

    ~DbLease()
    {
        if (owned && db) {
            sqlite3_close(db);
        }
    }
};

bool acquireReadOnly(const QString& dbPath, DbLease* out, QString* error)
{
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
            quint64 oldestTick = (std::numeric_limits<quint64>::max)();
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
        if (!openRawReadOnly(dbPath, &rawDb, error)) {
            return false;
        }
        CachedConnection entry;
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
    if (!openRawReadOnly(dbPath, &rawDb, error)) {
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
    if (type == QLatin1String("table")) return i18n::tr("表");
    if (type == QLatin1String("index")) return i18n::tr("索引");
    if (type == QLatin1String("view")) return i18n::tr("视图");
    if (type == QLatin1String("trigger")) return i18n::tr("触发器");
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

bool prepareQuery(sqlite3* db, const QString& sql, ScopedStmt* out, QString* error)
{
    const QByteArray utf8Sql = sql.toUtf8();
    const int rc = sqlite3_prepare_v2(db, utf8Sql.constData(), utf8Sql.size(), &out->stmt, nullptr);
    if (rc != SQLITE_OK || !out->stmt) {
        if (error) {
            *error = i18n::tr("无法读取 SQLite 数据表：%1").arg(QString::fromUtf8(sqlite3_errmsg(db)));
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
    if (error) error->clear();
    return true;
}

QStringList tableNames(const QString& dbPath, QString* error)
{
    DbLease db;
    if (!acquireReadOnly(dbPath, &db, error)) return {};

    ScopedStmt stmt;
    const QString sql = QStringLiteral(
        "SELECT name FROM sqlite_master "
        "WHERE type IN ('table','view') AND name NOT LIKE 'sqlite\\_%' ESCAPE '\\' "
        "ORDER BY CASE type WHEN 'table' THEN 0 ELSE 1 END, name COLLATE NOCASE");
    if (!prepareQuery(db.db, sql, &stmt, error)) return {};

    QStringList names;
    int stepRc = SQLITE_OK;
    while ((stepRc = sqlite3_step(stmt.stmt)) == SQLITE_ROW) {
        const QString name = readColumnString(stmt.stmt, 0);
        if (!name.isEmpty()) {
            names.append(name);
        }
    }
    if (stepRc != SQLITE_DONE) {
        if (error) {
            *error = i18n::tr("读取 SQLite 表清单失败：%1").arg(QString::fromUtf8(sqlite3_errmsg(db.db)));
        }
        return {};
    }
    return names;
}

QVector<SchemaObject> readSchema(const QString& dbPath, QString* error)
{
    DbLease db;
    if (!acquireReadOnly(dbPath, &db, error)) return {};

    ScopedStmt stmt;
    const QString sql = QStringLiteral(
        "SELECT type, name, tbl_name, sql FROM sqlite_master "
        "WHERE type IN ('table','view','index','trigger') "
        "AND name NOT LIKE 'sqlite\\_%' ESCAPE '\\' "
        "AND sql IS NOT NULL "
        "ORDER BY CASE type WHEN 'table' THEN 0 WHEN 'view' THEN 1 WHEN 'index' THEN 2 ELSE 3 END, "
        "name COLLATE NOCASE");
    if (!prepareQuery(db.db, sql, &stmt, error)) return {};

    QVector<SchemaObject> out;
    int stepRc = SQLITE_OK;
    while ((stepRc = sqlite3_step(stmt.stmt)) == SQLITE_ROW) {
        SchemaObject obj;
        obj.type = readColumnString(stmt.stmt, 0);
        obj.name = readColumnString(stmt.stmt, 1);
        obj.tblName = readColumnString(stmt.stmt, 2);
        obj.sql = readColumnString(stmt.stmt, 3);
        if (!obj.name.isEmpty()) {
            out.append(obj);
        }
    }
    if (stepRc != SQLITE_DONE) {
        if (error) {
            *error = i18n::tr("读取 SQLite 结构定义失败：%1").arg(QString::fromUtf8(sqlite3_errmsg(db.db)));
        }
        return {};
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

    result.headerA = {i18n::tr("类型"), i18n::tr("对象名"), i18n::tr("所属表"), i18n::tr("DDL 定义")};
    result.headerB = result.headerA;
    result.rightColumnOrder = {0, 1, 2, 3};

    tablecompare::TableTextArena* arena = result.ensureArena();
    quint64 rowA = 1;
    quint64 rowB = 1;
    for (const PairedObj& p : paired) {
        tablecompare::TableDifference row;
        row.fieldCountA = p.hasLeft ? 4 : 0;
        row.fieldCountB = p.hasRight ? 4 : 0;
        const SchemaObject& primary = p.hasLeft ? p.left : p.right;
        row.keySpan = arena->appendString(schemaTypeLabel(primary.type) + QLatin1Char(':') + primary.name);
        if (p.hasLeft) {
            row.rowA = rowA++;
            row.cellsA = arena->appendStrings({schemaTypeLabel(p.left.type), p.left.name, p.left.tblName, p.left.sql}, tablecompare::kMaxGridColumns);
        }
        if (p.hasRight) {
            row.rowB = rowB++;
            row.cellsB = arena->appendStrings({schemaTypeLabel(p.right.type), p.right.name, p.right.tblName, p.right.sql}, tablecompare::kMaxGridColumns);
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
        if (error) *error = i18n::tr("未指定 SQLite 数据表名称。");
        return false;
    }

    DbLease db;
    if (!acquireReadOnly(dbPath, &db, error)) return false;

    const QString quoted = quoteIdent(tableName);
    int colCount = 0;
    {
        ScopedStmt schemaStmt;
        if (!prepareQuery(db.db, QStringLiteral("SELECT * FROM %1 LIMIT 0").arg(quoted),
                          &schemaStmt, error)) {
            return false;
        }
        colCount = sqlite3_column_count(schemaStmt.stmt);
    }

    qint64 dataRows = 0;
    {
        ScopedStmt countStmt;
        if (!prepareQuery(db.db, QStringLiteral("SELECT COUNT(*) FROM %1").arg(quoted),
                          &countStmt, error)) {
            return false;
        }
        const int rc = sqlite3_step(countStmt.stmt);
        if (rc != SQLITE_ROW) {
            if (error) *error = i18n::tr("读取 SQLite 数据表行数失败：") + tableName;
            return false;
        }
        dataRows = static_cast<qint64>(sqlite3_column_int64(countStmt.stmt, 0));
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
        if (error) *error = i18n::tr("未指定 SQLite 数据表名称。");
        return false;
    }

    DbLease db;
    if (!acquireReadOnly(dbPath, &db, error)) return false;

    ScopedStmt stmt;
    const QString sql = QStringLiteral("SELECT * FROM %1").arg(quoteIdent(tableName));
    if (!prepareQuery(db.db, sql, &stmt, error)) return false;

    const int rawCols = sqlite3_column_count(stmt.stmt);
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
                const char* cname = sqlite3_column_name(stmt.stmt, c);
                header.append(tsvField(cname ? QString::fromUtf8(cname) : QString()).toUtf8());
            }
            header.append('\n');
            if (out.write(header) != header.size()) {
                if (writerErr) *writerErr = i18n::tr("写入 SQLite 临时表格表头失败。");
                return false;
            }

            quint64 rowCount = 0;
            QByteArray line;
            line.reserve(256);
            while (true) {
                if ((rowCount & 1023ull) == 0 && shouldCancel && shouldCancel()) {
                    return false;
                }
                const int rc = sqlite3_step(stmt.stmt);
                if (rc == SQLITE_DONE) break;
                if (rc != SQLITE_ROW) {
                    if (writerErr) {
                        *writerErr = i18n::tr("读取 SQLite 数据行失败：%1")
                            .arg(QString::fromUtf8(sqlite3_errmsg(db.db)));
                    }
                    return false;
                }
                line.clear();
                for (int c = 0; c < colCount; ++c) {
                    if (c > 0) line.append('\t');
                    line.append(tsvField(readColumnString(stmt.stmt, c)).toUtf8());
                }
                line.append('\n');
                if (out.write(line) != line.size()) {
                    if (writerErr) *writerErr = i18n::tr("写入 SQLite 临时表格记录失败。");
                    return false;
                }
                ++rowCount;
            }
            return true;
        },
        nullptr,
        &writeErr);

    if (!ok && error && error->isEmpty()) {
        *error = writeErr.isEmpty() ? i18n::tr("导出 SQLite 数据表失败。") : writeErr;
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
        if (error) *error = i18n::tr("SQLite 行号或表名无效。");
        return false;
    }

    DbLease db;
    if (!acquireReadOnly(dbPath, &db, error)) return false;

    const QString quoted = quoteIdent(tableName);
    if (row == 1) {
        ScopedStmt stmt;
        if (!prepareQuery(db.db, QStringLiteral("SELECT * FROM %1 LIMIT 0").arg(quoted),
                          &stmt, error)) {
            return false;
        }
        const int cols = qMin(sqlite3_column_count(stmt.stmt),
                              maxCols > 0 ? maxCols : tablecompare::kMaxGridColumns);
        for (int c = 0; c < cols; ++c) {
            const char* cname = sqlite3_column_name(stmt.stmt, c);
            values->append(cname ? QString::fromUtf8(cname) : QString());
        }
        return true;
    }

    // Fast path: reuse sequential cursor when reading consecutive rows inside a ConnectionScope.
    if (db.cached) {
        CachedConnection& cc = *db.cached;
        if (cc.cursorStmt && cc.cursorTable == tableName && row == cc.cursorRow + 1) {
            const int rc = sqlite3_step(cc.cursorStmt);
            if (rc != SQLITE_ROW) {
                cc.finalizeCursor();
                return false;
            }
            cc.cursorRow = row;
            const int cols = qMin(sqlite3_column_count(cc.cursorStmt),
                                  maxCols > 0 ? maxCols : tablecompare::kMaxGridColumns);
            for (int c = 0; c < cols; ++c) {
                values->append(readColumnString(cc.cursorStmt, c));
            }
            return true;
        }
        if (row <= 64) {
            cc.finalizeCursor();
            const QByteArray utf8Sql = QStringLiteral("SELECT * FROM %1").arg(quoted).toUtf8();
            sqlite3_stmt* cursor = nullptr;
            if (sqlite3_prepare_v2(db.db, utf8Sql.constData(), utf8Sql.size(), &cursor, nullptr) == SQLITE_OK
                && cursor) {
                cc.cursorStmt = cursor;
                cc.cursorTable = tableName;
                cc.cursorRow = 1;
                while (cc.cursorRow < row) {
                    const int rc = sqlite3_step(cc.cursorStmt);
                    if (rc != SQLITE_ROW) {
                        cc.finalizeCursor();
                        return false;
                    }
                    ++cc.cursorRow;
                }
                const int cols = qMin(sqlite3_column_count(cc.cursorStmt),
                                      maxCols > 0 ? maxCols : tablecompare::kMaxGridColumns);
                for (int c = 0; c < cols; ++c) {
                    values->append(readColumnString(cc.cursorStmt, c));
                }
                return true;
            }
        }
    }

    ScopedStmt stmt;
    const QString sql = QStringLiteral("SELECT * FROM %1 LIMIT 1 OFFSET %2")
        .arg(quoted)
        .arg(row - 2);
    if (!prepareQuery(db.db, sql, &stmt, error)) return false;
    const int rc = sqlite3_step(stmt.stmt);
    if (rc != SQLITE_ROW) {
        if (rc != SQLITE_DONE && error) {
            *error = i18n::tr("读取 SQLite 数据行失败：%1").arg(QString::fromUtf8(sqlite3_errmsg(db.db)));
        }
        return false;
    }
    const int cols = qMin(sqlite3_column_count(stmt.stmt),
                          maxCols > 0 ? maxCols : tablecompare::kMaxGridColumns);
    for (int c = 0; c < cols; ++c) {
        values->append(readColumnString(stmt.stmt, c));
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
