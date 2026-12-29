#include "ods_table_adapter.h"

#include "atomicdocumentwriter.h"
#include "third_party/qxlsx/header/xlsxzipreader_p.h"
#include "i18n.h"

#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QStringConverter>
#include <QTextStream>
#include <QTime>
#include <QXmlStreamReader>

#include <functional>

namespace odscompare {
namespace {

constexpr quint64 kMaxContentBytes = 256ull * 1024ull * 1024ull;
constexpr int kMaxRows = 1048576;
constexpr int kMaxColumns = 16384;


QString tableAttr(const QXmlStreamAttributes& attrs, const char* local)
{
    return attrs.value(QStringLiteral("urn:oasis:names:tc:opendocument:xmlns:table:1.0"),
                       QLatin1String(local)).toString();
}

QString officeAttr(const QXmlStreamAttributes& attrs, const char* local)
{
    return attrs.value(QStringLiteral("urn:oasis:names:tc:opendocument:xmlns:office:1.0"),
                       QLatin1String(local)).toString();
}

QString textAttr(const QXmlStreamAttributes& attrs, const char* local)
{
    return attrs.value(QStringLiteral("urn:oasis:names:tc:opendocument:xmlns:text:1.0"),
                       QLatin1String(local)).toString();
}

bool readContent(const QString& path, QByteArray* content, QString* error)
{
    const QFileInfo info(path);
    if (!info.isFile()) {
        if (error) *error = i18n::tr("ODS 文件不存在：") + path;
        return false;
    }
    if (static_cast<quint64>(info.size()) > xlsxcompare::kMaxPackageBytes) {
        if (error) *error = i18n::tr("ODS 文件超过读取上限：") + path;
        return false;
    }
    QXlsx::ZipReader zip(path);
    zip.setMaxPartBytes(kMaxContentBytes);
    zip.setMaxTotalBytes(kMaxContentBytes);
    QString entry;
    for (const QString& name : zip.filePaths()) {
        if (name.compare(QStringLiteral("content.xml"), Qt::CaseInsensitive) == 0) {
            entry = name;
            break;
        }
    }
    if (!zip.exists() || !zip.isSafe() || entry.isEmpty()) {
        if (error) {
            *error = zip.overflowed()
                ? (i18n::tr("ODS 工作簿解压体积超过安全上限（疑似畸形或解压炸弹）：") + path)
                : (i18n::tr("无法读取 ODS 工作簿：") + path);
        }
        return false;
    }
    *content = zip.fileData(entry, kMaxContentBytes);
    if (!zip.isSafe() || zip.overflowed()) {
        content->clear();
        if (error) *error = i18n::tr("ODS 工作簿解压体积超过安全上限（疑似畸形或解压炸弹）：") + path;
        return false;
    }
    if (content->isEmpty() || static_cast<quint64>(content->size()) > kMaxContentBytes) {
        if (error) *error = i18n::tr("无法读取 ODS 工作簿：") + path;
        return false;
    }
    return true;
}

bool validSheetName(const QString& path, const QXmlStreamReader& reader, QString* error)
{
    if (reader.hasError()) {
        if (error) *error = i18n::tr("无法读取 ODS 工作簿：") + path;
        return false;
    }
    return true;
}

QString durationText(const QString& source)
{
    static const QRegularExpression pattern(QStringLiteral("^PT(?:(\\d+)H)?(?:(\\d+)M)?(?:(\\d+(?:\\.\\d+)?)S)?$"));
    const QRegularExpressionMatch match = pattern.match(source);
    if (!match.hasMatch()) {
        return source;
    }
    qint64 hour = match.captured(1).toLongLong();
    qint64 minute = match.captured(2).toLongLong();
    const double seconds = match.captured(3).toDouble();
    const qint64 whole = static_cast<qint64>(seconds);
    qint64 msec = qRound((seconds - whole) * 1000.0);
    qint64 totalSeconds = hour * 3600 + minute * 60 + whole;
    if (msec >= 1000) {
        totalSeconds += msec / 1000;
        msec %= 1000;
    }
    const qint64 displayHour = totalSeconds / 3600;
    const qint64 displayMinute = (totalSeconds % 3600) / 60;
    const qint64 displaySecond = totalSeconds % 60;
    return QStringLiteral("%1:%2:%3.%4")
        .arg(displayHour, 2, 10, QLatin1Char('0'))
        .arg(displayMinute, 2, 10, QLatin1Char('0'))
        .arg(displaySecond, 2, 10, QLatin1Char('0'))
        .arg(msec, 3, 10, QLatin1Char('0'));
}

QString formulaText(const QString& formula)
{
    QString value = formula.trimmed();
    if (value.startsWith(QStringLiteral("of:"))) value.remove(0, 3);
    if (value.startsWith(QStringLiteral("oooc:"))) value.remove(0, 5);
    if (!value.isEmpty() && !value.startsWith(QLatin1Char('='))) value.prepend(QLatin1Char('='));
    return value;
}

QString cellText(const QXmlStreamAttributes& attrs, const QString& raw, bool covered,
                 const xlsxcompare::ReadOptions& options)
{
    if (covered) {
        return QString();
    }
    const QString formula = tableAttr(attrs, "formula");
    const QString cached = [&]() {
        const QString type = officeAttr(attrs, "value-type");
        if (type == QLatin1String("float") || type == QLatin1String("percentage")
            || type == QLatin1String("currency")) {
            const QString value = officeAttr(attrs, "value");
            return !raw.isEmpty() ? raw : value;
        }
        if (type == QLatin1String("date")) {
            const QString value = officeAttr(attrs, "date-value");
            return !value.isEmpty() ? value : raw;
        }
        if (type == QLatin1String("time")) {
            const QString value = officeAttr(attrs, "time-value");
            return !value.isEmpty() ? durationText(value) : raw;
        }
        if (type == QLatin1String("boolean")) {
            const QString value = officeAttr(attrs, "boolean-value").toLower();
            return value == QLatin1String("true") ? QStringLiteral("TRUE")
                : value == QLatin1String("false") ? QStringLiteral("FALSE") : raw;
        }
        return raw;
    }();
    if (!formula.isEmpty() && options.formulaMode == xlsxcompare::FormulaMode::FormulaText) {
        return formulaText(formula);
    }
    if (!formula.isEmpty() && cached.isEmpty()
        && options.formulaMode == xlsxcompare::FormulaMode::CachedValue) {
        return formulaText(formula);
    }
    return cached;
}

struct FillValue {
    QString value;
    int lastRow = 0;
};

bool walkSheet(const QByteArray& content, const QString& sheetName,
               xlsxcompare::MergeMode mergeMode,
               const xlsxcompare::ReadOptions& options,
               const std::function<bool(int, const QHash<int, QString>&)>& onRow,
               QString* error, xlsxcompare::CancelCallback shouldCancel)
{
    QXmlStreamReader rd(content);
    bool inTarget = false;
    int tableDepth = 0;
    bool inRow = false;
    bool inCell = false;
    bool covered = false;
    int nextRow = 1;
    int currentRow = 0;
    int colIndex = 0;
    int rowRepeat = 1;
    int cellRepeat = 1;
    int colSpan = 1;
    int rowSpan = 1;
    int annotationDepth = 0;
    bool foundSheet = false;
    QXmlStreamAttributes cellAttrs;
    QString raw;
    QHash<int, QString> rowCells;
    QHash<int, FillValue> fills;
    const bool expand = mergeMode == xlsxcompare::MergeMode::ExpandFill;
    const xlsxcompare::ReadOptions parseOptions = options;

    auto fail = [&](const QString& message) {
        if (error) *error = message;
        return false;
    };

    while (!rd.atEnd()) {
        if (shouldCancel && shouldCancel()) {
            return fail(i18n::tr("ODS 工作表读取已取消：") + sheetName);
        }
        const auto token = rd.readNext();
        if (token == QXmlStreamReader::StartElement) {
            if (rd.name() == QLatin1String("table")) {
                if (!inTarget) {
                    if (tableDepth == 0 && tableAttr(rd.attributes(), "name") == sheetName) {
                        inTarget = true;
                        foundSheet = true;
                        tableDepth = 1;
                    }
                } else {
                    ++tableDepth;
                }
                continue;
            }
            if (!inTarget || tableDepth != 1) {
                continue;
            }
            if (rd.name() == QLatin1String("table-row")) {
                inRow = true;
                inCell = false;
                colIndex = 0;
                rowCells.clear();
                rowRepeat = qMax(1, tableAttr(rd.attributes(), "number-rows-repeated").toInt());
                if (rowRepeat < 1) rowRepeat = 1;
                currentRow = nextRow;
                if (static_cast<qint64>(nextRow) + rowRepeat - 1 > kMaxRows) {
                    return fail(i18n::tr("ODS 工作表超出可读取的行数上限：") + sheetName);
                }
            } else if (inRow && (rd.name() == QLatin1String("table-cell")
                                 || rd.name() == QLatin1String("covered-table-cell"))) {
                inCell = true;
                covered = rd.name() == QLatin1String("covered-table-cell");
                cellAttrs = rd.attributes();
                raw.clear();
                annotationDepth = 0;
                cellRepeat = qMax(1, tableAttr(cellAttrs, "number-columns-repeated").toInt());
                colSpan = qMax(1, tableAttr(cellAttrs, "number-columns-spanned").toInt());
                rowSpan = qMax(1, tableAttr(cellAttrs, "number-rows-spanned").toInt());
                if (static_cast<qint64>(colIndex) + cellRepeat + colSpan > kMaxColumns + 1) {
                    return fail(i18n::tr("ODS 工作表超出可读取的列数上限：") + sheetName);
                }
            } else if (inCell) {
                if (rd.name() == QLatin1String("annotation")) {
                    ++annotationDepth;
                } else if (annotationDepth == 0) {
                    if (rd.name() == QLatin1String("p")) {
                        if (!raw.isEmpty() && !raw.endsWith(QLatin1Char('\n'))) raw.append(QLatin1Char('\n'));
                    } else if (rd.name() == QLatin1String("s")) {
                        const int count = qMax(1, textAttr(rd.attributes(), "c").toInt());
                        raw.append(QString(qMin(count, 65536), QLatin1Char(' ')));
                    } else if (rd.name() == QLatin1String("tab")) {
                        raw.append(QLatin1Char('\t'));
                    } else if (rd.name() == QLatin1String("line-break")) {
                        raw.append(QLatin1Char('\n'));
                    }
                }
            }
        } else if (token == QXmlStreamReader::Characters) {
            if (inCell && annotationDepth == 0 && !covered) {
                raw.append(rd.text());
            }
        } else if (token == QXmlStreamReader::EndElement) {
            if (rd.name() == QLatin1String("annotation") && inCell && annotationDepth > 0) {
                --annotationDepth;
                continue;
            }
            if (rd.name() == QLatin1String("table") && inTarget) {
                --tableDepth;
                if (tableDepth == 0) {
                    inTarget = false;
                    inRow = false;
                    inCell = false;
                }
                continue;
            }
            if (!inTarget || tableDepth != 1) {
                continue;
            }
            if (rd.name() == QLatin1String("table-cell")
                || rd.name() == QLatin1String("covered-table-cell")) {
                if (!inCell) continue;
                inCell = false;
                QString value;
                if (covered) {
                    if (expand) {
                        const auto it = fills.constFind(colIndex + 1);
                        if (it != fills.constEnd() && currentRow <= it.value().lastRow) {
                            value = it.value().value;
                        }
                    }
                } else {
                    value = cellText(cellAttrs, raw, false, parseOptions);
                    if (expand && !value.isEmpty() && (colSpan > 1 || rowSpan > 1)) {
                        for (int c = 0; c < colSpan; ++c) {
                            if (c > 0) rowCells.insert(colIndex + 1 + c, value);
                            if (rowSpan > 1) {
                                fills.insert(colIndex + 1 + c,
                                             FillValue{value, currentRow + rowSpan - 1});
                            }
                        }
                    }
                }
                if (!value.isEmpty()) {
                    for (int i = 0; i < cellRepeat; ++i) {
                        rowCells.insert(colIndex + 1 + i, value);
                        if (rowCells.size() > static_cast<int>(xlsxcompare::kMaxCells)) {
                            return fail(i18n::tr("ODS 工作表超过单元格读取上限：") + sheetName);
                        }
                    }
                }
                colIndex += cellRepeat;
            } else if (rd.name() == QLatin1String("table-row") && inRow) {
                inRow = false;
                if (!rowCells.isEmpty()) {
                    for (int repeat = 0; repeat < rowRepeat; ++repeat) {
                        if (!onRow(currentRow + repeat, rowCells)) {
                            return fail(i18n::tr("写入 ODS 工作表内容失败：") + sheetName);
                        }
                    }
                }
                nextRow = currentRow + rowRepeat;
            }
        }
    }
    if (rd.hasError()) {
        return fail(i18n::tr("无法解析 ODS 工作表：") + sheetName);
    }
    if (!foundSheet) {
        return fail(i18n::tr("ODS 工作簿不包含工作表：") + sheetName);
    }
    return true;
}

QString tsvField(const QString& value)
{
    if (!value.contains(QLatin1Char('\t')) && !value.contains(QLatin1Char('\r'))
        && !value.contains(QLatin1Char('\n')) && !value.contains(QLatin1Char('"'))
        && !value.startsWith(QLatin1Char('"'))) {
        return value;
    }
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

} // namespace

bool isOdsPath(const QString& path)
{
    return QFileInfo(path).suffix().compare(QStringLiteral("ods"), Qt::CaseInsensitive) == 0;
}

QStringList sheetNames(const QString& path, QString* error)
{
    QByteArray content;
    if (!readContent(path, &content, error)) return QStringList();
    QStringList names;
    QXmlStreamReader rd(content);
    while (!rd.atEnd()) {
        if (rd.readNext() == QXmlStreamReader::StartElement
            && rd.name() == QLatin1String("table")) {
            const QString name = tableAttr(rd.attributes(), "name");
            if (!name.isEmpty() && !names.contains(name)) names.append(name);
        }
    }
    if (!validSheetName(path, rd, error)) return QStringList();
    if (names.isEmpty() && error && error->isEmpty()) {
        *error = i18n::tr("ODS 工作簿没有可用的工作表：") + path;
    }
    return names;
}

bool sheetBoundsFromContent(const QByteArray& content, const QString& sheetName,
                            int* firstRow, int* lastRow, int* firstCol, int* lastCol,
                            quint64* totalCells, QString* error,
                            xlsxcompare::CancelCallback shouldCancel = xlsxcompare::CancelCallback())
{
    int minR = 0, maxR = 0, minC = 0, maxC = 0;
    quint64 count = 0;
    bool exceeded = false;
    xlsxcompare::ReadOptions options;
    options.mergeMode = xlsxcompare::MergeMode::ExpandFill;
    const bool ok = walkSheet(content, sheetName, options.mergeMode, options,
        [&](int row, const QHash<int, QString>& cells) {
            for (auto it = cells.constBegin(); it != cells.constEnd(); ++it) {
                if (it.value().isEmpty()) continue;
                ++count;
                if (count > xlsxcompare::kMaxCells) {
                    exceeded = true;
                    return false;
                }
                if (minR == 0 || row < minR) minR = row;
                if (row > maxR) maxR = row;
                if (minC == 0 || it.key() < minC) minC = it.key();
                if (it.key() > maxC) maxC = it.key();
            }
            return true;
        }, error, shouldCancel);
    if (exceeded || count > xlsxcompare::kMaxCells) {
        if (error) *error = i18n::tr("ODS 工作表超过单元格读取上限：") + sheetName;
        return false;
    }
    if (!ok) return false;
    if (minR == 0) { minR = 1; minC = 1; }
    if (firstRow) *firstRow = minR;
    if (lastRow) *lastRow = maxR;
    if (firstCol) *firstCol = minC;
    if (lastCol) *lastCol = maxC;
    if (totalCells) *totalCells = count;
    return true;
}

bool sheetBounds(const QString& path, const QString& sheetName,
                 int* firstRow, int* lastRow, int* firstCol, int* lastCol,
                 quint64* totalCells, QString* error)
{
    QByteArray content;
    if (!readContent(path, &content, error)) return false;
    return sheetBoundsFromContent(content, sheetName, firstRow, lastRow, firstCol, lastCol, totalCells, error);
}

bool convertSheetToTsv(const QString& path, const QString& sheetName, const QString& tsvPath,
                       QString* error, xlsxcompare::CancelCallback shouldCancel,
                       const xlsxcompare::ReadOptions& options)
{
    QByteArray content;
    if (!readContent(path, &content, error)) return false;
    int firstRow = 0, lastRow = 0, firstCol = 0, lastCol = 0;
    quint64 count = 0;
    if (!sheetBoundsFromContent(content, sheetName, &firstRow, &lastRow, &firstCol, &lastCol,
                                &count, error, shouldCancel)) {
        return false;
    }
    if (lastRow == 0) {
        QString writeError;
        const bool emptyOk = atomicwriter::writeStream(tsvPath, [&](QIODevice&, QString*) {
            return true;
        }, nullptr, &writeError);
        if (!emptyOk && error) *error = writeError;
        return emptyOk;
    }
    const quint64 grid = (static_cast<quint64>(lastRow - firstRow) + 1)
        * (static_cast<quint64>(lastCol - firstCol) + 1);
    if (grid > xlsxcompare::kMaxCells) {
        if (error) *error = i18n::tr("ODS 工作表超过 %1 个单元格读取上限：").arg(xlsxcompare::kMaxCells)
                              + sheetName;
        return false;
    }
    int nextEmit = firstRow;
    QString writeError;
    bool rowWriteFailed = false;
    const bool ok = atomicwriter::writeStream(tsvPath,
        [&](QIODevice& output, QString* writerError) -> bool {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            auto emitRow = [&](int, const QHash<int, QString>& cells) -> bool {
                for (int col = firstCol; col <= lastCol; ++col) {
                    if (col > firstCol) stream << QLatin1Char('\t');
                    const QString value = cells.value(col);
                    if (!value.isEmpty()) stream << tsvField(value);
                }
                stream << QLatin1Char('\n');
                if (stream.status() != QTextStream::Ok) {
                    if (writerError) *writerError = i18n::tr("写入 ODS 工作表内容失败：") + sheetName;
                    rowWriteFailed = true;
                    return false;
                }
                return true;
            };
            const bool walked = walkSheet(content, sheetName, options.mergeMode, options,
                [&](int row, const QHash<int, QString>& cells) {
                    while (nextEmit < row && nextEmit <= lastRow) {
                        if (!emitRow(nextEmit, QHash<int, QString>())) return false;
                        ++nextEmit;
                    }
                    if (row >= firstRow && row <= lastRow) {
                        if (!emitRow(row, cells)) return false;
                        nextEmit = row + 1;
                    }
                    return true;
                }, &writeError, shouldCancel);
            if (!walked) return false;
            while (nextEmit <= lastRow) {
                if (!emitRow(nextEmit, QHash<int, QString>())) return false;
                ++nextEmit;
            }
            return true;
        }, nullptr, &writeError);
    if (rowWriteFailed) return false;
    if (!ok && error) *error = writeError;
    return ok;
}

bool sheetDimensionOrigin(const QString& path, const QString& sheetName,
                          int* firstRow, int* firstCol, QString* error)
{
    QByteArray content;
    if (!readContent(path, &content, error)) return false;
    int minR = 0, minC = 0;
    xlsxcompare::ReadOptions options;
    options.mergeMode = xlsxcompare::MergeMode::ExpandFill;
    if (!walkSheet(content, sheetName, options.mergeMode, options,
        [&](int row, const QHash<int, QString>& cells) {
            for (auto it = cells.constBegin(); it != cells.constEnd(); ++it) {
                if (it.value().isEmpty()) continue;
                if (minR == 0 || row < minR) minR = row;
                if (minC == 0 || it.key() < minC) minC = it.key();
            }
            return true;
        }, error, xlsxcompare::CancelCallback())) {
        return false;
    }
    if (firstRow) *firstRow = minR == 0 ? 1 : minR;
    if (firstCol) *firstCol = minC == 0 ? 1 : minC;
    return true;
}

bool readCell(const QString& path, const QString& sheetName, int row, int col,
              QString* value, QString* error, const xlsxcompare::ReadOptions& options)
{
    if (!value || row < 1 || col < 1) {
        if (error) *error = i18n::tr("ODS 单元格读取参数无效。");
        return false;
    }
    QByteArray content;
    if (!readContent(path, &content, error)) return false;
    bool found = false;
    if (!walkSheet(content, sheetName, options.mergeMode, options,
        [&](int currentRow, const QHash<int, QString>& cells) {
            if (currentRow == row) {
                const QString cell = cells.value(col);
                if (!cell.isEmpty()) { *value = cell; found = true; }
            }
            return true;
        }, error, xlsxcompare::CancelCallback())) {
        return false;
    }
    if (!found) value->clear();
    return true;
}

bool readRow(const QString& path, const QString& sheetName, int row, int maxCols,
             QStringList* values, QString* error, const xlsxcompare::ReadOptions& options)
{
    if (!values || row < 1) {
        if (error) *error = i18n::tr("ODS 行读取参数无效。");
        return false;
    }
    QByteArray content;
    if (!readContent(path, &content, error)) return false;
    int firstCol = 0, lastCol = 0;
    if (!sheetBounds(path, sheetName, nullptr, nullptr, &firstCol, &lastCol, nullptr, error)) {
        return false;
    }
    if (maxCols > 0) lastCol = qMin(lastCol, firstCol + maxCols - 1);
    values->clear();
    bool foundRow = false;
    QHash<int, QString> target;
    if (!walkSheet(content, sheetName, options.mergeMode, options,
        [&](int currentRow, const QHash<int, QString>& cells) {
            if (currentRow == row) { target = cells; foundRow = true; }
            return true;
        }, error, xlsxcompare::CancelCallback())) {
        return false;
    }
    if (!foundRow || lastCol < firstCol) return true;
    for (int col = firstCol; col <= lastCol; ++col) values->append(target.value(col));
    return true;
}

} // namespace odscompare
