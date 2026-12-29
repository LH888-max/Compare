#include "externaltoolconfig.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStringList>

namespace externaltoolconfig {

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

struct GitRunResult {
    bool started = false;
    int exitCode = -1;
    QString stdOut;
    QString stdErr;
};

GitRunResult runGit(const QString& gitExecutable,
                    const QString& gitConfigFile,
                    const QStringList& args,
                    int timeoutMs = 8000)
{
    GitRunResult res;
    QProcess proc;
    proc.setProgram(gitExecutable.trimmed().isEmpty() ? QStringLiteral("git") : gitExecutable.trimmed());

    QStringList fullArgs;
    if (!args.isEmpty() && args.first() == QLatin1String("config")) {
        fullArgs << QStringLiteral("config");
        if (!gitConfigFile.trimmed().isEmpty()) {
            fullArgs << QStringLiteral("--file") << gitConfigFile.trimmed();
        } else {
            fullArgs << QStringLiteral("--global");
        }
        fullArgs << args.mid(1);
    } else {
        fullArgs = args;
    }

    proc.setArguments(fullArgs);
    proc.start();
    if (!proc.waitForStarted(3000)) {
        res.stdErr = proc.errorString();
        return res;
    }
    res.started = true;
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(1000);
        res.stdErr = text("执行 Git 命令超时。");
        return res;
    }
    res.exitCode = proc.exitCode();
    res.stdOut = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    res.stdErr = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    return res;
}

QString readGitConfigValue(const QString& gitExecutable,
                           const QString& gitConfigFile,
                           const QString& key)
{
    const GitRunResult r = runGit(gitExecutable, gitConfigFile,
                                  {QStringLiteral("config"), QStringLiteral("--get"), key});
    if (!r.started || r.exitCode != 0) {
        return QString();
    }
    return r.stdOut;
}

bool writeGitConfigValue(const QString& gitExecutable,
                         const QString& gitConfigFile,
                         const QString& key,
                         const QString& value,
                         QString* error)
{
    const GitRunResult r = runGit(gitExecutable, gitConfigFile,
                                  {QStringLiteral("config"), key, value});
    if (!r.started) {
        if (error) {
            *error = text("未检测到 Git 可执行程序，请确认已安装 Git 并加入系统 PATH。");
        }
        return false;
    }
    if (r.exitCode != 0) {
        if (error) {
            *error = text("写入 Git 配置项 %1 失败：%2")
                         .arg(key, r.stdErr.isEmpty() ? text("未知错误") : r.stdErr);
        }
        return false;
    }
    return true;
}

bool unsetGitConfigValue(const QString& gitExecutable,
                         const QString& gitConfigFile,
                         const QString& key)
{
    const GitRunResult r = runGit(gitExecutable, gitConfigFile,
                                  {QStringLiteral("config"), QStringLiteral("--unset-all"), key});
    // Exit code 5 means key does not exist, which is fine during cleanup.
    return r.started && (r.exitCode == 0 || r.exitCode == 5);
}

bool removeGitConfigSection(const QString& gitExecutable,
                            const QString& gitConfigFile,
                            const QString& section)
{
    const GitRunResult r = runGit(gitExecutable, gitConfigFile,
                                  {QStringLiteral("config"), QStringLiteral("--remove-section"), section});
    // Exit code 128 means the section does not exist, which is expected during cleanup.
    return r.started && (r.exitCode == 0 || r.exitCode == 128);
}

QString escapePosixDoubleQuoted(const QString& raw)
{
    QString out;
    out.reserve(raw.size() + 8);
    for (const QChar ch : raw) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('"')
            || ch == QLatin1Char('$') || ch == QLatin1Char('`')) {
            out.append(QLatin1Char('\\'));
        }
        out.append(ch);
    }
    return out;
}

QString escapeGitConfigValue(const QString& raw)
{
    QString out;
    out.reserve(raw.size() + 8);
    for (const QChar ch : raw) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('"')) {
            out.append(QLatin1Char('\\'));
        }
        out.append(ch);
    }
    return out;
}

QString escapeJsonString(const QString& raw)
{
    QString out;
    out.reserve(raw.size() + 8);
    for (const QChar ch : raw) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('"')) {
            out.append(QLatin1Char('\\'));
        }
        out.append(ch);
    }
    return out;
}

QString buildGitDiffCommand(const QString& compareExePath)
{
    const QString exe = escapePosixDoubleQuoted(normalizeCompareExePath(compareExePath));
    return QStringLiteral("\"%1\" --new-window \"$LOCAL\" \"$REMOTE\"").arg(exe);
}

