#include "folderreport.h"
#include "atomicdocumentwriter.h"
#include "foldersync.h"
#include "htmlreport2.h"

#include <QIODevice>
#include <QStringConverter>
#include <QTextStream>
#include <QDateTime>
#include <QTimeZone>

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

QString sizeField(qint64 size)
{
    return size < 0 ? QString() : QString::number(size);
}

QString modifiedField(qint64 modifiedMs)
{
    return modifiedMs < 0
        ? QString()
        : QDateTime::fromMSecsSinceEpoch(modifiedMs, QTimeZone::UTC)
              .toString(Qt::ISODateWithMs);
}

QString htmlEscape(const QString& value)
{
    return htmlreport2::escape(value);
}

QString statusClass(foldercompare::EntryStatus status)
{
    switch (status) {
    case foldercompare::Equal: return QStringLiteral("eq");
    case foldercompare::Different: return QStringLiteral("diff");
    case foldercompare::LeftNewer: return QStringLiteral("left");
    case foldercompare::RightNewer: return QStringLiteral("right");
    case foldercompare::LeftOnly: return QStringLiteral("left");
    case foldercompare::RightOnly: return QStringLiteral("right");
    case foldercompare::ReadError: return QStringLiteral("err");
    }
    return QStringLiteral("diff");
}

QString formatBytes(qint64 bytes)
{
    if (bytes < 0) return QStringLiteral("-");
    if (bytes < 1024) return QString::number(bytes) + QStringLiteral(" B");
    const double kib = static_cast<double>(bytes) / 1024.0;
    if (kib < 1024.0) return QString::number(kib, 'f', 2) + QStringLiteral(" KiB");
    const double mib = kib / 1024.0;
    if (mib < 1024.0) return QString::number(mib, 'f', 2) + QStringLiteral(" MiB");
    return QString::number(mib / 1024.0, 'f', 2) + QStringLiteral(" GiB");
}

} // namespace

