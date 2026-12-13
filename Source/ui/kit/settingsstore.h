#ifndef SETTINGSSTORE_H
#define SETTINGSSTORE_H

#include "comparesession.h"

#include <QByteArray>
#include <QSettings>
#include <QString>
#include <QStringList>

namespace settingsstore {

inline constexpr const char* kOrganization = "LiHao";
inline constexpr const char* kApplication = "Compare";

inline constexpr const char* kMainWindowGeometry = "mainWindow/geometry";
inline constexpr const char* kSavedSessionFoldersPrefix = "savedSessionFolders/";
inline constexpr const char* kThemeMode = "appearance/themeMode";
inline constexpr const char* kAccentMode = "appearance/accentMode";
inline constexpr const char* kClassicMenu = "appearance/classicMenu";
inline constexpr const char* kStartupPage = "appearance/startupPage";
inline constexpr const char* kMonoFontFamily = "appearance/monoFontFamily";
inline constexpr const char* kMonoFontSize = "appearance/monoFontSize";
inline constexpr const char* kDiffPaletteGroup = "diffPalette";
inline constexpr const char* kShortcutsGroup = "shortcuts";

inline QSettings open()
{
    return QSettings(QSettings::defaultFormat(),
                     QSettings::UserScope,
                     QString::fromLatin1(kOrganization),
                     QString::fromLatin1(kApplication));
}

struct BinaryHexPreferences {
    int fontSize = 0;
    int bytesPerLine = 16;
    bool showAsciiColumn = true;
};

BinaryHexPreferences readBinaryHexPreferences();
void writeBinaryHexFontSize(int pointSize);
void writeBinaryBytesPerLine(int bytesPerLine);
void writeBinaryShowAsciiColumn(bool visible);

QStringList readFilterHistory(const QString& key);
void writeFilterHistory(const QString& key, const QStringList& entries);

QByteArray readMainWindowGeometry();
void writeMainWindowGeometry(const QByteArray& geometry);

QStringList readSavedSessionPaths(int limit);
void writeSavedSessionPaths(const QStringList& paths);

QString readSavedSessionFolder(const QString& sessionPath);
void writeSavedSessionFolder(const QString& sessionPath, const QString& folder);

bool readAutoBinarySession(bincompare::CompareSession* session);
void writeAutoBinarySession(const bincompare::CompareSession& session);

} // namespace settingsstore

#endif // SETTINGSSTORE_H
