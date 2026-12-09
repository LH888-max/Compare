#include "tableadapter.h"
#include "htmltableparser.h"
#include "xlsx_table_adapter.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QTemporaryDir>

namespace comparetask {

CompareAdapter::Kind TableCompareAdapter::kind() const { return Kind::Table; }

bool TableCompareAdapter::open(const QString &left, const QString &right, QString *error)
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

tablecompare::TableCompareResult TableCompareAdapter::compare(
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
    const bool leftXlsx = xlsxcompare::isXlsxPath(leftPath);
    const bool rightXlsx = xlsxcompare::isXlsxPath(rightPath);
    const char rawLeftDelim = options.delimiter;
    const char rawRightDelim = options.delimiterB != 0 ? options.delimiterB : options.delimiter;
    char leftDelim = rawLeftDelim;
    char rightDelim = rawRightDelim;

    QTemporaryDir tempDir;
    if ((leftXlsx || rightXlsx || leftHtml || rightHtml) && !tempDir.isValid()) {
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
    if (leftXlsx && rightXlsx) {
        if (!xlsxcompare::chooseSheetPair(left_, right_, leftSheet, rightSheet,
                                          &leftSheet, &rightSheet, &error)) {
            result.error = error;
            return result;
        }
    } else if (leftXlsx) {
        leftSheet = xlsxcompare::chooseSingleSheet(left_, leftSheet, &error);
        if (leftSheet.isEmpty()) {
            result.error = error;
            return result;
        }
    } else if (rightXlsx) {
        rightSheet = xlsxcompare::chooseSingleSheet(right_, rightSheet, &error);
        if (rightSheet.isEmpty()) {
            result.error = error;
            return result;
        }
    }

    if (leftXlsx) {
        leftPath = tempDir.filePath(QStringLiteral("left.tsv"));
        if (!xlsxcompare::convertSheetToTsv(left_, leftSheet, leftPath,
                                            &error, xlsxCancel, xlsxOpts)) {
            if (isCanceled()) result.canceled = true;
            else result.error = error;
            return result;
        }
        leftDelim = '\t';
        options.leftSheetName = leftSheet;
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

    if (rightXlsx) {
        rightPath = tempDir.filePath(QStringLiteral("right.tsv"));
        if (!xlsxcompare::convertSheetToTsv(right_, rightSheet, rightPath,
                                            &error, xlsxCancel, xlsxOpts)) {
            if (isCanceled()) result.canceled = true;
            else result.error = error;
            return result;
        }
        rightDelim = '\t';
        options.rightSheetName = rightSheet;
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

tablecompare::TableCompareResult TableCompareAdapter::compare(
    TaskContext &context, const tablecompare::TableCompareOptions &inputOptions,
    tablecompare::ProgressCallback progress) const
{
    return compare(
        [&context]() { return !context.waitIfPaused(); },
        inputOptions,
        [&context, &progress](const tablecompare::TableProgress &value) {
            context.reportProgress(QStringLiteral("比较表格"),
                value.bytesReadA + value.bytesReadB, value.sizeA + value.sizeB);
            if (progress) progress(value);
        });
}

bool TableCompareAdapter::run(TaskContext &context)
{
    if (left_.isEmpty()) return false;
    bool sinkFailed = false;
    const auto result = compare(context, {});
    for (const tablecompare::TableDifference &diff : result.differences) {
        if (!context.sink().append(diff.offsetA, diff.key.toUtf8())) {
            sinkFailed = true;
            break;
        }
    }
    if (!result.ok || result.canceled || sinkFailed) return false;
    return context.reportProgress(QStringLiteral("完成"),
        result.progress.bytesReadA + result.progress.bytesReadB,
        result.progress.sizeA + result.progress.sizeB);
}

} // namespace comparetask
