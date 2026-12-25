#ifndef BFC_EXTERNALTOOLCONFIG_H
#define BFC_EXTERNALTOOLCONFIG_H

#include <QString>

namespace externaltoolconfig {

struct GitIntegrationStatus {
    bool gitAvailable = false;
    QString gitVersion;
    QString currentDiffTool;
    QString currentDiffCmd;
    QString currentMergeTool;
    QString currentMergeCmd;
    bool compareConfiguredAsDiff = false;
    bool compareConfiguredAsMerge = false;
};

QString normalizeCompareExePath(const QString& exePath);

GitIntegrationStatus inspectGitIntegration(const QString& gitExecutable = QStringLiteral("git"),
                                           const QString& gitConfigFile = QString());

bool configureGitDiffTool(const QString& compareExePath,
                          bool setAsDefault = true,
                          QString* error = nullptr,
                          const QString& gitExecutable = QStringLiteral("git"),
                          const QString& gitConfigFile = QString());

bool configureGitMergeTool(const QString& compareExePath,
                           bool setAsDefault = true,
                           QString* error = nullptr,
                           const QString& gitExecutable = QStringLiteral("git"),
                           const QString& gitConfigFile = QString());

bool removeGitIntegration(QString* error = nullptr,
                          const QString& gitExecutable = QStringLiteral("git"),
                          const QString& gitConfigFile = QString());

QString gitConfigSnippet(const QString& compareExePath);
QString vsCodeSettingsSnippet(const QString& compareExePath);
QString svnConfigSnippet(const QString& compareExePath);
QString tortoiseGitSnippet(const QString& compareExePath);

} // namespace externaltoolconfig

#endif // BFC_EXTERNALTOOLCONFIG_H
