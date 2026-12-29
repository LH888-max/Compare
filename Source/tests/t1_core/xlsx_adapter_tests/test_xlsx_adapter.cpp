#include "jsonl_table_adapter.h"
#include "sqlite_table_adapter.h"
#include "tableadapter.h"
#include "tablecomparer.h"
#include "xls_table_adapter.h"
#include "xlsx_number_format.h"
#include "xlsx_table_adapter.h"

#include "third_party/qxlsx/header/xlsxcell.h"
#include "third_party/qxlsx/header/xlsxcellformula.h"
#include "third_party/qxlsx/header/xlsxdocument.h"
#include "third_party/qxlsx/header/xlsxworkbook.h"
#include "third_party/qxlsx/header/xlsxworksheet.h"
#include "third_party/qxlsx/header/xlsxzipreader_p.h"

#include "sqlite3.h"

#include <QCoreApplication>
#include <QDate>
#include <QFile>
#include <QPair>
#include <QStringList>
#include <QTemporaryDir>
#include <QTime>
#include <QVector>

#include <cstring>
#include <iostream>
#include <memory>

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

// --- Minimal spec-compliant OLE2 + BIFF8 / BIFF5 .xls fixture builders ---
void putU16(QByteArray& out, quint16 v)
{
    out.append(static_cast<char>(v & 0xFF));
    out.append(static_cast<char>((v >> 8) & 0xFF));
}

void putU32(QByteArray& out, quint32 v)
{
    out.append(static_cast<char>(v & 0xFF));
    out.append(static_cast<char>((v >> 8) & 0xFF));
    out.append(static_cast<char>((v >> 16) & 0xFF));
    out.append(static_cast<char>((v >> 24) & 0xFF));
}

void putDouble(QByteArray& out, double v)
{
    char raw[8];
    std::memcpy(raw, &v, 8);
    out.append(raw, 8);
}

void putBiffRecord(QByteArray& out, quint16 id, const QByteArray& payload)
{
    putU16(out, id);
    putU16(out, static_cast<quint16>(payload.size()));
    out.append(payload);
}

QByteArray biff8String(const QString& s, bool twoByteLen)
{
    QByteArray out;
    bool ascii = true;
    for (QChar ch : s) {
        if (ch.unicode() > 0xFF) { ascii = false; break; }
    }
    if (twoByteLen) putU16(out, static_cast<quint16>(s.size()));
    else out.append(static_cast<char>(static_cast<quint8>(s.size())));
    out.append(static_cast<char>(ascii ? 0 : 1));
    if (ascii) {
        for (QChar ch : s) out.append(static_cast<char>(ch.unicode() & 0xFF));
    } else {
        for (QChar ch : s) putU16(out, ch.unicode());
    }
    return out;
}

QByteArray biffBof(quint16 ver, quint16 type)
{
    QByteArray p;
    putU16(p, ver);
    putU16(p, type);
    putU16(p, 0);
    putU16(p, 0);
    putU32(p, 0);
    putU32(p, 0);
    return p;
}

QByteArray biffXf8(quint16 fmtId)
{
    QByteArray p(20, '\0');
    p[2] = static_cast<char>(fmtId & 0xFF);
    p[3] = static_cast<char>((fmtId >> 8) & 0xFF);
    return p;
}

QByteArray biffFormat(quint16 fmtId, const QString& code)
{
    QByteArray p;
    putU16(p, fmtId);
    p.append(biff8String(code, true));
    return p;
}

QByteArray biffLabelSst(quint16 row, quint16 col, quint16 xf, quint32 sstIdx)
{
    QByteArray p;
    putU16(p, row); putU16(p, col); putU16(p, xf); putU32(p, sstIdx);
    return p;
}

QByteArray biffNumber(quint16 row, quint16 col, quint16 xf, double value)
{
    QByteArray p;
    putU16(p, row); putU16(p, col); putU16(p, xf); putDouble(p, value);
    return p;
}

QByteArray biffBoolErr(quint16 row, quint16 col, quint16 xf, quint8 value, quint8 isErr)
{
    QByteArray p;
    putU16(p, row); putU16(p, col); putU16(p, xf);
    p.append(static_cast<char>(value));
    p.append(static_cast<char>(isErr));
    return p;
}

QByteArray biffFormulaNum(quint16 row, quint16 col, quint16 xf, double cached)
{
    QByteArray p;
    putU16(p, row); putU16(p, col); putU16(p, xf);
    putDouble(p, cached);
    putU16(p, 0); putU32(p, 0); putU16(p, 0);
    return p;
}

