#include "tablecomparethread.h"

#include "htmltableparser.h"
#include "xlsx_table_adapter.h"

#include <QTemporaryDir>

TableCompareThread::TableCompareThread(
    const QString& leftPath,
    const QString& rightPath,
    const tablecompare::TableCompareOptions& options,
    QObject* parent)
    : QThread(parent),
      leftPath_(leftPath),
      rightPath_(rightPath),
      options_(options),
      cancelRequested_(false)
{
}

void TableCompareThread::requestCancel()
{
    cancelRequested_.store(true);
}

void TableCompareThread::run()
{
    const bool leftHtml = htmltable::isHtmlPath(leftPath_);
    const bool rightHtml = htmltable::isHtmlPath(rightPath_);
    const bool leftXlsx = xlsxcompare::isXlsxPath(leftPath_);
    const bool rightXlsx = xlsxcompare::isXlsxPath(rightPath_);
    if (leftHtml != rightHtml || leftXlsx != rightXlsx || (leftHtml && leftXlsx)) {
        emit comparisonFailed(QString::fromUtf8(
            "表格比较要求左右两侧使用相同的输入格式，不能混用 XLSX、HTML 和 CSV/TSV。"));
        return;
    }

    QString leftPath = leftPath_;
    QString rightPath = rightPath_;
    tablecompare::TableCompareOptions options = options_;
    QTemporaryDir htmlTemporaryDirectory;
    QTemporaryDir xlsxTemporaryDirectory;
    if (leftXlsx) {
        if (!xlsxTemporaryDirectory.isValid()) {
            emit comparisonFailed(QString::fromUtf8("无法创建 XLSX 转换临时目录。"));
            return;
        }
        QString error;
        const QString sheet = xlsxcompare::chooseSheet(
            leftPath_, rightPath_, options.xlsxSheetName, &error);
        if (sheet.isEmpty()) {
            emit comparisonFailed(error);
            return;
        }
        leftPath = xlsxTemporaryDirectory.filePath(QStringLiteral("left.tsv"));
        rightPath = xlsxTemporaryDirectory.filePath(QStringLiteral("right.tsv"));
        const xlsxcompare::CancelCallback shouldCancel =
            [this]() { return cancelRequested_.load(); };
        if (!xlsxcompare::convertSheetToTsv(leftPath_, sheet, leftPath,
                                            &error, shouldCancel)
            || !xlsxcompare::convertSheetToTsv(rightPath_, sheet, rightPath,
                                               &error, shouldCancel)) {
            if (cancelRequested_.load()) {
                emit comparisonCanceled();
            } else {
                emit comparisonFailed(error);
            }
            return;
        }
        options.delimiter = '\t';
        options.xlsxSheetName = sheet;
    }
    if (leftHtml) {
        if (!htmlTemporaryDirectory.isValid()) {
            emit comparisonFailed(QString::fromUtf8("无法创建 HTML 表格转换临时目录。"));
            return;
        }
        leftPath = htmlTemporaryDirectory.filePath(QStringLiteral("left.tsv"));
        rightPath = htmlTemporaryDirectory.filePath(QStringLiteral("right.tsv"));
        QString error;
        if (!htmltable::convertToTabSeparated(leftPath_, leftPath, options.hasHeader, &error)
            || !htmltable::convertToTabSeparated(rightPath_, rightPath,
                                                 options.hasHeader, &error)) {
            emit comparisonFailed(error);
            return;
        }
        options.delimiter = '\t';
    }

    const tablecompare::TableCompareResult result = tablecompare::compareTables(
        leftPath,
        rightPath,
        options,
        [this]() { return cancelRequested_.load(); },
        [this](const tablecompare::TableProgress& progress) {
            emit progressUpdated(progress.sizeA,
                                 progress.sizeB,
                                 progress.bytesReadA,
                                 progress.bytesReadB,
                                 progress.differencesFound,
                                 static_cast<int>(progress.phase));
        });
    if (result.canceled) {
        emit comparisonCanceled();
    } else if (!result.ok) {
        emit comparisonFailed(result.error);
    } else {
        emit comparisonCompleted(result);
    }
}
