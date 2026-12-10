#include "textreport.h"

#include "atomicdocumentwriter.h"

#include <QIODevice>
#include <QStringConverter>
#include <QTextStream>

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

QString optionalNumber(quint64 line, quint64 value)
{
    return line == 0 ? QString() : QString::number(value);
}

} // namespace

namespace textcompare {

bool saveTextReportCsv(const QString& path,
                       const QString& leftPath,
                       const QString& rightPath,
                       const TextCompareOptions& options,
                       quint64 differencesFound,
                       bool maxDifferencesReached,
                       const QVector<TextDifference>& differences,
                       QString* error)
{
    QString writeErr;
    const bool saved = atomicwriter::writeStream(
        path,
        [&](QIODevice& output, QString* writerError) -> bool {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            stream << QChar(0xFEFF);
            stream << csvField(text("项目")) << ',' << csvField(text("值")) << '\n';
            stream << csvField(text("左侧文件")) << ',' << csvField(leftPath) << '\n';
            stream << csvField(text("右侧文件")) << ',' << csvField(rightPath) << '\n';
            stream << csvField(text("忽略空白")) << ',' << csvField(yesNo(options.ignoreWhitespace)) << '\n';
            stream << csvField(text("忽略大小写")) << ',' << csvField(yesNo(options.ignoreCase)) << '\n';
            stream << csvField(text("忽略注释")) << ',' << csvField(yesNo(options.ignoreComments)) << '\n';
            stream << csvField(text("对齐算法")) << ',' << csvField(alignModeLabel(options.alignMode)) << '\n';
            stream << csvField(text("发现差异数")) << ',' << differencesFound << '\n';
            stream << csvField(text("导出差异数")) << ',' << differences.size() << '\n';
            stream << csvField(text("达到差异上限")) << ','
                   << csvField(yesNo(maxDifferencesReached)) << '\n';
            stream << csvField(text("扫描完整性")) << ','
                   << csvField(maxDifferencesReached && options.stopAfterMaxDifferences
                                   ? text("达到保留上限后提前停止，后续内容未扫描")
                                   : text("已完整扫描输入范围")) << "\n\n";
            stream << csvField(text("类型")) << ','
                   << csvField(text("A 行")) << ','
                   << csvField(text("B 行")) << ','
                   << csvField(text("A 字节偏移")) << ','
                   << csvField(text("B 字节偏移")) << ','
                   << csvField(text("左侧预览")) << ','
                   << csvField(text("右侧预览")) << '\n';
            for (int i = 0; i < differences.size(); ++i) {
                const TextDifference& difference = differences.at(i);
                const QString kindLabel = difference.minor
                    ? differenceKindName(difference.kind) + text("（次要）")
                    : differenceKindName(difference.kind);
                stream << csvField(kindLabel) << ','
                       << csvField(optionalNumber(difference.lineA, difference.lineA)) << ','
                       << csvField(optionalNumber(difference.lineB, difference.lineB)) << ','
                       << csvField(optionalNumber(difference.lineA, difference.offsetA)) << ','
                       << csvField(optionalNumber(difference.lineB, difference.offsetB)) << ','
                       << csvField(difference.textA) << ','
                       << csvField(difference.textB) << '\n';
            }
            stream.flush();
            if (stream.status() != QTextStream::Ok) {
                if (writerError) {
                    *writerError = text("无法写入文本比较报告。请检查可用空间和文件占用情况。");
                }
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!saved) {
        if (error) {
            *error = text("无法写入文本比较报告。请检查输出目录和写入权限。");
        }
        return false;
    }
    return true;
}

QString buildTextReportHtml(const QString& leftPath,
                            const QString& rightPath,
                            const TextCompareOptions& options,
                            quint64 differencesFound,
                            bool maxDifferencesReached,
                            const QVector<TextDifference>& differences)
{
    const auto esc = [](const QString& v) { return v.toHtmlEscaped(); };
    QString html;
    QTextStream stream(&html);
    stream << QStringLiteral("<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">")
           << QStringLiteral("<title>") << esc(text("Compare 文本比较报告")) << QStringLiteral("</title>")
           << QStringLiteral("<style>"
                             "body{font-family:'Segoe UI','Microsoft YaHei UI',sans-serif;margin:20px;color:#111827;background:#fff;}"
                             "h1{font-size:18px;margin:0 0 10px;}h2{font-size:14px;margin:16px 0 8px;}"
                             "table{border-collapse:collapse;width:100%;font-size:12px;border:1px solid #cbd5e1;}"
                             "th,td{border:1px solid #e2e8f0;padding:5px 8px;text-align:left;vertical-align:top;}"
                             "th{background:#f1f5f9;font-weight:600;}"
                             ".mono{font-family:'Cascadia Mono','Consolas',monospace;white-space:pre-wrap;word-break:break-all;}"
                             "tr.mod td{background:#fff7ed;}tr.left td{background:#fef2f2;}tr.right td{background:#ecfdf5;}tr.minor td{background:#eff6ff;}"
                             "</style></head><body>");
    stream << QStringLiteral("<h1>") << esc(text("Compare 文本比较报告")) << QStringLiteral("</h1>");
    stream << QStringLiteral("<table><tbody>");
    const auto addMeta = [&](const QString& k, const QString& v) {
        stream << QStringLiteral("<tr><th style=\"width:150px\">") << esc(k)
               << QStringLiteral("</th><td class=\"mono\">") << esc(v)
               << QStringLiteral("</td></tr>");
    };
    addMeta(text("左侧文件"), leftPath);
    addMeta(text("右侧文件"), rightPath);
    addMeta(text("对齐算法"), alignModeLabel(options.alignMode));
    addMeta(text("忽略规则"),
            text("空白：%1 · 大小写：%2 · 注释：%3")
                .arg(yesNo(options.ignoreWhitespace),
                     yesNo(options.ignoreCase),
                     yesNo(options.ignoreComments)));
    addMeta(text("发现差异数"), QString::number(differencesFound));
    addMeta(text("导出差异数"), QString::number(differences.size()));
    addMeta(text("扫描完整性"),
            maxDifferencesReached && options.stopAfterMaxDifferences
                ? text("达到保留上限后提前停止，后续内容未扫描")
                : text("已完整扫描输入范围"));
    stream << QStringLiteral("</tbody></table>");

    stream << QStringLiteral("<h2>") << esc(text("差异明细")) << QStringLiteral("</h2>");
    stream << QStringLiteral("<table><thead><tr>")
           << QStringLiteral("<th>") << esc(text("类型")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << esc(text("A 行")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << esc(text("B 行")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << esc(text("左侧内容 A")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << esc(text("右侧内容 B")) << QStringLiteral("</th>")
           << QStringLiteral("</tr></thead><tbody>");
    if (differences.isEmpty()) {
        stream << QStringLiteral("<tr><td colspan=\"5\" style=\"text-align:center;color:#64748b;\">")
               << esc(text("未发现差异，两侧内容一致。")) << QStringLiteral("</td></tr>");
    } else {
        for (const TextDifference& d : differences) {
            const QString cls = d.minor ? QStringLiteral("minor")
                : (d.kind == Modified ? QStringLiteral("mod")
                   : (d.kind == LeftOnly ? QStringLiteral("left") : QStringLiteral("right")));
            const QString kindLabel = d.minor
                ? differenceKindName(d.kind) + text("（次要）")
                : differenceKindName(d.kind);
            stream << QStringLiteral("<tr class=\"") << cls << QStringLiteral("\">")
                   << QStringLiteral("<td>") << esc(kindLabel) << QStringLiteral("</td>")
                   << QStringLiteral("<td class=\"mono\">") << esc(optionalNumber(d.lineA, d.lineA)) << QStringLiteral("</td>")
                   << QStringLiteral("<td class=\"mono\">") << esc(optionalNumber(d.lineB, d.lineB)) << QStringLiteral("</td>")
                   << QStringLiteral("<td class=\"mono\">") << esc(d.textA) << QStringLiteral("</td>")
                   << QStringLiteral("<td class=\"mono\">") << esc(d.textB) << QStringLiteral("</td>")
                   << QStringLiteral("</tr>");
        }
    }
    stream << QStringLiteral("</tbody></table></body></html>\n");
    return html;
}

bool saveTextReportHtml(const QString& path,
                        const QString& leftPath,
                        const QString& rightPath,
                        const TextCompareOptions& options,
                        quint64 differencesFound,
                        bool maxDifferencesReached,
                        const QVector<TextDifference>& differences,
                        QString* error)
{
    const QByteArray bytes = buildTextReportHtml(
        leftPath, rightPath, options, differencesFound, maxDifferencesReached, differences).toUtf8();
    QString writeErr;
    const bool saved = atomicwriter::writeStream(
        path,
        [&](QIODevice& output, QString* writerError) -> bool {
            if (output.write(bytes) != bytes.size()) {
                if (writerError) {
                    *writerError = text("无法写入 HTML 文本比较报告。请检查可用空间和文件占用情况。");
                }
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!saved) {
        if (error) {
            *error = text("无法写入 HTML 文本比较报告。请检查输出目录和写入权限。");
        }
        return false;
    }
    return true;
}

} // namespace textcompare
