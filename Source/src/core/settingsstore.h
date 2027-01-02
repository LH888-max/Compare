#ifndef SETTINGSSTORE_H
#define SETTINGSSTORE_H

#include "appidentity.h"

#include <QByteArray>
#include <QJsonObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <cstdint>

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
inline constexpr const char* kLanguage = "app/language";
inline constexpr const char* kSingleInstance = "app/singleInstance";
inline constexpr const char* kFolderInlinePreview = "folder/inlinePreviewVisible";
inline constexpr const char* kMonoFontFamily = "appearance/monoFontFamily";
inline constexpr const char* kMonoFontSize = "appearance/monoFontSize";
inline constexpr const char* kDiffPaletteGroup = "diffPalette";
inline constexpr const char* kShortcutsGroup = "shortcuts";

void setPortableConfigPath(const QString& iniPath);
QString portableConfigPath();
QString portableDataDir();
bool isPortableMode();
bool isPortableConfigReadOnly(QString* reasonOut = nullptr);

QSettings open();

// In-memory configuration mirror + batched sync transaction (PERFORMANCE_AND_UX_CONTRACT.md §2A).
class BatchWriteScope final {
public:
    BatchWriteScope();
    ~BatchWriteScope();
    BatchWriteScope(const BatchWriteScope&) = delete;
    BatchWriteScope& operator=(const BatchWriteScope&) = delete;
};

QVariant readCachedValue(const QString& key, const QVariant& defaultValue = QVariant());
bool hasCachedKey(const QString& key);
void writeCachedValue(const QString& key, const QVariant& value, bool syncImmediately = true);
void removeCachedKey(const QString& key, bool syncImmediately = true);
void flushPendingSync();
void invalidateCache();
std::uint64_t cacheGeneration();
std::uint64_t directOpenCount();

bool readSingleInstance();
void writeSingleInstance(bool enabled);

QString readLanguage();
void writeLanguage(const QString& language);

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

bool readCleanExitFlag();
void writeCleanExitFlag(bool clean);
bool consumeAutoRestoreOnce();
void writeAutoRestoreOnce(bool enabled);
QByteArray readRecoveryWorkspaceJson();
void writeRecoveryWorkspaceJson(const QByteArray& json);
void clearRecoveryWorkspace();
QString readLastPromptedCrashDump();
void writeLastPromptedCrashDump(const QString& dumpFileName);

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
