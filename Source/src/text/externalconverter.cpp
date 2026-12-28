#include "externalconverter.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <atomic>
#include <mutex>
#include <optional>

namespace externalconverter {

namespace {

constexpr qint64 kMaxOutputBytes = 16ll * 1024ll * 1024ll;
constexpr int kMinTimeoutMs = 1000;
constexpr int kMaxTimeoutMs = 120000;

QString trUtf8(const char* s)
{
    return QString::fromUtf8(s);
}

QString generateRuleId()
{
    static std::atomic<quint64> seq{1};
    return QStringLiteral("extconv-%1-%2")
        .arg(QDateTime::currentMSecsSinceEpoch())
        .arg(seq.fetch_add(1, std::memory_order_relaxed));
}

QRegularExpression maskToRegex(const QString& mask)
{
    QString rx;
    rx.reserve(mask.size() * 2 + 4);
    rx.append(QLatin1Char('^'));
    for (const QChar ch : mask) {
        if (ch == QLatin1Char('*')) {
            rx.append(QStringLiteral(".*"));
        } else if (ch == QLatin1Char('?')) {
            rx.append(QLatin1Char('.'));
        } else {
            rx.append(QRegularExpression::escape(QString(ch)));
        }
    }
    rx.append(QLatin1Char('$'));
    return QRegularExpression(rx, QRegularExpression::CaseInsensitiveOption);
}

bool pathMatchesMask(const QString& filePath, const QString& mask)
{
    const QString cleanMask = mask.trimmed();
    if (cleanMask.isEmpty()) return false;
    const QString fileName = QFileInfo(filePath).fileName();
    if (fileName.isEmpty()) return false;
    return maskToRegex(cleanMask).match(fileName).hasMatch();
}

QStringList splitCommandArguments(const QString& commandLine)
{
    QStringList args;
    QString current;
    bool inSingle = false;
    bool inDouble = false;
    const int n = commandLine.size();
    for (int i = 0; i < n; ++i) {
        const QChar ch = commandLine.at(i);
        if (inSingle) {
            if (ch == QLatin1Char('\'')) {
                inSingle = false;
            } else {
                current.append(ch);
            }
            continue;
        }
        if (inDouble) {
            if (ch == QLatin1Char('"')) {
                inDouble = false;
            } else if (ch == QLatin1Char('\\') && i + 1 < n
                       && (commandLine.at(i + 1) == QLatin1Char('"')
                           || commandLine.at(i + 1) == QLatin1Char('\\'))) {
                current.append(commandLine.at(++i));
            } else {
                current.append(ch);
            }
            continue;
        }
        if (ch == QLatin1Char('\'')) {
            inSingle = true;
        } else if (ch == QLatin1Char('"')) {
            inDouble = true;
        } else if (ch.isSpace()) {
            if (!current.isEmpty()) {
                args.append(current);
                current.clear();
            }
        } else {
            current.append(ch);
        }
    }
    if (!current.isEmpty()) {
        args.append(current);
    }
    return args;
}

QString normalizedProgramFileName(const QString& program)
{
    const QString trimmed = program.trimmed();
    const QString base = QFileInfo(trimmed).fileName().toLower();
    return base.isEmpty() ? trimmed.toLower() : base;
}

bool isCmdShellProgram(const QString& program)
{
    const QString base = normalizedProgramFileName(program);
    return base == QLatin1String("cmd")
        || base == QLatin1String("cmd.exe")
        || base.endsWith(QLatin1String(".bat"))
        || base.endsWith(QLatin1String(".cmd"));
}

bool isShellInterpreter(const QString& program)
{
    const QString base = normalizedProgramFileName(program);
    if (isCmdShellProgram(program)) {
        return true;
    }
    return base == QLatin1String("powershell")
        || base == QLatin1String("powershell.exe")
        || base == QLatin1String("pwsh")
        || base == QLatin1String("pwsh.exe")
        || base == QLatin1String("sh")
        || base == QLatin1String("sh.exe")
        || base == QLatin1String("bash")
        || base == QLatin1String("bash.exe")
        || base == QLatin1String("zsh")
        || base == QLatin1String("wsl")
        || base == QLatin1String("wsl.exe")
        || base == QLatin1String("wscript")
        || base == QLatin1String("wscript.exe")
        || base == QLatin1String("cscript")
        || base == QLatin1String("cscript.exe")
        || base == QLatin1String("mshta")
        || base == QLatin1String("mshta.exe")
        || base.endsWith(QLatin1String(".ps1"))
        || base.endsWith(QLatin1String(".vbs"))
        || base.endsWith(QLatin1String(".js"));
}

} // namespace

QStringList parseMaskString(const QString& raw)
{
    QStringList out;
    const QStringList parts = raw.split(QRegularExpression(QStringLiteral("[;,\r\n]+")),
                                        Qt::SkipEmptyParts);
    for (const QString& p : parts) {
        const QString t = p.trimmed();
        if (!t.isEmpty() && !out.contains(t, Qt::CaseInsensitive)) {
            out.append(t);
        }
    }
    return out;
}

QJsonArray rulesToJson(const QVector<Rule>& list)
{
    QJsonArray arr;
    for (const Rule& r : list) {
        if (r.command.trimmed().isEmpty() || r.masks.isEmpty()) continue;
        arr.append(QJsonObject{
            {QStringLiteral("id"), r.id.isEmpty() ? generateRuleId() : r.id},
            {QStringLiteral("name"), r.name.trimmed()},
            {QStringLiteral("masks"), r.masks.join(QLatin1Char(';'))},
            {QStringLiteral("command"), r.command.trimmed()},
            {QStringLiteral("timeoutMs"), qBound(kMinTimeoutMs, r.timeoutMs, kMaxTimeoutMs)},
            {QStringLiteral("enabled"), r.enabled}
        });
    }
    return arr;
}

QVector<Rule> rulesFromJson(const QJsonArray& array)
{
    QVector<Rule> out;
    out.reserve(array.size());
    for (const QJsonValue& val : array) {
        const QJsonObject obj = val.toObject();
        Rule r;
        r.id = obj.value(QStringLiteral("id")).toString();
        if (r.id.isEmpty()) r.id = generateRuleId();
        r.name = obj.value(QStringLiteral("name")).toString().trimmed();
        r.masks = parseMaskString(obj.value(QStringLiteral("masks")).toString());
        r.command = obj.value(QStringLiteral("command")).toString().trimmed();
        r.timeoutMs = qBound(kMinTimeoutMs, obj.value(QStringLiteral("timeoutMs")).toInt(15000), kMaxTimeoutMs);
        r.enabled = obj.value(QStringLiteral("enabled")).toBool(true);
        if (!r.masks.isEmpty() && !r.command.isEmpty()) {
            out.append(r);
        }
    }
    return out;
}

namespace {

struct PersistenceState {
    std::mutex mutex;
    PersistenceBackend backend;
    QByteArray memoryJson;
};

PersistenceState& persistenceState()
{
    static PersistenceState state;
    return state;
}

} // namespace

void setPersistenceBackend(PersistenceBackend backend)
{
    PersistenceState& st = persistenceState();
    const std::lock_guard<std::mutex> lock(st.mutex);
    st.backend = std::move(backend);
}

QVector<Rule> rules()
{
    QByteArray raw;
    {
        PersistenceState& st = persistenceState();
        const std::lock_guard<std::mutex> lock(st.mutex);
        raw = st.backend.readJson ? st.backend.readJson() : st.memoryJson;
    }
    if (raw.isEmpty()) return {};
    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    if (!doc.isArray()) return {};
    return rulesFromJson(doc.array());
}

void setRules(const QVector<Rule>& newRules)
{
    const QByteArray payload = QJsonDocument(rulesToJson(newRules)).toJson(QJsonDocument::Compact);
    PersistenceState& st = persistenceState();
    const std::lock_guard<std::mutex> lock(st.mutex);
    if (st.backend.writeJson) {
        st.backend.writeJson(payload);
    } else {
        st.memoryJson = payload;
    }
}

void reset()
{
    PersistenceState& st = persistenceState();
    const std::lock_guard<std::mutex> lock(st.mutex);
    if (st.backend.resetStore) {
        st.backend.resetStore();
    } else {
        st.memoryJson.clear();
    }
}

std::optional<Rule> matchRule(const QString& filePath)
{
    if (filePath.trimmed().isEmpty()) return std::nullopt;
    const QVector<Rule> all = rules();
    for (const Rule& r : all) {
        if (!r.enabled || r.command.trimmed().isEmpty()) continue;
        for (const QString& m : r.masks) {
            if (pathMatchesMask(filePath, m)) {
                return r;
            }
        }
    }
    return std::nullopt;
}

bool hasConverterForPath(const QString& filePath)
{
    return matchRule(filePath).has_value();
}

bool runRule(const Rule& rule,
             const QString& filePath,
             QString* textOut,
             QString* error,
             const std::function<bool()>& shouldCancel)
{
    if (!textOut) {
        if (error) *error = trUtf8("外部转换器输出目标为空。");
        return false;
    }
    textOut->clear();
    const QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        if (error) *error = trUtf8("待转换文件不存在：%1").arg(filePath);
        return false;
    }
    const QString cmdLine = rule.command.trimmed();
    if (cmdLine.isEmpty()) {
        if (error) *error = trUtf8("外部转换器命令为空。");
        return false;
    }

