#include "folderpatch.h"

#include "atomicdocumentwriter.h"
#include "foldersync.h"
#include "textpatch.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QTextStream>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

bool isBinarySample(const QString& path)
{
    if (path.isEmpty()) return false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray sample = f.read(8192);
    if (sample.size() >= 2) {
        const unsigned char b0 = static_cast<unsigned char>(sample.at(0));
        const unsigned char b1 = static_cast<unsigned char>(sample.at(1));
        if ((b0 == 0xFF && b1 == 0xFE) || (b0 == 0xFE && b1 == 0xFF)) {
            return false; // UTF-16 BOM text
        }
    }
    return sample.contains('\0');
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

QString modifiedField(qint64 modifiedMs)
{
    return modifiedMs < 0
        ? QStringLiteral("-")
        : QDateTime::fromMSecsSinceEpoch(modifiedMs, Qt::UTC).toString(Qt::ISODateWithMs);
}

bool isVirtualOrNonFile(const foldercompare::FolderEntry& entry)
{
    return entry.isDirectory
        || entry.relativePath.contains(QLatin1String("::"))
        || entry.leftPath.contains(QLatin1String("::"))
        || entry.rightPath.contains(QLatin1String("::"));
}

} // namespace

namespace foldercompare {

FolderPatchSummary buildFolderUnifiedPatch(const QVector<FolderEntry>& entries,
                                           const FolderPatchOptions& options,
                                           CancelCallback shouldCancel)
{
    FolderPatchSummary summary;
    const qint64 maxBytes = qMax<qint64>(1024, options.maxFileBytes);
    const int maxFiles = qMax(1, options.maxFiles);

    QString combined;
    for (const FolderEntry& entry : entries) {
        if (shouldCancel && shouldCancel()) {
            summary.canceled = true;
            summary.error = text("导出多文件补丁已取消。");
            return summary;
        }
        if (isVirtualOrNonFile(entry) || entry.status == ReadError) {
            continue;
        }
        if (entry.status == Equal) {
            ++summary.skippedEqualFiles;
            continue;
        }
        const bool isOneSided = (entry.status == LeftOnly || entry.status == RightOnly);
        if (isOneSided && !options.includeOneSided) {
            continue;
        }
        if (summary.patchedFiles >= maxFiles) {
            break;
        }
        if ((entry.leftSize > maxBytes) || (entry.rightSize > maxBytes)) {
            ++summary.skippedLargeFiles;
            continue;
        }
        if (isBinarySample(entry.leftPath) || isBinarySample(entry.rightPath)) {
            ++summary.skippedBinaryFiles;
            continue;
        }

        textpatch::PatchOptions pOpts;
        pOpts.contextLines = options.contextLines;
        pOpts.leftLabel = entry.leftPath.isEmpty()
            ? QStringLiteral("/dev/null")
            : (QStringLiteral("a/") + entry.relativePath);
        pOpts.rightLabel = entry.rightPath.isEmpty()
            ? QStringLiteral("/dev/null")
            : (QStringLiteral("b/") + entry.relativePath);

        QString filePatch;
        QString patchErr;
        if (!textpatch::buildUnifiedPatchFromFiles(
                entry.leftPath, entry.rightPath, pOpts, &filePatch, &patchErr)) {
            ++summary.skippedBinaryFiles;
            continue;
        }
        if (filePatch.isEmpty()) {
            ++summary.skippedEqualFiles;
            continue;
        }
        if (!combined.isEmpty() && !combined.endsWith(QLatin1Char('\n'))) {
            combined.append(QLatin1Char('\n'));
        }
        combined.append(QStringLiteral("diff --git a/%1 b/%1\n").arg(entry.relativePath));
        combined.append(filePatch);
        ++summary.patchedFiles;
    }

    summary.patchText = combined;
    summary.ok = true;
    return summary;
}

bool saveFolderUnifiedPatch(const QString& patchPath,
                            const QVector<FolderEntry>& entries,
                            const FolderPatchOptions& options,
                            FolderPatchSummary* summaryOut,
                            QString* error,
                            CancelCallback shouldCancel)
{
    const FolderPatchSummary summary = buildFolderUnifiedPatch(entries, options, shouldCancel);
    if (summaryOut) *summaryOut = summary;
    if (!summary.ok) {
        if (error) *error = summary.error;
        return false;
    }
    if (summary.patchText.isEmpty()) {
        if (error) *error = text("所选文件夹结果中没有可生成补丁的文本文件差异。");
        return false;
    }
    return atomicwriter::writeBytes(patchPath, summary.patchText.toUtf8(), error);
}

CascadeHtmlSummary buildFolderCascadeReportHtml(const QString& leftRoot,
                                                const QString& rightRoot,
                                                const QVector<FolderEntry>& entries,
                                                const CascadeHtmlOptions& options,
                                                CancelCallback shouldCancel)
{
    CascadeHtmlSummary summary;
    const qint64 maxBytes = qMax<qint64>(1024, options.maxFileBytes);
    const int maxFiles = qMax(1, options.maxDiffFiles);
    const int maxLines = qMax(20, options.maxDiffLinesPerFile);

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

    struct EmbeddedDiff {
        QString anchorId;
        QString relPath;
        EntryStatus status;
        QStringList diffLines;
        bool truncated = false;
    };
    QVector<EmbeddedDiff> embedded;
    QHash<int, QString> rowAnchors;

    for (int i = 0; i < entries.size(); ++i) {
        if (shouldCancel && shouldCancel()) {
            summary.canceled = true;
            summary.error = text("生成级联 HTML 报告已取消。");
            return summary;
        }
        const FolderEntry& entry = entries.at(i);
        if (isVirtualOrNonFile(entry) || !isDifferentStatus(entry.status)) {
            continue;
        }
        if (embedded.size() >= maxFiles) {
            break;
        }
        if (entry.leftSize > maxBytes || entry.rightSize > maxBytes) {
            ++summary.skippedLargeFiles;
            continue;
        }
        if (isBinarySample(entry.leftPath) || isBinarySample(entry.rightPath)) {
            ++summary.skippedBinaryFiles;
            continue;
        }
        textpatch::PatchOptions pOpts;
        pOpts.contextLines = options.contextLines;
        pOpts.leftLabel = QStringLiteral("a/") + entry.relativePath;
        pOpts.rightLabel = QStringLiteral("b/") + entry.relativePath;
        QString filePatch;
        if (!textpatch::buildUnifiedPatchFromFiles(entry.leftPath, entry.rightPath, pOpts, &filePatch)
            || filePatch.isEmpty()) {
            continue;
        }
        QStringList lines = filePatch.split(QLatin1Char('\n'));
        if (!lines.isEmpty() && lines.last().isEmpty()) {
            lines.removeLast();
        }
        bool trunc = false;
        if (lines.size() > maxLines) {
            lines = lines.mid(0, maxLines);
            trunc = true;
            ++summary.truncatedFiles;
        }
        const QString anchor = QStringLiteral("diff-%1").arg(embedded.size() + 1);
        rowAnchors.insert(i, anchor);
        embedded.append({anchor, entry.relativePath, entry.status, lines, trunc});
    }
    summary.embeddedFileDiffs = embedded.size();

    QString html;
    QTextStream s(&html);
    s << QStringLiteral("<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">")
      << QStringLiteral("<title>") << htmlEscape(text("Compare 文件夹级联比较报告")) << QStringLiteral("</title>")
      << QStringLiteral("<style>"
                        "body{font-family:'Segoe UI','Microsoft YaHei UI',sans-serif;margin:24px;color:#111827;background:#f8fafc;}"
                        "h1{font-size:20px;margin:0 0 12px;}h2{font-size:16px;margin:24px 0 10px;}"
                        ".meta,.card{background:#fff;border:1px solid #e2e8f0;border-radius:10px;}"
                        ".meta{padding:12px 16px;margin-bottom:16px;font-size:13px;line-height:1.7;}"
                        ".cards{display:flex;flex-wrap:wrap;gap:10px;margin-bottom:16px;}"
                        ".card{padding:10px 14px;min-width:110px;}.card .n{font-size:20px;font-weight:700;}.card .k{font-size:12px;color:#64748b;}"
                        ".toolbar{display:flex;gap:8px;margin-bottom:12px;flex-wrap:wrap;}"
                        ".toolbar button{border:1px solid #cbd5e1;background:#fff;border-radius:6px;padding:5px 12px;cursor:pointer;font-size:13px;}"
                        ".toolbar button.active{background:#0f6cbd;color:#fff;border-color:#0f6cbd;}"
                        "table{width:100%;border-collapse:collapse;background:#fff;border:1px solid #e2e8f0;font-size:13px;}"
                        "th,td{border-bottom:1px solid #e2e8f0;padding:7px 10px;text-align:left;vertical-align:top;}"
                        "th{background:#f1f5f9;font-weight:600;}"
                        ".mono{font-family:'Cascadia Mono','Consolas',monospace;font-size:12px;}"
                        ".num{text-align:right;white-space:nowrap;}"
                        ".badge{display:inline-block;padding:2px 8px;border-radius:999px;font-size:12px;font-weight:600;white-space:nowrap;}"
                        ".eq .badge{background:#dcfce7;color:#166534;}.diff .badge{background:#fee2e2;color:#991b1b;}"
                        ".left .badge{background:#ede9fe;color:#5b21b6;}.right .badge{background:#e0f2fe;color:#075985;}"
                        ".err .badge{background:#fef3c7;color:#92400e;}"
                        "details.filediff{background:#fff;border:1px solid #e2e8f0;border-radius:8px;margin-bottom:12px;overflow:hidden;}"
                        "details.filediff summary{padding:9px 14px;background:#f1f5f9;font-weight:600;cursor:pointer;font-size:13px;}"
                        "pre.udiff{margin:0;padding:8px 0;overflow-x:auto;font-family:'Cascadia Mono','Consolas',monospace;font-size:12px;line-height:1.5;}"
                        ".dl{display:block;padding:0 12px;white-space:pre;}"
                        ".dl.add{background:#dcfce7;color:#14532d;}.dl.del{background:#fee2e2;color:#7f1d1d;}"
                        ".dl.hunk{background:#e0f2fe;color:#0c4a6e;font-weight:600;}.dl.hdr{color:#64748b;}"
                        ".trunc{padding:6px 12px;background:#fef3c7;color:#92400e;font-size:12px;}"
                        "a.jump{color:#0f6cbd;text-decoration:none;}a.jump:hover{text-decoration:underline;}"
                        "</style></head><body>");

    s << QStringLiteral("<h1>") << htmlEscape(text("Compare 文件夹级联比较报告")) << QStringLiteral("</h1>")
      << QStringLiteral("<div class=\"meta\">")
      << QStringLiteral("<div><strong>") << htmlEscape(text("左侧根目录：")) << QStringLiteral("</strong>") << htmlEscape(leftRoot) << QStringLiteral("</div>")
      << QStringLiteral("<div><strong>") << htmlEscape(text("右侧根目录：")) << QStringLiteral("</strong>") << htmlEscape(rightRoot) << QStringLiteral("</div>")
      << QStringLiteral("<div><strong>") << htmlEscape(text("生成时间 (UTC)：")) << QStringLiteral("</strong>") << htmlEscape(QDateTime::currentDateTimeUtc().toString(Qt::ISODate)) << QStringLiteral("</div>")
      << QStringLiteral("</div>");

    s << QStringLiteral("<div class=\"cards\">")
      << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("总条目")) << QStringLiteral("</div><div class=\"n\">") << entries.size() << QStringLiteral("</div></div>")
      << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("内容不同")) << QStringLiteral("</div><div class=\"n\">") << countDiff << QStringLiteral("</div></div>")
      << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("仅左侧")) << QStringLiteral("</div><div class=\"n\">") << countLeft << QStringLiteral("</div></div>")
      << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("仅右侧")) << QStringLiteral("</div><div class=\"n\">") << countRight << QStringLiteral("</div></div>")
      << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("相同")) << QStringLiteral("</div><div class=\"n\">") << countEqual << QStringLiteral("</div></div>")
      << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("内嵌文本差异")) << QStringLiteral("</div><div class=\"n\">") << summary.embeddedFileDiffs << QStringLiteral("</div></div>")
      << QStringLiteral("<div class=\"card\"><div class=\"k\">") << htmlEscape(text("跳过二进制/大文件")) << QStringLiteral("</div><div class=\"n\">") << (summary.skippedBinaryFiles + summary.skippedLargeFiles) << QStringLiteral("</div></div>")
      << QStringLiteral("</div>");

    s << QStringLiteral("<div class=\"toolbar\">")
      << QStringLiteral("<button class=\"active\" onclick=\"flt('all',this)\">") << htmlEscape(text("全部")) << QStringLiteral("</button>")
      << QStringLiteral("<button onclick=\"flt('changed',this)\">") << htmlEscape(text("仅差异")) << QStringLiteral("</button>")
      << QStringLiteral("<button onclick=\"toggleDiffs(true)\">") << htmlEscape(text("展开全部子差异")) << QStringLiteral("</button>")
      << QStringLiteral("<button onclick=\"toggleDiffs(false)\">") << htmlEscape(text("折叠全部子差异")) << QStringLiteral("</button>")
      << QStringLiteral("</div>");

    s << QStringLiteral("<table><thead><tr><th>") << htmlEscape(text("状态"))
      << QStringLiteral("</th><th>") << htmlEscape(text("相对路径"))
      << QStringLiteral("</th><th class=\"num\">") << htmlEscape(text("左侧大小"))
      << QStringLiteral("</th><th class=\"num\">") << htmlEscape(text("右侧大小"))
      << QStringLiteral("</th><th>") << htmlEscape(text("左侧修改时间"))
      << QStringLiteral("</th><th>") << htmlEscape(text("右侧修改时间"))
      << QStringLiteral("</th><th>") << htmlEscape(text("说明"))
      << QStringLiteral("</th></tr></thead><tbody id=\"rows\">");

    for (int i = 0; i < entries.size(); ++i) {
        const FolderEntry& entry = entries.at(i);
        const QString cls = statusClass(entry.status);
        const QString anchor = rowAnchors.value(i);
        s << QStringLiteral("<tr class=\"") << cls << QStringLiteral("\" data-k=\"") << cls << QStringLiteral("\">")
          << QStringLiteral("<td><span class=\"badge\">") << htmlEscape(statusName(entry.status)) << QStringLiteral("</span></td>")
          << QStringLiteral("<td class=\"mono\">");
        if (!anchor.isEmpty()) {
            s << QStringLiteral("<a class=\"jump\" href=\"#") << anchor << QStringLiteral("\">")
              << htmlEscape(entry.relativePath) << QStringLiteral("</a>");
        } else {
            s << htmlEscape(entry.relativePath);
        }
        s << QStringLiteral("</td><td class=\"mono num\">") << htmlEscape(formatBytes(entry.leftSize))
          << QStringLiteral("</td><td class=\"mono num\">") << htmlEscape(formatBytes(entry.rightSize))
          << QStringLiteral("</td><td class=\"mono\">") << htmlEscape(modifiedField(entry.leftModifiedMs))
          << QStringLiteral("</td><td class=\"mono\">") << htmlEscape(modifiedField(entry.rightModifiedMs))
          << QStringLiteral("</td><td>") << htmlEscape(entry.detail)
          << QStringLiteral("</td></tr>\n");
    }
    s << QStringLiteral("</tbody></table>");

    if (!embedded.isEmpty()) {
        s << QStringLiteral("<h2>") << htmlEscape(text("子文件文本差异详情（共 %1 个文件）").arg(embedded.size())) << QStringLiteral("</h2>");
        for (const EmbeddedDiff& item : embedded) {
            s << QStringLiteral("<details class=\"filediff\" id=\"") << item.anchorId << QStringLiteral("\" open>")
              << QStringLiteral("<summary class=\"mono\">") << htmlEscape(item.relPath)
              << QStringLiteral(" — ") << htmlEscape(statusName(item.status)) << QStringLiteral("</summary>")
              << QStringLiteral("<pre class=\"udiff\">");
            for (const QString& line : item.diffLines) {
                QString lcls;
                if (line.startsWith(QLatin1String("@@ "))) lcls = QStringLiteral(" hunk");
                else if (line.startsWith(QLatin1String("--- ")) || line.startsWith(QLatin1String("+++ "))) lcls = QStringLiteral(" hdr");
                else if (line.startsWith(QLatin1Char('+'))) lcls = QStringLiteral(" add");
                else if (line.startsWith(QLatin1Char('-'))) lcls = QStringLiteral(" del");
                s << QStringLiteral("<span class=\"dl") << lcls << QStringLiteral("\">")
                  << htmlEscape(line) << QStringLiteral("</span>\n");
            }
            s << QStringLiteral("</pre>");
            if (item.truncated) {
                s << QStringLiteral("<div class=\"trunc\">")
                  << htmlEscape(text("差异行数过多，已截断前 %1 行。").arg(maxLines))
                  << QStringLiteral("</div>");
            }
            s << QStringLiteral("</details>\n");
        }
    }

    s << QStringLiteral("<script>"
                        "function flt(m,b){document.querySelectorAll('.toolbar button').forEach(x=>x.classList.remove('active'));"
                        "if(b)b.classList.add('active');"
                        "document.querySelectorAll('#rows tr').forEach(tr=>{var k=tr.getAttribute('data-k');"
                        "tr.style.display=(m==='all'||(m==='changed'&&k!=='eq'))?'':'none';});}"
                        "function toggleDiffs(open){document.querySelectorAll('details.filediff').forEach(d=>d.open=open);}"
                        "</script></body></html>");

    summary.html = html;
    summary.ok = true;
    return summary;
}

bool saveFolderCascadeReportHtml(const QString& path,
                                 const QString& leftRoot,
                                 const QString& rightRoot,
                                 const QVector<FolderEntry>& entries,
                                 const CascadeHtmlOptions& options,
                                 CascadeHtmlSummary* summaryOut,
                                 QString* error,
                                 CancelCallback shouldCancel)
{
    const CascadeHtmlSummary summary = buildFolderCascadeReportHtml(
        leftRoot, rightRoot, entries, options, shouldCancel);
    if (summaryOut) *summaryOut = summary;
    if (!summary.ok) {
        if (error) *error = summary.error;
        return false;
    }
    return atomicwriter::writeBytes(path, summary.html.toUtf8(), error);
}

} // namespace foldercompare
