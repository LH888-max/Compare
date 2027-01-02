#include "commandline.h"
#include "commandline_internal.h"

#include "appversion.h"
#include "atomicdocumentwriter.h"
#include "binarypatch.h"
#include "cliautomation.h"
#include "folderpatch.h"
#include "folderreport.h"
#include "htmlreport2.h"
#include "scriptengine.h"
#include "textpatch.h"
#include "workflowid.h"
#include "workflowrouter.h"
#include "i18n.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringConverter>
#include <QTextStream>

#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>

namespace commandline {

using detail::invocationError;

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
            || std::strcmp(argv[i], "--cli-batch-stdin") == 0
            || std::strcmp(argv[i], "--cli-help") == 0
            || std::strcmp(argv[i], "--help") == 0
            || std::strcmp(argv[i], "-h") == 0
            || std::strcmp(argv[i], "-?") == 0
            || std::strcmp(argv[i], "/?") == 0
            || std::strcmp(argv[i], "--cli-version") == 0
            || std::strcmp(argv[i], "--version") == 0
            || std::strcmp(argv[i], "-v") == 0) {
            return true;
        }
    }
    return false;
}

namespace {

int runSingleInvocation(const QStringList& arguments, QTextStream* output, QTextStream* errorOutput);

int runBatchStdinWorker(const QString& programName, QTextStream* output)
{
    constexpr size_t kMaxBatchLineBytes = 1024u * 1024u;
    std::string rawLine;
    while (std::getline(std::cin, rawLine)) {
        if (!rawLine.empty() && rawLine.back() == '\r') {
            rawLine.pop_back();
        }
        if (rawLine.empty()) {
            continue;
        }
        QJsonObject resp;
        if (rawLine.size() > kMaxBatchLineBytes) {
            resp.insert(QStringLiteral("exitCode"), static_cast<int>(ErrorExit));
            resp.insert(QStringLiteral("stdout"), QString());
            resp.insert(QStringLiteral("stderr"),
                        i18n::tr("批处理请求行超过 1 MiB 安全上限。"));
        } else {
            QJsonParseError parseErr;
            const QJsonDocument reqDoc = QJsonDocument::fromJson(
                QByteArray(rawLine.data(), static_cast<qsizetype>(rawLine.size())), &parseErr);
            QJsonArray arr;
            bool shapeValid = false;
            QString shapeErr;
            if (parseErr.error != QJsonParseError::NoError) {
                shapeErr = i18n::tr("无效的批处理 JSON 参数行：%1").arg(parseErr.errorString());
            } else if (reqDoc.isArray()) {
                arr = reqDoc.array();
                shapeValid = true;
            } else if (reqDoc.isObject()) {
                const QJsonObject reqObj = reqDoc.object();
                if (reqObj.contains(QStringLiteral("id"))) {
                    resp.insert(QStringLiteral("id"), reqObj.value(QStringLiteral("id")));
                }
                if (reqObj.value(QStringLiteral("args")).isArray()) {
                    arr = reqObj.value(QStringLiteral("args")).toArray();
                    shapeValid = true;
                } else {
                    shapeErr = i18n::tr("批处理 JSON 对象缺少有效的 args 字符串数组。");
                }
            } else {
                shapeErr = i18n::tr("批处理请求行必须为 JSON 字符串数组或 {\"id\", \"args\": [...]} 对象。");
            }

            if (!shapeValid) {
                resp.insert(QStringLiteral("exitCode"), static_cast<int>(ErrorExit));
                resp.insert(QStringLiteral("stdout"), QString());
                resp.insert(QStringLiteral("stderr"), shapeErr);
            } else if (arr.isEmpty()) {
                resp.insert(QStringLiteral("exitCode"), static_cast<int>(ErrorExit));
                resp.insert(QStringLiteral("stdout"), QString());
                resp.insert(QStringLiteral("stderr"), i18n::tr("批处理参数数组不能为空。"));
            } else {
                QStringList subArgs;
                subArgs.reserve(arr.size() + 1);
                subArgs.append(programName);
                bool nestedBatch = false;
                bool nonStringArg = false;
                for (const QJsonValue& v : arr) {
                    if (!v.isString()) {
                        nonStringArg = true;
                        break;
                    }
                    const QString arg = v.toString();
                    if (arg == QLatin1String("--cli-batch-stdin")) {
                        nestedBatch = true;
                    }
                    subArgs.append(arg);
                }
                if (nonStringArg) {
                    resp.insert(QStringLiteral("exitCode"), static_cast<int>(ErrorExit));
                    resp.insert(QStringLiteral("stdout"), QString());
                    resp.insert(QStringLiteral("stderr"), i18n::tr("批处理参数数组的每一项都必须为字符串。"));
                } else if (nestedBatch) {
                    resp.insert(QStringLiteral("exitCode"), static_cast<int>(ErrorExit));
                    resp.insert(QStringLiteral("stdout"), QString());
                    resp.insert(QStringLiteral("stderr"), i18n::tr("禁止在批处理内嵌套 --cli-batch-stdin"));
                } else {
                    QString outBuf;
                    QString errBuf;
                    QTextStream outStream(&outBuf, QIODevice::WriteOnly);
                    QTextStream errStream(&errBuf, QIODevice::WriteOnly);
                    const int code = runSingleInvocation(subArgs, &outStream, &errStream);
                    outStream.flush();
                    errStream.flush();
                    resp.insert(QStringLiteral("exitCode"), code);
                    resp.insert(QStringLiteral("stdout"), outBuf);
                    resp.insert(QStringLiteral("stderr"), errBuf);
                }
            }
        }
        if (output) {
            *output << QString::fromUtf8(QJsonDocument(resp).toJson(QJsonDocument::Compact)) << '\n';
            output->flush();
        }
    }
    return EqualExit;
}

} // namespace

