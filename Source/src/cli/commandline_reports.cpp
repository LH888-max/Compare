#include "commandline_internal.h"

#include "appversion.h"
#include "atomicdocumentwriter.h"
#include "binarypatch.h"
#include "folderpatch.h"
#include "folderreport.h"
#include "htmlreport2.h"
#include "textpatch.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStringConverter>
#include <QTextStream>

#include <filesystem>

namespace cli_v63 {

namespace {

bool checkPatchPathSafe(const QString& outPath, const QStringList& inputs, QString* error)
{
    const QString outAbs = QDir::cleanPath(QFileInfo(outPath).absoluteFilePath());
    for (const QString& in : inputs) {
        if (in.isEmpty()) continue;
        const QString inAbs = QDir::cleanPath(QFileInfo(in).absoluteFilePath());
        if (outAbs.compare(inAbs, Qt::CaseInsensitive) == 0) {
            if (error) *error = commandline::detail::text("补丁输出路径不能与输入文件相同。");
            return false;
        }
    }
    return true;
}

} // namespace

void registerOptions(QCommandLineParser* parser)
{
    if (!parser) return;
    parser->addOption(QCommandLineOption(
        QStringLiteral("patch"),
        commandline::detail::text("导出差异补丁文件路径（文本/文件夹导出 .patch，二进制导出 .bfcpatch）。"),
        QStringLiteral("path")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("include-file-diffs"),
        commandline::detail::text("导出文件夹 HTML 报告时内嵌可折叠的子文件文本差异详情。")));
}

bool hasPatchOption(const QCommandLineParser& parser)
{
    return parser.isSet(QStringLiteral("patch"));
}

QString patchPath(const QCommandLineParser& parser)
{
    return parser.value(QStringLiteral("patch"));
}

bool includeFileDiffs(const QCommandLineParser& parser)
{
    return parser.isSet(QStringLiteral("include-file-diffs"));
}

bool saveTextPatch(const QString& outPath,
                   const QString& leftPath,
                   const QString& rightPath,
                   QString* error)
{
    QString patchText;
    if (!textpatch::buildUnifiedPatchFromFiles(
            leftPath, rightPath, textpatch::PatchOptions(), &patchText, error)) {
        return false;
    }
    return textpatch::saveUnifiedPatch(outPath, patchText, error);
}

bool saveFolderPatch(const QString& outPath,
                     const QVector<foldercompare::FolderEntry>& entries,
                     QString* error)
{
    return foldercompare::saveFolderUnifiedPatch(
        outPath, entries, foldercompare::FolderPatchOptions(), nullptr, error);
}

bool saveBinaryPatch(const QString& outPath,
                     const QString& leftPath,
                     const QString& rightPath,
                     QString* error)
{
    const binpatch::BuildPatchResult built = binpatch::buildBinaryPatch(leftPath, rightPath);
    if (!built.ok) {
        if (error) *error = built.error;
        return false;
    }
    return binpatch::saveBinaryPatch(outPath, built.patch, error);
}

bool maybeSaveTextPatch(const QCommandLineParser& parser,
                        const QStringList& positional,
                        QString* error)
{
    if (!hasPatchOption(parser)) return true;
    const QString out = patchPath(parser);
    return checkPatchPathSafe(out, positional, error)
        && saveTextPatch(out, positional.at(0), positional.at(1), error);
}

bool maybeSaveFolderPatch(const QCommandLineParser& parser,
                          const QVector<foldercompare::FolderEntry>& entries,
                          QString* error)
{
    if (!hasPatchOption(parser)) return true;
    return saveFolderPatch(patchPath(parser), entries, error);
}

bool maybeSaveBinaryPatch(const QCommandLineParser& parser,
                          const QStringList& positional,
                          QString* error)
{
    if (!hasPatchOption(parser)) return true;
    const QString out = patchPath(parser);
    return checkPatchPathSafe(out, positional, error)
        && saveBinaryPatch(out, positional.at(0), positional.at(1), error);
}

bool saveFolderHtmlReport(const QString& reportPath,
                          const QString& leftRoot,
                          const QString& rightRoot,
                          const QVector<foldercompare::FolderEntry>& entries,
                          bool withFileDiffs,
                          QString* error)
{
    if (withFileDiffs) {
        return foldercompare::saveFolderCascadeReportHtml(
            reportPath, leftRoot, rightRoot, entries,
            foldercompare::CascadeHtmlOptions(), nullptr, error);
    }
    return foldercompare::saveFolderReportHtml(
        reportPath, leftRoot, rightRoot, entries, error);
}

} // namespace cli_v63

