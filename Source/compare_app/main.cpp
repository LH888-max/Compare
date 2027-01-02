#include "comparewindow.h"
#include "appidentity.h"
#include "apptheme.h"
#include "appversion.h"
#include "commandline.h"
#include "crashdump.h"
#include "i18n.h"
#include "preferencesbus.h"
#include "settingsstore.h"
#include "singleinstanceipc.h"
#include "startupprofiler.h"
#include "winhandle.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QIcon>
#include <QIODevice>
#include <QLibraryInfo>
#include <QStringConverter>
#include <QTextStream>
#include <QTimer>
#include <QTranslator>

#include <cstring>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

#ifdef Q_OS_WIN
class ScopedCrashDumpGuard final {
public:
    ScopedCrashDumpGuard()
    {
        crashdump::installUnhandledExceptionFilter();
    }
    ~ScopedCrashDumpGuard()
    {
        crashdump::uninstallUnhandledExceptionFilter();
    }
    ScopedCrashDumpGuard(const ScopedCrashDumpGuard&) = delete;
    ScopedCrashDumpGuard& operator=(const ScopedCrashDumpGuard&) = delete;
};
#endif

bool hasNewWindowOption(int argc, char* argv[])
{
    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--new-window") == 0) {
            return true;
        }
    }
    return false;
}

bool hasWaitOption(int argc, char* argv[])
{
    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--wait") == 0) {
            return true;
        }
    }
    return false;
}

bool hasProfileStartupOption(int argc, char* argv[])
{
    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--profile-startup") == 0
            || std::strcmp(argv[index], "--profile-startup-exit") == 0
            || std::strcmp(argv[index], "--profile-startup=exit") == 0) {
            return true;
        }
    }
    return qEnvironmentVariableIntValue("BFC_PROFILE_STARTUP") != 0;
}

bool hasProfileStartupExitOption(int argc, char* argv[])
{
    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--profile-startup-exit") == 0
            || std::strcmp(argv[index], "--profile-startup=exit") == 0) {
            return true;
        }
    }
    return qEnvironmentVariableIntValue("BFC_PROFILE_STARTUP_EXIT") != 0;
}

QStringList filterInternalFlags(const QStringList& args)
{
    QStringList out;
    out.reserve(args.size());
    for (const QString& a : args) {
        if (a != QLatin1String("--new-window")
            && a != QLatin1String("--wait")
            && a != QLatin1String("--profile-startup")
            && a != QLatin1String("--profile-startup-exit")
            && a != QLatin1String("--profile-startup=exit")) {
            out.append(a);
        }
    }
    return out;
}

void installAppTranslators(QCoreApplication& app,
                           QTranslator& appTranslator,
                           QTranslator& qtTranslator,
                           QTranslator& qtBaseTranslator,
                           bool installQtSystemTranslators)
{
    const QString effectiveLang = i18n::effectiveStartupLanguage(settingsstore::readLanguage());
    i18n::setActiveLanguage(effectiveLang);
    if (effectiveLang == QLatin1String(i18n::kEnglishLanguage)) {
        i18n::ensureResourcesInitialized();
        if (appTranslator.load(QStringLiteral(":/i18n/compare_en_US.qm"))) {
            app.installTranslator(&appTranslator);
        }
        return;
    }
    if (!installQtSystemTranslators) {
        return;
    }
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
}

} // namespace

