#ifndef BFC_COMMANDLINE_INTERNAL_H
#define BFC_COMMANDLINE_INTERNAL_H

#include "commandline.h"

#include "executablecomparer.h"
#include "filecomparer.h"
#include "foldercomparer.h"
#include "imagecomparer.h"
#include "mediacomparer.h"
#include "registrycomparer.h"
#include "structured_merge.h"
#include "tablecomparer.h"
#include "textcomparer.h"
#include "textmerger.h"

#include <QCommandLineParser>
#include <QFileInfo>
#include <QImage>
#include <QJsonObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <QVector>

namespace commandline {
namespace detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

bool checkOutput(const QFileInfo& destination, const QStringList& inputs, QString* error);
bool parseUnsigned(const QString& value,
                   const QString& name,
                   quint64* parsed,
                   QString* error);
bool isHtmlReportPath(const QString& path);
bool saveCliHtmlReport(const QString& path,
                       const QString& title,
                       const QVector<QPair<QString, QString>>& summary,
                       const QStringList& headers,
                       const QVector<QStringList>& rows,
                       QString* error);
bool saveReport(const QString& path,
                const QString& leftPath,
                const QString& rightPath,
                const bincompare::CompareOptions& options,
                const bincompare::CompareResult& result,
                QString* error);
QJsonObject resultJson(const bincompare::CompareResult& result);
QJsonObject textResultJson(const textcompare::TextCompareResult& result);
QJsonObject textMergeResultJson(const textmerge::TextMergeResult& result,
                                const QString& outputPath);
QJsonObject structuredMergeResultJson(const semantic::StructuredMergeResult& result,
                                      const QString& outputPath);
QJsonObject tableResultJson(const tablecompare::TableCompareResult& result);
QJsonObject executableResultJson(const executablecompare::ExecutableCompareResult& result);
QJsonObject mediaResultJson(const mediacompare::MediaCompareResult& result);
QJsonObject registryResultJson(const registrycompare::RegistryCompareResult& result);
bool folderResultEqual(const foldercompare::FolderCompareResult& result);
QJsonObject folderResultJson(const foldercompare::FolderCompareResult& result);
void writeFolderResultJson(QTextStream* output, const foldercompare::FolderCompareResult& result);
QJsonObject imageResultJson(const imagecompare::ImageCompareResult& result);
bool saveDifferenceImage(const QString& path, const QImage& image, QString* error);
void writeJson(QTextStream* output, const QJsonObject& value);
int invocationError(const QString& message, QTextStream* output, QTextStream* errorOutput);

int runTextMergeCommand(const QCommandLineParser& parser,
                        const QStringList& positional,
                        QTextStream* output,
                        QTextStream* errorOutput);
int runTextCommand(const QCommandLineParser& parser,
                   const QStringList& positional,
                   QTextStream* output,
                   QTextStream* errorOutput);
int runTableCommand(const QCommandLineParser& parser,
                    const QStringList& positional,
                    QTextStream* output,
                    QTextStream* errorOutput);
int runExecutableCommand(const QCommandLineParser& parser,
                         const QStringList& positional,
                         QTextStream* output,
                         QTextStream* errorOutput);
int runMediaCommand(const QCommandLineParser& parser,
                    const QStringList& positional,
                    QTextStream* output,
                    QTextStream* errorOutput);
int runRegistryCommand(const QCommandLineParser& parser,
                       const QStringList& positional,
                       QTextStream* output,
                       QTextStream* errorOutput);
int runFolderCommand(const QCommandLineParser& parser,
                     const QStringList& positional,
                     QTextStream* output,
                     QTextStream* errorOutput);
int runImageCommand(const QCommandLineParser& parser,
                    const QStringList& positional,
                    QTextStream* output,
                    QTextStream* errorOutput);
int runArchiveCommand(const QCommandLineParser& parser,
                      const QStringList& positional,
                      QTextStream* output,
                      QTextStream* errorOutput);
int runBinaryCommand(const QCommandLineParser& parser,
                     const QStringList& positional,
                     QTextStream* output,
                     QTextStream* errorOutput);

} // namespace detail
} // namespace commandline

namespace cli_v63 {

void registerOptions(QCommandLineParser* parser);

bool hasPatchOption(const QCommandLineParser& parser);
QString patchPath(const QCommandLineParser& parser);
bool includeFileDiffs(const QCommandLineParser& parser);

bool saveTextPatch(const QString& outPath,
                   const QString& leftPath,
                   const QString& rightPath,
                   QString* error);

bool saveFolderPatch(const QString& outPath,
                     const QVector<foldercompare::FolderEntry>& entries,
                     QString* error);

bool saveBinaryPatch(const QString& outPath,
                     const QString& leftPath,
                     const QString& rightPath,
                     QString* error);

bool maybeSaveTextPatch(const QCommandLineParser& parser,
                        const QStringList& positional,
                        QString* error);

bool maybeSaveFolderPatch(const QCommandLineParser& parser,
                          const QVector<foldercompare::FolderEntry>& entries,
                          QString* error);

bool maybeSaveBinaryPatch(const QCommandLineParser& parser,
                          const QStringList& positional,
                          QString* error);

bool saveFolderHtmlReport(const QString& reportPath,
                          const QString& leftRoot,
                          const QString& rightRoot,
                          const QVector<foldercompare::FolderEntry>& entries,
                          bool withFileDiffs,
                          QString* error);

} // namespace cli_v63

#endif // BFC_COMMANDLINE_INTERNAL_H
