#include "commandline.h"
#include "commandline_internal.h"

#include "appversion.h"
#include "atomicdocumentwriter.h"
#include "binarypatch.h"
#include "cliautomation.h"
#include "folderpatch.h"
#include "folderreport.h"
#include "scriptengine.h"
#include "textpatch.h"
#include "workflowrouter.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStringConverter>
#include <QTextStream>

#include <cstring>
#include <filesystem>

namespace commandline {

using detail::invocationError;
using detail::text;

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
            || std::strcmp(argv[i], "--folder-sync") == 0
            || std::strcmp(argv[i], "--folder-merge") == 0
            || std::strcmp(argv[i], "--script") == 0
            || (argv[i][0] == '@' && argv[i][1] != '\0')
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
    scriptengine::ScriptOptions scriptOpts;
    QString scriptParseErr;
    if (scriptengine::extractScriptRequest(arguments, &scriptOpts, &scriptParseErr)) {
        return scriptengine::runScriptCli(arguments, output, errorOutput);
    }
    if (!scriptParseErr.isEmpty()) {
        return invocationError(scriptParseErr, output, errorOutput);
    }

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
                                          text("执行 CSV/TSV、HTML 表格或 XLSX/XLSM/ODS 工作表比较。"));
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
                                              text("工作簿工作表名称（或左侧工作表名称）；留空时优先同名或首表。"),
                                             text("名称"));
    const QCommandLineOption xlsxRightSheetOption(QStringLiteral("xlsx-right-sheet"),
                                                   text("右侧工作簿工作表名称，支持与左侧异名工作表比对。"),
                                                  text("名称"));
    const QCommandLineOption xlsxMergeModeOption(QStringLiteral("xlsx-merge-mode"),
                                                 text("合并单元格模式：top-left（仅左上角，默认）或 expand（展开填充）。"),
                                                 text("模式"), QStringLiteral("top-left"));
    const QCommandLineOption xlsxFormulaModeOption(QStringLiteral("xlsx-formula-mode"),
                                                    text("工作簿公式比较模式：value（缓存值，默认）或 formula（公式文本）。"),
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
    cliautomation::registerOptions(&parser);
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
    const bool folderSyncMode = parser.isSet(QStringLiteral("folder-sync"));
    const bool folderMergeMode = parser.isSet(QStringLiteral("folder-merge"));
    bool imageMode = parser.isSet(imageOption);
    bool archiveMode = parser.isSet(archiveOption);
    const bool autoMode = parser.isSet(autoOption);
    if (static_cast<int>(binaryMode) + static_cast<int>(textMode)
        + static_cast<int>(textMergeMode)
        + static_cast<int>(tableMode) + static_cast<int>(executableMode)
        + static_cast<int>(mediaMode) + static_cast<int>(registryMode)
        + static_cast<int>(folderMode) + static_cast<int>(folderSyncMode)
        + static_cast<int>(folderMergeMode) + static_cast<int>(imageMode)
        + static_cast<int>(archiveMode) + static_cast<int>(autoMode) != 1) {
        return invocationError(text("必须且只能选择一种比较模式。"),
                               output, errorOutput);
    }
    const QStringList positional = parser.positionalArguments();
    const bool needsThree = textMergeMode || folderMergeMode;
    if ((needsThree && positional.size() != 3)
        || (!needsThree && positional.size() != 2)) {
        return invocationError(folderMergeMode
                                   ? text("文件夹三方合并需要左侧、右侧和基准三个目录路径。")
                                   : (textMergeMode
                                          ? text("文本合并命令需要基准、左侧和右侧三个文件路径。")
                                          : text("比较命令需要左右两个文件路径。")),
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
        return detail::runTextMergeCommand(parser, positional, output, errorOutput);
    }
    if (textMode) {
        return detail::runTextCommand(parser, positional, output, errorOutput);
    }
    if (tableMode) {
        return detail::runTableCommand(parser, positional, output, errorOutput);
    }
    if (executableMode) {
        return detail::runExecutableCommand(parser, positional, output, errorOutput);
    }
    if (mediaMode) {
        return detail::runMediaCommand(parser, positional, output, errorOutput);
    }
    if (registryMode) {
        return detail::runRegistryCommand(parser, positional, output, errorOutput);
    }
    if (folderSyncMode) {
        return cliautomation::runFolderSyncCommand(parser, positional, output, errorOutput);
    }
    if (folderMergeMode) {
        return cliautomation::runFolderMergeCommand(parser, positional, output, errorOutput);
    }
    if (folderMode) {
        return detail::runFolderCommand(parser, positional, output, errorOutput);
    }
    if (imageMode) {
        return detail::runImageCommand(parser, positional, output, errorOutput);
    }
    if (archiveMode) {
        return detail::runArchiveCommand(parser, positional, output, errorOutput);
    }
    return detail::runBinaryCommand(parser, positional, output, errorOutput);
}

} // namespace commandline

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
             ":root{--bg:#F5F5F7;--surface:#FFFFFF;--alt:#F5F5F7;--border:rgba(0,0,0,0.12);--text:#1D1D1F;--sub:#6E6E73;}"
             "@media(prefers-color-scheme:dark){:root{--bg:#1C1C1E;--surface:#2C2C2E;--alt:#3A3A3C;--border:rgba(255,255,255,0.12);--text:#F5F5F7;--sub:#AEAEB2;}}"
             "@media print{:root{--bg:#FFFFFF;--surface:#FFFFFF;--alt:#F5F5F7;--border:rgba(0,0,0,0.16);--text:#1D1D1F;--sub:#6E6E73;}body{margin:0;}}"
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
