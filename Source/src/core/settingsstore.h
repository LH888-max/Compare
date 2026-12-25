#ifndef SETTINGSSTORE_H
#define SETTINGSSTORE_H

#include "appidentity.h"

#include <QByteArray>
#include <QJsonObject>
#include <QSettings>
#include <QString>
#include <QStringList>

namespace settingsstore {

inline constexpr const char* kOrganization = appidentity::kOrganization;
inline constexpr const char* kApplication = appidentity::kApplication;

inline constexpr const char* kMainWindowGeometry = "mainWindow/geometry";
inline constexpr const char* kSavedSessionFoldersPrefix = "savedSessionFolders/";
inline constexpr const char* kSavedSessionPinnedPrefix = "savedSessionPinned/";
inline constexpr const char* kThemeMode = "appearance/themeMode";
inline constexpr const char* kAccentMode = "appearance/accentMode";
inline constexpr const char* kClassicMenu = "appearance/classicMenu";
inline constexpr const char* kStartupPage = "appearance/startupPage";
inline constexpr const char* kMonoFontFamily = "appearance/monoFontFamily";
inline constexpr const char* kMonoFontSize = "appearance/monoFontSize";
inline constexpr const char* kDiffPaletteGroup = "diffPalette";
inline constexpr const char* kShortcutsGroup = "shortcuts";

void setPortableConfigPath(const QString& iniPath);
QString portableConfigPath();
bool isPortableMode();

QSettings open();

class KeyValueStore {
public:
    virtual ~KeyValueStore() = default;
    virtual QString readString(const QString& key, const QString& defaultValue = QString()) const = 0;
    virtual qint64 readInt64(const QString& key, qint64 defaultValue = 0) const = 0;
    virtual void writeString(const QString& key, const QString& value) = 0;
    virtual void writeInt64(const QString& key, qint64 value) = 0;
    virtual void removeKey(const QString& key) = 0;
    virtual bool sync() = 0;
};

class SettingsKeyValueStore final : public KeyValueStore {
public:
    explicit SettingsKeyValueStore(QSettings* settings);
    QString readString(const QString& key, const QString& defaultValue = QString()) const override;
    qint64 readInt64(const QString& key, qint64 defaultValue = 0) const override;
    void writeString(const QString& key, const QString& value) override;
    void writeInt64(const QString& key, qint64 value) override;
    void removeKey(const QString& key) override;
    bool sync() override;

private:
    QSettings* settings_ = nullptr;
};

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

QString normalizeSessionFolderPath(const QString& raw);
QString readSavedSessionFolder(const QString& sessionPath);
void writeSavedSessionFolder(const QString& sessionPath, const QString& folder);

bool readSavedSessionPinned(const QString& sessionPath);
void writeSavedSessionPinned(const QString& sessionPath, bool pinned);

struct AutoSessionRecord {
    QString workflowId;
    QString title;
    QJsonObject state;
};

bool readAutoSessionRecord(AutoSessionRecord* record);
void writeAutoSessionRecord(const AutoSessionRecord& record);

bool readAutoBinarySessionState(QJsonObject* state);
void writeAutoBinarySessionState(const QJsonObject& state);

bool readFormatEnabled(const QString& id, bool defaultValue);
void writeFormatEnabled(const QString& id, bool enabled);
bool readFormatMasks(const QString& id, QStringList* masksOut);
void writeFormatMasks(const QString& id, const QStringList& masks);
void removeFormatMasks(const QString& id);
void resetFormatMasks();
void resetFormats();

QByteArray readExternalConvertersJson();
void writeExternalConvertersJson(const QByteArray& jsonBytes);
void resetExternalConverters();
void installExternalConverterBackend();

} // namespace settingsstore

#endif // SETTINGSSTORE_H
