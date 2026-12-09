#ifndef SETTINGSSTORE_H
#define SETTINGSSTORE_H

#include <QSettings>
#include <QString>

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

} // namespace settingsstore

#endif // SETTINGSSTORE_H
