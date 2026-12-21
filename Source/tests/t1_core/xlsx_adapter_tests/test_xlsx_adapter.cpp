#include "jsonl_table_adapter.h"
#include "sqlite_table_adapter.h"
#include "tablecomparer.h"
#include "xlsx_number_format.h"
#include "xlsx_table_adapter.h"

#include "third_party/qxlsx/header/xlsxcell.h"
#include "third_party/qxlsx/header/xlsxcellformula.h"
#include "third_party/qxlsx/header/xlsxdocument.h"
#include "third_party/qxlsx/header/xlsxworkbook.h"
#include "third_party/qxlsx/header/xlsxworksheet.h"

#include <QCoreApplication>
#include <QDate>
#include <QFile>
#include <QPair>
#include <QStringList>
#include <QTemporaryDir>
#include <QTime>
#include <QVector>

#include <iostream>
#include <memory>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool expectText(const QString& actual, const QString& expected, const char* message)
{
    if (actual == expected) {
        return true;
    }
    std::cerr << "FAILED: " << message << " (expected [" << qPrintable(expected)
              << "], actual [" << qPrintable(actual) << "])" << std::endl;
    return false;
}

bool hasChinese(const QString& text)
{
    for (const QChar ch : text) {
        if (ch.unicode() >= 0x4e00 && ch.unicode() <= 0x9fff) {
            return true;
        }
    }
    return false;
}

QString readTextFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

QStringList tsvRows(const QString& xlsxPath, const QString& sheetName, QString* error)
{
    const QString tsvPath = xlsxPath + QStringLiteral(".tsv");
    if (!xlsxcompare::convertSheetToTsv(xlsxPath, sheetName, tsvPath, error)) {
        return {};
    }
    QString content = readTextFile(tsvPath);
    content.replace(QStringLiteral("\r"), QString());
    while (content.endsWith(QLatin1Char('\n'))) {
        content.chop(1);
    }
    return content.split(QLatin1Char('\n'));
}

std::shared_ptr<QXlsx::Cell> sheetCell(QXlsx::Document& document, const QString& sheetName,
                                       int row, int column)
{
    if (!document.selectSheet(sheetName) || !document.currentWorksheet()) {
        return nullptr;
    }
    return document.currentWorksheet()->cellAt(row, column);
}

bool isStringCell(const std::shared_ptr<QXlsx::Cell>& cell)
{
    if (!cell) {
        return false;
    }
    const auto type = cell->cellType();
    return type == QXlsx::Cell::StringType || type == QXlsx::Cell::SharedStringType
        || type == QXlsx::Cell::InlineStringType;
}

