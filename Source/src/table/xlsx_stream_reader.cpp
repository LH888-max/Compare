#include "xlsx_stream_reader.h"
#include "xlsx_number_format.h"
#include "atomicdocumentwriter.h"

#include "third_party/qxlsx/header/xlsxzipreader_p.h"

#include <QDate>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QStringConverter>
#include <QTextStream>
#include <QTime>
#include <QVector>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>
#include <limits>

namespace xlsxstream {
namespace {

QString text(const char* value) { return QString::fromUtf8(value); }
QString packageError(const QString& path) { return text("无法读取 XLSX 工作簿：") + path; }
QString packageOverflowError(const QString& path)
{
    return text("XLSX 工作簿解压体积超过安全上限（疑似畸形或解压炸弹）：") + path;
}

bool validatePackageFile(const QString& path, QString* error)
{
    const QFileInfo info(path);
    if (!info.isFile()) { if (error) *error = text("XLSX 文件不存在：") + path; return false; }
    if (static_cast<quint64>(info.size()) > xlsxcompare::kMaxPackageBytes) {
        if (error) *error = text("XLSX 文件超过读取上限：") + path;
        return false;
    }
    return true;
}

QString normalizeZipPath(const QString& target, const QString& baseDir)
{
    QString raw = target;
    raw.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (raw.startsWith(QLatin1Char('/'))) raw.remove(0, 1);
    else if (!baseDir.isEmpty() && !raw.startsWith(baseDir)) raw = baseDir + raw;
    QStringList stack;
    const QStringList parts = raw.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        if (part == QLatin1String(".")) continue;
        if (part == QLatin1String("..")) { if (!stack.isEmpty()) stack.removeLast(); }
        else stack.append(part);
    }
    return stack.join(QLatin1Char('/'));
}

QByteArray readZipEntry(const QXlsx::ZipReader& zip, const QString& path)
{
    QByteArray data = zip.fileData(path);
    if (!data.isEmpty()) return data;
    for (const QString& entry : zip.filePaths()) {
        if (QString::compare(entry, path, Qt::CaseInsensitive) == 0) return zip.fileData(entry);
    }
    return QByteArray();
}

struct SheetEntry { QString name; QString xmlPath; };
struct WorkbookMeta { QVector<SheetEntry> sheets; bool isDate1904 = false; };

bool loadWorkbookMeta(const QXlsx::ZipReader& zip,
                      const QString& xlsxPath,
                      WorkbookMeta* out,
                      QString* error)
{
    if (!zip.exists() || !zip.isSafe()) {
        if (error) *error = zip.overflowed() ? packageOverflowError(xlsxPath) : packageError(xlsxPath);
        return false;
    }
    const QByteArray wbXml = readZipEntry(zip, QStringLiteral("xl/workbook.xml"));
    if (!zip.isSafe() || zip.overflowed()) {
        if (error) *error = packageOverflowError(xlsxPath);
        return false;
    }
    if (wbXml.isEmpty()) {
        if (error) *error = packageError(xlsxPath);
        return false;
    }
    QHash<QString, QString> relTargets;
    QHash<QString, QString> relTypes;
    const QByteArray relsXml = readZipEntry(zip, QStringLiteral("xl/_rels/workbook.xml.rels"));
    if (!zip.isSafe() || zip.overflowed()) {
        if (error) *error = packageOverflowError(xlsxPath);
        return false;
    }
    if (!relsXml.isEmpty()) {
        QXmlStreamReader relRd(relsXml);
        while (!relRd.atEnd()) {
            if (relRd.readNext() == QXmlStreamReader::StartElement
                && relRd.name() == QLatin1String("Relationship")) {
                const auto attrs = relRd.attributes();
                const QString id = attrs.value(QLatin1String("Id")).toString();
                const QString target = attrs.value(QLatin1String("Target")).toString();
                if (!id.isEmpty() && !target.isEmpty()) {
                    relTargets.insert(id, normalizeZipPath(target, QStringLiteral("xl/")));
                    relTypes.insert(id, attrs.value(QLatin1String("Type")).toString());
                }
            }
        }
    }

    QXmlStreamReader wbRd(wbXml);
    while (!wbRd.atEnd()) {
        if (wbRd.readNext() != QXmlStreamReader::StartElement) continue;
        const auto name = wbRd.name();
        if (name == QLatin1String("workbookPr")) {
            const auto d1904 = wbRd.attributes().value(QLatin1String("date1904"));
            if (d1904 == QLatin1String("1") || d1904.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0) {
                out->isDate1904 = true;
            }
        } else if (name == QLatin1String("sheet")) {
            const auto attrs = wbRd.attributes();
            const QString sheetName = attrs.value(QLatin1String("name")).toString();
            QString relId = attrs.value(
                QLatin1String("http://schemas.openxmlformats.org/officeDocument/2006/relationships"),
                QLatin1String("id")).toString();
            if (relId.isEmpty()) {
                for (const auto& attr : attrs) {
                    if (attr.name() == QLatin1String("id")) {
                        relId = attr.value().toString();
                        break;
                    }
                }
            }
            const QString target = relTargets.value(relId);
            const QString relType = relTypes.value(relId);
            const bool isWorksheet = relType.isEmpty()
                || relType.endsWith(QStringLiteral("/worksheet"), Qt::CaseInsensitive);
            if (!sheetName.isEmpty() && isWorksheet && !target.isEmpty()) {
                out->sheets.append({sheetName, target});
            }
        }
    }
    if (wbRd.hasError()) {
        if (error) *error = packageError(xlsxPath);
        return false;
    }
    return true;
}

enum class DateKind { NotDate, Calendar, Clock, Elapsed };

bool isBuiltinDateId(int id)
{
    return (id >= 14 && id <= 22)
        || (id >= 27 && id <= 36)
        || (id >= 45 && id <= 47)
        || (id >= 50 && id <= 58)
        || (id >= 71 && id <= 81);
}

DateKind classifyFormat(int numFmtId, const QString& rawCode)
{
    if (rawCode.isEmpty()) {
        if (!isBuiltinDateId(numFmtId)) return DateKind::NotDate;
        if (numFmtId == 46) return DateKind::Elapsed;
        if ((numFmtId >= 18 && numFmtId <= 21)
            || numFmtId == 32 || numFmtId == 33 || numFmtId == 45 || numFmtId == 47) {
            return DateKind::Clock;
        }
        const QLocale locale;
        if (locale.language() == QLocale::Chinese
            && (numFmtId == 34 || numFmtId == 35 || numFmtId == 55 || numFmtId == 56
                || (locale.territory() == QLocale::Taiwan && (numFmtId == 52 || numFmtId == 53)))) {
            return DateKind::Clock;
        }
        return DateKind::Calendar;
    }
    QString code = rawCode.toLower();
    static const QRegularExpression literals(
        QStringLiteral(R"re("[^"]*"|\\.|[_*].|\[(?!h+\]|m+\]|s+\])[^\]]*\])re"));
    code.remove(literals);
    code = code.section(QLatin1Char(';'), 0, 0);
    if (code.contains(QLatin1String("[h")) || code.contains(QLatin1String("[m"))
        || code.contains(QLatin1String("[s"))) {
        return DateKind::Elapsed;
    }
    const bool hasDateToken = code.contains(QLatin1Char('y')) || code.contains(QLatin1Char('d'))
        || code.contains(QStringLiteral("年")) || code.contains(QStringLiteral("月"))
        || code.contains(QStringLiteral("日"));
    const bool hasTimeToken = code.contains(QLatin1Char('h')) || code.contains(QLatin1Char('s'))
        || code.contains(QStringLiteral("am/pm")) || code.contains(QStringLiteral("a/p"))
        || code.contains(QStringLiteral("时")) || code.contains(QStringLiteral("分"))
        || code.contains(QStringLiteral("秒"));
    if (!hasDateToken && !hasTimeToken) {
        return DateKind::NotDate;
    }
    if (!hasDateToken && hasTimeToken) {
        return DateKind::Clock;
    }
    return DateKind::Calendar;
}