int run(const QStringList& arguments, QTextStream* output, QTextStream* errorOutput)
{
    for (int i = 1; i < arguments.size(); ++i) {
        if (arguments.at(i) == QLatin1String("--cli-batch-stdin")) {
            const QString prog = arguments.isEmpty() ? QStringLiteral("Compare") : arguments.first();
            return runBatchStdinWorker(prog, output);
        }
    }
    return runSingleInvocation(arguments, output, errorOutput);
}

namespace {

int runSingleInvocation(const QStringList& arguments, QTextStream* output, QTextStream* errorOutput)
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
    parser.setApplicationDescription(i18n::tr("Compare 对比大师命令行模式"));
    parser.addPositionalArgument(i18n::tr("路径"),
                                 i18n::tr("比较模式：左侧、右侧；文本合并：基准、左侧、右侧。"),
                                 i18n::tr("[路径...]"));
    const QCommandLineOption binaryOption(QStringLiteral("binary-compare"),
                                          i18n::tr("执行二进制比较。"));
    const QCommandLineOption textOption(QStringLiteral("text-compare"),
                                        i18n::tr("执行文本比较。"));
    const QCommandLineOption textMergeOption(QStringLiteral("text-merge"),
                                              i18n::tr("执行三方文本合并。"));
    const QCommandLineOption tableOption(QStringLiteral("table-compare"),
                                          i18n::tr("执行 CSV/TSV、JSONL、HTML 表格、XLSX/XLSM/XLS/ODS 工作簿或 SQLite 数据库比较。"));
    const QCommandLineOption executableOption(QStringLiteral("executable-compare"),
                                              i18n::tr("比较 Windows EXE/DLL 版本信息。"));
    const QCommandLineOption mediaOption(QStringLiteral("media-compare"),
                                         i18n::tr("比较音视频媒体标签（MP3/FLAC/WAV/Ogg/Opus/MP4/M4A/WMA/AIFF/APE 等）。"));
    const QCommandLineOption registryOption(QStringLiteral("registry-compare"),
                                             i18n::tr("比较两个 .reg 注册表导出文件。"));
    const QCommandLineOption folderOption(QStringLiteral("folder-compare"),
                                          i18n::tr("递归比较两个文件夹。"));
    const QCommandLineOption imageOption(QStringLiteral("image-compare"),
                                         i18n::tr("逐像素比较两个图像。"));
    const QCommandLineOption archiveOption(QStringLiteral("archive-compare"),
                                           i18n::tr("比较两个压缩包目录（ZIP/TAR/GZ/BZ2/XZ/7z/RAR）。"));
    const QCommandLineOption autoOption(QStringLiteral("auto-compare"),
                                        i18n::tr("按路径与文件格式自动选择比较模式。"));
    const QCommandLineOption batchStdinOption(
        QStringLiteral("cli-batch-stdin"),
        i18n::tr("启动常驻 JSONL 高速批处理管道（逐行读取 JSON 参数数组或 {\"id\",\"args\":[...]} 并输出单行 JSON 结果，EOF 退出）。"));
    const QCommandLineOption helpOption(
        QStringList{QStringLiteral("h"), QStringLiteral("help"), QStringLiteral("cli-help")},
        i18n::tr("显示命令行帮助（同时支持 /?）。"));
    const QCommandLineOption versionOption(
        QStringList{QStringLiteral("v"), QStringLiteral("version"), QStringLiteral("cli-version")},
        i18n::tr("显示软件版本。"));
    const QCommandLineOption startAOption(QStringLiteral("start-a"),
                                          i18n::tr("A 的起始偏移，支持十进制或 0x。"), i18n::tr("偏移"), QStringLiteral("0"));
    const QCommandLineOption startBOption(QStringLiteral("start-b"),
                                          i18n::tr("B 的起始偏移，支持十进制或 0x。"), i18n::tr("偏移"), QStringLiteral("0"));
    const QCommandLineOption lengthOption(QStringLiteral("length"),
                                          i18n::tr("比较长度；0 表示到较短剩余范围末尾。"), i18n::tr("字节"), QStringLiteral("0"));
    const QCommandLineOption bufferOption(QStringLiteral("buffer-mib"),
                                          i18n::tr("每侧读取缓冲区 MiB，范围 1..512。"), i18n::tr("MiB"), QStringLiteral("64"));
    const QCommandLineOption maxOption(QStringLiteral("max-differences"),
                                       i18n::tr("最多保留的差异段数，范围 1..1000000。"), i18n::tr("数量"), QStringLiteral("2000"));
    const QCommandLineOption allOption(QStringLiteral("all-differences"),
                                       i18n::tr("保留全部差异段并完整扫描。"));
    const QCommandLineOption continueOption(QStringLiteral("continue-after-limit"),
                                            i18n::tr("达到保留上限后继续扫描剩余范围。"));
    const QCommandLineOption reportOption(QStringLiteral("report"),
                                          i18n::tr("写入 UTF-8 BOM CSV 或 HTML 报告。"), i18n::tr("路径"));
    const QCommandLineOption progressOption(QStringLiteral("progress"),
                                            i18n::tr("向标准错误输出比较进度。"));
    const QCommandLineOption ignoreWhitespaceOption(QStringLiteral("ignore-whitespace"),
                                                     i18n::tr("文本比较时忽略空白差异。"));
    const QCommandLineOption ignoreLeadWsOption(QStringLiteral("ignore-lead-ws"),
                                                i18n::tr("文本比较时忽略行首空白。"));
    const QCommandLineOption ignoreInnerWsOption(QStringLiteral("ignore-inner-ws"),
                                                 i18n::tr("文本比较时忽略行中空白变化。"));
    const QCommandLineOption ignoreTrailWsOption(QStringLiteral("ignore-trail-ws"),
                                                 i18n::tr("文本比较时忽略行尾空白。"));
    const QCommandLineOption ignoreCaseOption(QStringLiteral("ignore-case"),
                                               i18n::tr("文本比较时忽略大小写。"));
    const QCommandLineOption compareEolOption(QStringLiteral("compare-eol"),
                                              i18n::tr("文本比较时区分行尾换行符（CRLF/LF/CR）。"));
    const QCommandLineOption ignoreCommentsOption(QStringLiteral("ignore-comments"),
                                                  i18n::tr("文本比较时忽略常见语言注释。"));
    const QCommandLineOption ignoreRegexOption(QStringLiteral("ignore-regex"),
                                               i18n::tr("文本比较时按正则表达式标记不重要内容（可重复）。"),
                                               i18n::tr("正则"));
    const QCommandLineOption showMinorOption(QStringLiteral("show-minor"),
                                             i18n::tr("在文本比较结果中保留并标记不重要差异。"));
    const QCommandLineOption alignOption(QStringLiteral("align"),
                                         i18n::tr("文本对齐模式：standard（标准对齐）、myers（最小改动对齐）、patience（结构块对齐）、unaligned（不对齐）或 unsorted（忽略行序对齐）。"),
                                         i18n::tr("模式"), QStringLiteral("standard"));
    const QCommandLineOption structuredOption(QStringLiteral("structured"),
                                              i18n::tr("文本比较结构化预处理或 --text-merge 树级三方结构化语义合并：none、auto、json、yaml、toml、xml 或 ini。"),
                                              i18n::tr("格式"), QStringLiteral("none"));
    const QCommandLineOption skewOption(QStringLiteral("skew-tolerance"),
                                        i18n::tr("文本对齐歪斜容差行数，范围 1..100000。"),
                                        i18n::tr("行数"), QStringLiteral("2000"));
    const QCommandLineOption neverAlignOption(QStringLiteral("never-align-diffs"),
                                              i18n::tr("文本比较时绝不将不同行对齐为修改行。"));
    const QCommandLineOption noClosenessOption(QStringLiteral("no-closeness"),
                                               i18n::tr("文本标准对齐时关闭差异块内接近匹配。"));
    const QCommandLineOption lookaheadOption(QStringLiteral("lookahead-lines"),
                                              i18n::tr("文本重同步前瞻记录数，范围 1..1024。"),
                                              i18n::tr("数量"), QStringLiteral("32"));
    const QCommandLineOption segmentOption(QStringLiteral("segment-kib"),
                                            i18n::tr("单个文本片段上限 KiB，范围 1..65536。"),
                                            i18n::tr("KiB"), QStringLiteral("256"));
    const QCommandLineOption mergeOutputOption(QStringLiteral("merge-output"),
                                                i18n::tr("写入三方文本合并结果。"), i18n::tr("路径"));
    const QCommandLineOption mergeInputOption(QStringLiteral("merge-input-mib"),
                                               i18n::tr("三个合并输入的总内存上限 MiB，范围 1..512。"),
                                               i18n::tr("MiB"), QStringLiteral("64"));
    const QCommandLineOption mergeOutputLimitOption(QStringLiteral("merge-output-mib"),
                                                     i18n::tr("合并结果内存上限 MiB，范围 1..1024。"),
                                                     i18n::tr("MiB"), QStringLiteral("256"));
    const QCommandLineOption mergeLinesOption(QStringLiteral("merge-max-lines"),
                                               i18n::tr("每个合并输入的最大行数，范围 1..5000000。"),
                                               i18n::tr("数量"), QStringLiteral("1000000"));
    const QCommandLineOption delimiterOption(QStringLiteral("delimiter"),
                                              i18n::tr("表格分隔符：comma、tab、semicolon 或 pipe。"),
                                              i18n::tr("名称"), QStringLiteral("comma"));
    const QCommandLineOption noHeaderOption(QStringLiteral("no-header"),
                                             i18n::tr("表格首行不是表头。"));
    const QCommandLineOption keyColumnOption(QStringLiteral("key-column"),
                                              i18n::tr("表格关键列编号，可重复。"), i18n::tr("列"));
    const QCommandLineOption ignoredColumnOption(QStringLiteral("ignore-column"),
                                                  i18n::tr("表格忽略列编号，可重复。"), i18n::tr("列"));
    const QCommandLineOption unimportantColumnOption(QStringLiteral("unimportant-column"),
                                                     i18n::tr("表格不重要列编号，可重复（仅该列差异记为次要差异）。"), i18n::tr("列"));
    const QCommandLineOption alignUnsortedRowsOption(QStringLiteral("align-unsorted-rows"),
                                                     i18n::tr("表格无主键列时启用无序相似行对齐。"));
    const QCommandLineOption alignHeaderOption(QStringLiteral("align-columns-by-header"),
                                                i18n::tr("按唯一表头名称对齐左右列。"));
    const QCommandLineOption numericToleranceOption(QStringLiteral("numeric-tolerance"),
                                                     i18n::tr("表格数字绝对容差。"), i18n::tr("数值"), QStringLiteral("0"));
    const QCommandLineOption dateTimeToleranceOption(QStringLiteral("datetime-tolerance-seconds"),
                                                      i18n::tr("表格日期时间容差秒。"), i18n::tr("秒"), QStringLiteral("0"));
    const QCommandLineOption sortByKeyOption(QStringLiteral("sort-by-key"),
                                              i18n::tr("按复合关键列排序后再比较。"));
    const QCommandLineOption sortMemoryOption(QStringLiteral("sort-memory-mib"),
                                               i18n::tr("外部排序内存 MiB，范围 1..512。"), i18n::tr("MiB"), QStringLiteral("64"));
    const QCommandLineOption sortTempOption(QStringLiteral("sort-temp"),
                                             i18n::tr("外部排序临时目录。"), i18n::tr("路径"));
    const QCommandLineOption xlsxSheetOption(QStringLiteral("xlsx-sheet"),
                                              i18n::tr("工作簿工作表名称（或左侧工作表名称）；留空时优先同名或首表。"),
                                             i18n::tr("名称"));
    const QCommandLineOption xlsxRightSheetOption(QStringLiteral("xlsx-right-sheet"),
                                                   i18n::tr("右侧工作簿工作表名称，支持与左侧异名工作表比对。"),
                                                  i18n::tr("名称"));
    const QCommandLineOption xlsxMergeModeOption(QStringLiteral("xlsx-merge-mode"),
                                                 i18n::tr("合并单元格模式：top-left（仅左上角，默认）或 expand（展开填充）。"),
                                                 i18n::tr("模式"), QStringLiteral("top-left"));
    const QCommandLineOption xlsxFormulaModeOption(QStringLiteral("xlsx-formula-mode"),
                                                    i18n::tr("工作簿公式比较模式：value（缓存值，默认）或 formula（公式文本）。"),
                                                   i18n::tr("模式"), QStringLiteral("value"));
    const QCommandLineOption htmlTableOption(QStringLiteral("html-table"),
                                             i18n::tr("HTML 表格序号（从 0 开始，默认 0）。"),
                                             i18n::tr("序号"), QStringLiteral("0"));
    const QCommandLineOption tableLookaheadOption(QStringLiteral("table-lookahead"),
                                                   i18n::tr("表格关键列重同步窗口，范围 1..1024。"),
                                                   i18n::tr("数量"), QStringLiteral("16"));
    const QCommandLineOption recordSizeOption(QStringLiteral("record-mib"),
                                               i18n::tr("单条表格记录上限 MiB，范围 1..64。"),
                                               i18n::tr("MiB"), QStringLiteral("1"));
    const QCommandLineOption sizeOnlyOption(QStringLiteral("size-only"),
                                            i18n::tr("文件夹模式仅按大小比较共同文件。"));
    const QCommandLineOption compareRulesOption(
        QStringLiteral("compare-rules"),
        i18n::tr("文件夹模式按统一内容管线执行规则比对（支持文档抽取、结构化归一化、源码词法与外部转换器）。"));
    const QCommandLineOption noRulesStructuredOption(
        QStringLiteral("no-rules-structured"),
        i18n::tr("文件夹规则比对时关闭 JSON/YAML/TOML/XML/INI 结构化归一化。"));
    const QCommandLineOption folderBlockOption(QStringLiteral("folder-block-mib"),
                                               i18n::tr("文件夹内容比较块 MiB，范围 1..512。"),
                                               i18n::tr("MiB"), QStringLiteral("8"));
    const QCommandLineOption compareModifiedTimeOption(
        QStringLiteral("compare-modified-time"),
        i18n::tr("文件夹比较时同时比较修改时间。"));
    const QCommandLineOption modifiedTimeToleranceOption(
        QStringLiteral("modified-time-tolerance-seconds"),
        i18n::tr("文件夹修改时间容差秒，范围 0..315360000；仅在启用修改时间比较时生效。"),
        i18n::tr("秒"), QStringLiteral("0"));
    const QCommandLineOption includeOption(QStringLiteral("include"),
                                           i18n::tr("文件夹包含通配模式，可重复。"), i18n::tr("模式"));
    const QCommandLineOption excludeOption(QStringLiteral("exclude"),
                                           i18n::tr("文件夹排除通配模式，可重复。"), i18n::tr("模式"));
    const QCommandLineOption compareVersionsOption(QStringLiteral("compare-versions"),
                                                   i18n::tr("文件夹比较时比较 PE（EXE/DLL）文件版本号。"));
    const QCommandLineOption compareAttributesOption(QStringLiteral("compare-attributes"),
                                                     i18n::tr("文件夹比较时比较 NTFS 文件属性（R/H/S/A）。"));
    const QCommandLineOption compareSymlinksOption(QStringLiteral("compare-symlinks"),
                                                   i18n::tr("文件夹比较时按链接目标路径比较符号链接/目录联接。"));
    const QCommandLineOption minSizeOption(QStringLiteral("min-size"),
                                           i18n::tr("文件夹过滤最小文件字节数。"), i18n::tr("字节"));
    const QCommandLineOption maxSizeOption(QStringLiteral("max-size"),
                                           i18n::tr("文件夹过滤最大文件字节数。"), i18n::tr("字节"));
    const QCommandLineOption minModifiedOption(QStringLiteral("min-modified"),
                                               i18n::tr("文件夹过滤最早修改时间（ISO 8601 或 Unix 毫秒时间戳）。"), i18n::tr("时间"));
    const QCommandLineOption maxModifiedOption(QStringLiteral("max-modified"),
                                               i18n::tr("文件夹过滤最晚修改时间（ISO 8601 或 Unix 毫秒时间戳）。"), i18n::tr("时间"));
    const QCommandLineOption includeAttributesOption(QStringLiteral("include-attributes"),
                                                     i18n::tr("文件夹过滤必须包含的 NTFS 属性（R/H/S/A 组合）。"), i18n::tr("属性"));
    const QCommandLineOption excludeAttributesOption(QStringLiteral("exclude-attributes"),
                                                     i18n::tr("文件夹过滤必须排除的 NTFS 属性（R/H/S/A 组合）。"), i18n::tr("属性"));
    const QCommandLineOption imageToleranceOption(QStringLiteral("image-tolerance"),
                                                  i18n::tr("图像通道容差，范围 0..255。"),
                                                  i18n::tr("数值"), QStringLiteral("0"));
    const QCommandLineOption ignoreAlphaOption(QStringLiteral("ignore-alpha"),
                                               i18n::tr("图像比较时忽略 Alpha 通道。"));
    const QCommandLineOption imageChannelOption(QStringLiteral("image-channel"),
                                                i18n::tr("图像差异计算通道：rgba（默认）、r、g、b 或 a。"),
                                                i18n::tr("通道"), QStringLiteral("rgba"));
    const QCommandLineOption imagePerceptualOption(QStringLiteral("image-perceptual"),
                                                   i18n::tr("图像比较启用感知色差容差与抗锯齿降噪。"));
    const QCommandLineOption differenceImageOption(QStringLiteral("difference-image"),
                                                   i18n::tr("保存 PNG 差异图。"), i18n::tr("路径"));
    const QCommandLineOption archiveTimestampOption(
        QStringLiteral("compare-archive-timestamps"),
        i18n::tr("压缩包条目比较时包含 DOS 时间戳。"));
    const QCommandLineOption archivePasswordOption(
        QStringLiteral("archive-password"),
        i18n::tr("加密 ZIP 归档通用口令（同时用于左右两侧，绝不回显输出）。"), i18n::tr("口令"));
    const QCommandLineOption archiveLeftPasswordOption(
        QStringLiteral("archive-left-password"),
        i18n::tr("左侧加密 ZIP 归档口令（优先于 --archive-password）。"), i18n::tr("口令"));
    const QCommandLineOption archiveRightPasswordOption(
        QStringLiteral("archive-right-password"),
        i18n::tr("右侧加密 ZIP 归档口令（优先于 --archive-password）。"), i18n::tr("口令"));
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
    parser.addOption(batchStdinOption);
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
    parser.addOption(structuredOption);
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
    parser.addOption(unimportantColumnOption);
    parser.addOption(alignUnsortedRowsOption);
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
    parser.addOption(compareRulesOption);
    parser.addOption(noRulesStructuredOption);
    parser.addOption(folderBlockOption);
    parser.addOption(compareModifiedTimeOption);
    parser.addOption(modifiedTimeToleranceOption);
    parser.addOption(includeOption);
    parser.addOption(excludeOption);
    parser.addOption(compareVersionsOption);
    parser.addOption(compareAttributesOption);
    parser.addOption(compareSymlinksOption);
    parser.addOption(minSizeOption);
    parser.addOption(maxSizeOption);
    parser.addOption(minModifiedOption);
    parser.addOption(maxModifiedOption);
    parser.addOption(includeAttributesOption);
    parser.addOption(excludeAttributesOption);
    parser.addOption(imageToleranceOption);
    parser.addOption(ignoreAlphaOption);
    parser.addOption(imageChannelOption);
    parser.addOption(imagePerceptualOption);
    parser.addOption(differenceImageOption);
    parser.addOption(archiveTimestampOption);
    parser.addOption(archivePasswordOption);
    parser.addOption(archiveLeftPasswordOption);
    parser.addOption(archiveRightPasswordOption);
    cliautomation::registerOptions(&parser);
    QStringList normalizedArgs;
    normalizedArgs.reserve(arguments.size());
    bool afterDoubleDash = false;
    for (int i = 0; i < arguments.size(); ++i) {
        const QString& arg = arguments.at(i);
        if (i == 0 || afterDoubleDash) {
            normalizedArgs.append(arg);
            continue;
        }
        if (arg == QLatin1String("--")) {
            afterDoubleDash = true;
            normalizedArgs.append(arg);
        } else if (arg == QLatin1String("/?") || arg == QLatin1String("-?")) {
            normalizedArgs.append(QStringLiteral("--help"));
        } else {
            normalizedArgs.append(arg);
        }
    }
    if (!parser.parse(normalizedArgs)) {
        return invocationError(parser.errorText(), output, errorOutput);
    }
    if (parser.isSet(helpOption)) {
        *output << parser.helpText() << '\n';
        *output << i18n::tr("图形界面与终端协同开关（配合 Compare.com）：\n"
            "  Compare <左路径> <右路径>                 直接打开图形对比界面并立即释放终端。\n"
            "  Compare --wait <左路径> <右路径>          打开独立窗口并阻塞等待窗口关闭后返回退出码。\n"
            "  Compare --merge <左> <右> <基准> <输出>   打开三方合并窗口并阻塞等待（适合 git mergetool）。\n"
            "\n批处理高速管道协议（--cli-batch-stdin）：\n"
            "  输入（stdin，UTF-8 JSONL，单行 <= 1 MiB，空行忽略）：\n"
            "    1) 数组格式：[\"--text-compare\", \"left.txt\", \"right.txt\"]\n"
            "    2) 对象格式：{\"id\": \"job-1\", \"args\": [\"--auto-compare\", \"a\", \"b\"]}\n"
            "  输出（stdout，逐行紧凑 JSON）：\n"
            "    {\"exitCode\": 0|1|2, \"stdout\": \"...\", \"stderr\": \"...\"[, \"id\": ...]}\n"
            "  约定：0=相同/成功，1=发现差异或合并冲突，2=参数/运行错误，3=用户取消；禁止嵌套 --cli-batch-stdin；stdin 关闭后返回 0。\n");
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
        return invocationError(i18n::tr("必须且只能选择一种比较模式。"),
                               output, errorOutput);
    }
    const QStringList positional = parser.positionalArguments();
    const bool needsThree = textMergeMode || folderMergeMode;
    if ((needsThree && positional.size() != 3)
        || (!needsThree && positional.size() != 2)) {
        return invocationError(folderMergeMode
                                   ? i18n::tr("文件夹三方合并需要左侧、右侧和基准三个目录路径。")
                                   : (textMergeMode
                                          ? i18n::tr("文本合并命令需要基准、左侧和右侧三个文件路径。")
                                          : i18n::tr("比较命令需要左右两个文件路径。")),
                               output, errorOutput);
    }
    if (autoMode) {
        const QString routed = workflowrouter::routePaths(positional.at(0), positional.at(1));
        if (routed == QLatin1String(workflowid::kFolder)) {
            folderMode = true;
        } else if (routed == QLatin1String(workflowid::kTable)) {
            tableMode = true;
        } else if (routed == QLatin1String(workflowid::kImage)) {
            imageMode = true;
        } else if (routed == QLatin1String(workflowid::kArchive)) {
            archiveMode = true;
        } else if (routed == QLatin1String(workflowid::kExecutable)) {
            executableMode = true;
        } else if (routed == QLatin1String(workflowid::kMedia)) {
            mediaMode = true;
        } else if (routed == QLatin1String(workflowid::kRegistry)) {
            registryMode = true;
        } else if (routed == QLatin1String(workflowid::kText)) {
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

} // namespace

} // namespace commandline

