#include "settingsstore.h"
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

std::mutex& portableMutex()
{
    static std::mutex m;
    return m;
}

QString& portablePathOverride()
{
    static QString path;
    return path;
}

struct AutoPortableCache {
    bool probed = false;
    QString appDir;
    QString detectedIni;
};

AutoPortableCache& autoPortableCache()
{
    static AutoPortableCache cache;
    return cache;
}

QString resolvePortableConfigPathLocked()
{
    const QString& explicitPath = portablePathOverride();
    if (!explicitPath.isEmpty()) {
        return explicitPath;
    }

    const QString envFile = qEnvironmentVariable(appidentity::kPortableConfigEnvVar).trimmed();
    if (!envFile.isEmpty()) {
        return QDir::cleanPath(QFileInfo(envFile).absoluteFilePath());
    }

    if (QCoreApplication::instance()) {
        const QString appDir = QCoreApplication::applicationDirPath();
        if (!appDir.isEmpty()) {
            const QString envPortable = qEnvironmentVariable(appidentity::kPortableModeEnvVar).trimmed();
            const QString iniPath = QDir(appDir).filePath(QString::fromLatin1(appidentity::kPortableIniFileName));
            if (envPortable == QLatin1String("1")
                || envPortable.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0) {
                return QDir::cleanPath(QFileInfo(iniPath).absoluteFilePath());
            }
            AutoPortableCache& cache = autoPortableCache();
            if (!cache.probed || cache.appDir != appDir) {
                cache.probed = true;
                cache.appDir = appDir;
                const QString flagPath = QDir(appDir).filePath(QString::fromLatin1(appidentity::kPortableFlagFileName));
                if (QFileInfo::exists(iniPath) || QFileInfo::exists(flagPath)) {
                    cache.detectedIni = QDir::cleanPath(QFileInfo(iniPath).absoluteFilePath());
                } else {
                    cache.detectedIni.clear();
                }
            }
            return cache.detectedIni;
        }
    }
    return QString();
}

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
            settingsstore::flushPendingSync();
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
        settingsstore::flushPendingSync();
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

} // namespace

void setPortableConfigPath(const QString& iniPath)
{
    flushPendingSync();
    {
        const std::lock_guard<std::mutex> guard(portableMutex());
        const QString trimmed = iniPath.trimmed();
        portablePathOverride() = trimmed.isEmpty()
            ? QString()
            : QDir::cleanPath(QFileInfo(trimmed).absoluteFilePath());
        autoPortableCache().probed = false;
        portableWriteFailedFlag().store(false, std::memory_order_release);
    }
    invalidateCache();
}

QString portableConfigPath()
{
    const std::lock_guard<std::mutex> guard(portableMutex());
    return resolvePortableConfigPathLocked();
}

bool isPortableMode()
{
    return !portableConfigPath().isEmpty();
}

