#include "xlsx_table_adapter.h"
#include "atomicdocumentwriter.h"

#include "third_party/qxlsx/header/xlsxcell.h"
#include "third_party/qxlsx/header/xlsxcellformula.h"
#include "third_party/qxlsx/header/xlsxcellrange.h"
#include "third_party/qxlsx/header/xlsxdocument.h"
#include "third_party/qxlsx/header/xlsxworkbook.h"
#include "third_party/qxlsx/header/xlsxworksheet.h"

#include <QBuffer>
#include <QDate>
#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QStringConverter>
#include <QTextStream>
#include <QTime>

#include <cmath>
#include <memory>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString packageError(const QString& path)
{
    return text("无法读取 XLSX 工作簿：") + path;
}

QString variantText(const QVariant& value)
{
    if (!value.isValid() || value.isNull()) {
        return QString();
    }
    switch (value.typeId()) {
    case QMetaType::Bool:
        return value.toBool() ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
    case QMetaType::QDate:
        return value.toDate().toString(Qt::ISODate);
    case QMetaType::QTime:
        return value.toTime().toString(Qt::ISODateWithMs);
    case QMetaType::QDateTime:
        return value.toDateTime().toString(Qt::ISODateWithMs);
    case QMetaType::Double:
    case QMetaType::Float:
        return QLocale::c().toString(value.toDouble(), 'g', 17);
    default:
        return value.toString();
    }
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

enum class DateKind { Calendar, Clock, Elapsed };

DateKind dateKind(const QXlsx::Format& format)
{
    QString code = format.numberFormat().toLower();
    if (code.isEmpty()) {
        const int id = format.numberFormatIndex();
        if (id == 46) return DateKind::Elapsed;
        if ((id >= 18 && id <= 21) || id == 32 || id == 33 || id == 45 || id == 47)
            return DateKind::Clock;
        // Excel assigns these locale-dependent built-ins different meanings in CJK locales.
        const QLocale locale;
        if (locale.language() == QLocale::Chinese &&
            (id == 34 || id == 35 || id == 55 || id == 56 ||
             (locale.territory() == QLocale::Taiwan && (id == 52 || id == 53))))
            return DateKind::Clock;
        return DateKind::Calendar;
    }
    // Ignore quoted text, escapes and locale/colour directives in the positive format.
    static const QRegularExpression literals(QStringLiteral(R"re("[^"]*"|\\.|[_*].|\[(?!h+\]|m+\]|s+\])[^\]]*\])re"));
    code.remove(literals);
    code = code.section(QLatin1Char(';'), 0, 0);
    if (code.contains(QLatin1Char('['))) return DateKind::Elapsed;
    if (!code.contains(QLatin1Char('y')) && !code.contains(QLatin1Char('d'))
        && (code.contains(QLatin1Char('h')) || code.contains(QLatin1Char('s'))))
        return DateKind::Clock;
    return DateKind::Calendar;
}

QString cellText(const QXlsx::Cell& cell, bool macEpoch)
{
    const QVariant value = cell.value();
    if (!cell.isDateTime()) return variantText(value);
    const DateKind kind = dateKind(cell.format());
    bool numeric = false;
    const double serial = value.toDouble(&numeric);
    if (!numeric || kind == DateKind::Elapsed || !(serial >= 0 && serial < 2958466))
        return variantText(value);
    constexpr int dayMs = 86400000;
    const qint64 milliseconds = qRound64(serial * dayMs);
    const QTime time = QTime::fromMSecsSinceStartOfDay(int(milliseconds % dayMs));
    if (kind == DateKind::Clock) return variantText(time);

    const qint64 days = milliseconds / dayMs;
    // Excel counts 1900-02-29 as day 60. Keep it distinct from both adjacent days.
    const QString date = !macEpoch && days == 60 ? QStringLiteral("1900-02-29")
        : (macEpoch ? QDate(1904, 1, 1).addDays(days)
                    : QDate(1899, 12, 31).addDays(days - (days > 60))).toString(Qt::ISODate);
    if (date.isEmpty()) return variantText(value);
    return time == QTime(0, 0) ? date : date + QLatin1Char('T') + time.toString(Qt::ISODateWithMs);
}