QByteArray biffFormulaStrHeader(quint16 row, quint16 col, quint16 xf)
{
    QByteArray p;
    putU16(p, row); putU16(p, col); putU16(p, xf);
    p.append(static_cast<char>(0)); // resid = 0 (string)
    p.append(QByteArray(5, '\0'));
    putU16(p, 0xFFFF);
    putU16(p, 0); putU32(p, 0); putU16(p, 0);
    return p;
}

QByteArray wrapOle2CompoundFile(const QByteArray& streamData, const QString& streamName)
{
    QByteArray wb = streamData;
    const int minSize = 4096;
    const int paddedSize = qMax(minSize, ((wb.size() + 511) / 512) * 512);
    wb.append(QByteArray(paddedSize - wb.size(), '\0'));
    const quint32 wbSectors = static_cast<quint32>(wb.size() / 512);

    QByteArray out;
    out.reserve(512 * (2 + static_cast<int>(wbSectors)));

    // 512-byte OLE2 Header
    putU32(out, 0xE011CFD0u);
    putU32(out, 0xE11AB1A1u);
    out.append(QByteArray(16, '\0'));
    putU16(out, 0x003Eu);
    putU16(out, 0x0003u);
    putU16(out, 0xFFFEu);
    putU16(out, 9u);
    putU16(out, 6u);
    out.append(QByteArray(10, '\0'));
    putU32(out, 1u);           // cfat
    putU32(out, 1u);           // dirstart
    putU32(out, 0u);
    putU32(out, 4096u);        // sectorcutoff
    putU32(out, 0xFFFFFFFEu);  // sfatstart
    putU32(out, 0u);           // csfat
    putU32(out, 0xFFFFFFFEu);  // difstart
    putU32(out, 0u);           // cdif
    putU32(out, 0u);           // MSAT[0] = sector 0
    for (int i = 1; i < 109; ++i) putU32(out, 0xFFFFFFFFu);

    // Sector 0: FAT
    putU32(out, 0xFFFFFFFDu); // FAT[0] = FATSECT
    putU32(out, 0xFFFFFFFEu); // FAT[1] = Directory ENDOFCHAIN
    for (quint32 k = 0; k < wbSectors; ++k) {
        putU32(out, (k + 1 < wbSectors) ? (2u + k + 1u) : 0xFFFFFFFEu);
    }
    for (quint32 k = 2 + wbSectors; k < 128; ++k) putU32(out, 0xFFFFFFFFu);

    // Sector 1: Directory (4 x 128-byte PSS entries)
    auto makePss = [](const QString& name, quint8 type, quint32 child, quint32 start, quint32 size) {
        QByteArray e(128, '\0');
        for (int i = 0; i < name.size() && i < 31; ++i) {
            const quint16 ch = name.at(i).unicode();
            e[i * 2] = static_cast<char>(ch & 0xFF);
            e[i * 2 + 1] = static_cast<char>((ch >> 8) & 0xFF);
        }
        const quint16 bsize = static_cast<quint16>((qMin(name.size(), 31) + 1) * 2);
        e[64] = static_cast<char>(bsize & 0xFF);
        e[65] = static_cast<char>((bsize >> 8) & 0xFF);
        e[66] = static_cast<char>(type);
        e[67] = 1; // BLACK
        const auto setU32 = [&](int off, quint32 val) {
            e[off] = static_cast<char>(val & 0xFF);
            e[off + 1] = static_cast<char>((val >> 8) & 0xFF);
            e[off + 2] = static_cast<char>((val >> 16) & 0xFF);
            e[off + 3] = static_cast<char>((val >> 24) & 0xFF);
        };
        setU32(68, 0xFFFFFFFFu);
        setU32(72, 0xFFFFFFFFu);
        setU32(76, child);
        setU32(116, start);
        setU32(120, size);
        return e;
    };
    out.append(makePss(QStringLiteral("Root Entry"), 5, 1, 0xFFFFFFFEu, 0));
    out.append(makePss(streamName, 2, 0xFFFFFFFFu, 2, static_cast<quint32>(wb.size())));
    out.append(QByteArray(256, '\0'));

    // Sector 2..: Workbook stream
    out.append(wb);
    return out;
}

