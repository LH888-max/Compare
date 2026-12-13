#include "commandline.h"
#include "commandline_v63.h"

#include "appversion.h"
#include "archivecomparer.h"
#include "archivereport.h"
#include "atomicdocumentwriter.h"
#include "consolecancel.h"
#include "executablecomparer.h"
#include "executablereport.h"
#include "filecomparer.h"
#include "foldercomparer.h"
#include "folderreport.h"
#include "htmltableparser.h"
#include "imagecomparer.h"
#include "mediacomparer.h"
#include "mediareport.h"
#include "registrycomparer.h"
#include "registryreport.h"
#include "textcomparer.h"
#include "textmerger.h"
#include "textreport.h"
#include "tablecomparer.h"
#include "tablereport.h"
#include "workflowrouter.h"
#include "xlsx_table_adapter.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringConverter>
#include <QTemporaryDir>
#include <QTextStream>
#include <QtMath>

#include <cstring>
#include <filesystem>
#include <limits>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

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

bool isHtmlReportPath(const QString& path)
{
    return path.endsWith(QLatin1String(".html"), Qt::CaseInsensitive)
        || path.endsWith(QLatin1String(".htm"), Qt::CaseInsensitive);
}

QString cliHtmlEscape(const QString& s)
{
    QString out;
    out.reserve(s.size() + 8);
    for (QChar ch : s) {
        if (ch == QLatin1Char('&')) out += QLatin1String("&amp;");
        else if (ch == QLatin1Char('<')) out += QLatin1String("&lt;");
        else if (ch == QLatin1Char('>')) out += QLatin1String("&gt;");
        else if (ch == QLatin1Char('"')) out += QLatin1String("&quot;");
        else out += ch;
    }
    return out;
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
          << "</title><style>body{font-family:'Microsoft YaHei UI',sans-serif;font-size:13px;color:#1e293b;margin:20px;}"
             "h1{font-size:18px;margin:0 0 10px;}table{border-collapse:collapse;width:100%;margin-top:12px;}"
             "th,td{border:1px solid #cbd5e1;padding:6px 8px;text-align:left;vertical-align:top;}"
             "th{background:#f1f5f9;}tr:nth-child(even) td{background:#f8fafc;}"
             ".meta{color:#475569;margin-bottom:8px;}</style></head><body><h1>"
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

QJsonArray stringArray(const QStringList& values)
{
    QJsonArray result;
    for (int i = 0; i < values.size(); ++i) {
        result.append(values.at(i));
    }
    return result;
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
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : result.ok ? (equal ? QStringLiteral("equal")
                                                     : QStringLiteral("different"))
                                            : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("folder"));
    json.insert(QStringLiteral("equal"), equal);
    json.insert(QStringLiteral("filesTotal"),
                QString::number(result.progress.filesTotal));
    json.insert(QStringLiteral("filesProcessed"),
                QString::number(result.progress.filesProcessed));
    json.insert(QStringLiteral("bytesTotal"),
                QString::number(result.progress.bytesTotal));
    json.insert(QStringLiteral("bytesCompared"),
                QString::number(result.progress.bytesCompared));
    json.insert(QStringLiteral("entriesRetained"), result.entries.size());
    if (!result.error.isEmpty()) {
        json.insert(QStringLiteral("error"), result.error);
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
    json.insert(QStringLiteral("maxChannelDifference"), result.maxChannelDifference);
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
    return commandline::ErrorExit;
}

} // namespace

namespace commandline {

bool isCliRequest(int argc, char* argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--binary-compare") == 0
            || std::strcmp(argv[i], "--text-compare") == 0
            || std::strcmp(argv[i], "--text-merge") == 0
            || std::strcmp(argv[i], "--table-compare") == 0
            || std::strcmp(argv[i], "--executable-compare") == 0
            || std::strcmp(argv[i], "--media-compare") == 0
            || std::strcmp(argv[i], "--registry-compare") == 0
            || std::strcmp(argv[i], "--folder-compare") == 0
            || std::strcmp(argv[i], "--image-compare") == 0
            || std::strcmp(argv[i], "--archive-compare") == 0
            || std::strcmp(argv[i], "--auto-compare") == 0
            || std::strcmp(argv[i], "--cli-help") == 0
            || std::strcmp(argv[i], "--cli-version") == 0) {
            return true;
        }
    }
    return false;
}

