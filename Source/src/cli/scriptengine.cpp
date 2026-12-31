#include "scriptengine.h"
#include "scriptengine_reports.h"

#include "appversion.h"
#include "atomicdocumentwriter.h"
#include "cliautomation.h"
#include "commandline.h"
#include "commandline_internal.h"
#include "folderalignoverride.h"
#include "foldercomparer.h"
#include "folderoperation.h"
#include "foldersync.h"
#include "textcodec.h"
#include "textcomparer.h"
#include "i18n.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace scriptengine {

namespace {

using commandline::detail::invocationError;
using commandline::detail::writeJson;

struct ScriptRuntimeState {
    QHash<QString, QString> vars;
    foldercompare::FolderCompareOptions folderOpts;
    textcompare::TextCompareOptions textOpts;
    QString loadedLeft;
    QString loadedRight;
    bool hasLoadedFolder = false;
    foldercompare::FolderCompareResult lastFolderResult;
    int lastCommandExit = commandline::EqualExit;
    bool stopOnError = true;
    bool dryRun = false;
    QString logPath;
    QStringList logs;
};

void appendLog(ScriptRuntimeState* state, const QString& line)
{
    if (!state) {
        return;
    }
    state->logs.append(line);
}

QString extractKeyValue(const QStringList& tokens, const QString& prefix)
{
    for (const QString& tok : tokens) {
        if (tok.startsWith(prefix, Qt::CaseInsensitive)) {
            return tok.mid(prefix.size());
        }
    }
    return QString();
}

bool hasFlag(const QStringList& tokens, const QString& flag)
{
    for (const QString& tok : tokens) {
        if (tok.compare(flag, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

void applyFilterExpression(const QString& expr, foldercompare::FolderCompareOptions* opts)
{
    if (!opts) {
        return;
    }
    QStringList includes;
    QStringList excludes;
    const QStringList parts = expr.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& raw : parts) {
        const QString item = raw.trimmed();
        if (item.isEmpty()) {
            continue;
        }
        if (item.startsWith(QLatin1Char('-'))) {
            const QString ex = item.mid(1).trimmed();
            if (!ex.isEmpty()) {
                excludes.append(ex);
            }
        } else {
            includes.append(item);
        }
    }
    opts->includePatterns = includes.isEmpty() ? QStringList{QStringLiteral("*")} : includes;
    opts->excludePatterns = excludes;
}

int executeSingleCommand(const QStringList& tokens,
                         int lineNo,
                         ScriptRuntimeState* state,
                         ScriptResult* result)
{
    if (tokens.isEmpty()) {
        return commandline::EqualExit;
    }
    const QString cmd = tokens.at(0).toLower();

    if (cmd == QLatin1String("if-diff")) {
        if (state->lastCommandExit != commandline::DifferentExit) {
            appendLog(state, QStringLiteral("[line %1] if-diff skipped (no diff)").arg(lineNo));
            return commandline::EqualExit;
        }
        return executeSingleCommand(tokens.mid(1), lineNo, state, result);
    }
    if (cmd == QLatin1String("if-equal")) {
        if (state->lastCommandExit != commandline::EqualExit) {
            appendLog(state, QStringLiteral("[line %1] if-equal skipped (not equal)").arg(lineNo));
            return commandline::EqualExit;
        }
        return executeSingleCommand(tokens.mid(1), lineNo, state, result);
    }

    ++result->commandsExecuted;

    if (cmd == QLatin1String("set")) {
        if (tokens.size() < 3) {
            result->error = i18n::tr("脚本第 %1 行 set 指令需要变量名与变量值。").arg(lineNo);
            return commandline::ErrorExit;
        }
        const QString name = tokens.at(1);
        const QString value = tokens.mid(2).join(QLatin1Char(' '));
        state->vars.insert(name, value);
        appendLog(state, QStringLiteral("[line %1] set %2=%3").arg(lineNo).arg(name, value));
        return commandline::EqualExit;
    }

    if (cmd == QLatin1String("log")) {
        if (tokens.size() < 2) {
            result->error = i18n::tr("脚本第 %1 行 log 指令缺少日志路径。").arg(lineNo);
            return commandline::ErrorExit;
        }
        state->logPath = tokens.last();
        result->logPath = state->logPath;
        appendLog(state, QStringLiteral("[line %1] log -> %2").arg(lineNo).arg(state->logPath));
        return commandline::EqualExit;
    }

    if (cmd == QLatin1String("option")) {
        if (tokens.size() < 2) {
            result->error = i18n::tr("脚本第 %1 行 option 指令缺少选项名。").arg(lineNo);
            return commandline::ErrorExit;
        }
        const QString optKey = tokens.at(1).toLower();
        if (optKey == QLatin1String("stop-on-error")) {
            if (tokens.size() < 3) {
                result->error = i18n::tr("脚本第 %1 行 option stop-on-error 缺少参数值（yes/no）。").arg(lineNo);
                return commandline::ErrorExit;
            }
            const QString v = tokens.at(2).toLower();
            if (v != QLatin1String("yes") && v != QLatin1String("no")
                && v != QLatin1String("true") && v != QLatin1String("false")
                && v != QLatin1String("1") && v != QLatin1String("0")) {
                result->error = i18n::tr("脚本第 %1 行 option stop-on-error 参数无效：%2（支持 yes/no）。")
                                    .arg(lineNo).arg(tokens.at(2));
                return commandline::ErrorExit;
            }
            state->stopOnError = (v != QLatin1String("no") && v != QLatin1String("false") && v != QLatin1String("0"));
            appendLog(state, QStringLiteral("[line %1] stop-on-error=%2").arg(lineNo).arg(state->stopOnError ? QStringLiteral("yes") : QStringLiteral("no")));
            return commandline::EqualExit;
        }
        if (optKey == QLatin1String("confirm:yes-to-all") || optKey == QLatin1String("confirm:no-to-all")) {
            appendLog(state, QStringLiteral("[line %1] option %2").arg(lineNo).arg(tokens.at(1)));
            return commandline::EqualExit;
        }
        result->error = i18n::tr("脚本第 %1 行不支持的 option 选项：%2。").arg(lineNo).arg(tokens.at(1));
        return commandline::ErrorExit;
    }

    if (cmd == QLatin1String("criteria")) {
        for (int i = 1; i < tokens.size(); ++i) {
            const QString rawTok = tokens.at(i);
            const QString tok = rawTok.toLower();
            if (tok == QLatin1String("timestamp") || tok == QLatin1String("size")) {
                state->folderOpts.compareContent = false;
                state->folderOpts.compareModifiedTimes = (tok == QLatin1String("timestamp"));
            } else if (tok == QLatin1String("binary") || tok == QLatin1String("content")) {
                state->folderOpts.compareContent = true;
                state->folderOpts.compareModifiedTimes = false;
            } else if (tok == QLatin1String("rules-based")) {
                state->folderOpts.compareRules = true;
            } else if (tok == QLatin1String("versions")) {
                state->folderOpts.compareFileVersions = true;
                state->folderOpts.versionExtractor = executablecompare::readPeFileVersionFast;
            } else if (tok == QLatin1String("attributes")) {
                state->folderOpts.compareAttributes = true;
            } else if (tok == QLatin1String("symlinks")) {
                state->folderOpts.compareSymlinks = true;
            } else if (tok == QLatin1String("unsorted")) {
                state->textOpts.alignMode = textcompare::AlignMode::Unsorted;
            } else if (tok == QLatin1String("ignore-case")) {
                state->textOpts.ignoreCase = true;
                state->folderOpts.rulesIgnoreCase = true;
            } else if (tok == QLatin1String("ignore-whitespace")) {
                state->textOpts.ignoreWhitespace = true;
                state->folderOpts.rulesIgnoreWhitespace = true;
            } else if (tok == QLatin1String("ignore-comments")) {
                state->textOpts.ignoreComments = true;
                state->folderOpts.rulesIgnoreComments = true;
            } else if (tok == QLatin1String("ignore-strings")) {
                state->textOpts.ignoreStrings = true;
            } else if (tok == QLatin1String("ignore-numbers")) {
                state->textOpts.ignoreNumbers = true;
            } else if (tok.startsWith(QLatin1String("align-override:"))) {
                const QString expr = rawTok.mid(15);
                const QVector<foldercompare::AlignmentOverrideRule> parsed =
                    foldercompare::parseAlignmentRules(QStringList{expr});
                for (const auto& r : parsed) {
                    state->folderOpts.alignmentOverrides.append(r);
                }
            } else if (tok.startsWith(QLatin1String("tolerance:"))) {
                bool ok = false;
                const qint64 tolSec = tok.mid(10).toLongLong(&ok);
                if (!ok || tolSec < 0) {
                    result->error = i18n::tr("脚本第 %1 行 criteria tolerance 参数无效。").arg(lineNo);
                    return commandline::ErrorExit;
                }
                state->folderOpts.modifiedTimeToleranceSeconds = tolSec;
            }
        }
        appendLog(state, QStringLiteral("[line %1] criteria updated").arg(lineNo));
        return commandline::EqualExit;
    }

    if (cmd == QLatin1String("filter")) {
        if (tokens.size() < 2) {
            result->error = i18n::tr("脚本第 %1 行 filter 指令缺少过滤表达式。").arg(lineNo);
            return commandline::ErrorExit;
        }
        applyFilterExpression(tokens.at(1), &state->folderOpts);
        appendLog(state, QStringLiteral("[line %1] filter %2").arg(lineNo).arg(tokens.at(1)));
        return commandline::EqualExit;
    }

    if (cmd == QLatin1String("load")) {
        if (tokens.size() < 3) {
            result->error = i18n::tr("脚本第 %1 行 load 指令需要左右两个文件夹路径。").arg(lineNo);
            return commandline::ErrorExit;
        }
        state->loadedLeft = tokens.at(1);
        state->loadedRight = tokens.at(2);
        state->lastFolderResult =
            foldercompare::compareFolders(state->loadedLeft, state->loadedRight, state->folderOpts);
        if (!state->lastFolderResult.ok) {
            result->error = i18n::tr("脚本第 %1 行 load 失败：").arg(lineNo) + state->lastFolderResult.error;
            return commandline::ErrorExit;
        }
        state->hasLoadedFolder = true;
        const bool equal = commandline::detail::folderResultEqual(state->lastFolderResult);
        state->lastCommandExit = equal ? commandline::EqualExit : commandline::DifferentExit;
        if (!equal) {
            ++result->differencesDetected;
        }
        appendLog(state,
                  QStringLiteral("[line %1] load '%2' vs '%3' -> %4 (%5 entries)")
                      .arg(lineNo)
                      .arg(state->loadedLeft, state->loadedRight,
                           equal ? QStringLiteral("equal") : QStringLiteral("different"))
                      .arg(state->lastFolderResult.entries.size()));
        return state->lastCommandExit;
    }

    if (cmd == QLatin1String("sync")) {
        if (!state->hasLoadedFolder) {
            result->error = i18n::tr("脚本第 %1 行 sync 前必须先执行 load。").arg(lineNo);
            return commandline::ErrorExit;
        }
        QString modeText = QStringLiteral("update-both");
        if (tokens.size() >= 2) {
            const QString firstArg = tokens.at(1);
            const QString lowerArg = firstArg.toLower();
            if (!firstArg.contains(QLatin1Char(':'))
                && !firstArg.contains(QLatin1Char('='))
                && lowerArg != QLatin1String("dry-run")
                && lowerArg != QLatin1String("detect-renames")
                && lowerArg != QLatin1String("skip-conflicts")) {
                modeText = firstArg;
            }
        }
        QStringList args = {QStringLiteral("Compare"),
                            QStringLiteral("--folder-sync"),
                            QStringLiteral("--sync-mode"),
                            modeText};
        if (state->dryRun || hasFlag(tokens, QStringLiteral("dry-run"))) {
            args << QStringLiteral("--dry-run");
        }
        if (hasFlag(tokens, QStringLiteral("detect-renames"))) {
            args << QStringLiteral("--detect-renames");
        }
        if (hasFlag(tokens, QStringLiteral("skip-conflicts"))) {
            args << QStringLiteral("--skip-conflicts");
        }
        const QString stateFile = extractKeyValue(tokens, QStringLiteral("state:"));
        if (!stateFile.isEmpty()) {
            args << QStringLiteral("--sync-state") << stateFile;
        }
        const QString reportPath = extractKeyValue(tokens, QStringLiteral("report:"));
        if (!reportPath.isEmpty() && !state->dryRun) {
            args << QStringLiteral("--report") << reportPath;
        }
        if (!state->folderOpts.compareContent) {
            args << QStringLiteral("--size-only");
        }
        if (state->folderOpts.compareModifiedTimes) {
            args << QStringLiteral("--compare-modified-time");
        } else {
            args << QStringLiteral("--no-compare-modified-time");
        }
        if (state->folderOpts.modifiedTimeToleranceSeconds > 0) {
            args << QStringLiteral("--modified-time-tolerance-seconds")
                 << QString::number(state->folderOpts.modifiedTimeToleranceSeconds);
        }
        if (state->folderOpts.compareRules) {
            args << QStringLiteral("--compare-rules");
            if (state->folderOpts.rulesIgnoreCase || state->textOpts.ignoreCase) {
                args << QStringLiteral("--ignore-case");
            }
            if (state->folderOpts.rulesIgnoreWhitespace || state->textOpts.ignoreWhitespace) {
                args << QStringLiteral("--ignore-whitespace");
            }
            if (state->folderOpts.rulesIgnoreComments || state->textOpts.ignoreComments) {
                args << QStringLiteral("--ignore-comments");
            }
        }
        if (state->folderOpts.compareFileVersions) {
            args << QStringLiteral("--compare-versions");
        }
        if (state->folderOpts.compareAttributes) {
            args << QStringLiteral("--compare-attributes");
        }
        if (state->folderOpts.compareSymlinks) {
            args << QStringLiteral("--compare-symlinks");
        }
        for (const QString& inc : state->folderOpts.includePatterns) {
            args << QStringLiteral("--include") << inc;
        }
        for (const QString& exc : state->folderOpts.excludePatterns) {
            args << QStringLiteral("--exclude") << exc;
        }
        args << state->loadedLeft << state->loadedRight;

        QString outBuf, errBuf;
        QTextStream outStream(&outBuf), errStream(&errBuf);
        const int rc = commandline::run(args, &outStream, &errStream);
        state->lastCommandExit = rc;
        if (rc == commandline::ConflictExit) {
            ++result->conflictsDetected;
        } else if (rc == commandline::DifferentExit) {
            ++result->differencesDetected;
        } else if (rc == commandline::ErrorExit) {
            result->error = i18n::tr("脚本第 %1 行 sync 失败：").arg(lineNo) + errBuf.trimmed();
        }
        appendLog(state, QStringLiteral("[line %1] sync (%2) -> exit=%3").arg(lineNo).arg(modeText).arg(rc));
        return rc;
    }

    if (cmd == QLatin1String("folder-merge")) {
        if (tokens.size() < 4) {
            result->error = i18n::tr("脚本第 %1 行 folder-merge 需要左侧、右侧、基准三个目录路径。").arg(lineNo);
            return commandline::ErrorExit;
        }
        QStringList args = {QStringLiteral("Compare"), QStringLiteral("--folder-merge")};
        const QString outDir = extractKeyValue(tokens, QStringLiteral("output:"));
        if (!outDir.isEmpty()) {
            args << QStringLiteral("--merge-output") << outDir;
        }
        const QString conflictPolicy = extractKeyValue(tokens, QStringLiteral("conflict:"));
        if (!conflictPolicy.isEmpty()) {
            args << QStringLiteral("--conflict-policy") << conflictPolicy;
        }
        if (state->dryRun || hasFlag(tokens, QStringLiteral("dry-run"))) {
            args << QStringLiteral("--dry-run");
        }
        const QString reportPath = extractKeyValue(tokens, QStringLiteral("report:"));
        if (!reportPath.isEmpty() && !state->dryRun) {
            args << QStringLiteral("--report") << reportPath;
        }
        for (const QString& inc : state->folderOpts.includePatterns) {
            args << QStringLiteral("--include") << inc;
        }
        for (const QString& exc : state->folderOpts.excludePatterns) {
            args << QStringLiteral("--exclude") << exc;
        }
        args << tokens.at(1) << tokens.at(2) << tokens.at(3);

        QString outBuf, errBuf;
        QTextStream outStream(&outBuf), errStream(&errBuf);
        const int rc = commandline::run(args, &outStream, &errStream);
        state->lastCommandExit = rc;
        if (rc == commandline::ConflictExit) {
            ++result->conflictsDetected;
        } else if (rc == commandline::ErrorExit) {
            result->error = i18n::tr("脚本第 %1 行 folder-merge 失败：").arg(lineNo) + errBuf.trimmed();
        }
        appendLog(state, QStringLiteral("[line %1] folder-merge -> exit=%2").arg(lineNo).arg(rc));
        return rc;
    }

    if (cmd == QLatin1String("folder-report")) {
        if (!state->hasLoadedFolder) {
            result->error = i18n::tr("脚本第 %1 行 folder-report 前必须先执行 load。").arg(lineNo);
            return commandline::ErrorExit;
        }
        const QString outputTo = extractKeyValue(tokens, QStringLiteral("output-to:"));
        if (outputTo.isEmpty()) {
            result->error = i18n::tr("脚本第 %1 行 folder-report 缺少 output-to:<路径>。").arg(lineNo);
            return commandline::ErrorExit;
        }
        if (state->dryRun) {
            appendLog(state, QStringLiteral("[line %1] [dry-run] folder-report -> %2").arg(lineNo).arg(outputTo));
            return commandline::EqualExit;
        }
        const QString layout = extractKeyValue(tokens, QStringLiteral("layout:"));
        cliautomation::MachineReportFormat fmt = cliautomation::MachineReportFormat::Auto;
        QString fmtErr;
        if (!layout.isEmpty() && !cliautomation::parseReportFormat(layout, &fmt, &fmtErr)) {
            result->error = i18n::tr("脚本第 %1 行 ").arg(lineNo) + fmtErr;
            return commandline::ErrorExit;
        }
        const bool onlyDiffs = hasFlag(tokens, QStringLiteral("only-diffs"));
        const cliautomation::StructuredReport rep = cliautomation::buildFolderCompareReport(
            state->loadedLeft, state->loadedRight, state->lastFolderResult, onlyDiffs);
        QString repErr;
        if (!cliautomation::writeStructuredReport(outputTo, fmt, rep, &repErr)) {
            result->error = i18n::tr("脚本第 %1 行报告写入失败：").arg(lineNo) + repErr;
            return commandline::ErrorExit;
        }
        appendLog(state, QStringLiteral("[line %1] folder-report -> %2").arg(lineNo).arg(outputTo));
        return commandline::EqualExit;
    }

    if (cmd == QLatin1String("text-report")) {
        const int rc = detail::executeTextReport(
            tokens, lineNo, state->textOpts, state->dryRun, &state->logs, result);
        state->lastCommandExit = rc;
        return rc;
    }

    if (cmd == QLatin1String("table-report")) {
        const int rc = detail::executeTableReport(
            tokens, lineNo, state->dryRun, &state->logs, result);
        state->lastCommandExit = rc;
        return rc;
    }

    if (cmd == QLatin1String("hex-report")) {
        const int rc = detail::executeHexReport(
            tokens, lineNo, state->dryRun, &state->logs, result);
        state->lastCommandExit = rc;
        return rc;
    }

    if (cmd == QLatin1String("picture-report")) {
        const int rc = detail::executePictureReport(
            tokens, lineNo, state->dryRun, &state->logs, result);
        state->lastCommandExit = rc;
        return rc;
    }

    if (cmd == QLatin1String("compare")) {
        if (tokens.size() < 4) {
            result->error = i18n::tr("脚本第 %1 行 compare 指令需要模式与左右两个路径。").arg(lineNo);
            return commandline::ErrorExit;
        }
        const QString mode = tokens.at(1).toLower();
        QString flag = QStringLiteral("--auto-compare");
        if (mode == QLatin1String("text")) flag = QStringLiteral("--text-compare");
        else if (mode == QLatin1String("binary")) flag = QStringLiteral("--binary-compare");
        else if (mode == QLatin1String("table")) flag = QStringLiteral("--table-compare");
        else if (mode == QLatin1String("folder")) flag = QStringLiteral("--folder-compare");
        else if (mode == QLatin1String("image")) flag = QStringLiteral("--image-compare");
        else if (mode == QLatin1String("archive")) flag = QStringLiteral("--archive-compare");

        QStringList args = {QStringLiteral("Compare"), flag};
        const QString reportPath = extractKeyValue(tokens, QStringLiteral("report:"));
        if (state->dryRun) {
            appendLog(state, QStringLiteral("[dry-run][line %1] compare (%2) \"%3\" \"%4\"%5")
                                 .arg(lineNo)
                                 .arg(mode, tokens.at(2), tokens.at(3),
                                      reportPath.isEmpty() ? QString() : QStringLiteral(" -> ") + reportPath));
            state->lastCommandExit = commandline::EqualExit;
            return commandline::EqualExit;
        }
        if (!reportPath.isEmpty()) {
            args << QStringLiteral("--report") << reportPath;
        }
        const QString fmt = extractKeyValue(tokens, QStringLiteral("format:"));
        if (!fmt.isEmpty()) {
            args << QStringLiteral("--report-format") << fmt;
        }
        args << tokens.at(2) << tokens.at(3);

        QString outBuf, errBuf;
        QTextStream outStream(&outBuf), errStream(&errBuf);
        const int rc = commandline::run(args, &outStream, &errStream);
        state->lastCommandExit = rc;
        if (rc == commandline::DifferentExit) {
            ++result->differencesDetected;
        } else if (rc == commandline::ErrorExit) {
            result->error = i18n::tr("脚本第 %1 行 compare 失败：").arg(lineNo) + errBuf.trimmed();
        }
        appendLog(state, QStringLiteral("[line %1] compare (%2) -> exit=%3").arg(lineNo).arg(mode).arg(rc));
        return rc;
    }

    result->error = i18n::tr("脚本第 %1 行包含未知指令：%2").arg(lineNo).arg(tokens.at(0));
    return commandline::ErrorExit;
}

} // namespace

QStringList tokenizeLine(const QString& line, QString* error)
{
    QStringList tokens;
    QString current;
    bool inQuotes = false;
    bool hasToken = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar ch = line.at(i);
        if (inQuotes && ch == QLatin1Char('\\')) {
            int bsCount = 0;
            while (i + bsCount < line.size() && line.at(i + bsCount) == QLatin1Char('\\')) {
                ++bsCount;
            }
            if (i + bsCount < line.size() && line.at(i + bsCount) == QLatin1Char('"')) {
                current.append(QString(bsCount / 2, QLatin1Char('\\')));
                hasToken = true;
                if (bsCount % 2 == 1) {
                    current.append(QLatin1Char('"'));
                    i += bsCount;
                } else {
                    i += bsCount - 1; // let next iteration process the closing quote
                }
                continue;
            }
        }
        if (ch == QLatin1Char('"')) {
            inQuotes = !inQuotes;
            hasToken = true;
            continue;
        }
        if (!inQuotes && ch.isSpace()) {
            if (hasToken) {
                tokens.append(current);
                current.clear();
                hasToken = false;
            }
            continue;
        }
        current.append(ch);
        hasToken = true;
    }
    if (inQuotes) {
        if (error) {
            *error = i18n::tr("脚本行存在未闭合的双引号。");
        }
        return {};
    }
    if (hasToken) {
        tokens.append(current);
    }
    return tokens;
}

QString expandVariables(const QString& input, const QHash<QString, QString>& vars)
{
    QString result = input;
    // Expand %1..%9 and %name%
    static const QRegularExpression percentExpr(QStringLiteral("%([A-Za-z0-9_]+)%|%([1-9])"));
    QString out;
    int lastPos = 0;
    QRegularExpressionMatchIterator it = percentExpr.globalMatch(result);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out.append(result.mid(lastPos, m.capturedStart() - lastPos));
        const QString key = !m.captured(1).isEmpty() ? m.captured(1) : m.captured(2);
        if (vars.contains(key)) {
            out.append(vars.value(key));
        } else {
            out.append(m.captured(0));
        }
        lastPos = m.capturedEnd();
    }
    out.append(result.mid(lastPos));
    result = out;

    // Expand ${name}
    static const QRegularExpression braceExpr(QStringLiteral("\\$\\{([A-Za-z0-9_]+)\\}"));
    out.clear();
    lastPos = 0;
    it = braceExpr.globalMatch(result);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out.append(result.mid(lastPos, m.capturedStart() - lastPos));
        const QString key = m.captured(1);
        if (vars.contains(key)) {
            out.append(vars.value(key));
        } else {
            out.append(m.captured(0));
        }
        lastPos = m.capturedEnd();
    }
    out.append(result.mid(lastPos));
    return out;
}