    std::optional<QTemporaryDir> tempDir;
    const bool usesTargetPlaceholder = cmdLine.contains(QStringLiteral("%t"), Qt::CaseInsensitive);
    const bool usesTargetEnv = cmdLine.contains(QStringLiteral("COMPARE_OUTPUT_FILE"), Qt::CaseInsensitive);
    const bool usesTargetFile = usesTargetPlaceholder || usesTargetEnv;
    const bool referencesEnvSource = cmdLine.contains(QStringLiteral("COMPARE_INPUT_FILE"), Qt::CaseInsensitive);
    QString targetPath;
    if (usesTargetFile) {
        tempDir.emplace();
        if (!tempDir->isValid()) {
            if (error) *error = trUtf8("无法创建临时目录用于外部转换器输出。");
            return false;
        }
        targetPath = tempDir->filePath(QStringLiteral("converted_output.txt"));
    }

    QStringList tokens = splitCommandArguments(cmdLine);
    if (tokens.isEmpty()) {
        if (error) *error = trUtf8("无法解析外部转换器命令行。");
        return false;
    }

    const QString program = tokens.takeFirst();
    const bool shellProgram = isShellInterpreter(program);
    if (shellProgram) {
        bool hasInjectedPlaceholder = false;
        for (const QString& tok : std::as_const(tokens)) {
            if (tok.contains(QStringLiteral("%s"), Qt::CaseInsensitive)
                || tok.contains(QStringLiteral("%t"), Qt::CaseInsensitive)) {
                hasInjectedPlaceholder = true;
                break;
            }
        }
        if (hasInjectedPlaceholder) {
            if (error) {
                *error = trUtf8("为防止特殊文件名触发命令注入，调用命令行解释器（%1）时禁止直接拼接 %s 或 %t；"
                                "请改用环境变量 $env:COMPARE_INPUT_FILE 与 $env:COMPARE_OUTPUT_FILE。")
                             .arg(program);
            }
            return false;
        }
        if (isCmdShellProgram(program)
            && (cmdLine.contains(QStringLiteral("%COMPARE_INPUT_FILE%"), Qt::CaseInsensitive)
                || cmdLine.contains(QStringLiteral("%COMPARE_OUTPUT_FILE%"), Qt::CaseInsensitive))) {
            if (error) {
                *error = trUtf8("cmd 批处理对 %COMPARE_INPUT_FILE% / %COMPARE_OUTPUT_FILE% 的展开存在命令注入风险，"
                                "请改用 PowerShell（$env:COMPARE_INPUT_FILE）或直接调用目标可执行程序。");
            }
            return false;
        }
    }