bool saveRichBiff8Xls(const QString& path, bool macEpoch, bool modifiedVariant)
{
    const QStringList sst = {
        QStringLiteral("编号"),
        QStringLiteral("产品名称"),
        QStringLiteral("日期"),
        QStringLiteral("金额"),
        QStringLiteral("比率"),
        QStringLiteral("红富士苹果"),
        modifiedVariant ? QStringLiteral("烟台红富士") : QStringLiteral("北京\t朝阳"),
        QStringLiteral("合并标题"),
        QStringLiteral("汇总表头"),
        QStringLiteral("汇总项"),
        QStringLiteral("公式结果文本")
    };

    // Build worksheets first so we know exact offsets after globals
    QByteArray sheet0;
    putBiffRecord(sheet0, 0x0809, biffBof(0x0600, 0x0010));
    // Row 0: headers
    for (quint16 c = 0; c < 5; ++c) putBiffRecord(sheet0, 0x00FD, biffLabelSst(0, c, 0, c));
    // Row 1: Chinese UTF-16LE, date (45292.5 -> 2024-01-01T12:00:00 in 1900, or 45292.5-1462 in 1904),
    // formatted currency/number (1234.5 -> 1,234.50), percent (0.125 -> 12.50%)
    putBiffRecord(sheet0, 0x0203, biffNumber(1, 0, 0, 1.0));
    putBiffRecord(sheet0, 0x00FD, biffLabelSst(1, 1, 0, 5));
    putBiffRecord(sheet0, 0x0203, biffNumber(1, 2, 1, macEpoch ? (45292.5 - 1462.0) : 45292.5));
    putBiffRecord(sheet0, 0x0203, biffNumber(1, 3, 2, modifiedVariant ? 2345.5 : 1234.5));
    putBiffRecord(sheet0, 0x0203, biffNumber(1, 4, 3, 0.125));
    // Row 2: tab string, 1900-02-29 leap day (or clock), bool, numeric formula, string formula
    putBiffRecord(sheet0, 0x0203, biffNumber(2, 0, 0, 2.0));
    putBiffRecord(sheet0, 0x00FD, biffLabelSst(2, 1, 0, 6));
    putBiffRecord(sheet0, 0x0203, biffNumber(2, 2, 1, macEpoch ? 0.0 : 60.0));
    putBiffRecord(sheet0, 0x0205, biffBoolErr(2, 3, 0, 1, 0)); // TRUE
    putBiffRecord(sheet0, 0x0006, biffFormulaStrHeader(2, 4, 0));
    putBiffRecord(sheet0, 0x0207, biff8String(sst.at(10), true));
    // Row 3: merged cell across cols 0..2 + numeric cached formula at col 3
    putBiffRecord(sheet0, 0x00FD, biffLabelSst(3, 0, 0, 7));
    putBiffRecord(sheet0, 0x0006, biffFormulaNum(3, 3, 0, 42.5));
    {
        QByteArray m;
        putU16(m, 1); // count
        putU16(m, 3); putU16(m, 3); putU16(m, 0); putU16(m, 2); // row 3, col 0..2
        putBiffRecord(sheet0, 0x00E5, m);
    }
    putBiffRecord(sheet0, 0x000A, QByteArray());

    // Sheet 1: offset B2 origin (row 1, col 1 in 0-based)
    QByteArray sheet1;
    putBiffRecord(sheet1, 0x0809, biffBof(0x0600, 0x0010));
    putBiffRecord(sheet1, 0x00FD, biffLabelSst(1, 1, 0, 8));
    putBiffRecord(sheet1, 0x00FD, biffLabelSst(2, 1, 0, 9));
    putBiffRecord(sheet1, 0x0203, biffNumber(2, 2, 0, modifiedVariant ? 99.0 : 88.0));
    putBiffRecord(sheet1, 0x000A, QByteArray());

    auto buildGlobals = [&](quint32 off0, quint32 off1) {
        QByteArray g;
        putBiffRecord(g, 0x0809, biffBof(0x0600, 0x0005));
        QByteArray cp; putU16(cp, 1200);
        putBiffRecord(g, 0x0042, cp);
        QByteArray ep; putU16(ep, macEpoch ? 1 : 0);
        putBiffRecord(g, 0x0022, ep);
        putBiffRecord(g, 0x041E, biffFormat(164, QStringLiteral("yyyy-mm-dd hh:mm:ss")));
        putBiffRecord(g, 0x041E, biffFormat(165, QStringLiteral("#,##0.00")));
        putBiffRecord(g, 0x041E, biffFormat(166, QStringLiteral("0.00%")));
        putBiffRecord(g, 0x00E0, biffXf8(0));   // xf 0: General
        putBiffRecord(g, 0x00E0, biffXf8(164)); // xf 1: DateTime
        putBiffRecord(g, 0x00E0, biffXf8(165)); // xf 2: #,##0.00
        putBiffRecord(g, 0x00E0, biffXf8(166)); // xf 3: 0.00%
        auto putBs = [&](quint32 pos, const QString& name) {
            QByteArray bs;
            putU32(bs, pos);
            bs.append('\0'); // hsState = visible
            bs.append('\0'); // dt = worksheet
            bs.append(biff8String(name, false));
            putBiffRecord(g, 0x0085, bs);
        };
        putBs(off0, QStringLiteral("清单"));
        putBs(off1, QStringLiteral("汇总_Summary"));
        QByteArray sstBuf;
        putU32(sstBuf, static_cast<quint32>(sst.size()));
        putU32(sstBuf, static_cast<quint32>(sst.size()));
        for (const QString& s : sst) sstBuf.append(biff8String(s, true));
        putBiffRecord(g, 0x00FC, sstBuf);
        putBiffRecord(g, 0x000A, QByteArray());
        return g;
    };

    const quint32 globalsLen = static_cast<quint32>(buildGlobals(0, 0).size());
    QByteArray wb = buildGlobals(globalsLen, globalsLen + static_cast<quint32>(sheet0.size()));
    wb.append(sheet0);
    wb.append(sheet1);

    const QByteArray ole = wrapOle2CompoundFile(wb, QStringLiteral("Workbook"));
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(ole) == ole.size();
}

