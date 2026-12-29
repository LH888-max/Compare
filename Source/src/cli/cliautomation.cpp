#include "cliautomation.h"

#include "appversion.h"
#include "atomicdocumentwriter.h"
#include "commandline_internal.h"
#include "executablecomparer.h"
#include "foldercopy.h"
#include "folderoperation.h"
#include "i18n.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QXmlStreamWriter>

namespace cliautomation {

namespace {

using commandline::detail::invocationError;
using commandline::detail::writeJson;

QString normalizedUri(const QString& path)
{
    QString uri = path;
    uri.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return uri;
}

QByteArray renderJsonReport(const StructuredReport& report)
{
    QJsonObject root;
    root.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    root.insert(QStringLiteral("mode"), report.mode);
    root.insert(QStringLiteral("status"), report.status);
    root.insert(QStringLiteral("left"), report.leftTarget);
    root.insert(QStringLiteral("right"), report.rightTarget);
    if (!report.baseTarget.isEmpty()) {
        root.insert(QStringLiteral("base"), report.baseTarget);
    }
    QJsonObject summaryObj;
    for (const auto& kv : report.summary) {
        summaryObj.insert(kv.first, kv.second);
    }
    root.insert(QStringLiteral("summary"), summaryObj);

    QJsonArray itemsArr;
    for (const ReportItem& item : report.items) {
        QJsonObject obj;
        obj.insert(QStringLiteral("path"), item.path);
        obj.insert(QStringLiteral("status"), item.status);
        obj.insert(QStringLiteral("severity"), item.severity);
        if (!item.action.isEmpty()) {
            obj.insert(QStringLiteral("action"), item.action);
        }
        if (!item.detail.isEmpty()) {
            obj.insert(QStringLiteral("detail"), item.detail);
        }
        itemsArr.append(obj);
    }
    root.insert(QStringLiteral("items"), itemsArr);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

QByteArray renderXmlReport(const StructuredReport& report)
{
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    QXmlStreamWriter xml(&buffer);
    xml.setAutoFormatting(true);
    xml.setAutoFormattingIndent(2);
    xml.writeStartDocument(QStringLiteral("1.0"));
    xml.writeStartElement(QStringLiteral("CompareReport"));
    xml.writeAttribute(QStringLiteral("softwareVersion"),
                       QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    xml.writeAttribute(QStringLiteral("mode"), report.mode);
    xml.writeAttribute(QStringLiteral("status"), report.status);
    xml.writeAttribute(QStringLiteral("left"), report.leftTarget);
    xml.writeAttribute(QStringLiteral("right"), report.rightTarget);
    if (!report.baseTarget.isEmpty()) {
        xml.writeAttribute(QStringLiteral("base"), report.baseTarget);
    }

    xml.writeStartElement(QStringLiteral("Summary"));
    for (const auto& kv : report.summary) {
        xml.writeStartElement(QStringLiteral("Metric"));
        xml.writeAttribute(QStringLiteral("name"), kv.first);
        xml.writeAttribute(QStringLiteral("value"), kv.second);
        xml.writeEndElement();
    }
    xml.writeEndElement();

    xml.writeStartElement(QStringLiteral("Items"));
    for (const ReportItem& item : report.items) {
        xml.writeStartElement(QStringLiteral("Item"));
        xml.writeAttribute(QStringLiteral("path"), item.path);
        xml.writeAttribute(QStringLiteral("status"), item.status);
        xml.writeAttribute(QStringLiteral("severity"), item.severity);
        if (!item.action.isEmpty()) {
            xml.writeAttribute(QStringLiteral("action"), item.action);
        }
        if (!item.detail.isEmpty()) {
            xml.writeCharacters(item.detail);
        }
        xml.writeEndElement();
    }
    xml.writeEndElement();

    xml.writeEndElement();
    xml.writeEndDocument();
    return out;
}

QByteArray renderJUnitReport(const StructuredReport& report)
{
    int failures = 0;
    for (const ReportItem& item : report.items) {
        if (item.severity == QLatin1String("warning") || item.severity == QLatin1String("error")) {
            ++failures;
        }
    }
    const int totalTests = report.items.isEmpty() ? 1 : report.items.size();

    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    QXmlStreamWriter xml(&buffer);
    xml.setAutoFormatting(true);
    xml.setAutoFormattingIndent(2);
    xml.writeStartDocument(QStringLiteral("1.0"));
    xml.writeStartElement(QStringLiteral("testsuites"));
    xml.writeStartElement(QStringLiteral("testsuite"));
    xml.writeAttribute(QStringLiteral("name"), QStringLiteral("Compare.") + report.mode);
    xml.writeAttribute(QStringLiteral("tests"), QString::number(totalTests));
    xml.writeAttribute(QStringLiteral("failures"), QString::number(failures));
    xml.writeAttribute(QStringLiteral("errors"), QStringLiteral("0"));

    if (report.items.isEmpty()) {
        xml.writeStartElement(QStringLiteral("testcase"));
        xml.writeAttribute(QStringLiteral("classname"), report.mode);
        xml.writeAttribute(QStringLiteral("name"), report.status);
        xml.writeEndElement();
    } else {
        for (const ReportItem& item : report.items) {
            xml.writeStartElement(QStringLiteral("testcase"));
            xml.writeAttribute(QStringLiteral("classname"), QStringLiteral("Compare.") + report.mode);
            xml.writeAttribute(QStringLiteral("name"), item.path);
            if (item.severity == QLatin1String("warning") || item.severity == QLatin1String("error")) {
                xml.writeStartElement(QStringLiteral("failure"));
                xml.writeAttribute(QStringLiteral("type"), item.status);
                xml.writeAttribute(QStringLiteral("message"),
                                   item.detail.isEmpty() ? item.status : item.detail);
                if (!item.action.isEmpty()) {
                    xml.writeCharacters(QStringLiteral("action=") + item.action);
                }
                xml.writeEndElement();
            }
            xml.writeEndElement();
        }
    }

    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndDocument();
    return out;
}

QByteArray renderSarifReport(const StructuredReport& report)
{
    QJsonObject driver;
    driver.insert(QStringLiteral("name"), QStringLiteral("Compare"));
    driver.insert(QStringLiteral("version"),
                  QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));

    QJsonArray results;
    for (const ReportItem& item : report.items) {
        if (item.severity == QLatin1String("none")) {
            continue;
        }
        QJsonObject resultObj;
        resultObj.insert(QStringLiteral("ruleId"),
                         QStringLiteral("compare/") + report.mode + QLatin1Char('/') + item.status);
        resultObj.insert(QStringLiteral("level"), item.severity);
        QJsonObject msg;
        msg.insert(QStringLiteral("text"),
                   item.detail.isEmpty()
                       ? QStringLiteral("%1 (%2)").arg(item.path, item.status)
                       : QStringLiteral("%1 (%2): %3").arg(item.path, item.status, item.detail));
        resultObj.insert(QStringLiteral("message"), msg);

        QJsonObject artifactLoc;
        artifactLoc.insert(QStringLiteral("uri"), normalizedUri(item.path));
        QJsonObject physLoc;
        physLoc.insert(QStringLiteral("artifactLocation"), artifactLoc);
        QJsonObject loc;
        loc.insert(QStringLiteral("physicalLocation"), physLoc);
        resultObj.insert(QStringLiteral("locations"), QJsonArray{loc});
        results.append(resultObj);
    }

    QJsonObject tool;
    tool.insert(QStringLiteral("driver"), driver);
    QJsonObject run;
    run.insert(QStringLiteral("tool"), tool);
    run.insert(QStringLiteral("results"), results);

    QJsonObject root;
    root.insert(QStringLiteral("$schema"),
                QStringLiteral("https://json.schemastore.org/sarif-2.1.0.json"));
    root.insert(QStringLiteral("version"), QStringLiteral("2.1.0"));
    root.insert(QStringLiteral("runs"), QJsonArray{run});
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

QString folderStatusSeverity(foldercompare::EntryStatus status)
{
    switch (status) {
    case foldercompare::Equal:
        return QStringLiteral("none");
    case foldercompare::ReadError:
        return QStringLiteral("error");
    default:
        return QStringLiteral("warning");
    }
}

QString mergeStatusSeverity(foldermerge::MergeStatus status)
{
    switch (status) {
    case foldermerge::Equal:
    case foldermerge::BothChangedSame:
    case foldermerge::BothAddedSame:
    case foldermerge::DeletedByBoth:
    case foldermerge::Merged:
        return QStringLiteral("none");
    case foldermerge::Conflict:
    case foldermerge::AddedConflict:
    case foldermerge::DeleteConflict:
    case foldermerge::ReadError:
        return QStringLiteral("error");
    default:
        return QStringLiteral("note");
    }
}

bool removeMergeDeletes(const QVector<QString>& deletePaths, QString* error)
{
    for (const QString& target : deletePaths) {
        QFileInfo info(target);
        if (!info.exists()) {
            continue;
        }
        if (info.isDir()) {
            if (!QDir(target).removeRecursively()) {
                if (error) {
                    *error = i18n::tr("无法删除输出目录中的旧文件夹：") + target;
                }
                return false;
            }
        } else if (!QFile::remove(target)) {
            if (error) {
                *error = i18n::tr("无法删除输出目录中的旧文件：") + target;
            }
            return false;
        }
    }
    return true;
}

} // namespace

void registerOptions(QCommandLineParser* parser)
{
    if (!parser) {
        return;
    }
    parser->addOption(QCommandLineOption(
        QStringLiteral("folder-sync"),
        i18n::tr("执行两个文件夹的自动同步（支持持久化双向状态库与重命名识别）。")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("folder-merge"),
        i18n::tr("执行三方文件夹合并（位置参数顺序：左侧 右侧 基准）。")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("sync-mode"),
        i18n::tr("文件夹同步模式：update-ltr（默认，安全更新右侧）、update-both、update-rtl、mirror-ltr、mirror-rtl。"),
        i18n::tr("模式"),
        QStringLiteral("update-ltr")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("dry-run"),
        i18n::tr("仅预览同步或合并计划，不写入磁盘。")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("sync-state"),
        i18n::tr("指定双向同步状态库文件路径；留空时使用默认状态库路径。"),
        i18n::tr("路径")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("detect-renames"),
        i18n::tr("文件夹同步时启用跨侧重命名与移动识别。")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("skip-conflicts"),
        i18n::tr("文件夹同步遇到双侧冲突时跳过冲突项并继续同步其余项。")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("no-compare-modified-time"),
        i18n::tr("文件夹同步时不把修改时间差异视为内容差异（仅按内容或大小判定）。")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("conflict-policy"),
        i18n::tr("文件夹三方合并冲突策略：fail（默认中止）、left、right、base、skip。"),
        i18n::tr("策略"),
        QStringLiteral("fail")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("report-format"),
        i18n::tr("报告格式：auto（按扩展名）、json、xml、junit、sarif。"),
        i18n::tr("格式"),
        QStringLiteral("auto")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("script"),
        i18n::tr("执行批处理自动化脚本文件（也可直接使用 @脚本路径 语法）。"),
        i18n::tr("脚本")));
    parser->addOption(QCommandLineOption(
        QStringLiteral("var"),
        i18n::tr("向自动化脚本传入初始变量，格式为 名称=值（可重复）。"),
        i18n::tr("变量")));
}

bool parseReportFormat(const QString& value, MachineReportFormat* out, QString* error)
{
    if (!out) {
        return false;
    }
    const QString norm = value.trimmed().toLower();
    if (norm.isEmpty() || norm == QLatin1String("auto")) {
        *out = MachineReportFormat::Auto;
        return true;
    }
    if (norm == QLatin1String("json")) {
        *out = MachineReportFormat::Json;
        return true;
    }
    if (norm == QLatin1String("xml")) {
        *out = MachineReportFormat::Xml;
        return true;
    }
    if (norm == QLatin1String("junit")) {
        *out = MachineReportFormat::JUnit;
        return true;
    }
    if (norm == QLatin1String("sarif")) {
        *out = MachineReportFormat::Sarif;
        return true;
    }
    if (error) {
        *error = i18n::tr("不支持的报告格式：") + value + i18n::tr("（支持 auto、json、xml、junit、sarif）。");
    }
    return false;
}

MachineReportFormat resolveReportFormat(const QString& path, MachineReportFormat explicitFormat)
{
    if (explicitFormat != MachineReportFormat::Auto) {
        return explicitFormat;
    }
    const QString lower = path.trimmed().toLower();
    if (lower.endsWith(QLatin1String(".sarif")) || lower.endsWith(QLatin1String(".sarif.json"))) {
        return MachineReportFormat::Sarif;
    }
    if (lower.endsWith(QLatin1String(".junit.xml"))) {
        return MachineReportFormat::JUnit;
    }
    if (lower.endsWith(QLatin1String(".xml"))) {
        return MachineReportFormat::Xml;
    }
    return MachineReportFormat::Json;
}

bool isMachineReportPathOrFormat(const QString& path, const QString& formatText)
{
    const QString fmt = formatText.trimmed().toLower();
    if (fmt == QLatin1String("json") || fmt == QLatin1String("xml")
        || fmt == QLatin1String("junit") || fmt == QLatin1String("sarif")) {
        return true;
    }
    const QString lower = path.trimmed().toLower();
    return lower.endsWith(QLatin1String(".json"))
           || lower.endsWith(QLatin1String(".xml"))
           || lower.endsWith(QLatin1String(".sarif"));
}

bool writeStructuredReport(const QString& path,
                           MachineReportFormat format,
                           const StructuredReport& report,
                           QString* error)
{
    const MachineReportFormat resolved = resolveReportFormat(path, format);
    QByteArray payload;
    switch (resolved) {
    case MachineReportFormat::Json:
    case MachineReportFormat::Auto:
        payload = renderJsonReport(report);
        break;
    case MachineReportFormat::Xml:
        payload = renderXmlReport(report);
        break;
    case MachineReportFormat::JUnit:
        payload = renderJUnitReport(report);
        break;
    case MachineReportFormat::Sarif:
        payload = renderSarifReport(report);
        break;
    }
    return atomicwriter::writeBytes(path, payload, error);
}

StructuredReport buildFolderCompareReport(const QString& leftRoot,
                                          const QString& rightRoot,
                                          const foldercompare::FolderCompareResult& result,
                                          bool onlyDiffs)
{
    StructuredReport report;
    report.mode = QStringLiteral("folder");
    const bool equal = commandline::detail::folderResultEqual(result);
    report.status = result.canceled ? QStringLiteral("canceled")
                                    : (!result.ok || result.readErrorCount > 0)
                                          ? QStringLiteral("error")
                                          : (equal ? QStringLiteral("equal")
                                                   : QStringLiteral("different"));
    report.leftTarget = leftRoot;
    report.rightTarget = rightRoot;
    report.summary = {
        {QStringLiteral("filesTotal"), QString::number(result.progress.filesTotal)},
        {QStringLiteral("entriesRetained"), QString::number(result.entries.size())},
        {QStringLiteral("readErrorCount"), QString::number(result.readErrorCount)}
    };
    for (const foldercompare::FolderEntry& entry : result.entries) {
        if (onlyDiffs && entry.status == foldercompare::Equal) {
            continue;
        }
        ReportItem item;
        item.path = entry.relativePath;
        item.status = foldercompare::statusName(entry.status);
        item.severity = folderStatusSeverity(entry.status);
        item.detail = entry.detail;
        report.items.append(std::move(item));
    }
    return report;
}

StructuredReport buildFolderSyncReport(const QString& leftRoot,
                                       const QString& rightRoot,
                                       const QString& modeName,
                                       bool dryRun,
                                       const foldersync::OperationPlan& opPlan,
                                       bool executed)
{
    StructuredReport report;
    report.mode = QStringLiteral("folder-sync");
    report.status = (opPlan.conflictCount > 0 && !executed)
                        ? QStringLiteral("conflict")
                        : (opPlan.plannedCount == 0 ? QStringLiteral("equal")
                                                    : (dryRun ? QStringLiteral("planned")
                                                              : QStringLiteral("synced")));
    report.leftTarget = leftRoot;
    report.rightTarget = rightRoot;
    report.summary = {
        {QStringLiteral("syncMode"), modeName},
        {QStringLiteral("dryRun"), dryRun ? QStringLiteral("true") : QStringLiteral("false")},
        {QStringLiteral("plannedCount"), QString::number(opPlan.plannedCount)},
        {QStringLiteral("leftToRightCount"), QString::number(opPlan.leftToRightCount)},
        {QStringLiteral("rightToLeftCount"), QString::number(opPlan.rightToLeftCount)},
        {QStringLiteral("deleteLeftCount"), QString::number(opPlan.deleteLeftCount)},
        {QStringLiteral("deleteRightCount"), QString::number(opPlan.deleteRightCount)},
        {QStringLiteral("movedCount"), QString::number(opPlan.movedCount)},
        {QStringLiteral("conflictCount"), QString::number(opPlan.conflictCount)}
    };
    for (const foldersync::SyncDecisionItem& item : opPlan.items) {
        if (item.effectiveAction == foldersync::NoAction && item.status == foldercompare::Equal) {
            continue;
        }
        ReportItem rep;
        rep.path = item.relativePath;
        rep.status = foldercompare::statusName(item.status);
        rep.action = foldersync::actionName(item.effectiveAction);
        rep.severity = (item.effectiveAction == foldersync::Conflict)
                           ? QStringLiteral("error")
                           : QStringLiteral("note");
        if (!item.moveSourcePath.isEmpty()) {
            rep.detail = QStringLiteral("moveFrom=") + item.moveSourcePath;
        }
        report.items.append(std::move(rep));
    }
    return report;
}

StructuredReport buildFolderMergeReport(const QString& leftRoot,
                                        const QString& rightRoot,
                                        const QString& baseRoot,
                                        const QString& outputRoot,
                                        bool dryRun,
                                        const foldermerge::MergeResult& result,
                                        const foldermerge::MergePlan& plan)
{
    StructuredReport report;
    report.mode = QStringLiteral("folder-merge");
    report.status = (plan.unresolvedCount > 0)
                        ? QStringLiteral("conflict")
                        : (dryRun ? QStringLiteral("planned") : QStringLiteral("merged"));
    report.leftTarget = leftRoot;
    report.rightTarget = rightRoot;
    report.baseTarget = baseRoot;
    report.summary = {
        {QStringLiteral("outputRoot"), outputRoot},
        {QStringLiteral("dryRun"), dryRun ? QStringLiteral("true") : QStringLiteral("false")},
        {QStringLiteral("totalCount"), QString::number(plan.totalCount)},
        {QStringLiteral("plannedCount"), QString::number(plan.plannedCount)},
        {QStringLiteral("unresolvedCount"), QString::number(plan.unresolvedCount)},
        {QStringLiteral("skippedCount"), QString::number(plan.skippedCount)}
    };
    for (const foldermerge::MergeEntry& entry : result.entries) {
        ReportItem rep;
        rep.path = entry.relativePath;
        rep.status = foldermerge::statusName(entry.status);
        rep.action = foldermerge::choiceName(entry.choice);
        rep.severity = mergeStatusSeverity(entry.status);
        rep.detail = entry.detail;
        report.items.append(std::move(rep));
    }
    return report;
}

bool parseSyncMode(const QString& value, foldersync::SyncMode* out, QString* error)
{
    if (!out) {
        return false;
    }
    const QString norm = value.trimmed().toLower();
    if (norm == QLatin1String("update-both") || norm == QLatin1String("update:both")
        || norm == QLatin1String("both")) {
        *out = foldersync::UpdateBoth;
        return true;
    }
    if (norm == QLatin1String("update-ltr") || norm == QLatin1String("update:left->right")) {
        *out = foldersync::UpdateLeftToRight;
        return true;
    }
    if (norm == QLatin1String("update-rtl") || norm == QLatin1String("update:right->left")) {
        *out = foldersync::UpdateRightToLeft;
        return true;
    }
    if (norm == QLatin1String("mirror-ltr") || norm == QLatin1String("mirror:left->right")) {
        *out = foldersync::MirrorLeftToRight;
        return true;
    }
    if (norm == QLatin1String("mirror-rtl") || norm == QLatin1String("mirror:right->left")) {
        *out = foldersync::MirrorRightToLeft;
        return true;
    }
    if (error) {
        *error = i18n::tr("不支持的同步模式：") + value
                 + i18n::tr("（支持 update-both、update-ltr、update-rtl、mirror-ltr、mirror-rtl）。");
    }
    return false;
}

int runFolderSyncCommand(const QCommandLineParser& parser,
                         const QStringList& positional,
                         QTextStream* output,
                         QTextStream* errorOutput)
{
    if (positional.size() != 2) {
        return invocationError(i18n::tr("文件夹同步需要左右两个目录路径。"), output, errorOutput);
    }
    foldersync::SyncMode mode = foldersync::UpdateBoth;
    QString parseError;
    const QString modeText = parser.value(QStringLiteral("sync-mode"));
    if (!parseSyncMode(modeText, &mode, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }
    MachineReportFormat reportFormat = MachineReportFormat::Auto;
    if (!parseReportFormat(parser.value(QStringLiteral("report-format")), &reportFormat, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }

    foldercompare::FolderCompareOptions cmpOptions;
    cmpOptions.compareRules = parser.isSet(QStringLiteral("compare-rules"));
    cmpOptions.compareContent = !parser.isSet(QStringLiteral("size-only")) || cmpOptions.compareRules;
    if (parser.isSet(QStringLiteral("no-compare-modified-time"))) {
        cmpOptions.compareModifiedTimes = false;
    } else if (parser.isSet(QStringLiteral("compare-modified-time"))) {
        cmpOptions.compareModifiedTimes = true;
    } else {
        cmpOptions.compareModifiedTimes = true;
    }
    if (cmpOptions.compareRules) {
        if (parser.isSet(QStringLiteral("ignore-whitespace"))) cmpOptions.rulesIgnoreWhitespace = true;
        if (parser.isSet(QStringLiteral("ignore-case"))) cmpOptions.rulesIgnoreCase = true;
        if (parser.isSet(QStringLiteral("compare-eol"))) cmpOptions.rulesIgnoreEol = false;
        if (parser.isSet(QStringLiteral("ignore-comments"))) cmpOptions.rulesIgnoreComments = true;
        cmpOptions.rulesStructuredNormalize = !parser.isSet(QStringLiteral("no-rules-structured"));
        if (parser.isSet(QStringLiteral("ignore-regex"))) {
            cmpOptions.rulesIgnorePatterns = parser.values(QStringLiteral("ignore-regex"));
        }
    }
    cmpOptions.compareFileVersions = parser.isSet(QStringLiteral("compare-versions"));
    if (cmpOptions.compareFileVersions) {
        cmpOptions.versionExtractor = executablecompare::readPeFileVersionFast;
    }
    cmpOptions.compareAttributes = parser.isSet(QStringLiteral("compare-attributes"));
    cmpOptions.compareSymlinks = parser.isSet(QStringLiteral("compare-symlinks"));
    if (parser.isSet(QStringLiteral("include"))) {
        cmpOptions.includePatterns = parser.values(QStringLiteral("include"));
    }
    if (parser.isSet(QStringLiteral("exclude"))) {
        cmpOptions.excludePatterns = parser.values(QStringLiteral("exclude"));
    }
    if (parser.isSet(QStringLiteral("modified-time-tolerance-seconds"))) {
        bool ok = false;
        const qint64 tolSec = parser.value(QStringLiteral("modified-time-tolerance-seconds")).toLongLong(&ok);
        if (!ok || tolSec < 0) {
            return invocationError(i18n::tr("修改时间容差必须是非负整数秒。"), output, errorOutput);
        }
        cmpOptions.modifiedTimeToleranceSeconds = tolSec;
    }

    const QString leftRoot = positional.at(0);
    const QString rightRoot = positional.at(1);
    const foldercompare::FolderCompareResult cmpResult =
        foldercompare::compareFolders(leftRoot, rightRoot, cmpOptions);
    if (!cmpResult.ok) {
        return invocationError(cmpResult.error.isEmpty() ? i18n::tr("文件夹比较失败。") : cmpResult.error,
                               output, errorOutput);
    }

    const QString statePath = parser.value(QStringLiteral("sync-state")).trimmed().isEmpty()
                                  ? foldersync::syncStatePath(leftRoot, rightRoot)
                                  : parser.value(QStringLiteral("sync-state")).trimmed();
    foldersync::SyncState prevState;
    const bool hasPrevState = QFileInfo::exists(statePath)
                              && foldersync::loadSyncState(statePath, &prevState);

    const bool dryRun = parser.isSet(QStringLiteral("dry-run"));
    const bool detectRenames = parser.isSet(QStringLiteral("detect-renames"));
    const bool skipConflicts = parser.isSet(QStringLiteral("skip-conflicts"));

    foldersync::OperationPlan opPlan = foldersync::buildOperationPlan(
        cmpResult.entries,
        leftRoot,
        rightRoot,
        mode,
        cmpOptions.modifiedTimeToleranceSeconds * 1000ll,
        QHash<QString, foldersync::SyncAction>{},
        skipConflicts,
        false,
        hasPrevState ? &prevState : nullptr,
        detectRenames);

    bool executed = false;
    if (!dryRun && opPlan.canExecute && opPlan.plannedCount > 0) {
        QString prepError;
        if (!folderoperation::preparePlan(&opPlan.plan, &prepError)) {
            return invocationError(prepError, output, errorOutput);
        }
        const QString journal = folderoperation::journalPath(leftRoot, rightRoot);
        const folderoperation::Result execRes =
            folderoperation::executePlan(&opPlan.plan, journal, cmpOptions.blockSize);
        if (!execRes.ok) {
            return invocationError(execRes.error.isEmpty() ? i18n::tr("文件夹同步执行失败。") : execRes.error,
                                   output, errorOutput);
        }
        executed = true;
        // Refresh and persist bidirectional sync state after successful execution
        const foldercompare::FolderCompareResult postCmp =
            foldercompare::compareFolders(leftRoot, rightRoot, cmpOptions);
        if (postCmp.ok) {
            const foldersync::SyncState nextState =
                foldersync::captureSyncState(postCmp.entries, leftRoot, rightRoot, detectRenames);
            foldersync::saveSyncState(statePath, nextState);
        }
    }

    const QString reportPath = parser.value(QStringLiteral("report"));
    if (!reportPath.isEmpty()) {
        const StructuredReport rep = buildFolderSyncReport(
            leftRoot, rightRoot, modeText, dryRun, opPlan, executed);
        QString repError;
        if (!writeStructuredReport(reportPath, reportFormat, rep, &repError)) {
            return invocationError(repError, output, errorOutput);
        }
    }

    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"), QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("mode"), QStringLiteral("folder-sync"));
    json.insert(QStringLiteral("syncMode"), modeText);
    json.insert(QStringLiteral("dryRun"), dryRun);
    json.insert(QStringLiteral("executed"), executed);
    json.insert(QStringLiteral("plannedCount"), opPlan.plannedCount);
    json.insert(QStringLiteral("leftToRightCount"), opPlan.leftToRightCount);
    json.insert(QStringLiteral("rightToLeftCount"), opPlan.rightToLeftCount);
    json.insert(QStringLiteral("deleteLeftCount"), opPlan.deleteLeftCount);
    json.insert(QStringLiteral("deleteRightCount"), opPlan.deleteRightCount);
    json.insert(QStringLiteral("movedCount"), opPlan.movedCount);
    json.insert(QStringLiteral("conflictCount"), opPlan.conflictCount);
    json.insert(QStringLiteral("status"),
                (opPlan.conflictCount > 0 && !skipConflicts)
                    ? QStringLiteral("conflict")
                    : (opPlan.plannedCount == 0 ? QStringLiteral("equal")
                                                : (dryRun ? QStringLiteral("planned")
                                                          : QStringLiteral("synced"))));
    writeJson(output, json);

    if (opPlan.conflictCount > 0 && !skipConflicts) {
        return commandline::ConflictExit;
    }
    if (dryRun && opPlan.plannedCount > 0) {
        return commandline::DifferentExit;
    }
    return commandline::EqualExit;
}

int runFolderMergeCommand(const QCommandLineParser& parser,
                          const QStringList& positional,
                          QTextStream* output,
                          QTextStream* errorOutput)
{
    if (positional.size() != 3) {
        return invocationError(i18n::tr("文件夹三方合并需要左侧、右侧、基准三个目录路径。"),
                               output, errorOutput);
    }
    MachineReportFormat reportFormat = MachineReportFormat::Auto;
    QString parseError;
    if (!parseReportFormat(parser.value(QStringLiteral("report-format")), &reportFormat, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }

    const QString leftRoot = positional.at(0);
    const QString rightRoot = positional.at(1);
    const QString baseRoot = positional.at(2);
    const QString outputRoot = parser.value(QStringLiteral("merge-output")).trimmed();
    const bool dryRun = parser.isSet(QStringLiteral("dry-run"));
    const QString policy = parser.value(QStringLiteral("conflict-policy")).trimmed().toLower();
    if (policy != QLatin1String("fail") && policy != QLatin1String("left")
        && policy != QLatin1String("right") && policy != QLatin1String("base")
        && policy != QLatin1String("skip")) {
        return invocationError(i18n::tr("不支持的冲突策略：") + policy
                                   + i18n::tr("（支持 fail、left、right、base、skip）。"),
                               output, errorOutput);
    }

    foldermerge::MergeOptions opts;
    if (parser.isSet(QStringLiteral("include"))) {
        opts.includePatterns = parser.values(QStringLiteral("include"));
    }
    if (parser.isSet(QStringLiteral("exclude"))) {
        opts.excludePatterns = parser.values(QStringLiteral("exclude"));
    }

    foldermerge::MergeResult mergeRes =
        foldermerge::analyzeFolders(leftRoot, baseRoot, rightRoot, opts);
    if (!mergeRes.ok) {
        return invocationError(mergeRes.error.isEmpty() ? i18n::tr("文件夹三方合并分析失败。") : mergeRes.error,
                               output, errorOutput);
    }

    for (int i = 0; i < mergeRes.entries.size(); ++i) {
        foldermerge::MergeEntry& entry = mergeRes.entries[i];
        foldermerge::MergeChoice choice = foldermerge::recommendedChoice(entry.status);
        if (choice == foldermerge::Unresolved) {
            if (policy == QLatin1String("left")) {
                choice = foldermerge::UseLeft;
            } else if (policy == QLatin1String("right")) {
                choice = foldermerge::UseRight;
            } else if (policy == QLatin1String("base")) {
                choice = foldermerge::UseBase;
            } else if (policy == QLatin1String("skip")) {
                choice = foldermerge::Skip;
            }
        }
        if (choice != foldermerge::Unresolved) {
            QString choiceErr;
            foldermerge::setChoice(&mergeRes.entries, i, choice, &choiceErr);
        }
    }

    const QString effectiveOutput = outputRoot.isEmpty()
                                        ? QDir::temp().filePath(QStringLiteral("compare_merge_dryrun"))
                                        : outputRoot;
    QString planError;
    const foldermerge::MergePlan plan =
        foldermerge::buildPlan(mergeRes.entries, effectiveOutput, &planError);
    if (!planError.isEmpty()) {
        return invocationError(planError, output, errorOutput);
    }

    bool executed = false;
    if (!dryRun && !outputRoot.isEmpty() && plan.canExecute) {
        if (!QDir().mkpath(outputRoot)) {
            return invocationError(i18n::tr("无法创建文件夹合并输出目录：") + outputRoot,
                                   output, errorOutput);
        }
        const foldercopy::CopyResult copyRes =
            foldercopy::copyFilesAtomically(plan.copies, opts.blockSize);
        if (!copyRes.ok) {
            return invocationError(copyRes.error.isEmpty() ? i18n::tr("文件夹合并写入失败。") : copyRes.error,
                                   output, errorOutput);
        }
        QString delError;
        if (!removeMergeDeletes(plan.deletes, &delError)) {
            return invocationError(delError, output, errorOutput);
        }
        executed = true;
    }

    const QString reportPath = parser.value(QStringLiteral("report"));
    if (!reportPath.isEmpty()) {
        const StructuredReport rep = buildFolderMergeReport(
            leftRoot, rightRoot, baseRoot, outputRoot, dryRun, mergeRes, plan);
        QString repError;
        if (!writeStructuredReport(reportPath, reportFormat, rep, &repError)) {
            return invocationError(repError, output, errorOutput);
        }
    }

    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"), QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("mode"), QStringLiteral("folder-merge"));
    json.insert(QStringLiteral("dryRun"), dryRun);
    json.insert(QStringLiteral("executed"), executed);
    json.insert(QStringLiteral("outputRoot"), outputRoot);
    json.insert(QStringLiteral("totalCount"), plan.totalCount);
    json.insert(QStringLiteral("plannedCount"), plan.plannedCount);
    json.insert(QStringLiteral("unresolvedCount"), plan.unresolvedCount);
    json.insert(QStringLiteral("skippedCount"), plan.skippedCount);
    json.insert(QStringLiteral("status"),
                plan.unresolvedCount > 0 ? QStringLiteral("conflict")
                                         : (executed ? QStringLiteral("merged")
                                                     : QStringLiteral("planned")));
    writeJson(output, json);

    if (plan.unresolvedCount > 0) {
        return commandline::ConflictExit;
    }
    return commandline::EqualExit;
}

} // namespace cliautomation
