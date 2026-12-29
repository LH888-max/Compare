#include "textreport.h"

#include "atomicdocumentwriter.h"
#include "htmlreport2.h"
#include "i18n.h"

#include <QDateTime>
#include <QIODevice>
#include <QStringConverter>
#include <QTextStream>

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
            stream << csvField(i18n::tr("项目")) << ',' << csvField(i18n::tr("值")) << '\n';
            stream << csvField(i18n::tr("左侧文件")) << ',' << csvField(leftPath) << '\n';
            stream << csvField(i18n::tr("右侧文件")) << ',' << csvField(rightPath) << '\n';
            stream << csvField(i18n::tr("忽略空白")) << ',' << csvField(yesNo(options.ignoreWhitespace)) << '\n';
            stream << csvField(i18n::tr("忽略大小写")) << ',' << csvField(yesNo(options.ignoreCase)) << '\n';
            stream << csvField(i18n::tr("忽略注释")) << ',' << csvField(yesNo(options.ignoreComments)) << '\n';
            stream << csvField(i18n::tr("对齐算法")) << ',' << csvField(alignModeLabel(options.alignMode)) << '\n';
            stream << csvField(i18n::tr("发现差异数")) << ',' << differencesFound << '\n';
            stream << csvField(i18n::tr("导出差异数")) << ',' << differences.size() << '\n';
            stream << csvField(i18n::tr("达到差异上限")) << ','
                   << csvField(yesNo(maxDifferencesReached)) << '\n';
            stream << csvField(i18n::tr("扫描完整性")) << ','
                   << csvField(maxDifferencesReached && options.stopAfterMaxDifferences
                                   ? i18n::tr("达到保留上限后提前停止，后续内容未扫描")
                                   : i18n::tr("已完整扫描输入范围")) << "\n\n";
            stream << csvField(i18n::tr("类型")) << ','
                   << csvField(i18n::tr("A 行")) << ','
                   << csvField(i18n::tr("B 行")) << ','
                   << csvField(i18n::tr("A 字节偏移")) << ','
                   << csvField(i18n::tr("B 字节偏移")) << ','
                   << csvField(i18n::tr("左侧预览")) << ','
                   << csvField(i18n::tr("右侧预览")) << '\n';
            for (int i = 0; i < differences.size(); ++i) {
                const TextDifference& difference = differences.at(i);
                const QString kindLabel = difference.minor
                    ? differenceKindName(difference.kind) + i18n::tr("（次要）")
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
                    *writerError = i18n::tr("无法写入文本比较报告。请检查可用空间和文件占用情况。");
                }
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!saved) {
        if (error) {
            *error = i18n::tr("无法写入文本比较报告。请检查输出目录和写入权限。");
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
    shell.title = i18n::tr("Compare 文本比较报告");
    shell.subtitle = i18n::tr("交互式离线报告 · 支持浅/深色切换、搜索过滤、差异跳转（F7/F8）与一键复制");
    shell.meta = {
        {i18n::tr("左侧文件"), leftPath},
        {i18n::tr("右侧文件"), rightPath},
        {i18n::tr("对齐算法"), alignModeLabel(options.alignMode)},
        {i18n::tr("忽略规则"),
         i18n::tr("空白：%1 · 大小写：%2 · 注释：%3")
             .arg(yesNo(options.ignoreWhitespace),
                  yesNo(options.ignoreCase),
                  yesNo(options.ignoreComments))},
        {i18n::tr("扫描完整性"),
         maxDifferencesReached && options.stopAfterMaxDifferences
             ? i18n::tr("达到保留上限后提前停止，后续内容未扫描")
             : i18n::tr("已完整扫描输入范围")},
        {i18n::tr("生成时间 (UTC)"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}
    };
    shell.stats = {
        {i18n::tr("发现差异数"), QString::number(differencesFound), QStringLiteral("diff")},
        {i18n::tr("导出差异数"), QString::number(differences.size()), QString()},
        {i18n::tr("修改"), QString::number(countMod), QStringLiteral("mod")},
        {i18n::tr("仅左侧"), QString::number(countLeft), QStringLiteral("left")},
        {i18n::tr("仅右侧"), QString::number(countRight), QStringLiteral("right")},
        {i18n::tr("已移动"), QString::number(countMoved), QString()},
        {i18n::tr("次要差异"), QString::number(countMinor), QString()}
    };
    shell.filters = {
        {QStringLiteral("all"), i18n::tr("全部"), true},
        {QStringLiteral("mod"), i18n::tr("修改"), false},
        {QStringLiteral("left"), i18n::tr("仅左侧"), false},
        {QStringLiteral("right"), i18n::tr("仅右侧"), false},
        {QStringLiteral("minor"), i18n::tr("次要"), false}
    };

    QString body;
    QTextStream s(&body);
    s << QStringLiteral("<div class=\"table-wrap\"><table><thead><tr>")
      << QStringLiteral("<th>") << htmlreport2::escape(i18n::tr("类型")) << QStringLiteral("</th>")
      << QStringLiteral("<th class=\"num\">") << htmlreport2::escape(i18n::tr("A 行")) << QStringLiteral("</th>")
      << QStringLiteral("<th class=\"num\">") << htmlreport2::escape(i18n::tr("B 行")) << QStringLiteral("</th>")
      << QStringLiteral("<th>") << htmlreport2::escape(i18n::tr("左侧内容 A")) << QStringLiteral("</th>")
      << QStringLiteral("<th>") << htmlreport2::escape(i18n::tr("右侧内容 B")) << QStringLiteral("</th>")
      << QStringLiteral("<th class=\"copy-col\">") << htmlreport2::escape(i18n::tr("操作")) << QStringLiteral("</th>")
      << QStringLiteral("</tr></thead><tbody id=\"rows\">");
    if (differences.isEmpty()) {
        s << QStringLiteral("<tr><td colspan=\"6\" style=\"text-align:center;color:var(--text-muted);padding:18px;\">")
          << htmlreport2::escape(i18n::tr("未发现差异，两侧内容一致。")) << QStringLiteral("</td></tr>");
    } else {
        for (const TextDifference& d : differences) {
            const QString cls = d.minor ? QStringLiteral("minor")
                : (d.kind == Modified ? QStringLiteral("mod")
                   : (d.kind == LeftOnly ? QStringLiteral("left") : QStringLiteral("right")));
            QString kindLabel = d.minor
                ? differenceKindName(d.kind) + i18n::tr("（次要）")
                : differenceKindName(d.kind);
            if (d.moved) {
                const QString moveTag = d.movedModified
                    ? i18n::tr(" · 移动并修改#%1↔L%2").arg(d.movedBlockId).arg(d.movedPairLine)
                    : i18n::tr(" · 已移动#%1↔L%2").arg(d.movedBlockId).arg(d.movedPairLine);
                kindLabel += moveTag;
            }
            s << QStringLiteral("<tr class=\"") << cls << QStringLiteral("\" data-k=\"") << cls << QStringLiteral("\">")
              << QStringLiteral("<td><span class=\"badge\">") << htmlreport2::escape(kindLabel) << QStringLiteral("</span></td>")
              << QStringLiteral("<td class=\"mono num\">") << htmlreport2::escape(optionalNumber(d.lineA, d.lineA)) << QStringLiteral("</td>")
              << QStringLiteral("<td class=\"mono num\">") << htmlreport2::escape(optionalNumber(d.lineB, d.lineB)) << QStringLiteral("</td>")
              << QStringLiteral("<td class=\"mono\">") << htmlreport2::escape(d.textA) << QStringLiteral("</td>")
              << QStringLiteral("<td class=\"mono\">") << htmlreport2::escape(d.textB) << QStringLiteral("</td>")
              << i18n::tr("<td class=\"copy-col\"><button type=\"button\" class=\"btn btn-copy\" data-copy-row>复制</button></td>")
              << QStringLiteral("</tr>\n");
        }
    }
    s << QStringLiteral("</tbody></table></div>");
    shell.bodyHtml = body;
    shell.footerNote = i18n::tr("提示：按 F8 / F7 或 Alt+↓ / Alt+↑ 可在差异间快速跳转；本报告为单文件离线 HTML，无需联网。");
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
                    *writerError = i18n::tr("无法写入 HTML 文本比较报告。请检查可用空间和文件占用情况。");
                }
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!saved) {
        if (error) {
            *error = i18n::tr("无法写入 HTML 文本比较报告。请检查输出目录和写入权限。");
        }
        return false;
    }
    return true;
}

} // namespace textcompare
