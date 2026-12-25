#include "settingsstore.h"
#include "externalconverter.h"
#include "workflowid.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>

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

} // namespace

void setPortableConfigPath(const QString& iniPath)
{
    const std::lock_guard<std::mutex> guard(portableMutex());
    const QString trimmed = iniPath.trimmed();
    portablePathOverride() = trimmed.isEmpty()
        ? QString()
        : QDir::cleanPath(QFileInfo(trimmed).absoluteFilePath());
    autoPortableCache().probed = false;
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

QSettings open()
{
    const QString iniPath = portableConfigPath();
    if (!iniPath.isEmpty()) {
        return QSettings(iniPath, QSettings::IniFormat);
    }
    return QSettings(QSettings::defaultFormat(),
                     QSettings::UserScope,
                     QString::fromLatin1(kOrganization),
                     QString::fromLatin1(kApplication));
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
    const QSettings settings = open();
    BinaryHexPreferences prefs;
    const int savedFont = settings.value(QStringLiteral("binary/hexFontSize"), 0).toInt();
    prefs.fontSize = (savedFont >= 8 && savedFont <= 24) ? savedFont : 0;
    const int savedBpl = settings.value(QStringLiteral("binary/bytesPerLine"), 16).toInt();
    prefs.bytesPerLine = (savedBpl >= 1 && savedBpl <= 256) ? savedBpl : 16;
    prefs.showAsciiColumn = settings.value(QStringLiteral("binary/showAsciiColumn"), true).toBool();
    return prefs;
}

void writeBinaryHexFontSize(int pointSize)
{
    QSettings settings = open();
    if (pointSize >= 8 && pointSize <= 24) {
        settings.setValue(QStringLiteral("binary/hexFontSize"), pointSize);
    } else {
        settings.remove(QStringLiteral("binary/hexFontSize"));
    }
}

void writeBinaryBytesPerLine(int bytesPerLine)
{
    if (bytesPerLine >= 1 && bytesPerLine <= 256) {
        QSettings settings = open();
        settings.setValue(QStringLiteral("binary/bytesPerLine"), bytesPerLine);
    }
}

void writeBinaryShowAsciiColumn(bool visible)
{
    QSettings settings = open();
    settings.setValue(QStringLiteral("binary/showAsciiColumn"), visible);
}

QStringList readFilterHistory(const QString& key)
{
    const QSettings settings = open();
    return settings.value(key).toStringList();
}

void writeFilterHistory(const QString& key, const QStringList& entries)
{
    QSettings settings = open();
    settings.setValue(key, entries);
}

QByteArray readMainWindowGeometry()
{
    const QSettings settings = open();
    return settings.value(QString::fromLatin1(kMainWindowGeometry)).toByteArray();
}

void writeMainWindowGeometry(const QByteArray& geometry)
{
    QSettings settings = open();
    settings.setValue(QString::fromLatin1(kMainWindowGeometry), geometry);
}

QStringList readSavedSessionPaths(int limit)
{
    const QSettings settings = open();
    const QStringList paths = settings.value(QStringLiteral("home/savedSessionPaths")).toStringList();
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
    QSettings settings = open();
    settings.setValue(QStringLiteral("home/savedSessionPaths"), paths);
    settings.sync();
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
    if (joined.isEmpty() || joined == QString::fromUtf8("默认")) {
        return QString();
    }
    return joined;
}

QString readSavedSessionFolder(const QString& sessionPath)
{
    const QSettings settings = open();
    const QString key = sessionFolderKey(sessionPath);
    if (settings.contains(key)) {
        return normalizeSessionFolderPath(settings.value(key).toString());
    }
    return QString();
}

void writeSavedSessionFolder(const QString& sessionPath, const QString& folder)
{
    QSettings settings = open();
    const QString key = sessionFolderKey(sessionPath);
    const QString trimmed = normalizeSessionFolderPath(folder);
    if (trimmed.isEmpty()) {
        settings.remove(key);
    } else {
        settings.setValue(key, trimmed);
    }
    settings.sync();
}

bool readSavedSessionPinned(const QString& sessionPath)
{
    const QSettings settings = open();
    const QString key = sessionPinnedKey(sessionPath);
    if (settings.contains(key)) {
        return settings.value(key, false).toBool();
    }
    return false;
}

void writeSavedSessionPinned(const QString& sessionPath, bool pinned)
{
    QSettings settings = open();
    const QString key = sessionPinnedKey(sessionPath);
    if (!pinned) {
        settings.remove(key);
    } else {
        settings.setValue(key, true);
    }
    settings.sync();
}

bool readAutoSessionRecord(AutoSessionRecord* record)
{
    if (!record) {
        return false;
    }

    const QSettings settings = open();
    if (!settings.value(QStringLiteral("home/autoSession/enabled"), false).toBool()) {
        return false;
    }

    const QByteArray raw = settings.value(QStringLiteral("home/autoSession/stateJson")).toByteArray();
    if (raw.isEmpty()) {
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const QJsonObject obj = doc.object();
    const QString wfId = settings.value(QStringLiteral("home/autoSession/workflowId")).toString().trimmed();
    record->workflowId = wfId.isEmpty() ? QString::fromLatin1(workflowid::kBinary) : wfId;
    const QString savedTitle = settings.value(QStringLiteral("home/autoSession/title")).toString().trimmed();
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
    QSettings settings = open();
    settings.setValue(QStringLiteral("home/autoSession/enabled"), true);
    settings.setValue(QStringLiteral("home/autoSession/workflowId"), record.workflowId.trimmed());
    settings.setValue(QStringLiteral("home/autoSession/title"), record.title.trimmed());
    settings.setValue(QStringLiteral("home/autoSession/stateJson"),
                      QJsonDocument(record.state).toJson(QJsonDocument::Compact));
    settings.sync();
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

void writeAutoBinarySessionState(const QJsonObject& state)
{
    if (state.value(QStringLiteral("binaryLeftPath")).toString().trimmed().isEmpty()
        || state.value(QStringLiteral("binaryRightPath")).toString().trimmed().isEmpty()) {
        return;
    }
    AutoSessionRecord record;
    record.workflowId = QString::fromLatin1(workflowid::kBinary);
    record.title = QString::fromUtf8("上次二进制比较");
    record.state = state;
    writeAutoSessionRecord(record);
}

bool readFormatEnabled(const QString& id, bool defaultValue)
{
    const QSettings settings = open();
    return settings.value(formatEnabledKey(id), defaultValue).toBool();
}

void writeFormatEnabled(const QString& id, bool enabled)
{
    QSettings settings = open();
    settings.setValue(formatEnabledKey(id), enabled);
    settings.sync();
}

bool readFormatMasks(const QString& id, QStringList* masksOut)
{
    if (!masksOut) {
        return false;
    }
    const QSettings settings = open();
    const QString key = formatMasksKey(id);
    if (!settings.contains(key)) {
        return false;
    }
    *masksOut = settings.value(key).toStringList();
    return true;
}

void writeFormatMasks(const QString& id, const QStringList& masks)
{
    QSettings settings = open();
    settings.setValue(formatMasksKey(id), masks);
    settings.sync();
}

void removeFormatMasks(const QString& id)
{
    QSettings settings = open();
    settings.remove(formatMasksKey(id));
    settings.sync();
}

void resetFormatMasks()
{
    QSettings settings = open();
    settings.remove(QStringLiteral("formats/masks"));
    settings.sync();
}

void resetFormats()
{
    QSettings settings = open();
    settings.remove(QStringLiteral("formats"));
    settings.sync();
}

QByteArray readExternalConvertersJson()
{
    QSettings settings = open();
    settings.beginGroup(QLatin1String(kExternalConvertersGroup));
    const QByteArray raw = settings.value(QLatin1String(kExternalConvertersJsonKey)).toByteArray();
    settings.endGroup();
    return raw;
}

void writeExternalConvertersJson(const QByteArray& jsonBytes)
{
    QSettings settings = open();
    settings.beginGroup(QLatin1String(kExternalConvertersGroup));
    settings.setValue(QLatin1String(kExternalConvertersJsonKey), jsonBytes);
    settings.endGroup();
    settings.sync();
}

void resetExternalConverters()
{
    QSettings settings = open();
    settings.beginGroup(QLatin1String(kExternalConvertersGroup));
    settings.remove(QString());
    settings.endGroup();
    settings.sync();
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
