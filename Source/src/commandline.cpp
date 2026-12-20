#include "commandline.h"
#include "commandline_internal.h"
#include "commandline_v63.h"

#include "appversion.h"
#include "binarypatch.h"
#include "folderpatch.h"
#include "folderreport.h"
#include "textpatch.h"
#include "workflowrouter.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QTextStream>

#include <cstring>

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
