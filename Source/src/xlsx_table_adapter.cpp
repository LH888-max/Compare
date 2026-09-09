#include "xlsx_table_adapter.h"

#include "third_party/qxlsx/header/xlsxcell.h"
#include "third_party/qxlsx/header/xlsxcellrange.h"
#include "third_party/qxlsx/header/xlsxdocument.h"
#include "third_party/qxlsx/header/xlsxworksheet.h"

#include <QDate>
#include <QDateTime>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QStringConverter>
#include <QTextStream>
#include <QTime>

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

bool convertSheetToTsv(const QString& xlsxPath,
                       const QString& sheetName,
                       const QString& tsvPath,
                       QString* error,
                       CancelCallback shouldCancel)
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
    const QList<QXlsx::CellRange> mergedCells = worksheet->mergedCells();
    if (!mergedCells.isEmpty()) {
        if (error) {
            *error = text("XLSX 工作表包含合并单元格，当前版本暂不支持：") + sheetName;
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

    QSaveFile output(tsvPath);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = text("无法写入 XLSX 转换临时文件：") + tsvPath;
        }
        return false;
    }
    QTextStream stream(&output);
    stream.setEncoding(QStringConverter::Utf8);
    for (int row = firstRow; row <= lastRow; ++row) {
        if (shouldCancel && shouldCancel()) {
            if (error) {
                *error = text("XLSX 工作表读取已取消：") + sheetName;
            }
            return false;
        }
        for (int column = firstColumn; column <= lastColumn; ++column) {
            if (column > firstColumn) {
                stream << QLatin1Char('\t');
            }
            const auto cell = worksheet->cellAt(row, column);
            if (cell) {
                if (cell->hasFormula()) {
                    if (error) {
                        *error = text("XLSX 工作表包含公式单元格，当前版本不计算公式：")
                            + sheetName;
                    }
                    return false;
                }
                stream << tsvField(variantText(cell->value()));
            }
        }
        stream << QLatin1Char('\n');
    }
    stream.flush();
    if (stream.status() != QTextStream::Ok || !output.commit()) {
        if (error) {
            *error = text("无法提交 XLSX 转换临时文件：") + tsvPath;
        }
        return false;
    }
    return true;
}

} // namespace xlsxcompare