namespace foldercompare {

bool saveFolderReportCsv(const QString& path,
                         const QString& leftRoot,
                         const QString& rightRoot,
                         const QVector<FolderEntry>& entries,
                         QString* error)
{
    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        path,
        [&leftRoot, &rightRoot, &entries](QIODevice& output, QString* streamErr) {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            stream << QChar(0xFEFF);
            stream << csvField(text("项目")) << ',' << csvField(text("值")) << '\n';
            stream << csvField(text("左侧根目录")) << ',' << csvField(leftRoot) << '\n';
            stream << csvField(text("右侧根目录")) << ',' << csvField(rightRoot) << '\n';
            stream << csvField(text("导出条目数")) << ',' << entries.size() << "\n\n";
            stream << csvField(text("状态")) << ','
                   << csvField(text("相对路径")) << ','
                   << csvField(text("左侧路径")) << ','
                   << csvField(text("右侧路径")) << ','
                   << csvField(text("左侧字节数")) << ','
                   << csvField(text("右侧字节数")) << ','
                   << csvField(text("左侧修改时间 UTC")) << ','
                   << csvField(text("右侧修改时间 UTC")) << ','
                   << csvField(text("说明")) << '\n';
            for (const FolderEntry& entry : entries) {
                stream << csvField(statusName(entry.status)) << ','
                       << csvField(entry.relativePath) << ','
                       << csvField(entry.leftPath) << ','
                       << csvField(entry.rightPath) << ','
                       << csvField(sizeField(entry.leftSize)) << ','
                       << csvField(sizeField(entry.rightSize)) << ','
                       << csvField(modifiedField(entry.leftModifiedMs)) << ','
                       << csvField(modifiedField(entry.rightModifiedMs)) << ','
                       << csvField(entry.detail) << '\n';
            }
            stream.flush();
            if (stream.status() != QTextStream::Ok) {
                if (streamErr) *streamErr = text("写入流失败。");
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!ok) {
        if (error) *error = text("无法保存文件夹报告：") + writeErr;
        return false;
    }
    return true;
}

QString buildFolderReportHtml(const QString& leftRoot,
                              const QString& rightRoot,
                              const QVector<FolderEntry>& entries)
{
    int countEqual = 0;
    int countDiff = 0;
    int countLeft = 0;
    int countRight = 0;
    int countErr = 0;
    for (const FolderEntry& entry : entries) {
        switch (entry.status) {
        case Equal: ++countEqual; break;
        case Different:
        case LeftNewer:
        case RightNewer: ++countDiff; break;
        case LeftOnly: ++countLeft; break;
        case RightOnly: ++countRight; break;
        case ReadError: ++countErr; break;
        }
    }

    htmlreport2::ReportShell shell;
    shell.title = text("Compare 文件夹比较报告");
    shell.subtitle = text("交互式离线报告 · 支持浅/深色切换、折叠相同行、搜索过滤、差异跳转（F7/F8）与一键复制");
    shell.hasEqualRows = countEqual > 0;
    shell.meta = {
        {text("左侧根目录"), leftRoot},
        {text("右侧根目录"), rightRoot},
        {text("生成时间 (UTC)"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}
    };
    shell.stats = {
        {text("导出总数"), QString::number(entries.size()), QString()},
        {text("不同"), QString::number(countDiff), QStringLiteral("diff")},
        {text("仅左侧"), QString::number(countLeft), QStringLiteral("left")},
        {text("仅右侧"), QString::number(countRight), QStringLiteral("right")},
        {text("相同"), QString::number(countEqual), QStringLiteral("eq")},
        {text("读取错误"), QString::number(countErr), QStringLiteral("err")}
    };
    shell.filters = {
        {QStringLiteral("all"), text("全部"), true},
        {QStringLiteral("changed"), text("仅差异"), false},
        {QStringLiteral("left"), text("仅左侧"), false},
        {QStringLiteral("right"), text("仅右侧"), false},
        {QStringLiteral("eq"), text("相同"), false}
    };

    QString body;
    QTextStream stream(&body);
    stream << QStringLiteral("<div class=\"table-wrap\"><table><thead><tr>")
           << QStringLiteral("<th>") << htmlEscape(text("状态")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << htmlEscape(text("相对路径")) << QStringLiteral("</th>")
           << QStringLiteral("<th class=\"num\">") << htmlEscape(text("左侧大小")) << QStringLiteral("</th>")
           << QStringLiteral("<th class=\"num\">") << htmlEscape(text("右侧大小")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << htmlEscape(text("左侧修改时间 (UTC)")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << htmlEscape(text("右侧修改时间 (UTC)")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << htmlEscape(text("同步建议")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << htmlEscape(text("说明")) << QStringLiteral("</th>")
           << QStringLiteral("<th class=\"copy-col\">") << htmlEscape(text("操作")) << QStringLiteral("</th>")
           << QStringLiteral("</tr></thead><tbody id=\"rows\">");

    for (const FolderEntry& entry : entries) {
        const QString cls = statusClass(entry.status);
        const QString leftMod = modifiedField(entry.leftModifiedMs);
        const QString rightMod = modifiedField(entry.rightModifiedMs);
        const QString syncText = foldersync::actionName(foldersync::recommendedAction(entry));
        stream << QStringLiteral("<tr class=\"") << cls << QStringLiteral("\" data-k=\"") << cls << QStringLiteral("\">")
               << QStringLiteral("<td><span class=\"badge\">") << htmlEscape(statusName(entry.status)) << QStringLiteral("</span></td>")
               << QStringLiteral("<td class=\"mono\">") << htmlEscape(entry.relativePath) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"mono num\">") << htmlEscape(formatBytes(entry.leftSize)) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"mono num\">") << htmlEscape(formatBytes(entry.rightSize)) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"mono\">") << htmlEscape(leftMod.isEmpty() ? QStringLiteral("-") : leftMod) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"mono\">") << htmlEscape(rightMod.isEmpty() ? QStringLiteral("-") : rightMod) << QStringLiteral("</td>")
               << QStringLiteral("<td>") << htmlEscape(syncText) << QStringLiteral("</td>")
               << QStringLiteral("<td>") << htmlEscape(entry.detail) << QStringLiteral("</td>")
               << QStringLiteral("<td class=\"copy-col\"><button type=\"button\" class=\"btn btn-copy\" data-copy-row>复制</button></td>")
               << QStringLiteral("</tr>\n");
    }

    stream << QStringLiteral("</tbody></table></div>");
    shell.bodyHtml = body;
    shell.footerNote = text("提示：按 F8 / F7 或 Alt+↓ / Alt+↑ 可在差异间快速跳转；本报告为单文件离线 HTML，无需联网。");
    return htmlreport2::render(shell);
}

bool saveFolderReportHtml(const QString& path,
                          const QString& leftRoot,
                          const QString& rightRoot,
                          const QVector<FolderEntry>& entries,
                          QString* error)
{
    QString writeErr;
    if (!atomicwriter::writeBytes(path, buildFolderReportHtml(leftRoot, rightRoot, entries).toUtf8(), &writeErr)) {
        if (error) *error = text("无法写入文件夹 HTML 报告：") + writeErr;
        return false;
    }
    return true;
}

} // namespace foldercompare
