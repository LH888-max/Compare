#include "sqlite_table_adapter.h"

#include "sqlite3.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

namespace {

int g_failures = 0;

bool require(bool condition, const char* message)
{
    if (!condition) {
        ++g_failures;
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeRawFile(const QString& path, const QByteArray& data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

bool createSqliteFixture(const QString& dbPath, const char* sqlScript)
{
    sqlite3* db = nullptr;
    const QByteArray utf8Path = dbPath.toUtf8();
    if (sqlite3_open_v2(utf8Path.constData(), &db,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK
        || !db) {
        if (db) sqlite3_close(db);
        return false;
    }
    char* errMsg = nullptr;
    const int rc = sqlite3_exec(db, sqlScript, nullptr, nullptr, &errMsg);
    if (errMsg) {
        std::cerr << "SQLite exec error: " << errMsg << std::endl;
        sqlite3_free(errMsg);
    }
    sqlite3_close(db);
    return rc == SQLITE_OK;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!require(temp.isValid(), "temporary dir should be valid")) {
        return 1;
    }

    // 1. Path & magic header validation + corrupt/empty/corrupt-page edge cases
    {
        require(sqlitecompare::isSqlitePath(QStringLiteral("a/b.sqlite"))
                    && sqlitecompare::isSqlitePath(QStringLiteral("a/b.sqlite3"))
                    && sqlitecompare::isSqlitePath(QStringLiteral("a/b.db"))
                    && !sqlitecompare::isSqlitePath(QStringLiteral("a/b.csv")),
                "isSqlitePath must recognize sqlite/sqlite3/db only");

        const QString zeroDb = temp.filePath(QStringLiteral("zero.db"));
        const QString badDb = temp.filePath(QStringLiteral("corrupt.sqlite"));
        const QString truncDb = temp.filePath(QStringLiteral("truncated.db"));
        const QString corruptPageDb = temp.filePath(QStringLiteral("corrupt_page.db"));
        QByteArray fakeHeader("SQLite format 3\0", 16);
        fakeHeader.append(QByteArray(4096, '\xFF'));
        require(writeRawFile(zeroDb, QByteArray())
                    && writeRawFile(badDb, QByteArray("NOT-A-SQLITE-FILE-1234567890"))
                    && writeRawFile(truncDb, QByteArray("SQLite format 3\0partial", 23))
                    && writeRawFile(corruptPageDb, fakeHeader),
                "write malformed SQLite fixtures");

        QString err;
        require(!sqlitecompare::hasSqliteMagicHeader(zeroDb, &err), "0-byte db must fail magic header check");
        require(!sqlitecompare::hasSqliteMagicHeader(badDb, &err), "garbage db must fail magic header check");
        require(sqlitecompare::tableNames(badDb, &err).isEmpty() && !err.isEmpty(),
                "tableNames on corrupt db must return empty with error");
        require(sqlitecompare::tableNames(truncDb, &err).isEmpty(),
                "tableNames on truncated db must return empty cleanly");
        err.clear();
        require(sqlitecompare::tableNames(corruptPageDb, &err).isEmpty() && !err.isEmpty(),
                "tableNames on corrupt B-tree page db must return empty with explicit error");
    }

    // 2. Embedded static SQLite round-trip, NULL vs "", BLOB, quoted identifiers, DDL schema diff, RAII lock release
    QString availErr;
    require(sqlitecompare::isAvailable(&availErr) && availErr.isEmpty(),
            "embedded static SQLite must always be available");
    {
        const QString leftDb = temp.filePath(QStringLiteral("left.db"));
        const QString rightDb = temp.filePath(QStringLiteral("right.db"));
        const char* sqlLeft =
            "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT, note TEXT, score REAL, raw BLOB);"
            "INSERT INTO users VALUES (1, '张三', NULL, 98.5, X'DEADBEEF');"
            "INSERT INTO users VALUES (2, '李四', '', 87.0, X'');"
            "CREATE TABLE \"odd\"\"name\" (k INTEGER);"
            "INSERT INTO \"odd\"\"name\" VALUES (42);"
            "CREATE INDEX idx_users_name ON users(name);";
        const char* sqlRight =
            "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT, note TEXT, score REAL, raw BLOB);"
            "INSERT INTO users VALUES (1, '张三', '', 98.5, X'DEADBEEF');"
            "INSERT INTO users VALUES (2, '李四', '备注', 91.25, X'0102');"
            "CREATE TABLE \"odd\"\"name\" (k INTEGER);"
            "CREATE TABLE audit_log (id INTEGER PRIMARY KEY, event TEXT);"
            "CREATE INDEX idx_users_name ON users(name);";
        require(createSqliteFixture(leftDb, sqlLeft) && createSqliteFixture(rightDb, sqlRight),
                "create real SQLite fixtures via embedded static sqlite3");

        QString err;
        require(sqlitecompare::hasSqliteMagicHeader(leftDb, &err), "valid db must pass magic header check");

        {
            sqlitecompare::ConnectionScope scope;
            const QStringList tables = sqlitecompare::tableNames(leftDb, &err);
            require(tables.contains(QStringLiteral("users"))
                        && tables.contains(QStringLiteral("odd\"name")),
                    "tableNames must list 'users' and quoted identifier table");

            int firstRow = -1, lastRow = -1, firstCol = -1, lastCol = -1;
            quint64 totalCells = 0;
            require(sqlitecompare::tableBounds(leftDb, QStringLiteral("users"),
                                               &firstRow, &lastRow, &firstCol, &lastCol, &totalCells, &err)
                        && lastRow >= 2 && lastCol == 5,
                    "tableBounds must return header + 2 data rows and 5 columns");

            QString nullCell, emptyCell, chineseCell, blobCell, oddVal;
            require(sqlitecompare::readCell(leftDb, QStringLiteral("users"), 2, 3, &nullCell, &err)
                        && nullCell == sqlitecompare::nullDisplayToken(),
                    "SQL NULL must render as nullDisplayToken (<NULL>)");
            require(sqlitecompare::readCell(leftDb, QStringLiteral("users"), 3, 3, &emptyCell, &err)
                        && emptyCell.isEmpty(),
                    "SQL empty string must remain empty and distinct from NULL");
            require(sqlitecompare::readCell(leftDb, QStringLiteral("users"), 2, 2, &chineseCell, &err)
                        && chineseCell == QString::fromUtf8("张三"),
                    "SQLite UTF-8 Chinese text must decode cleanly");
            require(sqlitecompare::readCell(leftDb, QStringLiteral("users"), 2, 5, &blobCell, &err)
                        && blobCell.contains(QString::fromUtf8("4 字节")),
                    "SQLite BLOB must render byte count and digest");
            require(sqlitecompare::readCell(leftDb, QStringLiteral("odd\"name"), 2, 1, &oddVal, &err)
                        && oddVal == QStringLiteral("42"),
                    "SQLite quoted table name with embedded double-quote must read cleanly");

            QStringList headerVals, rowVals;
            require(sqlitecompare::readRow(leftDb, QStringLiteral("users"), 1, 10, &headerVals, &err)
                        && headerVals == QStringList({QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("note"), QStringLiteral("score"), QStringLiteral("raw")}),
                    "readRow(1) must return table column headers");
            require(sqlitecompare::readRow(leftDb, QStringLiteral("users"), 2, 10, &rowVals, &err)
                        && rowVals.size() == 5 && rowVals.at(1) == QString::fromUtf8("张三"),
                    "readRow(2) must return all 5 columns of first data row accurately");

            const QString tsvOut = temp.filePath(QStringLiteral("users.tsv"));
            require(sqlitecompare::convertTableToTsv(leftDb, QStringLiteral("users"), tsvOut, &err),
                    "convertTableToTsv should succeed");
            QFile tf(tsvOut);
            require(tf.open(QIODevice::ReadOnly), "open converted TSV");
            const QString tsvText = QString::fromUtf8(tf.readAll());
            require(tsvText.contains(QString::fromUtf8("张三"))
                        && tsvText.contains(sqlitecompare::nullDisplayToken()),
                    "converted TSV must preserve Chinese text and <NULL> token");

            const QVector<sqlitecompare::SchemaDiffItem> sDiff =
                sqlitecompare::diffSchemas(leftDb, rightDb, &err);
            require(sDiff.size() == 1
                        && sDiff.at(0).kind == sqlitecompare::SchemaDiffItem::RightOnly
                        && sDiff.at(0).name == QStringLiteral("audit_log"),
                    "diffSchemas must detect RightOnly table 'audit_log'");

            const tablecompare::TableCompareResult ddlRes =
                sqlitecompare::buildSchemaDiffResult(leftDb, rightDb, &err);
            require(ddlRes.ok && !ddlRes.equal && !ddlRes.differences.isEmpty(),
                "buildSchemaDiffResult must produce a valid diff result");
        }

        // After ConnectionScope exits, Windows file locks must be fully released
        require(QFile::remove(leftDb) && QFile::remove(rightDb),
                "ConnectionScope exit must release Windows SQLite file locks");
    }

    if (g_failures > 0) {
        std::cerr << "test_sqlite_table_adapter finished with " << g_failures << " failure(s)." << std::endl;
        return 1;
    }
    return 0;
}