QString buildGitMergeCommand(const QString& compareExePath)
{
    const QString exe = escapePosixDoubleQuoted(normalizeCompareExePath(compareExePath));
    return QStringLiteral("\"%1\" --merge \"$LOCAL\" \"$REMOTE\" \"$BASE\" \"$MERGED\"").arg(exe);
}

} // namespace

QString normalizeCompareExePath(const QString& exePath)
{
    const QString trimmed = exePath.trimmed();
    if (trimmed.isEmpty()) {
        return QStringLiteral("Compare.exe");
    }
    const QFileInfo fi(trimmed);
    const QString abs = fi.isRelative() ? trimmed : fi.absoluteFilePath();
    return QDir::fromNativeSeparators(abs);
}

GitIntegrationStatus inspectGitIntegration(const QString& gitExecutable,
                                           const QString& gitConfigFile)
{
    GitIntegrationStatus status;
    const GitRunResult ver = runGit(gitExecutable, gitConfigFile, {QStringLiteral("--version")});
    if (!ver.started || ver.exitCode != 0) {
        return status;
    }
    status.gitAvailable = true;
    status.gitVersion = ver.stdOut;
    status.currentDiffTool = readGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("diff.tool"));
    status.currentDiffCmd = readGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("difftool.compare.cmd"));
    status.currentMergeTool = readGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("merge.tool"));
    status.currentMergeCmd = readGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("mergetool.compare.cmd"));
    status.compareConfiguredAsDiff =
        status.currentDiffTool.compare(QLatin1String("compare"), Qt::CaseInsensitive) == 0
        && !status.currentDiffCmd.isEmpty();
    status.compareConfiguredAsMerge =
        status.currentMergeTool.compare(QLatin1String("compare"), Qt::CaseInsensitive) == 0
        && !status.currentMergeCmd.isEmpty();
    return status;
}

bool configureGitDiffTool(const QString& compareExePath,
                          bool setAsDefault,
                          QString* error,
                          const QString& gitExecutable,
                          const QString& gitConfigFile)
{
    if (compareExePath.trimmed().isEmpty()) {
        if (error) {
            *error = text("无法确定 Compare 主程序路径。");
        }
        return false;
    }
    if (!writeGitConfigValue(gitExecutable, gitConfigFile,
                             QStringLiteral("difftool.compare.cmd"),
                             buildGitDiffCommand(compareExePath), error)) {
        return false;
    }
    if (!writeGitConfigValue(gitExecutable, gitConfigFile,
                             QStringLiteral("difftool.prompt"),
                             QStringLiteral("false"), error)) {
        return false;
    }
    if (setAsDefault && !writeGitConfigValue(gitExecutable, gitConfigFile,
                                             QStringLiteral("diff.tool"),
                                             QStringLiteral("compare"), error)) {
        return false;
    }
    return true;
}

bool configureGitMergeTool(const QString& compareExePath,
                           bool setAsDefault,
                           QString* error,
                           const QString& gitExecutable,
                           const QString& gitConfigFile)
{
    if (compareExePath.trimmed().isEmpty()) {
        if (error) {
            *error = text("无法确定 Compare 主程序路径。");
        }
        return false;
    }
    if (!writeGitConfigValue(gitExecutable, gitConfigFile,
                             QStringLiteral("mergetool.compare.cmd"),
                             buildGitMergeCommand(compareExePath), error)) {
        return false;
    }
    if (!writeGitConfigValue(gitExecutable, gitConfigFile,
                             QStringLiteral("mergetool.compare.trustExitCode"),
                             QStringLiteral("true"), error)) {
        return false;
    }
    if (!writeGitConfigValue(gitExecutable, gitConfigFile,
                             QStringLiteral("mergetool.prompt"),
                             QStringLiteral("false"), error)) {
        return false;
    }
    if (setAsDefault && !writeGitConfigValue(gitExecutable, gitConfigFile,
                                             QStringLiteral("merge.tool"),
                                             QStringLiteral("compare"), error)) {
        return false;
    }
    return true;
}

bool removeGitIntegration(QString* error,
                          const QString& gitExecutable,
                          const QString& gitConfigFile)
{
    const GitIntegrationStatus st = inspectGitIntegration(gitExecutable, gitConfigFile);
    if (!st.gitAvailable) {
        if (error) {
            *error = text("未检测到 Git 可执行程序。");
        }
        return false;
    }
    bool ok = true;
    if (st.currentDiffTool.compare(QLatin1String("compare"), Qt::CaseInsensitive) == 0) {
        ok &= unsetGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("diff.tool"));
        ok &= unsetGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("difftool.prompt"));
    }
    if (st.currentMergeTool.compare(QLatin1String("compare"), Qt::CaseInsensitive) == 0) {
        ok &= unsetGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("merge.tool"));
        ok &= unsetGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("mergetool.prompt"));
    }
    ok &= unsetGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("difftool.compare.cmd"));
    ok &= unsetGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("mergetool.compare.cmd"));
    ok &= unsetGitConfigValue(gitExecutable, gitConfigFile, QStringLiteral("mergetool.compare.trustExitCode"));
    ok &= removeGitConfigSection(gitExecutable, gitConfigFile, QStringLiteral("difftool.compare"));
    ok &= removeGitConfigSection(gitExecutable, gitConfigFile, QStringLiteral("mergetool.compare"));
    if (!ok && error) {
        *error = text("清理部分 Git 配置项失败，请检查 .gitconfig 权限。");
    }
    return ok;
}