namespace commandline {
namespace detail {

namespace {

QByteArray sampleBytes(const std::vector<unsigned char>& value)
{
    if (value.empty()) {
        return QByteArray();
    }
    return QByteArray(reinterpret_cast<const char*>(value.data()),
                      static_cast<int>(value.size()));
}

QString csvField(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), text("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString cliHtmlEscape(const QString& s)
{
    return htmlreport2::escape(s);
}

QJsonArray stringArray(const QStringList& values)
{
    QJsonArray result;
    for (int i = 0; i < values.size(); ++i) {
        result.append(values.at(i));
    }
    return result;
}

} // namespace

bool checkOutput(const QFileInfo& destination, const QStringList& inputs, QString* error)
{
    if (!destination.exists()) return true;
    for (const QString& path : inputs) {
        if (path.isEmpty()) continue;
        const QFileInfo input(path);
        std::error_code ec;
        if (destination == input || std::filesystem::equivalent(
                destination.filesystemAbsoluteFilePath(), input.filesystemAbsoluteFilePath(), ec)) {
            *error = text("输出文件与输入文件相同，请选择独立的输出路径：") + path;
            return false;
        }
    }
    return true;
}

bool parseUnsigned(const QString& value,
                   const QString& name,
                   quint64* parsed,
                   QString* error)
{
    bool ok = false;
    const quint64 number = value.trimmed().toULongLong(&ok, 0);
    if (!ok) {
        *error = text("%1 必须是十进制或 0x 十六进制非负整数。").arg(name);
        return false;
    }
    *parsed = number;
    return true;
}

bool isHtmlReportPath(const QString& path)
{
    return path.endsWith(QLatin1String(".html"), Qt::CaseInsensitive)
        || path.endsWith(QLatin1String(".htm"), Qt::CaseInsensitive);
}

bool saveCliHtmlReport(const QString& path,
                       const QString& title,
                       const QVector<QPair<QString, QString>>& summary,
                       const QStringList& headers,
                       const QVector<QStringList>& rows,
                       QString* error)
{
    QString writeErr;
    const bool ok = atomicwriter::writeStream(path, [&](QIODevice& output, QString* streamErr) {
        QTextStream s(&output);
        s.setEncoding(QStringConverter::Utf8);
        s << "<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\"><title>"
          << cliHtmlEscape(title)
          << "</title><style>"
          << htmlreport2::mediaThemeCssVariables()
          << "@media print{body{margin:0;}}"
             "body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI','Microsoft YaHei UI',sans-serif;font-size:13px;background:var(--bg);color:var(--text);margin:20px;line-height:1.45;}"
             "h1{font-size:18px;margin:0 0 10px;}table{border-collapse:collapse;width:100%;margin-top:12px;background:var(--surface);border:1px solid var(--border);}"
             "th,td{border:1px solid var(--border);padding:6px 8px;text-align:left;vertical-align:top;}"
             "th{background:var(--alt);font-weight:600;}tr:nth-child(even) td{background:var(--alt);}"
             ".meta{color:var(--sub);margin-bottom:8px;}</style></head><body><h1>"
          << cliHtmlEscape(title) << "</h1><div class=\"meta\">";
        for (const auto& kv : summary) {
            s << "<div><b>" << cliHtmlEscape(kv.first) << "：</b>" << cliHtmlEscape(kv.second) << "</div>";
        }
        s << "</div><table><thead><tr>";
        for (const QString& h : headers) s << "<th>" << cliHtmlEscape(h) << "</th>";
        s << "</tr></thead><tbody>";
        for (const QStringList& row : rows) {
            s << "<tr>";
            for (const QString& cell : row) s << "<td>" << cliHtmlEscape(cell) << "</td>";
            s << "</tr>";
        }
        s << "</tbody></table></body></html>\n";
        s.flush();
        if (s.status() != QTextStream::Ok) { if (streamErr) *streamErr = text("写入流失败。"); return false; }
        return true;
    }, nullptr, &writeErr);
    if (!ok) { if (error) *error = text("无法保存 HTML 比较报告：") + writeErr; return false; }
    return true;
}

bool saveReport(const QString& path,
                const QString& leftPath,
                const QString& rightPath,
                const bincompare::CompareOptions& options,
                const bincompare::CompareResult& result,
                QString* error)
{
    if (isHtmlReportPath(path)) {
        QVector<QStringList> rows;
        rows.reserve(static_cast<int>(result.differences.size()));
        for (std::size_t i = 0; i < result.differences.size(); ++i) {
            const bincompare::DifferenceRange& d = result.differences[i];
            rows.append(QStringList{QString::number(i + 1), QString::number(d.offsetA), QString::number(d.offsetB),
                         QString::number(d.length),
                         QString::fromLatin1(sampleBytes(d.sampleA).toHex(' ').toUpper()),
                         QString::fromLatin1(sampleBytes(d.sampleB).toHex(' ').toUpper())});
        }
        return saveCliHtmlReport(
            path, text("二进制比较报告"),
            {{text("左侧文件"), leftPath}, {text("右侧文件"), rightPath},
             {text("比较字节数"), QString::number(result.bytesCompared)},
             {text("结果"), result.equal ? text("相同") : text("不同")}},
            {text("序号"), text("A 偏移"), text("B 偏移"), text("长度"), text("A 样本"), text("B 样本")},
            rows, error);
    }
    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        path,
        [&leftPath, &rightPath, &options, &result](QIODevice& output, QString* streamErr) {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            stream << QChar(0xFEFF);
            stream << csvField(text("项目")) << ',' << csvField(text("值")) << '\n';
            stream << csvField(text("左侧文件")) << ',' << csvField(leftPath) << '\n';
            stream << csvField(text("右侧文件")) << ',' << csvField(rightPath) << '\n';
            stream << csvField(text("A 起始偏移")) << ',' << options.startOffsetA << '\n';
            stream << csvField(text("B 起始偏移")) << ',' << options.startOffsetB << '\n';
            stream << csvField(text("配置长度")) << ',' << options.compareLength << '\n';
            stream << csvField(text("实际比较字节")) << ',' << result.bytesCompared << '\n';
            stream << csvField(text("结果")) << ','
                   << csvField(result.equal ? text("相同") : text("不同")) << '\n';
            stream << csvField(text("达到差异上限")) << ','
                   << csvField(result.maxDifferencesReached ? text("是") : text("否")) << "\n\n";
            stream << csvField(text("序号")) << ',' << csvField(text("A 偏移")) << ','
                   << csvField(text("B 偏移")) << ',' << csvField(text("长度")) << ','
                   << csvField(text("A 长度")) << ',' << csvField(text("B 长度")) << ','
                   << csvField(text("A 样本十六进制")) << ',' << csvField(text("B 样本十六进制")) << '\n';
            for (std::size_t i = 0; i < result.differences.size(); ++i) {
                const bincompare::DifferenceRange& difference = result.differences[i];
                stream << (i + 1) << ',' << difference.offsetA << ',' << difference.offsetB << ','
                       << difference.length << ',' << difference.lengthA << ',' << difference.lengthB << ','
                       << csvField(QString::fromLatin1(sampleBytes(difference.sampleA).toHex(' ').toUpper())) << ','
                       << csvField(QString::fromLatin1(sampleBytes(difference.sampleB).toHex(' ').toUpper())) << '\n';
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
        if (error) *error = text("无法保存命令行比较报告：") + writeErr;
        return false;
    }
    return true;
}

QJsonObject resultJson(const bincompare::CompareResult& result)
{
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : result.ok ? (result.equal ? QStringLiteral("equal")
                                                            : QStringLiteral("different"))
                                            : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("binary"));
    json.insert(QStringLiteral("equal"), result.equal);
    json.insert(QStringLiteral("sizeDifferent"), result.sizeDifferent);
    json.insert(QStringLiteral("maxDifferencesReached"), result.maxDifferencesReached);
    json.insert(QStringLiteral("sizeA"), QString::number(result.sizeA));
    json.insert(QStringLiteral("sizeB"), QString::number(result.sizeB));
    json.insert(QStringLiteral("totalBytes"), QString::number(result.totalBytes));
    json.insert(QStringLiteral("bytesCompared"), QString::number(result.bytesCompared));
    json.insert(QStringLiteral("readOperations"), QString::number(result.readOperations));
    json.insert(QStringLiteral("peakBufferBytes"), QString::number(result.peakBufferBytes));
    json.insert(QStringLiteral("differencesRetained"),
                static_cast<int>(result.differences.size()));
    if (!result.error.empty()) {
        json.insert(QStringLiteral("error"), QString::fromUtf8(result.error.c_str()));
    }
    QJsonArray differences;
    for (std::size_t i = 0; i < result.differences.size(); ++i) {
        const bincompare::DifferenceRange& difference = result.differences[i];
        QJsonObject item;
        item.insert(QStringLiteral("offsetA"), QString::number(difference.offsetA));
        item.insert(QStringLiteral("offsetB"), QString::number(difference.offsetB));
        item.insert(QStringLiteral("length"), QString::number(difference.length));
        item.insert(QStringLiteral("lengthA"), QString::number(difference.lengthA));
        item.insert(QStringLiteral("lengthB"), QString::number(difference.lengthB));
        item.insert(QStringLiteral("sampleA"),
                    QString::fromLatin1(sampleBytes(difference.sampleA).toHex().toUpper()));
        item.insert(QStringLiteral("sampleB"),
                    QString::fromLatin1(sampleBytes(difference.sampleB).toHex().toUpper()));
        differences.append(item);
    }
    json.insert(QStringLiteral("differences"), differences);
    return json;
}

QJsonObject textResultJson(const textcompare::TextCompareResult& result)
{
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : result.ok ? (result.equal ? QStringLiteral("equal")
                                                            : QStringLiteral("different"))
                                            : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("text"));
    json.insert(QStringLiteral("equal"), result.equal);
    json.insert(QStringLiteral("maxDifferencesReached"), result.maxDifferencesReached);
    json.insert(QStringLiteral("sizeA"), QString::number(result.progress.sizeA));
    json.insert(QStringLiteral("sizeB"), QString::number(result.progress.sizeB));
    json.insert(QStringLiteral("bytesReadA"), QString::number(result.progress.bytesReadA));
    json.insert(QStringLiteral("bytesReadB"), QString::number(result.progress.bytesReadB));
    json.insert(QStringLiteral("differencesFound"),
                QString::number(result.progress.differencesFound));
    json.insert(QStringLiteral("differencesRetained"), result.differences.size());
    if (!result.error.isEmpty()) {
        json.insert(QStringLiteral("error"), result.error);
    }
    if (!result.notice.isEmpty()) {
        json.insert(QStringLiteral("notice"), result.notice);
    }
    QJsonArray differences;
    for (int i = 0; i < result.differences.size(); ++i) {
        const textcompare::TextDifference& difference = result.differences.at(i);
        QJsonObject item;
        item.insert(QStringLiteral("kind"), textcompare::differenceKindName(difference.kind));
        item.insert(QStringLiteral("lineA"), QString::number(difference.lineA));
        item.insert(QStringLiteral("lineB"), QString::number(difference.lineB));
        item.insert(QStringLiteral("offsetA"), QString::number(difference.offsetA));
        item.insert(QStringLiteral("offsetB"), QString::number(difference.offsetB));
        item.insert(QStringLiteral("textA"), difference.textA);
        item.insert(QStringLiteral("textB"), difference.textB);
        differences.append(item);
    }
    json.insert(QStringLiteral("differences"), differences);
    return json;
}

QJsonObject textMergeResultJson(const textmerge::TextMergeResult& result,
                                const QString& outputPath)
{
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : result.ok ? (result.clean ? QStringLiteral("clean")
                                                            : QStringLiteral("conflicts"))
                                            : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("text-merge"));
    json.insert(QStringLiteral("clean"), result.clean);
    json.insert(QStringLiteral("totalInputBytes"),
                QString::number(result.progress.totalInputBytes));
    json.insert(QStringLiteral("inputBytesRead"),
                QString::number(result.progress.inputBytesRead));
    json.insert(QStringLiteral("conflictsFound"),
                QString::number(result.progress.conflictsFound));
    json.insert(QStringLiteral("autoMergedCount"),
                result.summary.autoMergedCount);
    if (!outputPath.isEmpty()) json.insert(QStringLiteral("outputPath"), outputPath);
    if (!result.error.isEmpty()) json.insert(QStringLiteral("error"), result.error);
    QJsonArray conflicts;
    for (int i = 0; i < result.conflicts.size(); ++i) {
        const textmerge::TextMergeConflict& conflict = result.conflicts.at(i);
        QJsonObject item;
        item.insert(QStringLiteral("baseStartLine"), QString::number(conflict.baseStartLine));
        item.insert(QStringLiteral("baseEndLine"), QString::number(conflict.baseEndLine));
        item.insert(QStringLiteral("outputOffset"), QString::number(conflict.outputOffset));
        conflicts.append(item);
    }
    json.insert(QStringLiteral("conflicts"), conflicts);
    return json;
}

QJsonObject tableResultJson(const tablecompare::TableCompareResult& result)
{
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : result.ok ? (result.equal ? QStringLiteral("equal")
                                                            : QStringLiteral("different"))
                                            : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("table"));
    json.insert(QStringLiteral("equal"), result.equal);
    json.insert(QStringLiteral("maxDifferencesReached"), result.maxDifferencesReached);
    json.insert(QStringLiteral("sizeA"), QString::number(result.progress.sizeA));
    json.insert(QStringLiteral("sizeB"), QString::number(result.progress.sizeB));
    json.insert(QStringLiteral("bytesReadA"), QString::number(result.progress.bytesReadA));
    json.insert(QStringLiteral("bytesReadB"), QString::number(result.progress.bytesReadB));
    json.insert(QStringLiteral("differencesFound"),
                QString::number(result.progress.differencesFound));
    json.insert(QStringLiteral("minorDifferencesFound"),
                QString::number(result.minorDifferencesFound));
    json.insert(QStringLiteral("differencesRetained"), result.differences.size());
    json.insert(QStringLiteral("headerA"), stringArray(result.headerA));
    json.insert(QStringLiteral("headerB"), stringArray(result.headerB));
    if (!result.error.isEmpty()) {
        json.insert(QStringLiteral("error"), result.error);
    }
    QJsonArray differences;
    for (int i = 0; i < result.differences.size(); ++i) {
        const tablecompare::TableDifference& difference = result.differences.at(i);
        QJsonObject item;
        item.insert(QStringLiteral("kind"), tablecompare::differenceKindName(difference.kind));
        item.insert(QStringLiteral("isMinor"), difference.isMinor);
        item.insert(QStringLiteral("rowA"), QString::number(difference.rowA));
        item.insert(QStringLiteral("rowB"), QString::number(difference.rowB));
        item.insert(QStringLiteral("offsetA"), QString::number(difference.offsetA));
        item.insert(QStringLiteral("offsetB"), QString::number(difference.offsetB));
        item.insert(QStringLiteral("key"), difference.key);
        QJsonArray changedColumns;
        for (int column = 0; column < difference.changedColumns.size(); ++column) {
            changedColumns.append(difference.changedColumns.at(column));
        }
        item.insert(QStringLiteral("changedColumns"), changedColumns);
        item.insert(QStringLiteral("previewA"), difference.previewA);
        item.insert(QStringLiteral("previewB"), difference.previewB);
        differences.append(item);
    }
    json.insert(QStringLiteral("differences"), differences);
    return json;
}

