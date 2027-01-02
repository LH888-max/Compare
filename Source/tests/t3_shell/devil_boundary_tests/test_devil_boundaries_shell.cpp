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
    void allElevenWorkflowsFiftyCycleSoakZeroLeak();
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

void DevilBoundariesShellTests::allElevenWorkflowsFiftyCycleSoakZeroLeak()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    HeavyFixtures fx;
    QVERIFY(buildHeavyFixtures(temp, &fx));

    const QDir samplesRoot(QDir(QString::fromUtf8(BFC_REPO_ROOT_DIR)).filePath(QStringLiteral("_real_samples")));
    auto pickPair = [&](const QString& relL, const QString& relR,
                        const QString& fallbackL, const QString& fallbackR,
                        int* realHitCount) -> QPair<QString, QString> {
        const QString candL = samplesRoot.filePath(relL);
        const QString candR = samplesRoot.filePath(relR);
        if (QFileInfo::exists(candL) && QFileInfo::exists(candR)) {
            if (realHitCount) ++(*realHitCount);
            return {candL, candR};
        }
        return {fallbackL, fallbackR};
    };

    const QString fbBinL = temp.filePath(QStringLiteral("soak_l.bin"));
    const QString fbBinR = temp.filePath(QStringLiteral("soak_r.bin"));
    QVERIFY(writeBytes(fbBinL, QByteArray(8192, 'A')));
    QVERIFY(writeBytes(fbBinR, QByteArray(8192, 'B')));

    const QString fbRegL = temp.filePath(QStringLiteral("soak_l.reg"));
    const QString fbRegR = temp.filePath(QStringLiteral("soak_r.reg"));
    const QByteArray regHdr("Windows Registry Editor Version 5.00\r\n\r\n[HKEY_CURRENT_USER\\Software\\Soak]\r\n");
    QVERIFY(writeBytes(fbRegL, regHdr + "\"Key\"=\"Left\"\r\n"));
    QVERIFY(writeBytes(fbRegR, regHdr + "\"Key\"=\"Right\"\r\n"));

    const QString fbMp3L = temp.filePath(QStringLiteral("soak_l.mp3"));
    const QString fbMp3R = temp.filePath(QStringLiteral("soak_r.mp3"));
    auto makeMinimalMp3 = [](const QByteArray& title) {
        QByteArray payload = QByteArray(1, '\3') + title;
        QByteArray frame("TIT2", 4);
        frame.append(char((payload.size() >> 24) & 0xff));
        frame.append(char((payload.size() >> 16) & 0xff));
        frame.append(char((payload.size() >> 8) & 0xff));
        frame.append(char(payload.size() & 0xff));
        frame.append(QByteArray(2, '\0'));
        frame.append(payload);
        QByteArray d("ID3\3\0\0", 6);
        d.append(char((frame.size() >> 21) & 0x7f));
        d.append(char((frame.size() >> 14) & 0x7f));
        d.append(char((frame.size() >> 7) & 0x7f));
        d.append(char(frame.size() & 0x7f));
        d.append(frame);
        return d;
    };
    QVERIFY(writeBytes(fbMp3L, makeMinimalMp3("SoakA")));
    QVERIFY(writeBytes(fbMp3R, makeMinimalMp3("SoakB")));

    const QByteArray emptyZip("PK\x05\x06\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00", 22);
    const QString fbZipL = temp.filePath(QStringLiteral("soak_l.zip"));
    const QString fbZipR = temp.filePath(QStringLiteral("soak_r.zip"));
    QVERIFY(writeBytes(fbZipL, emptyZip));
    QVERIFY(writeBytes(fbZipR, emptyZip));

    const QString selfExe = QCoreApplication::applicationFilePath();

    const QString mBase = temp.filePath(QStringLiteral("soak_m_base.txt"));
    const QString mLeft = temp.filePath(QStringLiteral("soak_m_left.txt"));
    const QString mRight = temp.filePath(QStringLiteral("soak_m_right.txt"));
    QVERIFY(writeBytes(mBase, "alpha\nbase\nomega\n"));
    QVERIFY(writeBytes(mLeft, "alpha\nleft\nomega\n"));
    QVERIFY(writeBytes(mRight, "alpha\nbase\nomega-r\n"));

    const QString fmBase = temp.filePath(QStringLiteral("soak_fm_base"));
    const QString fmLeft = temp.filePath(QStringLiteral("soak_fm_left"));
    const QString fmRight = temp.filePath(QStringLiteral("soak_fm_right"));
    QVERIFY(writeBytes(fmBase + QStringLiteral("/item.txt"), "base\n"));
    QVERIFY(writeBytes(fmLeft + QStringLiteral("/item.txt"), "left\n"));
    QVERIFY(writeBytes(fmRight + QStringLiteral("/item.txt"), "base\n"));

    int realSamplesUsed = 0;
    const auto binPair = pickPair(QStringLiteral("06_binary_hex/msvcp140_v14.44.dll"),
                                  QStringLiteral("06_binary_hex/msvcp140_v14.52.dll"),
                                  fbBinL, fbBinR, &realSamplesUsed);
    const auto textPair = pickPair(QStringLiteral("02_text/flask_app_v3.0.3.py"),
                                   QStringLiteral("02_text/flask_app_v3.1.0.py"),
                                   fx.textL, fx.textR, &realSamplesUsed);
    const auto tablePair = pickPair(QStringLiteral("01_table/calamine_date.xls"),
                                    QStringLiteral("01_table/calamine_date_east_asian.xls"),
                                    fx.tableL, fx.tableR, &realSamplesUsed);
    const auto imagePair = pickPair(QStringLiteral("07_image/google_gallery_1_v1.webp"),
                                    QStringLiteral("07_image/google_gallery_2_v2.webp"),
                                    fx.imageL, fx.imageR, &realSamplesUsed);
    const auto archivePair = pickPair(QStringLiteral("08_archive/nested_outer_v1.zip"),
                                      QStringLiteral("08_archive/nested_outer_v2.zip"),
                                      fbZipL, fbZipR, &realSamplesUsed);
    const auto exePair = pickPair(QStringLiteral("09_pe_executable/vcruntime140_v14.44.dll"),
                                  QStringLiteral("09_pe_executable/vcruntime140_v14.52.dll"),
                                  selfExe, selfExe, &realSamplesUsed);
    const auto mediaPair = pickPair(QStringLiteral("10_media/cn_gbk_id3v1_cover_v1.mp3"),
                                    QStringLiteral("10_media/cn_gbk_id3v1_cover_v2.mp3"),
                                    fbMp3L, fbMp3R, &realSamplesUsed);
    const auto regPair = pickPair(QStringLiteral("11_registry/patch_delete_keys_v1.reg"),
                                  QStringLiteral("11_registry/patch_delete_keys_v2.reg"),
                                  fbRegL, fbRegR, &realSamplesUsed);

    struct SoakSpec {
        QString wfId;
        bool isThreeWay = false;
        QString base;
        QString left;
        QString right;
    };
    const QVector<SoakSpec> specs = {
        {QStringLiteral("binary"), false, QString(), binPair.first, binPair.second},
        {QStringLiteral("folder"), false, QString(), fx.folderL, fx.folderR},
        {QStringLiteral("text"), false, QString(), textPair.first, textPair.second},
        {QStringLiteral("table"), false, QString(), tablePair.first, tablePair.second},
        {QStringLiteral("image"), false, QString(), imagePair.first, imagePair.second},
        {QStringLiteral("merge"), true, mBase, mLeft, mRight},
        {QStringLiteral("foldermerge"), true, fmBase, fmLeft, fmRight},
        {QStringLiteral("archive"), false, QString(), archivePair.first, archivePair.second},
        {QStringLiteral("executable"), false, QString(), exePair.first, exePair.second},
        {QStringLiteral("media"), false, QString(), mediaPair.first, mediaPair.second},
        {QStringLiteral("registry"), false, QString(), regPair.first, regPair.second},
    };
    QCOMPARE(specs.size(), 11);

    CompareWindow window;
    window.resize(1280, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(tabs != nullptr && stack != nullptr);

    auto openAndLoad = [&](const SoakSpec& spec) -> QPointer<QWidget> {
        window.launchWorkflow(spec.wfId);
        QCoreApplication::processEvents();
        QWidget* page = stack->currentWidget();
        QPointer<QWidget> guard(page);
        if (!page) return guard;
        if (spec.isThreeWay) {
            if (auto* mp = dynamic_cast<IMergeWorkflowPage*>(page)) {
                mp->startWorkflowThreeWayMerge(spec.base, spec.left, spec.right, QString(), nullptr, {});
            }
        } else if (auto* wf = dynamic_cast<IWorkflowPage*>(page)) {
            wf->openWorkflowPair(spec.left, spec.right, true);
        }
        const bool idle = QTest::qWaitFor([&]() { return !window.isActiveWorkflowBusy(); }, 20000);
        if (!idle) {
            return {};
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        return guard;
    };

    auto closeTabAt = [&](int idx, const QPointer<QWidget>& expectedDestroyed) {
        emit tabs->tabCloseRequested(idx);
        drainDeferredDeletes();
        QVERIFY2(expectedDestroyed.isNull(), "Soak closed workflow tab widget was not destroyed!");
    };

    for (const SoakSpec& spec : specs) {
        QPointer<QWidget> p = openAndLoad(spec);
        QVERIFY(!p.isNull());
        closeTabAt(tabs->count() - 1, p);
    }
    QCOMPARE(tabs->count(), 0);
    drainDeferredDeletes();
    const ProcessResourceSnapshot base = captureSnapshot(&window);
    const int baseQObjects = static_cast<int>(window.findChildren<QObject*>().size());

    QPointer<QWidget> prevPage;
    ProcessResourceSnapshot mid;
    constexpr int kTotalCycles = 55;
    for (int cycle = 0; cycle < kTotalCycles; ++cycle) {
        const SoakSpec& spec = specs.at(cycle % specs.size());
        QPointer<QWidget> currPage = openAndLoad(spec);
        QVERIFY2(!currPage.isNull(),
                 qPrintable(QStringLiteral("Soak cycle %1 (%2) failed to load").arg(cycle).arg(spec.wfId)));

        if (tabs->count() >= 2) {
            tabs->setCurrentIndex(0);
            QCoreApplication::processEvents();
            tabs->setCurrentIndex(tabs->count() - 1);
            QCoreApplication::processEvents();
            closeTabAt(0, prevPage);
        }
        prevPage = currPage;

        if (cycle == 26) {
            closeTabAt(0, prevPage);
            prevPage.clear();
            QCOMPARE(tabs->count(), 0);
            drainDeferredDeletes();
            mid = captureSnapshot(&window);
        }
    }
    while (tabs->count() > 0) {
        emit tabs->tabCloseRequested(tabs->count() - 1);
        drainDeferredDeletes();
    }
    QVERIFY(prevPage.isNull());
    QCOMPARE(tabs->count(), 0);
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
    const double dPrivHalf = end.privateMiB - mid.privateMiB;
    const double dPrivTotal = end.privateMiB - base.privateMiB;
    const int dWidgetsTotal = end.liveWidgets - base.liveWidgets;
    const int dQObjectsTotal = endQObjects - baseQObjects;

    std::cout << "SOAK_50_CYCLES_11_WORKFLOWS_METRICS:"
              << " CYCLES=" << kTotalCycles
              << " REAL_PAIRS=" << realSamplesUsed << "/8"
              << " GDI=" << base.gdiObjects << "->" << mid.gdiObjects << "->" << end.gdiObjects
              << " USER=" << base.userObjects << "->" << mid.userObjects << "->" << end.userObjects
              << " HANDLES=" << base.osHandles << "->" << mid.osHandles << "->" << end.osHandles
              << " LIVE_HEAP_MIB=" << base.liveHeapMiB << "->" << mid.liveHeapMiB << "->" << end.liveHeapMiB
              << " PRIV_MIB=" << base.privateMiB << "->" << mid.privateMiB << "->" << end.privateMiB
              << " WS_MIB=" << base.workingSetMiB << "->" << mid.workingSetMiB << "->" << end.workingSetMiB
              << " WIDGETS=" << base.liveWidgets << "->" << mid.liveWidgets << "->" << end.liveWidgets
              << " QOBJS=" << baseQObjects << "->" << endQObjects
              << std::endl;

    QVERIFY2(dGdiTotal <= 20 && dGdiHalf <= 8,
             qPrintable(QStringLiteral("11-workflow soak GDI leak: base=%1 mid=%2 end=%3")
                            .arg(base.gdiObjects).arg(mid.gdiObjects).arg(end.gdiObjects)));
    QVERIFY2(dUserTotal <= 20 && dUserHalf <= 8,
             qPrintable(QStringLiteral("11-workflow soak USER leak: base=%1 mid=%2 end=%3")
                            .arg(base.userObjects).arg(mid.userObjects).arg(end.userObjects)));
    QVERIFY2(dHandleTotal <= 28 && dHandleHalf <= 12,
             qPrintable(QStringLiteral("11-workflow soak OS handle leak: base=%1 mid=%2 end=%3")
                            .arg(base.osHandles).arg(mid.osHandles).arg(end.osHandles)));
    QVERIFY2(dLiveTotal <= 10.0 && dLiveHalf <= 4.0,
             qPrintable(QStringLiteral("11-workflow soak live heap leak (MiB): base=%1 mid=%2 end=%3")
                            .arg(base.liveHeapMiB, 0, 'f', 2)
                            .arg(mid.liveHeapMiB, 0, 'f', 2)
                            .arg(end.liveHeapMiB, 0, 'f', 2)));
#if !defined(__SANITIZE_ADDRESS__)
    QVERIFY2(dPrivTotal <= 64.0 && dPrivHalf <= 24.0,
             qPrintable(QStringLiteral("11-workflow soak private working set climb (MiB): base=%1 mid=%2 end=%3")
                            .arg(base.privateMiB, 0, 'f', 2)
                            .arg(mid.privateMiB, 0, 'f', 2)
                            .arg(end.privateMiB, 0, 'f', 2)));
#else
    QVERIFY2(dPrivHalf <= 64.0,
             qPrintable(QStringLiteral("11-workflow soak ASan steady-state Private RAM leak (MiB): mid=%1 end=%2")
                            .arg(mid.privateMiB, 0, 'f', 2)
                            .arg(end.privateMiB, 0, 'f', 2)));
#endif
    QVERIFY2(dWidgetsTotal <= 4,
             qPrintable(QStringLiteral("11-workflow soak Widget leak: base=%1 end=%2")
                            .arg(base.liveWidgets).arg(end.liveWidgets)));
    QVERIFY2(dQObjectsTotal <= 12,
             qPrintable(QStringLiteral("11-workflow soak QObject leak: base=%1 end=%2")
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
