#include "settingsstore.h"

#include <QCryptographicHash>
#include <QDir>

#include <algorithm>

namespace settingsstore {

namespace {

bool readSetting64(const QSettings& settings, const QString& key, quint64* value)
{
    bool ok = false;
    const QString raw = settings.value(key).toString();
    const quint64 parsed = raw.toULongLong(&ok, 10);
    if (!ok || raw.startsWith(QLatin1Char('-'))) {
        return false;
    }
    *value = parsed;
    return true;
}

QString sessionFolderKey(const QString& sessionPath)
{
    return QString::fromLatin1(kSavedSessionFoldersPrefix)
        + QString::fromLatin1(
            QCryptographicHash::hash(sessionPath.toUtf8(), QCryptographicHash::Sha1).toHex());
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

QString readSavedSessionFolder(const QString& sessionPath)
{
    const QSettings settings = open();
    return settings.value(sessionFolderKey(sessionPath)).toString().trimmed();
}

void writeSavedSessionFolder(const QString& sessionPath, const QString& folder)
{
    QSettings settings = open();
    const QString key = sessionFolderKey(sessionPath);
    const QString trimmed = folder.trimmed();
    if (trimmed.isEmpty() || trimmed == QString::fromUtf8("默认")) {
        settings.remove(key);
    } else {
        settings.setValue(key, trimmed);
    }
    settings.sync();
}

bool readAutoBinarySession(bincompare::CompareSession* session)
{
    if (!session) {
        return false;
    }

    const QSettings settings = open();
    if (!settings.value(QStringLiteral("home/autoSession/enabled"), false).toBool()) {
        return false;
    }

    bincompare::CompareSession loaded;
    loaded.leftPath = settings.value(QStringLiteral("home/autoSession/leftPath")).toString();
    loaded.rightPath = settings.value(QStringLiteral("home/autoSession/rightPath")).toString();
    if (loaded.leftPath.trimmed().isEmpty() || loaded.rightPath.trimmed().isEmpty()
        || !readSetting64(settings, QStringLiteral("home/autoSession/startOffsetA"), &loaded.startOffsetA)
        || !readSetting64(settings, QStringLiteral("home/autoSession/startOffsetB"), &loaded.startOffsetB)
        || !readSetting64(settings, QStringLiteral("home/autoSession/compareLength"), &loaded.compareLength)
        || !readSetting64(settings, QStringLiteral("home/autoSession/maxDifferences"), &loaded.maxDifferences)) {
        return false;
    }

    loaded.lineBytes = settings.value(QStringLiteral("home/autoSession/lineBytes"), 0).toInt();
    loaded.blockSizeMb = settings.value(QStringLiteral("home/autoSession/blockSizeMb"), 0).toInt();
    loaded.showAllDifferences = settings.value(
        QStringLiteral("home/autoSession/showAllDifferences"), false).toBool();
    loaded.stopAtMaxDifferences = settings.value(
        QStringLiteral("home/autoSession/stopAtMaxDifferences"), false).toBool();
    if (loaded.lineBytes < 1 || loaded.lineBytes > 256
        || loaded.blockSizeMb < 1 || loaded.blockSizeMb > 1024
        || loaded.maxDifferences == 0) {
        return false;
    }

    const QStringList bookmarkValues = settings.value(
        QStringLiteral("home/autoSession/bookmarks")).toStringList();
    for (const QString& rawBookmark : bookmarkValues) {
        bool ok = false;
        const quint64 bookmark = rawBookmark.toULongLong(&ok, 10);
        if (ok && !rawBookmark.startsWith(QLatin1Char('-'))) {
            loaded.bookmarks.append(bookmark);
        }
    }
    std::sort(loaded.bookmarks.begin(), loaded.bookmarks.end());
    loaded.bookmarks.erase(std::unique(loaded.bookmarks.begin(), loaded.bookmarks.end()),
                           loaded.bookmarks.end());

    *session = loaded;
    return true;
}

void writeAutoBinarySession(const bincompare::CompareSession& session)
{
    QStringList bookmarkValues;
    for (int i = 0; i < session.bookmarks.size(); ++i) {
        bookmarkValues.append(QString::number(session.bookmarks.at(i)));
    }

    QSettings settings = open();
    settings.setValue(QStringLiteral("home/autoSession/enabled"), true);
    settings.setValue(QStringLiteral("home/autoSession/leftPath"), session.leftPath);
    settings.setValue(QStringLiteral("home/autoSession/rightPath"), session.rightPath);
    settings.setValue(QStringLiteral("home/autoSession/startOffsetA"),
                      QString::number(session.startOffsetA));
    settings.setValue(QStringLiteral("home/autoSession/startOffsetB"),
                      QString::number(session.startOffsetB));
    settings.setValue(QStringLiteral("home/autoSession/compareLength"),
                      QString::number(session.compareLength));
    settings.setValue(QStringLiteral("home/autoSession/lineBytes"), session.lineBytes);
    settings.setValue(QStringLiteral("home/autoSession/blockSizeMb"), session.blockSizeMb);
    settings.setValue(QStringLiteral("home/autoSession/maxDifferences"),
                      QString::number(session.maxDifferences));
    settings.setValue(QStringLiteral("home/autoSession/showAllDifferences"),
                      session.showAllDifferences);
    settings.setValue(QStringLiteral("home/autoSession/stopAtMaxDifferences"),
                      session.stopAtMaxDifferences);
    settings.setValue(QStringLiteral("home/autoSession/bookmarks"), bookmarkValues);
    settings.sync();
}

} // namespace settingsstore
