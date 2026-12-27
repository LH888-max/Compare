#include "bfc_ui_test_support.h"
#include "comparewindow.h"
#include "iworkflowpage.h"

#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QImage>
#include <QStackedWidget>
#include <QTabBar>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <iostream>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#include <malloc.h>
#endif

namespace {

struct ProcessResourceSnapshot {
    quint32 gdiObjects = 0;
    quint32 userObjects = 0;
    quint32 osHandles = 0;
    double privateMiB = 0.0;
    double workingSetMiB = 0.0;
    double liveHeapMiB = 0.0;
    int liveWidgets = 0;
};

ProcessResourceSnapshot captureSnapshot(QWidget* rootWindow)
{
    ProcessResourceSnapshot snap;
#ifdef Q_OS_WIN
    _heapmin();
    HeapCompact(GetProcessHeap(), 0);
    const HANDLE proc = GetCurrentProcess();
    snap.gdiObjects = static_cast<quint32>(GetGuiResources(proc, GR_GDIOBJECTS));
    snap.userObjects = static_cast<quint32>(GetGuiResources(proc, GR_USEROBJECTS));
    DWORD handles = 0;
    if (GetProcessHandleCount(proc, &handles)) {
        snap.osHandles = static_cast<quint32>(handles);
    }
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(proc, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        snap.privateMiB = static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
        snap.workingSetMiB = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
    const DWORD heapCount = GetProcessHeaps(0, nullptr);
    if (heapCount > 0) {
        std::vector<HANDLE> heaps(heapCount);
        const DWORD actual = GetProcessHeaps(heapCount, heaps.data());
        quint64 busyBytes = 0;
        for (DWORD hIdx = 0; hIdx < actual; ++hIdx) {
            HANDLE h = heaps[hIdx];
            if (!HeapLock(h)) {
                continue;
            }
            PROCESS_HEAP_ENTRY entry{};
            entry.lpData = nullptr;
            while (HeapWalk(h, &entry)) {
                if ((entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) != 0) {
                    busyBytes += entry.cbData;
                }
            }
            HeapUnlock(h);
        }
        snap.liveHeapMiB = static_cast<double>(busyBytes) / (1024.0 * 1024.0);
    }
#endif
    if (rootWindow) {
        snap.liveWidgets = static_cast<int>(rootWindow->findChildren<QWidget*>().size());
    }
    return snap;
}

void drainDeferredDeletes()
{
    for (int i = 0; i < 4; ++i) {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
}

bool writeBytes(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(data) == data.size();
}

QStringList findTempResidue(const QString& rootDir)
{
    QStringList leftovers;
    QDirIterator it(rootDir, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString name = it.fileName().toLower();
        if (name.endsWith(QStringLiteral(".tmp"))
            || name.endsWith(QStringLiteral(".part"))
            || name.contains(QStringLiteral(".bfc_tmp"))
            || name.contains(QStringLiteral(".qsavefile"))) {
            leftovers.append(it.filePath());
        }
    }
    return leftovers;
}

struct HeavyFixtures {
    QString folderL;
    QString folderR;
    QString textL;
    QString textR;
    QString tableL;
    QString tableR;
    QString imageL;
    QString imageR;
};

bool buildHeavyFixtures(const QTemporaryDir& dir, HeavyFixtures* out)
{
    out->folderL = dir.filePath(QStringLiteral("folder_L"));
    out->folderR = dir.filePath(QStringLiteral("folder_R"));
    for (int d = 0; d < 10; ++d) {
        for (int f = 0; f < 20; ++f) {
            const QString rel = QStringLiteral("sub_%1/item_%2.txt").arg(d).arg(f);
            const QByteArray payloadL = QByteArray("folder-content-line-") + QByteArray::number(d * 100 + f) + "\n";
            const QByteArray payloadR = ((f % 5) == 0)
                ? (payloadL + "changed-on-right\n")
                : payloadL;
            if (!writeBytes(out->folderL + QLatin1Char('/') + rel, payloadL)
                || !writeBytes(out->folderR + QLatin1Char('/') + rel, payloadR)) {
                return false;
            }
        }
    }

    // ~2 MiB text files (40,000 lines)
    out->textL = dir.filePath(QStringLiteral("large_L.txt"));
    out->textR = dir.filePath(QStringLiteral("large_R.txt"));
    QByteArray bufL;
    QByteArray bufR;
    bufL.reserve(2 * 1024 * 1024);
    bufR.reserve(2 * 1024 * 1024);
    for (int i = 0; i < 40000; ++i) {
        const QByteArray line = "Line " + QByteArray::number(i)
            + ": The quick brown fox jumps over the lazy dog.\n";
        bufL.append(line);
        if ((i % 250) == 0) {
            bufR.append("Line " + QByteArray::number(i) + ": MODIFIED payload in right file!\n");
        } else {
            bufR.append(line);
        }
    }
    if (!writeBytes(out->textL, bufL) || !writeBytes(out->textR, bufR)) {
        return false;
    }

    // 15,000 rows x 6 cols CSV table
    out->tableL = dir.filePath(QStringLiteral("large_L.csv"));
    out->tableR = dir.filePath(QStringLiteral("large_R.csv"));
    QByteArray csvL("id,region,owner,status,amount,note\n");
    QByteArray csvR("id,region,owner,status,amount,note\n");
    csvL.reserve(1024 * 1024);
    csvR.reserve(1024 * 1024);
    for (int r = 1; r <= 15000; ++r) {
        const QByteArray rowL = QByteArray::number(r) + ",APAC,user" + QByteArray::number(r % 97)
            + ",OK," + QByteArray::number(r * 10) + ",baseline\n";
        csvL.append(rowL);
        if ((r % 100) == 0) {
            csvR.append(QByteArray::number(r) + ",APAC,user" + QByteArray::number(r % 97)
                + ",DIFF," + QByteArray::number(r * 10 + 7) + ",updated\n");
        } else {
            csvR.append(rowL);
        }
    }
    if (!writeBytes(out->tableL, csvL) || !writeBytes(out->tableR, csvR)) {
        return false;
    }

    // 1280 x 960 PNG images
    out->imageL = dir.filePath(QStringLiteral("large_L.png"));
    out->imageR = dir.filePath(QStringLiteral("large_R.png"));
    QImage imgL(1280, 960, QImage::Format_RGB32);
    imgL.fill(qRgb(32, 64, 128));
    QImage imgR = imgL;
    for (int y = 200; y < 360; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(imgR.scanLine(y));
        for (int x = 300; x < 620; ++x) {
            row[x] = qRgb(220, 48, 48);
        }
    }
    return imgL.save(out->imageL, "PNG") && imgR.save(out->imageR, "PNG");
}

IWorkflowPage* activeWorkflowPage(CompareWindow& window)
{
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    return stack ? dynamic_cast<IWorkflowPage*>(stack->currentWidget()) : nullptr;
}

} // namespace

class DevilBoundariesShellTests : public QObject {
    Q_OBJECT

private slots:
    void fiftyOpenCloseLargeTabsZeroLeak();
    void highFrequencyRefreshCancelCloseDropRaces();
};

void DevilBoundariesShellTests::fiftyOpenCloseLargeTabsZeroLeak()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    HeavyFixtures fx;
    QVERIFY(buildHeavyFixtures(temp, &fx));

    const QVector<QStringList> pairs = {
        {fx.folderL, fx.folderR},
        {fx.textL, fx.textR},
        {fx.tableL, fx.tableR},
        {fx.imageL, fx.imageR},
    };

    CompareWindow window;
    window.resize(1280, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != nullptr);

    auto runOneCycle = [&](int pairIdx) {
        const QStringList& pair = pairs.at(pairIdx % pairs.size());
        QVERIFY(window.openExplorerComparison(pair));
        QTRY_VERIFY_WITH_TIMEOUT(tabs->count() >= 1, 5000);
        auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
        QPointer<QWidget> openedPage(stack ? stack->currentWidget() : nullptr);
        QVERIFY(!openedPage.isNull());
        QTRY_VERIFY_WITH_TIMEOUT(!window.isActiveWorkflowBusy(), 20000);
        // Let paint & signal delivery settle
        QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
        while (tabs->count() > 0) {
            emit tabs->tabCloseRequested(tabs->count() - 1);
            drainDeferredDeletes();
        }
        QCOMPARE(tabs->count(), 0);
        QVERIFY2(openedPage.isNull(), "Closed workflow page was not destroyed!");
    };

    // Warm up 4 cycles (1 per workflow) so font/pixmap/icon/QSS caches settle
    for (int w = 0; w < 4; ++w) {
        runOneCycle(w);
    }
    drainDeferredDeletes();
    const ProcessResourceSnapshot base = captureSnapshot(&window);

    ProcessResourceSnapshot mid;
    int baseQObjects = static_cast<int>(window.findChildren<QObject*>().size());
    for (int i = 0; i < 52; ++i) {
        runOneCycle(i);
        if (i == 23) {
            drainDeferredDeletes();
            mid = captureSnapshot(&window);
        }
    }
    drainDeferredDeletes();
    const ProcessResourceSnapshot end = captureSnapshot(&window);
    const int endQObjects = static_cast<int>(window.findChildren<QObject*>().size());

    const qint64 dGdiTotal = static_cast<qint64>(end.gdiObjects) - static_cast<qint64>(base.gdiObjects);
    const qint64 dGdiHalf = static_cast<qint64>(end.gdiObjects) - static_cast<qint64>(mid.gdiObjects);
    const qint64 dUserTotal = static_cast<qint64>(end.userObjects) - static_cast<qint64>(base.userObjects);
    const qint64 dUserHalf = static_cast<qint64>(end.userObjects) - static_cast<qint64>(mid.userObjects);
    const qint64 dHandleTotal = static_cast<qint64>(end.osHandles) - static_cast<qint64>(base.osHandles);
    const qint64 dHandleHalf = static_cast<qint64>(end.osHandles) - static_cast<qint64>(mid.osHandles);
    const double dLiveTotal = end.liveHeapMiB - base.liveHeapMiB;
    const double dLiveHalf = end.liveHeapMiB - mid.liveHeapMiB;
    const double dPrivTotal = end.privateMiB - base.privateMiB;
    const int dWidgetsTotal = end.liveWidgets - base.liveWidgets;
    const int dQObjectsTotal = endQObjects - baseQObjects;

    std::cout << "DEVIL_50TABS_METRICS:"
              << " GDI=" << base.gdiObjects << "->" << mid.gdiObjects << "->" << end.gdiObjects
              << " USER=" << base.userObjects << "->" << mid.userObjects << "->" << end.userObjects
              << " HANDLES=" << base.osHandles << "->" << mid.osHandles << "->" << end.osHandles
              << " LIVE_HEAP_MIB=" << base.liveHeapMiB << "->" << mid.liveHeapMiB << "->" << end.liveHeapMiB
              << " PRIV_MIB=" << base.privateMiB << "->" << mid.privateMiB << "->" << end.privateMiB
              << " WIDGETS=" << base.liveWidgets << "->" << mid.liveWidgets << "->" << end.liveWidgets
              << " QOBJS=" << baseQObjects << "->" << endQObjects
              << std::endl;

    QVERIFY2(dGdiTotal <= 16 && dGdiHalf <= 8,
             qPrintable(QStringLiteral("GDI leak: base=%1 mid=%2 end=%3")
                            .arg(base.gdiObjects).arg(mid.gdiObjects).arg(end.gdiObjects)));
    QVERIFY2(dUserTotal <= 16 && dUserHalf <= 8,
             qPrintable(QStringLiteral("USER leak: base=%1 mid=%2 end=%3")
                            .arg(base.userObjects).arg(mid.userObjects).arg(end.userObjects)));
    QVERIFY2(dHandleTotal <= 24 && dHandleHalf <= 12,
             qPrintable(QStringLiteral("OS handle leak: base=%1 mid=%2 end=%3")
                            .arg(base.osHandles).arg(mid.osHandles).arg(end.osHandles)));
    QVERIFY2(dLiveTotal <= 8.0 && dLiveHalf <= 4.0,
             qPrintable(QStringLiteral("Live heap leak (MiB): base=%1 mid=%2 end=%3")
                            .arg(base.liveHeapMiB, 0, 'f', 2)
                            .arg(mid.liveHeapMiB, 0, 'f', 2)
                            .arg(end.liveHeapMiB, 0, 'f', 2)));
#if !defined(__SANITIZE_ADDRESS__)
    QVERIFY2(dPrivTotal <= 64.0,
             qPrintable(QStringLiteral("Private RAM ceiling exceeded (MiB): base=%1 end=%2")
                            .arg(base.privateMiB, 0, 'f', 2)
                            .arg(end.privateMiB, 0, 'f', 2)));
#else
    const double dPrivHalf = end.privateMiB - mid.privateMiB;
    QVERIFY2(dPrivHalf <= 64.0,
             qPrintable(QStringLiteral("ASan steady-state Private RAM leak (MiB): mid=%1 end=%2")
                            .arg(mid.privateMiB, 0, 'f', 2)
                            .arg(end.privateMiB, 0, 'f', 2)));
#endif
    QVERIFY2(dWidgetsTotal <= 4,
             qPrintable(QStringLiteral("Widget leak: base=%1 end=%2")
                            .arg(base.liveWidgets).arg(end.liveWidgets)));
    QVERIFY2(dQObjectsTotal <= 8,
             qPrintable(QStringLiteral("QObject leak: base=%1 end=%2")
                            .arg(baseQObjects).arg(endQObjects)));
    QVERIFY2(findTempResidue(temp.path()).isEmpty(),
             qPrintable(findTempResidue(temp.path()).join(QStringLiteral(", "))));
}

void DevilBoundariesShellTests::highFrequencyRefreshCancelCloseDropRaces()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    HeavyFixtures fx;
    QVERIFY(buildHeavyFixtures(temp, &fx));