    const QString nativeSrc = QDir::toNativeSeparators(fi.absoluteFilePath());
    const QString nativeDst = QDir::toNativeSeparators(targetPath);
    bool substitutedSource = false;
    if (!shellProgram) {
        for (QString& tok : tokens) {
            QString expanded;
            expanded.reserve(tok.size());
            for (int i = 0; i < tok.size(); ++i) {
                if (tok.at(i) == QLatin1Char('%') && i + 1 < tok.size()) {
                    const QChar next = tok.at(i + 1).toLower();
                    if (next == QLatin1Char('s')) {
                        expanded.append(nativeSrc);
                        substitutedSource = true;
                        ++i;
                        continue;
                    }
                    if (usesTargetPlaceholder && next == QLatin1Char('t')) {
                        expanded.append(nativeDst);
                        ++i;
                        continue;
                    }
                }
                expanded.append(tok.at(i));
            }
            tok = expanded;
        }
        if (!substitutedSource && !referencesEnvSource) {
            tokens.append(nativeSrc);
        }
    }

    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("COMPARE_INPUT_FILE"), nativeSrc);
    if (usesTargetFile) {
        env.insert(QStringLiteral("COMPARE_OUTPUT_FILE"), nativeDst);
    }
    proc.setProcessEnvironment(env);
    proc.setProgram(program);
    proc.setArguments(tokens);
    proc.start(QIODevice::ReadOnly);
    if (!proc.waitForStarted(3000)) {
        if (error) {
            *error = trUtf8("无法启动外部转换器“%1”（程序：%2）：%3")
                         .arg(rule.name.isEmpty() ? program : rule.name, program, proc.errorString());
        }
        return false;
    }

    const int timeoutMs = qBound(kMinTimeoutMs, rule.timeoutMs, kMaxTimeoutMs);
    QElapsedTimer timer;
    timer.start();
    QByteArray stdoutBuf;
    QByteArray stderrBuf;
    bool overflow = false;

    while (proc.state() != QProcess::NotRunning) {
        if (shouldCancel && shouldCancel()) {
            proc.kill();
            proc.waitForFinished(1000);
            if (error) *error = trUtf8("外部转换已取消。");
            return false;
        }
        if (timer.elapsed() > timeoutMs) {
            proc.kill();
            proc.waitForFinished(1000);
            if (error) {
                *error = trUtf8("外部转换器“%1”执行超时（超过 %2 秒）。")
                             .arg(rule.name.isEmpty() ? program : rule.name)
                             .arg(timeoutMs / 1000);
            }
            return false;
        }
        proc.waitForReadyRead(50);
        const QByteArray chunk = proc.readAllStandardOutput();
        if (!usesTargetFile && !chunk.isEmpty()) {
            if (stdoutBuf.size() + chunk.size() > kMaxOutputBytes) {
                overflow = true;
                proc.kill();
                proc.waitForFinished(1000);
                break;
            }
            stdoutBuf.append(chunk);
        }
        const QByteArray errChunk = proc.readAllStandardError();
        if (!errChunk.isEmpty() && stderrBuf.size() < 4096) {
            stderrBuf.append(errChunk.left(4096 - stderrBuf.size()));
        }
    }
    if (!usesTargetFile && !overflow) {
        const QByteArray tail = proc.readAllStandardOutput();
        if (stdoutBuf.size() + tail.size() > kMaxOutputBytes) {
            overflow = true;
        } else {
            stdoutBuf.append(tail);
        }
    }
    if (stderrBuf.size() < 4096) {
        stderrBuf.append(proc.readAllStandardError().left(4096 - stderrBuf.size()));
    }

    if (overflow) {
        if (error) {
            *error = trUtf8("外部转换器输出超过 16 MiB 上限，已中止。");
        }
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        const QString errPreview = QString::fromLocal8Bit(stderrBuf).trimmed().left(240);
        if (error) {
            *error = errPreview.isEmpty()
                ? trUtf8("外部转换器“%1”执行失败（退出码 %2）。")
                      .arg(rule.name.isEmpty() ? program : rule.name)
                      .arg(proc.exitCode())
                : trUtf8("外部转换器“%1”执行失败（退出码 %2）：%3")
                      .arg(rule.name.isEmpty() ? program : rule.name)
                      .arg(proc.exitCode())
                      .arg(errPreview);
        }
        return false;
    }

    QByteArray rawOutput;
    if (usesTargetFile) {
        const QFileInfo outInfo(targetPath);
        if (!outInfo.exists() || !outInfo.isFile()) {
            if (error) {
                *error = trUtf8("外部转换器未生成目标输出文件。");
            }
            return false;
        }
        if (outInfo.size() > kMaxOutputBytes) {
            if (error) {
                *error = trUtf8("外部转换器生成的输出文件超过 16 MiB 上限。");
            }
            return false;
        }
        if (!atomicwriter::readBoundedFile(targetPath, kMaxOutputBytes, &rawOutput, error)) {
            return false;
        }
    } else {
        rawOutput = stdoutBuf;
    }

    if (!textcodec::decodeBytes(rawOutput, textOut, nullptr, nullptr, nullptr)) {
        *textOut = textcodec::decodePreview(rawOutput, false);
    }
    return true;
}