bool saveBiff5Cp936Xls(const QString& path)
{
    // CP936 GBK bytes: "表格" = B1 ED B8 F1, "中文测试" = D6 D0 CE C4 B2 E2 CA D4, "上海" = C9 CF BA A3
    const QByteArray sheetNameCp936("\xB1\xED\xB8\xF1", 4);
    const QByteArray cell1Cp936("\xD6\xD0\xCE\xC4\xB2\xE2\xCA\xD4", 8);
    const QByteArray cell2Cp936("\xC9\xCF\xBA\xA3", 4);

    QByteArray sheet;
    putBiffRecord(sheet, 0x0809, biffBof(0x0500, 0x0010));
    auto putBiff5Label = [&](quint16 r, quint16 c, const QByteArray& raw) {
        QByteArray p;
        putU16(p, r); putU16(p, c); putU16(p, 0);
        putU16(p, static_cast<quint16>(raw.size()));
        p.append(raw);
        putBiffRecord(sheet, 0x0204, p);
    };
    putBiff5Label(0, 0, cell1Cp936);
    putBiff5Label(0, 1, cell2Cp936);
    putBiffRecord(sheet, 0x0203, biffNumber(1, 0, 0, 2026.0));
    putBiffRecord(sheet, 0x000A, QByteArray());

    auto buildGlobals = [&](quint32 off0) {
        QByteArray g;
        putBiffRecord(g, 0x0809, biffBof(0x0500, 0x0005));
        QByteArray cp; putU16(cp, 936); // CP936 GBK
        putBiffRecord(g, 0x0042, cp);
        QByteArray bs;
        putU32(bs, off0);
        bs.append('\0');
        bs.append('\0');
        bs.append(static_cast<char>(sheetNameCp936.size()));
        bs.append(sheetNameCp936);
        putBiffRecord(g, 0x0085, bs);
        putBiffRecord(g, 0x000A, QByteArray());
        return g;
    };
    const quint32 gLen = static_cast<quint32>(buildGlobals(0).size());
    QByteArray wb = buildGlobals(gLen);
    wb.append(sheet);

    const QByteArray ole = wrapOle2CompoundFile(wb, QStringLiteral("Book"));
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(ole) == ole.size();
}

bool saveOversizedCellBombXls(const QString& path)
{
    QByteArray sheet;
    putBiffRecord(sheet, 0x0809, biffBof(0x0600, 0x0010));
    // Row 65535, Col 255 -> 65536 * 256 = 16,777,216 cells (> 1,000,000 cap!)
    putBiffRecord(sheet, 0x0203, biffNumber(65535, 255, 0, 1.0));
    putBiffRecord(sheet, 0x000A, QByteArray());

    auto buildGlobals = [&](quint32 off0) {
        QByteArray g;
        putBiffRecord(g, 0x0809, biffBof(0x0600, 0x0005));
        QByteArray cp; putU16(cp, 1200);
        putBiffRecord(g, 0x0042, cp);
        QByteArray bs;
        putU32(bs, off0); bs.append('\0'); bs.append('\0');
        bs.append(biff8String(QStringLiteral("Bomb"), false));
        putBiffRecord(g, 0x0085, bs);
        putBiffRecord(g, 0x000A, QByteArray());
        return g;
    };
    const quint32 gLen = static_cast<quint32>(buildGlobals(0).size());
    QByteArray wb = buildGlobals(gLen);
    wb.append(sheet);
    const QByteArray ole = wrapOle2CompoundFile(wb, QStringLiteral("Workbook"));
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(ole) == ole.size();
}