struct StyleFormat {
    DateKind kind = DateKind::NotDate;
    QString code;
};

QVector<StyleFormat> loadStyleFormats(const QXlsx::ZipReader& zip)
{
    QVector<StyleFormat> kinds;
    const QByteArray xml = readZipEntry(zip, QStringLiteral("xl/styles.xml"));
    if (xml.isEmpty()) return kinds;
    QHash<int, QString> customFormats;
    QXmlStreamReader rd(xml);
    bool inCellXfs = false;
    while (!rd.atEnd()) {
        const auto tok = rd.readNext();
        if (tok == QXmlStreamReader::StartElement) {
            const auto name = rd.name();
            if (name == QLatin1String("numFmt")) {
                const auto attrs = rd.attributes();
                customFormats.insert(attrs.value(QLatin1String("numFmtId")).toInt(),
                                     attrs.value(QLatin1String("formatCode")).toString());
            } else if (name == QLatin1String("cellXfs")) {
                inCellXfs = true;
            } else if (inCellXfs && name == QLatin1String("xf")) {
                const int id = rd.attributes().value(QLatin1String("numFmtId")).toInt();
                const bool custom = customFormats.contains(id);
                kinds.append({classifyFormat(id, customFormats.value(id)),
                              custom ? customFormats.value(id) : xlsxnum::builtinCode(id)});
            }
        } else if (tok == QXmlStreamReader::EndElement && rd.name() == QLatin1String("cellXfs")) {
            inCellXfs = false;
        }
    }
    return kinds;
}

