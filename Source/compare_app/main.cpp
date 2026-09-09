#include "comparewindow.h"
#include "appversion.h"
#include "commandline.h"
#include "explorerintegration.h"
#include "workflowux.h"

#include <QApplication>
#include <QCoreApplication>
#include <QIcon>
#include <QIODevice>
#include <QMessageBox>
#include <QSettings>
#include <QStringConverter>
#include <QTextStream>

#include <cstdio>
#include <cstring>

namespace {

bool hasExplorerShellOption(int argc, char* argv[])
{
    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--shell-select-left") == 0
            || std::strcmp(argv[index], "--shell-compare-to") == 0) {
            return true;
        }
    }
    return false;
}

} // namespace

int main(int argc, char* argv[])
{
    const bool explorerShellRequest = hasExplorerShellOption(argc, argv);
    if (!explorerShellRequest && commandline::isCommandLineRequest(argc, argv)) {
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

    explorerintegration::Result explorerResult;
    if (explorerShellRequest) {
        QSettings settings(QSettings::defaultFormat(),
                           QSettings::UserScope,
                           QStringLiteral("LiHao"),
                           QStringLiteral("Compare"));
        explorerResult = explorerintegration::handleStartupArguments(
            QCoreApplication::arguments().mid(1), &settings);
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

    return app.exec();
}
