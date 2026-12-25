#include "explorerintegration.h"
#include "settingsstore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool containsChinese(const QString& value)
{
    for (const QChar character : value) {
        const ushort code = character.unicode();
        if (code >= 0x4e00 && code <= 0x9fff) {
            return true;
        }
    }
    return false;
}

bool requireChineseError(const explorerintegration::Result& result,
                         const char* message)
{
    return require(result.outcome == explorerintegration::Outcome::Error
                       && containsChinese(result.error),
                   message);
}

bool writeFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write("test") == 4;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    QSettings settings(directory.filePath(QStringLiteral("settings.ini")),
                       QSettings::IniFormat);
    settingsstore::SettingsKeyValueStore store(&settings);
    int failures = 0;
    const explorerintegration::Result unrelated =
        explorerintegration::handleStartupArguments(QStringList(), &store);
    failures += !require(unrelated.outcome
                             == explorerintegration::Outcome::NotHandled,
                         "unrelated startup should not be handled");

    const explorerintegration::Result missingArgument =
        explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-select-left"), &store);
    failures += !requireChineseError(missingArgument,
                                     "missing path should return Chinese error");

    const QString leftFile = directory.filePath(
        QString::fromUtf8("左侧 文件.bin"));
    const QString rightFile = directory.filePath(
        QString::fromUtf8("右侧 文件.bin"));
    failures += !require(writeFile(leftFile) && writeFile(rightFile),
                         "unicode files should be created");

    const explorerintegration::Result selectedFile =
        explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-select-left") << leftFile,
            &store);
    failures += !require(selectedFile.outcome
                             == explorerintegration::Outcome::SelectedLeft,
                         "existing file should be selected as left");
    failures += !require(settings.value(QStringLiteral("explorer/selectedLeftPath"))
                                 .toString()
                             == QDir::toNativeSeparators(
                                 QFileInfo(leftFile).canonicalFilePath()),
                         "selected path should be normalized and persisted");

    const explorerintegration::Result fileComparison =
        explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-compare-to") << rightFile,
            &store);
    failures += !require(fileComparison.outcome
                             == explorerintegration::Outcome::ReadyToCompare
                         && fileComparison.comparisonPaths.size() == 2
                         && fileComparison.comparisonPaths.at(0)
                                == QDir::toNativeSeparators(
                                    QFileInfo(leftFile).canonicalFilePath())
                         && fileComparison.comparisonPaths.at(1)
                                == QDir::toNativeSeparators(
                                    QFileInfo(rightFile).canonicalFilePath()),
                         "two files should be ready in left-right order");

    settings.remove(QStringLiteral("explorer/selectedLeftPath"));
    const explorerintegration::Result noSelection =
        explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-compare-to") << rightFile,
            &store);
    failures += !requireChineseError(noSelection,
                                     "missing selection should return Chinese error");

    const QString removedFile = directory.filePath(QStringLiteral("已删除.bin"));
    failures += !require(writeFile(removedFile), "temporary selected file should exist");
    failures += !require(explorerintegration::handleStartupArguments(
                             QStringList() << QStringLiteral("--shell-select-left")
                                           << removedFile,
                             &store)
                             .outcome
                             == explorerintegration::Outcome::SelectedLeft,
                         "temporary file should be selected");
    failures += !require(QFile::remove(removedFile),
                         "temporary selected file should be removed");
    const explorerintegration::Result staleSelection =
        explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-compare-to") << rightFile,
            &store);
    failures += !requireChineseError(staleSelection,
                                     "stale selection should return Chinese error");

    const QString leftDirectory = directory.filePath(QString::fromUtf8("左侧 文件夹"));
    const QString rightDirectory = directory.filePath(QString::fromUtf8("右侧 文件夹"));
    failures += !require(QDir().mkpath(leftDirectory)
                             && QDir().mkpath(rightDirectory),
                         "unicode directories should be created");
    failures += !require(explorerintegration::handleStartupArguments(
                             QStringList() << QStringLiteral("--shell-select-left")
                                           << leftDirectory,
                             &store)
                             .outcome
                             == explorerintegration::Outcome::SelectedLeft,
                         "existing directory should be selected as left");

    const explorerintegration::Result directoryComparison =
        explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-compare-to")
                          << rightDirectory,
            &store);
    failures += !require(directoryComparison.outcome
                             == explorerintegration::Outcome::ReadyToCompare,
                         "two directories should be ready to compare");

    const explorerintegration::Result mismatchedTypes =
        explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-compare-to") << rightFile,
            &store);
    failures += !requireChineseError(mismatchedTypes,
                                     "mismatched types should return Chinese error");

    const explorerintegration::Result missingCurrent =
        explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-compare-to")
                          << directory.filePath(QStringLiteral("不存在.bin")),
            &store);
    failures += !requireChineseError(missingCurrent,
                                     "missing current path should return Chinese error");

    const explorerintegration::Result extraArgument =
        explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-select-left") << leftFile
                          << rightFile,
            &store);
    failures += !requireChineseError(extraArgument,
                                     "extra argument should return Chinese error");

    const explorerintegration::Result nullSettings =
        explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-select-left") << leftFile,
            nullptr);
    failures += !requireChineseError(nullSettings,
                                     "missing settings should return Chinese error");

    // V5.8-5: Direct 2-item compare (--shell-compare-selected) both direct 2-arg and rapid 2-process pairing
    {
        const auto directPair = explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-compare-selected") << leftFile << rightFile,
            &store);
        failures += !require(directPair.outcome == explorerintegration::Outcome::ReadyToCompare
                                 && directPair.comparisonPaths.size() == 2,
                             "direct 2-arg --shell-compare-selected should launch comparison immediately");

        const auto firstProc = explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-compare-selected") << leftFile,
            &store);
        const auto secondProc = explorerintegration::handleStartupArguments(
            QStringList() << QStringLiteral("--shell-compare-selected") << rightFile,
            &store);
        failures += !require(firstProc.outcome == explorerintegration::Outcome::SelectedLeft
                                 && secondProc.outcome == explorerintegration::Outcome::ReadyToCompare
                                 && secondProc.comparisonPaths.size() == 2,
                             "rapid 2-process --shell-compare-selected should pair two selected items directly");
    }

    if (failures == 0) {
        std::cout << "All Explorer integration tests passed." << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