QJsonObject executableResultJson(
    const executablecompare::ExecutableCompareResult& result)
{
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : result.ok ? (result.equal ? QStringLiteral("equal")
                                                            : QStringLiteral("different"))
                                            : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("executable"));
    json.insert(QStringLiteral("equal"), result.equal);
    json.insert(QStringLiteral("leftPath"), result.left.path);
    json.insert(QStringLiteral("rightPath"), result.right.path);
    if (!result.error.isEmpty()) {
        json.insert(QStringLiteral("error"), result.error);
    }
    QJsonObject leftFields;
    for (QMap<QString, QString>::const_iterator it = result.left.fields.constBegin();
         it != result.left.fields.constEnd(); ++it) {
        leftFields.insert(it.key(), it.value());
    }
    QJsonObject rightFields;
    for (QMap<QString, QString>::const_iterator it = result.right.fields.constBegin();
         it != result.right.fields.constEnd(); ++it) {
        rightFields.insert(it.key(), it.value());
    }
    json.insert(QStringLiteral("leftFields"), leftFields);
    json.insert(QStringLiteral("rightFields"), rightFields);
    QJsonArray differences;
    for (int i = 0; i < result.differences.size(); ++i) {
        const executablecompare::ExecutableDifference& difference =
            result.differences.at(i);
        QJsonObject item;
        item.insert(QStringLiteral("field"), difference.field);
        item.insert(QStringLiteral("leftValue"), difference.leftValue);
        item.insert(QStringLiteral("rightValue"), difference.rightValue);
        differences.append(item);
    }
    json.insert(QStringLiteral("differences"), differences);
    json.insert(QStringLiteral("differencesRetained"), differences.size());
    return json;
}