bool convertToText(const QString& filePath,
                   QString* textOut,
                   QString* error,
                   const std::function<bool()>& shouldCancel)
{
    const auto matched = matchRule(filePath);
    if (!matched.has_value()) {
        if (error) *error = trUtf8("未找到匹配该文件的外部转换器规则：%1").arg(filePath);
        return false;
    }
    return runRule(*matched, filePath, textOut, error, shouldCancel);
}

QVector<Rule> samplePresets()
{
    return {
        {QStringLiteral("preset-jq"), trUtf8("JSON 键排序格式化 (jq)"),
         {QStringLiteral("*.json")}, QStringLiteral("jq -S . \"%s\""), 15000, true},
        {QStringLiteral("preset-python-pretty"), trUtf8("Python JSON 规范化"),
         {QStringLiteral("*.json")}, QStringLiteral("python -m json.tool --sort-keys \"%s\""), 15000, true},
        {QStringLiteral("preset-powershell-sort"), trUtf8("按行排序输出 (PowerShell)"),
         {QStringLiteral("*.sorted.txt")},
         QStringLiteral("powershell -NoProfile -Command \"Get-Content -LiteralPath $env:COMPARE_INPUT_FILE | Sort-Object\""),
         15000, true}
    };
}

} // namespace externalconverter
