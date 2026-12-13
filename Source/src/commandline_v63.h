#ifndef COMMANDLINE_V63_H
#define COMMANDLINE_V63_H

#include "foldercomparer.h"

#include <QCommandLineParser>
#include <QString>
#include <QVector>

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

#endif // COMMANDLINE_V63_H