QJsonObject mediaResultJson(const mediacompare::MediaCompareResult& result)
{
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : result.ok ? (result.equal ? QStringLiteral("equal")
                                                            : QStringLiteral("different"))
                                            : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("media"));
    json.insert(QStringLiteral("equal"), result.equal);
    json.insert(QStringLiteral("leftPath"), result.left.path);
    json.insert(QStringLiteral("rightPath"), result.right.path);
    json.insert(QStringLiteral("leftFormat"), result.left.format);
    json.insert(QStringLiteral("rightFormat"), result.right.format);
    json.insert(QStringLiteral("leftFileSize"), QString::number(result.left.fileSize));
    json.insert(QStringLiteral("rightFileSize"), QString::number(result.right.fileSize));
    json.insert(QStringLiteral("metadataBytesRead"),
                QString::number(result.left.metadataBytesRead + result.right.metadataBytesRead));
    if (!result.error.isEmpty()) {
        json.insert(QStringLiteral("error"), result.error);
    }
    QJsonObject leftFields;
    for (QMap<QString, QString>::const_iterator it = result.left.fields.constBegin();
         it != result.left.fields.constEnd(); ++it) {
        leftFields.insert(it.key(), it.value());
    }
    QJsonObject rightFields;
    for (QMap<QString, QString>::const_iterator it = result.right.fields.constBegin();
         it != result.right.fields.constEnd(); ++it) {
        rightFields.insert(it.key(), it.value());
    }
    json.insert(QStringLiteral("leftFields"), leftFields);
    json.insert(QStringLiteral("rightFields"), rightFields);
    QJsonArray differences;
    for (int i = 0; i < result.differences.size(); ++i) {
        const mediacompare::MediaDifference& difference = result.differences.at(i);
        QJsonObject item;
        item.insert(QStringLiteral("field"), difference.field);
        item.insert(QStringLiteral("leftValue"), difference.leftValue);
        item.insert(QStringLiteral("rightValue"), difference.rightValue);
        differences.append(item);
    }
    json.insert(QStringLiteral("differences"), differences);
    json.insert(QStringLiteral("differencesRetained"), differences.size());
    return json;
}