QStringList loadSharedStrings(const QXlsx::ZipReader& zip)
{
    QStringList out;
    const QByteArray xml = readZipEntry(zip, QStringLiteral("xl/sharedStrings.xml"));
    if (xml.isEmpty()) return out;
    QXmlStreamReader rd(xml);
    bool inSi = false;
    int rPhDepth = 0;
    QString acc;
    while (!rd.atEnd()) {
        const auto tok = rd.readNext();
        if (tok == QXmlStreamReader::StartElement) {
            const auto name = rd.name();
            if (name == QLatin1String("si")) {
                inSi = true;
                rPhDepth = 0;
                acc.clear();
            } else if (inSi && name == QLatin1String("rPh")) {
                ++rPhDepth;
            } else if (inSi && rPhDepth == 0 && name == QLatin1String("t")) {
                acc += rd.readElementText(QXmlStreamReader::IncludeChildElements);
            }
        } else if (tok == QXmlStreamReader::EndElement) {
            const auto name = rd.name();
            if (name == QLatin1String("rPh") && rPhDepth > 0) {
                --rPhDepth;
            } else if (name == QLatin1String("si")) {
                inSi = false;
                out.append(acc);
            }
        }
    }
    return out;
}

bool parseCellRef(QStringView ref, int* rowOut, int* colOut)
{
    int col = 0;
    int pos = 0;
    while (pos < ref.size()) {
        const ushort uc = ref.at(pos).unicode();
        if (uc >= 'A' && uc <= 'Z') {
            col = col * 26 + (uc - 'A' + 1);
            if (col > 16384) return false;
            ++pos;
        } else if (uc >= 'a' && uc <= 'z') {
            col = col * 26 + (uc - 'a' + 1);
            if (col > 16384) return false;
            ++pos;
        } else {
            break;
        }
    }
    if (col <= 0 || pos >= ref.size()) return false;
    bool ok = false;
    const int row = ref.mid(pos).toInt(&ok);
    if (!ok || row <= 0 || row > 1048576) return false;
    *rowOut = row;
    *colOut = col;
    return true;
}

struct MergedRange {
    int firstRow = 0;
    int firstCol = 0;
    int lastRow = 0;
    int lastCol = 0;
};

bool parseMergedRange(QStringView ref, MergedRange* out)
{
    const qsizetype colon = ref.indexOf(QLatin1Char(':'));
    if (colon < 0) {
        int r = 0, c = 0;
        if (!parseCellRef(ref, &r, &c)) return false;
        *out = {r, c, r, c};
        return true;
    }
    int r1 = 0, c1 = 0, r2 = 0, c2 = 0;
    if (!parseCellRef(ref.left(colon), &r1, &c1)
        || !parseCellRef(ref.mid(colon + 1), &r2, &c2)) {
        return false;
    }
    *out = {qMin(r1, r2), qMin(c1, c2), qMax(r1, r2), qMax(c1, c2)};
    return true;
}

