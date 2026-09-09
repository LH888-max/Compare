#include "tablereport.h"

#include <QSaveFile>
#include <QStringConverter>
#include <QTextStream>

#include <algorithm>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString csvField(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), text("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString yesNo(bool value)
{
    return value ? text("是") : text("否");
}

QString optionalNumber(quint64 row, quint64 value)
{
    return row == 0 ? QString() : QString::number(value);
}

QString columnList(const QVector<int>& columns)
{
    QStringList values;
    for (int i = 0; i < columns.size(); ++i) {
        values.append(QString::number(columns.at(i)));
    }
    return values.join(text(","));
}

QString ignoredColumnList(const QSet<int>& columns)
{
    QVector<int> sorted = columns.values();
    std::sort(sorted.begin(), sorted.end());
    return columnList(sorted);
}

QString keyColumnList(const tablecompare::TableCompareOptions& options)
{
    QVector<int> columns;
    if (options.keyColumn >= 0) {
        columns.append(options.keyColumn);
    }
    columns += options.keyColumns;
    return columnList(columns);
}

} // namespace

namespace tablecompare {

bool saveTableReportCsv(const QString& path,
                        const QString& leftPath,
                        const QString& rightPath,
                        const TableCompareOptions& options,
                        const TableCompareResult& result,
                        QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = text("无法写入表格比较报告：") + file.errorString();
        }
        return false;
    }

    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    stream << QChar(0xFEFF);
    stream << csvField(text("项目")) << ',' << csvField(text("值")) << '\n';
    stream << csvField(text("左侧文件")) << ',' << csvField(leftPath) << '\n';
    stream << csvField(text("右侧文件")) << ',' << csvField(rightPath) << '\n';
    if (!options.xlsxSheetName.isEmpty()) {
        stream << csvField(text("XLSX 工作表")) << ','
               << csvField(options.xlsxSheetName) << '\n';
    }
    stream << csvField(text("分隔符字节")) << ','
           << csvField(QString::number(static_cast<unsigned char>(options.delimiter))) << '\n';
    stream << csvField(text("首行为表头")) << ',' << csvField(yesNo(options.hasHeader)) << '\n';
    stream << csvField(text("按表头对齐")) << ','
           << csvField(yesNo(options.alignColumnsByHeader)) << '\n';
    stream << csvField(text("关键列")) << ',' << csvField(keyColumnList(options)) << '\n';
    stream << csvField(text("按关键列外部排序")) << ','
           << csvField(yesNo(options.sortByKeyColumns)) << '\n';
    stream << csvField(text("外部排序内存 MiB")) << ','
           << csvField(QString::number(options.sortMemoryBytes / (1024ll * 1024ll))) << '\n';
    stream << csvField(text("外部排序临时目录")) << ','
           << csvField(options.sortTemporaryDirectory.trimmed().isEmpty()
                           ? text("系统临时目录")
                           : options.sortTemporaryDirectory.trimmed()) << '\n';
    stream << csvField(text("忽略列")) << ','
           << csvField(ignoredColumnList(options.ignoredColumns)) << '\n';
    stream << csvField(text("忽略空白")) << ',' << csvField(yesNo(options.ignoreWhitespace)) << '\n';
    stream << csvField(text("忽略大小写")) << ',' << csvField(yesNo(options.ignoreCase)) << '\n';
    stream << csvField(text("数字容差")) << ','
           << csvField(QString::number(options.numericTolerance, 'g', 16)) << '\n';
    stream << csvField(text("日期时间容差秒")) << ','
           << options.dateTimeToleranceSeconds << '\n';
    stream << csvField(text("发现差异数")) << ',' << result.progress.differencesFound << '\n';
    stream << csvField(text("导出差异数")) << ',' << result.differences.size() << '\n';
    stream << csvField(text("达到差异上限")) << ','
           << csvField(yesNo(result.maxDifferencesReached)) << '\n';
    stream << csvField(text("扫描完整性")) << ','
           << csvField(result.maxDifferencesReached && options.stopAfterMaxDifferences
                           ? text("达到保留上限后提前停止，后续记录未扫描")
                           : text("已完整扫描输入范围")) << "\n\n";
    stream << csvField(text("类型")) << ','
           << csvField(text("A 行")) << ','
           << csvField(text("B 行")) << ','
           << csvField(text("A 字节偏移")) << ','
           << csvField(text("B 字节偏移")) << ','
           << csvField(text("复合关键值")) << ','
           << csvField(text("变化列")) << ','
           << csvField(text("A 预览")) << ','
           << csvField(text("B 预览")) << '\n';
    for (int i = 0; i < result.differences.size(); ++i) {
        const TableDifference& difference = result.differences.at(i);
        stream << csvField(differenceKindName(difference.kind)) << ','
               << csvField(optionalNumber(difference.rowA, difference.rowA)) << ','
               << csvField(optionalNumber(difference.rowB, difference.rowB)) << ','
               << csvField(optionalNumber(difference.rowA, difference.offsetA)) << ','
               << csvField(optionalNumber(difference.rowB, difference.offsetB)) << ','
               << csvField(difference.key) << ','
               << csvField(columnList(difference.changedColumns)) << ','
               << csvField(difference.previewA) << ','
               << csvField(difference.previewB) << '\n';
    }
    stream.flush();
    if (stream.status() != QTextStream::Ok || !file.commit()) {
        if (error) {
            *error = text("无法保存表格比较报告：") + file.errorString();
        }
        return false;
    }
    return true;
}

} // namespace tablecompare