QJsonObject registryResultJson(const registrycompare::RegistryCompareResult& result)
{
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : result.ok ? (result.equal ? QStringLiteral("equal")
                                                            : QStringLiteral("different"))
                                            : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("registry"));
    json.insert(QStringLiteral("equal"), result.equal);
    json.insert(QStringLiteral("leftPath"), result.pathA);
    json.insert(QStringLiteral("rightPath"), result.pathB);
    json.insert(QStringLiteral("leftSize"), QString::number(result.progress.sizeA));
    json.insert(QStringLiteral("rightSize"), QString::number(result.progress.sizeB));
    json.insert(QStringLiteral("leftEntries"), QString::number(result.progress.entriesA));
    json.insert(QStringLiteral("rightEntries"), QString::number(result.progress.entriesB));
    json.insert(QStringLiteral("differencesFound"),
                QString::number(result.progress.differencesFound));
    json.insert(QStringLiteral("maxDifferencesReached"), result.maxDifferencesReached);
    if (!result.error.isEmpty()) json.insert(QStringLiteral("error"), result.error);
    QJsonArray differences;
    for (int i = 0; i < result.differences.size(); ++i) {
        const registrycompare::RegistryDifference& difference = result.differences.at(i);
        QJsonObject item;
        item.insert(QStringLiteral("identity"), difference.identity);
        item.insert(QStringLiteral("kind"), registrycompare::differenceKindName(difference.kind));
        item.insert(QStringLiteral("leftPreview"), difference.previewA);
        item.insert(QStringLiteral("rightPreview"), difference.previewB);
        differences.append(item);
    }
    json.insert(QStringLiteral("differences"), differences);
    json.insert(QStringLiteral("differencesRetained"), differences.size());
    return json;
}

