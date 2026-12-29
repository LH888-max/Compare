#include "apppaths.h"
#include "appidentity.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <mutex>

namespace apppaths {

namespace {

std::mutex& stateMutex()
{
    static std::mutex m;
    return m;
}

QString& explicitOverridePath()
{
    static QString path;
    return path;
}

struct AutoProbeCache {
    bool probed = false;
    QString appDir;
    QString detectedIni;
};

AutoProbeCache& autoProbeCache()
{
    static AutoProbeCache cache;
    return cache;
}

QString resolvePortableConfigPathLocked()
{
    const QString& explicitPath = explicitOverridePath();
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
            AutoProbeCache& cache = autoProbeCache();
            if (!cache.probed || cache.appDir != appDir) {
                cache.probed = true;
                cache.appDir = appDir;
                cache.detectedIni = detectPortableIniForDir(appDir);
            }
            return cache.detectedIni;
        }
    }
    return QString();
}

} // namespace

QString detectPortableIniForDir(const QString& appDir)
{
    if (appDir.trimmed().isEmpty()) {
        return QString();
    }
    const QDir dir(appDir);
    const QString iniPath = dir.filePath(QString::fromLatin1(appidentity::kPortableIniFileName));
    const QString flagPath = dir.filePath(QString::fromLatin1(appidentity::kPortableFlagFileName));
    if (QFileInfo::exists(iniPath) || QFileInfo::exists(flagPath)) {
        return QDir::cleanPath(QFileInfo(iniPath).absoluteFilePath());
    }
    return QString();
}

void setPortableConfigOverride(const QString& iniPath)
{
    const std::lock_guard<std::mutex> guard(stateMutex());
    const QString trimmed = iniPath.trimmed();
    explicitOverridePath() = trimmed.isEmpty()
        ? QString()
        : QDir::cleanPath(QFileInfo(trimmed).absoluteFilePath());
    autoProbeCache().probed = false;
}

QString portableConfigPath()
{
    const std::lock_guard<std::mutex> guard(stateMutex());
    return resolvePortableConfigPathLocked();
}

bool isPortableMode()
{
    return !portableConfigPath().isEmpty();
}

QString portableBaseDir()
{
    const QString iniPath = portableConfigPath();
    if (iniPath.isEmpty()) {
        return QString();
    }
    return QDir::cleanPath(QFileInfo(iniPath).absolutePath());
}

QString appLocalDataDir()
{
    const QString base = portableBaseDir();
    if (!base.isEmpty()) {
        return QDir::cleanPath(QDir(base).filePath(QStringLiteral("data")));
    }
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
}

} // namespace apppaths