QString effectiveNumberFormat(const QXlsx::Cell& cell)
{
    QString code = cell.format().numberFormat();
    if (code.isEmpty()) {
        code = xlsxnum::builtinCode(cell.format().numberFormatIndex());
    }
    return code;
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

    // v6.2.0-2: Atomic .xlsx cell & row writeback preserving other sheets, cell formats, and rejecting external tampering
    {
        const QString editBookPath = directory.filePath(QStringLiteral("editable_multi.xlsx"));
        {
            QXlsx::Document doc;
            doc.addSheet(QStringLiteral("Data"));
            doc.selectSheet(QStringLiteral("Data"));
            QXlsx::Format boldFmt;
            boldFmt.setFontBold(true);
            doc.write(1, 1, QStringLiteral("id"));
            doc.write(1, 2, QStringLiteral("name"));
            doc.write(1, 3, QStringLiteral("price"));
            doc.write(2, 1, 1);
            doc.write(2, 2, QStringLiteral("苹果"), boldFmt);
            doc.write(2, 3, 12.5);
            doc.addSheet(QStringLiteral("Second"));
            doc.selectSheet(QStringLiteral("Second"));
            doc.write(1, 1, QStringLiteral("保留工作表内容"));
            failures += !require(doc.saveAs(editBookPath), "editable_multi.xlsx should be saved");
        }
        atomicwriter::FileSnapshot snap;
        QString err;
        failures += !require(atomicwriter::captureSnapshot(editBookPath, &snap, &err) && snap.valid,
                             "snapshot of editable_multi.xlsx should succeed");
        atomicwriter::FileSnapshot updatedSnap;
        failures += !require(
            xlsxcompare::writeCellToXlsx(editBookPath, QStringLiteral("Data"), 2, 2,
                                         QStringLiteral("红富士苹果"), &snap, &updatedSnap, &err)
                && updatedSnap.valid && updatedSnap.sha256 != snap.sha256,
            "writeCellToXlsx should atomically update Data!B2 and return updated snapshot");

        // Verify updated value, preserved bold format, preserved numeric price, and untouched Second sheet
        {
            QString readBack;
            failures += !require(
                xlsxcompare::readCellFromXlsx(editBookPath, QStringLiteral("Data"), 2, 2, &readBack, &err)
                    && readBack == QStringLiteral("红富士苹果"),
                "readCellFromXlsx should return updated cell value");
            QString secondVal;
            failures += !require(
                xlsxcompare::readCellFromXlsx(editBookPath, QStringLiteral("Second"), 1, 1, &secondVal, &err)
                    && secondVal == QStringLiteral("保留工作表内容"),
                "writeCellToXlsx must preserve untouched worksheets");
            QXlsx::Document verifyDoc(editBookPath);
            failures += !require(verifyDoc.isLoadPackage() && verifyDoc.selectSheet(QStringLiteral("Data")),
                                 "reopened edited xlsx should be valid");
            const auto b2 = verifyDoc.currentWorksheet()->cellAt(2, 2);
            failures += !require(b2 && b2->format().fontBold(),
                                 "writeCellToXlsx should preserve existing cell format (bold)");
        }

        // Batch row update preserving numeric cell type
        failures += !require(
            xlsxcompare::writeCellsToXlsx(editBookPath, QStringLiteral("Data"), 2,
                                          {{2, QStringLiteral("青苹果")}, {3, QStringLiteral("18.75")}},
                                          &updatedSnap, &updatedSnap, &err),
            "writeCellsToXlsx should update multiple cells atomically");
        {
            QStringList rowVals;
            failures += !require(
                xlsxcompare::readRowFromXlsx(editBookPath, QStringLiteral("Data"), 2, 3, &rowVals, &err)
                    && rowVals.size() == 3
                    && rowVals.at(1) == QStringLiteral("青苹果")
                    && rowVals.at(2) == QStringLiteral("18.75"),
                "readRowFromXlsx should reflect batch updated cells");
        }

        // Stale snapshot (external modification) MUST be rejected without overwriting file!
        QString staleErr;
        failures += !require(
            !xlsxcompare::writeCellToXlsx(editBookPath, QStringLiteral("Data"), 2, 2,
                                          QStringLiteral("应被拦截"), &snap, nullptr, &staleErr)
                && staleErr.contains(QStringLiteral("外部发生变化")),
            "writeCellToXlsx must reject stale FileSnapshot with Chinese diagnostic");
        QString stillVal;
        failures += !require(
            xlsxcompare::readCellFromXlsx(editBookPath, QStringLiteral("Data"), 2, 2, &stillVal, &err)
                && stillVal == QStringLiteral("青苹果"),
            "rejected writeCellToXlsx must leave on-disk workbook untouched");

        // Non-A1 sheet origin (B2) mapping check
        const QString offsetBookPath = directory.filePath(QStringLiteral("offset_b2.xlsx"));
        {
            QXlsx::Document doc;
            doc.addSheet(QStringLiteral("Offset"));
            doc.selectSheet(QStringLiteral("Offset"));
            doc.write(2, 2, QStringLiteral("h1"));
            doc.write(2, 3, QStringLiteral("h2"));
            doc.write(3, 2, QStringLiteral("v1"));
            doc.write(3, 3, QStringLiteral("v2"));
            failures += !require(doc.saveAs(offsetBookPath), "offset_b2.xlsx should be saved");
        }
        int originRow = 0;
        int originCol = 0;
        failures += !require(
            xlsxcompare::sheetDimensionOrigin(offsetBookPath, QStringLiteral("Offset"), &originRow, &originCol, &err)
                && originRow == 2 && originCol == 2,
            "sheetDimensionOrigin should report B2 origin (2, 2)");
    }

    // Regression: fraction formats must render proper mixed numbers, never rounded integers like "1 0/0".
    {
        const QString path = directory.filePath(QStringLiteral("fraction_formats.xlsx"));
        QXlsx::Format builtinTwelve;
        builtinTwelve.setNumberFormatIndex(12);
        QXlsx::Format explicitTwelve;
        explicitTwelve.setNumberFormat(QStringLiteral("# ?/?"));
        QXlsx::Format explicitThirteen;
        explicitThirteen.setNumberFormat(QStringLiteral("# ??/??"));
        QXlsx::Format builtinThirteen;
        builtinThirteen.setNumberFormatIndex(13);
        QXlsx::Document doc;
        doc.addSheet(QStringLiteral("Data"));
        doc.selectSheet(QStringLiteral("Data"));
        doc.write(1, 1, 1.25, builtinTwelve);
        doc.write(1, 2, 0.5, builtinTwelve);
        doc.write(2, 1, 1.25, explicitTwelve);
        doc.write(2, 2, 0.5, explicitTwelve);
        doc.write(3, 1, 1.25, explicitThirteen);
        doc.write(3, 2, 0.5, explicitThirteen);
        doc.write(4, 1, 1.25, builtinThirteen);
        doc.write(4, 2, 0.5, builtinThirteen);
        failures += !require(doc.saveAs(path), "fraction-format workbook should be written");

        QString err;
        const QStringList rows = tsvRows(path, QStringLiteral("Data"), &err);
        failures += !require(rows.size() == 4, "fraction-format workbook should render four rows");
        failures += !expectText(rows.value(0), QStringLiteral("1 1/4\t1/2"),
                                "builtin format 12 (# ?/?) should render 1.25 and 0.5 as proper fractions");
        failures += !expectText(rows.value(1), QStringLiteral("1 1/4\t1/2"),
                                "explicit # ?/? should render 1.25 and 0.5 as proper fractions");
        failures += !expectText(rows.value(2), QStringLiteral("1 1/4\t1/2"),
                                "explicit # ??/?? should render 1.25 and 0.5 as proper fractions");
        failures += !expectText(rows.value(3), QStringLiteral("1 1/4\t1/2"),
                                "builtin format 13 (# ??/??) should render 1.25 and 0.5 as proper fractions");

        QString cell;
        const bool readBuiltin = xlsxcompare::readCellFromXlsx(
            path, QStringLiteral("Data"), 1, 1, &cell, &err);
        failures += !require(readBuiltin, "readCellFromXlsx should read the builtin-12 fraction cell");
        if (readBuiltin) {
            failures += !expectText(cell, QStringLiteral("1 1/4"),
                                    "readCellFromXlsx should render builtin format 12 as 1 1/4");
        }
        const bool readExplicit = xlsxcompare::readCellFromXlsx(
            path, QStringLiteral("Data"), 3, 2, &cell, &err);
        failures += !require(readExplicit, "readCellFromXlsx should read the explicit ??/?? fraction cell");
        if (readExplicit) {
            failures += !expectText(cell, QStringLiteral("1/2"),
                                    "readCellFromXlsx should render # ??/?? for 0.5 as 1/2");
        }
    }

    // Regression: zero padding must work for plain masks and embedded separators like 000-000.
    {
        const QString path = directory.filePath(QStringLiteral("zero_padding_formats.xlsx"));
        QXlsx::Format padded;
        padded.setNumberFormat(QStringLiteral("000000"));
        QXlsx::Format dashed;
        dashed.setNumberFormat(QStringLiteral("000-000"));
        QXlsx::Document doc;
        doc.addSheet(QStringLiteral("Data"));
        doc.selectSheet(QStringLiteral("Data"));
        doc.write(1, 1, 123, padded);
        doc.write(1, 2, 123456, dashed);
        failures += !require(doc.saveAs(path), "zero-padding workbook should be written");

        QString err;
        const QStringList rows = tsvRows(path, QStringLiteral("Data"), &err);
        failures += !expectText(rows.value(0), QStringLiteral("000123\t123-456"),
                                "000000 should pad 123 to 000123 and 000-000 should render 123456 as 123-456");
        QString cell;
        const bool readPadded = xlsxcompare::readCellFromXlsx(
            path, QStringLiteral("Data"), 1, 1, &cell, &err);
        failures += !require(readPadded, "readCellFromXlsx should read the zero-padded cell");
        if (readPadded) {
            failures += !expectText(cell, QStringLiteral("000123"),
                                    "readCellFromXlsx should render 000000 for 123 as 000123");
        }
        const bool readDashed = xlsxcompare::readCellFromXlsx(
            path, QStringLiteral("Data"), 1, 2, &cell, &err);
        failures += !require(readDashed, "readCellFromXlsx should read the dashed zero-padding cell");
        if (readDashed) {
            failures += !expectText(cell, QStringLiteral("123-456"),
                                    "readCellFromXlsx should render 000-000 for 123456 as 123-456");
        }
    }

    // Regression: literal percent signs must not scale the number, while a real percent format still does.
    {
        const QString path = directory.filePath(QStringLiteral("percent_literal_formats.xlsx"));
        QXlsx::Format quotedLiteral;
        quotedLiteral.setNumberFormat(QStringLiteral("0.00\"%\""));
        QXlsx::Format escapedLiteral;
        escapedLiteral.setNumberFormat(QStringLiteral("0.00\\%"));
        QXlsx::Format realPercent;
        realPercent.setNumberFormat(QStringLiteral("0.00%"));
        QXlsx::Document doc;
        doc.addSheet(QStringLiteral("Data"));
        doc.selectSheet(QStringLiteral("Data"));
        doc.write(1, 1, 12.5, quotedLiteral);
        doc.write(1, 2, 12.5, escapedLiteral);
        doc.write(1, 3, 12.5, realPercent);
        failures += !require(doc.saveAs(path), "percent-literal workbook should be written");

        QString err;
        const QStringList rows = tsvRows(path, QStringLiteral("Data"), &err);
        failures += !expectText(rows.value(0), QStringLiteral("12.50%\t12.50%\t1250.00%"),
                                "literal % formats should render 12.50% without scaling while 0.00% scales 12.5 to 1250.00%");
        const QStringList expected = {QStringLiteral("12.50%"), QStringLiteral("12.50%"),
                                      QStringLiteral("1250.00%")};
        for (int column = 1; column <= 3; ++column) {
            QString cell;
            const bool readOk = xlsxcompare::readCellFromXlsx(
                path, QStringLiteral("Data"), 1, column, &cell, &err);
            failures += !require(readOk, "readCellFromXlsx should read the percent-format cell");
            if (readOk) {
                failures += !expectText(cell, expected.at(column - 1),
                                        "readCellFromXlsx should agree on literal versus real percent formats");
            }
        }
    }

    // Regression: trailing currency/quoted suffixes must not make values look like scientific notation.
    {
        const QString path = directory.filePath(QStringLiteral("currency_suffix_formats.xlsx"));
        QXlsx::Format plainCurrency;
        plainCurrency.setNumberFormat(QStringLiteral("0.00 \"EUR\""));
        QXlsx::Format groupedCurrency;
        groupedCurrency.setNumberFormat(QStringLiteral("#,##0.00 \"EUR\""));
        QXlsx::Document doc;
        doc.addSheet(QStringLiteral("Data"));
        doc.selectSheet(QStringLiteral("Data"));
        doc.write(1, 1, 12.5, plainCurrency);
        doc.write(1, 2, 12.5, groupedCurrency);
        doc.write(1, 3, 1234.5, groupedCurrency);
        failures += !require(doc.saveAs(path), "currency-suffix workbook should be written");

        QString err;
        const QStringList rows = tsvRows(path, QStringLiteral("Data"), &err);
        failures += !expectText(rows.value(0), QStringLiteral("12.50 EUR\t12.50 EUR\t1,234.50 EUR"),
                                "EUR suffix formats should render formatted numbers instead of raw scientific notation");
        QString cell;
        const bool readOk = xlsxcompare::readCellFromXlsx(
            path, QStringLiteral("Data"), 1, 3, &cell, &err);
        failures += !require(readOk, "readCellFromXlsx should read the grouped EUR suffix cell");
        if (readOk) {
            failures += !expectText(cell, QStringLiteral("1,234.50 EUR"),
                                    "readCellFromXlsx should render grouped EUR suffix as 1,234.50 EUR");
        }
    }

    // Regression: editing a date-formatted cell must keep its date type, format and display;
    // an invalid date must be rejected in Chinese without touching the workbook on disk.
    {
        const QString path = directory.filePath(QStringLiteral("date_edit_roundtrip.xlsx"));
        const QString dateFormat = QStringLiteral("yyyy-mm-dd hh:mm:ss");
        const auto excelSerial = [](const QDate& date, const QTime& time) {
            double days = static_cast<double>(QDate(1899, 12, 31).daysTo(date));
            if (date >= QDate(1900, 3, 1)) {
                days += 1.0;
            }
            return days + time.msecsSinceStartOfDay() / 86400000.0;
        };
        const double initialSerial = excelSerial(QDate(2025, 1, 2), QTime(3, 4, 5));
        const double targetSerial = excelSerial(QDate(2026, 12, 19), QTime(14, 30, 0));
        {
            QXlsx::Format dateFormatObj;
            dateFormatObj.setNumberFormat(dateFormat);
            QXlsx::Document doc;
            doc.addSheet(QStringLiteral("Data"));
            doc.selectSheet(QStringLiteral("Data"));
            doc.write(1, 1, initialSerial, dateFormatObj);
            failures += !require(doc.saveAs(path), "date-edit workbook should be written");
        }

        QString err;
        QString beforeCell;
        const bool readBefore = xlsxcompare::readCellFromXlsx(
            path, QStringLiteral("Data"), 1, 1, &beforeCell, &err);
        failures += !require(readBefore, "initial date cell should be readable");
        if (readBefore) {
            failures += !require(beforeCell.startsWith(QStringLiteral("2025-01-02T03:04:05")),
                                 "initial date cell should display the original date and time");
        }
        const QStringList beforeRows = tsvRows(path, QStringLiteral("Data"), &err);
        failures += !require(beforeRows.value(0).startsWith(QStringLiteral("2025-01-02T03:04:05")),
                             "initial date cell should stream-render the original date and time");

        atomicwriter::FileSnapshot beforeSnap;
        failures += !require(atomicwriter::captureSnapshot(path, &beforeSnap, &err),
                             "date-edit workbook snapshot should be captured before editing");
        atomicwriter::FileSnapshot updatedSnap;
        const bool wrote = xlsxcompare::writeCellToXlsx(
            path, QStringLiteral("Data"), 1, 1, QStringLiteral("2026-12-19 14:30:00"),
            &beforeSnap, &updatedSnap, &err);
        failures += !require(wrote, "date cell should accept '2026-12-19 14:30:00' and save");
        failures += !require(updatedSnap.valid && updatedSnap.sha256 != beforeSnap.sha256,
                             "successful date edit should change the workbook and return a new snapshot");
        {
            QXlsx::Document verify(path);
            auto cell = sheetCell(verify, QStringLiteral("Data"), 1, 1);
            failures += !require(cell != nullptr, "reopened workbook should contain the edited date cell");
            if (cell) {
                // QXlsx reclassifies any date-formatted numeric cell as DateType on load
                // (xlsxworksheet.cpp: Cell::isDateType), so both numeric date types are valid here.
                const auto reopenedType = cell->cellType();
                failures += !require(reopenedType == QXlsx::Cell::NumberType
                                         || reopenedType == QXlsx::Cell::DateType,
                                     "edited date cell should remain a numeric date cell after save and reopen");
                failures += !require(cell->isDateTime(),
                                     "edited date cell should remain isDateTime after save and reopen");
                failures += !expectText(effectiveNumberFormat(*cell), dateFormat,
                                        "edited date cell should preserve its date number format");
                failures += !require(qAbs(cell->value().toDouble() - targetSerial) < 1e-6,
                                     "edited date cell should store the serial value for 2026-12-19 14:30:00");
            }
        }
        QString afterCell;
        const bool readAfter = xlsxcompare::readCellFromXlsx(
            path, QStringLiteral("Data"), 1, 1, &afterCell, &err);
        failures += !require(readAfter, "edited date cell should be readable after save");
        if (readAfter) {
            failures += !require(afterCell.startsWith(QStringLiteral("2026-12-19T14:30:00")),
                                 "edited date cell should display 2026-12-19 14:30:00 after save");
        }
        const QStringList afterRows = tsvRows(path, QStringLiteral("Data"), &err);
        failures += !require(afterRows.value(0).startsWith(QStringLiteral("2026-12-19T14:30:00")),
                             "edited date cell should stream-render 2026-12-19 14:30:00 after save");

        atomicwriter::FileSnapshot invalidSnap;
        QString invalidErr;
        const bool rejected = !xlsxcompare::writeCellToXlsx(
            path, QStringLiteral("Data"), 1, 1, QStringLiteral("2026-02-30 25:61:00"),
            &updatedSnap, &invalidSnap, &invalidErr);
        failures += !require(rejected, "invalid date writeback should return false");
        failures += !require(hasChinese(invalidErr) && invalidErr.contains(QStringLiteral("日期")),
                             "invalid date writeback should report a Chinese date error");
        atomicwriter::FileSnapshot diskSnap;
        failures += !require(atomicwriter::captureSnapshot(path, &diskSnap, &err)
                                 && diskSnap.valid && diskSnap.sha256 == updatedSnap.sha256,
                             "rejected invalid date writeback must leave on-disk workbook bytes unchanged");
        QString stillCell;
        const bool readStill = xlsxcompare::readCellFromXlsx(
            path, QStringLiteral("Data"), 1, 1, &stillCell, &err);
        failures += !require(readStill && stillCell.startsWith(QStringLiteral("2026-12-19T14:30:00")),
                             "rejected invalid date writeback must keep the previous date value");
    }

    // Regression: editing only the numeric text of thousands/currency/percent cells must keep
    // NumberType and the original number format; a real leading-zero string must stay text.
    {
        const QString path = directory.filePath(QStringLiteral("formatted_number_edit.xlsx"));
        const QString groupedFormat = QStringLiteral("#,##0.00");
        const QString currencyFormat = QStringLiteral("\"¥\"#,##0.00");
        const QString percentFormat = QStringLiteral("0.00%");
        QXlsx::Format grouped;
        grouped.setNumberFormat(groupedFormat);
        QXlsx::Format currency;
        currency.setNumberFormat(currencyFormat);
        QXlsx::Format percent;
        percent.setNumberFormat(percentFormat);
        QXlsx::Format text;
        text.setNumberFormat(QStringLiteral("@"));
        {
            QXlsx::Document doc;
            doc.addSheet(QStringLiteral("Data"));
            doc.selectSheet(QStringLiteral("Data"));
            doc.write(1, 1, 1234.5, grouped);
            doc.write(1, 2, 1234.5, currency);
            doc.write(1, 3, 0.125, percent);
            doc.write(1, 4, QStringLiteral("000123"), text);
            failures += !require(doc.saveAs(path), "formatted-number workbook should be written");
        }

        QString err;
        const QStringList beforeRows = tsvRows(path, QStringLiteral("Data"), &err);
        failures += !expectText(beforeRows.value(0), QStringLiteral("1,234.50\t¥1,234.50\t12.50%\t000123"),
                                "initial formatted-number row should display thousands, currency, percent and text values");

        atomicwriter::FileSnapshot beforeSnap;
        failures += !require(atomicwriter::captureSnapshot(path, &beforeSnap, &err),
                             "formatted-number workbook snapshot should be captured before editing");
        atomicwriter::FileSnapshot updatedSnap;
        const QVector<QPair<int, QString>> edits = {
            {1, QStringLiteral("2,345.50")},
            {2, QStringLiteral("¥2,345.50")},
            {3, QStringLiteral("15.25%")},
            {4, QStringLiteral("000124")},
        };
        failures += !require(
            xlsxcompare::writeCellsToXlsx(path, QStringLiteral("Data"), 1, edits,
                                          &beforeSnap, &updatedSnap, &err),
            "formatted numeric and text cells should write back successfully");
        {
            QXlsx::Document verify(path);
            auto groupedCell = sheetCell(verify, QStringLiteral("Data"), 1, 1);
            failures += !require(groupedCell != nullptr, "reopened workbook should contain grouped numeric cell");
            if (groupedCell) {
                failures += !require(groupedCell->cellType() == QXlsx::Cell::NumberType,
                                     "edited thousands-formatted cell should remain NumberType");
                failures += !require(qAbs(groupedCell->value().toDouble() - 2345.5) < 1e-6,
                                     "edited thousands-formatted cell should store 2345.5");
                failures += !expectText(effectiveNumberFormat(*groupedCell), groupedFormat,
                                        "edited thousands-formatted cell should preserve #,##0.00");
            }
            auto currencyCell = sheetCell(verify, QStringLiteral("Data"), 1, 2);
            failures += !require(currencyCell != nullptr, "reopened workbook should contain currency numeric cell");
            if (currencyCell) {
                failures += !require(currencyCell->cellType() == QXlsx::Cell::NumberType,
                                     "edited currency-formatted cell should remain NumberType");
                failures += !require(qAbs(currencyCell->value().toDouble() - 2345.5) < 1e-6,
                                     "edited currency-formatted cell should store 2345.5");
                failures += !expectText(effectiveNumberFormat(*currencyCell), currencyFormat,
                                        "edited currency-formatted cell should preserve its ¥ number format");
            }
            auto percentCell = sheetCell(verify, QStringLiteral("Data"), 1, 3);
            failures += !require(percentCell != nullptr, "reopened workbook should contain percent numeric cell");
            if (percentCell) {
                failures += !require(percentCell->cellType() == QXlsx::Cell::NumberType,
                                     "edited percent-formatted cell should remain NumberType");
                failures += !require(qAbs(percentCell->value().toDouble() - 0.1525) < 1e-9,
                                     "edited percent-formatted cell should store 0.1525");
                failures += !expectText(effectiveNumberFormat(*percentCell), percentFormat,
                                        "edited percent-formatted cell should preserve 0.00%");
            }
            auto textCell = sheetCell(verify, QStringLiteral("Data"), 1, 4);
            failures += !require(textCell != nullptr, "reopened workbook should contain leading-zero text cell");
            if (textCell) {
                failures += !require(isStringCell(textCell),
                                     "edited leading-zero StringType cell should stay a string after save and reopen");
                failures += !expectText(textCell->value().toString(), QStringLiteral("000124"),
                                        "edited leading-zero StringType cell should keep its literal zero padding");
            }
        }
        QStringList displayRow;
        const bool readRow = xlsxcompare::readRowFromXlsx(
            path, QStringLiteral("Data"), 1, 4, &displayRow, &err);
        failures += !require(readRow, "readRowFromXlsx should read the edited formatted row");
        if (readRow) {
            failures += !expectText(displayRow.join(QLatin1Char('\t')),
                                    QStringLiteral("2,345.50\t¥2,345.50\t15.25%\t000124"),
                                    "readRowFromXlsx should display edited formatted values with preserved formats");
        }
        const QStringList afterRows = tsvRows(path, QStringLiteral("Data"), &err);
        failures += !expectText(afterRows.value(0),
                                QStringLiteral("2,345.50\t¥2,345.50\t15.25%\t000124"),
                                "TSV render after editing should keep thousands, currency, percent formats and literal text");
    }

    // v7.0.0-3: JSONL (NDJSON) adapter tests
    {
        const QString j1 = directory.filePath(QStringLiteral("events_v1.jsonl"));
        const QString j2 = directory.filePath(QStringLiteral("events_v2.ndjson"));
        const QString tsv1 = directory.filePath(QStringLiteral("events_v1.tsv"));
        const QString tsv2 = directory.filePath(QStringLiteral("events_v2.tsv"));
        failures += !require(jsonlcompare::isJsonlPath(j1) && jsonlcompare::isJsonlPath(j2)
                                 && !jsonlcompare::isJsonlPath(QStringLiteral("a.csv")),
                             "isJsonlPath should recognize .jsonl and .ndjson");
        QFile f1(j1), f2(j2);
        failures += !require(f1.open(QIODevice::WriteOnly) && f2.open(QIODevice::WriteOnly),
                             "JSONL fixtures should be writable");
        f1.write("\xEF\xBB\xBF{\"id\":1,\"name\":\"\xe4\xb8\xad\xe6\x96\x87\",\"meta\":{\"ok\":true}}\n"
                 "\n"
                 "{\"id\":2,\"name\":\"two\",\"extra\":42}\n");
        f2.write("{\"id\":1,\"name\":\"\xe4\xb8\xad\xe6\x96\x87\",\"meta\":{\"ok\":true}}\n"
                 "{\"id\":2,\"name\":\"TWO_MOD\",\"extra\":42,\"tags\":[1,2]}\n");
        f1.close();
        f2.close();
        QString jerr;
        failures += !require(jsonlcompare::convertToTsv(j1, tsv1, &jerr)
                                 && jsonlcompare::convertToTsv(j2, tsv2, &jerr),
                             "JSONL files with BOM, blank lines, Chinese, and nested JSON should convert");
        tablecompare::TableCompareOptions jopts;
        jopts.delimiter = '\t';
        jopts.hasHeader = true;
        jopts.alignColumnsByHeader = true;
        const tablecompare::TableCompareResult jres = tablecompare::compareTables(tsv1, tsv2, jopts);
        failures += !require(jres.ok && !jres.equal && jres.progress.differencesFound >= 2,
                             "JSONL comparison should detect header and row diffs");

        const QString badJsonl = directory.filePath(QStringLiteral("bad.jsonl"));
        QFile bf(badJsonl);
        bf.open(QIODevice::WriteOnly);
        bf.write("{\"ok\":1}\n{not-json}\n");
        bf.close();
        QString badErr;
        failures += !require(!jsonlcompare::convertToTsv(badJsonl, directory.filePath(QStringLiteral("bad.tsv")), &badErr)
                                 && badErr.contains(QStringLiteral("2")),
                             "malformed JSONL line should report line number diagnostic");
    }

    // v7.0.0-3: SQLite path recognition and magic validation
    {
        failures += !require(sqlitecompare::isSqlitePath(QStringLiteral("a.db"))
                                 && sqlitecompare::isSqlitePath(QStringLiteral("b.sqlite"))
                                 && sqlitecompare::isSqlitePath(QStringLiteral("c.sqlite3"))
                                 && xlsxcompare::isSpreadsheetPath(QStringLiteral("d.sqlite"))
                                 && !sqlitecompare::isSqlitePath(QStringLiteral("e.xlsx")),
                             "SQLite extensions should be routed via multi-table adapter");
        const QString fakeDb = directory.filePath(QStringLiteral("fake.db"));
        QFile ff(fakeDb);
        ff.open(QIODevice::WriteOnly);
        ff.write("not a sqlite database");
        ff.close();
        QString serr;
        failures += !require(sqlitecompare::tableNames(fakeDb, &serr).isEmpty()
                                 && serr.contains(QStringLiteral("SQLite")),
                             "non-SQLite .db file should be rejected with clear diagnostic");
    }

#ifdef Q_OS_WIN
    // v7.1.0-2: SQLite NULL vs "" distinction, ConnectionScope cursor reuse + Windows unlock,
    // and whole-DB DDL schema diff overview.
    {
        struct SqliteHandle;
        using OpenFn = int (*)(const char*, SqliteHandle**, int, const char*);
        using ExecFn = int (*)(SqliteHandle*, const char*, void*, void*, char**);
        using CloseFn = int (*)(SqliteHandle*);
        using FreeFn = void (*)(void*);
        HMODULE mod = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (mod) {
            auto openFn = reinterpret_cast<OpenFn>(GetProcAddress(mod, "sqlite3_open_v2"));
            auto execFn = reinterpret_cast<ExecFn>(GetProcAddress(mod, "sqlite3_exec"));
            auto closeFn = reinterpret_cast<CloseFn>(GetProcAddress(mod, "sqlite3_close"));
            auto freeFn = reinterpret_cast<FreeFn>(GetProcAddress(mod, "sqlite3_free"));
            if (openFn && execFn && closeFn && freeFn) {
                const auto buildDb = [&](const QString& path, const char* sql) -> bool {
                    SqliteHandle* db = nullptr;
                    const QByteArray u = path.toUtf8();
                    if (openFn(u.constData(), &db, 6 /* READWRITE|CREATE */, nullptr) != 0 || !db) {
                        if (db) closeFn(db);
                        return false;
                    }
                    char* errMsg = nullptr;
                    const int rc = execFn(db, sql, nullptr, nullptr, &errMsg);
                    if (errMsg) freeFn(errMsg);
                    closeFn(db);
                    return rc == 0;
                };
                const QString db1 = directory.filePath(QStringLiteral("v710_1.sqlite"));
                const QString db2 = directory.filePath(QStringLiteral("v710_2.sqlite"));
                failures += !require(
                    buildDb(db1,
                            "CREATE TABLE items(id INTEGER PRIMARY KEY, note TEXT);"
                            "INSERT INTO items VALUES(1, NULL);"
                            "INSERT INTO items VALUES(2, '');"
                            "INSERT INTO items VALUES(3, 'hello');"
                            "CREATE TABLE only_left(k INTEGER);")
                        && buildDb(db2,
                                   "CREATE TABLE items(id INTEGER PRIMARY KEY, note TEXT, extra INTEGER);"
                                   "INSERT INTO items VALUES(1, '', 0);"
                                   "INSERT INTO items VALUES(2, NULL, 0);"
                                   "INSERT INTO items VALUES(3, 'hello', 0);"
                                   "CREATE INDEX idx_items_extra ON items(extra);"
                                   "CREATE VIEW v_items AS SELECT id, note FROM items;"),
                    "creating SQLite v7.1.0-2 fixture DBs should succeed");
                {
                    sqlitecompare::ConnectionScope scope;
                    QStringList row1, row2, row3;
                    QString rerr;
                    failures += !require(
                        sqlitecompare::readRow(db1, QStringLiteral("items"), 2, 2, &row1, &rerr)
                            && sqlitecompare::readRow(db1, QStringLiteral("items"), 3, 2, &row2, &rerr)
                            && sqlitecompare::readRow(db1, QStringLiteral("items"), 4, 2, &row3, &rerr)
                            && row1.size() == 2 && row2.size() == 2 && row3.size() == 2
                            && row1.at(1) == sqlitecompare::nullDisplayToken()
                            && row2.at(1).isEmpty()
                            && row3.at(1) == QStringLiteral("hello"),
                        "SQLite readRow inside ConnectionScope must distinguish SQL NULL from empty string");
                    const QString tsv1 = directory.filePath(QStringLiteral("v710_1.tsv"));
                    const QString tsv2 = directory.filePath(QStringLiteral("v710_2.tsv"));
                    failures += !require(
                        sqlitecompare::convertTableToTsv(db1, QStringLiteral("items"), tsv1, &rerr)
                            && sqlitecompare::convertTableToTsv(db2, QStringLiteral("items"), tsv2, &rerr),
                        "convertTableToTsv should succeed inside ConnectionScope");
                    const QString text1 = readTextFile(tsv1);
                    const QString text2 = readTextFile(tsv2);
                    failures += !require(
                        text1.contains(QStringLiteral("1\t<NULL>"))
                            && text2.contains(QStringLiteral("2\t<NULL>")),
                        "SQLite TSV export must emit <NULL> for NULL and empty field for empty string");

                    QString derr;
                    const auto schemaDiffs = sqlitecompare::diffSchemas(db1, db2, &derr);
                    failures += !require(
                        derr.isEmpty() && schemaDiffs.size() == 4,
                        "diffSchemas must detect modified table, left-only table, added index, and added view");
                    const auto schemaRes = sqlitecompare::buildSchemaDiffResult(db1, db2, &derr);
                    failures += !require(
                        schemaRes.ok && !schemaRes.equal && schemaRes.differences.size() == 4,
                        "buildSchemaDiffResult must produce a valid non-equal TableCompareResult");
                }
                // After ConnectionScope exits, Windows file locks must be completely released.
                failures += !require(QFile::remove(db1) && QFile::remove(db2),
                                     "ConnectionScope destructor must release Windows SQLite file locks");
            }
        }
    }
#endif

    return failures == 0 ? 0 : 1;
}