quint64 cellKey(int row, int col)
{
    return (static_cast<quint64>(static_cast<quint32>(row)) << 32)
        | static_cast<quint64>(static_cast<quint32>(col));
}

QString formatNumberOrDate(const QString& raw, DateKind dateKind, bool macEpoch)
{
    bool ok = false;
    const double number = QLocale::c().toDouble(raw, &ok);
    if (!ok || !std::isfinite(number)) return raw;
    if (dateKind == DateKind::Calendar || dateKind == DateKind::Clock) {
        if (number >= 0.0 && number < 2958466.0) {
            constexpr int dayMs = 86400000;
            const qint64 ms = qRound64(number * dayMs);
            const QTime time = QTime::fromMSecsSinceStartOfDay(static_cast<int>(ms % dayMs));
            if (dateKind == DateKind::Clock) {
                return time.toString(Qt::ISODateWithMs);
            }
            const qint64 days = ms / dayMs;
            const QString date = (!macEpoch && days == 60)
                ? QStringLiteral("1900-02-29")
                : (macEpoch ? QDate(1904, 1, 1).addDays(days)
                            : QDate(1899, 12, 31).addDays(days - (days > 60)))
                      .toString(Qt::ISODate);
            if (!date.isEmpty()) {
                return time == QTime(0, 0)
                    ? date
                    : date + QLatin1Char('T') + time.toString(Qt::ISODateWithMs);
            }
        }
    }
    return QLocale::c().toString(number, 'g', 15);
}

