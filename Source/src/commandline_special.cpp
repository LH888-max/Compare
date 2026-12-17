#include "commandline_internal.h"
#include "commandline_v63.h"

#include "archivecomparer.h"
#include "archivereport.h"
#include "consolecancel.h"
#include "executablereport.h"
#include "folderreport.h"
#include "mediareport.h"
#include "registryreport.h"

namespace commandline {
namespace detail {

int runExecutableCommand(const QCommandLineParser& parser,
                         const QStringList& positional,
                         QTextStream* output,
                         QTextStream* errorOutput)
{
    executablecompare::ExecutableCompareResult executableResult;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showExecutableProgress = parser.isSet(QStringLiteral("progress"));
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
    if (executableResult.ok && parser.isSet(QStringLiteral("report"))) {
        const QString reportPath = parser.value(QStringLiteral("report"));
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

int runMediaCommand(const QCommandLineParser& parser,
                    const QStringList& positional,
                    QTextStream* output,
                    QTextStream* errorOutput)
{
    mediacompare::MediaCompareResult mediaResult;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showMediaProgress = parser.isSet(QStringLiteral("progress"));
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
    if (mediaResult.ok && parser.isSet(QStringLiteral("report"))) {
        const QString reportPath = parser.value(QStringLiteral("report"));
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

int runRegistryCommand(const QCommandLineParser& parser,
                       const QStringList& positional,
                       QTextStream* output,
                       QTextStream* errorOutput)
{
    registrycompare::RegistryCompareOptions registryOptions;
    QString parseError;
    quint64 value = 0;
    if (!parseUnsigned(parser.value(QStringLiteral("sort-memory-mib")), text("--sort-memory-mib"),
                       &value, &parseError)
        || value < 1 || value > 512) {
        return invocationError(parseError.isEmpty()
                                   ? text("--sort-memory-mib 必须在 1 到 512 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    registryOptions.sortMemoryBytes = static_cast<qint64>(value * 1024ull * 1024ull);
    registryOptions.sortTemporaryDirectory = parser.value(QStringLiteral("sort-temp"));
    if (!parseUnsigned(parser.value(QStringLiteral("max-differences")), text("--max-differences"),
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
        const bool showRegistryProgress = parser.isSet(QStringLiteral("progress"));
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
    if (registryResult.ok && parser.isSet(QStringLiteral("report"))) {
        const QString reportPath = parser.value(QStringLiteral("report"));
        QString reportError;
        bool saved = checkOutput(QFileInfo(reportPath), positional, &reportError);
        if (saved) {
            if (isHtmlReportPath(reportPath)) {
                QVector<QStringList> rows;
                for (const auto& d : registryResult.differences) {
                    const QString kind = d.kind == registrycompare::LeftOnly ? text("仅左侧")
                        : (d.kind == registrycompare::RightOnly ? text("仅右侧") : text("已修改"));
                    const QString keyCol = !d.keyPath.isEmpty() ? d.keyPath : d.identity;
                    const QString valNameCol = d.identity.startsWith(QStringLiteral("K:"))
                        ? text("（键）")
                        : (d.identity.startsWith(QStringLiteral("D:")) ? text("（默认值）") : d.valueName);
                    const QString typeCol = (!d.typeA.isEmpty() && !d.typeB.isEmpty() && d.typeA != d.typeB)
                        ? (d.typeA + QStringLiteral(" → ") + d.typeB)
                        : (!d.typeA.isEmpty() ? d.typeA : d.typeB);
                    rows.append(QStringList{kind, keyCol, valNameCol, typeCol, d.valueA, d.valueB});
                }
                saved = saveCliHtmlReport(
                    reportPath, text("注册表导出比较报告"),
                    {{text("左侧文件"), positional.at(0)}, {text("右侧文件"), positional.at(1)}},
                    {text("状态"), text("键路径"), text("值名"), text("类型"), text("左侧值"), text("右侧值")},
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

int runFolderCommand(const QCommandLineParser& parser,
                     const QStringList& positional,
                     QTextStream* output,
                     QTextStream* errorOutput)
{
    foldercompare::FolderCompareOptions folderOptions;
    folderOptions.compareContent = !parser.isSet(QStringLiteral("size-only"));
    folderOptions.compareModifiedTimes = parser.isSet(QStringLiteral("compare-modified-time"));
    QString folderParseError;
    quint64 folderValue = 0;
    if (!parseUnsigned(parser.value(QStringLiteral("folder-block-mib")), text("--folder-block-mib"),
                       &folderValue, &folderParseError)
        || folderValue < 1 || folderValue > 512) {
        return invocationError(folderParseError.isEmpty()
                                   ? text("--folder-block-mib 必须在 1 到 512 之间。")
                                   : folderParseError,
                               output, errorOutput);
    }
    folderOptions.blockSize = static_cast<qint64>(folderValue * 1024ull * 1024ull);
    if (!parseUnsigned(parser.value(QStringLiteral("modified-time-tolerance-seconds")),
                       text("--modified-time-tolerance-seconds"),
                       &folderValue, &folderParseError)
        || folderValue > 315360000ull) {
        return invocationError(folderParseError.isEmpty()
                                   ? text("--modified-time-tolerance-seconds 必须在 0 到 315360000 之间。")
                                   : folderParseError,
                               output, errorOutput);
    }
    folderOptions.modifiedTimeToleranceSeconds = static_cast<qint64>(folderValue);
    if (parser.isSet(QStringLiteral("include"))) {
        folderOptions.includePatterns = parser.values(QStringLiteral("include"));
    }
    folderOptions.excludePatterns = parser.values(QStringLiteral("exclude"));
    foldercompare::FolderCompareResult folderResult;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showFolderProgress = parser.isSet(QStringLiteral("progress"));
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
        && parser.isSet(QStringLiteral("report"))) {
        QString reportError;
        const QFileInfo report(parser.value(QStringLiteral("report")));
        if (report.exists()) {
            for (const auto& entry : folderResult.entries) {
                if (!checkOutput(report, {entry.leftPath, entry.rightPath}, &reportError)) {
                    return invocationError(reportError, output, errorOutput);
                }
            }
        }
        const QString reportPath = parser.value(QStringLiteral("report"));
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
    if (!folderResult.ok || folderResult.readErrorCount > 0) {
        return ErrorExit;
    }
    return folderResultEqual(folderResult) ? EqualExit : DifferentExit;
}

int runImageCommand(const QCommandLineParser& parser,
                    const QStringList& positional,
                    QTextStream* output,
                    QTextStream* errorOutput)
{
    if (parser.isSet(QStringLiteral("report"))) {
        return invocationError(
            text("图像模式使用 --difference-image 输出 PNG，不接受 --report。"),
            output, errorOutput);
    }
    imagecompare::ImageCompareOptions imageOptions;
    QString imageParseError;
    quint64 imageValue = 0;
    if (!parseUnsigned(parser.value(QStringLiteral("image-tolerance")), text("--image-tolerance"),
                       &imageValue, &imageParseError)
        || imageValue > 255) {
        return invocationError(imageParseError.isEmpty()
                                   ? text("--image-tolerance 必须在 0 到 255 之间。")
                                   : imageParseError,
                               output, errorOutput);
    }
    imageOptions.channelTolerance = static_cast<int>(imageValue);
    imageOptions.includeAlpha = !parser.isSet(QStringLiteral("ignore-alpha"));
    imageOptions.createDifferenceImage = parser.isSet(QStringLiteral("difference-image"));
    imagecompare::ImageCompareResult imageResult;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showImageProgress = parser.isSet(QStringLiteral("progress"));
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
    if (imageResult.ok && parser.isSet(QStringLiteral("difference-image"))) {
        QString saveError;
        if (!checkOutput(QFileInfo(parser.value(QStringLiteral("difference-image"))), positional, &saveError)
            || !saveDifferenceImage(parser.value(QStringLiteral("difference-image")),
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

int runArchiveCommand(const QCommandLineParser& parser,
                      const QStringList& positional,
                      QTextStream* output,
                      QTextStream* errorOutput)
{
    if (parser.isSet(QStringLiteral("report"))) {
        return invocationError(
            text("压缩包模式通过 JSON 输出条目，不接受 --report。"),
            output, errorOutput);
    }
    archivecompare::ArchiveCompareOptions archiveOptions;
    archiveOptions.compareTimestamps = parser.isSet(QStringLiteral("compare-archive-timestamps"));
    archivecompare::ArchiveCompareResult archiveResult;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showArchiveProgress = parser.isSet(QStringLiteral("progress"));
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

int runBinaryCommand(const QCommandLineParser& parser,
                     const QStringList& positional,
                     QTextStream* output,
                     QTextStream* errorOutput)
{
    bincompare::CompareOptions options;
    QString parseError;
    quint64 value = 0;
    if (!parseUnsigned(parser.value(QStringLiteral("start-a")), text("--start-a"), &value, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }
    options.startOffsetA = value;
    if (!parseUnsigned(parser.value(QStringLiteral("start-b")), text("--start-b"), &value, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }
    options.startOffsetB = value;
    if (!parseUnsigned(parser.value(QStringLiteral("length")), text("--length"), &value, &parseError)) {
        return invocationError(parseError, output, errorOutput);
    }
    options.compareLength = value;
    if (!parseUnsigned(parser.value(QStringLiteral("buffer-mib")), text("--buffer-mib"), &value, &parseError)
        || value < 1 || value > 512) {
        return invocationError(parseError.isEmpty()
                                   ? text("--buffer-mib 必须在 1 到 512 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    options.bufferSize = static_cast<std::size_t>(value * 1024ull * 1024ull);
    if (!parseUnsigned(parser.value(QStringLiteral("max-differences")), text("--max-differences"), &value, &parseError)
        || value < 1 || value > 1000000) {
        return invocationError(parseError.isEmpty()
                                   ? text("--max-differences 必须在 1 到 1000000 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    options.maxDifferences = static_cast<std::size_t>(value);
    options.stopAfterMaxDifferences = !parser.isSet(QStringLiteral("continue-after-limit"));
    if (parser.isSet(QStringLiteral("all-differences"))) {
        options.maxDifferences = 0;
        options.stopAfterMaxDifferences = false;
    }

    bincompare::CompareResult result;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showProgress = parser.isSet(QStringLiteral("progress"));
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
    if (result.ok && parser.isSet(QStringLiteral("report"))) {
        QString reportError;
        if (!checkOutput(QFileInfo(parser.value(QStringLiteral("report"))), positional, &reportError)
            || !saveReport(parser.value(QStringLiteral("report")), positional.at(0), positional.at(1),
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

} // namespace detail
} // namespace commandline
