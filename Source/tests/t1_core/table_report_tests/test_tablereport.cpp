#include "tablereport.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    tablecompare::TableCompareOptions options;
    options.keyColumn = 0;
    options.keyColumns.append(1);
    options.alignColumnsByHeader = true;
    options.ignoredColumns.insert(4);
    options.ignoreWhitespace = true;
    options.numericTolerance = 0.1;
    options.dateTimeToleranceSeconds = 60;
    options.sortByKeyColumns = true;
    options.sortMemoryBytes = 32ll * 1024ll * 1024ll;
    options.sortTemporaryDirectory = QString::fromUtf8("D:/临时/表格排序");
    options.stopAfterMaxDifferences = false;
    tablecompare::TableCompareResult result;
    result.ok = true;
    result.progress.differencesFound = 3;
    result.maxDifferencesReached = true;
    auto* arena = result.ensureArena();
    tablecompare::TableDifference difference;
    difference.kind = tablecompare::Modified;
    difference.rowA = 7;
    difference.rowB = 8;
    difference.offsetA = 5000000000ull;
    difference.offsetB = 6000000000ull;
    difference.keySpan = arena->appendString(QString::fromUtf8("租户,A"));
    difference.changedColumns = QVector<int>() << 2 << 5;
    difference.fieldCountA = 1;
    difference.fieldCountB = 1;
    difference.cellsA = arena->appendStrings({QString::fromUtf8("左,\"旧\"")}, tablecompare::kMaxGridColumns);
    difference.cellsB = arena->appendStrings({QString::fromUtf8("右\n新")}, tablecompare::kMaxGridColumns);
    result.differences.append(difference);

    const QString path = directory.filePath(QStringLiteral("table-report.csv"));
    QString error;
    const bool saved = tablecompare::saveTableReportCsv(
        path,
        QString::fromUtf8("C:/左/a.csv"),
        QString::fromUtf8("D:/右/b.csv"),
        options,
        result,
        &error);
    if (!require(saved, "table report should save atomically")) {
        return 1;
    }

    QFile file(path);
    if (!require(file.open(QIODevice::ReadOnly), "saved table report should be readable")) {
        return 1;
    }
    const QByteArray data = file.readAll();
    int failures = 0;
    failures += !require(data.startsWith(QByteArray("\xEF\xBB\xBF", 3)),
                         "table report should contain a UTF-8 BOM");
    const QString content = QString::fromUtf8(data.constData() + 3, data.size() - 3);
    QString normalizedContent = content;
    normalizedContent.remove(QLatin1Char('\r'));
    failures += !require(content.contains(QString::fromUtf8("关键列\",\"0,1"))
                         && content.contains(QString::fromUtf8("忽略列\",\"4"))
                         && content.contains(QString::fromUtf8("数字容差\",\"0.1"))
                         && content.contains(QString::fromUtf8("按关键列外部排序\",\"是"))
                         && content.contains(QString::fromUtf8("外部排序内存 MiB\",\"32"))
                         && content.contains(QString::fromUtf8("D:/临时/表格排序"))
                         && content.contains(QString::fromUtf8("已完整扫描输入范围")),
                         "table report should include multi-key, external-sort and comparison rules");
    failures += !require(content.contains(QStringLiteral("5000000000"))
                         && content.contains(QStringLiteral("6000000000"))
                         && content.contains(QString::fromUtf8("租户,A")),
                         "table report should preserve 64-bit offsets and composite keys");
    failures += !require(content.contains(QString::fromUtf8("\"左,\"\"旧\"\"\""))
                         && normalizedContent.contains(QString::fromUtf8("右\\n新")),
                         "table report should escape commas, quotes and multiline previews");

    const QString invalidPath = directory.filePath(QStringLiteral("missing/report.csv"));
    failures += !require(!tablecompare::saveTableReportCsv(
                             invalidPath,
                             QString(),
                             QString(),
                             options,
                             result,
                             &error)
                         && !error.isEmpty(),
                         "unwritable table report path should return a diagnostic");

    const QString htmlPath = directory.filePath(QStringLiteral("table-report.html"));
    options.leftSheetName = QStringLiteral("清单_旧");
    options.rightSheetName = QStringLiteral("清单_新");
    tablecompare::TableDifference eqRow;
    eqRow.kind = tablecompare::Equal;
    eqRow.rowA = 2;
    eqRow.rowB = 2;
    eqRow.fieldCountA = 1;
    eqRow.fieldCountB = 1;
    eqRow.keySpan = arena->appendString(QStringLiteral("k2"));
    eqRow.cellsA = arena->appendStrings({QStringLiteral("same")}, tablecompare::kMaxGridColumns);
    eqRow.cellsB = eqRow.cellsA;
    result.equalRows.append(eqRow);
    result.equalRowsFound = 12;
    failures += !require(tablecompare::saveTableReportHtml(
                             htmlPath,
                             QString::fromUtf8("C:/左/a.xlsx"),
                             QString::fromUtf8("D:/右/b.csv"),
                             options,
                             result,
                             &error),
                         "HTML table report should save atomically");
    QFile htmlFile(htmlPath);
    failures += !require(htmlFile.open(QIODevice::ReadOnly), "HTML report should be readable");
    const QString htmlContent = QString::fromUtf8(htmlFile.readAll());
    failures += !require(htmlContent.contains(QStringLiteral("<!DOCTYPE html>"))
                             && htmlContent.contains(QStringLiteral("清单_旧"))
                             && htmlContent.contains(QStringLiteral("清单_新"))
                             && htmlContent.contains(QStringLiteral("Compare 表格差异报告"))
                             && htmlContent.contains(QStringLiteral("12"))
                             && htmlContent.contains(QStringLiteral("themeToggleBtn"))
                             && htmlContent.contains(QStringLiteral("collapseEqBtn"))
                             && htmlContent.contains(QStringLiteral("searchInput"))
                             && htmlContent.contains(QStringLiteral("diffMinimap"))
                             && htmlContent.contains(QStringLiteral("copyVisibleBtn"))
                             && htmlContent.contains(QStringLiteral("data-k=\"eq\""))
                             && htmlContent.contains(QStringLiteral("data-copy-row")),
                         "HTML table report 2.0 should contain metadata, equal rows, and interactive controls");

    if (failures == 0) {
        std::cout << "All table report tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