int main(int argc, char* argv[])
{
    if (commandline::isCliRequest(argc, argv)) {
        QCoreApplication app(argc, argv);
        QCoreApplication::setOrganizationName(QString::fromLatin1(appidentity::kOrganization));
        QCoreApplication::setApplicationName(QString::fromLatin1(appidentity::kApplication));
        QCoreApplication::setApplicationVersion(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
        QTranslator cliAppTranslator;
        QTranslator cliQtTranslator;
        QTranslator cliQtBaseTranslator;
        installAppTranslators(app, cliAppTranslator, cliQtTranslator, cliQtBaseTranslator, false);
        settingsstore::installExternalConverterBackend();
        QTextStream output(stdout, QIODevice::WriteOnly);
        QTextStream errorOutput(stderr, QIODevice::WriteOnly);
        output.setEncoding(QStringConverter::Utf8);
        errorOutput.setEncoding(QStringConverter::Utf8);
        return commandline::run(QCoreApplication::arguments(), &output, &errorOutput);
    }
    const bool profileStartup = hasProfileStartupOption(argc, argv);
    const bool profileStartupExit = hasProfileStartupExitOption(argc, argv);
    const auto tProcessStart = StartupProfiler::Clock::now();

    QApplication app(argc, argv);
    const auto tQAppReady = StartupProfiler::Clock::now();
    QApplication::setOrganizationName(QString::fromLatin1(appidentity::kOrganization));
    QApplication::setApplicationName(QString::fromLatin1(appidentity::kApplication));
    QApplication::setApplicationDisplayName(QString::fromLatin1(appidentity::kDisplayName));
    QApplication::setApplicationVersion(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));

    QTranslator appTranslator;
    QTranslator qtTranslator;
    QTranslator qtBaseTranslator;
    installAppTranslators(app, appTranslator, qtTranslator, qtBaseTranslator, true);
    settingsstore::installExternalConverterBackend();

#ifdef Q_OS_WIN
    const ScopedCrashDumpGuard crashDumpGuard;
    const winraii::ScopedNamedMutex appMutex(appidentity::kAppMutexName);
#endif

    const QString harnessReadyFile = qEnvironmentVariable("BFC_DPI_HARNESS_READY_FILE");
    const bool harnessMode = !harnessReadyFile.isEmpty();

    const QStringList startupArgs = filterInternalFlags(QCoreApplication::arguments().mid(1));
    const bool isMergeToolLaunch = (!startupArgs.isEmpty() && startupArgs.first() == QLatin1String("--merge"))
        || (startupArgs.size() == 5 && !startupArgs.first().startsWith(QLatin1Char('-')));
    const bool isSvnDiffLaunch = startupArgs.size() >= 6 && startupArgs.contains(QStringLiteral("-L"));
    const bool allowSingleInstance = apptheme::singleInstance()
        && !hasNewWindowOption(argc, argv)
        && !hasWaitOption(argc, argv)
        && !profileStartup
        && !harnessMode
        && !isMergeToolLaunch
        && !isSvnDiffLaunch;
    if (allowSingleInstance) {
        if (SingleInstanceIpc::tryForwardToExisting(QStringLiteral("args"), startupArgs)) {
            return 0;
        }
    }
    const auto tEnvReady = StartupProfiler::Clock::now();

    apptheme::applyApplicationStyle(app);
    app.setWindowIcon(QIcon(QStringLiteral(":/app/app_icon.ico")));
    const auto tThemeReady = StartupProfiler::Clock::now();

    CompareWindow window;
    const auto tWindowCtor = StartupProfiler::Clock::now();

    StartupProfiler startupProfiler(profileStartup, profileStartupExit, &window);
    startupProfiler.setInitialMarks(tProcessStart, tQAppReady, tEnvReady, tThemeReady, tWindowCtor);

    SingleInstanceIpc singleInstanceIpc(&window);
    const auto syncSingleInstance = [&singleInstanceIpc, harnessMode]() {
        if (harnessMode || apptheme::singleInstance()) {
            singleInstanceIpc.startListening();
        } else {
            singleInstanceIpc.stopListening();
        }
    };
    syncSingleInstance();
    QObject::connect(&PreferencesBus::instance(), &PreferencesBus::preferencesChanged,
                     &singleInstanceIpc, syncSingleInstance);

    QTimer* harnessTimer = nullptr;
    QString harnessPendingSeq;
    int harnessIdleTicks = 0;
    QElapsedTimer harnessElapsed;
    const auto writeHarnessReady = [&harnessReadyFile](const QString& seq) {
        if (harnessReadyFile.isEmpty()) return;
        const QString tmpPath = harnessReadyFile + QStringLiteral(".tmp");
        QFile f(tmpPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(seq.toUtf8());
            f.write("\n");
            f.flush();
            f.close();
            QFile::remove(harnessReadyFile);
            QFile::rename(tmpPath, harnessReadyFile);
        }
    };
    if (harnessMode) {
        harnessTimer = new QTimer(&window);
        harnessTimer->setTimerType(Qt::PreciseTimer);
        harnessTimer->setInterval(30);
        QObject::connect(harnessTimer, &QTimer::timeout, &window,
                         [&window, harnessTimer, &harnessPendingSeq, &harnessIdleTicks, &harnessElapsed, writeHarnessReady]() {
            const qint64 ms = harnessElapsed.elapsed();
            const bool busy = window.isActiveWorkflowBusy();
            if (!busy && ms >= 80) {
                ++harnessIdleTicks;
            } else {
                harnessIdleTicks = 0;
            }
            if (harnessIdleTicks >= 3 || ms >= 15000) {
                harnessTimer->stop();
                writeHarnessReady(harnessPendingSeq);
            }
        });
    }
    const auto scheduleHarnessReady = [harnessMode, harnessTimer, &harnessPendingSeq, &harnessIdleTicks, &harnessElapsed](const QString& seq) {
        if (!harnessMode || !harnessTimer) return;
        harnessPendingSeq = seq;
        harnessIdleTicks = 0;
        harnessElapsed.restart();
        harnessTimer->start();
    };

    QObject::connect(&singleInstanceIpc, &SingleInstanceIpc::requestReceived,
                     &window, [&window, harnessMode, scheduleHarnessReady](const QString& mode, const QStringList& args) {
        if (harnessMode && mode == QLatin1String("harness_case")) {
            const QString seq = args.isEmpty() ? QStringLiteral("0") : args.first();
            const QStringList caseArgs = args.size() > 1 ? args.mid(1) : QStringList();
            window.resetToWorkbenchForHarness();
            if (!caseArgs.isEmpty()) {
                window.openStartupArguments(caseArgs);
            }
            scheduleHarnessReady(seq);
            return;
        }
        if (window.isMinimized()) {
            if (window.windowState().testFlag(Qt::WindowMaximized)) {
                window.showMaximized();
            } else {
                window.showNormal();
            }
        }
        window.raise();
        window.activateWindow();
        if (mode == QLatin1String("explorer")) {
            window.openExplorerComparison(args);
        } else if (!args.isEmpty()) {
            window.openStartupArguments(args);
        }
    });

    startupProfiler.attachToWindow(&window, [&window, harnessMode, scheduleHarnessReady]() {
        window.runPostFirstFrameInit();
        if (harnessMode) {
            scheduleHarnessReady(QStringLiteral("0"));
        }
    });

    window.show();
    if (!startupArgs.isEmpty() || apptheme::startupPage() != QLatin1String("workbench")) {
        window.openStartupArguments(startupArgs);
    }
    startupProfiler.markShowIssued();

    const int exitCode = app.exec();
    if (exitCode == 0 && isMergeToolLaunch && startupArgs.size() == 5 && !window.mergeToolOutputSaved()) {
        return 1;
    }
    return exitCode;
}
