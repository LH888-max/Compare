#include "tablecomparer.h"
#include "xlsx_table_adapter.h"

#include "third_party/qxlsx/header/xlsxcellformula.h"
#include "third_party/qxlsx/header/xlsxdocument.h"
#include "third_party/qxlsx/header/xlsxworkbook.h"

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

bool saveBasicWorkbook(const QString& path, bool different)
{
    QXlsx::Document document;
    document.addSheet(QStringLiteral("Data"));
    document.selectSheet(QStringLiteral("Data"));
    document.write(1, 1, QStringLiteral("id"));
    document.write(1, 2, QStringLiteral("name"));
    document.write(2, 1, 1);
    document.write(2, 2, QStringLiteral("a\tb"));
    document.write(3, 1, 2);
    document.write(3, 2, different ? QStringLiteral("right")
                                   : QStringLiteral("quote \"x\""));
    document.addSheet(QStringLiteral("Second"));
    document.selectSheet(QStringLiteral("Second"));
    document.write(1, 1, QStringLiteral("sheet-two"));
    return document.saveAs(path);
}

bool saveFormulaWorkbook(const QString& path)
{
    QXlsx::Document document;
    document.addSheet(QStringLiteral("Data"));
    document.selectSheet(QStringLiteral("Data"));
    document.write(1, 1, 1);
    document.currentWorksheet()->writeFormula(
        1, 2, QXlsx::CellFormula(QStringLiteral("A1+1")), QXlsx::Format(), 2);
    return document.saveAs(path);
}

