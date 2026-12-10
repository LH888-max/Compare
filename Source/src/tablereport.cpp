#include "tablereport.h"
#include "atomicdocumentwriter.h"

#include <QIODevice>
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
    QString writeError;
    const bool ok = atomicwriter::writeStream(
        path,
        [&](QIODevice& output, QString* writerError) {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            stream << QChar(0xFEFF);
            stream << csvField(text("项目")) << ',' << csvField(text("值")) << '\n';
            stream << csvField(text("左侧文件")) << ',' << csvField(leftPath) << '\n';
            stream << csvField(text("右侧文件")) << ',' << csvField(rightPath) << '\n';
            const QString leftSheet = !options.leftSheetName.isEmpty()
                ? options.leftSheetName : options.xlsxSheetName;
            const QString rightSheet = !options.rightSheetName.isEmpty()
                ? options.rightSheetName : options.xlsxSheetName;
            if (!leftSheet.isEmpty() && leftSheet == rightSheet) {
                stream << csvField(text("XLSX 工作表")) << ','
                       << csvField(leftSheet) << '\n';
            } else {
                if (!leftSheet.isEmpty()) {
                    stream << csvField(text("左侧 XLSX 工作表")) << ','
                           << csvField(leftSheet) << '\n';
                }
                if (!rightSheet.isEmpty()) {
                    stream << csvField(text("右侧 XLSX 工作表")) << ','
                           << csvField(rightSheet) << '\n';
                }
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
            if (stream.status() != QTextStream::Ok) {
                if (writerError) *writerError = text("无法写入表格比较报告。");
                return false;
            }
            return true;
        },
        nullptr,
        &writeError);
    if (!ok) {
        if (error) {
            *error = writeError.isEmpty() ? text("无法保存表格比较报告。") : text("无法保存表格比较报告：") + writeError;
        }
        return false;
    }
    return true;
}

QString buildTableReportHtml(const QString& leftPath,
                             const QString& rightPath,
                             const TableCompareOptions& options,
                             const TableCompareResult& result)
{
    const auto esc = [](const QString& value) { return value.toHtmlEscaped(); };
    const QString leftSheet = !options.leftSheetName.isEmpty()
        ? options.leftSheetName : options.xlsxSheetName;
    const QString rightSheet = !options.rightSheetName.isEmpty()
        ? options.rightSheetName : options.xlsxSheetName;

    QString html;
    QTextStream stream(&html);
    stream << QStringLiteral("<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">")
           << QStringLiteral("<title>") << esc(text("Compare 表格比较报告")) << QStringLiteral("</title>")
           << QStringLiteral("<style>"
                             "body{font-family:'Segoe UI','Microsoft YaHei UI',sans-serif;margin:24px;color:#111827;background:#f8fafc;}"
                             "h1{font-size:20px;margin:0 0 12px;}h2{font-size:15px;margin:20px 0 8px;}"
                             "table{border-collapse:collapse;width:100%;background:#fff;border:1px solid #d8dee6;font-size:13px;}"
                             "th,td{border:1px solid #e2e8f0;padding:6px 10px;text-align:left;vertical-align:top;}"
                             "th{background:#f1f5f9;font-weight:600;}"
                             "tr.mod td{background:#fff7ed;}tr.left td{background:#fef2f2;}tr.right td{background:#ecfdf5;}tr.hdr td{background:#fefce8;}"
                             ".mono{font-family:'Cascadia Mono','Consolas',monospace;white-space:pre-wrap;word-break:break-all;}"
                             "</style></head><body>");
    stream << QStringLiteral("<h1>") << esc(text("Compare 表格差异报告")) << QStringLiteral("</h1>");
    stream << QStringLiteral("<table><tbody>");
    const auto addMeta = [&](const QString& k, const QString& v) {
        stream << QStringLiteral("<tr><th style=\"width:180px\">") << esc(k)
               << QStringLiteral("</th><td class=\"mono\">") << esc(v)
               << QStringLiteral("</td></tr>");
    };
    addMeta(text("左侧文件"), leftPath);
    addMeta(text("右侧文件"), rightPath);
    if (!leftSheet.isEmpty()) addMeta(text("左侧工作表"), leftSheet);
    if (!rightSheet.isEmpty()) addMeta(text("右侧工作表"), rightSheet);
    addMeta(text("关键列"), keyColumnList(options).isEmpty() ? text("按行顺序") : keyColumnList(options));
    addMeta(text("发现差异数"), QString::number(result.progress.differencesFound));
    addMeta(text("相同行数"), QString::number(result.equalRowsFound));
    addMeta(text("导出差异数"), QString::number(result.differences.size()));
    addMeta(text("扫描完整性"),
            result.maxDifferencesReached && options.stopAfterMaxDifferences
                ? text("达到保留上限后提前停止，后续记录未扫描")
                : text("已完整扫描输入范围"));
    stream << QStringLiteral("</tbody></table>");

    stream << QStringLiteral("<h2>") << esc(text("差异明细")) << QStringLiteral("</h2>");
    stream << QStringLiteral("<table><thead><tr>")
           << QStringLiteral("<th>") << esc(text("类型")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << esc(text("A 行")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << esc(text("B 行")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << esc(text("键")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << esc(text("变化列")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << esc(text("左侧内容 A")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << esc(text("右侧内容 B")) << QStringLiteral("</th>")
           << QStringLiteral("</tr></thead><tbody>");
    for (const TableDifference& diff : result.differences) {
        const QString rowClass = diff.kind == Modified ? QStringLiteral("mod")
            : diff.kind == LeftOnly ? QStringLiteral("left")
            : diff.kind == RightOnly ? QStringLiteral("right")
            : QStringLiteral("hdr");
        stream << QStringLiteral("<tr class=\"") << rowClass << QStringLiteral("\">")
               << QStringLiteral("<td>") << esc(differenceKindName(diff.kind)) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"mono\">") << esc(optionalNumber(diff.rowA, diff.rowA)) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"mono\">") << esc(optionalNumber(diff.rowB, diff.rowB)) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"mono\">") << esc(diff.key) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"mono\">") << esc(columnList(diff.changedColumns)) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"mono\">") << esc(diff.previewA) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"mono\">") << esc(diff.previewB) << QStringLiteral("</td>")
               << QStringLiteral("</tr>");
    }
    stream << QStringLiteral("</tbody></table></body></html>\n");
    return html;
}

bool saveTableReportHtml(const QString& path,
                         const QString& leftPath,
                         const QString& rightPath,
                         const TableCompareOptions& options,
                         const TableCompareResult& result,
                         QString* error)
{
    const QByteArray bytes = buildTableReportHtml(leftPath, rightPath, options, result).toUtf8();
    QString writeError;
    const bool ok = atomicwriter::writeStream(
        path,
        [&bytes](QIODevice& output, QString* writerError) {
            if (output.write(bytes) != bytes.size()) {
                if (writerError) *writerError = text("无法写入 HTML 表格比较报告。");
                return false;
            }
            return true;
        },
        nullptr,
        &writeError);
    if (!ok) {
        if (error) {
            *error = writeError.isEmpty() ? text("无法保存 HTML 表格比较报告。") : text("无法保存 HTML 表格比较报告：") + writeError;
        }
        return false;
    }
    return true;
}

} // namespace tablecompare
