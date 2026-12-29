#include "xls_table_adapter.h"

#include "atomicdocumentwriter.h"
#include "xlsx_number_format.h"

#include "xls.h"
#include "i18n.h"

#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QStringConverter>
#include <QTextStream>

#include <cmath>
#include <cstring>
#include <memory>

namespace xlscompare {
namespace {

using WorkbookPtr = std::unique_ptr<xls::xlsWorkBook, decltype(&xls::xls_close_WB)>;
using WorksheetPtr = std::unique_ptr<xls::xlsWorkSheet, decltype(&xls::xls_close_WS)>;


quint64 cellKey(int row0, int col0)
{
    return (static_cast<quint64>(static_cast<quint32>(row0)) << 32)
        | static_cast<quint64>(static_cast<quint32>(col0));
}

QString tsvField(const QString& value)
{
    const bool quoted = value.contains(QLatin1Char('\t'))
        || value.contains(QLatin1Char('\r'))
        || value.contains(QLatin1Char('\n'))
        || value.contains(QLatin1Char('"'))
        || value.startsWith(QLatin1Char('"'));
    if (!quoted) {
        return value;
    }
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString excelErrorText(int code)
{
    switch (code) {
    case 0x00: return QStringLiteral("#NULL!");
    case 0x07: return QStringLiteral("#DIV/0!");
    case 0x0F: return QStringLiteral("#VALUE!");
    case 0x17: return QStringLiteral("#REF!");
    case 0x1D: return QStringLiteral("#NAME?");
    case 0x24: return QStringLiteral("#NUM!");
    case 0x2A: return QStringLiteral("#N/A");
    default: return QStringLiteral("#ERR");
    }
}

struct OpenedWorkbook {
    QByteArray rawBytes;
    WorkbookPtr wb{nullptr, &xls::xls_close_WB};
};

bool openWorkbook(const QString& path, OpenedWorkbook* out, QString* error)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        if (error) *error = i18n::tr("XLS 文件不存在：") + path;
        return false;
    }
    if (info.size() <= 0) {
        if (error) *error = i18n::tr("无法读取 XLS 工作簿（文件为空）：") + path;
        return false;
    }
    if (static_cast<quint64>(info.size()) > kMaxFileBytes) {
        if (error) *error = i18n::tr("XLS 文件超过 64 MiB 读取上限：") + path;
        return false;
    }

    QString readErr;
    if (!atomicwriter::readBoundedFile(path, static_cast<qint64>(kMaxFileBytes), &out->rawBytes, &readErr)) {
        if (error) *error = readErr.isEmpty() ? (i18n::tr("无法读取 XLS 文件：") + path) : readErr;
        return false;
    }

