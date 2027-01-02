#include "settingsstore.h"
#include "apppaths.h"
#include "externalconverter.h"
#include "i18n.h"
#include "workflowid.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QSet>

#include <atomic>
#include <mutex>

namespace settingsstore {

namespace {

inline constexpr const char* kMainWindowGeometry = "mainWindow/geometry";
inline constexpr const char* kLanguage = "app/language";
inline constexpr const char* kSingleInstance = "app/singleInstance";

void flushPendingSync();

QString normalizeSessionPathForKey(const QString& sessionPath)
{
    QString normalized = QDir::cleanPath(QDir::fromNativeSeparators(sessionPath.trimmed()));
    while (normalized.size() > 1 && normalized.endsWith(QLatin1Char('/'))) {
        if (normalized.size() == 3 && normalized.at(1) == QLatin1Char(':')) {
            break;
        }
        normalized.chop(1);
    }
#ifdef Q_OS_WIN
    normalized = normalized.toLower();
#endif
    return normalized;
}

QString sessionFolderKey(const QString& sessionPath)
{
    const QString canonical = normalizeSessionPathForKey(sessionPath);
    return QString::fromLatin1(kSavedSessionFoldersPrefix)
        + QString::fromLatin1(
            QCryptographicHash::hash(canonical.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QString sessionPinnedKey(const QString& sessionPath)
{
    const QString canonical = normalizeSessionPathForKey(sessionPath);
    return QString::fromLatin1(kSavedSessionPinnedPrefix)
        + QString::fromLatin1(
            QCryptographicHash::hash(canonical.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QString formatEnabledKey(const QString& id)
{
    return QStringLiteral("formats/enabled/") + id;
}

QString formatMasksKey(const QString& id)
{
    return QStringLiteral("formats/masks/") + id;
}

constexpr const char* kExternalConvertersGroup = "ExternalConverters";
constexpr const char* kExternalConvertersJsonKey = "rulesJson";

struct CachedMirror {
    bool loaded = false;
    QString scopeId;
    QHash<QString, QVariant> values;
    int batchDepth = 0;
    QHash<QString, QVariant> pendingWrites;
    QSet<QString> pendingRemovals;
};

std::mutex& mirrorMutex()
{
    static std::mutex m;
    return m;
}

CachedMirror& cachedMirror()
{
    static CachedMirror mirror;
    return mirror;
}

std::atomic<std::uint64_t>& generationCounter()
{
    static std::atomic<std::uint64_t> gen{1};
    return gen;
}

std::atomic<std::uint64_t>& openCounter()
{
    static std::atomic<std::uint64_t> count{0};
    return count;
}

QSettings openDirectUnlocked(const QString& iniPath)
{
    openCounter().fetch_add(1, std::memory_order_relaxed);
    if (!iniPath.isEmpty()) {
        return QSettings(iniPath, QSettings::IniFormat);
    }
    return QSettings(QSettings::defaultFormat(),
                     QSettings::UserScope,
                     QString::fromLatin1(kOrganization),
                     QString::fromLatin1(kApplication));
}

QString currentScopeId(const QString& iniPath)
{
    if (!iniPath.isEmpty()) {
        return QStringLiteral("ini:") + iniPath;
    }
    return QStringLiteral("native:") + QString::fromLatin1(kOrganization)
        + QLatin1Char('/') + QString::fromLatin1(kApplication);
}

void ensureMirrorLoadedLocked(const QString& iniPath)
{
    CachedMirror& m = cachedMirror();
    const QString scope = currentScopeId(iniPath);
    if (m.loaded && m.scopeId == scope) {
        return;
    }
    m.values.clear();
    m.scopeId = scope;
    const QSettings settings = openDirectUnlocked(iniPath);
    const QStringList keys = settings.allKeys();
    m.values.reserve(keys.size());
    for (const QString& k : keys) {
        m.values.insert(k, settings.value(k));
    }
    m.loaded = true;
}

void removePrefixFromHash(QHash<QString, QVariant>& map, const QString& prefix)
{
    map.remove(prefix);
    const QString slashPrefix = prefix.endsWith(QLatin1Char('/')) ? prefix : (prefix + QLatin1Char('/'));
    for (auto it = map.begin(); it != map.end();) {
        if (it.key().startsWith(slashPrefix)) {
            it = map.erase(it);
        } else {
            ++it;
        }
    }
}

std::atomic<bool>& debouncedFlushScheduled()
{
    static std::atomic<bool> scheduled{false};
    return scheduled;
}

void ensurePostRoutineInstalled()
{
    static std::atomic<bool> installed{false};
    if (!installed.exchange(true, std::memory_order_acq_rel)) {
        qAddPostRoutine([]() {
            flushPendingSync();
        });
    }
}

class DebouncedFlushRelay final : public QObject {
public:
    explicit DebouncedFlushRelay(QObject* parent = nullptr) : QObject(parent) {}

    void schedule()
    {
        if (timerId_ != 0) killTimer(timerId_);
        timerId_ = startTimer(300);
    }

protected:
    void timerEvent(QTimerEvent* event) override
    {
        Q_UNUSED(event);
        if (timerId_ != 0) {
            killTimer(timerId_);
            timerId_ = 0;
        }
        debouncedFlushScheduled().store(false, std::memory_order_release);
        flushPendingSync();
    }

private:
    int timerId_ = 0;
};

void scheduleDebouncedFlush()
{
    QCoreApplication* app = QCoreApplication::instance();
    if (!app) {
        return;
    }
    ensurePostRoutineInstalled();
    if (debouncedFlushScheduled().exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    QMetaObject::invokeMethod(app, [app]() {
        static QPointer<DebouncedFlushRelay> relay;
        if (!relay) {
            relay = new DebouncedFlushRelay(app);
        }
        relay->schedule();
    }, Qt::QueuedConnection);
}

std::atomic<bool>& portableWriteFailedFlag()
{
    static std::atomic<bool> failed{false};
    return failed;
}

void flushPendingLocked(const QString& iniPath)
{
    CachedMirror& m = cachedMirror();
    if (m.pendingWrites.isEmpty() && m.pendingRemovals.isEmpty()) {
        return;
    }
    QSettings settings = openDirectUnlocked(iniPath);
    for (const QString& key : std::as_const(m.pendingRemovals)) {
        settings.remove(key);
    }
    for (auto it = m.pendingWrites.constBegin(); it != m.pendingWrites.constEnd(); ++it) {
        settings.setValue(it.key(), it.value());
    }
    settings.sync();
    if (!iniPath.isEmpty() && settings.status() == QSettings::AccessError) {
        portableWriteFailedFlag().store(true, std::memory_order_release);
    }
    m.pendingWrites.clear();
    m.pendingRemovals.clear();
}

void flushPendingSync()
{
    const QString iniPath = portableConfigPath();
    const std::lock_guard<std::mutex> lock(mirrorMutex());
    if (cachedMirror().batchDepth == 0) {
        flushPendingLocked(iniPath);
    }
}

bool hasCachedKey(const QString& key)
{
    const QString iniPath = portableConfigPath();
    const std::lock_guard<std::mutex> lock(mirrorMutex());
    ensureMirrorLoadedLocked(iniPath);
    return cachedMirror().values.contains(key);
}

QByteArray readExternalConvertersJson()
{
    const QString key = QString::fromLatin1(kExternalConvertersGroup)
        + QLatin1Char('/') + QString::fromLatin1(kExternalConvertersJsonKey);
    return readCachedValue(key).toByteArray();
}

void writeExternalConvertersJson(const QByteArray& jsonBytes)
{
    const QString key = QString::fromLatin1(kExternalConvertersGroup)
        + QLatin1Char('/') + QString::fromLatin1(kExternalConvertersJsonKey);
    writeCachedValue(key, jsonBytes, true);
}

void resetExternalConverters()
{
    removeCachedKey(QString::fromLatin1(kExternalConvertersGroup), true);
}

} // namespace

void setPortableConfigPath(const QString& iniPath)
{
    flushPendingSync();
    apppaths::setPortableConfigOverride(iniPath);
    portableWriteFailedFlag().store(false, std::memory_order_release);
    invalidateCache();
}

QString portableConfigPath()
{
    return apppaths::portableConfigPath();
}

QString portableDataDir()
{
    return apppaths::isPortableMode() ? apppaths::appLocalDataDir() : QString();
}

bool isPortableMode()
{
    return apppaths::isPortableMode();
}

bool isPortableConfigReadOnly(QString* reasonOut)
{
    const QString iniPath = portableConfigPath();
    if (iniPath.isEmpty()) {
        return false;
    }
    if (portableWriteFailedFlag().load(std::memory_order_acquire)) {
        if (reasonOut) {
            *reasonOut = i18n::tr("便携配置文件不可写：%1").arg(QDir::toNativeSeparators(iniPath));
        }
        return true;
    }
    const QFileInfo fi(iniPath);
    if (fi.exists()) {
        QFile probe(iniPath);
        if (!probe.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) {
            if (reasonOut) {
                *reasonOut = i18n::tr("便携配置文件处于只读状态，设置修改将无法保存：%1")
                    .arg(QDir::toNativeSeparators(iniPath));
            }
            return true;
        }
        probe.close();
        return false;
    }
    const QDir dir = fi.dir();
    if (!dir.exists()) {
        if (reasonOut) {
            *reasonOut = i18n::tr("便携配置目录不存在：%1")
                .arg(QDir::toNativeSeparators(dir.absolutePath()));
        }
        return true;
    }
    const QString probePath = dir.filePath(QStringLiteral(".bfc_write_probe_%1.tmp")
        .arg(QCoreApplication::applicationPid()));
    QFile probe(probePath);
    if (!probe.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (reasonOut) {
            *reasonOut = i18n::tr("便携配置目录不可写，设置修改将无法保存：%1")
                .arg(QDir::toNativeSeparators(dir.absolutePath()));
        }
        return true;
    }
    probe.close();
    QFile::remove(probePath);
    return false;
}

void invalidateCache()
{
    flushPendingSync();
    {
        const std::lock_guard<std::mutex> lock(mirrorMutex());
        CachedMirror& m = cachedMirror();
        m.loaded = false;
        m.values.clear();
    }
    generationCounter().fetch_add(1, std::memory_order_acq_rel);
}

std::uint64_t cacheGeneration()
{
    return generationCounter().load(std::memory_order_acquire);
}

std::uint64_t directOpenCount()
{
    return openCounter().load(std::memory_order_relaxed);
}

BatchWriteScope::BatchWriteScope()
{
    const std::lock_guard<std::mutex> lock(mirrorMutex());
    ++cachedMirror().batchDepth;
}

BatchWriteScope::~BatchWriteScope()
{
    const QString iniPath = portableConfigPath();
    const std::lock_guard<std::mutex> lock(mirrorMutex());
    CachedMirror& m = cachedMirror();
    if (m.batchDepth > 0) {
        --m.batchDepth;
    }
    if (m.batchDepth == 0) {
        flushPendingLocked(iniPath);
    }
}

QVariant readCachedValue(const QString& key, const QVariant& defaultValue)
{
    const QString iniPath = portableConfigPath();
    const std::lock_guard<std::mutex> lock(mirrorMutex());
    ensureMirrorLoadedLocked(iniPath);
    const auto it = cachedMirror().values.constFind(key);
    return (it != cachedMirror().values.constEnd()) ? it.value() : defaultValue;
}

void writeCachedValue(const QString& key, const QVariant& value, bool syncImmediately)
{
    const QString iniPath = portableConfigPath();
    bool needSchedule = false;
    {
        const std::lock_guard<std::mutex> lock(mirrorMutex());
        ensureMirrorLoadedLocked(iniPath);
        CachedMirror& m = cachedMirror();
        const auto existing = m.values.constFind(key);
        if (existing != m.values.constEnd() && existing.value() == value) {
            return;
        }
        m.values.insert(key, value);
        m.pendingRemovals.remove(key);
        m.pendingWrites.insert(key, value);
        if (m.batchDepth > 0) {
            return;
        }
        if (syncImmediately || !QCoreApplication::instance()) {
            flushPendingLocked(iniPath);
            return;
        }
        needSchedule = true;
    }
    if (needSchedule) {
        scheduleDebouncedFlush();
    }
}

void removeCachedKey(const QString& key, bool syncImmediately)
{
    const QString iniPath = portableConfigPath();
    bool needSchedule = false;
    {
        const std::lock_guard<std::mutex> lock(mirrorMutex());
        ensureMirrorLoadedLocked(iniPath);
        CachedMirror& m = cachedMirror();
        removePrefixFromHash(m.values, key);
        removePrefixFromHash(m.pendingWrites, key);
        m.pendingRemovals.insert(key);
        if (m.batchDepth > 0) {
            return;
        }
        if (syncImmediately || !QCoreApplication::instance()) {
            flushPendingLocked(iniPath);
            return;
        }
        needSchedule = true;
    }
    if (needSchedule) {
        scheduleDebouncedFlush();
    }
}

QSettings open()
{
    // Direct QSettings callers (e.g., tests or external tools) may mutate keys outside the mirror.
    invalidateCache();
    return openDirectUnlocked(portableConfigPath());
}

bool readSingleInstance()
{
    return readCachedValue(QString::fromLatin1(kSingleInstance), true).toBool();
}

void writeSingleInstance(bool enabled)
{
    writeCachedValue(QString::fromLatin1(kSingleInstance), enabled, true);
}

QString readLanguage()
{
    return i18n::normalizeLanguageCode(
        readCachedValue(QString::fromLatin1(kLanguage),
                        QString::fromLatin1(i18n::kDefaultLanguage)).toString());
}

void writeLanguage(const QString& language)
{
    writeCachedValue(QString::fromLatin1(kLanguage),
                     i18n::normalizeLanguageCode(language), true);
}

bool readAutoReloadExternalChanges()
{
    return readCachedValue(QString::fromLatin1(kAutoReloadExternalChanges), false).toBool();
}

void writeAutoReloadExternalChanges(bool enabled)
{
    writeCachedValue(QString::fromLatin1(kAutoReloadExternalChanges), enabled, true);
}

BinaryHexPreferences readBinaryHexPreferences()
{
    BinaryHexPreferences prefs;
    const int savedFont = readCachedValue(QStringLiteral("binary/hexFontSize"), 0).toInt();
    prefs.fontSize = (savedFont >= 8 && savedFont <= 24) ? savedFont : 0;
    const int savedBpl = readCachedValue(QStringLiteral("binary/bytesPerLine"), 16).toInt();
    prefs.bytesPerLine = (savedBpl >= 1 && savedBpl <= 256) ? savedBpl : 16;
    prefs.showAsciiColumn = readCachedValue(QStringLiteral("binary/showAsciiColumn"), true).toBool();
    return prefs;
}

void writeBinaryHexFontSize(int pointSize)
{
    if (pointSize >= 8 && pointSize <= 24) {
        writeCachedValue(QStringLiteral("binary/hexFontSize"), pointSize, false);
    } else {
        removeCachedKey(QStringLiteral("binary/hexFontSize"), false);
    }
}

void writeBinaryBytesPerLine(int bytesPerLine)
{
    if (bytesPerLine >= 1 && bytesPerLine <= 256) {
        writeCachedValue(QStringLiteral("binary/bytesPerLine"), bytesPerLine, false);
    }
}

void writeBinaryShowAsciiColumn(bool visible)
{
    writeCachedValue(QStringLiteral("binary/showAsciiColumn"), visible, false);
}

QStringList readFilterHistory(const QString& key)
{
    return readCachedValue(key).toStringList();
}

void writeFilterHistory(const QString& key, const QStringList& entries)
{
    writeCachedValue(key, entries, false);
}

QByteArray readMainWindowGeometry()
{
    return readCachedValue(QString::fromLatin1(kMainWindowGeometry)).toByteArray();
}

void writeMainWindowGeometry(const QByteArray& geometry)
{
    writeCachedValue(QString::fromLatin1(kMainWindowGeometry), geometry, true);
}

QStringList readSavedSessionPaths(int limit)
{
    const QStringList paths = readCachedValue(QStringLiteral("home/savedSessionPaths")).toStringList();
    QStringList uniquePaths;
    for (const QString& path : paths) {
        const QString normalized = QDir::toNativeSeparators(path.trimmed());
        if (!normalized.isEmpty() && !uniquePaths.contains(normalized)) {
            uniquePaths.append(normalized);
        }
        if (limit > 0 && uniquePaths.size() >= limit) {
            break;
        }
    }
    return uniquePaths;
}

void writeSavedSessionPaths(const QStringList& paths)
{
    writeCachedValue(QStringLiteral("home/savedSessionPaths"), paths, true);
}

QString normalizeSessionFolderPath(const QString& raw)
{
    QString normalized = raw;
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QStringList rawParts = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList parts;
    parts.reserve(rawParts.size());
    for (const QString& p : rawParts) {
        const QString t = p.trimmed();
        if (t.isEmpty() || t == QLatin1String(".") || t == QLatin1String("..")) {
            continue;
        }
        parts.append(t);
    }
    const QString joined = parts.join(QLatin1Char('/'));
    if (joined.isEmpty()
        || joined == QLatin1String(i18n::kDefaultSessionFolderToken)
        || joined.compare(QLatin1String("default"), Qt::CaseInsensitive) == 0) {
        return QString();
    }
    return joined;
}

QString readSavedSessionFolder(const QString& sessionPath)
{
    const QString key = sessionFolderKey(sessionPath);
    if (hasCachedKey(key)) {
        return normalizeSessionFolderPath(readCachedValue(key).toString());
    }
    return QString();
}

void writeSavedSessionFolder(const QString& sessionPath, const QString& folder)
{
    const QString key = sessionFolderKey(sessionPath);
    const QString trimmed = normalizeSessionFolderPath(folder);
    if (trimmed.isEmpty()) {
        removeCachedKey(key, true);
    } else {
        writeCachedValue(key, trimmed, true);
    }
}

bool readSavedSessionPinned(const QString& sessionPath)
{
    const QString key = sessionPinnedKey(sessionPath);
    if (hasCachedKey(key)) {
        return readCachedValue(key, false).toBool();
    }
    return false;
}

void writeSavedSessionPinned(const QString& sessionPath, bool pinned)
{
    const QString key = sessionPinnedKey(sessionPath);
    if (!pinned) {
        removeCachedKey(key, true);
    } else {
        writeCachedValue(key, true, true);
    }
}

namespace {

bool isValidAutoSessionEntry(const AutoSessionRecord& rec)
{
    if (rec.workflowId.trimmed().isEmpty() || rec.state.isEmpty()) {
        return false;
    }
    if (rec.workflowId == QLatin1String(workflowid::kBinary)
        && (rec.state.value(QStringLiteral("binaryLeftPath")).toString().trimmed().isEmpty()
            || rec.state.value(QStringLiteral("binaryRightPath")).toString().trimmed().isEmpty())) {
        return false;
    }
    return true;
}

QString autoSessionDedupKey(const AutoSessionRecord& rec)
{
    const QString wf = rec.workflowId.trimmed().toLower();
    const QString title = rec.title.trimmed();
    QStringList pathHints;
    const QStringList keys = rec.state.keys();
    for (const QString& key : keys) {
        if (key.contains(QStringLiteral("Path"), Qt::CaseInsensitive)
            || key.contains(QStringLiteral("File"), Qt::CaseInsensitive)
            || key.contains(QStringLiteral("Dir"), Qt::CaseInsensitive)) {
            const QString v = rec.state.value(key).toString().trimmed();
            if (!v.isEmpty()) {
                pathHints.append(key + QLatin1Char('=') + v.toLower());
            }
        }
    }
    pathHints.sort();
    return wf + QLatin1Char('|') + (pathHints.isEmpty() ? title : pathHints.join(QLatin1Char(';')));
}

} // namespace

QList<AutoSessionRecord> readAutoSessionHistory(int limit)
{
    QList<AutoSessionRecord> history;
    const int capped = qBound(1, limit, kMaxAutoSessionHistory);
    const QByteArray rawHistory = readCachedValue(QStringLiteral("home/autoSession/historyJson")).toByteArray();
    if (!rawHistory.isEmpty()) {
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(rawHistory, &err);
        if (err.error == QJsonParseError::NoError && doc.isArray()) {
            const QJsonArray arr = doc.array();
            for (const QJsonValue& val : arr) {
                if (history.size() >= capped) break;
                if (!val.isObject()) continue;
                const QJsonObject entry = val.toObject();
                AutoSessionRecord rec;
                const QString wfId = entry.value(QStringLiteral("workflowId")).toString().trimmed();
                rec.workflowId = wfId.isEmpty() ? QString::fromLatin1(workflowid::kBinary) : wfId;
                const QString title = entry.value(QStringLiteral("title")).toString().trimmed();
                rec.title = title.isEmpty() ? i18n::tr("上次比较会话") : title;
                rec.state = entry.value(QStringLiteral("state")).toObject();
                if (isValidAutoSessionEntry(rec)) {
                    history.append(rec);
                }
            }
            if (!history.isEmpty()) {
                return history;
            }
        }
    }

    // Legacy single-slot fallback
    if (!readCachedValue(QStringLiteral("home/autoSession/enabled"), false).toBool()) {
        return history;
    }
    const QByteArray raw = readCachedValue(QStringLiteral("home/autoSession/stateJson")).toByteArray();
    if (raw.isEmpty()) {
        return history;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return history;
    }
    AutoSessionRecord rec;
    const QString wfId = readCachedValue(QStringLiteral("home/autoSession/workflowId")).toString().trimmed();
    rec.workflowId = wfId.isEmpty() ? QString::fromLatin1(workflowid::kBinary) : wfId;
    const QString savedTitle = readCachedValue(QStringLiteral("home/autoSession/title")).toString().trimmed();
    rec.title = savedTitle.isEmpty() ? i18n::tr("上次比较会话") : savedTitle;
    rec.state = doc.object();
    if (isValidAutoSessionEntry(rec)) {
        history.append(rec);
    }
    return history;
}

bool readAutoSessionRecord(AutoSessionRecord* record)
{
    if (!record) {
        return false;
    }
    const QList<AutoSessionRecord> history = readAutoSessionHistory(1);
    if (history.isEmpty()) {
        return false;
    }
    *record = history.first();
    return true;
}

void writeAutoSessionRecord(const AutoSessionRecord& record)
{
    AutoSessionRecord normalized = record;
    normalized.workflowId = normalized.workflowId.trimmed();
    normalized.title = normalized.title.trimmed();
    if (!isValidAutoSessionEntry(normalized)) {
        return;
    }
    QList<AutoSessionRecord> history = readAutoSessionHistory(kMaxAutoSessionHistory);
    const QString incomingKey = autoSessionDedupKey(normalized);
    QList<AutoSessionRecord> updated;
    updated.reserve(kMaxAutoSessionHistory);
    updated.append(normalized);
    for (const AutoSessionRecord& existing : std::as_const(history)) {
        if (updated.size() >= kMaxAutoSessionHistory) break;
        if (autoSessionDedupKey(existing) == incomingKey) continue;
        updated.append(existing);
    }
    QJsonArray arr;
    for (const AutoSessionRecord& rec : std::as_const(updated)) {
        QJsonObject obj;
        obj.insert(QStringLiteral("workflowId"), rec.workflowId);
        obj.insert(QStringLiteral("title"), rec.title);
        obj.insert(QStringLiteral("state"), rec.state);
        arr.append(obj);
    }
    writeCachedValue(QStringLiteral("home/autoSession/historyJson"),
                     QJsonDocument(arr).toJson(QJsonDocument::Compact), false);
    writeCachedValue(QStringLiteral("home/autoSession/enabled"), true, false);
    writeCachedValue(QStringLiteral("home/autoSession/workflowId"), normalized.workflowId, false);
    writeCachedValue(QStringLiteral("home/autoSession/title"), normalized.title, false);
    writeCachedValue(QStringLiteral("home/autoSession/stateJson"),
                     QJsonDocument(normalized.state).toJson(QJsonDocument::Compact), false);
}

bool readCleanExitFlag()
{
    return readCachedValue(QStringLiteral("recovery/cleanExit"), true).toBool();
}

void writeCleanExitFlag(bool clean)
{
    writeCachedValue(QStringLiteral("recovery/cleanExit"), clean, true);
}

bool consumeAutoRestoreOnce()
{
    const bool pending = readCachedValue(QStringLiteral("recovery/autoRestoreOnce"), false).toBool();
    if (pending) {
        removeCachedKey(QStringLiteral("recovery/autoRestoreOnce"), true);
    }
    return pending;
}

void writeAutoRestoreOnce(bool enabled)
{
    if (enabled) {
        writeCachedValue(QStringLiteral("recovery/autoRestoreOnce"), true, true);
    } else {
        removeCachedKey(QStringLiteral("recovery/autoRestoreOnce"), true);
    }
}

QByteArray readRecoveryWorkspaceJson()
{
    return readCachedValue(QStringLiteral("recovery/workspaceJson")).toByteArray();
}

void writeRecoveryWorkspaceJson(const QByteArray& json)
{
    writeCachedValue(QStringLiteral("recovery/workspaceJson"), json, false);
}

void clearRecoveryWorkspace()
{
    removeCachedKey(QStringLiteral("recovery/workspaceJson"), false);
}

QString readLastPromptedCrashDump()
{
    return readCachedValue(QStringLiteral("recovery/lastPromptedDump")).toString();
}

void writeLastPromptedCrashDump(const QString& dumpFileName)
{
    if (dumpFileName.trimmed().isEmpty()) {
        removeCachedKey(QStringLiteral("recovery/lastPromptedDump"), true);
    } else {
        writeCachedValue(QStringLiteral("recovery/lastPromptedDump"), dumpFileName.trimmed(), true);
    }
}

bool readFormatEnabled(const QString& id, bool defaultValue)
{
    return readCachedValue(formatEnabledKey(id), defaultValue).toBool();
}

void writeFormatEnabled(const QString& id, bool enabled)
{
    writeCachedValue(formatEnabledKey(id), enabled, true);
}

bool readFormatMasks(const QString& id, QStringList* masksOut)
{
    if (!masksOut) {
        return false;
    }
    const QString key = formatMasksKey(id);
    if (!hasCachedKey(key)) {
        return false;
    }
    *masksOut = readCachedValue(key).toStringList();
    return true;
}

void writeFormatMasks(const QString& id, const QStringList& masks)
{
    writeCachedValue(formatMasksKey(id), masks, true);
}

void removeFormatMasks(const QString& id)
{
    removeCachedKey(formatMasksKey(id), true);
}

void resetFormatMasks()
{
    removeCachedKey(QStringLiteral("formats/masks"), true);
}

void resetFormats()
{
    removeCachedKey(QStringLiteral("formats"), true);
}

void installExternalConverterBackend()
{
    externalconverter::PersistenceBackend backend;
    backend.readJson = &readExternalConvertersJson;
    backend.writeJson = &writeExternalConvertersJson;
    backend.resetStore = &resetExternalConverters;
    externalconverter::setPersistenceBackend(std::move(backend));
}

} // namespace settingsstore
