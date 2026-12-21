#include "tableadapter.h"
#include "htmltableparser.h"
#include "jsonl_table_adapter.h"
#include "sqlite_table_adapter.h"
#include "xlsx_table_adapter.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

namespace tableadapter {

bool TableFileComparer::open(const QString &left, const QString &right, QString *error)
{
    const QFileInfo a(left), b(right);
    if (!a.exists() || !b.exists() || !a.isFile() || !b.isFile()) {
        if (error) *error = QStringLiteral("左右输入必须是存在的普通表格文件");
        return false;
    }
    left_ = left;
    right_ = right;
    return true;
}

tablecompare::TableCompareResult TableFileComparer::compare(
    const tablecompare::CancelCallback &shouldCancel,
    const tablecompare::TableCompareOptions &inputOptions,
    tablecompare::ProgressCallback progress) const
{
    const auto isCanceled = [&shouldCancel]() {
        return shouldCancel && shouldCancel();
    };
    tablecompare::TableCompareResult result;
    if (isCanceled()) {
        result.canceled = true;
        return result;
    }
    QString leftPath = left_;
    QString rightPath = right_;
    tablecompare::TableCompareOptions options = inputOptions;
    const bool leftHtml = htmltable::isHtmlPath(leftPath);
    const bool rightHtml = htmltable::isHtmlPath(rightPath);
    const bool leftJsonl = jsonlcompare::isJsonlPath(leftPath);
    const bool rightJsonl = jsonlcompare::isJsonlPath(rightPath);
    const bool leftXlsx = xlsxcompare::isSpreadsheetPath(leftPath);
    const bool rightXlsx = xlsxcompare::isSpreadsheetPath(rightPath);
    sqlitecompare::ConnectionScope sqliteScope;
    const char rawLeftDelim = options.delimiter;
    const char rawRightDelim = options.delimiterB != 0 ? options.delimiterB : options.delimiter;
    char leftDelim = rawLeftDelim;
    char rightDelim = rawRightDelim;

    QTemporaryDir tempDir;
    if ((leftXlsx || rightXlsx || leftHtml || rightHtml || leftJsonl || rightJsonl) && !tempDir.isValid()) {
        result.error = QStringLiteral("无法创建表格转换临时目录。");
        return result;
    }

    xlsxcompare::ReadOptions xlsxOpts;
    xlsxOpts.mergeMode = options.mergeMode == 1
        ? xlsxcompare::MergeMode::TopLeft : xlsxcompare::MergeMode::ExpandFill;
    xlsxOpts.formulaMode = options.formulaMode == 1
        ? xlsxcompare::FormulaMode::FormulaText : xlsxcompare::FormulaMode::CachedValue;
    const xlsxcompare::CancelCallback xlsxCancel = [&isCanceled]() { return isCanceled(); };

    QString leftSheet = !options.leftSheetName.isEmpty()
        ? options.leftSheetName : options.xlsxSheetName;
    QString rightSheet = !options.rightSheetName.isEmpty()
        ? options.rightSheetName : options.xlsxSheetName;
    QString error;
    const bool blankLeft = leftXlsx && options.leftSheetMissing;
    const bool blankRight = rightXlsx && options.rightSheetMissing;
    if (leftXlsx && rightXlsx && !blankLeft && !blankRight) {
        if (!xlsxcompare::chooseSheetPair(left_, right_, leftSheet, rightSheet,
                                          &leftSheet, &rightSheet, &error)) {
            result.error = error;
            return result;
        }
    } else if (leftXlsx && !blankLeft) {
        leftSheet = xlsxcompare::chooseSingleSheet(left_, leftSheet, &error);
        if (leftSheet.isEmpty()) {
            result.error = error;
            return result;
        }
    } else if (rightXlsx && !blankRight) {
        rightSheet = xlsxcompare::chooseSingleSheet(right_, rightSheet, &error);
        if (rightSheet.isEmpty()) {
            result.error = error;
            return result;
        }
    }

    if (blankLeft) {
        leftPath = tempDir.filePath(QStringLiteral("left.tsv"));
        QFile blank(leftPath);
        if (!blank.open(QIODevice::WriteOnly)) {
            result.error = QStringLiteral("无法创建空白工作表。");
            return result;
        }
        leftDelim = '\t';
    } else if (leftXlsx) {
        leftPath = tempDir.filePath(QStringLiteral("left.tsv"));
        if (!xlsxcompare::convertSheetToTsv(left_, leftSheet, leftPath,
                                            &error, xlsxCancel, xlsxOpts)) {
            if (isCanceled()) result.canceled = true;
            else result.error = error;
            return result;
        }
        leftDelim = '\t';
        options.leftSheetName = leftSheet;
    } else if (leftJsonl) {
        leftPath = tempDir.filePath(QStringLiteral("left.tsv"));
        if (!jsonlcompare::convertToTsv(left_, leftPath, &error, xlsxCancel)) {
            if (isCanceled()) result.canceled = true;
            else result.error = error;
            return result;
        }
        leftDelim = '\t';
    } else if (leftHtml) {
        leftPath = tempDir.filePath(QStringLiteral("left.tsv"));
        htmltable::ParseOptions htmlOpts;
        htmlOpts.tableIndex = options.leftHtmlTable;
        htmlOpts.expandMerged = options.mergeMode != 1;
        if (!htmltable::convertToTabSeparated(left_, leftPath, options.hasHeader, &error, htmlOpts)) {
            result.error = error;
            return result;
        }
        leftDelim = '\t';
    }

    if (isCanceled()) {
        result.canceled = true;
        return result;
    }

    if (blankRight) {
        rightPath = tempDir.filePath(QStringLiteral("right.tsv"));
        QFile blank(rightPath);
        if (!blank.open(QIODevice::WriteOnly)) {
            result.error = QStringLiteral("无法创建空白工作表。");
            return result;
        }
        rightDelim = '\t';
    } else if (rightXlsx) {
        rightPath = tempDir.filePath(QStringLiteral("right.tsv"));
        if (!xlsxcompare::convertSheetToTsv(right_, rightSheet, rightPath,
                                            &error, xlsxCancel, xlsxOpts)) {
            if (isCanceled()) result.canceled = true;
            else result.error = error;
            return result;
        }
        rightDelim = '\t';
        options.rightSheetName = rightSheet;
    } else if (rightJsonl) {
        rightPath = tempDir.filePath(QStringLiteral("right.tsv"));
        if (!jsonlcompare::convertToTsv(right_, rightPath, &error, xlsxCancel)) {
            if (isCanceled()) result.canceled = true;
            else result.error = error;
            return result;
        }
        rightDelim = '\t';
    } else if (rightHtml) {
        rightPath = tempDir.filePath(QStringLiteral("right.tsv"));
        htmltable::ParseOptions htmlOpts;
        htmlOpts.tableIndex = options.rightHtmlTable;
        htmlOpts.expandMerged = options.mergeMode != 1;
        if (!htmltable::convertToTabSeparated(right_, rightPath, options.hasHeader, &error, htmlOpts)) {
            result.error = error;
            return result;
        }
        rightDelim = '\t';
    }

    options.delimiter = leftDelim;
    options.delimiterB = rightDelim;
    if (leftXlsx && rightXlsx && leftSheet == rightSheet) {
        options.xlsxSheetName = leftSheet;
    }
    QElapsedTimer timer;
    int lastPhase = -1;
    return tablecompare::compareTables(
        leftPath, rightPath, options,
        isCanceled,
        [&](const tablecompare::TableProgress &value) {
            const int phase = static_cast<int>(value.phase);
            if (timer.isValid() && lastPhase == phase && timer.elapsed() < 50) return;
            timer.start();
            lastPhase = phase;
            if (progress) progress(value);
        });
}

} // namespace tableadapter