QString formatFormulaText(const QXlsx::Cell& cell)
{
    QString raw = cell.formula().formulaText().trimmed();
    if (!raw.isEmpty() && !raw.startsWith(QLatin1Char('='))) {
        raw.prepend(QLatin1Char('='));
    }
    return raw;
}

QString formatCellValue(const QXlsx::Cell& cell,
                        bool macEpoch,
                        xlsxcompare::FormulaMode formulaMode)
{
    if (!cell.hasFormula()) {
        return cellText(cell, macEpoch);
    }
    const QString formula = formatFormulaText(cell);
    const QString cached = cellText(cell, macEpoch);
    if (formulaMode == xlsxcompare::FormulaMode::FormulaText) {
        return !formula.isEmpty() ? formula : cached;
    }
    return !cached.isEmpty() ? cached : formula;
}

quint64 cellKey(int row, int column)
{
    return (static_cast<quint64>(static_cast<quint32>(row)) << 32)
        | static_cast<quint64>(static_cast<quint32>(column));
}

std::unique_ptr<QXlsx::Document> loadDocument(const QString& path, QString* error)
{
    const QFileInfo info(path);
    if (!info.isFile()) {
        if (error) {
            *error = text("XLSX 文件不存在：") + path;
        }
        return nullptr;
    }
    if (static_cast<quint64>(info.size()) > xlsxcompare::kMaxPackageBytes) {
        if (error) {
            *error = text("XLSX 文件超过 64 MiB 读取上限：") + path;
        }
        return nullptr;
    }
    std::unique_ptr<QXlsx::Document> document(new QXlsx::Document(path));
    if (!document->isLoadPackage()) {
        if (error) {
            *error = packageError(path);
        }
        return nullptr;
    }
    return document;
}

} // namespace

