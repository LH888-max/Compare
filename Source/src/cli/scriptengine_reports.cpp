#include "scriptengine_reports.h"

#include "atomicdocumentwriter.h"
#include "binaryreport.h"
#include "cliautomation.h"
#include "commandline.h"
#include "commandline_internal.h"
#include "filecomparer.h"
#include "imagecomparer.h"
#include "tablecomparer.h"
#include "tablereport.h"
#include "textreport.h"
#include "i18n.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

namespace scriptengine {
namespace detail {

namespace {


QString extractKV(const QStringList& tokens, const QString& prefix)
{
    for (const QString& tok : tokens) {
        if (tok.startsWith(prefix, Qt::CaseInsensitive)) {
            return tok.mid(prefix.size());
        }
    }
    return QString();
}

bool hasOptionFlag(const QStringList& tokens, const QString& flag)
{
    for (const QString& tok : tokens) {
        if (tok.compare(flag, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

bool isMachineLayout(const QString& layout, const QString& outputTo)
{
    const QString l = layout.trimmed().toLower();
    if (l == QLatin1String("json") || l == QLatin1String("xml")
        || l == QLatin1String("junit") || l == QLatin1String("sarif")) {
        return true;
    }
    if (l == QLatin1String("html") || l == QLatin1String("htm") || l == QLatin1String("csv")) {
        return false;
    }
    return cliautomation::isMachineReportPathOrFormat(outputTo, layout);
}

bool isHtmlLayout(const QString& layout, const QString& outputTo)
{
    const QString l = layout.trimmed().toLower();
    if (l == QLatin1String("html") || l == QLatin1String("htm")) {
        return true;
    }
    if (l == QLatin1String("csv")) {
        return false;
    }
    return outputTo.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)
           || outputTo.endsWith(QStringLiteral(".htm"), Qt::CaseInsensitive);
}

QString quoteScriptArg(const QString& arg)
{
    if (arg.isEmpty()) {
        return QStringLiteral("\"\"");
    }
    if (arg.contains(QLatin1Char(' ')) || arg.contains(QLatin1Char('\t'))
        || arg.contains(QLatin1Char('"'))) {
        QString out;
        out.reserve(arg.size() + 4);
        out.append(QLatin1Char('"'));
        int pendingBackslashes = 0;
        for (const QChar ch : arg) {
            if (ch == QLatin1Char('\\')) {
                ++pendingBackslashes;
            } else if (ch == QLatin1Char('"')) {
                out.append(QString(pendingBackslashes * 2 + 1, QLatin1Char('\\')));
                out.append(QLatin1Char('"'));
                pendingBackslashes = 0;
            } else {
                if (pendingBackslashes > 0) {
                    out.append(QString(pendingBackslashes, QLatin1Char('\\')));
                    pendingBackslashes = 0;
                }
                out.append(ch);
            }
        }
        if (pendingBackslashes > 0) {
            out.append(QString(pendingBackslashes * 2, QLatin1Char('\\')));
        }
        out.append(QLatin1Char('"'));
        return out;
    }
    return arg;
}

} // namespace

int executeTextReport(const QStringList& tokens,
                      int lineNo,
                      const textcompare::TextCompareOptions& textOpts,
                      bool dryRun,
                      QStringList* logs,
                      ScriptResult* result)
{
    if (tokens.size() < 4) {
        result->error = i18n::tr("脚本第 %1 行 text-report 需要左侧文件、右侧文件与 output-to:<路径>。").arg(lineNo);
        return commandline::ErrorExit;
    }
    const QString left = tokens.at(1);
    const QString right = tokens.at(2);
    const QString outputTo = extractKV(tokens, QStringLiteral("output-to:"));
    if (outputTo.isEmpty()) {
        result->error = i18n::tr("脚本第 %1 行 text-report 缺少 output-to:<路径>。").arg(lineNo);
        return commandline::ErrorExit;
    }
    const QString layout = extractKV(tokens, QStringLiteral("layout:"));
    if (dryRun) {
        if (logs) {
            logs->append(QStringLiteral("[line %1] [dry-run] text-report '%2' vs '%3' -> %4")
                             .arg(lineNo).arg(left, right, outputTo));
        }
        return commandline::EqualExit;
    }

    const textcompare::TextCompareResult cmp = textcompare::compareTextFiles(left, right, textOpts);
    if (!cmp.ok) {
        result->error = i18n::tr("脚本第 %1 行 text-report 比较失败：").arg(lineNo) + cmp.error;
        return commandline::ErrorExit;
    }
    if (!cmp.equal) {
        ++result->differencesDetected;
    }

    QString saveErr;
    bool ok = false;
    if (isMachineLayout(layout, outputTo)) {
        cliautomation::MachineReportFormat fmt = cliautomation::MachineReportFormat::Auto;
        if (!layout.isEmpty() && !cliautomation::parseReportFormat(layout, &fmt, &saveErr)) {
            result->error = i18n::tr("脚本第 %1 行 ").arg(lineNo) + saveErr;
            return commandline::ErrorExit;
        }
        cliautomation::StructuredReport rep;
        rep.mode = QStringLiteral("text-compare");
        rep.status = cmp.equal ? QStringLiteral("equal") : QStringLiteral("different");
        rep.leftTarget = left;
        rep.rightTarget = right;
        rep.summary = {
            {QStringLiteral("differences"), QString::number(cmp.progress.differencesFound)},
            {QStringLiteral("equal"), cmp.equal ? QStringLiteral("true") : QStringLiteral("false")}
        };
        for (const textcompare::TextDifference& d : cmp.differences) {
            cliautomation::ReportItem item;
            item.path = QStringLiteral("L%1:R%2").arg(d.lineA).arg(d.lineB);
            item.status = QStringLiteral("different");
            item.severity = QStringLiteral("warning");
            item.detail = d.textA + QStringLiteral(" | ") + d.textB;
            rep.items.append(item);
        }
        ok = cliautomation::writeStructuredReport(outputTo, fmt, rep, &saveErr);
    } else if (isHtmlLayout(layout, outputTo)) {
        ok = textcompare::saveTextReportHtml(
            outputTo, left, right, textOpts,
            cmp.progress.differencesFound, cmp.maxDifferencesReached,
            cmp.differences, &saveErr);
    } else {
        ok = textcompare::saveTextReportCsv(
            outputTo, left, right, textOpts,
            cmp.progress.differencesFound, cmp.maxDifferencesReached,
            cmp.differences, &saveErr);
    }
    if (!ok) {
        result->error = i18n::tr("脚本第 %1 行 text-report 写入失败：").arg(lineNo) + saveErr;
        return commandline::ErrorExit;
    }
    if (logs) {
        logs->append(QStringLiteral("[line %1] text-report -> %2 (%3 diffs)")
                         .arg(lineNo).arg(outputTo).arg(cmp.progress.differencesFound));
    }
    return cmp.equal ? commandline::EqualExit : commandline::DifferentExit;
}

int executeTableReport(const QStringList& tokens,
                       int lineNo,
                       bool dryRun,
                       QStringList* logs,
                       ScriptResult* result)
{
    if (tokens.size() < 4) {
        result->error = i18n::tr("脚本第 %1 行 table-report 需要左侧文件、右侧文件与 output-to:<路径>。").arg(lineNo);
        return commandline::ErrorExit;
    }
    const QString left = tokens.at(1);
    const QString right = tokens.at(2);
    const QString outputTo = extractKV(tokens, QStringLiteral("output-to:"));
    if (outputTo.isEmpty()) {
        result->error = i18n::tr("脚本第 %1 行 table-report 缺少 output-to:<路径>。").arg(lineNo);
        return commandline::ErrorExit;
    }
    const QString layout = extractKV(tokens, QStringLiteral("layout:"));
    if (dryRun) {
        if (logs) {
            logs->append(QStringLiteral("[line %1] [dry-run] table-report '%2' vs '%3' -> %4")
                             .arg(lineNo).arg(left, right, outputTo));
        }
        return commandline::EqualExit;
    }

    tablecompare::TableCompareOptions opts;
    const tablecompare::TableCompareResult cmp = tablecompare::compareTables(left, right, opts);
    if (!cmp.ok) {
        result->error = i18n::tr("脚本第 %1 行 table-report 比较失败：").arg(lineNo) + cmp.error;
        return commandline::ErrorExit;
    }
    if (!cmp.equal) {
        ++result->differencesDetected;
    }

    QString saveErr;
    bool ok = false;
    if (isMachineLayout(layout, outputTo)) {
        cliautomation::MachineReportFormat fmt = cliautomation::MachineReportFormat::Auto;
        if (!layout.isEmpty() && !cliautomation::parseReportFormat(layout, &fmt, &saveErr)) {
            result->error = i18n::tr("脚本第 %1 行 ").arg(lineNo) + saveErr;
            return commandline::ErrorExit;
        }
        cliautomation::StructuredReport rep;
        rep.mode = QStringLiteral("table-compare");
        rep.status = cmp.equal ? QStringLiteral("equal") : QStringLiteral("different");
        rep.leftTarget = left;
        rep.rightTarget = right;
        rep.summary = {
            {QStringLiteral("differences"), QString::number(cmp.progress.differencesFound)},
            {QStringLiteral("equal"), cmp.equal ? QStringLiteral("true") : QStringLiteral("false")}
        };
        for (const tablecompare::TableDifference& d : cmp.differences) {
            cliautomation::ReportItem item;
            item.path = QStringLiteral("R%1:R%2").arg(d.rowA).arg(d.rowB);
            item.status = QStringLiteral("different");
            item.severity = QStringLiteral("warning");
            item.detail = cmp.previewText(d, false) + QStringLiteral(" | ") + cmp.previewText(d, true);
            rep.items.append(item);
        }
        ok = cliautomation::writeStructuredReport(outputTo, fmt, rep, &saveErr);
    } else if (isHtmlLayout(layout, outputTo)) {
        ok = tablecompare::saveTableReportHtml(outputTo, left, right, opts, cmp, &saveErr);
    } else {
        ok = tablecompare::saveTableReportCsv(outputTo, left, right, opts, cmp, &saveErr);
    }
    if (!ok) {
        result->error = i18n::tr("脚本第 %1 行 table-report 写入失败：").arg(lineNo) + saveErr;
        return commandline::ErrorExit;
    }
    if (logs) {
        logs->append(QStringLiteral("[line %1] table-report -> %2 (%3 diffs)")
                         .arg(lineNo).arg(outputTo).arg(cmp.progress.differencesFound));
    }
    return cmp.equal ? commandline::EqualExit : commandline::DifferentExit;
}

int executeHexReport(const QStringList& tokens,
                     int lineNo,
                     bool dryRun,
                     QStringList* logs,
                     ScriptResult* result)
{
    if (tokens.size() < 4) {
        result->error = i18n::tr("脚本第 %1 行 hex-report 需要左侧文件、右侧文件与 output-to:<路径>。").arg(lineNo);
        return commandline::ErrorExit;
    }
    const QString left = tokens.at(1);
    const QString right = tokens.at(2);
    const QString outputTo = extractKV(tokens, QStringLiteral("output-to:"));
    if (outputTo.isEmpty()) {
        result->error = i18n::tr("脚本第 %1 行 hex-report 缺少 output-to:<路径>。").arg(lineNo);
        return commandline::ErrorExit;
    }
    const QString layout = extractKV(tokens, QStringLiteral("layout:"));
    if (dryRun) {
        if (logs) {
            logs->append(QStringLiteral("[line %1] [dry-run] hex-report '%2' vs '%3' -> %4")
                             .arg(lineNo).arg(left, right, outputTo));
        }
        return commandline::EqualExit;
    }

    bincompare::CompareOptions opts;
    const bincompare::CompareResult cmp = bincompare::compareFiles(
        left.toUtf8().constData(), right.toUtf8().constData(), opts);
    if (!cmp.ok) {
        result->error = i18n::tr("脚本第 %1 行 hex-report 比较失败：").arg(lineNo) + QString::fromStdString(cmp.error);
        return commandline::ErrorExit;
    }
    if (!cmp.equal) {
        ++result->differencesDetected;
    }

    QString saveErr;
    bool ok = false;
    const QString l = layout.trimmed().toLower();
    if (l == QLatin1String("xml") || l == QLatin1String("junit") || l == QLatin1String("sarif")
        || outputTo.endsWith(QStringLiteral(".xml"), Qt::CaseInsensitive)
        || outputTo.endsWith(QStringLiteral(".sarif"), Qt::CaseInsensitive)) {
        cliautomation::MachineReportFormat fmt = cliautomation::MachineReportFormat::Auto;
        if (!layout.isEmpty() && !cliautomation::parseReportFormat(layout, &fmt, &saveErr)) {
            result->error = i18n::tr("脚本第 %1 行 ").arg(lineNo) + saveErr;
            return commandline::ErrorExit;
        }
        cliautomation::StructuredReport rep;
        rep.mode = QStringLiteral("binary-compare");
        rep.status = cmp.equal ? QStringLiteral("equal") : QStringLiteral("different");
        rep.leftTarget = left;
        rep.rightTarget = right;
        rep.summary = {
            {QStringLiteral("sizeA"), QString::number(cmp.sizeA)},
            {QStringLiteral("sizeB"), QString::number(cmp.sizeB)},
            {QStringLiteral("differences"), QString::number(cmp.differences.size())}
        };
        for (const bincompare::DifferenceRange& d : cmp.differences) {
            cliautomation::ReportItem item;
            item.path = QStringLiteral("0x%1").arg(d.offsetA, 8, 16, QLatin1Char('0'));
            item.status = QStringLiteral("different");
            item.severity = QStringLiteral("warning");
            item.detail = QStringLiteral("length=%1").arg(d.length);
            rep.items.append(item);
        }
        ok = cliautomation::writeStructuredReport(outputTo, fmt, rep, &saveErr);
    } else {
        binaryreport::Data data;
        data.generatedAt = QDateTime::currentDateTime();
        data.leftPath = left;
        data.rightPath = right;
        data.modifiedA = QFileInfo(left).lastModified();
        data.modifiedB = QFileInfo(right).lastModified();
        data.status = cmp.equal ? binaryreport::CompletedEqual : binaryreport::CompletedDifferent;
        data.sizeA = cmp.sizeA;
        data.sizeB = cmp.sizeB;
        data.totalBytes = cmp.totalBytes;
        data.bytesCompared = cmp.bytesCompared;
        data.sizeDifferent = cmp.sizeDifferent;
        data.maxDifferencesReached = cmp.maxDifferencesReached;
        data.options = opts;
        data.differences = QVector<bincompare::DifferenceRange>(cmp.differences.begin(), cmp.differences.end());
        if (l == QLatin1String("json") || outputTo.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) {
            ok = binaryreport::saveJson(outputTo, data, &saveErr);
        } else if (isHtmlLayout(layout, outputTo)) {
            ok = binaryreport::saveHtml(outputTo, data, &saveErr);
        } else {
            ok = binaryreport::saveCsv(outputTo, data, &saveErr);
        }
    }
    if (!ok) {
        result->error = i18n::tr("脚本第 %1 行 hex-report 写入失败：").arg(lineNo) + saveErr;
        return commandline::ErrorExit;
    }
    if (logs) {
        logs->append(QStringLiteral("[line %1] hex-report -> %2 (%3 ranges)")
                         .arg(lineNo).arg(outputTo).arg(cmp.differences.size()));
    }
    return cmp.equal ? commandline::EqualExit : commandline::DifferentExit;
}

int executePictureReport(const QStringList& tokens,
                         int lineNo,
                         bool dryRun,
                         QStringList* logs,
                         ScriptResult* result)
{
    if (tokens.size() < 4) {
        result->error = i18n::tr("脚本第 %1 行 picture-report 需要左侧图片、右侧图片与 output-to:<路径>。").arg(lineNo);
        return commandline::ErrorExit;
    }
    const QString left = tokens.at(1);
    const QString right = tokens.at(2);
    const QString outputTo = extractKV(tokens, QStringLiteral("output-to:"));
    if (outputTo.isEmpty()) {
        result->error = i18n::tr("脚本第 %1 行 picture-report 缺少 output-to:<路径>。").arg(lineNo);
        return commandline::ErrorExit;
    }
    const QString layout = extractKV(tokens, QStringLiteral("layout:"));
    const QString diffImagePath = extractKV(tokens, QStringLiteral("diff-image:"));
    const QString tolStr = extractKV(tokens, QStringLiteral("tolerance:"));
    int tolerance = 0;
    if (!tolStr.isEmpty()) {
        bool okTol = false;
        tolerance = tolStr.toInt(&okTol);
        if (!okTol || tolerance < 0 || tolerance > 255) {
            result->error = i18n::tr("脚本第 %1 行 picture-report tolerance 必须在 0 到 255 之间。").arg(lineNo);
            return commandline::ErrorExit;
        }
    }
    if (dryRun) {
        if (logs) {
            logs->append(QStringLiteral("[line %1] [dry-run] picture-report '%2' vs '%3' -> %4")
                             .arg(lineNo).arg(left, right, outputTo));
        }
        return commandline::EqualExit;
    }

    imagecompare::ImageCompareOptions opts;
    opts.channelTolerance = tolerance;
    opts.createDifferenceImage = !diffImagePath.isEmpty();
    const imagecompare::ImageCompareResult cmp = imagecompare::compareImages(left, right, opts);
    if (!cmp.ok) {
        result->error = i18n::tr("脚本第 %1 行 picture-report 比较失败：").arg(lineNo) + cmp.error;
        return commandline::ErrorExit;
    }
    if (!cmp.equal) {
        ++result->differencesDetected;
    }

    QString saveErr;
    if (!diffImagePath.isEmpty() && !imagecompare::saveDifferenceImage(diffImagePath, cmp.differenceImage, &saveErr)) {
        result->error = i18n::tr("脚本第 %1 行差异图保存失败：").arg(lineNo) + saveErr;
        return commandline::ErrorExit;
    }

    bool ok = false;
    if (isHtmlLayout(layout, outputTo) && !isMachineLayout(layout, outputTo)) {
        QVector<QStringList> rows;
        for (const QRect& r : cmp.differenceRegions) {
            rows.append({QString::number(r.x()), QString::number(r.y()),
                         QString::number(r.width()), QString::number(r.height())});
        }
        ok = commandline::detail::saveCliHtmlReport(
            outputTo, i18n::tr("图片比较报告"),
            {{i18n::tr("左侧图片"), left},
             {i18n::tr("右侧图片"), right},
             {i18n::tr("尺寸"), QStringLiteral("%1x%2 vs %3x%4").arg(cmp.widthA).arg(cmp.heightA).arg(cmp.widthB).arg(cmp.heightB)},
             {i18n::tr("差异像素"), QStringLiteral("%1 (%2%)").arg(cmp.differingPixels).arg(QString::number(cmp.differingPercent, 'f', 2))}},
            {QStringLiteral("X"), QStringLiteral("Y"), i18n::tr("宽度"), i18n::tr("高度")},
            rows, &saveErr);
    } else {
        cliautomation::MachineReportFormat fmt = cliautomation::MachineReportFormat::Json;
        if (!layout.isEmpty() && !cliautomation::parseReportFormat(layout, &fmt, &saveErr)) {
            result->error = i18n::tr("脚本第 %1 行 ").arg(lineNo) + saveErr;
            return commandline::ErrorExit;
        }
        if (layout.isEmpty()) {
            fmt = cliautomation::resolveReportFormat(outputTo, cliautomation::MachineReportFormat::Auto);
        }
        cliautomation::StructuredReport rep;
        rep.mode = QStringLiteral("image-compare");
        rep.status = cmp.equal ? QStringLiteral("equal") : QStringLiteral("different");
        rep.leftTarget = left;
        rep.rightTarget = right;
        rep.summary = {
            {QStringLiteral("differingPixels"), QString::number(cmp.differingPixels)},
            {QStringLiteral("differingPercent"), QString::number(cmp.differingPercent, 'f', 4)},
            {QStringLiteral("sameDimensions"), cmp.sameDimensions ? QStringLiteral("true") : QStringLiteral("false")}
        };
        for (const QRect& r : cmp.differenceRegions) {
            cliautomation::ReportItem item;
            item.path = QStringLiteral("(%1,%2)+%3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
            item.status = QStringLiteral("different");
            item.severity = QStringLiteral("warning");
            item.detail = QStringLiteral("maxChannelDiff=%1").arg(cmp.maxChannelDifference);
            rep.items.append(item);
        }
        ok = cliautomation::writeStructuredReport(outputTo, fmt, rep, &saveErr);
    }
    if (!ok) {
        result->error = i18n::tr("脚本第 %1 行 picture-report 写入失败：").arg(lineNo) + saveErr;
        return commandline::ErrorExit;
    }
    if (logs) {
        logs->append(QStringLiteral("[line %1] picture-report -> %2 (%3 diff pixels)")
                         .arg(lineNo).arg(outputTo).arg(cmp.differingPixels));
    }
    return cmp.equal ? commandline::EqualExit : commandline::DifferentExit;
}

} // namespace detail

QString generateSessionScript(const QString& workflowId, const QJsonObject& state)
{
    ScriptExportOptions defaults;
    defaults.includeSyncCommand = (workflowId == QLatin1String("foldersync"));
    return generateSessionScript(workflowId, state, defaults);
}

QString generateSessionScript(const QString& workflowId,
                              const QJsonObject& state,
                              const ScriptExportOptions& options)
{
    QStringList lines;
    lines << i18n::tr("# Compare 自动化脚本 (@script.txt)");
    lines << i18n::tr("# 命令行用法: Compare.com @script.txt [--dry-run] [--var out=report.html]");
    lines << i18n::tr("# 1. 记录运行日志（%datetime% 将自动替换为当前时间戳）");
    lines << QStringLiteral("log \"compare_script_%datetime%.log\"");
    lines << QString();

    const auto pickStr = [&](std::initializer_list<const char*> keys) -> QString {
        for (const char* k : keys) {
            const QString v = state.value(QLatin1String(k)).toString().trimmed();
            if (!v.isEmpty()) return v;
        }
        return QString();
    };
    const auto pickBool = [&](std::initializer_list<const char*> keys, bool fallback) -> bool {
        for (const char* k : keys) {
            const QString key = QLatin1String(k);
            if (state.contains(key)) return state.value(key).toBool(fallback);
        }
        return fallback;
    };

    const QString leftRaw = pickStr({"folderLeftPath", "textLeftPath", "tableLeftPath",
                                     "binaryLeftPath", "imageLeftPath", "folderMergeLeftPath",
                                     "leftPath", "fileA"});
    const QString rightRaw = pickStr({"folderRightPath", "textRightPath", "tableRightPath",
                                      "binaryRightPath", "imageRightPath", "folderMergeRightPath",
                                      "rightPath", "fileB"});
    const QString baseRaw = pickStr({"folderMergeBasePath", "basePath"});
    const QString mergeOut = pickStr({"folderMergeOutputPath", "outputPath"});

    const QString leftArg = (options.parameterizePaths || leftRaw.isEmpty()) ? QStringLiteral("%1") : leftRaw;
    const QString rightArg = (options.parameterizePaths || rightRaw.isEmpty()) ? QStringLiteral("%2") : rightRaw;
    const QString baseArg = (options.parameterizePaths || baseRaw.isEmpty()) ? QStringLiteral("%3") : baseRaw;

    const auto syncModeToken = [&]() -> QString {
        const int modeIdx = state.value(QStringLiteral("folderSyncOperation")).toInt(0);
        switch (modeIdx) {
        case 1: return QStringLiteral("update-ltr");
        case 2: return QStringLiteral("update-rtl");
        case 3: return QStringLiteral("mirror-ltr");
        case 4: return QStringLiteral("mirror-rtl");
        default: return QStringLiteral("update-both");
        }
    };

    if (workflowId == QLatin1String("folder") || workflowId == QLatin1String("foldersync")) {
        lines << i18n::tr("# 2. 配置文件夹比较规则与过滤条件");
        QStringList criteriaTokens;
        if (pickBool({"folderCompareRules", "compareRules"}, false)) {
            criteriaTokens << QStringLiteral("rules-based");
        } else if (pickBool({"folderExactContent", "compareContent"}, false)) {
            criteriaTokens << QStringLiteral("binary");
        } else {
            criteriaTokens << QStringLiteral("timestamp");
        }
        const QJsonValue alignVal = state.value(QStringLiteral("folderAlignmentOverrides"));
        if (alignVal.isArray()) {
            for (const QJsonValue& item : alignVal.toArray()) {
                const QJsonObject obj = item.toObject();
                if (!obj.value(QStringLiteral("enabled")).toBool(true)) continue;
                const QString lp = obj.value(QStringLiteral("leftPattern")).toString().trimmed();
                const QString rt = obj.value(QStringLiteral("rightTemplate")).toString().trimmed();
                if (!lp.isEmpty() && !rt.isEmpty()) {
                    const QString prefix = obj.value(QStringLiteral("useRegex")).toBool(true)
                        ? QStringLiteral("regex:") : QStringLiteral("wildcard:");
                    criteriaTokens << (QStringLiteral("align-override:")
                                       + detail::quoteScriptArg(prefix + lp + QStringLiteral(" => ") + rt));
                }
            }
        } else {
            for (const QString& ruleLine : alignVal.toString().split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QString trimmed = ruleLine.trimmed();
                if (!trimmed.isEmpty()) {
                    criteriaTokens << (QStringLiteral("align-override:") + detail::quoteScriptArg(trimmed));
                }
            }
        }
        lines << QStringLiteral("criteria ") + criteriaTokens.join(QLatin1Char(' '));
        const QString inc = pickStr({"folderIncludePatterns", "includeFilter"});
        const QString exc = pickStr({"folderExcludePatterns", "excludeFilter"});
        if (!inc.isEmpty() || !exc.isEmpty()) {
            QStringList parts;
            if (!inc.isEmpty()) {
                parts << inc;
            }
            const QStringList excParts = exc.split(QLatin1Char(';'), Qt::SkipEmptyParts);
            for (const QString& ex : excParts) {
                parts << (QLatin1Char('-') + ex.trimmed());
            }
            lines << QStringLiteral("filter ") + detail::quoteScriptArg(parts.join(QLatin1Char(';')));
        }
        lines << QString();
        lines << i18n::tr("# 3. 加载左右根目录");
        lines << QStringLiteral("load %1 %2")
                     .arg(detail::quoteScriptArg(leftArg), detail::quoteScriptArg(rightArg));
        if (options.includeReport) {
            const QString layout = options.reportLayout.isEmpty() ? QStringLiteral("json") : options.reportLayout;
            const QString outFile = options.reportOutputPath.isEmpty()
                ? QStringLiteral("folder_report_%date%.%1").arg(layout)
                : options.reportOutputPath;
            lines << i18n::tr("# 4. 输出文件夹差异报告");
            lines << QStringLiteral("folder-report layout:%1 only-diffs output-to:%2")
                         .arg(layout, detail::quoteScriptArg(outFile));
        }
        if (options.includeSyncCommand) {
            lines << i18n::tr("# 5. 执行文件夹同步（可通过 --dry-run 先行预演）");
            lines << QStringLiteral("sync %1").arg(syncModeToken());
        }
    } else if (workflowId == QLatin1String("text")) {
        lines << i18n::tr("# 2. 配置文本比较规则");
        QStringList criteriaTokens;
        if (pickBool({"textIgnoreCase", "ignoreCase"}, false)) {
            criteriaTokens << QStringLiteral("ignore-case");
        }
        if (pickBool({"textIgnoreWhitespace", "ignoreWhitespace"}, false)) {
            criteriaTokens << QStringLiteral("ignore-whitespace");
        }
        if (pickBool({"textIgnoreComments", "ignoreComments"}, false)) {
            criteriaTokens << QStringLiteral("ignore-comments");
        }
        if (pickBool({"textIgnoreStrings", "ignoreStrings"}, false)) {
            criteriaTokens << QStringLiteral("ignore-strings");
        }
        if (pickBool({"textIgnoreNumbers", "ignoreNumbers"}, false)) {
            criteriaTokens << QStringLiteral("ignore-numbers");
        }
        if (!criteriaTokens.isEmpty()) {
            lines << QStringLiteral("criteria ") + criteriaTokens.join(QLatin1Char(' '));
        }
        const QString layout = options.reportLayout.isEmpty() ? QStringLiteral("html") : options.reportLayout;
        const QString outFile = options.reportOutputPath.isEmpty()
            ? QStringLiteral("text_report_%date%.%1").arg(layout)
            : options.reportOutputPath;
        lines << i18n::tr("# 3. 输出文本差异报告");
        lines << QStringLiteral("text-report %1 %2 layout:%3 output-to:%4")
                     .arg(detail::quoteScriptArg(leftArg),
                          detail::quoteScriptArg(rightArg),
                          layout,
                          detail::quoteScriptArg(outFile));
    } else if (workflowId == QLatin1String("table")) {
        const QString layout = options.reportLayout.isEmpty() ? QStringLiteral("html") : options.reportLayout;
        const QString outFile = options.reportOutputPath.isEmpty()
            ? QStringLiteral("table_report_%date%.%1").arg(layout)
            : options.reportOutputPath;
        lines << i18n::tr("# 2. 输出表格差异报告");
        lines << QStringLiteral("table-report %1 %2 layout:%3 output-to:%4")
                     .arg(detail::quoteScriptArg(leftArg),
                          detail::quoteScriptArg(rightArg),
                          layout,
                          detail::quoteScriptArg(outFile));
    } else if (workflowId == QLatin1String("binary")) {
        const QString layout = options.reportLayout.isEmpty() ? QStringLiteral("html") : options.reportLayout;
        const QString outFile = options.reportOutputPath.isEmpty()
            ? QStringLiteral("hex_report_%date%.%1").arg(layout)
            : options.reportOutputPath;
        lines << i18n::tr("# 2. 输出二进制差异报告");
        lines << QStringLiteral("hex-report %1 %2 layout:%3 output-to:%4")
                     .arg(detail::quoteScriptArg(leftArg),
                          detail::quoteScriptArg(rightArg),
                          layout,
                          detail::quoteScriptArg(outFile));
    } else if (workflowId == QLatin1String("image")) {
        const QString layout = options.reportLayout.isEmpty() ? QStringLiteral("html") : options.reportLayout;
        const QString outFile = options.reportOutputPath.isEmpty()
            ? QStringLiteral("picture_report_%date%.%1").arg(layout)
            : options.reportOutputPath;
        lines << i18n::tr("# 2. 输出图像差异报告");
        lines << QStringLiteral("picture-report %1 %2 layout:%3 output-to:%4")
                     .arg(detail::quoteScriptArg(leftArg),
                          detail::quoteScriptArg(rightArg),
                          layout,
                          detail::quoteScriptArg(outFile));
    } else if (workflowId == QLatin1String("folder_merge") || workflowId == QLatin1String("foldermerge")) {
        lines << i18n::tr("# 2. 执行三方文件夹合并并生成报告");
        lines << QStringLiteral("folder-merge %1 %2 %3 output:%4 report:\"merge_report_%date%.json\"")
                     .arg(detail::quoteScriptArg(leftArg),
                          detail::quoteScriptArg(rightArg),
                          detail::quoteScriptArg(baseArg),
                          detail::quoteScriptArg(mergeOut.isEmpty() ? QStringLiteral("merged_out") : mergeOut));
    } else {
        lines << i18n::tr("# 2. 自动识别文件类型并生成对比报告");
        lines << QStringLiteral("compare auto %1 %2 report:\"compare_report_%date%.json\"")
                     .arg(detail::quoteScriptArg(leftArg), detail::quoteScriptArg(rightArg));
    }

    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString buildSessionCliCommand(const QString& scriptPath,
                               const QJsonObject& state,
                               const ScriptExportOptions& options)
{
    const QString scriptName = scriptPath.trimmed().isEmpty()
        ? QStringLiteral("script.txt")
        : QDir::toNativeSeparators(scriptPath.trimmed());
    QStringList parts;
    parts << QStringLiteral("Compare.com");
    parts << (QLatin1Char('@') + detail::quoteScriptArg(scriptName));
    if (options.dryRunCommand) {
        parts << QStringLiteral("--dry-run");
    }
    if (options.parameterizePaths) {
        const auto pickStr = [&](std::initializer_list<const char*> keys) -> QString {
            for (const char* k : keys) {
                const QString v = state.value(QLatin1String(k)).toString().trimmed();
                if (!v.isEmpty()) return v;
            }
            return QString();
        };
        const QString left = pickStr({"folderLeftPath", "textLeftPath", "tableLeftPath",
                                      "binaryLeftPath", "imageLeftPath", "folderMergeLeftPath",
                                      "leftPath", "fileA"});
        const QString right = pickStr({"folderRightPath", "textRightPath", "tableRightPath",
                                       "binaryRightPath", "imageRightPath", "folderMergeRightPath",
                                       "rightPath", "fileB"});
        parts << detail::quoteScriptArg(left.isEmpty() ? QStringLiteral("left_path") : left);
        parts << detail::quoteScriptArg(right.isEmpty() ? QStringLiteral("right_path") : right);
    }
    return parts.join(QLatin1Char(' '));
}

} // namespace scriptengine
