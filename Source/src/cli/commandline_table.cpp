#include "commandline_internal.h"

#include "cliautomation.h"
#include "consolecancel.h"
#include "folderreport.h"
#include "htmltableparser.h"
#include "jsonl_table_adapter.h"
#include "tablereport.h"
#include "textcodec.h"
#include "textreport.h"
#include "xlsx_table_adapter.h"
#include "i18n.h"

#include <QDateTime>
#include <QTemporaryDir>
#include <QtMath>

#include <limits>

namespace commandline {
namespace detail {


int runTableCommand(const QCommandLineParser& parser,
                    const QStringList& positional,
                    QTextStream* output,
                    QTextStream* errorOutput)
{
    if (parser.isSet(QStringLiteral("all-differences")) || parser.isSet(QStringLiteral("continue-after-limit"))) {
        return invocationError(
            i18n::tr("表格模式不接受 --all-differences 或 --continue-after-limit。"),
            output, errorOutput);
    }
    tablecompare::TableCompareOptions tableOptions;
    const QString delimiter = parser.value(QStringLiteral("delimiter")).trimmed().toLower();
    const bool delimiterExplicit = parser.isSet(QStringLiteral("delimiter"));
    if (delimiterExplicit) {
        if (delimiter == QStringLiteral("comma")) {
            tableOptions.delimiter = ',';
        } else if (delimiter == QStringLiteral("tab")) {
            tableOptions.delimiter = '\t';
        } else if (delimiter == QStringLiteral("semicolon")) {
            tableOptions.delimiter = ';';
        } else if (delimiter == QStringLiteral("pipe")) {
            tableOptions.delimiter = '|';
        } else {
            return invocationError(i18n::tr("--delimiter 必须是 comma、tab、semicolon 或 pipe。"),
                                   output, errorOutput);
        }
    }
    tableOptions.hasHeader = !parser.isSet(QStringLiteral("no-header"));
    tableOptions.alignColumnsByHeader = parser.isSet(QStringLiteral("align-columns-by-header"));
    tableOptions.ignoreWhitespace = parser.isSet(QStringLiteral("ignore-whitespace"));
    tableOptions.ignoreCase = parser.isSet(QStringLiteral("ignore-case"));
    QString tableParseError;
    quint64 tableValue = 0;
    const QStringList keyValues = parser.values(QStringLiteral("key-column"));
    for (int i = 0; i < keyValues.size(); ++i) {
        if (!parseUnsigned(keyValues.at(i), i18n::tr("--key-column"),
                           &tableValue, &tableParseError)
            || tableValue > 4095) {
            return invocationError(tableParseError.isEmpty()
                                       ? i18n::tr("--key-column 超出有效列范围（最多支持 4096 列）。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        const int column = static_cast<int>(tableValue);
        if (column == tableOptions.keyColumn || tableOptions.keyColumns.contains(column)) {
            return invocationError(i18n::tr("--key-column 不能重复。"), output, errorOutput);
        }
        if (tableOptions.keyColumn < 0) {
            tableOptions.keyColumn = column;
        } else {
            tableOptions.keyColumns.append(column);
        }
    }
    const QStringList ignoredValues = parser.values(QStringLiteral("ignore-column"));
    for (int i = 0; i < ignoredValues.size(); ++i) {
        if (!parseUnsigned(ignoredValues.at(i), i18n::tr("--ignore-column"),
                           &tableValue, &tableParseError)
            || tableValue > 4095) {
            return invocationError(tableParseError.isEmpty()
                                       ? i18n::tr("--ignore-column 超出有效列范围（最多支持 4096 列）。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        const int column = static_cast<int>(tableValue);
        if (tableOptions.ignoredColumns.contains(column)) {
            return invocationError(i18n::tr("--ignore-column 不能重复。"), output, errorOutput);
        }
        tableOptions.ignoredColumns.insert(column);
    }
    const QStringList unimportantValues = parser.values(QStringLiteral("unimportant-column"));
    for (int i = 0; i < unimportantValues.size(); ++i) {
        if (!parseUnsigned(unimportantValues.at(i), i18n::tr("--unimportant-column"),
                           &tableValue, &tableParseError)
            || tableValue > 4095) {
            return invocationError(tableParseError.isEmpty()
                                       ? i18n::tr("--unimportant-column 超出有效列范围（最多支持 4096 列）。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        const int column = static_cast<int>(tableValue);
        if (tableOptions.unimportantColumns.contains(column)) {
            return invocationError(i18n::tr("--unimportant-column 不能重复。"), output, errorOutput);
        }
        tableOptions.unimportantColumns.insert(column);
    }
    tableOptions.alignUnsortedRows = parser.isSet(QStringLiteral("align-unsorted-rows"));
    bool doubleOk = false;
    tableOptions.numericTolerance = parser.value(QStringLiteral("numeric-tolerance")).toDouble(&doubleOk);
    if (!doubleOk || !qIsFinite(tableOptions.numericTolerance)
        || tableOptions.numericTolerance < 0.0
        || tableOptions.numericTolerance > 1.0e100) {
        return invocationError(i18n::tr("--numeric-tolerance 必须是 0 到 1e100 的数值。"),
                               output, errorOutput);
    }
    if (!parseUnsigned(parser.value(QStringLiteral("datetime-tolerance-seconds")),
                       i18n::tr("--datetime-tolerance-seconds"),
                       &tableValue, &tableParseError)
        || tableValue > 315360000ull) {
        return invocationError(tableParseError.isEmpty()
                                   ? i18n::tr("--datetime-tolerance-seconds 超出有效范围。")
                                   : tableParseError,
                               output, errorOutput);
    }
    tableOptions.dateTimeToleranceSeconds = static_cast<qint64>(tableValue);
    if (!parseUnsigned(parser.value(QStringLiteral("table-lookahead")), i18n::tr("--table-lookahead"),
                       &tableValue, &tableParseError)
        || tableValue < 1 || tableValue > 1024) {
        return invocationError(tableParseError.isEmpty()
                                   ? i18n::tr("--table-lookahead 必须在 1 到 1024 之间。")
                                   : tableParseError,
                               output, errorOutput);
    }
    tableOptions.lookaheadRecords = static_cast<int>(tableValue);
    if (!parseUnsigned(parser.value(QStringLiteral("record-mib")), i18n::tr("--record-mib"),
                       &tableValue, &tableParseError)
        || tableValue < 1 || tableValue > 64) {
        return invocationError(tableParseError.isEmpty()
                                   ? i18n::tr("--record-mib 必须在 1 到 64 之间。")
                                   : tableParseError,
                               output, errorOutput);
    }
    tableOptions.maxRecordBytes = static_cast<qint64>(tableValue * 1024ull * 1024ull);
    // Table comparison keeps its own larger default; the shared CLI option default
    // stays at 2000 for text and binary callers.
    const QString tableLimit = parser.isSet(QStringLiteral("max-differences"))
        ? parser.value(QStringLiteral("max-differences")) : QStringLiteral("100000");
    if (!parseUnsigned(tableLimit, i18n::tr("--max-differences"),
                       &tableValue, &tableParseError)
        || tableValue < 1 || tableValue > 1000000) {
        return invocationError(tableParseError.isEmpty()
                                   ? i18n::tr("--max-differences 必须在 1 到 1000000 之间。")
                                   : tableParseError,
                               output, errorOutput);
    }
    tableOptions.maxDifferences = tableValue;
    tableOptions.sortByKeyColumns = parser.isSet(QStringLiteral("sort-by-key"));
    if (!parseUnsigned(parser.value(QStringLiteral("sort-memory-mib")), i18n::tr("--sort-memory-mib"),
                       &tableValue, &tableParseError)
        || tableValue < 1 || tableValue > 512) {
        return invocationError(tableParseError.isEmpty()
                                   ? i18n::tr("--sort-memory-mib 必须在 1 到 512 之间。")
                                   : tableParseError,
                               output, errorOutput);
    }
    tableOptions.sortMemoryBytes = static_cast<qint64>(tableValue * 1024ull * 1024ull);
    tableOptions.sortTemporaryDirectory = parser.value(QStringLiteral("sort-temp")).trimmed();

    const bool leftXlsx = xlsxcompare::isSpreadsheetPath(positional.at(0));
    const bool rightXlsx = xlsxcompare::isSpreadsheetPath(positional.at(1));
    const bool leftHtml = htmltable::isHtmlPath(positional.at(0));
    const bool rightHtml = htmltable::isHtmlPath(positional.at(1));
    const bool leftJsonl = jsonlcompare::isJsonlPath(positional.at(0));
    const bool rightJsonl = jsonlcompare::isJsonlPath(positional.at(1));
    if ((parser.isSet(QStringLiteral("xlsx-sheet")) || parser.isSet(QStringLiteral("xlsx-right-sheet")))
        && !leftXlsx && !rightXlsx) {
        return invocationError(i18n::tr("--xlsx-sheet / --xlsx-right-sheet 仅适用于工作簿比较。"),
                               output, errorOutput);
    }
    const QString mergeModeRaw = parser.value(QStringLiteral("xlsx-merge-mode")).trimmed().toLower();
    if (mergeModeRaw == QLatin1String("expand")) {
        tableOptions.mergeMode = 0;
    } else if (mergeModeRaw == QLatin1String("top-left")) {
        tableOptions.mergeMode = 1;
    } else {
        return invocationError(i18n::tr("--xlsx-merge-mode 仅支持 expand 或 top-left。"),
                               output, errorOutput);
    }
    const QString formulaModeRaw = parser.value(QStringLiteral("xlsx-formula-mode")).trimmed().toLower();
    if (formulaModeRaw == QLatin1String("value")) {
        tableOptions.formulaMode = 0;
    } else if (formulaModeRaw == QLatin1String("formula")) {
        tableOptions.formulaMode = 1;
    } else {
        return invocationError(i18n::tr("--xlsx-formula-mode 仅支持 value 或 formula。"),
                               output, errorOutput);
    }
    if (parser.isSet(QStringLiteral("html-table"))) {
        quint64 htmlIdx = 0;
        if (!parseUnsigned(parser.value(QStringLiteral("html-table")), i18n::tr("--html-table"),
                           &htmlIdx, &tableParseError)
            || htmlIdx > 10000) {
            return invocationError(tableParseError.isEmpty()
                                       ? i18n::tr("--html-table 必须是非负整数。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        tableOptions.leftHtmlTable = static_cast<int>(htmlIdx);
        tableOptions.rightHtmlTable = static_cast<int>(htmlIdx);
    }

    QString leftPath = positional.at(0);
    QString rightPath = positional.at(1);
    char leftDelim = (!delimiterExplicit && !leftXlsx && !leftHtml && !leftJsonl)
        ? tablecompare::detectDelimiter(leftPath, tableOptions.delimiter)
        : tableOptions.delimiter;
    char rightDelim = (!delimiterExplicit && !rightXlsx && !rightHtml && !rightJsonl)
        ? tablecompare::detectDelimiter(rightPath, leftDelim)
        : tableOptions.delimiter;
    QTemporaryDir tableTempDir;
    consolecancel::ScopedCancelGuard cancelGuard;
    if ((leftXlsx || rightXlsx || leftHtml || rightHtml || leftJsonl || rightJsonl) && !tableTempDir.isValid()) {
        return invocationError(i18n::tr("无法创建表格转换临时目录。"), output, errorOutput);
    }

    xlsxcompare::ReadOptions xlsxOpts;
    xlsxOpts.mergeMode = tableOptions.mergeMode == 1
        ? xlsxcompare::MergeMode::TopLeft : xlsxcompare::MergeMode::ExpandFill;
    xlsxOpts.formulaMode = tableOptions.formulaMode == 1
        ? xlsxcompare::FormulaMode::FormulaText : xlsxcompare::FormulaMode::CachedValue;
    const xlsxcompare::CancelCallback shouldCancel =
        []() { return consolecancel::ScopedCancelGuard::isCanceled(); };

    QString leftSheet = parser.value(QStringLiteral("xlsx-sheet")).trimmed();
    QString rightSheet = parser.isSet(QStringLiteral("xlsx-right-sheet"))
        ? parser.value(QStringLiteral("xlsx-right-sheet")).trimmed()
        : leftSheet;
    QString xlsxError;
    if (leftXlsx && rightXlsx) {
        if (!xlsxcompare::chooseSheetPair(leftPath, rightPath, leftSheet, rightSheet,
                                          &leftSheet, &rightSheet, &xlsxError)) {
            return invocationError(xlsxError, output, errorOutput);
        }
    } else if (leftXlsx) {
        leftSheet = xlsxcompare::chooseSingleSheet(leftPath, leftSheet, &xlsxError);
        if (leftSheet.isEmpty()) return invocationError(xlsxError, output, errorOutput);
    } else if (rightXlsx) {
        rightSheet = xlsxcompare::chooseSingleSheet(rightPath, rightSheet, &xlsxError);
        if (rightSheet.isEmpty()) return invocationError(xlsxError, output, errorOutput);
    }

    if (leftXlsx) {
        leftPath = tableTempDir.filePath(QStringLiteral("left.tsv"));
        if (!xlsxcompare::convertSheetToTsv(positional.at(0), leftSheet, leftPath,
                                            &xlsxError, shouldCancel, xlsxOpts)) {
            if (consolecancel::ScopedCancelGuard::isCanceled()) return CanceledExit;
            return invocationError(xlsxError, output, errorOutput);
        }
        leftDelim = '\t';
        tableOptions.leftSheetName = leftSheet;
    } else if (leftJsonl) {
        leftPath = tableTempDir.filePath(QStringLiteral("left.tsv"));
        if (!jsonlcompare::convertToTsv(positional.at(0), leftPath, &xlsxError, shouldCancel)) {
            if (consolecancel::ScopedCancelGuard::isCanceled()) return CanceledExit;
            return invocationError(xlsxError, output, errorOutput);
        }
        leftDelim = '\t';
    } else if (leftHtml) {
        leftPath = tableTempDir.filePath(QStringLiteral("left.tsv"));
        htmltable::ParseOptions htmlOpts;
        htmlOpts.tableIndex = tableOptions.leftHtmlTable;
        htmlOpts.expandMerged = tableOptions.mergeMode != 1;
        if (!htmltable::convertToTabSeparated(positional.at(0), leftPath,
                                              tableOptions.hasHeader, &tableParseError, htmlOpts)) {
            return invocationError(tableParseError, output, errorOutput);
        }
        leftDelim = '\t';
    }
    if (rightXlsx) {
        rightPath = tableTempDir.filePath(QStringLiteral("right.tsv"));
        if (!xlsxcompare::convertSheetToTsv(positional.at(1), rightSheet, rightPath,
                                            &xlsxError, shouldCancel, xlsxOpts)) {
            if (consolecancel::ScopedCancelGuard::isCanceled()) return CanceledExit;
            return invocationError(xlsxError, output, errorOutput);
        }
        rightDelim = '\t';
        tableOptions.rightSheetName = rightSheet;
    } else if (rightJsonl) {
        rightPath = tableTempDir.filePath(QStringLiteral("right.tsv"));
        if (!jsonlcompare::convertToTsv(positional.at(1), rightPath, &xlsxError, shouldCancel)) {
            if (consolecancel::ScopedCancelGuard::isCanceled()) return CanceledExit;
            return invocationError(xlsxError, output, errorOutput);
        }
        rightDelim = '\t';
    } else if (rightHtml) {
        rightPath = tableTempDir.filePath(QStringLiteral("right.tsv"));
        htmltable::ParseOptions htmlOpts;
        htmlOpts.tableIndex = tableOptions.rightHtmlTable;
        htmlOpts.expandMerged = tableOptions.mergeMode != 1;
        if (!htmltable::convertToTabSeparated(positional.at(1), rightPath,
                                              tableOptions.hasHeader, &tableParseError, htmlOpts)) {
            return invocationError(tableParseError, output, errorOutput);
        }
        rightDelim = '\t';
    }
    tableOptions.delimiter = leftDelim;
    tableOptions.delimiterB = rightDelim;
    if (leftXlsx && rightXlsx && leftSheet == rightSheet) {
        tableOptions.xlsxSheetName = leftSheet;
    }

    const bool showTableProgress = parser.isSet(QStringLiteral("progress"));
    const tablecompare::TableCompareResult tableResult = tablecompare::compareTables(
        leftPath,
        rightPath,
        tableOptions,
        []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
        [showTableProgress, errorOutput](const tablecompare::TableProgress& progress) {
            if (showTableProgress) {
                *errorOutput << i18n::tr("progress readA=%1 sizeA=%2 readB=%3 sizeB=%4 differences=%5 phase=%6\n")
                                    .arg(progress.bytesReadA).arg(progress.sizeA)
                                    .arg(progress.bytesReadB).arg(progress.sizeB)
                                    .arg(progress.differencesFound)
                                    .arg(static_cast<int>(progress.phase));
                errorOutput->flush();
            }
        });
    if (tableResult.ok && parser.isSet(QStringLiteral("report"))) {
        const QString reportPath = parser.value(QStringLiteral("report"));
        const bool htmlReport = reportPath.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)
            || reportPath.endsWith(QStringLiteral(".htm"), Qt::CaseInsensitive);
        QString reportError;
        const bool saved = checkOutput(QFileInfo(reportPath), positional, &reportError)
            && (htmlReport
                ? tablecompare::saveTableReportHtml(reportPath, positional.at(0), positional.at(1),
                                                    tableOptions, tableResult, &reportError)
                : tablecompare::saveTableReportCsv(reportPath, positional.at(0), positional.at(1),
                                                   tableOptions, tableResult, &reportError));
        if (!saved) {
            return invocationError(reportError, output, errorOutput);
        }
    }
    writeJson(output, tableResultJson(tableResult));
    if (tableResult.canceled) {
        return CanceledExit;
    }
    if (!tableResult.ok) {
        return ErrorExit;
    }
    return tableResult.equal ? EqualExit : DifferentExit;
}

} // namespace detail
} // namespace commandline