namespace xlsxcompare {

bool isXlsxPath(const QString& path)
{
    return QFileInfo(path).suffix().compare(QStringLiteral("xlsx"), Qt::CaseInsensitive) == 0;
}

QStringList sheetNames(const QString& path, QString* error)
{
    const std::unique_ptr<QXlsx::Document> document = loadDocument(path, error);
    if (!document) {
        return QStringList();
    }
    return document->sheetNames();
}

QString chooseSingleSheet(const QString& xlsxPath,
                          const QString& requestedSheet,
                          QString* error)
{
    const QStringList sheets = sheetNames(xlsxPath, error);
    if (sheets.isEmpty()) {
        if (error && error->isEmpty()) {
            *error = text("XLSX 工作簿没有可用的工作表：") + xlsxPath;
        }
        return QString();
    }
    const QString trimmed = requestedSheet.trimmed();
    if (!trimmed.isEmpty()) {
        if (!sheets.contains(trimmed)) {
            if (error) {
                *error = text("XLSX 工作簿不包含指定工作表：") + trimmed;
            }
            return QString();
        }
        return trimmed;
    }
    return sheets.first();
}

QString chooseSheet(const QString& leftPath,
                    const QString& rightPath,
                    const QString& requestedSheet,
                    QString* error)
{
    const QStringList leftSheets = sheetNames(leftPath, error);
    if (leftSheets.isEmpty() && error && !error->isEmpty()) {
        return QString();
    }
    const QStringList rightSheets = sheetNames(rightPath, error);
    if (rightSheets.isEmpty() && error && !error->isEmpty()) {
        return QString();
    }
    if (!requestedSheet.trimmed().isEmpty()) {
        const QString selected = requestedSheet.trimmed();
        if (!leftSheets.contains(selected) || !rightSheets.contains(selected)) {
            if (error) {
                *error = text("左右 XLSX 工作簿都必须包含工作表：") + selected;
            }
            return QString();
        }
        return selected;
    }
    for (const QString& leftSheet : leftSheets) {
        if (rightSheets.contains(leftSheet)) {
            return leftSheet;
        }
    }
    if (error) {
        *error = text("左右 XLSX 工作簿没有同名工作表。");
    }
    return QString();
}

bool chooseSheetPair(const QString& leftPath,
                     const QString& rightPath,
                     const QString& requestedLeft,
                     const QString& requestedRight,
                     QString* leftSheet,
                     QString* rightSheet,
                     QString* error)
{
    const QStringList leftSheets = sheetNames(leftPath, error);
    if (leftSheets.isEmpty()) {
        if (error && error->isEmpty()) {
            *error = text("左侧 XLSX 工作簿没有可用的工作表：") + leftPath;
        }
        return false;
    }
    const QStringList rightSheets = sheetNames(rightPath, error);
    if (rightSheets.isEmpty()) {
        if (error && error->isEmpty()) {
            *error = text("右侧 XLSX 工作簿没有可用的工作表：") + rightPath;
        }
        return false;
    }

    QString chosenLeft = requestedLeft.trimmed();
    QString chosenRight = requestedRight.trimmed();
    if (!chosenLeft.isEmpty() && !leftSheets.contains(chosenLeft)) {
        if (error) {
            *error = text("左侧 XLSX 工作簿不包含工作表：") + chosenLeft;
        }
        return false;
    }
    if (!chosenRight.isEmpty() && !rightSheets.contains(chosenRight)) {
        if (error) {
            *error = text("右侧 XLSX 工作簿不包含工作表：") + chosenRight;
        }
        return false;
    }

    if (chosenLeft.isEmpty() && chosenRight.isEmpty()) {
        for (const QString& candidate : leftSheets) {
            if (rightSheets.contains(candidate)) {
                chosenLeft = candidate;
                chosenRight = candidate;
                break;
            }
        }
        if (chosenLeft.isEmpty()) {
            chosenLeft = leftSheets.first();
            chosenRight = rightSheets.first();
        }
    } else if (chosenLeft.isEmpty()) {
        chosenLeft = leftSheets.contains(chosenRight) ? chosenRight : leftSheets.first();
    } else if (chosenRight.isEmpty()) {
        chosenRight = rightSheets.contains(chosenLeft) ? chosenLeft : rightSheets.first();
    }

    if (leftSheet) *leftSheet = chosenLeft;
    if (rightSheet) *rightSheet = chosenRight;
    return true;
}

bool convertSheetToTsv(const QString& xlsxPath,
                       const QString& sheetName,
                       const QString& tsvPath,
                       QString* error,
                       CancelCallback shouldCancel,
                       const ReadOptions& options)
{
    const std::unique_ptr<QXlsx::Document> document = loadDocument(xlsxPath, error);
    if (!document) {
        return false;
    }
    if (!document->selectSheet(sheetName)) {
        if (error) {
            *error = text("XLSX 工作表不存在：") + sheetName;
        }
        return false;
    }
    QXlsx::Worksheet* worksheet = document->currentWorksheet();
    if (!worksheet) {
        if (error) {
            *error = text("无法打开 XLSX 工作表：") + sheetName;
        }
        return false;
    }
    const QXlsx::CellRange range = worksheet->dimension();
    quint64 cellCount = 0;
    int firstRow = 1;
    int lastRow = 0;
    int firstColumn = 1;
    int lastColumn = 0;
    if (range.isValid()) {
        firstRow = range.firstRow();
        lastRow = range.lastRow();
        firstColumn = range.firstColumn();
        lastColumn = range.lastColumn();
        cellCount = static_cast<quint64>(lastRow - firstRow + 1)
            * static_cast<quint64>(lastColumn - firstColumn + 1);
    }
    if (cellCount > kMaxCells) {
        if (error) {
            *error = text("XLSX 工作表超过 1000000 个单元格读取上限：") + sheetName;
        }
        return false;
    }

    const bool macEpoch = document->workbook()->isDate1904();
    QHash<quint64, QString> mergedFill;
    if (options.mergeMode == MergeMode::ExpandFill && range.isValid()) {
        const QList<QXlsx::CellRange> mergedCells = worksheet->mergedCells();
        quint64 expandedCells = 0;
        for (const QXlsx::CellRange& merged : mergedCells) {
            if (!merged.isValid()) {
                continue;
            }
            const auto anchor = worksheet->cellAt(merged.firstRow(), merged.firstColumn());
            if (!anchor) {
                continue;
            }
            const QString anchorText = formatCellValue(*anchor, macEpoch, options.formulaMode);
            if (anchorText.isEmpty()) {
                continue;
            }
            const int r1 = qMax(firstRow, merged.firstRow());
            const int r2 = qMin(lastRow, merged.lastRow());
            const int c1 = qMax(firstColumn, merged.firstColumn());
            const int c2 = qMin(lastColumn, merged.lastColumn());
            for (int row = r1; row <= r2; ++row) {
                if (shouldCancel && shouldCancel()) {
                    if (error) {
                        *error = text("XLSX 工作表读取已取消：") + sheetName;
                    }
                    return false;
                }
                for (int column = c1; column <= c2; ++column) {
                    if (row == merged.firstRow() && column == merged.firstColumn()) {
                        continue;
                    }
                    if (++expandedCells > kMaxCells) {
                        if (error) {
                            *error = text("XLSX 合并单元格展开超过 1000000 个单元格上限：")
                                + sheetName;
                        }
                        return false;
                    }
                    mergedFill.insert(cellKey(row, column), anchorText);
                }
            }
        }
    }

    QString writeError;
    const bool ok = atomicwriter::writeStream(
        tsvPath,
        [&](QIODevice& output, QString* writerError) {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            for (int row = firstRow; row <= lastRow; ++row) {
                if (shouldCancel && shouldCancel()) {
                    if (writerError) {
                        *writerError = text("XLSX 工作表读取已取消：") + sheetName;
                    }
                    return false;
                }
                for (int column = firstColumn; column <= lastColumn; ++column) {
                    if (column > firstColumn) {
                        stream << QLatin1Char('\t');
                    }
                    QString value;
                    const auto cell = worksheet->cellAt(row, column);
                    if (cell) {
                        value = formatCellValue(*cell, macEpoch, options.formulaMode);
                    }
                    if (value.isEmpty() && !mergedFill.isEmpty()) {
                        value = mergedFill.value(cellKey(row, column));
                    }
                    if (!value.isEmpty()) {
                        stream << tsvField(value);
                    }
                }
                stream << QLatin1Char('\n');
            }
            stream.flush();
            if (stream.status() != QTextStream::Ok) {
                if (writerError) {
                    *writerError = text("无法提交 XLSX 转换临时文件：") + tsvPath;
                }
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

bool sheetDimensionOrigin(const QString& xlsxPath,
                          const QString& sheetName,
                          int* firstRow1Based,
                          int* firstCol1Based,
                          QString* error)
{
    const std::unique_ptr<QXlsx::Document> document = loadDocument(xlsxPath, error);
    if (!document) {
        return false;
    }
    const QString targetSheet = sheetName.trimmed().isEmpty()
        ? (document->sheetNames().isEmpty() ? QString() : document->sheetNames().first())
        : sheetName.trimmed();
    if (targetSheet.isEmpty() || !document->selectSheet(targetSheet)) {
        if (error) *error = text("XLSX 工作表不存在：") + targetSheet;
        return false;
    }
    QXlsx::Worksheet* worksheet = document->currentWorksheet();
    if (!worksheet) {
        if (error) *error = text("无法打开 XLSX 工作表：") + targetSheet;
        return false;
    }
    const QXlsx::CellRange range = worksheet->dimension();
    if (firstRow1Based) *firstRow1Based = range.isValid() ? range.firstRow() : 1;
    if (firstCol1Based) *firstCol1Based = range.isValid() ? range.firstColumn() : 1;
    return true;
}

bool readCellFromXlsx(const QString& xlsxPath,
                      const QString& sheetName,
                      int row1Based,
                      int col1Based,
                      QString* valueOut,
                      QString* error,
                      const ReadOptions& options)
{
    if (!valueOut || row1Based < 1 || col1Based < 1) {
        if (error) *error = text("XLSX 单元格读取参数无效。");
        return false;
    }
    const std::unique_ptr<QXlsx::Document> document = loadDocument(xlsxPath, error);
    if (!document) {
        return false;
    }
    const QString targetSheet = sheetName.trimmed().isEmpty()
        ? (document->sheetNames().isEmpty() ? QString() : document->sheetNames().first())
        : sheetName.trimmed();
    if (targetSheet.isEmpty() || !document->selectSheet(targetSheet)) {
        if (error) *error = text("XLSX 工作表不存在：") + targetSheet;
        return false;
    }
    QXlsx::Worksheet* worksheet = document->currentWorksheet();
    if (!worksheet) {
        if (error) *error = text("无法打开 XLSX 工作表：") + targetSheet;
        return false;
    }
    const bool macEpoch = document->workbook()->isDate1904();
    const auto cell = worksheet->cellAt(row1Based, col1Based);
    if (cell) {
        *valueOut = formatCellValue(*cell, macEpoch, options.formulaMode);
        return true;
    }
    if (options.mergeMode == MergeMode::ExpandFill) {
        for (const QXlsx::CellRange& merged : worksheet->mergedCells()) {
            if (merged.isValid()
                && row1Based >= merged.firstRow() && row1Based <= merged.lastRow()
                && col1Based >= merged.firstColumn() && col1Based <= merged.lastColumn()) {
                const auto anchor = worksheet->cellAt(merged.firstRow(), merged.firstColumn());
                *valueOut = anchor ? formatCellValue(*anchor, macEpoch, options.formulaMode) : QString();
                return true;
            }
        }
    }
    valueOut->clear();
    return true;
}

bool readRowFromXlsx(const QString& xlsxPath,
                     const QString& sheetName,
                     int row1Based,
                     int maxCols,
                     QStringList* rowOut,
                     QString* error,
                     const ReadOptions& options)
{
    if (!rowOut || row1Based < 1) {
        if (error) *error = text("XLSX 行读取参数无效。");
        return false;
    }
    const std::unique_ptr<QXlsx::Document> document = loadDocument(xlsxPath, error);
    if (!document) {
        return false;
    }
    const QString targetSheet = sheetName.trimmed().isEmpty()
        ? (document->sheetNames().isEmpty() ? QString() : document->sheetNames().first())
        : sheetName.trimmed();
    if (targetSheet.isEmpty() || !document->selectSheet(targetSheet)) {
        if (error) *error = text("XLSX 工作表不存在：") + targetSheet;
        return false;
    }
    QXlsx::Worksheet* worksheet = document->currentWorksheet();
    if (!worksheet) {
        if (error) *error = text("无法打开 XLSX 工作表：") + targetSheet;
        return false;
    }
    const QXlsx::CellRange range = worksheet->dimension();
    const int firstCol = range.isValid() ? range.firstColumn() : 1;
    const int lastCol = range.isValid()
        ? (maxCols > 0 ? qMin(range.lastColumn(), firstCol + maxCols - 1) : range.lastColumn())
        : 0;
    const bool macEpoch = document->workbook()->isDate1904();
    const QList<QXlsx::CellRange> mergedCells = options.mergeMode == MergeMode::ExpandFill
        ? worksheet->mergedCells() : QList<QXlsx::CellRange>();
    rowOut->clear();
    for (int col = firstCol; col <= lastCol; ++col) {
        QString val;
        const auto cell = worksheet->cellAt(row1Based, col);
        if (cell) {
            val = formatCellValue(*cell, macEpoch, options.formulaMode);
        } else if (!mergedCells.isEmpty()) {
            for (const QXlsx::CellRange& merged : mergedCells) {
                if (merged.isValid()
                    && row1Based >= merged.firstRow() && row1Based <= merged.lastRow()
                    && col >= merged.firstColumn() && col <= merged.lastColumn()) {
                    const auto anchor = worksheet->cellAt(merged.firstRow(), merged.firstColumn());
                    if (anchor) val = formatCellValue(*anchor, macEpoch, options.formulaMode);
                    break;
                }
            }
        }
        rowOut->append(val);
    }
    return true;
}

bool writeCellsToXlsx(const QString& xlsxPath,
                      const QString& sheetName,
                      int row1Based,
                      const QVector<QPair<int, QString>>& colValues1Based,
                      const atomicwriter::FileSnapshot* expectedSnapshot,
                      atomicwriter::FileSnapshot* updatedSnapshot,
                      QString* error)
{
    if (xlsxPath.trimmed().isEmpty() || row1Based < 1 || colValues1Based.isEmpty()) {
        if (error) *error = text("XLSX 单元格写回参数无效。");
        return false;
    }
    for (const auto& entry : colValues1Based) {
        if (entry.first < 1) {
            if (error) *error = text("XLSX 列索引必须从 1 开始。");
            return false;
        }
    }
    atomicwriter::FileSnapshot snapshot;
    if (expectedSnapshot && expectedSnapshot->valid) {
        if (!atomicwriter::verifySnapshotUnchanged(*expectedSnapshot, error)) {
            return false;
        }
        snapshot = *expectedSnapshot;
    } else {
        if (!atomicwriter::captureSnapshot(xlsxPath, &snapshot, error, kMaxPackageBytes)) {
            return false;
        }
    }

    const std::unique_ptr<QXlsx::Document> document = loadDocument(xlsxPath, error);
    if (!document) {
        return false;
    }
    const QString targetSheet = sheetName.trimmed().isEmpty()
        ? (document->sheetNames().isEmpty() ? QString() : document->sheetNames().first())
        : sheetName.trimmed();
    if (targetSheet.isEmpty() || !document->selectSheet(targetSheet)) {
        if (error) *error = text("XLSX 工作表不存在：") + targetSheet;
        return false;
    }
    QXlsx::Worksheet* worksheet = document->currentWorksheet();
    if (!worksheet) {
        if (error) *error = text("无法打开 XLSX 工作表：") + targetSheet;
        return false;
    }

    const auto isPreservableNumber = [](const QString& s, double* outNum) -> bool {
        const QString t = s.trimmed();
        if (t.isEmpty()) return false;
        const QString unsignedPart = (t.startsWith(QLatin1Char('-')) || t.startsWith(QLatin1Char('+')))
            ? t.mid(1) : t;
        if (unsignedPart.size() > 1 && unsignedPart.startsWith(QLatin1Char('0'))
            && unsignedPart.at(1) != QLatin1Char('.')) {
            return false;
        }
        bool ok = false;
        const double v = QLocale::c().toDouble(t, &ok);
        if (!ok || !std::isfinite(v)) return false;
        if (outNum) *outNum = v;
        return true;
    };

    for (const auto& entry : colValues1Based) {
        const int col = entry.first;
        const QString& val = entry.second;
        const auto existing = worksheet->cellAt(row1Based, col);
        const QXlsx::Format fmt = existing ? existing->format() : QXlsx::Format();
        bool wrote = false;
        if (val.startsWith(QLatin1Char('='))) {
            wrote = worksheet->writeFormula(
                row1Based, col, QXlsx::CellFormula(val.mid(1)), fmt);
        } else if (val.isEmpty()) {
            wrote = worksheet->writeBlank(row1Based, col, fmt);
        } else if (existing && existing->cellType() == QXlsx::Cell::BooleanType
                   && (val.compare(QStringLiteral("TRUE"), Qt::CaseInsensitive) == 0
                       || val.compare(QStringLiteral("FALSE"), Qt::CaseInsensitive) == 0)) {
            wrote = worksheet->writeBool(
                row1Based, col, val.compare(QStringLiteral("TRUE"), Qt::CaseInsensitive) == 0, fmt);
        } else {
            double num = 0.0;
            if (existing && existing->cellType() == QXlsx::Cell::NumberType
                && !existing->isDateTime() && isPreservableNumber(val, &num)) {
                wrote = worksheet->writeNumeric(row1Based, col, num, fmt);
            } else {
                wrote = worksheet->writeString(row1Based, col, val, fmt);
            }
        }
        if (!wrote) {
            if (error) {
                *error = text("无法写入 XLSX 单元格（工作表 %1，第 %2 行第 %3 列）。")
                    .arg(targetSheet).arg(row1Based).arg(col);
            }
            return false;
        }
    }

    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly) || !document->saveAs(&buffer)) {
        if (error) *error = text("无法序列化修改后的 XLSX 工作簿：") + xlsxPath;
        return false;
    }
    buffer.close();

    return atomicwriter::writeBytes(xlsxPath, buffer.data(), &snapshot, updatedSnapshot, error);
}

bool writeCellToXlsx(const QString& xlsxPath,
                     const QString& sheetName,
                     int row1Based,
                     int col1Based,
                     const QString& value,
                     const atomicwriter::FileSnapshot* expectedSnapshot,
                     atomicwriter::FileSnapshot* updatedSnapshot,
                     QString* error)
{
    if (col1Based < 1) {
        if (error) *error = text("XLSX 单元格写回参数无效。");
        return false;
    }
    return writeCellsToXlsx(
        xlsxPath, sheetName, row1Based, {{col1Based, value}},
        expectedSnapshot, updatedSnapshot, error);
}

} // namespace xlsxcompare