bool extractScriptRequest(const QStringList& arguments, ScriptOptions* out, QString* error)
{
    if (!out) {
        return false;
    }
    ScriptOptions opts;
    bool found = false;
    for (int i = 1; i < arguments.size(); ++i) {
        const QString& arg = arguments.at(i);
        if (!found && arg.startsWith(QLatin1Char('@')) && arg.size() > 1) {
            opts.scriptPath = arg.mid(1);
            found = true;
            continue;
        }
        if (!found && arg == QLatin1String("--script")) {
            if (i + 1 >= arguments.size()) {
                if (error) {
                    *error = i18n::tr("--script 选项缺少脚本文件路径。");
                }
                return false;
            }
            opts.scriptPath = arguments.at(++i);
            found = true;
            continue;
        }
        if (arg == QLatin1String("--dry-run")) {
            opts.dryRun = true;
            continue;
        }
        if (arg == QLatin1String("--var")) {
            if (i + 1 >= arguments.size()) {
                if (error) {
                    *error = i18n::tr("--var 选项缺少 名称=值 参数。");
                }
                return false;
            }
            const QString kv = arguments.at(++i);
            const int eq = kv.indexOf(QLatin1Char('='));
            if (eq <= 0) {
                if (error) {
                    *error = i18n::tr("--var 参数格式必须为 名称=值。");
                }
                return false;
            }
            opts.initialVars.insert(kv.left(eq), kv.mid(eq + 1));
            continue;
        }
        if (found) {
            opts.positionalArgs.append(arg);
        }
    }
    if (!found) {
        return false;
    }
    *out = std::move(opts);
    return true;
}

