#include "commandline_internal.h"

#include "archivecomparer.h"
#include "archivereport.h"
#include "consolecancel.h"
#include "executablereport.h"
#include "mediareport.h"
#include "registryreport.h"
#include "i18n.h"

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
                        *errorOutput << i18n::tr("progress files=%1 total=%2\n")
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
                    rows.append(QStringList{i18n::tr("不同"), f.field, f.leftValue, f.rightValue});
                }
                saved = saveCliHtmlReport(
                    reportPath, i18n::tr("PE / 版本比较报告"),
                    {{i18n::tr("左侧文件"), positional.at(0)}, {i18n::tr("右侧文件"), positional.at(1)}},
                    {i18n::tr("状态"), i18n::tr("字段"), i18n::tr("左侧值"), i18n::tr("右侧值")},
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
                    *errorOutput << i18n::tr("progress files=%1 total=%2 metadataBytes=%3\n")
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
                    rows.append(QStringList{i18n::tr("不同"), f.field, f.leftValue, f.rightValue});
                }
                saved = saveCliHtmlReport(
                    reportPath, i18n::tr("媒体标签比较报告"),
                    {{i18n::tr("左侧文件"), positional.at(0)}, {i18n::tr("右侧文件"), positional.at(1)}},
                    {i18n::tr("状态"), i18n::tr("标签"), i18n::tr("左侧值"), i18n::tr("右侧值")},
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
    if (!parseUnsigned(parser.value(QStringLiteral("sort-memory-mib")), i18n::tr("--sort-memory-mib"),
                       &value, &parseError)
        || value < 1 || value > 512) {
        return invocationError(parseError.isEmpty()
                                   ? i18n::tr("--sort-memory-mib 必须在 1 到 512 之间。")
                                   : parseError,
                               output, errorOutput);
    }
    registryOptions.sortMemoryBytes = static_cast<qint64>(value * 1024ull * 1024ull);
    registryOptions.sortTemporaryDirectory = parser.value(QStringLiteral("sort-temp"));
    if (!parseUnsigned(parser.value(QStringLiteral("max-differences")), i18n::tr("--max-differences"),
                       &value, &parseError)
        || value < 1 || value > 1000000) {
        return invocationError(parseError.isEmpty()
                                   ? i18n::tr("--max-differences 必须在 1 到 1000000 之间。")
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
                        *errorOutput << i18n::tr("progress phase=%1 bytesA=%2 bytesB=%3 entries=%4 differences=%5\n")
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
                    const QString kind = d.kind == registrycompare::LeftOnly ? i18n::tr("仅左侧")
                        : (d.kind == registrycompare::RightOnly ? i18n::tr("仅右侧") : i18n::tr("已修改"));
                    const QString keyCol = !d.keyPath.isEmpty() ? d.keyPath : d.identity;
                    const QString valNameCol = d.identity.startsWith(QStringLiteral("K:"))
                        ? i18n::tr("（键）")
                        : (d.identity.startsWith(QStringLiteral("D:")) ? i18n::tr("（默认值）") : d.valueName);
                    const QString typeCol = (!d.typeA.isEmpty() && !d.typeB.isEmpty() && d.typeA != d.typeB)
                        ? (d.typeA + QStringLiteral(" → ") + d.typeB)
                        : (!d.typeA.isEmpty() ? d.typeA : d.typeB);
                    rows.append(QStringList{kind, keyCol, valNameCol, typeCol, d.valueA, d.valueB});
                }
                saved = saveCliHtmlReport(
                    reportPath, i18n::tr("注册表导出比较报告"),
                    {{i18n::tr("左侧文件"), positional.at(0)}, {i18n::tr("右侧文件"), positional.at(1)}},
                    {i18n::tr("状态"), i18n::tr("键路径"), i18n::tr("值名"), i18n::tr("类型"), i18n::tr("左侧值"), i18n::tr("右侧值")},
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

int runImageCommand(const QCommandLineParser& parser,
                    const QStringList& positional,
                    QTextStream* output,
                    QTextStream* errorOutput)
{
    if (parser.isSet(QStringLiteral("report"))) {
        return invocationError(
            i18n::tr("图像模式使用 --difference-image 输出 PNG，不接受 --report。"),
            output, errorOutput);
    }
    imagecompare::ImageCompareOptions imageOptions;
    QString imageParseError;
    quint64 imageValue = 0;
    if (!parseUnsigned(parser.value(QStringLiteral("image-tolerance")), i18n::tr("--image-tolerance"),
                       &imageValue, &imageParseError)
        || imageValue > 255) {
        return invocationError(imageParseError.isEmpty()
                                   ? i18n::tr("--image-tolerance 必须在 0 到 255 之间。")
                                   : imageParseError,
                               output, errorOutput);
    }
    imageOptions.channelTolerance = static_cast<int>(imageValue);
    imageOptions.includeAlpha = !parser.isSet(QStringLiteral("ignore-alpha"));
    imageOptions.createDifferenceImage = parser.isSet(QStringLiteral("difference-image"));
    imageOptions.perceptualTolerance = parser.isSet(QStringLiteral("image-perceptual"));

    const QString channelRaw = parser.value(QStringLiteral("image-channel")).trimmed().toLower();
    if (channelRaw == QLatin1String("rgba") || channelRaw == QLatin1String("all")) {
        imageOptions.channelMask = imagecompare::ChannelMask::AllRgba;
    } else if (channelRaw == QLatin1String("r") || channelRaw == QLatin1String("red")) {
        imageOptions.channelMask = imagecompare::ChannelMask::Red;
    } else if (channelRaw == QLatin1String("g") || channelRaw == QLatin1String("green")) {
        imageOptions.channelMask = imagecompare::ChannelMask::Green;
    } else if (channelRaw == QLatin1String("b") || channelRaw == QLatin1String("blue")) {
        imageOptions.channelMask = imagecompare::ChannelMask::Blue;
    } else if (channelRaw == QLatin1String("a") || channelRaw == QLatin1String("alpha")) {
        imageOptions.channelMask = imagecompare::ChannelMask::Alpha;
    } else {
        return invocationError(i18n::tr("--image-channel 仅支持 rgba、r、g、b 或 a。"),
                               output, errorOutput);
    }

    imagecompare::ImageCompareResult imageResult;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showImageProgress = parser.isSet(QStringLiteral("progress"));
        imageResult = imagecompare::compareImages(
            positional.at(0), positional.at(1), imageOptions,
            []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
            [showImageProgress, errorOutput](const imagecompare::ImageProgress& progress) {
                if (showImageProgress) {
                    *errorOutput << i18n::tr("progress rows=%1 total=%2\n")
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
        return invocationError(i18n::tr("压缩包模式通过 JSON 输出条目，不接受 --report。"), output, errorOutput);
    }
    int maxEntries = parser.isSet(QStringLiteral("all-differences")) ? 0 : 2000;
    if (maxEntries > 0 && parser.isSet(QStringLiteral("max-differences"))) {
        quint64 val = 0; QString err;
        if (!parseUnsigned(parser.value(QStringLiteral("max-differences")), i18n::tr("--max-differences"), &val, &err) || val < 1 || val > 1000000) {
            return invocationError(err.isEmpty() ? i18n::tr("--max-differences 必须在 1 到 1000000 之间。") : err, output, errorOutput);
        }
        maxEntries = static_cast<int>(val);
    }
    archivecompare::ArchiveCompareOptions archiveOptions;
    archiveOptions.compareTimestamps = parser.isSet(QStringLiteral("compare-archive-timestamps"));
    const QString sharedPassphrase = parser.value(QStringLiteral("archive-password"));
    archiveOptions.leftPassphrase = parser.isSet(QStringLiteral("archive-left-password"))
        ? parser.value(QStringLiteral("archive-left-password"))
        : sharedPassphrase;
    archiveOptions.rightPassphrase = parser.isSet(QStringLiteral("archive-right-password"))
        ? parser.value(QStringLiteral("archive-right-password"))
        : sharedPassphrase;

    archivecompare::ArchiveCompareResult archiveResult;
    {
        consolecancel::ScopedCancelGuard cancelGuard;
        const bool showArchiveProgress = parser.isSet(QStringLiteral("progress"));
        archiveResult = archivecompare::compareArchives(
            positional.at(0), positional.at(1), archiveOptions,
            []() { return consolecancel::ScopedCancelGuard::isCanceled(); },
            [showArchiveProgress, errorOutput](const archivecompare::ArchiveProgress& progress) {
                if (showArchiveProgress) {
                    *errorOutput << i18n::tr("progress phase=%1 entries=%2 total=%3\n")
                                        .arg(progress.phase).arg(progress.entriesProcessed).arg(progress.entriesTotal);
                    errorOutput->flush();
                }
            });
    }
    writeJson(output, archivecompare::archiveResultJson(archiveResult, maxEntries));
    if (archiveResult.canceled) return CanceledExit;
    if (!archiveResult.ok) return ErrorExit;
    return archivecompare::archiveResultEqual(archiveResult) ? EqualExit : DifferentExit;
}

} // namespace detail
} // namespace commandline