QString gitConfigSnippet(const QString& compareExePath)
{
    const QString shellExe = escapePosixDoubleQuoted(normalizeCompareExePath(compareExePath));
    const QString diffCmdCfg = escapeGitConfigValue(buildGitDiffCommand(compareExePath));
    const QString mergeCmdCfg = escapeGitConfigValue(buildGitMergeCommand(compareExePath));
    return QStringLiteral(
               "[diff]\n"
               "    tool = compare\n"
               "[difftool]\n"
               "    prompt = false\n"
               "[difftool \"compare\"]\n"
               "    cmd = %1\n"
               "\n"
               "[merge]\n"
               "    tool = compare\n"
               "[mergetool]\n"
               "    prompt = false\n"
               "[mergetool \"compare\"]\n"
               "    cmd = %2\n"
               "    trustExitCode = true\n"
               "\n"
               "# 可选：JSON/YAML/XML/TOML 树级三方结构化语义自动合并（CLI / Git merge driver）\n"
               "# \"%3\" --text-merge --structured auto \"$BASE\" \"$LOCAL\" \"$REMOTE\" --merge-output \"$MERGED\"\n")
        .arg(diffCmdCfg, mergeCmdCfg, shellExe);
}

QString vsCodeSettingsSnippet(const QString& compareExePath)
{
    const QString exe = escapeJsonString(normalizeCompareExePath(compareExePath));
    return QStringLiteral(
               "// 方式 1：在 VS Code 集成终端中配合 Git difftool/mergetool 使用\n"
               "//   git difftool\n"
               "//   git mergetool\n"
               "//\n"
               "// 方式 2：在工作区 .vscode/tasks.json 中添加外部对比任务：\n"
               "{\n"
               "  \"label\": \"Compare 对比当前文件与剪贴板\",\n"
               "  \"type\": \"process\",\n"
               "  \"command\": \"%1\",\n"
               "  \"args\": [\"${file}\"]\n"
               "}\n")
        .arg(exe);
}

QString svnConfigSnippet(const QString& compareExePath)
{
    const QString nativeExe = QDir::toNativeSeparators(normalizeCompareExePath(compareExePath));
    QString snippet = QStringLiteral(
               "# Subversion (SVN) 命令行对比与合并配置\n"
               "# 1. 临时执行文件对比：\n"
               "svn diff --diff-cmd \"%1\"\n"
               "\n"
               "# 2. 在 %APPDATA%\\Subversion\\config 的 [helpers] 段写入：\n"
               "[helpers]\n"
               "diff-cmd = %1\n"
               "merge-tool-cmd = %1\n")
        .arg(nativeExe);
    if (nativeExe.contains(QLatin1Char(' '))) {
        snippet += text(
            "\n# 注意：当前路径包含空格，Windows 版 SVN 的 diff-cmd / merge-tool-cmd 无法直接解析含空格路径。\n"
            "# 建议改为无空格目录，或创建一个无空格路径的包装脚本（如 C:\\Tools\\compare-svn.cmd）：\n"
            "#   @echo off\n"
            "#   \"%1\" --new-window %*\n"
            "# 然后在 [helpers] 中将 diff-cmd / merge-tool-cmd 指向该 .cmd 脚本。\n")
            .arg(nativeExe);
    }
    return snippet;
}

QString tortoiseGitSnippet(const QString& compareExePath)
{
    const QString nativeExe = QDir::toNativeSeparators(normalizeCompareExePath(compareExePath));
    return QStringLiteral(
               "# TortoiseGit -> 设置 -> 差异查看器 (Diff Viewer) -> 外部：\n"
               "\"%1\" --new-window \"%base\" \"%mine\"\n"
               "\n"
               "# TortoiseGit -> 设置 -> 合并工具 (Merge Tool) -> 外部：\n"
               "\"%1\" --merge \"%mine\" \"%theirs\" \"%base\" \"%merged\"\n")
        .arg(nativeExe);
}

} // namespace externaltoolconfig
