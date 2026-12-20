#include "commandline_internal.h"
#include "commandline_v63.h"

#include "consolecancel.h"
#include "htmltableparser.h"
#include "tablereport.h"
#include "textcodec.h"
#include "textreport.h"
#include "xlsx_table_adapter.h"

#include <QTemporaryDir>
#include <QtMath>

namespace commandline {
namespace detail {

int runTextMergeCommand(const QCommandLineParser& parser,
                        const QStringList& positional,
                        QTextStream* output,
                        QTextStream* errorOutput)
{
    if (!parser.isSet(QStringLiteral("merge-output"))) {
        return invocationError(text("文本合并必须指定 --merge-output。"),
                               output, errorOutput);
    }
    if (parser.isSet(QStringLiteral("report")) || parser.isSet(QStringLiteral("all-differences"))
        || parser.isSet(QStringLiteral("continue-after-limit")) || parser.isSet(QStringLiteral("segment-kib"))) {
        return invocationError(
            text("文本合并不接受 --report、--all-differences、--continue-after-limit 或 --segment-kib。"),
            output, errorOutput);
    }
    textmerge::TextMergeOptions mergeOptions;
    mergeOptions.ignoreWhitespace = parser.isSet(QStringLiteral("ignore-whitespace"));
    mergeOptions.ignoreCase = parser.isSet(QStringLiteral("ignore-case"));
    mergeOptions.ignoreComments = parser.isSet(QStringLiteral("ignore-comments"));
    QString parseError;
    quint64 value = 0;
    if (!parseUnsigned(parser.value(QStringLiteral("lookahead-lines")), text("--lookahead-lines"),
                       &value, &parseError)
        || value < 1 || value > 4096) {
        return invocationError(parseError.isEmpty()
                                   ? text("--lookahead-lines 必须在 1 到 4096 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    mergeOptions.lookaheadLines = static_cast<int>(value);
    if (!parseUnsigned(parser.value(QStringLiteral("merge-input-mib")), text("--merge-input-mib"),
                       &value, &parseError)
        || value < 1 || value > 512) {
        return invocationError(parseError.isEmpty()
                                   ? text("--merge-input-mib 必须在 1 到 512 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    mergeOptions.maxInputBytes = value * 1024ull * 1024ull;
    if (!parseUnsigned(parser.value(QStringLiteral("merge-output-mib")), text("--merge-output-mib"),
                       &value, &parseError)
        || value < 1 || value > 1024) {
        return invocationError(parseError.isEmpty()
                                   ? text("--merge-output-mib 必须在 1 到 1024 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    mergeOptions.maxOutputBytes = value * 1024ull * 1024ull;
    if (!parseUnsigned(parser.value(QStringLiteral("merge-max-lines")), text("--merge-max-lines"),
                       &value, &parseError)
        || value < 1 || value > 5000000) {
        return invocationError(parseError.isEmpty()
                                   ? text("--merge-max-lines 必须在 1 到 5000000 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    mergeOptions.maxLines = value;
    textmerge::TextMergeResult mergeResult;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showMergeProgress = parser.isSet(QStringLiteral("progress"));
        mergeResult = textmerge::mergeTextFiles(
            positional.at(0), positional.at(1), positional.at(2), mergeOptions,
            []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
            [showMergeProgress, errorOutput](const textmerge::TextMergeProgress& progress) {
                if (showMergeProgress) {
                    *errorOutput << text("progress read=%1 total=%2 conflicts=%3\n")
                        .arg(progress.inputBytesRead).arg(progress.totalInputBytes)
                        .arg(progress.conflictsFound);
                    errorOutput->flush();
                }
            });
    }
    const QString outputPath = parser.value(QStringLiteral("merge-output"));
    if (mergeResult.ok) {
        QString saveError;
        const QByteArray encodedOut = textcodec::encodeText(
            QString::fromUtf8(mergeResult.mergedText),
            mergeResult.detectedEncoding,
            mergeResult.detectedBom,
            mergeResult.detectedLineEnding);
        if (!checkOutput(QFileInfo(outputPath), positional, &saveError)
            || !textmerge::saveMergedText(outputPath, encodedOut, &saveError)) {
            return invocationError(saveError, output, errorOutput);
        }
    }
    writeJson(output, textMergeResultJson(mergeResult, outputPath));
    if (mergeResult.canceled) return CanceledExit;
    if (!mergeResult.ok) return ErrorExit;
    return mergeResult.clean ? EqualExit : DifferentExit;
}

int runTextCommand(const QCommandLineParser& parser,
                   const QStringList& positional,
                   QTextStream* output,
                   QTextStream* errorOutput)
{
    if (parser.isSet(QStringLiteral("all-differences"))) {
        return invocationError(text("--all-differences 仅适用于二进制比较，不适用于文本比较。"),
                               output, errorOutput);
    }
    textcompare::TextCompareOptions textOptions;
    textOptions.ignoreWhitespace = parser.isSet(QStringLiteral("ignore-whitespace"));
    textOptions.ignoreLeadWs = parser.isSet(QStringLiteral("ignore-lead-ws"));
    textOptions.ignoreInnerWs = parser.isSet(QStringLiteral("ignore-inner-ws"));
    textOptions.ignoreTrailWs = parser.isSet(QStringLiteral("ignore-trail-ws"));
    textOptions.ignoreCase = parser.isSet(QStringLiteral("ignore-case"));
    textOptions.compareEol = parser.isSet(QStringLiteral("compare-eol"));
    textOptions.ignoreComments = parser.isSet(QStringLiteral("ignore-comments"));
    textOptions.ignorePatterns = parser.values(QStringLiteral("ignore-regex"));
    textOptions.hideMinor = !parser.isSet(QStringLiteral("show-minor"));
    bool alignOk = true;
    textOptions.alignMode = textcompare::parseAlignMode(parser.value(QStringLiteral("align")), &alignOk);
    if (!alignOk) {
        return invocationError(text("--align 仅支持 standard、myers、patience 或 unaligned。"),
                               output, errorOutput);
    }
    textOptions.neverAlignDiffs = parser.isSet(QStringLiteral("never-align-diffs"));
    textOptions.useCloseness = !parser.isSet(QStringLiteral("no-closeness"));
    QString textParseError;
    quint64 textValue = 0;
    if (!parseUnsigned(parser.value(QStringLiteral("skew-tolerance")), text("--skew-tolerance"),
                       &textValue, &textParseError)
        || textValue < 1 || textValue > 100000) {
        return invocationError(textParseError.isEmpty()
                                   ? text("--skew-tolerance 必须在 1 到 100000 之间。")
                                   : textParseError,
                               output, errorOutput);
    }
    textOptions.skewTolerance = static_cast<int>(textValue);
    if (!parseUnsigned(parser.value(QStringLiteral("lookahead-lines")), text("--lookahead-lines"),
                       &textValue, &textParseError)
        || textValue < 1 || textValue > 1024) {
        return invocationError(textParseError.isEmpty()
                                   ? text("--lookahead-lines 必须在 1 到 1024 之间。")
                                   : textParseError,
                               output, errorOutput);
    }
    textOptions.lookaheadLines = static_cast<int>(textValue);
    if (!parseUnsigned(parser.value(QStringLiteral("segment-kib")), text("--segment-kib"),
                       &textValue, &textParseError)
        || textValue < 1 || textValue > 65536) {
        return invocationError(textParseError.isEmpty()
                                   ? text("--segment-kib 必须在 1 到 65536 之间。")
                                   : textParseError,
                               output, errorOutput);
    }
    textOptions.maxSegmentBytes = static_cast<qint64>(textValue * 1024ull);
    if (!parseUnsigned(parser.value(QStringLiteral("max-differences")), text("--max-differences"),
                       &textValue, &textParseError)
        || textValue < 1 || textValue > 1000000) {
        return invocationError(textParseError.isEmpty()
                                   ? text("--max-differences 必须在 1 到 1000000 之间。")
                                   : textParseError,
                               output, errorOutput);
    }
    textOptions.maxDifferences = textValue;
    textOptions.stopAfterMaxDifferences = !parser.isSet(QStringLiteral("continue-after-limit"));
    textcompare::TextCompareResult textResult;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showTextProgress = parser.isSet(QStringLiteral("progress"));
        textResult = textcompare::compareTextFiles(
            positional.at(0),
            positional.at(1),
            textOptions,
            []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
            [showTextProgress, errorOutput](const textcompare::TextProgress& progress) {
                if (showTextProgress) {
                    *errorOutput << text("progress readA=%1 sizeA=%2 readB=%3 sizeB=%4 differences=%5\n")
                                        .arg(progress.bytesReadA).arg(progress.sizeA)
                                        .arg(progress.bytesReadB).arg(progress.sizeB)
                                        .arg(progress.differencesFound);
                    errorOutput->flush();
                }
            });
    }
    if (textResult.ok && parser.isSet(QStringLiteral("report"))) {
        const QString reportPath = parser.value(QStringLiteral("report"));
        QString reportError;
        bool saved = checkOutput(QFileInfo(reportPath), positional, &reportError);
        if (saved) {
            if (isHtmlReportPath(reportPath)) {
                QVector<QStringList> rows;
                for (const auto& d : textResult.differences) {
                    rows.append(QStringList{QString::number(d.lineA), QString::number(d.lineB), d.textA, d.textB});
                }
                saved = saveCliHtmlReport(
                    reportPath, text("文本比较报告"),
                    {{text("左侧文件"), positional.at(0)}, {text("右侧文件"), positional.at(1)},
                     {text("差异数"), QString::number(textResult.progress.differencesFound)}},
                    {text("左侧行"), text("右侧行"), text("左侧内容"), text("右侧内容")},
                    rows, &reportError);
            } else {
                saved = textcompare::saveTextReportCsv(
                    reportPath, positional.at(0), positional.at(1), textOptions,
                    textResult.progress.differencesFound, textResult.maxDifferencesReached,
                    textResult.differences, &reportError);
            }
        }
        if (!saved) {
            return invocationError(reportError, output, errorOutput);
        }
    }
    if (textResult.ok && !cli_v63::maybeSaveTextPatch(parser, positional, &textParseError)) return invocationError(textParseError, output, errorOutput);
    writeJson(output, textResultJson(textResult));
    if (textResult.canceled) {
        return CanceledExit;
    }
    if (!textResult.ok) {
        return ErrorExit;
    }
    return textResult.equal ? EqualExit : DifferentExit;
}

int runTableCommand(const QCommandLineParser& parser,
                    const QStringList& positional,
                    QTextStream* output,
                    QTextStream* errorOutput)
{
    if (parser.isSet(QStringLiteral("all-differences")) || parser.isSet(QStringLiteral("continue-after-limit"))) {
        return invocationError(
            text("表格模式不接受 --all-differences 或 --continue-after-limit。"),
            output, errorOutput);
    }
    tablecompare::TableCompareOptions tableOptions;
    const QString delimiter = parser.value(QStringLiteral("delimiter")).trimmed().toLower();
    if (delimiter == QStringLiteral("comma")) {
        tableOptions.delimiter = ',';
    } else if (delimiter == QStringLiteral("tab")) {
        tableOptions.delimiter = '\t';
    } else if (delimiter == QStringLiteral("semicolon")) {
        tableOptions.delimiter = ';';
    } else if (delimiter == QStringLiteral("pipe")) {
        tableOptions.delimiter = '|';
    } else {
        return invocationError(text("--delimiter 必须是 comma、tab、semicolon 或 pipe。"),
                               output, errorOutput);
    }
    tableOptions.hasHeader = !parser.isSet(QStringLiteral("no-header"));
    tableOptions.alignColumnsByHeader = parser.isSet(QStringLiteral("align-columns-by-header"));
    tableOptions.ignoreWhitespace = parser.isSet(QStringLiteral("ignore-whitespace"));
    tableOptions.ignoreCase = parser.isSet(QStringLiteral("ignore-case"));
    QString tableParseError;
    quint64 tableValue = 0;
    const QStringList keyValues = parser.values(QStringLiteral("key-column"));
    for (int i = 0; i < keyValues.size(); ++i) {
        if (!parseUnsigned(keyValues.at(i), text("--key-column"),
                           &tableValue, &tableParseError)
            || tableValue > 4095) {
            return invocationError(tableParseError.isEmpty()
                                       ? text("--key-column 超出有效列范围（最多支持 4096 列）。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        const int column = static_cast<int>(tableValue);
        if (column == tableOptions.keyColumn || tableOptions.keyColumns.contains(column)) {
            return invocationError(text("--key-column 不能重复。"), output, errorOutput);
        }
        if (tableOptions.keyColumn < 0) {
            tableOptions.keyColumn = column;
        } else {
            tableOptions.keyColumns.append(column);
        }
    }
    const QStringList ignoredValues = parser.values(QStringLiteral("ignore-column"));
    for (int i = 0; i < ignoredValues.size(); ++i) {
        if (!parseUnsigned(ignoredValues.at(i), text("--ignore-column"),
                           &tableValue, &tableParseError)
            || tableValue > 4095) {
            return invocationError(tableParseError.isEmpty()
                                       ? text("--ignore-column 超出有效列范围（最多支持 4096 列）。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        const int column = static_cast<int>(tableValue);
        if (tableOptions.ignoredColumns.contains(column)) {
            return invocationError(text("--ignore-column 不能重复。"), output, errorOutput);
        }
        tableOptions.ignoredColumns.insert(column);
    }
    bool doubleOk = false;
    tableOptions.numericTolerance = parser.value(QStringLiteral("numeric-tolerance")).toDouble(&doubleOk);
    if (!doubleOk || !qIsFinite(tableOptions.numericTolerance)
        || tableOptions.numericTolerance < 0.0
        || tableOptions.numericTolerance > 1.0e100) {
        return invocationError(text("--numeric-tolerance 必须是 0 到 1e100 的数值。"),
                               output, errorOutput);
    }
    if (!parseUnsigned(parser.value(QStringLiteral("datetime-tolerance-seconds")),
                       text("--datetime-tolerance-seconds"),
                       &tableValue, &tableParseError)
        || tableValue > 315360000ull) {
        return invocationError(tableParseError.isEmpty()
                                   ? text("--datetime-tolerance-seconds 超出有效范围。")
                                   : tableParseError,
                               output, errorOutput);
    }
    tableOptions.dateTimeToleranceSeconds = static_cast<qint64>(tableValue);
    if (!parseUnsigned(parser.value(QStringLiteral("table-lookahead")), text("--table-lookahead"),
                       &tableValue, &tableParseError)
        || tableValue < 1 || tableValue > 1024) {
        return invocationError(tableParseError.isEmpty()
                                   ? text("--table-lookahead 必须在 1 到 1024 之间。")
                                   : tableParseError,
                               output, errorOutput);
    }
    tableOptions.lookaheadRecords = static_cast<int>(tableValue);
    if (!parseUnsigned(parser.value(QStringLiteral("record-mib")), text("--record-mib"),
                       &tableValue, &tableParseError)
        || tableValue < 1 || tableValue > 64) {
        return invocationError(tableParseError.isEmpty()
                                   ? text("--record-mib 必须在 1 到 64 之间。")
                                   : tableParseError,
                               output, errorOutput);
    }
    tableOptions.maxRecordBytes = static_cast<qint64>(tableValue * 1024ull * 1024ull);
    // Table comparison keeps its own larger default; the shared CLI option default
    // stays at 2000 for text and binary callers.
    const QString tableLimit = parser.isSet(QStringLiteral("max-differences"))
        ? parser.value(QStringLiteral("max-differences")) : QStringLiteral("100000");
    if (!parseUnsigned(tableLimit, text("--max-differences"),
                       &tableValue, &tableParseError)
        || tableValue < 1 || tableValue > 1000000) {
        return invocationError(tableParseError.isEmpty()
                                   ? text("--max-differences 必须在 1 到 1000000 之间。")
                                   : tableParseError,
                               output, errorOutput);
    }
    tableOptions.maxDifferences = tableValue;
    tableOptions.sortByKeyColumns = parser.isSet(QStringLiteral("sort-by-key"));
    if (!parseUnsigned(parser.value(QStringLiteral("sort-memory-mib")), text("--sort-memory-mib"),
                       &tableValue, &tableParseError)
        || tableValue < 1 || tableValue > 512) {
        return invocationError(tableParseError.isEmpty()
                                   ? text("--sort-memory-mib 必须在 1 到 512 之间。")
                                   : tableParseError,
                               output, errorOutput);
    }
    tableOptions.sortMemoryBytes = static_cast<qint64>(tableValue * 1024ull * 1024ull);
    tableOptions.sortTemporaryDirectory = parser.value(QStringLiteral("sort-temp")).trimmed();

    const bool leftXlsx = xlsxcompare::isSpreadsheetPath(positional.at(0));
    const bool rightXlsx = xlsxcompare::isSpreadsheetPath(positional.at(1));
    const bool leftHtml = htmltable::isHtmlPath(positional.at(0));
    const bool rightHtml = htmltable::isHtmlPath(positional.at(1));
    if ((parser.isSet(QStringLiteral("xlsx-sheet")) || parser.isSet(QStringLiteral("xlsx-right-sheet")))
        && !leftXlsx && !rightXlsx) {
        return invocationError(text("--xlsx-sheet / --xlsx-right-sheet 仅适用于工作簿比较。"),
                               output, errorOutput);
    }
    const QString mergeModeRaw = parser.value(QStringLiteral("xlsx-merge-mode")).trimmed().toLower();
    if (mergeModeRaw == QLatin1String("expand")) {
        tableOptions.mergeMode = 0;
    } else if (mergeModeRaw == QLatin1String("top-left")) {
        tableOptions.mergeMode = 1;
    } else {
        return invocationError(text("--xlsx-merge-mode 仅支持 expand 或 top-left。"),
                               output, errorOutput);
    }
    const QString formulaModeRaw = parser.value(QStringLiteral("xlsx-formula-mode")).trimmed().toLower();
    if (formulaModeRaw == QLatin1String("value")) {
        tableOptions.formulaMode = 0;
    } else if (formulaModeRaw == QLatin1String("formula")) {
        tableOptions.formulaMode = 1;
    } else {
        return invocationError(text("--xlsx-formula-mode 仅支持 value 或 formula。"),
                               output, errorOutput);
    }
    if (parser.isSet(QStringLiteral("html-table"))) {
        quint64 htmlIdx = 0;
        if (!parseUnsigned(parser.value(QStringLiteral("html-table")), text("--html-table"),
                           &htmlIdx, &tableParseError)
            || htmlIdx > 10000) {
            return invocationError(tableParseError.isEmpty()
                                       ? text("--html-table 必须是非负整数。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        tableOptions.leftHtmlTable = static_cast<int>(htmlIdx);
        tableOptions.rightHtmlTable = static_cast<int>(htmlIdx);
    }

    QString leftPath = positional.at(0);
    QString rightPath = positional.at(1);
    char leftDelim = tableOptions.delimiter;
    char rightDelim = tableOptions.delimiter;
    QTemporaryDir tableTempDir;
    consolecancel::ScopedCancelGuard cancelGuard;
    if ((leftXlsx || rightXlsx || leftHtml || rightHtml) && !tableTempDir.isValid()) {
        return invocationError(text("无法创建表格转换临时目录。"), output, errorOutput);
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
                *errorOutput << text("progress readA=%1 sizeA=%2 readB=%3 sizeB=%4 differences=%5 phase=%6\n")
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
