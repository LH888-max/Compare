#include "folderpatch.h"

#include "atomicdocumentwriter.h"
#include "foldersync.h"
#include "htmlreport2.h"
#include "textpatch.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QTextStream>
#include <QTimeZone>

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
        : QDateTime::fromMSecsSinceEpoch(modifiedMs, QTimeZone::UTC).toString(Qt::ISODateWithMs);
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

    htmlreport2::ReportShell shell;
    shell.title = text("Compare 文件夹级联比较报告");
    shell.subtitle = text("交互式离线报告 · 支持浅/深色切换、折叠相同行、搜索过滤、差异跳转（F7/F8）、子差异展开与一键复制");
    shell.hasEqualRows = countEqual > 0;
    shell.meta = {
        {text("左侧根目录"), leftRoot},
        {text("右侧根目录"), rightRoot},
        {text("生成时间 (UTC)"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}
    };
    shell.stats = {
        {text("总条目"), QString::number(entries.size()), QString()},
        {text("内容不同"), QString::number(countDiff), QStringLiteral("diff")},
        {text("仅左侧"), QString::number(countLeft), QStringLiteral("left")},
        {text("仅右侧"), QString::number(countRight), QStringLiteral("right")},
        {text("相同"), QString::number(countEqual), QStringLiteral("eq")},
        {text("内嵌文本差异"), QString::number(summary.embeddedFileDiffs), QString()},
        {text("跳过二进制/大文件"), QString::number(summary.skippedBinaryFiles + summary.skippedLargeFiles), QStringLiteral("err")}
    };
    shell.filters = {
        {QStringLiteral("all"), text("全部"), true},
        {QStringLiteral("changed"), text("仅差异"), false},
        {QStringLiteral("left"), text("仅左侧"), false},
        {QStringLiteral("right"), text("仅右侧"), false},
        {QStringLiteral("eq"), text("相同"), false}
    };
    shell.extraToolbarHtml = QStringLiteral(
        "<button type=\"button\" class=\"btn\" onclick=\"toggleDiffs(true)\">展开子差异</button>"
        "<button type=\"button\" class=\"btn\" onclick=\"toggleDiffs(false)\">折叠子差异</button>");

    QString body;
    QTextStream s(&body);
    s << QStringLiteral("<div class=\"table-wrap\"><table><thead><tr><th>") << htmlEscape(text("状态"))
      << QStringLiteral("</th><th>") << htmlEscape(text("相对路径"))
      << QStringLiteral("</th><th class=\"num\">") << htmlEscape(text("左侧大小"))
      << QStringLiteral("</th><th class=\"num\">") << htmlEscape(text("右侧大小"))
      << QStringLiteral("</th><th>") << htmlEscape(text("左侧修改时间"))
      << QStringLiteral("</th><th>") << htmlEscape(text("右侧修改时间"))
      << QStringLiteral("</th><th>") << htmlEscape(text("说明"))
      << QStringLiteral("</th><th class=\"copy-col\">") << htmlEscape(text("操作"))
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
          << QStringLiteral("</td><td class=\"copy-col\"><button type=\"button\" class=\"btn btn-copy\" data-copy-row>复制</button></td></tr>\n");
    }
    s << QStringLiteral("</tbody></table></div>");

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

    shell.bodyHtml = body;
    shell.footerNote = text("提示：按 F8 / F7 或 Alt+↓ / Alt+↑ 可在差异间快速跳转；本报告为单文件离线 HTML，无需联网。");
    summary.html = htmlreport2::render(shell);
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