bool isPortableConfigReadOnly(QString* reasonOut)
{
    const QString iniPath = portableConfigPath();
    if (iniPath.isEmpty()) {
        return false;
    }
    if (portableWriteFailedFlag().load(std::memory_order_acquire)) {
        if (reasonOut) {
            *reasonOut = QString::fromUtf8("便携配置文件不可写：%1").arg(QDir::toNativeSeparators(iniPath));
        }
        return true;
    }
    const QFileInfo fi(iniPath);
    if (fi.exists()) {
        QFile probe(iniPath);
        if (!probe.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) {
            if (reasonOut) {
                *reasonOut = QString::fromUtf8("便携配置文件处于只读状态，设置修改将无法保存：%1")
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
            *reasonOut = QString::fromUtf8("便携配置目录不存在：%1")
                .arg(QDir::toNativeSeparators(dir.absolutePath()));
        }
        return true;
    }
    const QString probePath = dir.filePath(QStringLiteral(".bfc_write_probe_%1.tmp")
        .arg(QCoreApplication::applicationPid()));
    QFile probe(probePath);
    if (!probe.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (reasonOut) {
            *reasonOut = QString::fromUtf8("便携配置目录不可写，设置修改将无法保存：%1")
                .arg(QDir::toNativeSeparators(dir.absolutePath()));
        }
        return true;
    }
    probe.close();
    QFile::remove(probePath);
    return false;
}

void flushPendingSync()
{
    const QString iniPath = portableConfigPath();
    const std::lock_guard<std::mutex> lock(mirrorMutex());
    if (cachedMirror().batchDepth == 0) {
        flushPendingLocked(iniPath);
    }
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

bool hasCachedKey(const QString& key)
{
    const QString iniPath = portableConfigPath();
    const std::lock_guard<std::mutex> lock(mirrorMutex());
    ensureMirrorLoadedLocked(iniPath);
    return cachedMirror().values.contains(key);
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

SettingsKeyValueStore::SettingsKeyValueStore(QSettings* settings)
    : settings_(settings)
{
}

QString SettingsKeyValueStore::readString(const QString& key, const QString& defaultValue) const
{
    return settings_ ? settings_->value(key, defaultValue).toString() : defaultValue;
}

qint64 SettingsKeyValueStore::readInt64(const QString& key, qint64 defaultValue) const
{
    return settings_ ? settings_->value(key, defaultValue).toLongLong() : defaultValue;
}

void SettingsKeyValueStore::writeString(const QString& key, const QString& value)
{
    if (settings_) {
        settings_->setValue(key, value);
    }
}

void SettingsKeyValueStore::writeInt64(const QString& key, qint64 value)
{
    if (settings_) {
        settings_->setValue(key, value);
    }
}

void SettingsKeyValueStore::removeKey(const QString& key)
{
    if (settings_) {
        settings_->remove(key);
    }
}

bool SettingsKeyValueStore::sync()
{
    if (!settings_) {
        return false;
    }
    settings_->sync();
    return settings_->status() == QSettings::NoError;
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
        || joined.compare(QLatin1String("default"), Qt::CaseInsensitive) == 0
        || joined == QString::fromUtf8("默认")) { // legacy pre-v8.0.1 persisted label migration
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

bool readAutoSessionRecord(AutoSessionRecord* record)
{
    if (!record) {
        return false;
    }

    if (!readCachedValue(QStringLiteral("home/autoSession/enabled"), false).toBool()) {
        return false;
    }

    const QByteArray raw = readCachedValue(QStringLiteral("home/autoSession/stateJson")).toByteArray();
    if (raw.isEmpty()) {
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const QJsonObject obj = doc.object();
    const QString wfId = readCachedValue(QStringLiteral("home/autoSession/workflowId")).toString().trimmed();
    record->workflowId = wfId.isEmpty() ? QString::fromLatin1(workflowid::kBinary) : wfId;
    const QString savedTitle = readCachedValue(QStringLiteral("home/autoSession/title")).toString().trimmed();
    record->title = savedTitle.isEmpty() ? QString::fromUtf8("上次比较会话") : savedTitle;
    if (record->workflowId == QLatin1String(workflowid::kBinary)
        && (obj.value(QStringLiteral("binaryLeftPath")).toString().trimmed().isEmpty()
            || obj.value(QStringLiteral("binaryRightPath")).toString().trimmed().isEmpty())) {
        return false;
    }
    record->state = obj;
    return true;
}

void writeAutoSessionRecord(const AutoSessionRecord& record)
{
    if (record.workflowId.trimmed().isEmpty() || record.state.isEmpty()) {
        return;
    }
    writeCachedValue(QStringLiteral("home/autoSession/enabled"), true, false);
    writeCachedValue(QStringLiteral("home/autoSession/workflowId"), record.workflowId.trimmed(), false);
    writeCachedValue(QStringLiteral("home/autoSession/title"), record.title.trimmed(), false);
    writeCachedValue(QStringLiteral("home/autoSession/stateJson"),
                     QJsonDocument(record.state).toJson(QJsonDocument::Compact), false);
}

bool readAutoBinarySessionState(QJsonObject* state)
{
    if (!state) {
        return false;
    }
    AutoSessionRecord record;
    if (!readAutoSessionRecord(&record) || record.workflowId != QLatin1String(workflowid::kBinary)) {
        return false;
    }
    *state = record.state;
    return true;
}

bool readCleanExitFlag()
{
    return readCachedValue(QStringLiteral("recovery/cleanExit"), true).toBool();
}

void writeCleanExitFlag(bool clean)
{
    writeCachedValue(QStringLiteral("recovery/cleanExit"), clean, true);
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

void installExternalConverterBackend()
{
    externalconverter::PersistenceBackend backend;
    backend.readJson = &readExternalConvertersJson;
    backend.writeJson = &writeExternalConvertersJson;
    backend.resetStore = &resetExternalConverters;
    externalconverter::setPersistenceBackend(std::move(backend));
}

} // namespace settingsstore