bool folderResultEqual(const foldercompare::FolderCompareResult& result)
{
    if (!result.ok || result.canceled) {
        return false;
    }
    for (int i = 0; i < result.entries.size(); ++i) {
        if (result.entries.at(i).status != foldercompare::Equal) {
            return false;
        }
    }
    return true;
}

QJsonObject folderResultJson(const foldercompare::FolderCompareResult& result)
{
    const bool equal = folderResultEqual(result);
    const bool hasFatalOrReadError = !result.ok || result.readErrorCount > 0;
    const QString effectiveError = !result.error.isEmpty() ? result.error : result.firstReadError;
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : !hasFatalOrReadError ? (equal ? QStringLiteral("equal")
                                                                : QStringLiteral("different"))
                                                       : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("folder"));
    json.insert(QStringLiteral("equal"), equal);
    json.insert(QStringLiteral("readErrorCount"), result.readErrorCount);
    json.insert(QStringLiteral("filesTotal"),
                QString::number(result.progress.filesTotal));
    json.insert(QStringLiteral("filesProcessed"),
                QString::number(result.progress.filesProcessed));
    json.insert(QStringLiteral("bytesTotal"),
                QString::number(result.progress.bytesTotal));
    json.insert(QStringLiteral("bytesCompared"),
                QString::number(result.progress.bytesCompared));
    json.insert(QStringLiteral("entriesRetained"), result.entries.size());
    if (!effectiveError.isEmpty()) {
        json.insert(QStringLiteral("error"), effectiveError);
    }
    QJsonArray entries;
    for (int i = 0; i < result.entries.size(); ++i) {
        const foldercompare::FolderEntry& entry = result.entries.at(i);
        QJsonObject item;
        item.insert(QStringLiteral("relativePath"), entry.relativePath);
        item.insert(QStringLiteral("leftPath"), entry.leftPath);
        item.insert(QStringLiteral("rightPath"), entry.rightPath);
        item.insert(QStringLiteral("leftSize"), QString::number(entry.leftSize));
        item.insert(QStringLiteral("rightSize"), QString::number(entry.rightSize));
        item.insert(QStringLiteral("leftModifiedMs"),
                    QString::number(entry.leftModifiedMs));
        item.insert(QStringLiteral("rightModifiedMs"),
                    QString::number(entry.rightModifiedMs));
        item.insert(QStringLiteral("status"), foldercompare::statusName(entry.status));
        item.insert(QStringLiteral("detail"), entry.detail);
        if (!entry.leftVersion().isEmpty()) {
            item.insert(QStringLiteral("leftVersion"), entry.leftVersion());
        }
        if (!entry.rightVersion().isEmpty()) {
            item.insert(QStringLiteral("rightVersion"), entry.rightVersion());
        }
        if (entry.leftAttributes != foldercompare::AttrNone) {
            item.insert(QStringLiteral("leftAttributes"), foldercompare::formatAttributes(entry.leftAttributes));
        }
        if (entry.rightAttributes != foldercompare::AttrNone) {
            item.insert(QStringLiteral("rightAttributes"), foldercompare::formatAttributes(entry.rightAttributes));
        }
        if (!entry.leftLinkTarget().isEmpty()) {
            item.insert(QStringLiteral("leftLinkTarget"), entry.leftLinkTarget());
        }
        if (!entry.rightLinkTarget().isEmpty()) {
            item.insert(QStringLiteral("rightLinkTarget"), entry.rightLinkTarget());
        }
        entries.append(item);
    }
    json.insert(QStringLiteral("entries"), entries);
    return json;
}

