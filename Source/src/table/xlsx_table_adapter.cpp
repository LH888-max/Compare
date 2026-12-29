#include "xlsx_table_adapter.h"
#include "ods_table_adapter.h"
#include "sqlite_table_adapter.h"
#include "xls_table_adapter.h"
#include "xlsx_number_format.h"
#include "xlsx_stream_reader.h"
#include "atomicdocumentwriter.h"

#include "third_party/qxlsx/header/xlsxcell.h"
#include "third_party/qxlsx/header/xlsxcellformula.h"
#include "third_party/qxlsx/header/xlsxcellrange.h"
#include "third_party/qxlsx/header/xlsxdocument.h"
#include "third_party/qxlsx/header/xlsxworkbook.h"
#include "third_party/qxlsx/header/xlsxworksheet.h"
#include "i18n.h"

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


QString packageError(const QString& path)
{
    return i18n::tr("无法读取 XLSX 工作簿：") + path;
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
        return QLocale::c().toString(value.toDouble(), 'g', 15);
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
    if (!cell.isDateTime()) {
        const QString raw = variantText(value);
        if (value.typeId() == QMetaType::Double || value.typeId() == QMetaType::Float) {
            QString code = cell.format().numberFormat();
            if (code.isEmpty()) code = xlsxnum::builtinCode(cell.format().numberFormatIndex());
            if (!code.isEmpty()) return xlsxnum::formatNumber(raw, code);
        }
        return raw;
    }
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
            *error = i18n::tr("XLSX 文件不存在：") + path;
        }
        return nullptr;
    }
    if (static_cast<quint64>(info.size()) > xlsxcompare::kMaxPackageBytes) {
        if (error) {
            *error = i18n::tr("XLSX 文件超过 128 MiB 读取上限：") + path;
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

bool isSpreadsheetPath(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QStringLiteral("xlsx") || suffix == QStringLiteral("xlsm")
        || suffix == QStringLiteral("ods") || xlscompare::isXlsPath(path)
        || sqlitecompare::isSqlitePath(path);
}

QStringList sheetNames(const QString& path, QString* error)
{
    if (sqlitecompare::isSqlitePath(path)) return sqlitecompare::tableNames(path, error);
    if (xlscompare::isXlsPath(path)) return xlscompare::sheetNames(path, error);
    if (odscompare::isOdsPath(path)) return odscompare::sheetNames(path, error);
    return xlsxstream::sheetNamesFast(path, error);
}

QVector<SheetPair> sheetPairs(const QStringList& left, const QStringList& right)
{
    QVector<SheetPair> pairs;
    QStringList leftRest;
    QStringList rightRest;
    for (const QString& name : left) {
        if (right.contains(name)) pairs.append({name, name});
        else leftRest.append(name);
    }
    for (const QString& name : right) {
        if (!left.contains(name)) rightRest.append(name);
    }
    const int mixed = qMin(leftRest.size(), rightRest.size());
    for (int i = 0; i < mixed; ++i) pairs.append({leftRest.at(i), rightRest.at(i)});
    for (int i = mixed; i < leftRest.size(); ++i) pairs.append({leftRest.at(i), QString()});
    for (int i = mixed; i < rightRest.size(); ++i) pairs.append({QString(), rightRest.at(i)});
    return pairs;
}

QString chooseSingleSheet(const QString& xlsxPath,
                          const QString& requestedSheet,
                          QString* error)
{
    const QStringList sheets = sheetNames(xlsxPath, error);
    if (sheets.isEmpty()) {
        if (error && error->isEmpty()) {
            *error = i18n::tr("XLSX 工作簿没有可用的工作表：") + xlsxPath;
        }
        return QString();
    }
    const QString trimmed = requestedSheet.trimmed();
    if (!trimmed.isEmpty()) {
        if (!sheets.contains(trimmed)) {
            if (error) {
                *error = i18n::tr("XLSX 工作簿不包含指定工作表：") + trimmed;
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
                *error = i18n::tr("左右 XLSX 工作簿都必须包含工作表：") + selected;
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
        *error = i18n::tr("左右 XLSX 工作簿没有同名工作表。");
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
            *error = i18n::tr("左侧 XLSX 工作簿没有可用的工作表：") + leftPath;
        }
        return false;
    }
    const QStringList rightSheets = sheetNames(rightPath, error);
    if (rightSheets.isEmpty()) {
        if (error && error->isEmpty()) {
            *error = i18n::tr("右侧 XLSX 工作簿没有可用的工作表：") + rightPath;
        }
        return false;
    }

    QString chosenLeft = requestedLeft.trimmed();
    QString chosenRight = requestedRight.trimmed();
    if (!chosenLeft.isEmpty() && !leftSheets.contains(chosenLeft)) {
        if (error) {
            *error = i18n::tr("左侧 XLSX 工作簿不包含工作表：") + chosenLeft;
        }
        return false;
    }
    if (!chosenRight.isEmpty() && !rightSheets.contains(chosenRight)) {
        if (error) {
            *error = i18n::tr("右侧 XLSX 工作簿不包含工作表：") + chosenRight;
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
    if (sqlitecompare::isSqlitePath(xlsxPath)) {
        return sqlitecompare::convertTableToTsv(
            xlsxPath, sheetName, tsvPath, error, shouldCancel);
    }
    if (xlscompare::isXlsPath(xlsxPath)) {
        return xlscompare::convertSheetToTsv(
            xlsxPath, sheetName, tsvPath, error, shouldCancel, options);
    }
    if (odscompare::isOdsPath(xlsxPath)) {
        return odscompare::convertSheetToTsv(
            xlsxPath, sheetName, tsvPath, error, shouldCancel, options);
    }
    return xlsxstream::convertSheetStreaming(
        xlsxPath, sheetName, tsvPath, error, shouldCancel, options);
}

bool sheetDimensionOrigin(const QString& xlsxPath,
                          const QString& sheetName,
                          int* firstRow1Based,
                          int* firstCol1Based,
                          QString* error)
{
    if (sqlitecompare::isSqlitePath(xlsxPath)) {
        if (firstRow1Based) *firstRow1Based = 1;
        if (firstCol1Based) *firstCol1Based = 1;
        return true;
    }
    if (xlscompare::isXlsPath(xlsxPath)) {
        return xlscompare::sheetDimensionOrigin(
            xlsxPath, sheetName, firstRow1Based, firstCol1Based, error);
    }
    if (odscompare::isOdsPath(xlsxPath)) {
        return odscompare::sheetDimensionOrigin(
            xlsxPath, sheetName, firstRow1Based, firstCol1Based, error);
    }
    return xlsxstream::sheetOriginStreaming(
        xlsxPath, sheetName, firstRow1Based, firstCol1Based, error);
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
        if (error) *error = i18n::tr("XLSX 单元格读取参数无效。");
        return false;
    }
    if (sqlitecompare::isSqlitePath(xlsxPath)) {
        return sqlitecompare::readCell(
            xlsxPath, sheetName, row1Based, col1Based, valueOut, error);
    }
    if (xlscompare::isXlsPath(xlsxPath)) {
        return xlscompare::readCell(
            xlsxPath, sheetName, row1Based, col1Based, valueOut, error, options);
    }
    if (odscompare::isOdsPath(xlsxPath)) {
        return odscompare::readCell(
            xlsxPath, sheetName, row1Based, col1Based, valueOut, error, options);
    }
    const std::unique_ptr<QXlsx::Document> document = loadDocument(xlsxPath, error);
    if (!document) {
        return false;
    }
    const QString targetSheet = sheetName.trimmed().isEmpty()
        ? (document->sheetNames().isEmpty() ? QString() : document->sheetNames().first())
        : sheetName.trimmed();
    if (targetSheet.isEmpty() || !document->selectSheet(targetSheet)) {
        if (error) *error = i18n::tr("XLSX 工作表不存在：") + targetSheet;
        return false;
    }
    QXlsx::Worksheet* worksheet = document->currentWorksheet();
    if (!worksheet) {
        if (error) *error = i18n::tr("无法打开 XLSX 工作表：") + targetSheet;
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
        if (error) *error = i18n::tr("XLSX 行读取参数无效。");
        return false;
    }
    if (sqlitecompare::isSqlitePath(xlsxPath)) {
        return sqlitecompare::readRow(
            xlsxPath, sheetName, row1Based, maxCols, rowOut, error);
    }
    if (xlscompare::isXlsPath(xlsxPath)) {
        return xlscompare::readRow(
            xlsxPath, sheetName, row1Based, maxCols, rowOut, error, options);
    }
    if (odscompare::isOdsPath(xlsxPath)) {
        return odscompare::readRow(
            xlsxPath, sheetName, row1Based, maxCols, rowOut, error, options);
    }
    const std::unique_ptr<QXlsx::Document> document = loadDocument(xlsxPath, error);
    if (!document) {
        return false;
    }
    const QString targetSheet = sheetName.trimmed().isEmpty()
        ? (document->sheetNames().isEmpty() ? QString() : document->sheetNames().first())
        : sheetName.trimmed();
    if (targetSheet.isEmpty() || !document->selectSheet(targetSheet)) {
        if (error) *error = i18n::tr("XLSX 工作表不存在：") + targetSheet;
        return false;
    }
    QXlsx::Worksheet* worksheet = document->currentWorksheet();
    if (!worksheet) {
        if (error) *error = i18n::tr("无法打开 XLSX 工作表：") + targetSheet;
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
        if (error) *error = i18n::tr("XLSX 单元格写回参数无效。");
        return false;
    }
    if (!isXlsxPath(xlsxPath)) {
        if (error) {
            *error = xlscompare::isXlsPath(xlsxPath)
                ? i18n::tr("旧版 Excel（.xls）工作簿当前为只读格式，暂不支持直接保存修改；请另存为 .xlsx 或 .csv 后再编辑。")
                : i18n::tr("当前表格为只读格式，仅 .xlsx 工作簿支持直接编辑单元格。");
        }
        return false;
    }
    for (const auto& entry : colValues1Based) {
        if (entry.first < 1) {
            if (error) *error = i18n::tr("XLSX 列索引必须从 1 开始。");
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
        if (error) *error = i18n::tr("XLSX 工作表不存在：") + targetSheet;
        return false;
    }
    QXlsx::Worksheet* worksheet = document->currentWorksheet();
    if (!worksheet) {
        if (error) *error = i18n::tr("无法打开 XLSX 工作表：") + targetSheet;
        return false;
    }

    const bool macEpoch = document->workbook() && document->workbook()->isDate1904();
    const auto editableNumber = [](const QString& input, double* outValue) -> bool {
        QString value = input.trimmed();
        if (value.isEmpty()) return false;
        bool directOk = false;
        const double direct = QLocale::c().toDouble(value, &directOk);
        if (directOk && std::isfinite(direct)) {
            *outValue = direct;
            return true;
        }
        bool negative = false;
        if (value.startsWith(QLatin1Char('(')) && value.endsWith(QLatin1Char(')'))) {
            negative = true;
            value = value.mid(1, value.size() - 2).trimmed();
        }
        static const QStringList currencies = {
            QStringLiteral("¥"), QStringLiteral("￥"), QStringLiteral("$"), QStringLiteral("€"),
            QStringLiteral("£"), QStringLiteral("₹"), QStringLiteral("₩"), QStringLiteral("₽"),
            i18n::tr("元"), i18n::tr("人民币"), QStringLiteral("CNY"),
            QStringLiteral("USD"), QStringLiteral("EUR"), QStringLiteral("GBP"),
            QStringLiteral("JPY"), QStringLiteral("HKD")
        };
        bool changed = true;
        while (changed) {
            changed = false;
            value = value.trimmed();
            if (value.startsWith(QLatin1Char('-')) && !negative) {
                negative = true;
                value.remove(0, 1);
                changed = true;
            } else if (value.startsWith(QLatin1Char('+'))) {
                value.remove(0, 1);
                changed = true;
            }
            for (const QString& token : currencies) {
                if (value.startsWith(token, Qt::CaseInsensitive)) {
                    value.remove(0, token.size());
                    changed = true;
                } else if (value.endsWith(token, Qt::CaseInsensitive)) {
                    value.chop(token.size());
                    changed = true;
                }
            }
        }
        bool percent = false;
        value = value.trimmed();
        if (value.endsWith(QLatin1Char('%')) || value.endsWith(QChar(0xFF05))) {
            percent = true;
            value.chop(1);
        }
        value.remove(QLatin1Char(' '));
        value.remove(QLatin1Char(','));
        bool ok = false;
        double result = QLocale::c().toDouble(value, &ok);
        if (!ok || !std::isfinite(result)) return false;
        if (negative) result = -result;
        if (percent) result *= 0.01;
        *outValue = result;
        return true;
    };
    const auto dateSerial = [macEpoch](const QString& input, double* outSerial) -> bool {
        const QString value = input.trimmed();
        if (value.isEmpty()) return false;
        if (!macEpoch && (value == QStringLiteral("1900-02-29")
                          || value.startsWith(QStringLiteral("1900-02-29T")))) {
            double fraction = 0.0;
            const int at = value.indexOf(QLatin1Char('T'));
            if (at >= 0) {
                const QTime time = QTime::fromString(value.mid(at + 1), Qt::ISODateWithMs);
                if (!time.isValid()) return false;
                fraction = time.msecsSinceStartOfDay() / 86400000.0;
            }
            *outSerial = 60.0 + fraction;
            return true;
        }
        QDateTime moment = QDateTime::fromString(value, Qt::ISODateWithMs);
        if (!moment.isValid()) moment = QDateTime::fromString(value, Qt::ISODate);
        if (!moment.isValid()) {
            static const QStringList layouts = {
                QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"), QStringLiteral("yyyy-MM-dd HH:mm:ss"),
                QStringLiteral("yyyy-MM-dd HH:mm"), QStringLiteral("yyyy/MM/dd HH:mm:ss"),
                QStringLiteral("yyyy/MM/dd HH:mm"), QStringLiteral("yyyy/M/d H:mm:ss"),
                QStringLiteral("yyyy/M/d H:mm"), QStringLiteral("yyyy-MM-dd"),
                QStringLiteral("yyyy/MM/dd"), QStringLiteral("yyyy/M/d"),
                i18n::tr("yyyy年M月d日")
            };
            for (const QString& layout : layouts) {
                moment = QDateTime::fromString(value, layout);
                if (moment.isValid()) break;
            }
        }
        if (!moment.isValid() && !value.contains(QLatin1Char('-')) && !value.contains(QLatin1Char('/'))
            && !value.contains(i18n::tr("年"))) {
            QTime clock = QTime::fromString(value, Qt::ISODateWithMs);
            if (!clock.isValid()) clock = QTime::fromString(value, QStringLiteral("HH:mm:ss.zzz"));
            if (!clock.isValid()) clock = QTime::fromString(value, QStringLiteral("HH:mm:ss"));
            if (!clock.isValid()) clock = QTime::fromString(value, QStringLiteral("HH:mm"));
            if (clock.isValid()) {
                *outSerial = clock.msecsSinceStartOfDay() / 86400000.0;
                return true;
            }
        }
        if (!moment.isValid()) return false;
        const QDate date = moment.date();
        double days = static_cast<double>(macEpoch ? QDate(1904, 1, 1).daysTo(date)
                                                   : QDate(1899, 12, 31).daysTo(date));
        if (!macEpoch && date >= QDate(1900, 3, 1)) days += 1.0;
        if (days < 0.0) return false;
        const double seconds = moment.time().msecsSinceStartOfDay() / 1000.0;
        *outSerial = days + seconds / 86400.0;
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
            if (existing && existing->isDateTime()) {
                if (!dateSerial(val, &num)) {
                    if (error) {
                        *error = i18n::tr("无法识别日期或时间（工作表 %1，第 %2 行第 %3 列），请使用如 2026-12-19 或 2026-12-19 14:30:00 的格式。")
                            .arg(targetSheet).arg(row1Based).arg(col);
                    }
                    return false;
                }
                wrote = worksheet->writeNumeric(row1Based, col, num, fmt);
            } else if (existing && existing->cellType() == QXlsx::Cell::NumberType
                       && editableNumber(val, &num)
                       && std::isfinite(num)) {
                wrote = worksheet->writeNumeric(row1Based, col, num, fmt);
            } else {
                wrote = worksheet->writeString(row1Based, col, val, fmt);
            }
        }
        if (!wrote) {
            if (error) {
                *error = i18n::tr("无法写入 XLSX 单元格（工作表 %1，第 %2 行第 %3 列）。")
                    .arg(targetSheet).arg(row1Based).arg(col);
            }
            return false;
        }
    }

    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly) || !document->saveAs(&buffer)) {
        if (error) *error = i18n::tr("无法序列化修改后的 XLSX 工作簿：") + xlsxPath;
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
        if (error) *error = i18n::tr("XLSX 单元格写回参数无效。");
        return false;
    }
    return writeCellsToXlsx(
        xlsxPath, sheetName, row1Based, {{col1Based, value}},
        expectedSnapshot, updatedSnapshot, error);
}

namespace {

bool copyXlsxCellToRow(QXlsx::Worksheet* dst, int newRow, int col, const std::shared_ptr<QXlsx::Cell>& src)
{
    if (!dst || !src || newRow < 1 || col < 1) return false;
    const QXlsx::Format fmt = src->format();
    if (src->hasFormula()) return dst->writeFormula(newRow, col, src->formula(), fmt);
    if (!src->value().isValid() || src->value().isNull()) return dst->writeBlank(newRow, col, fmt);
    if (src->cellType() == QXlsx::Cell::BooleanType) return dst->writeBool(newRow, col, src->value().toBool(), fmt);
    if (src->cellType() == QXlsx::Cell::NumberType) return dst->writeNumeric(newRow, col, src->value().toDouble(), fmt);
    return dst->writeString(newRow, col, src->value().toString(), fmt);
}

bool rebuildXlsxSheetForRowOp(const QString& xlsxPath,
                              const QString& sheetName,
                              bool isInsert,
                              int targetRow1Based,
                              const QVector<QPair<int, QString>>& newRowValues,
                              const atomicwriter::FileSnapshot* expectedSnapshot,
                              atomicwriter::FileSnapshot* updatedSnapshot,
                              QString* error)
{
    if (xlsxPath.trimmed().isEmpty() || targetRow1Based < 1 || (isInsert && newRowValues.isEmpty())) {
        if (error) *error = i18n::tr("XLSX 行编辑参数无效。");
        return false;
    }
    if (!isXlsxPath(xlsxPath)) {
        if (error) *error = i18n::tr("当前表格为只读格式，仅 .xlsx 工作簿支持直接插入或删除行。");
        return false;
    }
    atomicwriter::FileSnapshot snapshot;
    if (expectedSnapshot && expectedSnapshot->valid) {
        if (!atomicwriter::verifySnapshotUnchanged(*expectedSnapshot, error)) return false;
        snapshot = *expectedSnapshot;
    } else if (!atomicwriter::captureSnapshot(xlsxPath, &snapshot, error, kMaxPackageBytes)) {
        return false;
    }
    const std::unique_ptr<QXlsx::Document> document = loadDocument(xlsxPath, error);
    if (!document) return false;
    const QStringList names = document->sheetNames();
    const QString targetSheet = sheetName.trimmed().isEmpty()
        ? (names.isEmpty() ? QString() : names.first()) : sheetName.trimmed();
    const int sheetIdx = names.indexOf(targetSheet);
    if (sheetIdx < 0 || !document->selectSheet(targetSheet) || !document->currentWorksheet()) {
        if (error) *error = i18n::tr("XLSX 工作表不存在：") + targetSheet;
        return false;
    }
    QXlsx::Worksheet* oldWs = document->currentWorksheet();
    int maxRow = 0, maxCol = 0;
    const QVector<QXlsx::CellLocation> cells = oldWs->getFullCells(&maxRow, &maxCol);
    if (!isInsert && (maxRow <= 0 || targetRow1Based > maxRow)) {
        if (error) *error = i18n::tr("目标行号超出 XLSX 工作表总行数。");
        return false;
    }
    const QList<QXlsx::CellRange> merges = oldWs->mergedCells();
    QVector<double> colWidths;
    colWidths.reserve(maxCol);
    for (int c = 1; c <= maxCol; ++c) colWidths.append(oldWs->columnWidth(c));

    QString tmpName = QStringLiteral("__bfc_row_op_tmp");
    for (int suffix = 0; names.contains(tmpName); ++suffix) tmpName = QStringLiteral("__bfc_row_op_tmp_%1").arg(suffix);
    if (!document->insertSheet(sheetIdx, tmpName) || !document->selectSheet(tmpName)) {
        if (error) *error = i18n::tr("无法重建 XLSX 工作表以执行行操作。");
        return false;
    }
    QXlsx::Worksheet* newWs = document->currentWorksheet();
    for (int c = 1; c <= colWidths.size(); ++c) {
        if (colWidths.at(c - 1) > 0.0) newWs->setColumnWidth(c, c, colWidths.at(c - 1));
    }
    for (const QXlsx::CellLocation& loc : cells) {
        if (!loc.cell) continue;
        if (!isInsert && loc.row == targetRow1Based) continue;
        const int dstRow = isInsert ? (loc.row >= targetRow1Based ? loc.row + 1 : loc.row)
                                    : (loc.row > targetRow1Based ? loc.row - 1 : loc.row);
        copyXlsxCellToRow(newWs, dstRow, loc.col, loc.cell);
    }
    if (isInsert) {
        for (const auto& entry : newRowValues) {
            if (entry.first < 1) continue;
            const QString& val = entry.second;
            if (val.startsWith(QLatin1Char('='))) newWs->writeFormula(targetRow1Based, entry.first, QXlsx::CellFormula(val.mid(1)));
            else if (val.isEmpty()) newWs->writeBlank(targetRow1Based, entry.first);
            else newWs->writeString(targetRow1Based, entry.first, val);
        }
    }
    for (const QXlsx::CellRange& mr : merges) {
        if (!mr.isValid()) continue;
        int r1 = mr.firstRow(), r2 = mr.lastRow();
        if (isInsert) {
            if (r1 >= targetRow1Based) ++r1;
            if (r2 >= targetRow1Based) ++r2;
        } else {
            if (r1 == targetRow1Based && r2 == targetRow1Based) continue;
            if (r1 > targetRow1Based) --r1;
            if (r2 >= targetRow1Based) --r2;
            if (r2 < r1) continue;
        }
        newWs->mergeCells(QXlsx::CellRange(r1, mr.firstColumn(), r2, mr.lastColumn()));
    }
    if (!document->deleteSheet(targetSheet) || !document->renameSheet(tmpName, targetSheet)) {
        if (error) *error = i18n::tr("无法替换目标 XLSX 工作表。");
        return false;
    }
    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly) || !document->saveAs(&buffer)) {
        if (error) *error = i18n::tr("无法序列化修改后的 XLSX 工作簿：") + xlsxPath;
        return false;
    }
    buffer.close();
    return atomicwriter::writeBytes(xlsxPath, buffer.data(), &snapshot, updatedSnapshot, error);
}

} // namespace

bool insertRowToXlsx(const QString& xlsxPath, const QString& sheetName, int insertAtRow1Based,
                     const QVector<QPair<int, QString>>& colValues1Based,
                     const atomicwriter::FileSnapshot* expectedSnapshot,
                     atomicwriter::FileSnapshot* updatedSnapshot, QString* error)
{
    return rebuildXlsxSheetForRowOp(xlsxPath, sheetName, true, insertAtRow1Based,
                                    colValues1Based, expectedSnapshot, updatedSnapshot, error);
}

bool deleteRowFromXlsx(const QString& xlsxPath, const QString& sheetName, int row1Based,
                       const atomicwriter::FileSnapshot* expectedSnapshot,
                       atomicwriter::FileSnapshot* updatedSnapshot, QString* error)
{
    return rebuildXlsxSheetForRowOp(xlsxPath, sheetName, false, row1Based,
                                    {}, expectedSnapshot, updatedSnapshot, error);
}

} // namespace xlsxcompare
