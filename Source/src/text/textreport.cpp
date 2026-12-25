#include "textreport.h"

#include "atomicdocumentwriter.h"
#include "htmlreport2.h"

#include <QDateTime>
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
    int countMod = 0, countLeft = 0, countRight = 0, countMinor = 0, countMoved = 0;
    for (const TextDifference& d : differences) {
        if (d.moved) ++countMoved;
        if (d.minor) ++countMinor;
        else if (d.kind == Modified) ++countMod;
        else if (d.kind == LeftOnly) ++countLeft;
        else if (d.kind == RightOnly) ++countRight;
    }

    htmlreport2::ReportShell shell;
    shell.title = text("Compare 文本比较报告");
    shell.subtitle = text("交互式离线报告 · 支持浅/深色切换、搜索过滤、差异跳转（F7/F8）与一键复制");
    shell.meta = {
        {text("左侧文件"), leftPath},
        {text("右侧文件"), rightPath},
        {text("对齐算法"), alignModeLabel(options.alignMode)},
        {text("忽略规则"),
         text("空白：%1 · 大小写：%2 · 注释：%3")
             .arg(yesNo(options.ignoreWhitespace),
                  yesNo(options.ignoreCase),
                  yesNo(options.ignoreComments))},
        {text("扫描完整性"),
         maxDifferencesReached && options.stopAfterMaxDifferences
             ? text("达到保留上限后提前停止，后续内容未扫描")
             : text("已完整扫描输入范围")},
        {text("生成时间 (UTC)"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}
    };
    shell.stats = {
        {text("发现差异数"), QString::number(differencesFound), QStringLiteral("diff")},
        {text("导出差异数"), QString::number(differences.size()), QString()},
        {text("修改"), QString::number(countMod), QStringLiteral("mod")},
        {text("仅左侧"), QString::number(countLeft), QStringLiteral("left")},
        {text("仅右侧"), QString::number(countRight), QStringLiteral("right")},
        {text("已移动"), QString::number(countMoved), QString()},
        {text("次要差异"), QString::number(countMinor), QString()}
    };
    shell.filters = {
        {QStringLiteral("all"), text("全部"), true},
        {QStringLiteral("mod"), text("修改"), false},
        {QStringLiteral("left"), text("仅左侧"), false},
        {QStringLiteral("right"), text("仅右侧"), false},
        {QStringLiteral("minor"), text("次要"), false}
    };

    QString body;
    QTextStream s(&body);
    s << QStringLiteral("<div class=\"table-wrap\"><table><thead><tr>")
      << QStringLiteral("<th>") << htmlreport2::escape(text("类型")) << QStringLiteral("</th>")
      << QStringLiteral("<th class=\"num\">") << htmlreport2::escape(text("A 行")) << QStringLiteral("</th>")
      << QStringLiteral("<th class=\"num\">") << htmlreport2::escape(text("B 行")) << QStringLiteral("</th>")
      << QStringLiteral("<th>") << htmlreport2::escape(text("左侧内容 A")) << QStringLiteral("</th>")
      << QStringLiteral("<th>") << htmlreport2::escape(text("右侧内容 B")) << QStringLiteral("</th>")
      << QStringLiteral("<th class=\"copy-col\">") << htmlreport2::escape(text("操作")) << QStringLiteral("</th>")
      << QStringLiteral("</tr></thead><tbody id=\"rows\">");
    if (differences.isEmpty()) {
        s << QStringLiteral("<tr><td colspan=\"6\" style=\"text-align:center;color:var(--text-muted);padding:18px;\">")
          << htmlreport2::escape(text("未发现差异，两侧内容一致。")) << QStringLiteral("</td></tr>");
    } else {
        for (const TextDifference& d : differences) {
            const QString cls = d.minor ? QStringLiteral("minor")
                : (d.kind == Modified ? QStringLiteral("mod")
                   : (d.kind == LeftOnly ? QStringLiteral("left") : QStringLiteral("right")));
            QString kindLabel = d.minor
                ? differenceKindName(d.kind) + text("（次要）")
                : differenceKindName(d.kind);
            if (d.moved) {
                const QString moveTag = d.movedModified
                    ? text(" · 移动并修改#%1↔L%2").arg(d.movedBlockId).arg(d.movedPairLine)
                    : text(" · 已移动#%1↔L%2").arg(d.movedBlockId).arg(d.movedPairLine);
                kindLabel += moveTag;
            }
            s << QStringLiteral("<tr class=\"") << cls << QStringLiteral("\" data-k=\"") << cls << QStringLiteral("\">")
              << QStringLiteral("<td><span class=\"badge\">") << htmlreport2::escape(kindLabel) << QStringLiteral("</span></td>")
              << QStringLiteral("<td class=\"mono num\">") << htmlreport2::escape(optionalNumber(d.lineA, d.lineA)) << QStringLiteral("</td>")
              << QStringLiteral("<td class=\"mono num\">") << htmlreport2::escape(optionalNumber(d.lineB, d.lineB)) << QStringLiteral("</td>")
              << QStringLiteral("<td class=\"mono\">") << htmlreport2::escape(d.textA) << QStringLiteral("</td>")
              << QStringLiteral("<td class=\"mono\">") << htmlreport2::escape(d.textB) << QStringLiteral("</td>")
              << QStringLiteral("<td class=\"copy-col\"><button type=\"button\" class=\"btn btn-copy\" data-copy-row>复制</button></td>")
              << QStringLiteral("</tr>\n");
        }
    }
    s << QStringLiteral("</tbody></table></div>");
    shell.bodyHtml = body;
    shell.footerNote = text("提示：按 F8 / F7 或 Alt+↓ / Alt+↑ 可在差异间快速跳转；本报告为单文件离线 HTML，无需联网。");
    return htmlreport2::render(shell);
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