    xls::xls_error_t errCode = xls::LIBXLS_OK;
    xls::xlsWorkBook* rawWb = xls::xls_open_buffer(
        reinterpret_cast<const unsigned char*>(out->rawBytes.constData()),
        static_cast<size_t>(out->rawBytes.size()),
        "UTF-8",
        &errCode);
    if (!rawWb) {
        if (error) {
            if (errCode == xls::LIBXLS_ERROR_UNSUPPORTED_ENCRYPTION) {
                *error = i18n::tr("XLS 工作簿已加密或受密码保护，暂不支持直接读取：") + path;
            } else {
                *error = i18n::tr("无法读取 XLS 工作簿（文件损坏或非有效 BIFF/OLE2 格式）：") + path;
            }
        }
        return false;
    }
    out->wb.reset(rawWb);
    return true;
}

struct SheetEntry {
    int index = -1;
    QString name;
};

QVector<SheetEntry> collectWorksheets(const xls::xlsWorkBook* wb)
{
    QVector<SheetEntry> entries;
    if (!wb || !wb->sheets.sheet) return entries;
    for (xls::DWORD i = 0; i < wb->sheets.count; ++i) {
        const auto& s = wb->sheets.sheet[i];
        // In MS-XLS BoundSheet8, byte offset 5 is dt (sheet type), stored by libxls in visibility:
        // 0x00 = worksheet/dialog, 0x01 = macro, 0x02 = chart, 0x06 = VB module.
        if (s.visibility == 0x02 || s.visibility == 0x06) {
            continue;
        }
        QString name = s.name ? QString::fromUtf8(s.name) : QString();
        if (name.isEmpty()) {
            name = QStringLiteral("Sheet%1").arg(i + 1);
        }
        entries.append({static_cast<int>(i), name});
    }
    return entries;
}

QHash<int, QString> loadCustomFormats(const xls::xlsWorkBook* wb)
{
    QHash<int, QString> out;
    if (!wb || !wb->formats.format) return out;
    for (xls::DWORD i = 0; i < wb->formats.count; ++i) {
        const auto& f = wb->formats.format[i];
        if (f.value) {
            out.insert(static_cast<int>(f.index), QString::fromUtf8(f.value));
        }
    }
    return out;
}

QString formatNumeric(double number,
                      int xfIndex,
                      const xls::xlsWorkBook* wb,
                      const QHash<int, QString>& customFormats)
{
    if (!std::isfinite(number)) {
        return QString();
    }
    int numFmtId = 0;
    QString code;
    if (wb && wb->xfs.xf && xfIndex >= 0
        && static_cast<xls::DWORD>(xfIndex) < wb->xfs.count) {
        numFmtId = static_cast<int>(wb->xfs.xf[xfIndex].format);
        code = customFormats.value(numFmtId);
    }
    const xlsxnum::DateKind kind = xlsxnum::classifyDateFormat(numFmtId, code);
    if (kind == xlsxnum::DateKind::Calendar || kind == xlsxnum::DateKind::Clock) {
        return xlsxnum::formatDateSerial(number, kind, wb && wb->is1904 != 0);
    }
    const QString raw = QLocale::c().toString(number, 'g', 15);
    if (kind == xlsxnum::DateKind::NotDate) {
        const QString effCode = !code.isEmpty() ? code : xlsxnum::builtinCode(numFmtId);
        if (!effCode.isEmpty()) {
            return xlsxnum::formatNumber(raw, effCode);
        }
    }
    return raw;
}

QString formatCell(const xls::xlsCell& cell,
                   const xls::xlsWorkBook* wb,
                   const QHash<int, QString>& customFormats)
{
    switch (cell.id) {
    case XLS_RECORD_BLANK:
    case XLS_RECORD_MULBLANK:
        return QString();
    case XLS_RECORD_LABELSST:
    case XLS_RECORD_LABEL:
    case XLS_RECORD_RSTRING:
        return cell.str ? QString::fromUtf8(cell.str) : QString();
    case XLS_RECORD_RK:
    case XLS_RECORD_NUMBER:
        return formatNumeric(cell.d, cell.xf, wb, customFormats);
    case XLS_RECORD_BOOLERR:
        if (cell.str && std::strcmp(cell.str, "error") == 0) {
            return excelErrorText(static_cast<int>(cell.d));
        }
        return cell.d != 0.0 ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
    case XLS_RECORD_FORMULA:
    case XLS_RECORD_FORMULA_ALT:
        if (cell.l == 0) {
            return formatNumeric(cell.d, cell.xf, wb, customFormats);
        }
        if (cell.str && std::strcmp(cell.str, "bool") == 0) {
            return cell.d != 0.0 ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
        }
        if (cell.str && std::strcmp(cell.str, "error") == 0) {
            return excelErrorText(static_cast<int>(cell.d));
        }
        return cell.str ? QString::fromUtf8(cell.str) : QString();
    default:
        return cell.str ? QString::fromUtf8(cell.str) : QString();
    }
}

WorksheetPtr parseTargetWorksheet(xls::xlsWorkBook* wb,
                                  const QString& requestedSheet,
                                  QString* resolvedName,
                                  QString* error)
{
    const QVector<SheetEntry> sheets = collectWorksheets(wb);
    if (sheets.isEmpty()) {
        if (error) *error = i18n::tr("XLS 工作簿没有可用的工作表。");
        return WorksheetPtr(nullptr, &xls::xls_close_WS);
    }
    int targetIndex = -1;
    QString targetName;
    const QString trimmed = requestedSheet.trimmed();
    if (trimmed.isEmpty()) {
        targetIndex = sheets.first().index;
        targetName = sheets.first().name;
    } else {
        for (const SheetEntry& entry : sheets) {
            if (entry.name == trimmed) {
                targetIndex = entry.index;
                targetName = entry.name;
                break;
            }
        }
    }
    if (targetIndex < 0) {
        if (error) *error = i18n::tr("XLS 工作簿不包含工作表：") + trimmed;
        return WorksheetPtr(nullptr, &xls::xls_close_WS);
    }
    if (resolvedName) *resolvedName = targetName;

    WorksheetPtr ws(xls::xls_getWorkSheet(wb, targetIndex), &xls::xls_close_WS);
    if (!ws) {
        if (error) *error = i18n::tr("无法打开 XLS 工作表：") + targetName;
        return WorksheetPtr(nullptr, &xls::xls_close_WS);
    }

    const xls::xls_error_t rc = xls::xls_parseWorkSheet(ws.get());
    const quint64 gridCells = (static_cast<quint64>(ws->rows.lastrow) + 1ull)
        * (static_cast<quint64>(ws->rows.lastcol) + 1ull);
    if (rc != xls::LIBXLS_OK) {
        if (error) {
            if (rc == xls::LIBXLS_ERROR_MALLOC && gridCells > kMaxCells) {
                *error = i18n::tr("XLS 工作表超过 %1 个单元格读取上限：").arg(kMaxCells) + targetName;
            } else {
                *error = i18n::tr("无法解析 XLS 工作表：") + targetName;
            }
        }
        return WorksheetPtr(nullptr, &xls::xls_close_WS);
    }
    if (gridCells > kMaxCells) {
        if (error) *error = i18n::tr("XLS 工作表超过 %1 个单元格读取上限：").arg(kMaxCells) + targetName;
        return WorksheetPtr(nullptr, &xls::xls_close_WS);
    }
    return ws;
}

struct ParsedSheetGrid {
    QHash<int, QString> customFormats;
    QHash<quint64, QString> mergedFills;
    int firstRow0 = 0;
    int lastRow0 = -1;
    int firstCol0 = 0;
    int lastCol0 = -1;
    bool hasAny = false;
};

bool analyzeSheet(const xls::xlsWorkBook* wb,
                  xls::xlsWorkSheet* ws,
                  const xlsxcompare::ReadOptions& options,
                  const QString& sheetName,
                  xlsxcompare::CancelCallback shouldCancel,
                  ParsedSheetGrid* out,
                  QString* error)
{
    out->customFormats = loadCustomFormats(wb);
    const bool expand = options.mergeMode == xlsxcompare::MergeMode::ExpandFill;
    int minR = -1;
    int maxR = -1;
    int minC = -1;
    int maxC = -1;
    quint64 fillBudget = 0;

    if (!ws->rows.row) {
        return true;
    }

    for (xls::DWORD r = 0; r <= ws->rows.lastrow; ++r) {
        if ((r & 1023u) == 0 && shouldCancel && shouldCancel()) {
            if (error) *error = i18n::tr("XLS 工作表读取已取消：") + sheetName;
            return false;
        }
        xls::xlsRow* row = xls::xls_row(ws, static_cast<xls::WORD>(r));
        if (!row || !row->cells.cell) continue;
        for (xls::DWORD c = 0; c < row->cells.count; ++c) {
            const xls::xlsCell& cell = row->cells.cell[c];
            const QString val = formatCell(cell, wb, out->customFormats);
            if (expand && !val.isEmpty() && (cell.colspan > 1 || cell.rowspan > 1)) {
                const int rSpan = qMax<int>(1, cell.rowspan);
                const int cSpan = qMax<int>(1, cell.colspan);
                const int rEnd = qMin<int>(ws->rows.lastrow, static_cast<int>(r) + rSpan - 1);
                const int cEnd = qMin<int>(ws->rows.lastcol, static_cast<int>(c) + cSpan - 1);
                for (int mr = static_cast<int>(r); mr <= rEnd; ++mr) {
                    for (int mc = static_cast<int>(c); mc <= cEnd; ++mc) {
                        if (mr == static_cast<int>(r) && mc == static_cast<int>(c)) continue;
                        if (++fillBudget > kMaxCells) {
                            if (error) *error = i18n::tr("XLS 合并单元格展开超过 %1 个单元格上限：").arg(kMaxCells) + sheetName;
                            return false;
                        }
                        out->mergedFills.insert(cellKey(mr, mc), val);
                    }
                }
                if (minR < 0 || static_cast<int>(r) < minR) minR = static_cast<int>(r);
                if (rEnd > maxR) maxR = rEnd;
                if (minC < 0 || static_cast<int>(c) < minC) minC = static_cast<int>(c);
                if (cEnd > maxC) maxC = cEnd;
            } else if (!val.isEmpty()) {
                if (minR < 0 || static_cast<int>(r) < minR) minR = static_cast<int>(r);
                if (static_cast<int>(r) > maxR) maxR = static_cast<int>(r);
                if (minC < 0 || static_cast<int>(c) < minC) minC = static_cast<int>(c);
                if (static_cast<int>(c) > maxC) maxC = static_cast<int>(c);
            }
        }
    }

    if (minR >= 0 && minC >= 0) {
        out->hasAny = true;
        out->firstRow0 = minR;
        out->lastRow0 = maxR;
        out->firstCol0 = minC;
        out->lastCol0 = maxC;
    }
    return true;
}

QString resolvedCellValue(const xls::xlsWorkBook* wb,
                          xls::xlsWorkSheet* ws,
                          const ParsedSheetGrid& grid,
                          int row0,
                          int col0)
{
    const xls::xlsCell* cell = (row0 >= 0 && col0 >= 0
                                && row0 <= static_cast<int>(ws->rows.lastrow)
                                && col0 <= static_cast<int>(ws->rows.lastcol))
        ? xls::xls_cell(ws, static_cast<xls::WORD>(row0), static_cast<xls::WORD>(col0))
        : nullptr;
    if (cell) {
        const QString own = formatCell(*cell, wb, grid.customFormats);
        if (!own.isEmpty()) return own;
    }
    if (!grid.mergedFills.isEmpty()) {
        return grid.mergedFills.value(cellKey(row0, col0));
    }
    return QString();
}

} // namespace

