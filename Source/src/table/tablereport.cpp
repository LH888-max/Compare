#include "tablereport.h"
#include "atomicdocumentwriter.h"
#include "htmlreport2.h"
#include "i18n.h"

#include <QDateTime>
#include <QIODevice>
#include <QStringConverter>
#include <QTextStream>

#include <algorithm>

namespace {


QString csvField(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), i18n::tr("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString yesNo(bool value)
{
    return value ? i18n::tr("是") : i18n::tr("否");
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
    return values.join(i18n::tr(","));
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
            stream << csvField(i18n::tr("项目")) << ',' << csvField(i18n::tr("值")) << '\n';
            stream << csvField(i18n::tr("左侧文件")) << ',' << csvField(leftPath) << '\n';
            stream << csvField(i18n::tr("右侧文件")) << ',' << csvField(rightPath) << '\n';
            const QString leftSheet = !options.leftSheetName.isEmpty()
                ? options.leftSheetName : options.xlsxSheetName;
            const QString rightSheet = !options.rightSheetName.isEmpty()
                ? options.rightSheetName : options.xlsxSheetName;
            if (!leftSheet.isEmpty() && leftSheet == rightSheet) {
                stream << csvField(i18n::tr("XLSX 工作表")) << ','
                       << csvField(leftSheet) << '\n';
            } else {
                if (!leftSheet.isEmpty()) {
                    stream << csvField(i18n::tr("左侧 XLSX 工作表")) << ','
                           << csvField(leftSheet) << '\n';
                }
                if (!rightSheet.isEmpty()) {
                    stream << csvField(i18n::tr("右侧 XLSX 工作表")) << ','
                           << csvField(rightSheet) << '\n';
                }
            }
            stream << csvField(i18n::tr("分隔符字节")) << ','
                   << csvField(QString::number(static_cast<unsigned char>(options.delimiter))) << '\n';
            stream << csvField(i18n::tr("首行为表头")) << ',' << csvField(yesNo(options.hasHeader)) << '\n';
            stream << csvField(i18n::tr("按表头对齐")) << ','
                   << csvField(yesNo(options.alignColumnsByHeader)) << '\n';
            stream << csvField(i18n::tr("关键列")) << ',' << csvField(keyColumnList(options)) << '\n';
            stream << csvField(i18n::tr("按关键列外部排序")) << ','
                   << csvField(yesNo(options.sortByKeyColumns)) << '\n';
            stream << csvField(i18n::tr("外部排序内存 MiB")) << ','
                   << csvField(QString::number(options.sortMemoryBytes / (1024ll * 1024ll))) << '\n';
            stream << csvField(i18n::tr("外部排序临时目录")) << ','
                   << csvField(options.sortTemporaryDirectory.trimmed().isEmpty()
                                   ? i18n::tr("系统临时目录")
                                   : options.sortTemporaryDirectory.trimmed()) << '\n';
            stream << csvField(i18n::tr("忽略列")) << ','
                   << csvField(ignoredColumnList(options.ignoredColumns)) << '\n';
            if (!options.unimportantColumns.isEmpty()) {
                stream << csvField(i18n::tr("不重要列")) << ','
                       << csvField(ignoredColumnList(options.unimportantColumns)) << '\n';
            }
            if (options.alignUnsortedRows) {
                stream << csvField(i18n::tr("无主键智能行对齐")) << ',' << csvField(yesNo(true)) << '\n';
            }
            stream << csvField(i18n::tr("忽略空白")) << ',' << csvField(yesNo(options.ignoreWhitespace)) << '\n';
            stream << csvField(i18n::tr("忽略大小写")) << ',' << csvField(yesNo(options.ignoreCase)) << '\n';
            stream << csvField(i18n::tr("数字容差")) << ','
                   << csvField(QString::number(options.numericTolerance, 'g', 16)) << '\n';
            stream << csvField(i18n::tr("日期时间容差秒")) << ','
                   << options.dateTimeToleranceSeconds << '\n';
            stream << csvField(i18n::tr("发现差异数")) << ',' << result.progress.differencesFound << '\n';
            stream << csvField(i18n::tr("导出差异数")) << ',' << result.differences.size() << '\n';
            stream << csvField(i18n::tr("达到差异上限")) << ','
                   << csvField(yesNo(result.maxDifferencesReached)) << '\n';
            stream << csvField(i18n::tr("扫描完整性")) << ','
                   << csvField(result.maxDifferencesReached && options.stopAfterMaxDifferences
                                   ? i18n::tr("达到保留上限后提前停止，后续记录未扫描")
                                   : i18n::tr("已完整扫描输入范围")) << "\n\n";
            stream << csvField(i18n::tr("类型")) << ','
                   << csvField(i18n::tr("A 行")) << ','
                   << csvField(i18n::tr("B 行")) << ','
                   << csvField(i18n::tr("A 字节偏移")) << ','
                   << csvField(i18n::tr("B 字节偏移")) << ','
                   << csvField(i18n::tr("复合关键值")) << ','
                   << csvField(i18n::tr("变化列")) << ','
                   << csvField(i18n::tr("A 预览")) << ','
                   << csvField(i18n::tr("B 预览")) << '\n';
            for (int i = 0; i < result.differences.size(); ++i) {
                const TableDifference& difference = result.differences.at(i);
                const QString kindLabel = difference.isMinor
                    ? (differenceKindName(difference.kind) + i18n::tr("（次要）"))
                    : differenceKindName(difference.kind);
                stream << csvField(kindLabel) << ','
                       << csvField(optionalNumber(difference.rowA, difference.rowA)) << ','
                       << csvField(optionalNumber(difference.rowB, difference.rowB)) << ','
                       << csvField(optionalNumber(difference.rowA, difference.offsetA)) << ','
                       << csvField(optionalNumber(difference.rowB, difference.offsetB)) << ','
                       << csvField(result.keyText(difference)) << ','
                       << csvField(columnList(difference.changedColumns)) << ','
                       << csvField(result.previewText(difference, false)) << ','
                       << csvField(result.previewText(difference, true)) << '\n';
            }
            stream.flush();
            if (stream.status() != QTextStream::Ok) {
                if (writerError) *writerError = i18n::tr("无法写入表格比较报告。");
                return false;
            }
            return true;
        },
        nullptr,
        &writeError);
    if (!ok) {
        if (error) {
            *error = writeError.isEmpty() ? i18n::tr("无法保存表格比较报告。") : i18n::tr("无法保存表格比较报告：") + writeError;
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
    const QString leftSheet = !options.leftSheetName.isEmpty()
        ? options.leftSheetName : options.xlsxSheetName;
    const QString rightSheet = !options.rightSheetName.isEmpty()
        ? options.rightSheetName : options.xlsxSheetName;

    int countMod = 0, countLeft = 0, countRight = 0, countHdr = 0;
    for (const TableDifference& diff : result.differences) {
        if (diff.kind == Modified) ++countMod;
        else if (diff.kind == LeftOnly) ++countLeft;
        else if (diff.kind == RightOnly) ++countRight;
        else if (diff.kind == HeaderDifferent) ++countHdr;
    }

    htmlreport2::ReportShell shell;
    shell.title = i18n::tr("Compare 表格差异报告");
    shell.subtitle = i18n::tr("交互式离线报告 · 支持浅/深色切换、折叠相同行、搜索过滤、差异跳转（F7/F8）与一键复制");
    shell.hasEqualRows = !result.equalRows.isEmpty();
    shell.meta = {
        {i18n::tr("左侧文件"), leftPath},
        {i18n::tr("右侧文件"), rightPath},
        {i18n::tr("关键列"), keyColumnList(options).isEmpty()
             ? (options.alignUnsortedRows ? i18n::tr("无主键智能行对齐") : i18n::tr("按行顺序"))
             : keyColumnList(options)},
        {i18n::tr("扫描完整性"),
         result.maxDifferencesReached && options.stopAfterMaxDifferences
             ? i18n::tr("达到保留上限后提前停止，后续记录未扫描")
             : i18n::tr("已完整扫描输入范围")},
        {i18n::tr("生成时间 (UTC)"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}
    };
    if (!leftSheet.isEmpty()) shell.meta.append({i18n::tr("左侧工作表/数据表"), leftSheet});
    if (!rightSheet.isEmpty()) shell.meta.append({i18n::tr("右侧工作表/数据表"), rightSheet});

    shell.stats = {
        {i18n::tr("发现差异数"), QString::number(result.progress.differencesFound), QStringLiteral("diff")},
        {i18n::tr("修改"), QString::number(countMod), QStringLiteral("mod")},
        {i18n::tr("仅左侧"), QString::number(countLeft), QStringLiteral("left")},
        {i18n::tr("仅右侧"), QString::number(countRight), QStringLiteral("right")},
        {i18n::tr("表头不同"), QString::number(countHdr), QString()},
        {i18n::tr("相同行数"), QString::number(result.equalRowsFound), QStringLiteral("eq")}
    };
    shell.filters = {
        {QStringLiteral("all"), i18n::tr("全部"), true},
        {QStringLiteral("changed"), i18n::tr("仅差异"), false},
        {QStringLiteral("mod"), i18n::tr("修改"), false},
        {QStringLiteral("left"), i18n::tr("仅左侧"), false},
        {QStringLiteral("right"), i18n::tr("仅右侧"), false}
    };
    if (!result.equalRows.isEmpty()) {
        shell.filters.append({QStringLiteral("eq"), i18n::tr("相同"), false});
    }

    QString body;
    QTextStream s(&body);
    s << QStringLiteral("<div class=\"table-wrap\"><table><thead><tr>")
      << QStringLiteral("<th>") << htmlreport2::escape(i18n::tr("类型")) << QStringLiteral("</th>")
      << QStringLiteral("<th class=\"num\">") << htmlreport2::escape(i18n::tr("A 行")) << QStringLiteral("</th>")
      << QStringLiteral("<th class=\"num\">") << htmlreport2::escape(i18n::tr("B 行")) << QStringLiteral("</th>")
      << QStringLiteral("<th>") << htmlreport2::escape(i18n::tr("键")) << QStringLiteral("</th>")
      << QStringLiteral("<th>") << htmlreport2::escape(i18n::tr("变化列")) << QStringLiteral("</th>")
      << QStringLiteral("<th>") << htmlreport2::escape(i18n::tr("左侧内容 A")) << QStringLiteral("</th>")
      << QStringLiteral("<th>") << htmlreport2::escape(i18n::tr("右侧内容 B")) << QStringLiteral("</th>")
      << QStringLiteral("<th class=\"copy-col\">") << htmlreport2::escape(i18n::tr("操作")) << QStringLiteral("</th>")
      << QStringLiteral("</tr></thead><tbody id=\"rows\">");

    const auto emitRow = [&](const TableDifference& diff, const QString& rowClass) {
        s << QStringLiteral("<tr class=\"") << rowClass << QStringLiteral("\" data-k=\"") << rowClass << QStringLiteral("\">")
          << QStringLiteral("<td><span class=\"badge\">") << htmlreport2::escape(differenceKindName(diff.kind)) << QStringLiteral("</span></td>")
          << QStringLiteral("<td class=\"mono num\">") << htmlreport2::escape(optionalNumber(diff.rowA, diff.rowA)) << QStringLiteral("</td>")
          << QStringLiteral("<td class=\"mono num\">") << htmlreport2::escape(optionalNumber(diff.rowB, diff.rowB)) << QStringLiteral("</td>")
          << QStringLiteral("<td class=\"mono\">") << htmlreport2::escape(result.keyText(diff)) << QStringLiteral("</td>")
          << QStringLiteral("<td class=\"mono\">") << htmlreport2::escape(columnList(diff.changedColumns)) << QStringLiteral("</td>")
          << QStringLiteral("<td class=\"mono\">") << htmlreport2::escape(result.previewText(diff, false)) << QStringLiteral("</td>")
          << QStringLiteral("<td class=\"mono\">") << htmlreport2::escape(result.previewText(diff, true)) << QStringLiteral("</td>")
          << i18n::tr("<td class=\"copy-col\"><button type=\"button\" class=\"btn btn-copy\" data-copy-row>复制</button></td>")
          << QStringLiteral("</tr>\n");
    };

    if (result.differences.isEmpty() && result.equalRows.isEmpty()) {
        s << QStringLiteral("<tr><td colspan=\"8\" style=\"text-align:center;color:var(--text-muted);padding:18px;\">")
          << htmlreport2::escape(i18n::tr("未发现差异，两侧表格一致。")) << QStringLiteral("</td></tr>");
    } else {
        for (const TableDifference& diff : result.differences) {
            const QString rowClass = diff.kind == Modified ? QStringLiteral("mod")
                : diff.kind == LeftOnly ? QStringLiteral("left")
                : diff.kind == RightOnly ? QStringLiteral("right")
                : QStringLiteral("hdr");
            emitRow(diff, rowClass);
        }
        const int maxEqEmit = qMin(result.equalRows.size(), 5000);
        for (int i = 0; i < maxEqEmit; ++i) {
            emitRow(result.equalRows.at(i), QStringLiteral("eq"));
        }
        if (result.equalRows.size() > maxEqEmit) {
            s << QStringLiteral("<tr class=\"eq\" data-k=\"eq\"><td colspan=\"8\" style=\"text-align:center;color:var(--muted)\">%1</td></tr>")
                     .arg(htmlreport2::escape(
                         i18n::tr("（相同行仅展示前 %1 行，其余 %2 行已省略以保证浏览器流畅打开）")
                             .arg(maxEqEmit)
                             .arg(result.equalRows.size() - maxEqEmit)));
        }
    }
    s << QStringLiteral("</tbody></table></div>");
    shell.bodyHtml = body;
    shell.footerNote = i18n::tr("提示：按 F8 / F7 或 Alt+↓ / Alt+↑ 可在差异间快速跳转；本报告为单文件离线 HTML，无需联网。");
    return htmlreport2::render(shell);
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
                if (writerError) *writerError = i18n::tr("无法写入 HTML 表格比较报告。");
                return false;
            }
            return true;
        },
        nullptr,
        &writeError);
    if (!ok) {
        if (error) {
            *error = writeError.isEmpty() ? i18n::tr("无法保存 HTML 表格比较报告。") : i18n::tr("无法保存 HTML 表格比较报告：") + writeError;
        }
        return false;
    }
    return true;
}

} // namespace tablecompare
