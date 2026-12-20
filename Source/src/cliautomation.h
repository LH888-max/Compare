#ifndef BFC_CLIAUTOMATION_H
#define BFC_CLIAUTOMATION_H

#include "foldercomparer.h"
#include "foldermerge.h"
#include "foldersync.h"

#include <QCommandLineParser>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <QVector>

namespace cliautomation {

enum class MachineReportFormat {
    Auto,
    Json,
    Xml,
    JUnit,
    Sarif
};

struct ReportItem {
    QString path;
    QString status;
    QString severity; // "none", "note", "warning", "error"
    QString detail;
    QString action;
};

struct StructuredReport {
    QString mode;
    QString status;
    QString leftTarget;
    QString rightTarget;
    QString baseTarget;
    QVector<QPair<QString, QString>> summary;
    QVector<ReportItem> items;
};

void registerOptions(QCommandLineParser* parser);

bool parseReportFormat(const QString& text, MachineReportFormat* out, QString* error = nullptr);
MachineReportFormat resolveReportFormat(const QString& path, MachineReportFormat explicitFormat);
bool isMachineReportPathOrFormat(const QString& path, const QString& formatText);

bool writeStructuredReport(const QString& path,
                           MachineReportFormat format,
                           const StructuredReport& report,
                           QString* error);

StructuredReport buildFolderCompareReport(const QString& leftRoot,
                                          const QString& rightRoot,
                                          const foldercompare::FolderCompareResult& result,
                                          bool onlyDiffs = false);

StructuredReport buildFolderSyncReport(const QString& leftRoot,
                                       const QString& rightRoot,
                                       const QString& modeName,
                                       bool dryRun,
                                       const foldersync::OperationPlan& opPlan,
                                       bool executed);

StructuredReport buildFolderMergeReport(const QString& leftRoot,
                                        const QString& rightRoot,
                                        const QString& baseRoot,
                                        const QString& outputRoot,
                                        bool dryRun,
                                        const foldermerge::MergeResult& result,
                                        const foldermerge::MergePlan& plan);

bool parseSyncMode(const QString& text, foldersync::SyncMode* out, QString* error = nullptr);

int runFolderSyncCommand(const QCommandLineParser& parser,
                         const QStringList& positional,
                         QTextStream* output,
                         QTextStream* errorOutput);

int runFolderMergeCommand(const QCommandLineParser& parser,
                          const QStringList& positional,
                          QTextStream* output,
                          QTextStream* errorOutput);

} // namespace cliautomation

#endif // BFC_CLIAUTOMATION_H