bool isXlsPath(const QString& path)
{
    return QFileInfo(path).suffix().compare(QStringLiteral("xls"), Qt::CaseInsensitive) == 0;
}

QStringList sheetNames(const QString& path, QString* error)
{
    OpenedWorkbook book;
    if (!openWorkbook(path, &book, error)) {
        return {};
    }
    const QVector<SheetEntry> sheets = collectWorksheets(book.wb.get());
    QStringList names;
    names.reserve(sheets.size());
    for (const SheetEntry& entry : sheets) {
        names.append(entry.name);
    }
    if (names.isEmpty() && error && error->isEmpty()) {
        *error = i18n::tr("XLS 工作簿没有可用的工作表：") + path;
    }
    return names;
}

bool convertSheetToTsv(const QString& path,
                       const QString& sheetName,
                       const QString& tsvPath,
                       QString* error,
                       xlsxcompare::CancelCallback shouldCancel,
                       const xlsxcompare::ReadOptions& options)
{
    if (shouldCancel && shouldCancel()) {
        if (error) *error = i18n::tr("XLS 工作表读取已取消：") + sheetName;
        return false;
    }
    OpenedWorkbook book;
    if (!openWorkbook(path, &book, error)) {
        return false;
    }
    QString resolvedName;
    WorksheetPtr ws = parseTargetWorksheet(book.wb.get(), sheetName, &resolvedName, error);
    if (!ws) {
        return false;
    }
    ParsedSheetGrid grid;
    if (!analyzeSheet(book.wb.get(), ws.get(), options, resolvedName, shouldCancel, &grid, error)) {
        return false;
    }
    if (!grid.hasAny) {
        QString writeErr;
        const bool ok = atomicwriter::writeStream(
            tsvPath, [](QIODevice&, QString*) { return true; }, nullptr, &writeErr);
        if (!ok && error) *error = writeErr;
        return ok;
    }
    const quint64 spanCells = (static_cast<quint64>(grid.lastRow0 - grid.firstRow0) + 1ull)
        * (static_cast<quint64>(grid.lastCol0 - grid.firstCol0) + 1ull);
    if (spanCells > kMaxCells) {
        if (error) *error = i18n::tr("XLS 工作表超过 %1 个单元格读取上限：").arg(kMaxCells) + resolvedName;
        return false;
    }

    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        tsvPath,
        [&](QIODevice& output, QString* writerError) -> bool {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            for (int r = grid.firstRow0; r <= grid.lastRow0; ++r) {
                if (((r - grid.firstRow0) & 1023) == 0 && shouldCancel && shouldCancel()) {
                    if (writerError) *writerError = i18n::tr("XLS 工作表读取已取消：") + resolvedName;
                    return false;
                }
                for (int c = grid.firstCol0; c <= grid.lastCol0; ++c) {
                    if (c > grid.firstCol0) stream << QLatin1Char('\t');
                    const QString val = resolvedCellValue(book.wb.get(), ws.get(), grid, r, c);
                    if (!val.isEmpty()) stream << tsvField(val);
                }
                stream << QLatin1Char('\n');
                if (stream.status() != QTextStream::Ok) {
                    if (writerError) *writerError = i18n::tr("写入 XLS 工作表内容失败：") + resolvedName;
                    return false;
                }
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!ok && error) *error = writeErr;
    return ok;
}

bool sheetDimensionOrigin(const QString& path,
                          const QString& sheetName,
                          int* firstRow1Based,
                          int* firstCol1Based,
                          QString* error)
{
    OpenedWorkbook book;
    if (!openWorkbook(path, &book, error)) {
        return false;
    }
    QString resolvedName;
    WorksheetPtr ws = parseTargetWorksheet(book.wb.get(), sheetName, &resolvedName, error);
    if (!ws) {
        return false;
    }
    xlsxcompare::ReadOptions opts;
    opts.mergeMode = xlsxcompare::MergeMode::ExpandFill;
    ParsedSheetGrid grid;
    if (!analyzeSheet(book.wb.get(), ws.get(), opts, resolvedName, xlsxcompare::CancelCallback(), &grid, error)) {
        return false;
    }
    if (firstRow1Based) *firstRow1Based = grid.hasAny ? (grid.firstRow0 + 1) : 1;
    if (firstCol1Based) *firstCol1Based = grid.hasAny ? (grid.firstCol0 + 1) : 1;
    return true;
}

bool readCell(const QString& path,
              const QString& sheetName,
              int row1Based,
              int col1Based,
              QString* valueOut,
              QString* error,
              const xlsxcompare::ReadOptions& options)
{
    if (!valueOut || row1Based < 1 || col1Based < 1) {
        if (error) *error = i18n::tr("XLS 单元格读取参数无效。");
        return false;
    }
    OpenedWorkbook book;
    if (!openWorkbook(path, &book, error)) {
        return false;
    }
    QString resolvedName;
    WorksheetPtr ws = parseTargetWorksheet(book.wb.get(), sheetName, &resolvedName, error);
    if (!ws) {
        return false;
    }
    ParsedSheetGrid grid;
    if (!analyzeSheet(book.wb.get(), ws.get(), options, resolvedName, xlsxcompare::CancelCallback(), &grid, error)) {
        return false;
    }
    *valueOut = resolvedCellValue(book.wb.get(), ws.get(), grid, row1Based - 1, col1Based - 1);
    return true;
}

bool readRow(const QString& path,
             const QString& sheetName,
             int row1Based,
             int maxCols,
             QStringList* rowOut,
             QString* error,
             const xlsxcompare::ReadOptions& options)
{
    if (!rowOut || row1Based < 1) {
        if (error) *error = i18n::tr("XLS 行读取参数无效。");
        return false;
    }
    OpenedWorkbook book;
    if (!openWorkbook(path, &book, error)) {
        return false;
    }
    QString resolvedName;
    WorksheetPtr ws = parseTargetWorksheet(book.wb.get(), sheetName, &resolvedName, error);
    if (!ws) {
        return false;
    }
    ParsedSheetGrid grid;
    if (!analyzeSheet(book.wb.get(), ws.get(), options, resolvedName, xlsxcompare::CancelCallback(), &grid, error)) {
        return false;
    }
    rowOut->clear();
    if (!grid.hasAny) {
        return true;
    }
    const int firstCol = grid.firstCol0;
    const int lastCol = maxCols > 0 ? qMin(grid.lastCol0, firstCol + maxCols - 1) : grid.lastCol0;
    for (int col = firstCol; col <= lastCol; ++col) {
        rowOut->append(resolvedCellValue(book.wb.get(), ws.get(), grid, row1Based - 1, col));
    }
    return true;
}

} // namespace xlscompare