QJsonObject imageResultJson(const imagecompare::ImageCompareResult& result)
{
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : result.ok ? (result.equal ? QStringLiteral("equal")
                                                            : QStringLiteral("different"))
                                            : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("image"));
    json.insert(QStringLiteral("equal"), result.equal);
    json.insert(QStringLiteral("sameDimensions"), result.sameDimensions);
    json.insert(QStringLiteral("widthA"), result.widthA);
    json.insert(QStringLiteral("heightA"), result.heightA);
    json.insert(QStringLiteral("widthB"), result.widthB);
    json.insert(QStringLiteral("heightB"), result.heightB);
    json.insert(QStringLiteral("totalPixels"), QString::number(result.totalPixels));
    json.insert(QStringLiteral("differingPixels"),
                QString::number(result.differingPixels));
    json.insert(QStringLiteral("differingPercent"), result.differingPercent);
    json.insert(QStringLiteral("ignoredPixels"), QString::number(result.ignoredPixels));
    json.insert(QStringLiteral("maxChannelDifference"), result.maxChannelDifference);
    json.insert(QStringLiteral("canvasOriginX"), result.canvasOriginX);
    json.insert(QStringLiteral("canvasOriginY"), result.canvasOriginY);
    json.insert(QStringLiteral("pageCountA"), result.pageCountA);
    json.insert(QStringLiteral("pageCountB"), result.pageCountB);
    json.insert(QStringLiteral("comparedPageIndex"), result.comparedPageIndex);
    json.insert(QStringLiteral("differingPageCount"), result.differingPageCount);
    QJsonArray diffPagesArr;
    for (int p : result.differingPages) {
        diffPagesArr.append(p);
    }
    json.insert(QStringLiteral("differingPages"), diffPagesArr);
    QJsonObject bounds;
    bounds.insert(QStringLiteral("x"), result.differenceBounds.x());
    bounds.insert(QStringLiteral("y"), result.differenceBounds.y());
    bounds.insert(QStringLiteral("width"), result.differenceBounds.width());
    bounds.insert(QStringLiteral("height"), result.differenceBounds.height());
    json.insert(QStringLiteral("differenceBounds"), bounds);
    if (!result.error.isEmpty()) {
        json.insert(QStringLiteral("error"), result.error);
    }
    return json;
}

bool saveDifferenceImage(const QString& path,
                         const QImage& image,
                         QString* error)
{
    return imagecompare::saveDifferenceImage(path, image, error);
}

void appendJsonEscaped(QString* out, QStringView value)
{
    out->append(QLatin1Char('"'));
    const int n = value.size();
    for (int i = 0; i < n; ++i) {
        const QChar ch = value.at(i);
        const ushort u = ch.unicode();
        switch (u) {
        case '"': out->append(QStringLiteral("\\\"")); break;
        case '\\': out->append(QStringLiteral("\\\\")); break;
        case '\b': out->append(QStringLiteral("\\b")); break;
        case '\f': out->append(QStringLiteral("\\f")); break;
        case '\n': out->append(QStringLiteral("\\n")); break;
        case '\r': out->append(QStringLiteral("\\r")); break;
        case '\t': out->append(QStringLiteral("\\t")); break;
        default:
            if (u < 0x20u) {
                static const char kHex[] = "0123456789abcdef";
                char esc[7] = {'\\', 'u', '0', '0', kHex[(u >> 4) & 0xFu], kHex[u & 0xFu], '\0'};
                out->append(QLatin1String(esc, 6));
            } else {
                out->append(ch);
            }
            break;
        }
    }
    out->append(QLatin1Char('"'));
}