QString tsvField(const QString& value)
{
    const bool quoted = value.contains(QLatin1Char('\t'))
        || value.contains(QLatin1Char('\r'))
        || value.contains(QLatin1Char('\n'))
        || value.contains(QLatin1Char('"'))
        || value.startsWith(QLatin1Char('"'));
    if (!quoted) return value;
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

struct SheetScanSummary {
    int minRow = (std::numeric_limits<int>::max)();
    int maxRow = 0;
    int minCol = (std::numeric_limits<int>::max)();
    int maxCol = 0;
    QVector<MergedRange> mergedRanges;
    QHash<int, QString> sharedFormulas;
    bool hasAnyCell = false;
};

bool scanSheetXml(const QByteArray& sheetXml,
                  const QString& sheetName,
                  xlsxcompare::CancelCallback shouldCancel,
                  SheetScanSummary* out,
                  QString* error)
{
    QXmlStreamReader rd(sheetXml);
    bool inSheetData = false;
    bool inCell = false;
    int curRow = 0;
    int curCol = 0;
    int cellRow = 0;
    int cellCol = 0;
    bool cellHasContent = false;
    int rowChecks = 0;
    int anyMinRow = (std::numeric_limits<int>::max)();
    int anyMaxRow = 0;
    int anyMinCol = (std::numeric_limits<int>::max)();
    int anyMaxCol = 0;

    while (!rd.atEnd()) {
        const auto tok = rd.readNext();
        if (tok == QXmlStreamReader::StartElement) {
            const auto name = rd.name();
            if (name == QLatin1String("sheetData")) {
                inSheetData = true;
            } else if (inSheetData && name == QLatin1String("row")) {
                if ((++rowChecks & 4095) == 0 && shouldCancel && shouldCancel()) {
                    if (error) *error = text("XLSX 工作表读取已取消：") + sheetName;
                    return false;
                }
                const auto rAttr = rd.attributes().value(QLatin1String("r"));
                curRow = rAttr.isEmpty() ? (curRow + 1) : rAttr.toInt();
                curCol = 0;
            } else if (inSheetData && name == QLatin1String("c")) {
                inCell = true;
                cellHasContent = false;
                const auto rAttr = rd.attributes().value(QLatin1String("r"));
                if (!rAttr.isEmpty() && parseCellRef(rAttr, &cellRow, &cellCol)) {
                    curRow = cellRow;
                    curCol = cellCol;
                } else {
                    cellRow = curRow;
                    cellCol = ++curCol;
                }
                if (cellRow > 0 && cellCol > 0) {
                    anyMinRow = qMin(anyMinRow, cellRow);
                    anyMaxRow = qMax(anyMaxRow, cellRow);
                    anyMinCol = qMin(anyMinCol, cellCol);
                    anyMaxCol = qMax(anyMaxCol, cellCol);
                }
            } else if (inCell && name == QLatin1String("v")) {
                if (!rd.readElementText(QXmlStreamReader::IncludeChildElements).isEmpty()) {
                    cellHasContent = true;
                }
            } else if (inCell && name == QLatin1String("f")) {
                const auto attrs = rd.attributes();
                const bool isShared = attrs.value(QLatin1String("t")) == QLatin1String("shared");
                const int si = isShared ? attrs.value(QLatin1String("si")).toInt() : -1;
                const QString formula = rd.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
                if (isShared && si >= 0 && !formula.isEmpty()) {
                    out->sharedFormulas.insert(si, formula);
                }
                if (!formula.isEmpty() || isShared) {
                    cellHasContent = true;
                }
            } else if (inCell && name == QLatin1String("is")) {
                cellHasContent = true;
                rd.skipCurrentElement();
            } else if (!inSheetData && name == QLatin1String("mergeCell")) {
                MergedRange mr;
                if (parseMergedRange(rd.attributes().value(QLatin1String("ref")), &mr)) {
                    out->mergedRanges.append(mr);
                    out->minRow = qMin(out->minRow, mr.firstRow);
                    out->maxRow = qMax(out->maxRow, mr.lastRow);
                    out->minCol = qMin(out->minCol, mr.firstCol);
                    out->maxCol = qMax(out->maxCol, mr.lastCol);
                    out->hasAnyCell = true;
                }
            }
        } else if (tok == QXmlStreamReader::EndElement) {
            const auto name = rd.name();
            if (name == QLatin1String("sheetData")) {
                inSheetData = false;
            } else if (inCell && name == QLatin1String("c")) {
                inCell = false;
                if (cellHasContent && cellRow > 0 && cellCol > 0) {
                    out->minRow = qMin(out->minRow, cellRow);
                    out->maxRow = qMax(out->maxRow, cellRow);
                    out->minCol = qMin(out->minCol, cellCol);
                    out->maxCol = qMax(out->maxCol, cellCol);
                    out->hasAnyCell = true;
                }
            }
        }
    }
    if (!out->hasAnyCell && anyMaxRow > 0 && anyMaxCol > 0) {
        out->minRow = anyMinRow;
        out->maxRow = anyMaxRow;
        out->minCol = anyMinCol;
        out->maxCol = anyMaxCol;
        out->hasAnyCell = true;
    }
    return !rd.hasError();
}

QString resolveSheetXmlPath(const WorkbookMeta& meta, const QString& sheetName)
{
    const QString target = sheetName.trimmed();
    if (target.isEmpty()) {
        return meta.sheets.isEmpty() ? QString() : meta.sheets.first().xmlPath;
    }
    for (const SheetEntry& s : meta.sheets) {
        if (s.name == target) return s.xmlPath;
    }
    return QString();
}

bool openSheetXml(const QString& xlsxPath,
                  const QString& sheetName,
                  QXlsx::ZipReader* zip,
                  WorkbookMeta* meta,
                  QByteArray* sheetXmlOut,
                  QString* error)
{
    if (!validatePackageFile(xlsxPath, error)) return false;
    if (!loadWorkbookMeta(*zip, xlsxPath, meta, error)) return false;
    const QString xmlPath = resolveSheetXmlPath(*meta, sheetName);
    if (xmlPath.isEmpty()) {
        if (error) *error = text("XLSX 工作表不存在：") + sheetName;
        return false;
    }
    *sheetXmlOut = readZipEntry(*zip, xmlPath);
    if (!zip->isSafe() || zip->overflowed()) {
        sheetXmlOut->clear();
        if (error) *error = packageOverflowError(xlsxPath);
        return false;
    }
    if (sheetXmlOut->isEmpty()) {
        if (error) *error = text("无法打开 XLSX 工作表：") + sheetName;
        return false;
    }
    return true;
}

} // namespace

