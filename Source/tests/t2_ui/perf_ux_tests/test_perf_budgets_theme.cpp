#include "test_perf_budgets_theme.h"

#include "apptheme.h"
#include "comparewindow.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <QString>
#include <QtTest/QtTest>

#include <iostream>

namespace perfbudgetstheme {

void verifyMultiTabThemeSwitchBudget()
{
    const auto restore = qScopeGuard([]() {
        apptheme::setMode(apptheme::Mode::System);
    });

    CompareWindow window;
    window.resize(1280, 800);
    window.show();
    QCoreApplication::processEvents();

    // 1. Home page cross-lightness switch: strictly 1 setStyleSheet() and < 120 ms
    window.setThemeMode(QStringLiteral("light"));
    QCoreApplication::processEvents();
    const int beforeHomeDark = qApp->property("bfcStyleSheetApplyCount").toInt();
    QElapsedTimer homeDarkTimer;
    homeDarkTimer.start();
    window.setThemeMode(QStringLiteral("dark"));
    const qint64 homeDarkMs = homeDarkTimer.elapsed();
    const int afterHomeDark = qApp->property("bfcStyleSheetApplyCount").toInt();
    std::cout << "[PERF] Home theme switch (light->dark): " << homeDarkMs
              << " ms, setStyleSheetDelta=" << (afterHomeDark - beforeHomeDark) << std::endl;
    QCOMPARE(afterHomeDark, beforeHomeDark + 1);
    QVERIFY2(homeDarkMs < 120, qPrintable(QStringLiteral("Home cross-lightness switch %1 ms >= 120 ms").arg(homeDarkMs)));
    window.setThemeMode(QStringLiteral("light"));
    QCoreApplication::processEvents();

    // 2. Multi-tab loaded (Folder + Text + Table + Binary, ~1400 widgets)
    window.launchWorkflow(QStringLiteral("folder"));
    window.launchWorkflow(QStringLiteral("text"));
    window.launchWorkflow(QStringLiteral("table"));
    window.launchWorkflow(QStringLiteral("binary"));
    QCoreApplication::processEvents();

    // 2a. Multi-tab same-lightness switch: strictly 0 setStyleSheet() calls and < 15 ms
    const int beforeSame = qApp->property("bfcStyleSheetApplyCount").toInt();
    QElapsedTimer sameTimer;
    sameTimer.start();
    window.setThemeMode(QStringLiteral("light"));
    const qint64 sameMs = sameTimer.elapsed();
    const int afterSame = qApp->property("bfcStyleSheetApplyCount").toInt();
    std::cout << "[PERF] Multi-tab theme switch (same lightness): " << sameMs
              << " ms, setStyleSheetDelta=" << (afterSame - beforeSame) << std::endl;
    QCOMPARE(afterSame, beforeSame);
    QVERIFY2(sameMs < 15, qPrintable(QStringLiteral("Same-lightness switch %1 ms >= 15 ms").arg(sameMs)));

    // 2b. Multi-tab cross-lightness switch: strictly 1 setStyleSheet() call (no reentrancy / no rehighlight storm)
    const int widgetCount = qApp->allWidgets().size();
    const int beforeDark = qApp->property("bfcStyleSheetApplyCount").toInt();
    QElapsedTimer darkTimer;
    darkTimer.start();
    window.setThemeMode(QStringLiteral("dark"));
    const qint64 darkMs = darkTimer.elapsed();
    const int afterDark = qApp->property("bfcStyleSheetApplyCount").toInt();
    std::cout << "[PERF] Multi-tab theme switch (light->dark, 4 tabs, widgets=" << widgetCount
              << "): " << darkMs << " ms, setStyleSheetDelta=" << (afterDark - beforeDark) << std::endl;
    QCOMPARE(afterDark, beforeDark + 1);
    QVERIFY2(darkMs < 1500, qPrintable(QStringLiteral("Multi-tab light->dark %1 ms >= 1500 ms").arg(darkMs)));

    const int beforeLight = qApp->property("bfcStyleSheetApplyCount").toInt();
    QElapsedTimer lightTimer;
    lightTimer.start();
    window.setThemeMode(QStringLiteral("light"));
    const qint64 lightMs = lightTimer.elapsed();
    const int afterLight = qApp->property("bfcStyleSheetApplyCount").toInt();
    std::cout << "[PERF] Multi-tab theme switch (dark->light, 4 tabs, widgets=" << widgetCount
              << "): " << lightMs << " ms, setStyleSheetDelta=" << (afterLight - beforeLight) << std::endl;
    QCOMPARE(afterLight, beforeLight + 1);
    QVERIFY2(lightMs < 1500, qPrintable(QStringLiteral("Multi-tab dark->light %1 ms >= 1500 ms").arg(lightMs)));
}

} // namespace perfbudgetstheme