bool saveEncryptedXls(const QString& path)
{
    QByteArray wb;
    putBiffRecord(wb, 0x0809, biffBof(0x0600, 0x0005));
    putBiffRecord(wb, 0x002F, QByteArray(16, '\x01')); // FILEPASS
    putBiffRecord(wb, 0x000A, QByteArray());
    const QByteArray ole = wrapOle2CompoundFile(wb, QStringLiteral("Workbook"));
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(ole) == ole.size();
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

    // v7.1.0-2: SQLite NULL vs "" distinction, ConnectionScope cursor reuse + Windows unlock,
    // and whole-DB DDL schema diff overview.
    {
        const auto buildDb = [&](const QString& path, const char* sql) -> bool {
            sqlite3* db = nullptr;
            const QByteArray u = path.toUtf8();
            if (sqlite3_open_v2(u.constData(), &db,
                                SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK
                || !db) {
                if (db) sqlite3_close(db);
                return false;
            }
            char* errMsg = nullptr;
            const int rc = sqlite3_exec(db, sql, nullptr, nullptr, &errMsg);
            if (errMsg) sqlite3_free(errMsg);
            sqlite3_close(db);
            return rc == SQLITE_OK;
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

    // v7.8.0: libxls v1.6.4 (.xls BIFF8 & BIFF5 CP936) multi-sheet, Chinese, dates, formats,
    // merged cells, read-only writeback guard, and malformed/OOM-bomb ASan safety tests.
    {
        const QString xlsLeft = directory.filePath(QStringLiteral("biff8_left.xls"));
        const QString xlsRight = directory.filePath(QStringLiteral("biff8_right.xls"));
        const QString xlsMac = directory.filePath(QStringLiteral("biff8_mac1904.xls"));
        const QString xlsCp936 = directory.filePath(QStringLiteral("biff5_cp936.xls"));
        failures += !require(
            saveRichBiff8Xls(xlsLeft, false, false)
                && saveRichBiff8Xls(xlsRight, false, true)
                && saveRichBiff8Xls(xlsMac, true, false)
                && saveBiff5Cp936Xls(xlsCp936),
            "BIFF8 and BIFF5 CP936 .xls fixtures should be created");

        failures += !require(
            xlscompare::isXlsPath(xlsLeft)
                && xlsxcompare::isSpreadsheetPath(xlsLeft)
                && !xlsxcompare::isXlsxPath(xlsLeft)
                && !xlscompare::isXlsPath(leftPath),
            ".xls path should route as read-only spreadsheet without claiming writable .xlsx");

        QString xErr;
        const QStringList sheets = xlsxcompare::sheetNames(xlsLeft, &xErr);
        failures += !require(
            sheets == QStringList({QStringLiteral("清单"), QStringLiteral("汇总_Summary")}),
            ".xls sheetNames should decode UTF-16LE Chinese multi-sheet names");

        // Convert Sheet 0 in ExpandFill vs TopLeft merge modes
        const QString tsvExp = directory.filePath(QStringLiteral("xls_exp.tsv"));
        const QString tsvTop = directory.filePath(QStringLiteral("xls_top.tsv"));
        xlsxcompare::ReadOptions expOpts;
        expOpts.mergeMode = xlsxcompare::MergeMode::ExpandFill;
        xlsxcompare::ReadOptions topOpts;
        topOpts.mergeMode = xlsxcompare::MergeMode::TopLeft;
        failures += !require(
            xlsxcompare::convertSheetToTsv(xlsLeft, QStringLiteral("清单"), tsvExp, &xErr, {}, expOpts)
                && xlsxcompare::convertSheetToTsv(xlsLeft, QStringLiteral("清单"), tsvTop, &xErr, {}, topOpts),
            ".xls sheet should convert to TSV in both ExpandFill and TopLeft modes");

        const QStringList expLines = readTextFile(tsvExp).replace(QLatin1Char('\r'), QString())
            .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        const QStringList topLines = readTextFile(tsvTop).replace(QLatin1Char('\r'), QString())
            .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        failures += !require(expLines.size() == 4 && topLines.size() == 4,
                             ".xls sheet 0 should emit 4 TSV rows");
        if (expLines.size() == 4 && topLines.size() == 4) {
            failures += !expectText(expLines.at(0), QStringLiteral("编号\t产品名称\t日期\t金额\t比率"),
                                    ".xls header row should decode UTF-16LE Chinese");
            failures += !expectText(expLines.at(1),
                                    QStringLiteral("1\t红富士苹果\t2024-01-01T12:00:00.000\t1,234.50\t12.50%"),
                                    ".xls row 1 should format 1900 date serial, #,##0.00, and 0.00%");
            failures += !expectText(expLines.at(2),
                                    QStringLiteral("2\t\"北京\t朝阳\"\t1900-02-29\tTRUE\t公式结果文本"),
                                    ".xls row 2 should quote tabs, preserve 1900-02-29, decode BOOLERR and formula string");
            failures += !expectText(expLines.at(3),
                                    QStringLiteral("合并标题\t合并标题\t合并标题\t42.5\t"),
                                    ".xls ExpandFill mode should expand merged cells and format numeric cached formula");
            failures += !expectText(topLines.at(3),
                                    QStringLiteral("合并标题\t\t\t42.5\t"),
                                    ".xls TopLeft mode should keep merged cells only in top-left anchor");
        }

        // Verify 1904 Mac epoch date serial matches 1900 epoch calendar date
        QString macDateCell;
        failures += !require(
            xlsxcompare::readCellFromXlsx(xlsMac, QStringLiteral("清单"), 2, 3, &macDateCell, &xErr)
                && macDateCell == QStringLiteral("2024-01-01T12:00:00.000"),
            ".xls 1904 Mac epoch date serial must resolve to identical calendar date");

        // Verify non-A1 origin (B2) on second worksheet
        int orgR = 0, orgC = 0;
        QStringList s1Row;
        failures += !require(
            xlsxcompare::sheetDimensionOrigin(xlsLeft, QStringLiteral("汇总_Summary"), &orgR, &orgC, &xErr)
                && orgR == 2 && orgC == 2
                && xlsxcompare::readRowFromXlsx(xlsLeft, QStringLiteral("汇总_Summary"), 3, 2, &s1Row, &xErr)
                && s1Row == QStringList({QStringLiteral("汇总项"), QStringLiteral("88")}),
            ".xls second sheet should report B2 origin (2,2) and read rows cleanly");

        // Verify BIFF5 CP936 Simplified Chinese native Win32 transcoding (zero libiconv)
        const QStringList cp936Sheets = xlsxcompare::sheetNames(xlsCp936, &xErr);
        QString cpCell0, cpCell1;
        failures += !require(
            cp936Sheets == QStringList({QStringLiteral("表格")})
                && xlsxcompare::readCellFromXlsx(xlsCp936, QStringLiteral("表格"), 1, 1, &cpCell0, &xErr)
                && xlsxcompare::readCellFromXlsx(xlsCp936, QStringLiteral("表格"), 1, 2, &cpCell1, &xErr)
                && cpCell0 == QStringLiteral("中文测试")
                && cpCell1 == QStringLiteral("上海"),
            "BIFF5 CP936 .xls sheet names and cells must decode Chinese cleanly via Win32 MultiByteToWideChar");

        // End-to-end TableFileComparer on .xls vs .xls
        tableadapter::TableFileComparer xlsCmp;
        failures += !require(xlsCmp.open(xlsLeft, xlsRight, &xErr),
                             "TableFileComparer should open .xls pair");
        tablecompare::TableCompareOptions xlsCmpOpts;
        xlsCmpOpts.leftSheetName = QStringLiteral("清单");
        xlsCmpOpts.rightSheetName = QStringLiteral("清单");
        xlsCmpOpts.hasHeader = true;
        xlsCmpOpts.maxEqualRows = 100;
        const auto xlsRes = xlsCmp.compare({}, xlsCmpOpts);
        failures += !require(xlsRes.ok && !xlsRes.equal && xlsRes.differences.size() == 2
                                 && xlsRes.equalRowsFound == 1,
                             "TableFileComparer should compare .xls sheets and locate exact 2 differing rows");

        // Read-only protection: writeback to .xls MUST fail cleanly and preserve exact SHA-256
        atomicwriter::FileSnapshot beforeXlsSnap, afterXlsSnap;
        failures += !require(atomicwriter::captureSnapshot(xlsLeft, &beforeXlsSnap, &xErr) && beforeXlsSnap.valid,
                             "snapshot of .xls before rejected write should succeed");
        QString roErr1, roErr2;
        failures += !require(
            !xlsxcompare::writeCellToXlsx(xlsLeft, QStringLiteral("清单"), 2, 2, QStringLiteral("篡改"),
                                          &beforeXlsSnap, nullptr, &roErr1)
                && roErr1.contains(QStringLiteral("只读"))
                && !tablecompare::updateCsvCellAtomically(xlsLeft, ',', 2, 1, QStringLiteral("篡改"), &roErr2)
                && roErr2.contains(QStringLiteral("只读"))
                && atomicwriter::captureSnapshot(xlsLeft, &afterXlsSnap, &xErr)
                && afterXlsSnap.sha256 == beforeXlsSnap.sha256,
            ".xls writeback must be safely rejected with Chinese read-only diagnostic and zero file modification");

        // Cancellation honoring
        QString xlsCancelErr;
        failures += !require(
            !xlscompare::convertSheetToTsv(xlsLeft, QStringLiteral("清单"),
                                           directory.filePath(QStringLiteral("xls_cancel.tsv")),
                                           &xlsCancelErr, []() { return true; })
                && xlsCancelErr.contains(QStringLiteral("取消")),
            ".xls conversion must honor cancellation callback");

        // Malformed / truncated / encrypted / OOM cell-bomb .xls files (ASan zero-OOB verification!)
        const QString truncXls = directory.filePath(QStringLiteral("truncated.xls"));
        const QString junkXls = directory.filePath(QStringLiteral("junk.xls"));
        const QString loopXls = directory.filePath(QStringLiteral("fat_loop.xls"));
        const QString bombXls = directory.filePath(QStringLiteral("cell_bomb.xls"));
        const QString encXls = directory.filePath(QStringLiteral("encrypted.xls"));
        {
            QFile srcF(xlsLeft);
            failures += !require(srcF.open(QIODevice::ReadOnly), "read valid xls for truncation test");
            const QByteArray validBytes = srcF.readAll();
            // Truncated OLE2 (128 bytes)
            QFile tf(truncXls);
            failures += !require(tf.open(QIODevice::WriteOnly) && tf.write(validBytes.left(128)) == 128,
                                 "write truncated.xls");
            // Non-OLE2 junk
            QFile jf(junkXls);
            failures += !require(jf.open(QIODevice::WriteOnly) && jf.write("not an OLE2 workbook") == 20,
                                 "write junk.xls");
            // Corrupted FAT sector self-loop (FAT[2] = 2)
            QByteArray looped = validBytes;
            if (looped.size() > 512 + 12) {
                looped[512 + 8] = 2; looped[512 + 9] = 0; looped[512 + 10] = 0; looped[512 + 11] = 0;
            }
            QFile lf(loopXls);
            failures += !require(lf.open(QIODevice::WriteOnly) && lf.write(looped) == looped.size(),
                                 "write fat_loop.xls");
        }
        failures += !require(saveOversizedCellBombXls(bombXls) && saveEncryptedXls(encXls),
                             "write cell_bomb.xls and encrypted.xls");

        QString badXlsErr;
        failures += !require(xlscompare::sheetNames(truncXls, &badXlsErr).isEmpty() && !badXlsErr.isEmpty(),
                             "truncated OLE2 .xls must fail cleanly without crash/OOB");
        badXlsErr.clear();
        failures += !require(xlscompare::sheetNames(junkXls, &badXlsErr).isEmpty() && !badXlsErr.isEmpty(),
                             "non-OLE2 .xls must fail cleanly");
        badXlsErr.clear();
        failures += !require(xlscompare::sheetNames(loopXls, &badXlsErr).isEmpty() && !badXlsErr.isEmpty(),
                             "FAT sector loop .xls must fail cleanly without infinite loop");
        badXlsErr.clear();
        failures += !require(xlscompare::sheetNames(encXls, &badXlsErr).isEmpty()
                                 && badXlsErr.contains(QStringLiteral("加密")),
                             "encrypted FILEPASS .xls must be rejected with Chinese encryption diagnostic");
        badXlsErr.clear();
        failures += !require(
            !xlscompare::convertSheetToTsv(bombXls, QStringLiteral("Bomb"),
                                           directory.filePath(QStringLiteral("bomb.tsv")), &badXlsErr)
                && badXlsErr.contains(QStringLiteral("上限")),
            "16.7M-cell .xls bomb must be rejected by 1,000,000 cell cap before OOM");

        // Row/col >= 65536 must return empty instead of wrapping uint16 WORD to row 0
        QString oobCell;
        QString oobErr;
        failures += !require(
            xlscompare::readCell(xlsLeft, QStringLiteral("清单"), 65537, 1, &oobCell, &oobErr)
                && oobCell.isEmpty(),
            "XLS readCell at row 65537 must return empty without 16-bit WORD wrap to row 1");
    }

    // v8.0.1 security: forged ZIP header bomb (declares uncompressedSize=64 while real deflate is 4 MiB)
    {
        auto appendLe16 = [](QByteArray& dst, quint16 v) {
            dst.append(static_cast<char>(v & 0xFFu));
            dst.append(static_cast<char>((v >> 8) & 0xFFu));
        };
        auto appendLe32 = [](QByteArray& dst, quint32 v) {
            dst.append(static_cast<char>(v & 0xFFu));
            dst.append(static_cast<char>((v >> 8) & 0xFFu));
            dst.append(static_cast<char>((v >> 16) & 0xFFu));
            dst.append(static_cast<char>((v >> 24) & 0xFFu));
        };

        const QByteArray bombPlain(4 * 1024 * 1024, '0');
        const QByteArray qz = qCompress(bombPlain, 9);
        // Strip 4-byte Qt size prefix + 2-byte zlib header + 4-byte adler32 trailer -> raw RFC1951 deflate
        failures += !require(qz.size() > 10, "qCompress should produce valid zlib payload");
        const QByteArray rawDeflate = qz.mid(6, qz.size() - 10);
        const QByteArray entryName = "content.xml";

        QByteArray forgedZip;
        // Local file header with FORGED uncompressedSize = 64
        appendLe32(forgedZip, 0x04034b50u);
        appendLe16(forgedZip, 20);
        appendLe16(forgedZip, 0);
        appendLe16(forgedZip, 8); // deflate
        appendLe16(forgedZip, 0);
        appendLe16(forgedZip, 0);
        appendLe32(forgedZip, 0); // crc
        appendLe32(forgedZip, static_cast<quint32>(rawDeflate.size()));
        appendLe32(forgedZip, 64u); // FORGED tiny uncompressed size!
        appendLe16(forgedZip, static_cast<quint16>(entryName.size()));
        appendLe16(forgedZip, 0);
        forgedZip.append(entryName);
        forgedZip.append(rawDeflate);

        const quint32 cdOffset = static_cast<quint32>(forgedZip.size());
        // Central directory header with FORGED uncompressedSize = 64
        appendLe32(forgedZip, 0x02014b50u);
        appendLe16(forgedZip, 20);
        appendLe16(forgedZip, 20);
        appendLe16(forgedZip, 0);
        appendLe16(forgedZip, 8); // deflate
        appendLe16(forgedZip, 0);
        appendLe16(forgedZip, 0);
        appendLe32(forgedZip, 0);
        appendLe32(forgedZip, static_cast<quint32>(rawDeflate.size()));
        appendLe32(forgedZip, 64u); // FORGED tiny uncompressed size!
        appendLe16(forgedZip, static_cast<quint16>(entryName.size()));
        appendLe16(forgedZip, 0);
        appendLe16(forgedZip, 0);
        appendLe16(forgedZip, 0);
        appendLe16(forgedZip, 0);
        appendLe32(forgedZip, 0);
        appendLe32(forgedZip, 0); // local header offset
        forgedZip.append(entryName);

        const quint32 cdSize = static_cast<quint32>(forgedZip.size()) - cdOffset;
        // EOCD
        appendLe32(forgedZip, 0x06054b50u);
        appendLe16(forgedZip, 0);
        appendLe16(forgedZip, 0);
        appendLe16(forgedZip, 1);
        appendLe16(forgedZip, 1);
        appendLe32(forgedZip, cdSize);
        appendLe32(forgedZip, cdOffset);
        appendLe16(forgedZip, 0);

        const QString forgedPath = directory.filePath(QStringLiteral("forged_header_bomb.ods"));
        QFile bf(forgedPath);
        failures += !require(bf.open(QIODevice::WriteOnly) && bf.write(forgedZip) == forgedZip.size(),
                             "write forged-header ZIP bomb fixture");
        bf.close();

        QXlsx::ZipReader reader(forgedPath);
        failures += !require(reader.exists() && reader.isSafe(),
                             "forged header initially passes preflight because header lies (size=64)");
        reader.setMaxPartBytes(512ull * 1024ull);
        reader.setMaxTotalBytes(512ull * 1024ull);
        const QByteArray extracted = reader.fileData(QStringLiteral("content.xml"), 512ull * 1024ull);
        failures += !require(extracted.isEmpty() && !reader.isSafe() && reader.overflowed(),
                             "streaming ZipReader MUST intercept forged-header 4 MiB deflate bomb at 512 KiB cap");
    }

    return failures == 0 ? 0 : 1;
}
