#include "folderreport.h"
#include "atomicdocumentwriter.h"
#include "foldersync.h"

#include <QIODevice>
#include <QStringConverter>
#include <QTextStream>
#include <QDateTime>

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
        : QDateTime::fromMSecsSinceEpoch(modifiedMs, Qt::UTC)
              .toString(Qt::ISODateWithMs);
}

QString htmlEscape(const QString& value)
{
    QString out;
    out.reserve(value.size() + 16);
    for (QChar ch : value) {
        switch (ch.unicode()) {
        case '&': out += QLatin1String("&amp;"); break;
        case '<': out += QLatin1String("&lt;"); break;
        case '>': out += QLatin1String("&gt;"); break;
        case '"': out += QLatin1String("&quot;"); break;
        case '\'': out += QLatin1String("&#39;"); break;
        default: out += ch; break;
        }
    }
    return out;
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

    QString html;
    QTextStream stream(&html);
    stream << QStringLiteral("<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">")
           << QStringLiteral("<title>") << htmlEscape(text("Compare 文件夹比较报告")) << QStringLiteral("</title>")
           << QStringLiteral("<style>"
                             "body{font-family:'Segoe UI','Microsoft YaHei UI',sans-serif;margin:24px;color:#111827;background:#f8fafc;}"
                             "h1{font-size:20px;margin:0 0 12px;}"
                             ".meta{background:#fff;border:1px solid #e2e8f0;border-radius:10px;padding:12px 16px;margin-bottom:16px;font-size:13px;line-height:1.7;}"
                             ".cards{display:flex;flex-wrap:wrap;gap:10px;margin-bottom:16px;}"
                             ".card{background:#fff;border:1px solid #e2e8f0;border-radius:10px;padding:10px 14px;min-width:110px;}"
                             ".card .n{font-size:20px;font-weight:700;margin-top:2px;}"
                             ".card .k{font-size:12px;color:#64748b;}"
                             ".filters{display:flex;gap:8px;margin-bottom:12px;flex-wrap:wrap;}"
                             ".filters button{border:1px solid #cbd5e1;background:#fff;border-radius:6px;padding:5px 12px;cursor:pointer;font-size:13px;}"
                             ".filters button.active{background:#0f6cbd;color:#fff;border-color:#0f6cbd;}"
                             "table{width:100%;border-collapse:collapse;background:#fff;border:1px solid #e2e8f0;font-size:13px;}"
                             "th,td{border-bottom:1px solid #e2e8f0;padding:7px 10px;text-align:left;vertical-align:top;}"
                             "th{background:#f1f5f9;font-weight:600;position:sticky;top:0;}"
                             ".mono{font-family:'Cascadia Mono','Consolas',monospace;font-size:12px;white-space:nowrap;}"
                             ".num{text-align:right;}"
                             ".badge{display:inline-block;padding:2px 8px;border-radius:999px;font-size:12px;font-weight:600;white-space:nowrap;}"
                             ".eq .badge{background:#dcfce7;color:#166534;}"
                             ".diff .badge{background:#fee2e2;color:#991b1b;}"
                             ".left .badge{background:#ede9fe;color:#5b21b6;}"
                             ".right .badge{background:#e0f2fe;color:#075985;}"
                             ".err .badge{background:#fef3c7;color:#92400e;}"
                             "tr.diff{background:#fff7f7;}tr.left{background:#faf5ff;}tr.right{background:#f0f9ff;}tr.err{background:#fffbeb;}"
                             "@media print{.filters{display:none;}body{margin:8px;background:#fff;}}"
                             "</style></head><body>");

    stream << QStringLiteral("<h1>") << htmlEscape(text("Compare 文件夹比较报告")) << QStringLiteral("</h1>");
    stream << QStringLiteral("<div class=\"meta\">")
           << QStringLiteral("<div><strong>") << htmlEscape(text("左侧根目录：")) << QStringLiteral("</strong>")
           << htmlEscape(leftRoot) << QStringLiteral("</div>")
           << QStringLiteral("<div><strong>") << htmlEscape(text("右侧根目录：")) << QStringLiteral("</strong>")
           << htmlEscape(rightRoot) << QStringLiteral("</div>")
           << QStringLiteral("<div><strong>") << htmlEscape(text("生成时间 (UTC)：")) << QStringLiteral("</strong>")
           << htmlEscape(QDateTime::currentDateTimeUtc().toString(Qt::ISODate)) << QStringLiteral("</div>")
           << QStringLiteral("</div>");

    stream << QStringLiteral("<div class=\"cards\">")
           << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("导出总数")) << QStringLiteral("</div><div class=\"n\">") << entries.size() << QStringLiteral("</div></div>")
           << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("不同")) << QStringLiteral("</div><div class=\"n\">") << countDiff << QStringLiteral("</div></div>")
           << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("仅左侧")) << QStringLiteral("</div><div class=\"n\">") << countLeft << QStringLiteral("</div></div>")
           << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("仅右侧")) << QStringLiteral("</div><div class=\"n\">") << countRight << QStringLiteral("</div></div>")
           << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("相同")) << QStringLiteral("</div><div class=\"n\">") << countEqual << QStringLiteral("</div></div>")
           << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("读取错误")) << QStringLiteral("</div><div class=\"n\">") << countErr << QStringLiteral("</div></div>")
           << QStringLiteral("</div>");

    stream << QStringLiteral("<div class=\"filters\">")
           << QStringLiteral("<button class=\"active\" onclick=\"flt('all',this)\">") << htmlEscape(text("全部")) << QStringLiteral("</button>")
           << QStringLiteral("<button onclick=\"flt('changed',this)\">") << htmlEscape(text("仅差异")) << QStringLiteral("</button>")
           << QStringLiteral("<button onclick=\"flt('left',this)\">") << htmlEscape(text("仅左侧")) << QStringLiteral("</button>")
           << QStringLiteral("<button onclick=\"flt('right',this)\">") << htmlEscape(text("仅右侧")) << QStringLiteral("</button>")
           << QStringLiteral("<button onclick=\"flt('eq',this)\">") << htmlEscape(text("相同")) << QStringLiteral("</button>")
           << QStringLiteral("</div>");

    stream << QStringLiteral("<table><thead><tr>")
           << QStringLiteral("<th>") << htmlEscape(text("状态")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << htmlEscape(text("相对路径")) << QStringLiteral("</th>")
           << QStringLiteral("<th class=\"num\">") << htmlEscape(text("左侧大小")) << QStringLiteral("</th>")
           << QStringLiteral("<th class=\"num\">") << htmlEscape(text("右侧大小")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << htmlEscape(text("左侧修改时间 (UTC)")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << htmlEscape(text("右侧修改时间 (UTC)")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << htmlEscape(text("同步建议")) << QStringLiteral("</th>")
           << QStringLiteral("<th>") << htmlEscape(text("说明")) << QStringLiteral("</th>")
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
               << QStringLiteral("</tr>\n");
    }

    stream << QStringLiteral("</tbody></table>"
                             "<script>"
                             "function flt(mode,btn){"
                             "document.querySelectorAll('.filters button').forEach(b=>b.classList.remove('active'));"
                             "btn.classList.add('active');"
                             "document.querySelectorAll('#rows tr').forEach(tr=>{"
                             "var k=tr.getAttribute('data-k');"
                             "tr.style.display=(mode==='all'||(mode==='changed'&&k!=='eq')||mode===k)?'':'none';"
                             "});}"
                             "</script></body></html>");
    return html;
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
