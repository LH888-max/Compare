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
