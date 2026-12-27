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

#include <QDateTime>
#include <QTemporaryDir>
#include <QtMath>

#include <limits>

namespace commandline {
namespace detail {

namespace {

bool parseDateTimeMs(const QString& raw, const QString& optionName, qint64* outMs, QString* error)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        if (error) *error = text("%1 不能为空。").arg(optionName);
        return false;
    }
    bool intOk = false;
    const qint64 directMs = trimmed.toLongLong(&intOk, 10);
    if (intOk && directMs >= 0) {
        *outMs = directMs;
        return true;
    }
    QDateTime dt = QDateTime::fromString(trimmed, Qt::ISODateWithMs);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(trimmed, Qt::ISODate);
    }
    if (!dt.isValid()) {
        if (error) {
            *error = text("%1 必须是 ISO 8601 日期时间（如 2026-01-01 或 2026-01-01T00:00:00Z）或非负 Unix 毫秒时间戳。")
                .arg(optionName);
        }
        return false;
    }
    *outMs = dt.toMSecsSinceEpoch();
    return true;
}

bool parseAttributeMask(const QString& raw, const QString& optionName, quint32* maskOut, QString* error)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        if (error) *error = text("%1 不能为空。").arg(optionName);
        return false;
    }
    quint32 mask = foldercompare::AttrNone;
    for (const QChar ch : trimmed) {
        if (ch == QLatin1Char(',') || ch == QLatin1Char(';') || ch.isSpace()) {
            continue;
        }
        switch (ch.toUpper().unicode()) {
        case 'R':
            mask |= foldercompare::AttrReadOnly;
            break;
        case 'H':
            mask |= foldercompare::AttrHidden;
            break;
        case 'S':
            mask |= foldercompare::AttrSystem;
            break;
        case 'A':
            mask |= foldercompare::AttrArchive;
            break;
        default:
            if (error) {
                *error = text("%1 仅支持 R（只读）、H（隐藏）、S（系统）、A（存档）字母组合。")
                    .arg(optionName);
            }
            return false;
        }
    }
    if (mask == foldercompare::AttrNone) {
        if (error) *error = text("%1 至少需要指定一个有效的属性字母（R/H/S/A）。").arg(optionName);
        return false;
    }
    *maskOut = mask;
    return true;
}

} // namespace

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
        return invocationError(text("--align 仅支持 standard（标准对齐）、myers（最小改动对齐）、patience（结构块对齐）、unaligned（不对齐）或 unsorted（忽略行序对齐）。"),
                               output, errorOutput);
    }
    bool structuredOk = true;
    textOptions.structuredFormat = textcompare::parseStructuredFormat(parser.value(QStringLiteral("structured")), &structuredOk);
    if (!structuredOk) {
        return invocationError(text("--structured 仅支持 none、auto、json、yaml、toml、xml 或 ini。"), output, errorOutput);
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
            return invocationError(text("--delimiter 必须是 comma、tab、semicolon 或 pipe。"),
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
    const QStringList unimportantValues = parser.values(QStringLiteral("unimportant-column"));
    for (int i = 0; i < unimportantValues.size(); ++i) {
        if (!parseUnsigned(unimportantValues.at(i), text("--unimportant-column"),
                           &tableValue, &tableParseError)
            || tableValue > 4095) {
            return invocationError(tableParseError.isEmpty()
                                       ? text("--unimportant-column 超出有效列范围（最多支持 4096 列）。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        const int column = static_cast<int>(tableValue);
        if (tableOptions.unimportantColumns.contains(column)) {
            return invocationError(text("--unimportant-column 不能重复。"), output, errorOutput);
        }
        tableOptions.unimportantColumns.insert(column);
    }
    tableOptions.alignUnsortedRows = parser.isSet(QStringLiteral("align-unsorted-rows"));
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
    const bool leftJsonl = jsonlcompare::isJsonlPath(positional.at(0));
    const bool rightJsonl = jsonlcompare::isJsonlPath(positional.at(1));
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
    char leftDelim = (!delimiterExplicit && !leftXlsx && !leftHtml && !leftJsonl)
        ? tablecompare::detectDelimiter(leftPath, tableOptions.delimiter)
        : tableOptions.delimiter;
    char rightDelim = (!delimiterExplicit && !rightXlsx && !rightHtml && !rightJsonl)
        ? tablecompare::detectDelimiter(rightPath, leftDelim)
        : tableOptions.delimiter;
    QTemporaryDir tableTempDir;
    consolecancel::ScopedCancelGuard cancelGuard;
    if ((leftXlsx || rightXlsx || leftHtml || rightHtml || leftJsonl || rightJsonl) && !tableTempDir.isValid()) {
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

int runFolderCommand(const QCommandLineParser& parser,
                     const QStringList& positional,
                     QTextStream* output,
                     QTextStream* errorOutput)
{
    foldercompare::FolderCompareOptions folderOptions;
    folderOptions.compareRules = parser.isSet(QStringLiteral("compare-rules"));
    folderOptions.compareContent = !parser.isSet(QStringLiteral("size-only")) || folderOptions.compareRules;
    if (folderOptions.compareRules) {
        if (parser.isSet(QStringLiteral("ignore-whitespace"))) folderOptions.rulesIgnoreWhitespace = true;
        if (parser.isSet(QStringLiteral("ignore-case"))) folderOptions.rulesIgnoreCase = true;
        if (parser.isSet(QStringLiteral("compare-eol"))) folderOptions.rulesIgnoreEol = false;
        if (parser.isSet(QStringLiteral("ignore-comments"))) folderOptions.rulesIgnoreComments = true;
        folderOptions.rulesStructuredNormalize = !parser.isSet(QStringLiteral("no-rules-structured"));
        if (parser.isSet(QStringLiteral("ignore-regex"))) {
            folderOptions.rulesIgnorePatterns = parser.values(QStringLiteral("ignore-regex"));
        }
    }
    folderOptions.compareModifiedTimes = parser.isSet(QStringLiteral("compare-modified-time"));
    folderOptions.compareFileVersions = parser.isSet(QStringLiteral("compare-versions"));
    if (folderOptions.compareFileVersions) {
        folderOptions.versionExtractor = executablecompare::readPeFileVersionFast;
    }
    folderOptions.compareAttributes = parser.isSet(QStringLiteral("compare-attributes"));
    folderOptions.compareSymlinks = parser.isSet(QStringLiteral("compare-symlinks"));
    QString folderParseError;
    quint64 folderValue = 0;
    if (!parseUnsigned(parser.value(QStringLiteral("folder-block-mib")), text("--folder-block-mib"),
                       &folderValue, &folderParseError)
        || folderValue < 1 || folderValue > 512) {
        return invocationError(folderParseError.isEmpty()
                                   ? text("--folder-block-mib 必须在 1 到 512 之间。")
                                   : folderParseError,
                               output, errorOutput);
    }
    folderOptions.blockSize = static_cast<qint64>(folderValue * 1024ull * 1024ull);
    if (!parseUnsigned(parser.value(QStringLiteral("modified-time-tolerance-seconds")),
                       text("--modified-time-tolerance-seconds"),
                       &folderValue, &folderParseError)
        || folderValue > 315360000ull) {
        return invocationError(folderParseError.isEmpty()
                                   ? text("--modified-time-tolerance-seconds 必须在 0 到 315360000 之间。")
                                   : folderParseError,
                               output, errorOutput);
    }
    folderOptions.modifiedTimeToleranceSeconds = static_cast<qint64>(folderValue);
    if (parser.isSet(QStringLiteral("min-size"))) {
        if (!parseUnsigned(parser.value(QStringLiteral("min-size")), text("--min-size"),
                           &folderValue, &folderParseError)
            || folderValue > static_cast<quint64>(std::numeric_limits<qint64>::max())) {
            return invocationError(folderParseError.isEmpty()
                                       ? text("--min-size 超出有效字节范围。")
                                       : folderParseError,
                                   output, errorOutput);
        }
        folderOptions.minFileSizeBytes = static_cast<qint64>(folderValue);
    }
    if (parser.isSet(QStringLiteral("max-size"))) {
        if (!parseUnsigned(parser.value(QStringLiteral("max-size")), text("--max-size"),
                           &folderValue, &folderParseError)
            || folderValue > static_cast<quint64>(std::numeric_limits<qint64>::max())) {
            return invocationError(folderParseError.isEmpty()
                                       ? text("--max-size 超出有效字节范围。")
                                       : folderParseError,
                                   output, errorOutput);
        }
        folderOptions.maxFileSizeBytes = static_cast<qint64>(folderValue);
    }
    if (folderOptions.minFileSizeBytes >= 0 && folderOptions.maxFileSizeBytes >= 0
        && folderOptions.minFileSizeBytes > folderOptions.maxFileSizeBytes) {
        return invocationError(text("--min-size 不能大于 --max-size。"), output, errorOutput);
    }
    if (parser.isSet(QStringLiteral("min-modified"))) {
        if (!parseDateTimeMs(parser.value(QStringLiteral("min-modified")), text("--min-modified"),
                             &folderOptions.minModifiedMs, &folderParseError)) {
            return invocationError(folderParseError, output, errorOutput);
        }
    }
    if (parser.isSet(QStringLiteral("max-modified"))) {
        if (!parseDateTimeMs(parser.value(QStringLiteral("max-modified")), text("--max-modified"),
                             &folderOptions.maxModifiedMs, &folderParseError)) {
            return invocationError(folderParseError, output, errorOutput);
        }
    }
    if (folderOptions.minModifiedMs >= 0 && folderOptions.maxModifiedMs >= 0
        && folderOptions.minModifiedMs > folderOptions.maxModifiedMs) {
        return invocationError(text("--min-modified 不能晚于 --max-modified。"), output, errorOutput);
    }
    if (parser.isSet(QStringLiteral("include-attributes"))) {
        if (!parseAttributeMask(parser.value(QStringLiteral("include-attributes")),
                                text("--include-attributes"),
                                &folderOptions.attributeFilter.includeMask, &folderParseError)) {
            return invocationError(folderParseError, output, errorOutput);
        }
    }
    if (parser.isSet(QStringLiteral("exclude-attributes"))) {
        if (!parseAttributeMask(parser.value(QStringLiteral("exclude-attributes")),
                                text("--exclude-attributes"),
                                &folderOptions.attributeFilter.excludeMask, &folderParseError)) {
            return invocationError(folderParseError, output, errorOutput);
        }
    }
    if (parser.isSet(QStringLiteral("include"))) {
        folderOptions.includePatterns = parser.values(QStringLiteral("include"));
    }
    folderOptions.excludePatterns = parser.values(QStringLiteral("exclude"));
    foldercompare::FolderCompareResult folderResult;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showFolderProgress = parser.isSet(QStringLiteral("progress"));
        folderResult =
            foldercompare::compareFolders(
                positional.at(0),
                positional.at(1),
                folderOptions,
                []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
                [showFolderProgress, errorOutput](
                    const foldercompare::FolderProgress& progress) {
                    if (showFolderProgress) {
                        *errorOutput << text("progress enumerating=%1 files=%2 total=%3 bytes=%4 bytesTotal=%5\n")
                                            .arg(progress.enumerating ? 1 : 0)
                                            .arg(progress.filesProcessed)
                                            .arg(progress.filesTotal)
                                            .arg(progress.bytesCompared)
                                            .arg(progress.bytesTotal);
                        errorOutput->flush();
                    }
                });
    }
    if (!folderResult.canceled && (folderResult.ok || !folderResult.entries.isEmpty())
        && parser.isSet(QStringLiteral("report"))) {
        QString reportError;
        const QFileInfo report(parser.value(QStringLiteral("report")));
        if (report.exists()) {
            for (const auto& entry : folderResult.entries) {
                if (!checkOutput(report, {entry.leftPath, entry.rightPath}, &reportError)) {
                    return invocationError(reportError, output, errorOutput);
                }
            }
        }
        const QString reportPath = parser.value(QStringLiteral("report"));
        const QString reportFmtText = parser.value(QStringLiteral("report-format"));
        bool saved = false;
        if (cliautomation::isMachineReportPathOrFormat(reportPath, reportFmtText)) {
            cliautomation::MachineReportFormat fmt = cliautomation::MachineReportFormat::Auto;
            if (!cliautomation::parseReportFormat(reportFmtText, &fmt, &reportError)) {
                return invocationError(reportError, output, errorOutput);
            }
            const cliautomation::StructuredReport rep = cliautomation::buildFolderCompareReport(
                positional.at(0), positional.at(1), folderResult);
            saved = cliautomation::writeStructuredReport(reportPath, fmt, rep, &reportError);
        } else {
            const bool isHtml = reportPath.endsWith(QLatin1String(".html"), Qt::CaseInsensitive)
                || reportPath.endsWith(QLatin1String(".htm"), Qt::CaseInsensitive);
            saved = isHtml
                ? cli_v63::saveFolderHtmlReport(
                      reportPath, positional.at(0), positional.at(1),
                      folderResult.entries, cli_v63::includeFileDiffs(parser), &reportError)
                : foldercompare::saveFolderReportCsv(
                      reportPath, positional.at(0), positional.at(1),
                      folderResult.entries, &reportError);
        }
        if (!saved) {
            return invocationError(reportError, output, errorOutput);
        }
    }
    QString folderPatchErr;
    if (!folderResult.canceled && folderResult.ok && !cli_v63::maybeSaveFolderPatch(parser, folderResult.entries, &folderPatchErr)) return invocationError(folderPatchErr, output, errorOutput);
    writeFolderResultJson(output, folderResult);
    if (folderResult.canceled) {
        return CanceledExit;
    }
    if (!folderResult.ok || folderResult.readErrorCount > 0) {
        return ErrorExit;
    }
    return folderResultEqual(folderResult) ? EqualExit : DifferentExit;
}

int runBinaryCommand(const QCommandLineParser& parser,
                     const QStringList& positional,
                     QTextStream* output,
                     QTextStream* errorOutput)
{
    bincompare::CompareOptions options;
    QString parseError;
    quint64 value = 0;
    if (!parseUnsigned(parser.value(QStringLiteral("start-a")), text("--start-a"), &value, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }
    options.startOffsetA = value;
    if (!parseUnsigned(parser.value(QStringLiteral("start-b")), text("--start-b"), &value, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }
    options.startOffsetB = value;
    if (!parseUnsigned(parser.value(QStringLiteral("length")), text("--length"), &value, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }
    options.compareLength = value;
    if (!parseUnsigned(parser.value(QStringLiteral("buffer-mib")), text("--buffer-mib"), &value, &parseError)
        || value < 1 || value > 512) {
        return invocationError(parseError.isEmpty()
                                   ? text("--buffer-mib 必须在 1 到 512 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    options.bufferSize = static_cast<std::size_t>(value * 1024ull * 1024ull);
    if (!parseUnsigned(parser.value(QStringLiteral("max-differences")), text("--max-differences"), &value, &parseError)
        || value < 1 || value > 1000000) {
        return invocationError(parseError.isEmpty()
                                   ? text("--max-differences 必须在 1 到 1000000 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    options.maxDifferences = static_cast<std::size_t>(value);
    options.stopAfterMaxDifferences = !parser.isSet(QStringLiteral("continue-after-limit"));
    if (parser.isSet(QStringLiteral("all-differences"))) {
        options.maxDifferences = 0;
        options.stopAfterMaxDifferences = false;
    }

    bincompare::CompareResult result;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showProgress = parser.isSet(QStringLiteral("progress"));
        result = bincompare::compareFiles(
            positional.at(0).toUtf8().constData(),
            positional.at(1).toUtf8().constData(),
            options,
            []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
            [showProgress, errorOutput](const bincompare::CompareProgress& progress) {
                if (showProgress) {
                    *errorOutput << text("progress bytes=%1 total=%2 differences=%3\n")
                                        .arg(progress.bytesCompared)
                                        .arg(progress.totalBytes)
                                        .arg(progress.differencesFound);
                    errorOutput->flush();
                }
            });
    }
    if (result.ok && parser.isSet(QStringLiteral("report"))) {
        QString reportError;
        if (!checkOutput(QFileInfo(parser.value(QStringLiteral("report"))), positional, &reportError)
            || !saveReport(parser.value(QStringLiteral("report")), positional.at(0), positional.at(1),
                           options, result, &reportError)) {
            return invocationError(reportError, output, errorOutput);
        }
    }
    if (result.ok && !cli_v63::maybeSaveBinaryPatch(parser, positional, &parseError)) return invocationError(parseError, output, errorOutput);
    writeJson(output, resultJson(result));
    if (result.canceled) {
        return CanceledExit;
    }
    if (!result.ok) {
        return ErrorExit;
    }
    return result.equal ? EqualExit : DifferentExit;
}

} // namespace detail
} // namespace commandline
