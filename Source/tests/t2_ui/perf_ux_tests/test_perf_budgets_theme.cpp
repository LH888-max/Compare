#include "test_perf_budgets_theme.h"

#include "apptheme.h"
#include "comparewindow.h"
#include "textcomparewidgets.h"
#include "textdiffribbon.h"
#include "textmergewidgets.h"
#include "textpreviewedit.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QImage>
#include <QPainter>
#include <QScopeGuard>
#include <QScrollBar>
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

void verifyBezierRibbonGutterBudget()
{
    // 1. Dual-pane TextDiffGutter with 20,000 lines / 10,000 diff sections (18px wide x 620px tall)
    {
        QWidget host;
        host.resize(800, 620);
        TextPreviewEdit left(QStringLiteral("l"), QStringLiteral("cl"), Qt::RightArrow, &host);
        TextPreviewEdit right(QStringLiteral("r"), QStringLiteral("cr"), Qt::LeftArrow, &host);
        TextDiffGutter gutter(&left, &right, &host);
        left.setGeometry(0, 0, 390, 620);
        gutter.setGeometry(390, 0, 18, 620);
        right.setGeometry(408, 0, 390, 620);

        constexpr int kLines = 20000;
        QString doc;
        doc.reserve(kLines * 12);
        for (int i = 0; i < kLines; ++i) {
            doc.append(QStringLiteral("line_%1\n").arg(i));
        }
        left.setPlainText(doc);
        right.setPlainText(doc);

        QVector<textcompare::TextDifference> diffs;
        QVector<int> blocksA, blocksB;
        diffs.reserve(kLines / 2);
        blocksA.reserve(kLines / 2);
        blocksB.reserve(kLines / 2);
        for (int i = 0; i < kLines; i += 2) {
            textcompare::TextDifference d;
            d.kind = textcompare::Modified;
            d.lineA = static_cast<quint64>(i + 1);
            d.lineB = static_cast<quint64>(i + 1);
            d.minor = (i % 6 == 0);
            diffs.append(d);
            blocksA.append(i);
            blocksB.append(i);
        }
        gutter.setRows(diffs, blocksA, blocksB);
        gutter.setCurrentRow(0);
        host.show();
        QCoreApplication::processEvents();

        QImage target(18, 620, QImage::Format_ARGB32_Premultiplied);
        {
            QPainter p(&target);
            gutter.render(&p); // Warm paint
        }
        QElapsedTimer timer;
        timer.start();
        constexpr int kFrames = 30;
        for (int f = 0; f < kFrames; ++f) {
            const int v = (f * 600) % qMax(1, left.verticalScrollBar()->maximum());
            left.verticalScrollBar()->setValue(v);
            right.verticalScrollBar()->setValue(v);
            QPainter p(&target);
            gutter.render(&p);
        }
        const double avgMs = static_cast<double>(timer.nsecsElapsed()) / 1e6 / static_cast<double>(kFrames);
        std::cout << "[PERF] TextDiffGutter 18px Bezier ribbon (10k sections) avg paint: "
                  << avgMs << " ms/frame" << std::endl;
        QVERIFY2(avgMs < 2.0, qPrintable(QStringLiteral("TextDiffGutter Bezier ribbon exceeded 2.0 ms/frame: %1 ms").arg(avgMs)));
    }

    // 2. Three-way MergeDiffGutter with 12,000 lines / 6,000 merge sections (18px wide x 620px tall)
    {
        QWidget host;
        host.resize(800, 620);
        MergeCodeEdit left(&host);
        MergeCodeEdit base(&host);
        MergeDiffGutter gutter(&left, &base, false, &host);
        left.setGeometry(0, 0, 390, 620);
        gutter.setGeometry(390, 0, 18, 620);
        base.setGeometry(408, 0, 390, 620);

        constexpr int kLines = 12000;
        QString doc;
        doc.reserve(kLines * 12);
        for (int i = 0; i < kLines; ++i) {
            doc.append(QStringLiteral("row_%1\n").arg(i));
        }
        left.setPlainText(doc);
        base.setPlainText(doc);

        QVector<textmerge::TextMergeSection> sections;
        sections.reserve(kLines / 2);
        for (int i = 0; i < kLines; i += 2) {
            textmerge::TextMergeSection s;
            s.source = (i % 4 == 0) ? textmerge::SectionSource::Conflict : textmerge::SectionSource::Left;
            s.leftStartLine = static_cast<quint64>(i + 1);
            s.leftLineCount = 1;
            s.baseStartLine = static_cast<quint64>(i + 1);
            s.baseLineCount = 1;
            s.rightStartLine = static_cast<quint64>(i + 1);
            s.rightLineCount = 1;
            sections.append(s);
        }
        gutter.setSections(sections, true);
        gutter.setCurrentSection(0);
        host.show();
        QCoreApplication::processEvents();

        QImage target(18, 620, QImage::Format_ARGB32_Premultiplied);
        {
            QPainter p(&target);
            gutter.render(&p); // Warm paint
        }
        QElapsedTimer timer;
        timer.start();
        constexpr int kFrames = 30;
        for (int f = 0; f < kFrames; ++f) {
            const int v = (f * 350) % qMax(1, left.verticalScrollBar()->maximum());
            left.verticalScrollBar()->setValue(v);
            base.verticalScrollBar()->setValue(v);
            QPainter p(&target);
            gutter.render(&p);
        }
        const double avgMs = static_cast<double>(timer.nsecsElapsed()) / 1e6 / static_cast<double>(kFrames);
        std::cout << "[PERF] MergeDiffGutter 18px Bezier ribbon (6k sections) avg paint: "
                  << avgMs << " ms/frame" << std::endl;
        QVERIFY2(avgMs < 2.0, qPrintable(QStringLiteral("MergeDiffGutter Bezier ribbon exceeded 2.0 ms/frame: %1 ms").arg(avgMs)));
    }
}

} // namespace perfbudgetstheme