    const QVector<QStringList> pairs = {
        {fx.folderL, fx.folderR},
        {fx.textL, fx.textR},
        {fx.tableL, fx.tableR},
        {fx.imageL, fx.imageR},
    };

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != nullptr);

    // Storm A: Rapid F5 (triggerRecompare) storm mid-flight on Folder & Text
    for (int p = 0; p < 2; ++p) {
        QVERIFY(window.openExplorerComparison(pairs.at(p)));
        QTRY_VERIFY_WITH_TIMEOUT(tabs->count() >= 1, 5000);
        IWorkflowPage* wf = activeWorkflowPage(window);
        QVERIFY(wf != nullptr);
        for (int burst = 0; burst < 12; ++burst) {
            wf->triggerRecompare();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
            if ((burst % 3) == 1) {
                wf->requestCancel();
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            }
        }
        wf->triggerRecompare();
        QTRY_VERIFY_WITH_TIMEOUT(!window.isActiveWorkflowBusy(), 20000);
        while (tabs->count() > 0) {
            emit tabs->tabCloseRequested(tabs->count() - 1);
            drainDeferredDeletes();
        }
    }

    // Storm B: Mid-flight Cancel + Immediate Close-Tab torture across all 4 workflows
    for (int iter = 0; iter < 12; ++iter) {
        QVERIFY(window.openExplorerComparison(pairs.at(iter % pairs.size())));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
        if (IWorkflowPage* wf = activeWorkflowPage(window)) {
            if ((iter % 2) == 0) {
                wf->requestCancel();
            }
        }
        while (tabs->count() > 0) {
            emit tabs->tabCloseRequested(tabs->count() - 1);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
        }
        drainDeferredDeletes();
        QCOMPARE(tabs->count(), 0);
    }

    // Storm C: Rapid Drop-Override storm alternating workflows mid-flight
    for (int d = 0; d < 10; ++d) {
        const QStringList& pair = pairs.at(d % pairs.size());
        QVariantList urls;
        urls.append(QUrl::fromLocalFile(pair.at(0)));
        urls.append(QUrl::fromLocalFile(pair.at(1)));
        window.openDroppedUrls(urls);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    QTRY_VERIFY_WITH_TIMEOUT(!window.isActiveWorkflowBusy(), 20000);
    while (tabs->count() > 0) {
        emit tabs->tabCloseRequested(tabs->count() - 1);
        drainDeferredDeletes();
    }
    QCOMPARE(tabs->count(), 0);
    QVERIFY2(findTempResidue(temp.path()).isEmpty(),
             qPrintable(findTempResidue(temp.path()).join(QStringLiteral(", "))));
}

int main(int argc, char** argv)
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!testApp.isValid()) {
        return 1;
    }
    DevilBoundariesShellTests suite;
    return bfctest::runShardedQTest(suite, argc, argv);
}

#include "test_devil_boundaries_shell.moc"
