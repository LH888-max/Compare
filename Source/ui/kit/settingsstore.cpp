#include "settingsstore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QJsonDocument>

namespace settingsstore {

namespace {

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

QString legacySessionFolderKey(const QString& sessionPath)
{
    return QString::fromLatin1(kSavedSessionFoldersPrefix)
        + QString::fromLatin1(
            QCryptographicHash::hash(sessionPath.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QString legacySessionPinnedKey(const QString& sessionPath)
{
    return QString::fromLatin1(kSavedSessionPinnedPrefix)
        + QString::fromLatin1(
            QCryptographicHash::hash(sessionPath.toUtf8(), QCryptographicHash::Sha1).toHex());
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

} // namespace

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
    const QString legacyKey = legacySessionFolderKey(sessionPath);
    if (legacyKey != key && settings.contains(legacyKey)) {
        return normalizeSessionFolderPath(settings.value(legacyKey).toString());
    }
    return QString();
}

void writeSavedSessionFolder(const QString& sessionPath, const QString& folder)
{
    QSettings settings = open();
    const QString key = sessionFolderKey(sessionPath);
    const QString legacyKey = legacySessionFolderKey(sessionPath);
    const QString trimmed = normalizeSessionFolderPath(folder);
    if (trimmed.isEmpty()) {
        settings.remove(key);
    } else {
        settings.setValue(key, trimmed);
    }
    if (legacyKey != key) {
        settings.remove(legacyKey);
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
    const QString legacyKey = legacySessionPinnedKey(sessionPath);
    if (legacyKey != key && settings.contains(legacyKey)) {
        return settings.value(legacyKey, false).toBool();
    }
    return false;
}

void writeSavedSessionPinned(const QString& sessionPath, bool pinned)
{
    QSettings settings = open();
    const QString key = sessionPinnedKey(sessionPath);
    const QString legacyKey = legacySessionPinnedKey(sessionPath);
    if (!pinned) {
        settings.remove(key);
    } else {
        settings.setValue(key, true);
    }
    if (legacyKey != key) {
        settings.remove(legacyKey);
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
    record->workflowId = wfId.isEmpty() ? QStringLiteral("binary") : wfId;
    const QString savedTitle = settings.value(QStringLiteral("home/autoSession/title")).toString().trimmed();
    record->title = savedTitle.isEmpty() ? QString::fromUtf8("上次比较会话") : savedTitle;
    if (record->workflowId == QLatin1String("binary")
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
    if (!readAutoSessionRecord(&record) || record.workflowId != QLatin1String("binary")) {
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
    record.workflowId = QStringLiteral("binary");
    record.title = QString::fromUtf8("上次二进制比较");
    record.state = state;
    writeAutoSessionRecord(record);
}

} // namespace settingsstore