void writeFolderResultJson(QTextStream* output, const foldercompare::FolderCompareResult& result)
{
    if (!output) return;
    const bool equal = folderResultEqual(result);
    const bool hasFatalOrReadError = !result.ok || result.readErrorCount > 0;
    const QString effectiveError = !result.error.isEmpty() ? result.error : result.firstReadError;
    const QString statusStr = result.canceled
        ? QStringLiteral("canceled")
        : !hasFatalOrReadError
              ? (equal ? QStringLiteral("equal") : QStringLiteral("different"))
              : QStringLiteral("error");

    constexpr int kFlushThresholdChars = 65536;
    QString buf;
    buf.reserve(kFlushThresholdChars + 4096);
    const auto flushIfNeeded = [&]() {
        if (buf.size() >= kFlushThresholdChars) {
            *output << buf;
            buf.clear();
        }
    };
    const auto appendKvStr = [&](QLatin1String key, QStringView val, bool comma) {
        if (comma) buf.append(QLatin1Char(','));
        buf.append(QLatin1Char('"'));
        buf.append(key);
        buf.append(QLatin1String("\":"));
        appendJsonEscaped(&buf, val);
    };
    const auto appendKvRaw = [&](QLatin1String key, QStringView rawVal, bool comma) {
        if (comma) buf.append(QLatin1Char(','));
        buf.append(QLatin1Char('"'));
        buf.append(key);
        buf.append(QLatin1String("\":"));
        buf.append(rawVal);
    };

    buf.append(QLatin1Char('{'));
    appendKvStr(QLatin1String("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION), false);
    appendKvStr(QLatin1String("status"), statusStr, true);
    appendKvStr(QLatin1String("mode"), QStringLiteral("folder"), true);
    appendKvRaw(QLatin1String("equal"), equal ? QStringLiteral("true") : QStringLiteral("false"), true);
    appendKvRaw(QLatin1String("readErrorCount"), QString::number(result.readErrorCount), true);
    appendKvStr(QLatin1String("filesTotal"), QString::number(result.progress.filesTotal), true);
    appendKvStr(QLatin1String("filesProcessed"), QString::number(result.progress.filesProcessed), true);
    appendKvStr(QLatin1String("bytesTotal"), QString::number(result.progress.bytesTotal), true);
    appendKvStr(QLatin1String("bytesCompared"), QString::number(result.progress.bytesCompared), true);
    appendKvRaw(QLatin1String("entriesRetained"), QString::number(result.entries.size()), true);
    if (!effectiveError.isEmpty()) {
        appendKvStr(QLatin1String("error"), effectiveError, true);
    }
    buf.append(QLatin1String(",\"entries\":["));

    for (int i = 0; i < result.entries.size(); ++i) {
        if (i > 0) buf.append(QLatin1Char(','));
        const foldercompare::FolderEntry& entry = result.entries.at(i);
        buf.append(QLatin1Char('{'));
        appendKvStr(QLatin1String("relativePath"), entry.relativePath, false);
        appendKvStr(QLatin1String("leftPath"), entry.leftPath, true);
        appendKvStr(QLatin1String("rightPath"), entry.rightPath, true);
        appendKvStr(QLatin1String("leftSize"), QString::number(entry.leftSize), true);
        appendKvStr(QLatin1String("rightSize"), QString::number(entry.rightSize), true);
        appendKvStr(QLatin1String("leftModifiedMs"), QString::number(entry.leftModifiedMs), true);
        appendKvStr(QLatin1String("rightModifiedMs"), QString::number(entry.rightModifiedMs), true);
        appendKvStr(QLatin1String("status"), foldercompare::statusName(entry.status), true);
        appendKvStr(QLatin1String("detail"), entry.detail, true);
        const QString leftVer = entry.leftVersion();
        if (!leftVer.isEmpty()) appendKvStr(QLatin1String("leftVersion"), leftVer, true);
        const QString rightVer = entry.rightVersion();
        if (!rightVer.isEmpty()) appendKvStr(QLatin1String("rightVersion"), rightVer, true);
        if (entry.leftAttributes != foldercompare::AttrNone) {
            appendKvStr(QLatin1String("leftAttributes"),
                        foldercompare::formatAttributes(entry.leftAttributes), true);
        }
        if (entry.rightAttributes != foldercompare::AttrNone) {
            appendKvStr(QLatin1String("rightAttributes"),
                        foldercompare::formatAttributes(entry.rightAttributes), true);
        }
        const QString leftLink = entry.leftLinkTarget();
        if (!leftLink.isEmpty()) appendKvStr(QLatin1String("leftLinkTarget"), leftLink, true);
        const QString rightLink = entry.rightLinkTarget();
        if (!rightLink.isEmpty()) appendKvStr(QLatin1String("rightLinkTarget"), rightLink, true);
        buf.append(QLatin1Char('}'));
        flushIfNeeded();
    }

    buf.append(QLatin1String("]}\n"));
    *output << buf;
    output->flush();
}

void writeJson(QTextStream* output, const QJsonObject& value)
{
    *output << QString::fromUtf8(
                   QJsonDocument(value).toJson(QJsonDocument::Compact))
            << '\n';
    output->flush();
}

int invocationError(const QString& message, QTextStream* output, QTextStream* errorOutput)
{
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"), QStringLiteral("error"));
    json.insert(QStringLiteral("error"), message);
    writeJson(output, json);
    *errorOutput << message << '\n';
    errorOutput->flush();
    return ErrorExit;
}

} // namespace detail
} // namespace commandline