QStringList sheetNamesFast(const QString& xlsxPath, QString* error)
{
    if (!validatePackageFile(xlsxPath, error)) return {};
    QXlsx::ZipReader zip(xlsxPath);
    WorkbookMeta meta;
    if (!loadWorkbookMeta(zip, xlsxPath, &meta, error)) return {};
    QStringList names;
    names.reserve(meta.sheets.size());
    for (const SheetEntry& s : meta.sheets) names.append(s.name);
    return names;
}

bool sheetOriginStreaming(const QString& xlsxPath,
                          const QString& sheetName,
                          int* firstRow1Based,
                          int* firstCol1Based,
                          QString* error)
{
    QXlsx::ZipReader zip(xlsxPath);
    WorkbookMeta meta;
    QByteArray sheetXml;
    if (!openSheetXml(xlsxPath, sheetName, &zip, &meta, &sheetXml, error)) return false;
    SheetScanSummary scan;
    if (!scanSheetXml(sheetXml, sheetName, xlsxcompare::CancelCallback(), &scan, error)) return false;
    if (firstRow1Based) *firstRow1Based = scan.hasAnyCell ? scan.minRow : 1;
    if (firstCol1Based) *firstCol1Based = scan.hasAnyCell ? scan.minCol : 1;
    return true;
}