ScriptResult executeScriptText(const QString& scriptText, const ScriptOptions& options)
{
    ScriptResult result;
    result.dryRun = options.dryRun;
    ScriptRuntimeState state;
    state.dryRun = options.dryRun;
    state.vars = options.initialVars;
    const QDateTime now = QDateTime::currentDateTime();
    state.vars.insert(QStringLiteral("date"), now.toString(QStringLiteral("yyyy-MM-dd")));
    state.vars.insert(QStringLiteral("datetime"), now.toString(QStringLiteral("yyyyMMdd_HHmmss")));
    for (int i = 0; i < options.positionalArgs.size() && i < 9; ++i) {
        state.vars.insert(QString::number(i + 1), options.positionalArgs.at(i));
    }

    const QStringList lines = scriptText.split(QLatin1Char('\n'));
    int aggregateExit = commandline::EqualExit;
    for (int idx = 0; idx < lines.size(); ++idx) {
        const int lineNo = idx + 1;
        QString line = lines.at(idx).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))
            || line.startsWith(QLatin1String("//"))) {
            continue;
        }
        const QString expanded = expandVariables(line, state.vars);
        QString tokErr;
        const QStringList tokens = tokenizeLine(expanded, &tokErr);
        if (!tokErr.isEmpty()) {
            result.error = i18n::tr("脚本第 %1 行语法错误：").arg(lineNo) + tokErr;
            aggregateExit = commandline::ErrorExit;
            if (state.stopOnError) {
                break;
            }
            continue;
        }
        const int rc = executeSingleCommand(tokens, lineNo, &state, &result);
        if (rc == commandline::ErrorExit) {
            aggregateExit = commandline::ErrorExit;
            if (state.stopOnError) {
                break;
            }
        } else if (rc == commandline::ConflictExit && aggregateExit != commandline::ErrorExit) {
            aggregateExit = commandline::ConflictExit;
        } else if (rc == commandline::DifferentExit && aggregateExit == commandline::EqualExit) {
            aggregateExit = commandline::DifferentExit;
        }
    }

    result.logs = state.logs;
    result.exitCode = aggregateExit;
    if (!state.logPath.isEmpty() && !state.dryRun) {
        const QByteArray logBytes = (state.logs.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8();
        QString logErr;
        if (!atomicwriter::writeBytes(state.logPath, logBytes, &logErr) && result.error.isEmpty()) {
            result.error = i18n::tr("写入脚本日志失败：") + logErr;
            result.exitCode = commandline::ErrorExit;
        }
    }
    return result;
}

