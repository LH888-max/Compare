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

    return failures == 0 ? 0 : 1;
}