bool convertSheetStreaming(const QString& xlsxPath,
                           const QString& sheetName,
                           const QString& tsvPath,
                           QString* error,
                           xlsxcompare::CancelCallback shouldCancel,
                           const xlsxcompare::ReadOptions& options)
{
    if (shouldCancel && shouldCancel()) {
        if (error) *error = text("XLSX 工作表读取已取消：") + sheetName;
        return false;
    }
    QXlsx::ZipReader zip(xlsxPath);
    WorkbookMeta meta;
    QByteArray sheetXml;
    if (!openSheetXml(xlsxPath, sheetName, &zip, &meta, &sheetXml, error)) return false;

    SheetScanSummary scan;
    if (!scanSheetXml(sheetXml, sheetName, shouldCancel, &scan, error)) {
        if (error && error->isEmpty()) {
            *error = text("解析 XLSX 工作表失败：") + sheetName;
        }
        return false;
    }

    const int firstRow = scan.hasAnyCell ? scan.minRow : 1;
    const int lastRow = scan.hasAnyCell ? scan.maxRow : 0;
    const int firstCol = scan.hasAnyCell ? scan.minCol : 1;
    const int lastCol = scan.hasAnyCell ? scan.maxCol : 0;
    const quint64 cellCount = scan.hasAnyCell
        ? (static_cast<quint64>(lastRow - firstRow) + 1ull)
              * (static_cast<quint64>(lastCol - firstCol) + 1ull)
        : 0ull;
    if (cellCount > xlsxcompare::kMaxCells) {
        if (error) {
            *error = text("XLSX 工作表超过 %1 个单元格读取上限：")
                         .arg(xlsxcompare::kMaxCells) + sheetName;
        }
        return false;
    }

    const QVector<StyleFormat> styleFormats = loadStyleFormats(zip);
    if (!zip.isSafe() || zip.overflowed()) {
        if (error) *error = packageOverflowError(xlsxPath);
        return false;
    }
    const QStringList sharedStrings = loadSharedStrings(zip);
    if (!zip.isSafe() || zip.overflowed()) {
        if (error) *error = packageOverflowError(xlsxPath);
        return false;
    }

    QHash<quint64, QVector<MergedRange>> anchorMerged;
    if (options.mergeMode == xlsxcompare::MergeMode::ExpandFill) {
        for (const MergedRange& mr : scan.mergedRanges) {
            anchorMerged[cellKey(mr.firstRow, mr.firstCol)].append(mr);
        }
    }

    QHash<quint64, QString> mergedFill;
    quint64 expandedCells = 0;

    QString writeError;
    const bool ok = atomicwriter::writeStream(
        tsvPath,
        [&](QIODevice& output, QString* writerError) -> bool {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            if (!scan.hasAnyCell) {
                stream.flush();
                return stream.status() == QTextStream::Ok;
            }

            auto emitRow = [&](int rowIdx, const QHash<int, QString>& rowCells) -> bool {
                if (shouldCancel && shouldCancel()) {
                    if (writerError) *writerError = text("XLSX 工作表读取已取消：") + sheetName;
                    return false;
                }
                for (int col = firstCol; col <= lastCol; ++col) {
                    if (col > firstCol) stream << QLatin1Char('\t');
                    QString val = rowCells.value(col);
                    if (val.isEmpty() && !mergedFill.isEmpty()) {
                        val = mergedFill.take(cellKey(rowIdx, col));
                    } else if (!mergedFill.isEmpty()) {
                        mergedFill.remove(cellKey(rowIdx, col));
                    }
                    if (!val.isEmpty()) stream << tsvField(val);
                }
                stream << QLatin1Char('\n');
                return stream.status() == QTextStream::Ok;
            };

            QXmlStreamReader rd(sheetXml);
            bool inSheetData = false;
            bool inRow = false;
            bool inCell = false;
            bool inInline = false;
            int rPhDepth = 0;
            int curRow = 0;
            int curCol = 0;
            int cellRow = 0;
            int cellCol = 0;
            int cellStyle = -1;
            QString cellType;
            QString vText;
            QString fText;
            bool hasFormula = false;
            int nextEmitRow = firstRow;
            QHash<int, QString> rowCells;
            const QHash<int, QString> emptyRow;

            while (!rd.atEnd()) {
                const auto tok = rd.readNext();
                if (tok == QXmlStreamReader::StartElement) {
                    const auto name = rd.name();
                    if (name == QLatin1String("sheetData")) {
                        inSheetData = true;
                    } else if (inSheetData && name == QLatin1String("row")) {
                        inRow = true;
                        rowCells.clear();
                        const auto rAttr = rd.attributes().value(QLatin1String("r"));
                        curRow = rAttr.isEmpty() ? (curRow + 1) : rAttr.toInt();
                        curCol = 0;
                    } else if (inRow && name == QLatin1String("c")) {
                        inCell = true;
                        inInline = false;
                        rPhDepth = 0;
                        vText.clear();
                        fText.clear();
                        hasFormula = false;
                        const auto attrs = rd.attributes();
                        const auto rAttr = attrs.value(QLatin1String("r"));
                        if (!rAttr.isEmpty() && parseCellRef(rAttr, &cellRow, &cellCol)) {
                            curRow = cellRow;
                            curCol = cellCol;
                        } else {
                            cellRow = curRow;
                            cellCol = ++curCol;
                        }
                        cellType = attrs.value(QLatin1String("t")).toString();
                        const auto sAttr = attrs.value(QLatin1String("s"));
                        cellStyle = sAttr.isEmpty() ? -1 : sAttr.toInt();
                    } else if (inCell && name == QLatin1String("v")) {
                        vText = rd.readElementText(QXmlStreamReader::IncludeChildElements);
                    } else if (inCell && name == QLatin1String("f")) {
                        hasFormula = true;
                        const auto attrs = rd.attributes();
                        const bool isShared = attrs.value(QLatin1String("t")) == QLatin1String("shared");
                        const int si = isShared ? attrs.value(QLatin1String("si")).toInt() : -1;
                        QString rawF = rd.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
                        if (rawF.isEmpty() && isShared && si >= 0) {
                            rawF = scan.sharedFormulas.value(si);
                        }
                        if (!rawF.isEmpty()) {
                            fText = rawF.startsWith(QLatin1Char('=')) ? rawF : (QLatin1Char('=') + rawF);
                        }
                    } else if (inCell && name == QLatin1String("is")) {
                        inInline = true;
                        rPhDepth = 0;
                    } else if (inInline && name == QLatin1String("rPh")) {
                        ++rPhDepth;
                    } else if (inInline && rPhDepth == 0 && name == QLatin1String("t")) {
                        vText += rd.readElementText(QXmlStreamReader::IncludeChildElements);
                    }
                } else if (tok == QXmlStreamReader::EndElement) {
                    const auto name = rd.name();
                    if (inInline && name == QLatin1String("rPh") && rPhDepth > 0) {
                        --rPhDepth;
                    } else if (inInline && name == QLatin1String("is")) {
                        inInline = false;
                    } else if (inCell && name == QLatin1String("c")) {
                        inCell = false;
                        QString cached;
                        if (cellType == QLatin1String("s")) {
                            bool idxOk = false;
                            const int idx = vText.toInt(&idxOk);
                            cached = (idxOk && idx >= 0 && idx < sharedStrings.size())
                                ? sharedStrings.at(idx) : vText;
                        } else if (cellType == QLatin1String("inlineStr")
                                   || cellType == QLatin1String("str")
                                   || cellType == QLatin1String("e")
                                   || cellType == QLatin1String("d")) {
                            cached = vText;
                        } else if (cellType == QLatin1String("b")) {
                            cached = (vText == QLatin1String("1")
                                      || vText.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0)
                                ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
                        } else if (!vText.isEmpty()) {
                            const StyleFormat sf = (cellStyle >= 0 && cellStyle < styleFormats.size())
                                ? styleFormats.at(cellStyle) : StyleFormat();
                            if (sf.kind == DateKind::Calendar || sf.kind == DateKind::Clock) {
                                cached = formatNumberOrDate(vText, sf.kind, meta.isDate1904);
                            } else {
                                cached = xlsxnum::formatNumber(vText, sf.code);
                            }
                        }
                        QString finalVal = cached;
                        if (hasFormula) {
                            if (options.formulaMode == xlsxcompare::FormulaMode::FormulaText) {
                                finalVal = !fText.isEmpty() ? fText : cached;
                            } else {
                                finalVal = !cached.isEmpty() ? cached : fText;
                            }
                        }
                        if (!finalVal.isEmpty() && cellCol >= firstCol && cellCol <= lastCol) {
                            rowCells.insert(cellCol, finalVal);
                            const auto mIt = anchorMerged.constFind(cellKey(cellRow, cellCol));
                            if (mIt != anchorMerged.constEnd()) {
                                for (const MergedRange& mr : mIt.value()) {
                                    const int r1 = qMax(firstRow, mr.firstRow);
                                    const int r2 = qMin(lastRow, mr.lastRow);
                                    const int c1 = qMax(firstCol, mr.firstCol);
                                    const int c2 = qMin(lastCol, mr.lastCol);
                                    for (int r = r1; r <= r2; ++r) {
                                        for (int c = c1; c <= c2; ++c) {
                                            if (r == mr.firstRow && c == mr.firstCol) continue;
                                            if (++expandedCells > xlsxcompare::kMaxCells) {
                                                if (writerError) *writerError = text("XLSX 合并单元格展开超过上限：") + sheetName;
                                                return false;
                                            }
                                            mergedFill.insert(cellKey(r, c), finalVal);
                                        }
                                    }
                                }
                            }
                        }
                    } else if (inRow && name == QLatin1String("row")) {
                        inRow = false;
                        if (curRow >= nextEmitRow && curRow <= lastRow) {
                            while (nextEmitRow < curRow) {
                                if (!emitRow(nextEmitRow++, emptyRow)) return false;
                            }
                            if (!emitRow(curRow, rowCells)) return false;
                            nextEmitRow = curRow + 1;
                        }
                    } else if (name == QLatin1String("sheetData")) {
                        break;
                    }
                }
            }
            while (nextEmitRow <= lastRow) {
                if (!emitRow(nextEmitRow, emptyRow)) return false;
                ++nextEmitRow;
            }
            stream.flush();
            if (stream.status() != QTextStream::Ok) {
                if (writerError) *writerError = text("无法提交 XLSX 转换临时文件：") + tsvPath;
                return false;
            }
            return true;
        },
        nullptr,
        &writeError);

    if (!ok) {
        if (error) {
            *error = writeError.isEmpty() ? text("无法写入 XLSX 转换临时文件：") + tsvPath : writeError;
        }
        return false;
    }
    return true;
}

} // namespace xlsxstream