int run(const QStringList& arguments, QTextStream* output, QTextStream* errorOutput)
{
    QCommandLineParser parser;
    parser.setApplicationDescription(text("Compare 对比大师命令行模式"));
    parser.addPositionalArgument(text("路径"),
                                 text("比较模式：左侧、右侧；文本合并：基准、左侧、右侧。"),
                                 text("[路径...]"));
    const QCommandLineOption binaryOption(QStringLiteral("binary-compare"),
                                          text("执行二进制比较。"));
    const QCommandLineOption textOption(QStringLiteral("text-compare"),
                                        text("执行文本比较。"));
    const QCommandLineOption textMergeOption(QStringLiteral("text-merge"),
                                              text("执行三方文本合并。"));
    const QCommandLineOption tableOption(QStringLiteral("table-compare"),
                                         text("执行 CSV/TSV、HTML 表格或 XLSX 工作表比较。"));
    const QCommandLineOption executableOption(QStringLiteral("executable-compare"),
                                              text("比较 Windows EXE/DLL 版本信息。"));
    const QCommandLineOption mediaOption(QStringLiteral("media-compare"),
                                         text("比较 MP3/FLAC/WAV/Ogg/Opus/MP4/M4A 媒体标签。"));
    const QCommandLineOption registryOption(QStringLiteral("registry-compare"),
                                             text("比较两个 .reg 注册表导出文件。"));
    const QCommandLineOption folderOption(QStringLiteral("folder-compare"),
                                          text("递归比较两个文件夹。"));
    const QCommandLineOption imageOption(QStringLiteral("image-compare"),
                                         text("逐像素比较两个图像。"));
    const QCommandLineOption archiveOption(QStringLiteral("archive-compare"),
                                           text("比较两个 ZIP/ZIP64 目录。"));
    const QCommandLineOption autoOption(QStringLiteral("auto-compare"),
                                        text("按路径与文件格式自动选择比较模式。"));
    const QCommandLineOption helpOption(QStringLiteral("cli-help"),
                                        text("显示命令行帮助。"));
    const QCommandLineOption versionOption(QStringLiteral("cli-version"),
                                           text("显示软件版本。"));
    const QCommandLineOption startAOption(QStringLiteral("start-a"),
                                          text("A 的起始偏移，支持十进制或 0x。"), text("偏移"), QStringLiteral("0"));
    const QCommandLineOption startBOption(QStringLiteral("start-b"),
                                          text("B 的起始偏移，支持十进制或 0x。"), text("偏移"), QStringLiteral("0"));
    const QCommandLineOption lengthOption(QStringLiteral("length"),
                                          text("比较长度；0 表示到较短剩余范围末尾。"), text("字节"), QStringLiteral("0"));
    const QCommandLineOption bufferOption(QStringLiteral("buffer-mib"),
                                          text("每侧读取缓冲区 MiB，范围 1..512。"), text("MiB"), QStringLiteral("64"));
    const QCommandLineOption maxOption(QStringLiteral("max-differences"),
                                       text("最多保留的差异段数，范围 1..1000000。"), text("数量"), QStringLiteral("2000"));
    const QCommandLineOption allOption(QStringLiteral("all-differences"),
                                       text("保留全部差异段并完整扫描。"));
    const QCommandLineOption continueOption(QStringLiteral("continue-after-limit"),
                                            text("达到保留上限后继续扫描剩余范围。"));
    const QCommandLineOption reportOption(QStringLiteral("report"),
                                          text("写入 UTF-8 BOM CSV 或 HTML 报告。"), text("路径"));
    const QCommandLineOption progressOption(QStringLiteral("progress"),
                                            text("向标准错误输出比较进度。"));
    const QCommandLineOption ignoreWhitespaceOption(QStringLiteral("ignore-whitespace"),
                                                     text("文本比较时忽略空白差异。"));
    const QCommandLineOption ignoreLeadWsOption(QStringLiteral("ignore-lead-ws"),
                                                text("文本比较时忽略行首空白。"));
    const QCommandLineOption ignoreInnerWsOption(QStringLiteral("ignore-inner-ws"),
                                                 text("文本比较时忽略行中空白变化。"));
    const QCommandLineOption ignoreTrailWsOption(QStringLiteral("ignore-trail-ws"),
                                                 text("文本比较时忽略行尾空白。"));
    const QCommandLineOption ignoreCaseOption(QStringLiteral("ignore-case"),
                                               text("文本比较时忽略大小写。"));
    const QCommandLineOption compareEolOption(QStringLiteral("compare-eol"),
                                              text("文本比较时区分行尾换行符（CRLF/LF/CR）。"));
    const QCommandLineOption ignoreCommentsOption(QStringLiteral("ignore-comments"),
                                                  text("文本比较时忽略常见语言注释。"));
    const QCommandLineOption ignoreRegexOption(QStringLiteral("ignore-regex"),
                                               text("文本比较时按正则表达式标记不重要内容（可重复）。"),
                                               text("正则"));
    const QCommandLineOption showMinorOption(QStringLiteral("show-minor"),
                                             text("在文本比较结果中保留并标记不重要差异。"));
    const QCommandLineOption alignOption(QStringLiteral("align"),
                                         text("文本对齐算法：standard、myers、patience 或 unaligned。"),
                                         text("模式"), QStringLiteral("standard"));
    const QCommandLineOption skewOption(QStringLiteral("skew-tolerance"),
                                        text("文本对齐歪斜容差行数，范围 1..100000。"),
                                        text("行数"), QStringLiteral("2000"));
    const QCommandLineOption neverAlignOption(QStringLiteral("never-align-diffs"),
                                              text("文本比较时绝不将不同行对齐为修改行。"));
    const QCommandLineOption noClosenessOption(QStringLiteral("no-closeness"),
                                               text("文本标准对齐时关闭差异块内接近匹配。"));
    const QCommandLineOption lookaheadOption(QStringLiteral("lookahead-lines"),
                                              text("文本重同步前瞻记录数，范围 1..1024。"),
                                              text("数量"), QStringLiteral("32"));
    const QCommandLineOption segmentOption(QStringLiteral("segment-kib"),
                                            text("单个文本片段上限 KiB，范围 1..65536。"),
                                            text("KiB"), QStringLiteral("256"));
    const QCommandLineOption mergeOutputOption(QStringLiteral("merge-output"),
                                                text("写入三方文本合并结果。"), text("路径"));
    const QCommandLineOption mergeInputOption(QStringLiteral("merge-input-mib"),
                                               text("三个合并输入的总内存上限 MiB，范围 1..512。"),
                                               text("MiB"), QStringLiteral("64"));
    const QCommandLineOption mergeOutputLimitOption(QStringLiteral("merge-output-mib"),
                                                     text("合并结果内存上限 MiB，范围 1..1024。"),
                                                     text("MiB"), QStringLiteral("256"));
    const QCommandLineOption mergeLinesOption(QStringLiteral("merge-max-lines"),
                                               text("每个合并输入的最大行数，范围 1..5000000。"),
                                               text("数量"), QStringLiteral("1000000"));
    const QCommandLineOption delimiterOption(QStringLiteral("delimiter"),
                                              text("表格分隔符：comma、tab、semicolon 或 pipe。"),
                                              text("名称"), QStringLiteral("comma"));
    const QCommandLineOption noHeaderOption(QStringLiteral("no-header"),
                                             text("表格首行不是表头。"));
    const QCommandLineOption keyColumnOption(QStringLiteral("key-column"),
                                              text("表格关键列编号，可重复。"), text("列"));
    const QCommandLineOption ignoredColumnOption(QStringLiteral("ignore-column"),
                                                  text("表格忽略列编号，可重复。"), text("列"));
    const QCommandLineOption alignHeaderOption(QStringLiteral("align-columns-by-header"),
                                                text("按唯一表头名称对齐左右列。"));
    const QCommandLineOption numericToleranceOption(QStringLiteral("numeric-tolerance"),
                                                     text("表格数字绝对容差。"), text("数值"), QStringLiteral("0"));
    const QCommandLineOption dateTimeToleranceOption(QStringLiteral("datetime-tolerance-seconds"),
                                                      text("表格日期时间容差秒。"), text("秒"), QStringLiteral("0"));
    const QCommandLineOption sortByKeyOption(QStringLiteral("sort-by-key"),
                                              text("按复合关键列排序后再比较。"));
    const QCommandLineOption sortMemoryOption(QStringLiteral("sort-memory-mib"),
                                               text("外部排序内存 MiB，范围 1..512。"), text("MiB"), QStringLiteral("64"));
    const QCommandLineOption sortTempOption(QStringLiteral("sort-temp"),
                                             text("外部排序临时目录。"), text("路径"));
    const QCommandLineOption xlsxSheetOption(QStringLiteral("xlsx-sheet"),
                                             text("XLSX 工作表名称（或左侧工作表名称）；留空时优先同名或首表。"),
                                             text("名称"));
    const QCommandLineOption xlsxRightSheetOption(QStringLiteral("xlsx-right-sheet"),
                                                  text("右侧 XLSX 工作表名称，支持与左侧异名工作表比对。"),
                                                  text("名称"));
    const QCommandLineOption xlsxMergeModeOption(QStringLiteral("xlsx-merge-mode"),
                                                 text("合并单元格模式：expand（展开填充，默认）或 top-left（仅左上角）。"),
                                                 text("模式"), QStringLiteral("expand"));
    const QCommandLineOption xlsxFormulaModeOption(QStringLiteral("xlsx-formula-mode"),
                                                   text("XLSX 公式比较模式：value（缓存值，默认）或 formula（公式文本）。"),
                                                   text("模式"), QStringLiteral("value"));
    const QCommandLineOption htmlTableOption(QStringLiteral("html-table"),
                                             text("HTML 表格序号（从 0 开始，默认 0）。"),
                                             text("序号"), QStringLiteral("0"));
    const QCommandLineOption tableLookaheadOption(QStringLiteral("table-lookahead"),
                                                   text("表格关键列重同步窗口，范围 1..1024。"),
                                                   text("数量"), QStringLiteral("16"));
    const QCommandLineOption recordSizeOption(QStringLiteral("record-mib"),
                                               text("单条表格记录上限 MiB，范围 1..64。"),
                                               text("MiB"), QStringLiteral("1"));
    const QCommandLineOption sizeOnlyOption(QStringLiteral("size-only"),
                                            text("文件夹模式仅按大小比较共同文件。"));
    const QCommandLineOption folderBlockOption(QStringLiteral("folder-block-mib"),
                                               text("文件夹内容比较块 MiB，范围 1..512。"),
                                               text("MiB"), QStringLiteral("8"));
    const QCommandLineOption compareModifiedTimeOption(
        QStringLiteral("compare-modified-time"),
        text("文件夹比较时同时比较修改时间。"));
    const QCommandLineOption modifiedTimeToleranceOption(
        QStringLiteral("modified-time-tolerance-seconds"),
        text("文件夹修改时间容差秒，范围 0..315360000；仅在启用修改时间比较时生效。"),
        text("秒"), QStringLiteral("0"));
    const QCommandLineOption includeOption(QStringLiteral("include"),
                                           text("文件夹包含通配模式，可重复。"), text("模式"));
    const QCommandLineOption excludeOption(QStringLiteral("exclude"),
                                           text("文件夹排除通配模式，可重复。"), text("模式"));
    const QCommandLineOption imageToleranceOption(QStringLiteral("image-tolerance"),
                                                  text("图像通道容差，范围 0..255。"),
                                                  text("数值"), QStringLiteral("0"));
    const QCommandLineOption ignoreAlphaOption(QStringLiteral("ignore-alpha"),
                                               text("图像比较时忽略 Alpha 通道。"));
    const QCommandLineOption differenceImageOption(QStringLiteral("difference-image"),
                                                   text("保存 PNG 差异图。"), text("路径"));
    const QCommandLineOption archiveTimestampOption(
        QStringLiteral("compare-archive-timestamps"),
        text("压缩包条目比较时包含 DOS 时间戳。"));
    parser.addOption(binaryOption);
    parser.addOption(textOption);
    parser.addOption(textMergeOption);
    parser.addOption(tableOption);
    parser.addOption(executableOption);
    parser.addOption(mediaOption);
    parser.addOption(registryOption);
    parser.addOption(folderOption);
    parser.addOption(imageOption);
    parser.addOption(archiveOption);
    parser.addOption(autoOption);
    parser.addOption(helpOption);
    parser.addOption(versionOption);
    parser.addOption(startAOption);
    parser.addOption(startBOption);
    parser.addOption(lengthOption);
    parser.addOption(bufferOption);
    parser.addOption(maxOption);
    parser.addOption(allOption);
    parser.addOption(continueOption);
    parser.addOption(reportOption);
    cli_v63::registerOptions(&parser);
    parser.addOption(progressOption);
    parser.addOption(ignoreWhitespaceOption);
    parser.addOption(ignoreLeadWsOption);
    parser.addOption(ignoreInnerWsOption);
    parser.addOption(ignoreTrailWsOption);
    parser.addOption(ignoreCaseOption);
    parser.addOption(compareEolOption);
    parser.addOption(ignoreCommentsOption);
    parser.addOption(ignoreRegexOption);
    parser.addOption(showMinorOption);
    parser.addOption(alignOption);
    parser.addOption(skewOption);
    parser.addOption(neverAlignOption);
    parser.addOption(noClosenessOption);
    parser.addOption(lookaheadOption);
    parser.addOption(segmentOption);
    parser.addOption(mergeOutputOption);
    parser.addOption(mergeInputOption);
    parser.addOption(mergeOutputLimitOption);
    parser.addOption(mergeLinesOption);
    parser.addOption(delimiterOption);
    parser.addOption(noHeaderOption);
    parser.addOption(keyColumnOption);
    parser.addOption(ignoredColumnOption);
    parser.addOption(alignHeaderOption);
    parser.addOption(numericToleranceOption);
    parser.addOption(dateTimeToleranceOption);
    parser.addOption(sortByKeyOption);
    parser.addOption(sortMemoryOption);
    parser.addOption(sortTempOption);
    parser.addOption(xlsxSheetOption);
    parser.addOption(xlsxRightSheetOption);
    parser.addOption(xlsxMergeModeOption);
    parser.addOption(xlsxFormulaModeOption);
    parser.addOption(htmlTableOption);
    parser.addOption(tableLookaheadOption);
    parser.addOption(recordSizeOption);
    parser.addOption(sizeOnlyOption);
    parser.addOption(folderBlockOption);
    parser.addOption(compareModifiedTimeOption);
    parser.addOption(modifiedTimeToleranceOption);
    parser.addOption(includeOption);
    parser.addOption(excludeOption);
    parser.addOption(imageToleranceOption);
    parser.addOption(ignoreAlphaOption);
    parser.addOption(differenceImageOption);
    parser.addOption(archiveTimestampOption);
    if (!parser.parse(arguments)) {
        return invocationError(parser.errorText(), output, errorOutput);
    }
    if (parser.isSet(helpOption)) {
        *output << parser.helpText();
        output->flush();
        return EqualExit;
    }
    if (parser.isSet(versionOption)) {
        *output << BINARY_FILE_COMPARER_VERSION << ' '
                << BINARY_FILE_COMPARER_BUILD << '\n';
        output->flush();
        return EqualExit;
    }
    bool binaryMode = parser.isSet(binaryOption);
    bool textMode = parser.isSet(textOption);
    const bool textMergeMode = parser.isSet(textMergeOption);
    bool tableMode = parser.isSet(tableOption);
    bool executableMode = parser.isSet(executableOption);
    bool mediaMode = parser.isSet(mediaOption);
    bool registryMode = parser.isSet(registryOption);
    bool folderMode = parser.isSet(folderOption);
    bool imageMode = parser.isSet(imageOption);
    bool archiveMode = parser.isSet(archiveOption);
    const bool autoMode = parser.isSet(autoOption);
    if (static_cast<int>(binaryMode) + static_cast<int>(textMode)
        + static_cast<int>(textMergeMode)
        + static_cast<int>(tableMode) + static_cast<int>(executableMode)
        + static_cast<int>(mediaMode) + static_cast<int>(registryMode)
        + static_cast<int>(folderMode) + static_cast<int>(imageMode)
        + static_cast<int>(archiveMode) + static_cast<int>(autoMode) != 1) {
        return invocationError(text("必须且只能选择一种比较模式。"),
                               output, errorOutput);
    }
    const QStringList positional = parser.positionalArguments();
    if ((textMergeMode && positional.size() != 3)
        || (!textMergeMode && positional.size() != 2)) {
        return invocationError(textMergeMode
                                   ? text("文本合并命令需要基准、左侧和右侧三个文件路径。")
                                   : text("比较命令需要左右两个文件路径。"),
                               output, errorOutput);
    }
    if (autoMode) {
        const QString routed = workflowrouter::routePaths(positional.at(0), positional.at(1));
        if (routed == QLatin1String("folder")) {
            folderMode = true;
        } else if (routed == QLatin1String("table")) {
            tableMode = true;
        } else if (routed == QLatin1String("image")) {
            imageMode = true;
        } else if (routed == QLatin1String("archive")) {
            archiveMode = true;
        } else if (routed == QLatin1String("executable")) {
            executableMode = true;
        } else if (routed == QLatin1String("media")) {
            mediaMode = true;
        } else if (routed == QLatin1String("registry")) {
            registryMode = true;
        } else if (routed == QLatin1String("text")) {
            textMode = true;
        } else {
            binaryMode = true;
        }
    }

    if (textMergeMode) {
        if (!parser.isSet(mergeOutputOption)) {
            return invocationError(text("文本合并必须指定 --merge-output。"),
                                   output, errorOutput);
        }
        if (parser.isSet(reportOption) || parser.isSet(allOption)
            || parser.isSet(continueOption) || parser.isSet(segmentOption)) {
            return invocationError(
                text("文本合并不接受 --report、--all-differences、--continue-after-limit 或 --segment-kib。"),
                output, errorOutput);
        }
        textmerge::TextMergeOptions mergeOptions;
        mergeOptions.ignoreWhitespace = parser.isSet(ignoreWhitespaceOption);
        mergeOptions.ignoreCase = parser.isSet(ignoreCaseOption);
        mergeOptions.ignoreComments = parser.isSet(ignoreCommentsOption);
        QString parseError;
        quint64 value = 0;
        if (!parseUnsigned(parser.value(lookaheadOption), text("--lookahead-lines"),
                           &value, &parseError)
            || value < 1 || value > 4096) {
            return invocationError(parseError.isEmpty()
                                       ? text("--lookahead-lines 必须在 1 到 4096 之间。")
                                       : parseError,
                                   output, errorOutput);
        }
        mergeOptions.lookaheadLines = static_cast<int>(value);
        if (!parseUnsigned(parser.value(mergeInputOption), text("--merge-input-mib"),
                           &value, &parseError)
            || value < 1 || value > 512) {
            return invocationError(parseError.isEmpty()
                                       ? text("--merge-input-mib 必须在 1 到 512 之间。")
                                       : parseError,
                                   output, errorOutput);
        }
        mergeOptions.maxInputBytes = value * 1024ull * 1024ull;
        if (!parseUnsigned(parser.value(mergeOutputLimitOption), text("--merge-output-mib"),
                           &value, &parseError)
            || value < 1 || value > 1024) {
            return invocationError(parseError.isEmpty()
                                       ? text("--merge-output-mib 必须在 1 到 1024 之间。")
                                       : parseError,
                                   output, errorOutput);
        }
        mergeOptions.maxOutputBytes = value * 1024ull * 1024ull;
        if (!parseUnsigned(parser.value(mergeLinesOption), text("--merge-max-lines"),
                           &value, &parseError)
            || value < 1 || value > 5000000) {
            return invocationError(parseError.isEmpty()
                                       ? text("--merge-max-lines 必须在 1 到 5000000 之间。")
                                       : parseError,
                                   output, errorOutput);
        }
        mergeOptions.maxLines = value;
        textmerge::TextMergeResult mergeResult;
        {
            consolecancel::ScopedCancelGuard cancelGuard;
            const bool showMergeProgress = parser.isSet(progressOption);
            mergeResult = textmerge::mergeTextFiles(
                positional.at(0), positional.at(1), positional.at(2), mergeOptions,
                []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
                [showMergeProgress, errorOutput](const textmerge::TextMergeProgress& progress) {
                    if (showMergeProgress) {
                        *errorOutput << text("progress read=%1 total=%2 conflicts=%3\n")
                            .arg(progress.inputBytesRead).arg(progress.totalInputBytes)
                            .arg(progress.conflictsFound);
                        errorOutput->flush();
                    }
                });
        }
        const QString outputPath = parser.value(mergeOutputOption);
        if (mergeResult.ok) {
            QString saveError;
            if (!checkOutput(QFileInfo(outputPath), positional, &saveError)
                || !textmerge::saveMergedText(outputPath, mergeResult.mergedText, &saveError)) {
                return invocationError(saveError, output, errorOutput);
            }
        }
        writeJson(output, textMergeResultJson(mergeResult, outputPath));
        if (mergeResult.canceled) return CanceledExit;
        if (!mergeResult.ok) return ErrorExit;
        return mergeResult.clean ? EqualExit : DifferentExit;
    }

    if (textMode) {
        if (parser.isSet(allOption)) {
            return invocationError(text("--all-differences 仅适用于二进制比较，不适用于文本比较。"),
                                   output, errorOutput);
        }
        textcompare::TextCompareOptions textOptions;
        textOptions.ignoreWhitespace = parser.isSet(ignoreWhitespaceOption);
        textOptions.ignoreLeadWs = parser.isSet(ignoreLeadWsOption);
        textOptions.ignoreInnerWs = parser.isSet(ignoreInnerWsOption);
        textOptions.ignoreTrailWs = parser.isSet(ignoreTrailWsOption);
        textOptions.ignoreCase = parser.isSet(ignoreCaseOption);
        textOptions.compareEol = parser.isSet(compareEolOption);
        textOptions.ignoreComments = parser.isSet(ignoreCommentsOption);
        textOptions.ignorePatterns = parser.values(ignoreRegexOption);
        textOptions.hideMinor = !parser.isSet(showMinorOption);
        bool alignOk = true;
        textOptions.alignMode = textcompare::parseAlignMode(parser.value(alignOption), &alignOk);
        if (!alignOk) {
            return invocationError(text("--align 仅支持 standard、myers、patience 或 unaligned。"),
                                   output, errorOutput);
        }
        textOptions.neverAlignDiffs = parser.isSet(neverAlignOption);
        textOptions.useCloseness = !parser.isSet(noClosenessOption);
        QString textParseError;
        quint64 textValue = 0;
        if (!parseUnsigned(parser.value(skewOption), text("--skew-tolerance"),
                           &textValue, &textParseError)
            || textValue < 1 || textValue > 100000) {
            return invocationError(textParseError.isEmpty()
                                       ? text("--skew-tolerance 必须在 1 到 100000 之间。")
                                       : textParseError,
                                   output, errorOutput);
        }
        textOptions.skewTolerance = static_cast<int>(textValue);
        if (!parseUnsigned(parser.value(lookaheadOption), text("--lookahead-lines"),
                           &textValue, &textParseError)
            || textValue < 1 || textValue > 1024) {
            return invocationError(textParseError.isEmpty()
                                       ? text("--lookahead-lines 必须在 1 到 1024 之间。")
                                       : textParseError,
                                   output, errorOutput);
        }
        textOptions.lookaheadLines = static_cast<int>(textValue);
        if (!parseUnsigned(parser.value(segmentOption), text("--segment-kib"),
                           &textValue, &textParseError)
            || textValue < 1 || textValue > 65536) {
            return invocationError(textParseError.isEmpty()
                                       ? text("--segment-kib 必须在 1 到 65536 之间。")
                                       : textParseError,
                                   output, errorOutput);
        }
        textOptions.maxSegmentBytes = static_cast<qint64>(textValue * 1024ull);
        if (!parseUnsigned(parser.value(maxOption), text("--max-differences"),
                           &textValue, &textParseError)
            || textValue < 1 || textValue > 1000000) {
            return invocationError(textParseError.isEmpty()
                                       ? text("--max-differences 必须在 1 到 1000000 之间。")
                                       : textParseError,
                                   output, errorOutput);
        }
        textOptions.maxDifferences = textValue;
        textOptions.stopAfterMaxDifferences = !parser.isSet(continueOption);
        textcompare::TextCompareResult textResult;
        {
            consolecancel::ScopedCancelGuard cancelGuard;
            const bool showTextProgress = parser.isSet(progressOption);
            textResult = textcompare::compareTextFiles(
                positional.at(0),
                positional.at(1),
                textOptions,
                []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
                [showTextProgress, errorOutput](const textcompare::TextProgress& progress) {
                    if (showTextProgress) {
                        *errorOutput << text("progress readA=%1 sizeA=%2 readB=%3 sizeB=%4 differences=%5\n")
                                            .arg(progress.bytesReadA).arg(progress.sizeA)
                                            .arg(progress.bytesReadB).arg(progress.sizeB)
                                            .arg(progress.differencesFound);
                        errorOutput->flush();
                    }
                });
        }
        if (textResult.ok && parser.isSet(reportOption)) {
            const QString reportPath = parser.value(reportOption);
            QString reportError;
            bool saved = checkOutput(QFileInfo(reportPath), positional, &reportError);
            if (saved) {
                if (isHtmlReportPath(reportPath)) {
                    QVector<QStringList> rows;
                    for (const auto& d : textResult.differences) {
                        rows.append(QStringList{QString::number(d.lineA), QString::number(d.lineB), d.textA, d.textB});
                    }
                    saved = saveCliHtmlReport(
                        reportPath, text("文本比较报告"),
                        {{text("左侧文件"), positional.at(0)}, {text("右侧文件"), positional.at(1)},
                         {text("差异数"), QString::number(textResult.progress.differencesFound)}},
                        {text("左侧行"), text("右侧行"), text("左侧内容"), text("右侧内容")},
                        rows, &reportError);
                } else {
                    saved = textcompare::saveTextReportCsv(
                        reportPath, positional.at(0), positional.at(1), textOptions,
                        textResult.progress.differencesFound, textResult.maxDifferencesReached,
                        textResult.differences, &reportError);
                }
            }
            if (!saved) {
                return invocationError(reportError, output, errorOutput);
            }
        }
        if (textResult.ok && !cli_v63::maybeSaveTextPatch(parser, positional, &textParseError)) return invocationError(textParseError, output, errorOutput);
        writeJson(output, textResultJson(textResult));
        if (textResult.canceled) {
            return CanceledExit;
        }
        if (!textResult.ok) {
            return ErrorExit;
        }
        return textResult.equal ? EqualExit : DifferentExit;
    }

    if (tableMode) {
        if (parser.isSet(allOption) || parser.isSet(continueOption)) {
            return invocationError(
                text("表格模式不接受 --all-differences 或 --continue-after-limit。"),
                output, errorOutput);
        }
        tablecompare::TableCompareOptions tableOptions;
        const QString delimiter = parser.value(delimiterOption).trimmed().toLower();
        if (delimiter == QStringLiteral("comma")) {
            tableOptions.delimiter = ',';
        } else if (delimiter == QStringLiteral("tab")) {
            tableOptions.delimiter = '\t';
        } else if (delimiter == QStringLiteral("semicolon")) {
            tableOptions.delimiter = ';';
        } else if (delimiter == QStringLiteral("pipe")) {
            tableOptions.delimiter = '|';
        } else {
            return invocationError(text("--delimiter 必须是 comma、tab、semicolon 或 pipe。"),
                                   output, errorOutput);
        }
        tableOptions.hasHeader = !parser.isSet(noHeaderOption);
        tableOptions.alignColumnsByHeader = parser.isSet(alignHeaderOption);
        tableOptions.ignoreWhitespace = parser.isSet(ignoreWhitespaceOption);
        tableOptions.ignoreCase = parser.isSet(ignoreCaseOption);
        QString tableParseError;
        quint64 tableValue = 0;
        const QStringList keyValues = parser.values(keyColumnOption);
        for (int i = 0; i < keyValues.size(); ++i) {
            if (!parseUnsigned(keyValues.at(i), text("--key-column"),
                               &tableValue, &tableParseError)
                || tableValue > 4095) {
                return invocationError(tableParseError.isEmpty()
                                           ? text("--key-column 必须在 0 到 4095 之间。")
                                           : tableParseError,
                                       output, errorOutput);
            }
            const int column = static_cast<int>(tableValue);
            if (column == tableOptions.keyColumn || tableOptions.keyColumns.contains(column)) {
                return invocationError(text("--key-column 不能重复。"), output, errorOutput);
            }
            if (tableOptions.keyColumn < 0) {
                tableOptions.keyColumn = column;
            } else {
                tableOptions.keyColumns.append(column);
            }
        }
        const QStringList ignoredValues = parser.values(ignoredColumnOption);
        for (int i = 0; i < ignoredValues.size(); ++i) {
            if (!parseUnsigned(ignoredValues.at(i), text("--ignore-column"),
                               &tableValue, &tableParseError)
                || tableValue > 4095) {
                return invocationError(tableParseError.isEmpty()
                                           ? text("--ignore-column 必须在 0 到 4095 之间。")
                                           : tableParseError,
                                       output, errorOutput);
            }
            const int column = static_cast<int>(tableValue);
            if (tableOptions.ignoredColumns.contains(column)) {
                return invocationError(text("--ignore-column 不能重复。"), output, errorOutput);
            }
            tableOptions.ignoredColumns.insert(column);
        }
        bool doubleOk = false;
        tableOptions.numericTolerance = parser.value(numericToleranceOption).toDouble(&doubleOk);
        if (!doubleOk || !qIsFinite(tableOptions.numericTolerance)
            || tableOptions.numericTolerance < 0.0
            || tableOptions.numericTolerance > 1.0e100) {
            return invocationError(text("--numeric-tolerance 必须是 0 到 1e100 的数值。"),
                                   output, errorOutput);
        }
        if (!parseUnsigned(parser.value(dateTimeToleranceOption),
                           text("--datetime-tolerance-seconds"),
                           &tableValue, &tableParseError)
            || tableValue > 315360000ull) {
            return invocationError(tableParseError.isEmpty()
                                       ? text("--datetime-tolerance-seconds 超出有效范围。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        tableOptions.dateTimeToleranceSeconds = static_cast<qint64>(tableValue);
        if (!parseUnsigned(parser.value(tableLookaheadOption), text("--table-lookahead"),
                           &tableValue, &tableParseError)
            || tableValue < 1 || tableValue > 1024) {
            return invocationError(tableParseError.isEmpty()
                                       ? text("--table-lookahead 必须在 1 到 1024 之间。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        tableOptions.lookaheadRecords = static_cast<int>(tableValue);
        if (!parseUnsigned(parser.value(recordSizeOption), text("--record-mib"),
                           &tableValue, &tableParseError)
            || tableValue < 1 || tableValue > 64) {
            return invocationError(tableParseError.isEmpty()
                                       ? text("--record-mib 必须在 1 到 64 之间。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        tableOptions.maxRecordBytes = static_cast<qint64>(tableValue * 1024ull * 1024ull);
        if (!parseUnsigned(parser.value(maxOption), text("--max-differences"),
                           &tableValue, &tableParseError)
            || tableValue < 1 || tableValue > 1000000) {
            return invocationError(tableParseError.isEmpty()
                                       ? text("--max-differences 必须在 1 到 1000000 之间。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        tableOptions.maxDifferences = tableValue;
        tableOptions.sortByKeyColumns = parser.isSet(sortByKeyOption);
        if (!parseUnsigned(parser.value(sortMemoryOption), text("--sort-memory-mib"),
                           &tableValue, &tableParseError)
            || tableValue < 1 || tableValue > 512) {
            return invocationError(tableParseError.isEmpty()
                                       ? text("--sort-memory-mib 必须在 1 到 512 之间。")
                                       : tableParseError,
                                   output, errorOutput);
        }
        tableOptions.sortMemoryBytes = static_cast<qint64>(tableValue * 1024ull * 1024ull);
        tableOptions.sortTemporaryDirectory = parser.value(sortTempOption).trimmed();

        const bool leftXlsx = xlsxcompare::isXlsxPath(positional.at(0));
        const bool rightXlsx = xlsxcompare::isXlsxPath(positional.at(1));
        const bool leftHtml = htmltable::isHtmlPath(positional.at(0));
        const bool rightHtml = htmltable::isHtmlPath(positional.at(1));
        if ((parser.isSet(xlsxSheetOption) || parser.isSet(xlsxRightSheetOption))
            && !leftXlsx && !rightXlsx) {
            return invocationError(text("--xlsx-sheet / --xlsx-right-sheet 仅适用于包含 XLSX 的比较。"),
                                   output, errorOutput);
        }
        const QString mergeModeRaw = parser.value(xlsxMergeModeOption).trimmed().toLower();
        if (mergeModeRaw == QLatin1String("expand")) {
            tableOptions.mergeMode = 0;
        } else if (mergeModeRaw == QLatin1String("top-left")) {
            tableOptions.mergeMode = 1;
        } else {
            return invocationError(text("--xlsx-merge-mode 仅支持 expand 或 top-left。"),
                                   output, errorOutput);
        }
        const QString formulaModeRaw = parser.value(xlsxFormulaModeOption).trimmed().toLower();
        if (formulaModeRaw == QLatin1String("value")) {
            tableOptions.formulaMode = 0;
        } else if (formulaModeRaw == QLatin1String("formula")) {
            tableOptions.formulaMode = 1;
        } else {
            return invocationError(text("--xlsx-formula-mode 仅支持 value 或 formula。"),
                                   output, errorOutput);
        }
        if (parser.isSet(htmlTableOption)) {
            quint64 htmlIdx = 0;
            if (!parseUnsigned(parser.value(htmlTableOption), text("--html-table"),
                               &htmlIdx, &tableParseError)
                || htmlIdx > 10000) {
                return invocationError(tableParseError.isEmpty()
                                           ? text("--html-table 必须是非负整数。")
                                           : tableParseError,
                                       output, errorOutput);
            }
            tableOptions.leftHtmlTable = static_cast<int>(htmlIdx);
            tableOptions.rightHtmlTable = static_cast<int>(htmlIdx);
        }

        QString leftPath = positional.at(0);
        QString rightPath = positional.at(1);
        char leftDelim = tableOptions.delimiter;
        char rightDelim = tableOptions.delimiter;
        QTemporaryDir tableTempDir;
        consolecancel::ScopedCancelGuard cancelGuard;
        if ((leftXlsx || rightXlsx || leftHtml || rightHtml) && !tableTempDir.isValid()) {
            return invocationError(text("无法创建表格转换临时目录。"), output, errorOutput);
        }

        xlsxcompare::ReadOptions xlsxOpts;
        xlsxOpts.mergeMode = tableOptions.mergeMode == 1
            ? xlsxcompare::MergeMode::TopLeft : xlsxcompare::MergeMode::ExpandFill;
        xlsxOpts.formulaMode = tableOptions.formulaMode == 1
            ? xlsxcompare::FormulaMode::FormulaText : xlsxcompare::FormulaMode::CachedValue;
        const xlsxcompare::CancelCallback shouldCancel =
            []() { return consolecancel::ScopedCancelGuard::isCanceled(); };

        QString leftSheet = parser.value(xlsxSheetOption).trimmed();
        QString rightSheet = parser.isSet(xlsxRightSheetOption)
            ? parser.value(xlsxRightSheetOption).trimmed()
            : leftSheet;
        QString xlsxError;
        if (leftXlsx && rightXlsx) {
            if (!xlsxcompare::chooseSheetPair(leftPath, rightPath, leftSheet, rightSheet,
                                              &leftSheet, &rightSheet, &xlsxError)) {
                return invocationError(xlsxError, output, errorOutput);
            }
        } else if (leftXlsx) {
            leftSheet = xlsxcompare::chooseSingleSheet(leftPath, leftSheet, &xlsxError);
            if (leftSheet.isEmpty()) return invocationError(xlsxError, output, errorOutput);
        } else if (rightXlsx) {
            rightSheet = xlsxcompare::chooseSingleSheet(rightPath, rightSheet, &xlsxError);
            if (rightSheet.isEmpty()) return invocationError(xlsxError, output, errorOutput);
        }

        if (leftXlsx) {
            leftPath = tableTempDir.filePath(QStringLiteral("left.tsv"));
            if (!xlsxcompare::convertSheetToTsv(positional.at(0), leftSheet, leftPath,
                                                &xlsxError, shouldCancel, xlsxOpts)) {
                if (consolecancel::ScopedCancelGuard::isCanceled()) return CanceledExit;
                return invocationError(xlsxError, output, errorOutput);
            }
            leftDelim = '\t';
            tableOptions.leftSheetName = leftSheet;
        } else if (leftHtml) {
            leftPath = tableTempDir.filePath(QStringLiteral("left.tsv"));
            htmltable::ParseOptions htmlOpts;
            htmlOpts.tableIndex = tableOptions.leftHtmlTable;
            htmlOpts.expandMerged = tableOptions.mergeMode != 1;
            if (!htmltable::convertToTabSeparated(positional.at(0), leftPath,
                                                  tableOptions.hasHeader, &tableParseError, htmlOpts)) {
                return invocationError(tableParseError, output, errorOutput);
            }
            leftDelim = '\t';
        }
        if (rightXlsx) {
            rightPath = tableTempDir.filePath(QStringLiteral("right.tsv"));
            if (!xlsxcompare::convertSheetToTsv(positional.at(1), rightSheet, rightPath,
                                                &xlsxError, shouldCancel, xlsxOpts)) {
                if (consolecancel::ScopedCancelGuard::isCanceled()) return CanceledExit;
                return invocationError(xlsxError, output, errorOutput);
            }
            rightDelim = '\t';
            tableOptions.rightSheetName = rightSheet;
        } else if (rightHtml) {
            rightPath = tableTempDir.filePath(QStringLiteral("right.tsv"));
            htmltable::ParseOptions htmlOpts;
            htmlOpts.tableIndex = tableOptions.rightHtmlTable;
            htmlOpts.expandMerged = tableOptions.mergeMode != 1;
            if (!htmltable::convertToTabSeparated(positional.at(1), rightPath,
                                                  tableOptions.hasHeader, &tableParseError, htmlOpts)) {
                return invocationError(tableParseError, output, errorOutput);
            }
            rightDelim = '\t';
        }
        tableOptions.delimiter = leftDelim;
        tableOptions.delimiterB = rightDelim;
        if (leftXlsx && rightXlsx && leftSheet == rightSheet) {
            tableOptions.xlsxSheetName = leftSheet;
        }

        const bool showTableProgress = parser.isSet(progressOption);
        const tablecompare::TableCompareResult tableResult = tablecompare::compareTables(
            leftPath,
            rightPath,
            tableOptions,
            []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
            [showTableProgress, errorOutput](const tablecompare::TableProgress& progress) {
                if (showTableProgress) {
                    *errorOutput << text("progress readA=%1 sizeA=%2 readB=%3 sizeB=%4 differences=%5 phase=%6\n")
                                        .arg(progress.bytesReadA).arg(progress.sizeA)
                                        .arg(progress.bytesReadB).arg(progress.sizeB)
                                        .arg(progress.differencesFound)
                                        .arg(static_cast<int>(progress.phase));
                    errorOutput->flush();
                }
            });
        if (tableResult.ok && parser.isSet(reportOption)) {
            const QString reportPath = parser.value(reportOption);
            const bool htmlReport = reportPath.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)
                || reportPath.endsWith(QStringLiteral(".htm"), Qt::CaseInsensitive);
            QString reportError;
            const bool saved = checkOutput(QFileInfo(reportPath), positional, &reportError)
                && (htmlReport
                    ? tablecompare::saveTableReportHtml(reportPath, positional.at(0), positional.at(1),
                                                        tableOptions, tableResult, &reportError)
                    : tablecompare::saveTableReportCsv(reportPath, positional.at(0), positional.at(1),
                                                       tableOptions, tableResult, &reportError));
            if (!saved) {
                return invocationError(reportError, output, errorOutput);
            }
        }
        writeJson(output, tableResultJson(tableResult));
        if (tableResult.canceled) {
            return CanceledExit;
        }
        if (!tableResult.ok) {
            return ErrorExit;
        }
        return tableResult.equal ? EqualExit : DifferentExit;
    }

    if (executableMode) {
        executablecompare::ExecutableCompareResult executableResult;
        {
            consolecancel::ScopedCancelGuard cancelGuard;
            const bool showExecutableProgress = parser.isSet(progressOption);
            executableResult =
                executablecompare::compareExecutables(
                    positional.at(0),
                    positional.at(1),
                    []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
                    [showExecutableProgress, errorOutput](
                        const executablecompare::ExecutableProgress& progress) {
                        if (showExecutableProgress) {
                            *errorOutput << text("progress files=%1 total=%2\n")
                                                .arg(progress.filesProcessed)
                                                .arg(progress.filesTotal);
                            errorOutput->flush();
                        }
                    });
        }
        if (executableResult.ok && parser.isSet(reportOption)) {
            const QString reportPath = parser.value(reportOption);
            QString reportError;
            bool saved = checkOutput(QFileInfo(reportPath), positional, &reportError);
            if (saved) {
                if (isHtmlReportPath(reportPath)) {
                    QVector<QStringList> rows;
                    for (const auto& f : executableResult.differences) {
                        rows.append(QStringList{text("不同"), f.field, f.leftValue, f.rightValue});
                    }
                    saved = saveCliHtmlReport(
                        reportPath, text("PE / 版本比较报告"),
                        {{text("左侧文件"), positional.at(0)}, {text("右侧文件"), positional.at(1)}},
                        {text("状态"), text("字段"), text("左侧值"), text("右侧值")},
                        rows, &reportError);
                } else {
                    saved = executablecompare::saveExecutableReportCsv(
                        reportPath, executableResult, &reportError);
                }
            }
            if (!saved) {
                return invocationError(reportError, output, errorOutput);
            }
        }
        writeJson(output, executableResultJson(executableResult));
        if (executableResult.canceled) {
            return CanceledExit;
        }
        if (!executableResult.ok) {
            return ErrorExit;
        }
        return executableResult.equal ? EqualExit : DifferentExit;
    }

    if (mediaMode) {
        mediacompare::MediaCompareResult mediaResult;
        {
            consolecancel::ScopedCancelGuard cancelGuard;
            const bool showMediaProgress = parser.isSet(progressOption);
            mediaResult = mediacompare::compareMediaTags(
                positional.at(0), positional.at(1),
                []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
                [showMediaProgress, errorOutput](const mediacompare::MediaProgress& progress) {
                    if (showMediaProgress) {
                        *errorOutput << text("progress files=%1 total=%2 metadataBytes=%3\n")
                                            .arg(progress.filesProcessed)
                                            .arg(progress.filesTotal)
                                            .arg(progress.metadataBytesRead);
                        errorOutput->flush();
                    }
                });
        }
        if (mediaResult.ok && parser.isSet(reportOption)) {
            const QString reportPath = parser.value(reportOption);
            QString reportError;
            bool saved = checkOutput(QFileInfo(reportPath), positional, &reportError);
            if (saved) {
                if (isHtmlReportPath(reportPath)) {
                    QVector<QStringList> rows;
                    for (const auto& f : mediaResult.differences) {
                        rows.append(QStringList{text("不同"), f.field, f.leftValue, f.rightValue});
                    }
                    saved = saveCliHtmlReport(
                        reportPath, text("媒体标签比较报告"),
                        {{text("左侧文件"), positional.at(0)}, {text("右侧文件"), positional.at(1)}},
                        {text("状态"), text("标签"), text("左侧值"), text("右侧值")},
                        rows, &reportError);
                } else {
                    saved = mediacompare::saveMediaReportCsv(
                        reportPath, mediaResult, &reportError);
                }
            }
            if (!saved) {
                return invocationError(reportError, output, errorOutput);
            }
        }
        writeJson(output, mediaResultJson(mediaResult));
        if (mediaResult.canceled) {
            return CanceledExit;
        }
        if (!mediaResult.ok) {
            return ErrorExit;
        }
        return mediaResult.equal ? EqualExit : DifferentExit;
    }

    if (registryMode) {
        registrycompare::RegistryCompareOptions registryOptions;
        QString parseError;
        quint64 value = 0;
        if (!parseUnsigned(parser.value(sortMemoryOption), text("--sort-memory-mib"),
                           &value, &parseError)
            || value < 1 || value > 512) {
            return invocationError(parseError.isEmpty()
                                       ? text("--sort-memory-mib 必须在 1 到 512 之间。")
                                       : parseError,
                                   output, errorOutput);
        }
        registryOptions.sortMemoryBytes = static_cast<qint64>(value * 1024ull * 1024ull);
        registryOptions.sortTemporaryDirectory = parser.value(sortTempOption);
        if (!parseUnsigned(parser.value(maxOption), text("--max-differences"),
                           &value, &parseError)
            || value < 1 || value > 1000000) {
            return invocationError(parseError.isEmpty()
                                       ? text("--max-differences 必须在 1 到 1000000 之间。")
                                       : parseError,
                                   output, errorOutput);
        }
        registryOptions.maxDifferences = value;
        registrycompare::RegistryCompareResult registryResult;
        {
            consolecancel::ScopedCancelGuard cancelGuard;
            const bool showRegistryProgress = parser.isSet(progressOption);
            registryResult =
                registrycompare::compareRegistryExports(
                    positional.at(0), positional.at(1), registryOptions,
                    []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
                    [showRegistryProgress, errorOutput](
                        const registrycompare::RegistryProgress& progress) {
                        if (showRegistryProgress) {
                            *errorOutput << text("progress phase=%1 bytesA=%2 bytesB=%3 entries=%4 differences=%5\n")
                                                 .arg(static_cast<int>(progress.phase))
                                                 .arg(progress.bytesReadA)
                                                 .arg(progress.bytesReadB)
                                                 .arg(progress.entriesA + progress.entriesB)
                                                 .arg(progress.differencesFound);
                            errorOutput->flush();
                        }
                    });
        }
        if (registryResult.ok && parser.isSet(reportOption)) {
            const QString reportPath = parser.value(reportOption);
            QString reportError;
            bool saved = checkOutput(QFileInfo(reportPath), positional, &reportError);
            if (saved) {
                if (isHtmlReportPath(reportPath)) {
                    QVector<QStringList> rows;
                    for (const auto& d : registryResult.differences) {
                        const QString kind = d.kind == registrycompare::LeftOnly ? text("仅左侧")
                            : (d.kind == registrycompare::RightOnly ? text("仅右侧") : text("已修改"));
                        rows.append(QStringList{kind, d.identity, d.typeA, d.valueA, d.valueB});
                    }
                    saved = saveCliHtmlReport(
                        reportPath, text("注册表导出比较报告"),
                        {{text("左侧文件"), positional.at(0)}, {text("右侧文件"), positional.at(1)}},
                        {text("状态"), text("键路径"), text("值名"), text("左侧值"), text("右侧值")},
                        rows, &reportError);
                } else {
                    saved = registrycompare::saveRegistryReportCsv(
                        reportPath, registryResult, &reportError);
                }
            }
            if (!saved) {
                return invocationError(reportError, output, errorOutput);
            }
        }
        writeJson(output, registryResultJson(registryResult));
        if (registryResult.canceled) return CanceledExit;
        if (!registryResult.ok) return ErrorExit;
        return registryResult.equal ? EqualExit : DifferentExit;
    }

    if (folderMode) {
        foldercompare::FolderCompareOptions folderOptions;
        folderOptions.compareContent = !parser.isSet(sizeOnlyOption);
        folderOptions.compareModifiedTimes = parser.isSet(compareModifiedTimeOption);
        QString folderParseError;
        quint64 folderValue = 0;
        if (!parseUnsigned(parser.value(folderBlockOption), text("--folder-block-mib"),
                           &folderValue, &folderParseError)
            || folderValue < 1 || folderValue > 512) {
            return invocationError(folderParseError.isEmpty()
                                       ? text("--folder-block-mib 必须在 1 到 512 之间。")
                                       : folderParseError,
                                   output, errorOutput);
        }
        folderOptions.blockSize = static_cast<qint64>(folderValue * 1024ull * 1024ull);
        if (!parseUnsigned(parser.value(modifiedTimeToleranceOption),
                           text("--modified-time-tolerance-seconds"),
                           &folderValue, &folderParseError)
            || folderValue > 315360000ull) {
            return invocationError(folderParseError.isEmpty()
                                       ? text("--modified-time-tolerance-seconds 必须在 0 到 315360000 之间。")
                                       : folderParseError,
                                   output, errorOutput);
        }
        folderOptions.modifiedTimeToleranceSeconds = static_cast<qint64>(folderValue);
        if (parser.isSet(includeOption)) {
            folderOptions.includePatterns = parser.values(includeOption);
        }
        folderOptions.excludePatterns = parser.values(excludeOption);
        foldercompare::FolderCompareResult folderResult;
        {
            consolecancel::ScopedCancelGuard cancelGuard;
            const bool showFolderProgress = parser.isSet(progressOption);
            folderResult =
                foldercompare::compareFolders(
                    positional.at(0),
                    positional.at(1),
                    folderOptions,
                    []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
                    [showFolderProgress, errorOutput](
                        const foldercompare::FolderProgress& progress) {
                        if (showFolderProgress) {
                            *errorOutput << text("progress enumerating=%1 files=%2 total=%3 bytes=%4 bytesTotal=%5\n")
                                                .arg(progress.enumerating ? 1 : 0)
                                                .arg(progress.filesProcessed)
                                                .arg(progress.filesTotal)
                                                .arg(progress.bytesCompared)
                                                .arg(progress.bytesTotal);
                            errorOutput->flush();
                        }
                    });
        }
        if (!folderResult.canceled && (folderResult.ok || !folderResult.entries.isEmpty())
            && parser.isSet(reportOption)) {
            QString reportError;
            const QFileInfo report(parser.value(reportOption));
            if (report.exists()) {
                for (const auto& entry : folderResult.entries) {
                    if (!checkOutput(report, {entry.leftPath, entry.rightPath}, &reportError)) {
                        return invocationError(reportError, output, errorOutput);
                    }
                }
            }
            const QString reportPath = parser.value(reportOption);
            const bool isHtml = reportPath.endsWith(QLatin1String(".html"), Qt::CaseInsensitive)
                || reportPath.endsWith(QLatin1String(".htm"), Qt::CaseInsensitive);
            const bool saved = isHtml
                ? cli_v63::saveFolderHtmlReport(
                      reportPath, positional.at(0), positional.at(1),
                      folderResult.entries, cli_v63::includeFileDiffs(parser), &reportError)
                : foldercompare::saveFolderReportCsv(
                      reportPath, positional.at(0), positional.at(1),
                      folderResult.entries, &reportError);
            if (!saved) {
                return invocationError(reportError, output, errorOutput);
            }
        }
        QString folderPatchErr;
        if (!folderResult.canceled && folderResult.ok && !cli_v63::maybeSaveFolderPatch(parser, folderResult.entries, &folderPatchErr)) return invocationError(folderPatchErr, output, errorOutput);
        writeJson(output, folderResultJson(folderResult));
        if (folderResult.canceled) {
            return CanceledExit;
        }
        if (!folderResult.ok) {
            return ErrorExit;
        }
        return folderResultEqual(folderResult) ? EqualExit : DifferentExit;
    }

    if (imageMode) {
        if (parser.isSet(reportOption)) {
            return invocationError(
                text("图像模式使用 --difference-image 输出 PNG，不接受 --report。"),
                output, errorOutput);
        }
        imagecompare::ImageCompareOptions imageOptions;
        QString imageParseError;
        quint64 imageValue = 0;
        if (!parseUnsigned(parser.value(imageToleranceOption), text("--image-tolerance"),
                           &imageValue, &imageParseError)
            || imageValue > 255) {
            return invocationError(imageParseError.isEmpty()
                                       ? text("--image-tolerance 必须在 0 到 255 之间。")
                                       : imageParseError,
                                   output, errorOutput);
        }
        imageOptions.channelTolerance = static_cast<int>(imageValue);
        imageOptions.includeAlpha = !parser.isSet(ignoreAlphaOption);
        imageOptions.createDifferenceImage = parser.isSet(differenceImageOption);
        imagecompare::ImageCompareResult imageResult;
        {
            consolecancel::ScopedCancelGuard cancelGuard;
            const bool showImageProgress = parser.isSet(progressOption);
            imageResult = imagecompare::compareImages(
                positional.at(0), positional.at(1), imageOptions,
                []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
                [showImageProgress, errorOutput](const imagecompare::ImageProgress& progress) {
                    if (showImageProgress) {
                        *errorOutput << text("progress rows=%1 total=%2\n")
                                            .arg(progress.rowsProcessed)
                                            .arg(progress.rowsTotal);
                        errorOutput->flush();
                    }
                });
        }
        if (imageResult.ok && parser.isSet(differenceImageOption)) {
            QString saveError;
            if (!checkOutput(QFileInfo(parser.value(differenceImageOption)), positional, &saveError)
                || !saveDifferenceImage(parser.value(differenceImageOption),
                                     imageResult.differenceImage, &saveError)) {
                return invocationError(saveError, output, errorOutput);
            }
        }
        writeJson(output, imageResultJson(imageResult));
        if (imageResult.canceled) {
            return CanceledExit;
        }
        if (!imageResult.ok) {
            return ErrorExit;
        }
        return imageResult.equal ? EqualExit : DifferentExit;
    }

    if (archiveMode) {
        if (parser.isSet(reportOption)) {
            return invocationError(
                text("压缩包模式通过 JSON 输出条目，不接受 --report。"),
                output, errorOutput);
        }
        archivecompare::ArchiveCompareOptions archiveOptions;
        archiveOptions.compareTimestamps = parser.isSet(archiveTimestampOption);
        archivecompare::ArchiveCompareResult archiveResult;
        {
            consolecancel::ScopedCancelGuard cancelGuard;
            const bool showArchiveProgress = parser.isSet(progressOption);
            archiveResult =
                archivecompare::compareArchives(
                    positional.at(0), positional.at(1), archiveOptions,
                    []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
                    [showArchiveProgress, errorOutput](
                        const archivecompare::ArchiveProgress& progress) {
                        if (showArchiveProgress) {
                            *errorOutput << text("progress phase=%1 entries=%2 total=%3\n")
                                                .arg(progress.phase)
                                                .arg(progress.entriesProcessed)
                                                .arg(progress.entriesTotal);
                            errorOutput->flush();
                        }
                    });
        }
        writeJson(output, archivecompare::archiveResultJson(archiveResult));
        if (archiveResult.canceled) {
            return CanceledExit;
        }
        if (!archiveResult.ok) {
            return ErrorExit;
        }
        return archivecompare::archiveResultEqual(archiveResult) ? EqualExit : DifferentExit;
    }

    bincompare::CompareOptions options;
    QString parseError;
    quint64 value = 0;
    if (!parseUnsigned(parser.value(startAOption), text("--start-a"), &value, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }
    options.startOffsetA = value;
    if (!parseUnsigned(parser.value(startBOption), text("--start-b"), &value, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }
    options.startOffsetB = value;
    if (!parseUnsigned(parser.value(lengthOption), text("--length"), &value, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }
    options.compareLength = value;
    if (!parseUnsigned(parser.value(bufferOption), text("--buffer-mib"), &value, &parseError)
        || value < 1 || value > 512) {
        return invocationError(parseError.isEmpty()
                                   ? text("--buffer-mib 必须在 1 到 512 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    options.bufferSize = static_cast<std::size_t>(value * 1024ull * 1024ull);
    if (!parseUnsigned(parser.value(maxOption), text("--max-differences"), &value, &parseError)
        || value < 1 || value > 1000000) {
        return invocationError(parseError.isEmpty()
                                   ? text("--max-differences 必须在 1 到 1000000 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    options.maxDifferences = static_cast<std::size_t>(value);
    options.stopAfterMaxDifferences = !parser.isSet(continueOption);
    if (parser.isSet(allOption)) {
        options.maxDifferences = 0;
        options.stopAfterMaxDifferences = false;
    }

    bincompare::CompareResult result;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showProgress = parser.isSet(progressOption);
        result = bincompare::compareFiles(
            positional.at(0).toUtf8().constData(),
            positional.at(1).toUtf8().constData(),
            options,
            []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
            [showProgress, errorOutput](const bincompare::CompareProgress& progress) {
                if (showProgress) {
                    *errorOutput << text("progress bytes=%1 total=%2 differences=%3\n")
                                        .arg(progress.bytesCompared)
                                        .arg(progress.totalBytes)
                                        .arg(progress.differencesFound);
                    errorOutput->flush();
                }
            });
    }
    if (result.ok && parser.isSet(reportOption)) {
        QString reportError;
        if (!checkOutput(QFileInfo(parser.value(reportOption)), positional, &reportError)
            || !saveReport(parser.value(reportOption), positional.at(0), positional.at(1),
                        options, result, &reportError)) {
            return invocationError(reportError, output, errorOutput);
        }
    }
    if (result.ok && !cli_v63::maybeSaveBinaryPatch(parser, positional, &parseError)) return invocationError(parseError, output, errorOutput);
    writeJson(output, resultJson(result));
    if (result.canceled) {
        return CanceledExit;
    }
    if (!result.ok) {
        return ErrorExit;
    }
    return result.equal ? EqualExit : DifferentExit;
}

} // namespace commandline
