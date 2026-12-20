#ifndef BFC_SCRIPTENGINE_H
#define BFC_SCRIPTENGINE_H

#include <QHash>
#include <QString>
#include <QStringList>
#include <QTextStream>

namespace scriptengine {

struct ScriptOptions {
    QString scriptPath;
    QStringList positionalArgs; // %1 .. %9
    QHash<QString, QString> initialVars;
};

struct ScriptResult {
    int exitCode = 0;
    int commandsExecuted = 0;
    int differencesDetected = 0;
    int conflictsDetected = 0;
    QString logPath;
    QString error;
    QStringList logs;
};

QStringList tokenizeLine(const QString& line, QString* error = nullptr);
QString expandVariables(const QString& input, const QHash<QString, QString>& vars);

bool extractScriptRequest(const QStringList& arguments,
                          ScriptOptions* out,
                          QString* error = nullptr);

ScriptResult executeScriptFile(const ScriptOptions& options);
ScriptResult executeScriptText(const QString& scriptText, const ScriptOptions& options);

int runScriptCli(const QStringList& arguments, QTextStream* output, QTextStream* errorOutput);

} // namespace scriptengine

#endif // BFC_SCRIPTENGINE_H