ScriptResult executeScriptFile(const ScriptOptions& options)
{
    ScriptResult result;
    constexpr qint64 kMaxScriptBytes = 4ll * 1024ll * 1024ll;
    QByteArray raw;
    QString readErr;
    if (!QFileInfo::exists(options.scriptPath)
        || !atomicwriter::readBoundedFile(options.scriptPath, kMaxScriptBytes, &raw, &readErr)) {
        result.exitCode = commandline::ErrorExit;
        result.error = readErr.isEmpty()
            ? (i18n::tr("无法打开自动化脚本文件：") + options.scriptPath)
            : (i18n::tr("无法打开自动化脚本文件：") + readErr);
        return result;
    }
    QString decodedText;
    QString decodeErr;
    if (!textcodec::decodeBytes(raw, &decodedText, nullptr, nullptr, &decodeErr)) {
        result.exitCode = commandline::ErrorExit;
        result.error = i18n::tr("无法解码自动化脚本文件：") + decodeErr;
        return result;
    }
    return executeScriptText(decodedText, options);
}

int runScriptCli(const QStringList& arguments, QTextStream* output, QTextStream* errorOutput)
{
    ScriptOptions opts;
    QString parseError;
    if (!extractScriptRequest(arguments, &opts, &parseError)) {
        return invocationError(parseError.isEmpty() ? i18n::tr("未提供有效的脚本路径。") : parseError,
                               output, errorOutput);
    }
    const ScriptResult res = executeScriptFile(opts);
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"), QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("mode"), QStringLiteral("script"));
    json.insert(QStringLiteral("scriptPath"), opts.scriptPath);
    json.insert(QStringLiteral("commandsExecuted"), res.commandsExecuted);
    json.insert(QStringLiteral("differencesDetected"), res.differencesDetected);
    json.insert(QStringLiteral("conflictsDetected"), res.conflictsDetected);
    json.insert(QStringLiteral("dryRun"), res.dryRun);
    if (res.dryRun) {
        QJsonArray planArr;
        for (const QString& line : res.logs) {
            planArr.append(line);
        }
        json.insert(QStringLiteral("plan"), planArr);
    }
    json.insert(QStringLiteral("exitCode"), res.exitCode);
    json.insert(QStringLiteral("status"),
                res.exitCode == commandline::ErrorExit
                    ? QStringLiteral("error")
                    : (res.exitCode == commandline::ConflictExit
                           ? QStringLiteral("conflict")
                           : (res.exitCode == commandline::DifferentExit
                                  ? QStringLiteral("different")
                                  : QStringLiteral("ok"))));
    if (!res.logPath.isEmpty()) {
        json.insert(QStringLiteral("logPath"), res.logPath);
    }
    if (!res.error.isEmpty()) {
        json.insert(QStringLiteral("error"), res.error);
    }
    writeJson(output, json);
    if (!res.error.isEmpty() && errorOutput) {
        *errorOutput << res.error << '\n';
        errorOutput->flush();
    }
    return res.exitCode;
}

} // namespace scriptengine