bool saveMergedWorkbook(const QString& path)
{
    QXlsx::Document document;
    document.addSheet(QStringLiteral("Data"));
    document.selectSheet(QStringLiteral("Data"));
    document.currentWorksheet()->mergeCells(QXlsx::CellRange(1, 1, 1, 2));
    document.write(1, 1, QStringLiteral("merged"));
    return document.saveAs(path);
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    const QString leftPath = directory.filePath(QStringLiteral("left.xlsx"));
    const QString rightPath = directory.filePath(QStringLiteral("right.xlsx"));
    const QString leftTsv = directory.filePath(QStringLiteral("left.tsv"));
    const QString rightTsv = directory.filePath(QStringLiteral("right.tsv"));
    int failures = 0;
    failures += !require(saveBasicWorkbook(leftPath, false)
                             && saveBasicWorkbook(rightPath, false),
                         "basic XLSX fixtures should be written");

    QString error;
    failures += !require(xlsxcompare::isXlsxPath(leftPath)
                             && !xlsxcompare::isXlsxPath(directory.filePath("data.csv")),
                         "XLSX path detection should be suffix based");
    failures += !require(xlsxcompare::chooseSheet(leftPath, rightPath, QString(), &error)
                             == QStringLiteral("Data"),
                         "empty sheet selection should choose the first common sheet");
    failures += !require(xlsxcompare::chooseSheet(leftPath, rightPath,
                                                   QStringLiteral("Second"), &error)
                             == QStringLiteral("Second"),
                         "explicit sheet selection should choose the requested common sheet");
    failures += !require(xlsxcompare::convertSheetToTsv(leftPath, QStringLiteral("Data"),
                                                         leftTsv, &error),
                         "XLSX sheet should convert to TSV");
    failures += !require(xlsxcompare::convertSheetToTsv(rightPath, QStringLiteral("Data"),
                                                         rightTsv, &error),
                         "both XLSX sheets should convert to TSV");

    QFile converted(leftTsv);
    failures += !require(converted.open(QIODevice::ReadOnly)
                             && converted.readAll().contains("1\t\"a\tb\""),
                         "TSV conversion should quote fields containing tabs");
    tablecompare::TableCompareOptions options;
    options.delimiter = '\t';
    const tablecompare::TableCompareResult result = tablecompare::compareTables(
        leftTsv, rightTsv, options);
    failures += !require(result.ok && result.equal,
                         "converted equal XLSX sheets should reuse table comparison");

    const auto dateSheet = [&](bool mac, double serial, QByteArray* row,
                               const QString& code = QStringLiteral("yyyy-mm-dd hh:mm:ss")) {
        QXlsx::Document book;
        book.workbook()->setDate1904(mac);
        QXlsx::Format format;
        format.setNumberFormat(code);
        const QString path = directory.filePath("date.xlsx");
        const QString tsv = directory.filePath("date.tsv");
        if (!book.write(1, 1, serial, format) || !book.write(1, 2, 42.5)
            || !book.saveAs(path)
            || !xlsxcompare::convertSheetToTsv(path, book.currentSheet()->sheetName(), tsv, &error))
            return false;
        QFile file(tsv);
        if (!file.open(QIODevice::ReadOnly)) return false;
        *row = file.readAll().trimmed();
        return true;
    };
    QByteArray windows, mac, later;
    failures += !require(dateSheet(false, 45292.5, &windows)
                         && dateSheet(true, 45292.5 - 1462, &mac)
                         && dateSheet(true, 45292.5, &later)
                         && windows.startsWith("2024-01-01T12:00:00")
                         && windows.endsWith("\t42.5") && windows == mac && windows != later,
                         "dates in both Excel epochs must compare by calendar value, preserving numbers");
    for (double day : {0., 0.5}) {
        failures += !require(dateSheet(false, 1462 + day, &windows) && dateSheet(true, day, &mac)
                             && mac.startsWith("1904-01-01") && windows == mac,
                             "the first day in the 1904 calendar must retain its date");
    }
    const QString elapsed = QStringLiteral("[h]:mm:ss");
    failures += !require(dateSheet(false, 1.5, &windows, elapsed)
                         && dateSheet(true, 1.5, &mac, elapsed)
                         && dateSheet(true, 2.5, &later, elapsed) && windows == mac && windows != later,
                         "elapsed times retain whole days independently of the workbook epoch");
    failures += !require(dateSheet(false, 60, &windows) && dateSheet(false, 61, &mac)
                         && windows.startsWith("1900-02-29") && mac.startsWith("1900-03-01"),
                         "Excel's extra day must not collide with a valid calendar date");

    QString missingSheetError;
    failures += !require(xlsxcompare::chooseSheet(leftPath, rightPath,
                                                   QStringLiteral("Missing"), &missingSheetError)
                             .isEmpty()
                             && missingSheetError.contains(QStringLiteral("工作表")),
                         "missing XLSX sheet should be rejected in Chinese");

    QString cancelError;
    failures += !require(!xlsxcompare::convertSheetToTsv(
                              leftPath, QStringLiteral("Data"),
                              directory.filePath(QStringLiteral("cancel.tsv")),
                              &cancelError, []() { return true; })
                             && cancelError.contains(QStringLiteral("取消")),
                         "XLSX conversion should honor cancellation");

    const QString formulaPath = directory.filePath(QStringLiteral("formula.xlsx"));
    failures += !require(saveFormulaWorkbook(formulaPath), "formula fixture should be written");
    QString formulaError;
    const QString formulaValTsv = directory.filePath(QStringLiteral("formula_val.tsv"));
    const QString formulaTxtTsv = directory.filePath(QStringLiteral("formula_txt.tsv"));
    xlsxcompare::ReadOptions valueOpts;
    valueOpts.formulaMode = xlsxcompare::FormulaMode::CachedValue;
    xlsxcompare::ReadOptions textOpts;
    textOpts.formulaMode = xlsxcompare::FormulaMode::FormulaText;
    failures += !require(xlsxcompare::convertSheetToTsv(
                             formulaPath, QStringLiteral("Data"), formulaValTsv,
                             &formulaError, xlsxcompare::CancelCallback(), valueOpts),
                         "formula cells should convert in cached-value mode");
    failures += !require(xlsxcompare::convertSheetToTsv(
                             formulaPath, QStringLiteral("Data"), formulaTxtTsv,
                             &formulaError, xlsxcompare::CancelCallback(), textOpts),
                         "formula cells should convert in formula-text mode");
    {
        QFile fVal(formulaValTsv), fTxt(formulaTxtTsv);
        failures += !require(fVal.open(QIODevice::ReadOnly) && fVal.readAll().trimmed() == "1\t2",
                             "cached formula mode should emit cached value 2");
        failures += !require(fTxt.open(QIODevice::ReadOnly) && fTxt.readAll().trimmed() == "1\t=A1+1",
                             "formula text mode should emit =A1+1");
    }

    const QString mergedPath = directory.filePath(QStringLiteral("merged.xlsx"));
    failures += !require(saveMergedWorkbook(mergedPath), "merged fixture should be written");
    QString mergedError;
    const QString mergedExpandTsv = directory.filePath(QStringLiteral("merged_expand.tsv"));
    const QString mergedTopLeftTsv = directory.filePath(QStringLiteral("merged_topleft.tsv"));
    xlsxcompare::ReadOptions expandOpts;
    expandOpts.mergeMode = xlsxcompare::MergeMode::ExpandFill;
    xlsxcompare::ReadOptions topLeftOpts;
    topLeftOpts.mergeMode = xlsxcompare::MergeMode::TopLeft;
    failures += !require(xlsxcompare::convertSheetToTsv(
                             mergedPath, QStringLiteral("Data"), mergedExpandTsv,
                             &mergedError, xlsxcompare::CancelCallback(), expandOpts),
                         "merged cells should convert in expand-fill mode");
    failures += !require(xlsxcompare::convertSheetToTsv(
                             mergedPath, QStringLiteral("Data"), mergedTopLeftTsv,
                             &mergedError, xlsxcompare::CancelCallback(), topLeftOpts),
                         "merged cells should convert in top-left mode");
    {
        QFile fExp(mergedExpandTsv), fTop(mergedTopLeftTsv);
        failures += !require(fExp.open(QIODevice::ReadOnly) && fExp.readAll().trimmed() == "merged\tmerged",
                             "expand-fill merge mode should fill merged cells");
        failures += !require(fTop.open(QIODevice::ReadOnly)
                                 && fTop.readAll().replace("\r", "") == "merged\t\n",
                             "top-left merge mode should leave covered cells empty");
    }

    // Independent sheet pairing across differently-named sheets
    const QString leftRenamed = directory.filePath(QStringLiteral("renamed_left.xlsx"));
    const QString rightRenamed = directory.filePath(QStringLiteral("renamed_right.xlsx"));
    {
        QXlsx::Document dL, dR;
        dL.addSheet(QStringLiteral("清单_旧"));
        dL.selectSheet(QStringLiteral("清单_旧"));
        dL.write(1, 1, QStringLiteral("k"));
        dR.addSheet(QStringLiteral("清单_新"));
        dR.selectSheet(QStringLiteral("清单_新"));
        dR.write(1, 1, QStringLiteral("k"));
        failures += !require(dL.saveAs(leftRenamed) && dR.saveAs(rightRenamed),
                             "renamed-sheet workbooks should be written");
    }
    QString pairL, pairR, pairErr;
    failures += !require(xlsxcompare::chooseSheetPair(leftRenamed, rightRenamed, QString(), QString(),
                                                      &pairL, &pairR, &pairErr)
                             && pairL == QStringLiteral("清单_旧")
                             && pairR == QStringLiteral("清单_新"),
                         "chooseSheetPair should pair first sheets when names differ");

    return failures == 0 ? 0 : 1;
}
