#include "comparewindow.h"
#include "appversion.h"
#include "commandline.h"
#include "explorerintegration.h"
#include "workflowux.h"

#include <QApplication>
#include <QCoreApplication>
#include <QIcon>
#include <QIODevice>
#include <QLibraryInfo>
#include <QMessageBox>
#include <QSettings>
#include <QStringConverter>
#include <QTextStream>
#include <QTranslator>

#include <cstdio>
#include <cstring>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

bool hasExplorerOption(int argc, char* argv[])
{
    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--shell-select-left") == 0
            || std::strcmp(argv[index], "--shell-compare-to") == 0
            || std::strcmp(argv[index], "--shell-compare-selected") == 0) {
            return true;
        }
    }
    return false;
}

} // namespace

int main(int argc, char* argv[])
{
    const bool explorerShellRequest = hasExplorerOption(argc, argv);
    if (!explorerShellRequest && commandline::isCliRequest(argc, argv)) {
        QCoreApplication app(argc, argv);
        QCoreApplication::setApplicationName(QStringLiteral("Compare"));
        QCoreApplication::setApplicationVersion(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
        QTextStream output(stdout, QIODevice::WriteOnly);
        QTextStream errorOutput(stderr, QIODevice::WriteOnly);
        output.setEncoding(QStringConverter::Utf8);
        errorOutput.setEncoding(QStringConverter::Utf8);
        return commandline::run(QCoreApplication::arguments(), &output, &errorOutput);
    }
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("LiHao"));
    QApplication::setApplicationName(QStringLiteral("Compare"));
    QApplication::setApplicationDisplayName(QStringLiteral("Compare"));
    QApplication::setApplicationVersion(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));

#ifdef Q_OS_WIN
    HANDLE appMutex = CreateMutexW(nullptr, FALSE, L"CompareAppMutex_7E8E6F2B");
#endif

    QTranslator qtTranslator;
    QTranslator qtBaseTranslator;
    const QStringList transDirs = {
        QCoreApplication::applicationDirPath() + QStringLiteral("/translations"),
        QLibraryInfo::path(QLibraryInfo::TranslationsPath)
    };
    for (const QString& dir : transDirs) {
        if (qtTranslator.isEmpty() && qtTranslator.load(QStringLiteral("qt_zh_CN"), dir)) {
            app.installTranslator(&qtTranslator);
        }
        if (qtBaseTranslator.isEmpty() && qtBaseTranslator.load(QStringLiteral("qtbase_zh_CN"), dir)) {
            app.installTranslator(&qtBaseTranslator);
        }
    }

    explorerintegration::Result explorerResult;
    if (explorerShellRequest) {
#ifdef Q_OS_WIN
        HANDLE shellMutex = CreateMutexW(nullptr, FALSE, L"CompareShellPairMutex_7E8E6F2B");
        if (shellMutex) WaitForSingleObject(shellMutex, 3000);
#endif
        QSettings settings(QSettings::defaultFormat(),
                           QSettings::UserScope,
                           QStringLiteral("LiHao"),
                           QStringLiteral("Compare"));
        explorerResult = explorerintegration::handleStartupArguments(
            QCoreApplication::arguments().mid(1), &settings);
#ifdef Q_OS_WIN
        if (shellMutex) {
            ReleaseMutex(shellMutex);
            CloseHandle(shellMutex);
        }
#endif
        if (explorerResult.outcome == explorerintegration::Outcome::Error) {
            QMessageBox::critical(nullptr,
                                  QStringLiteral("资源管理器命令错误"),
                                  explorerResult.error);
            return 2;
        }
        if (explorerResult.outcome == explorerintegration::Outcome::SelectedLeft) {
            return 0;
        }
    }

    workflowux::configureApplicationFont(app);
    app.setWindowIcon(QIcon(QStringLiteral(":/app/app_icon.ico")));

    CompareWindow window;
    window.show();
    if (explorerResult.outcome == explorerintegration::Outcome::ReadyToCompare) {
        window.openExplorerComparison(explorerResult.comparisonPaths);
    } else {
        window.openStartupArguments(QCoreApplication::arguments().mid(1));
    }

    const int exitCode = app.exec();
#ifdef Q_OS_WIN
    if (appMutex) {
        CloseHandle(appMutex);
    }
#endif
    return exitCode;
}
