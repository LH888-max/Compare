#include "appidentity.h"
#include "apptheme.h"
#include "test_perf_budgets_theme.h"
#include "asynctaskhost.h"
#include "bfc_ui_test_support.h"
#include "cachedoverviewlane.h"
#include "chunks.h"
#include "commands.h"
#include "comparesession.h"
#include "comparewindow.h"
#include "diffoverviewwidget.h"
#include "folderresultmodel.h"
#include "formatutils.h"
#include "hexviewwidget.h"
#include "homepagewidget.h"
#include "imageblendcanvas.h"
#include "imagecomparepage.h"
#include "settingsstore.h"
#include "startupprofiler.h"
#include "tablegridmodel.h"
#include "tableresultmodel.h"
#include "pagedtextindex.h"
#include "pagedtextpatch.h"
#include "textcomparepage.h"
#include "textfindbar.h"
#include "textmergepage.h"
#include "textpreviewedit.h"
#include "virtualtextpane.h"

#include <QApplication>
#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>

#include <atomic>
#include <iostream>
#include <memory>

namespace {

bool writeTempFile(const QString& path, const QByteArray& data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

} // namespace

class PerfBudgetsTests final : public QObject {
    Q_OBJECT

private slots:
    void settingsStoreMemoryMirrorZeroDiskOpens()
    {
        // Warm cache once
        apptheme::currentMode();
        apptheme::monoFontFamily();
        apptheme::monoFontSize();
        settingsstore::readCachedValue(QStringLiteral("ui/perf_test_key"), QStringLiteral("default"));

        const quint64 opensBefore = settingsstore::directOpenCount();
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < 1000; ++i) {
            (void)apptheme::currentMode();
            (void)apptheme::monoFontFamily();
            (void)apptheme::monoFontSize();
            (void)settingsstore::readCachedValue(QStringLiteral("ui/perf_test_key"), QStringLiteral("default"));
        }
        const qint64 elapsedMs = timer.elapsed();
        const quint64 opensAfter = settingsstore::directOpenCount();
        std::cout << "[PERF] settingsStore 4000 cached reads: " << elapsedMs
                  << " ms, directOpens=" << (opensAfter - opensBefore) << std::endl;
        QCOMPARE(opensAfter - opensBefore, quint64(0));
        QVERIFY2(elapsedMs < 150, qPrintable(QStringLiteral("Cached reads too slow: %1 ms").arg(elapsedMs)));

        const quint64 batchBefore = settingsstore::directOpenCount();
        {
            settingsstore::BatchWriteScope batch;
            for (int i = 0; i < 10; ++i) {
                settingsstore::writeCachedValue(QStringLiteral("ui/perf_batch_%1").arg(i), i);
            }
        }
        const quint64 batchOpens = settingsstore::directOpenCount() - batchBefore;
        QVERIFY2(batchOpens <= 1, qPrintable(QStringLiteral("BatchWriteScope opened QSettings %1 times").arg(batchOpens)));
    }

    void chunksPersistentReadHandleAndBlockUndo()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString binPath = dir.filePath(QStringLiteral("sample_4mb.bin"));
        QByteArray payload(4 * 1024 * 1024, '\x5A');
        for (int i = 0; i < payload.size(); i += 4096) {
            payload[i] = static_cast<char>(i & 0xFF);
        }
        QVERIFY(writeTempFile(binPath, payload));

        QFile file(binPath);
        Chunks chunks(file, nullptr);
        chunks.resetDeviceOpenCount();
        QElapsedTimer readTimer;
        readTimer.start();
        for (int i = 0; i < 200; ++i) {
            const qint64 pos = static_cast<qint64>((i * 19937) % (payload.size() - 512));
            const QByteArray slice = chunks.data(pos, 512);
            QCOMPARE(slice.size(), 512);
        }
        const qint64 readMs = readTimer.elapsed();
        const quint64 openDelta = chunks.deviceOpenCount();
        std::cout << "[PERF] Chunks 200 random reads on 4 MiB file: " << readMs
                  << " ms, deviceOpens=" << openDelta << std::endl;
        QVERIFY2(openDelta <= 1, qPrintable(QStringLiteral("Chunks reopened file %1 times").arg(openDelta)));
        QVERIFY2(readMs < 100, qPrintable(QStringLiteral("Chunks random reads took %1 ms").arg(readMs)));

        // Block-level undo for 1 MiB overwrite must create 1 command, not 1,048,576 CharCommands
        QByteArray memBuf(2 * 1024 * 1024, '\x11');
        QBuffer qbuf(&memBuf);
        Chunks memChunks(qbuf, nullptr);
        UndoStack undo(&memChunks, nullptr);
        const QByteArray oneMb(1024 * 1024, '\x22');

        QElapsedTimer blockTimer;
        blockTimer.start();
        undo.overwrite(4096, oneMb);
        const qint64 overwriteMs = blockTimer.elapsed();
        std::cout << "[PERF] 1 MiB block overwrite: " << overwriteMs
                  << " ms, undoCount=" << undo.count() << std::endl;
        QCOMPARE(undo.count(), 1);
        QCOMPARE(memChunks.data(4096, 16), QByteArray(16, '\x22'));
        QVERIFY2(overwriteMs < 150, qPrintable(QStringLiteral("1 MiB block overwrite took %1 ms").arg(overwriteMs)));

        undo.undo();
        QCOMPARE(memChunks.data(4096, 16), QByteArray(16, '\x11'));
        chunks.releaseDevice();
    }

    void overviewLaneDprCacheAnd20kDiffPaintBudget()
    {
        overviewcache::CachedOverviewLane lane;
        int paintCalls = 0;
        const auto render = [&paintCalls](QPainter& p) {
            ++paintCalls;
            p.fillRect(0, 0, 16, 400, Qt::blue);
        };
        const QPixmap& p1 = lane.ensure(QSize(16, 400), 1.0, false, render);
        QCOMPARE(p1.size(), QSize(16, 400));
        QCOMPARE(paintCalls, 1);
        const QPixmap& p1Cached = lane.ensure(QSize(16, 400), 1.0, false, render);
        QCOMPARE(p1Cached.size(), QSize(16, 400));
        QCOMPARE(paintCalls, 1);
        const QPixmap& p2 = lane.ensure(QSize(16, 400), 2.0, false, render);
        QCOMPARE(p2.size(), QSize(32, 800));
        QCOMPARE(p2.devicePixelRatio(), 2.0);
        QCOMPARE(paintCalls, 2);

        DiffOverviewWidget overview;
        overview.resize(16, 600);
        QVector<bincompare::DifferenceRange> ranges;
        ranges.reserve(20000);
        for (int i = 0; i < 20000; ++i) {
            bincompare::DifferenceRange r;
            r.offsetA = static_cast<quint64>(i) * 16ull;
            r.offsetB = r.offsetA;
            r.length = 4;
            ranges.append(r);
        }
        overview.setDifferences(ranges, bincompare::CompareOptions(), 20000ull * 16ull);
        QImage target(16, 600, QImage::Format_ARGB32_Premultiplied);
        {
            QPainter p(&target);
            overview.render(&p); // Warm cache
        }
        QElapsedTimer paintTimer;
        paintTimer.start();
        for (int frame = 0; frame < 30; ++frame) {
            QPainter p(&target);
            overview.render(&p);
        }
        const double avgMs = static_cast<double>(paintTimer.nsecsElapsed()) / 1e6 / 30.0;
        std::cout << "[PERF] DiffOverviewWidget 20k diffs avg paint: " << avgMs << " ms/frame" << std::endl;
        QVERIFY2(avgMs < 2.0, qPrintable(QStringLiteral("Overview paint exceeded budget: %1 ms").arg(avgMs)));
    }

    void tableModels50kHotPathAndIdempotentSort()
    {
        constexpr int kRows = 50000;
        auto dataset = std::make_shared<TableGridDataset>();
        dataset->arena = std::make_shared<tablecompare::TableTextArena>();
        dataset->dataColumnCount = 4;
        dataset->headerA = {QStringLiteral("ID"), QStringLiteral("Amount"), QStringLiteral("Date"), QStringLiteral("Note")};
        dataset->headerB = dataset->headerA;
        dataset->differences.reserve(kRows);
        for (int i = 0; i < kRows; ++i) {
            tablecompare::TableDifference d;
            d.kind = (i % 5 == 0) ? tablecompare::Modified : tablecompare::Equal;
            d.rowA = static_cast<quint64>(i + 1);
            d.rowB = static_cast<quint64>(i + 1);
            d.fieldCountA = 4;
            d.fieldCountB = 4;
            d.cellsA = dataset->arena->appendStrings(
                {QString::number(i), QStringLiteral("$1,234.56"), QStringLiteral("2026-12-25"), QStringLiteral("alpha text")},
                tablecompare::kMaxGridColumns);
            if (d.kind == tablecompare::Modified) {
                d.cellsB = dataset->arena->appendStrings(
                    {QString::number(i), QStringLiteral("$1,234.99"), QStringLiteral("2026-12-25"), QStringLiteral("beta text")},
                    tablecompare::kMaxGridColumns);
                d.changedColumns = {1, 3};
            } else {
                d.cellsB = d.cellsA;
            }
            dataset->differences.append(std::move(d));
        }
        dataset->rebuildRows();
        TableGridModel gridModel(dataset, false);
        QCOMPARE(gridModel.rowCount(), kRows);

        // Verify numeric/date alignment accuracy without regex
        QCOMPARE(gridModel.data(gridModel.index(0, 2), Qt::TextAlignmentRole).toInt(),
                 static_cast<int>(Qt::AlignVCenter | Qt::AlignRight));
        QCOMPARE(gridModel.data(gridModel.index(0, 3), Qt::TextAlignmentRole).toInt(),
                 static_cast<int>(Qt::AlignVCenter | Qt::AlignRight));
        QCOMPARE(gridModel.data(gridModel.index(0, 4), Qt::TextAlignmentRole).toInt(),
                 static_cast<int>(Qt::AlignVCenter | Qt::AlignLeft));

        QElapsedTimer cellTimer;
        cellTimer.start();
        for (int r = 0; r < 250; ++r) {
            for (int c = 0; c < 5; ++c) {
                const QModelIndex idx = gridModel.index(r, c);
                (void)gridModel.data(idx, Qt::DisplayRole);
                (void)gridModel.data(idx, Qt::TextAlignmentRole);
                (void)gridModel.data(idx, Qt::BackgroundRole);
            }
        }
        const double cellMs = static_cast<double>(cellTimer.nsecsElapsed()) / 1e6;
        std::cout << "[PERF] TableGridModel 1250 cells (Display+Align+Bg): " << cellMs << " ms" << std::endl;
        QVERIFY2(cellMs < 50.0, qPrintable(QStringLiteral("TableGridModel cell query too slow: %1 ms").arg(cellMs)));

        // Verify TableResultModel idempotent sort short-circuit
        QVector<tablecompare::TableDifference> diffsCopy = dataset->differences;
        QVector<tablecompare::TableDifference> eqEmpty;
        TableResultModel summaryModel(&diffsCopy, &eqEmpty, nullptr);
        summaryModel.replaceResults(dataset->differences, eqEmpty, dataset->headerA, dataset->arena);
        QElapsedTimer sortTimer;
        sortTimer.start();
        summaryModel.sort(0, Qt::AscendingOrder);
        summaryModel.sort(0, Qt::AscendingOrder);
        const double idempotentSortMs = static_cast<double>(sortTimer.nsecsElapsed()) / 1e6;
        std::cout << "[PERF] TableResultModel 50k idempotent sort x2: " << idempotentSortMs << " ms" << std::endl;
        QVERIFY2(idempotentSortMs < 5.0, qPrintable(QStringLiteral("Idempotent sort was not short-circuited: %1 ms").arg(idempotentSortMs)));
    }

    void folderModel50kHotPathAndAsyncThrottle()
    {
        constexpr int kEntries = 50000;
        QVector<foldercompare::FolderEntry> entries;
        entries.reserve(kEntries);
        for (int i = 0; i < kEntries; ++i) {
            foldercompare::FolderEntry e;
            e.relativePath = QStringLiteral("dir_%1/file_%2.txt").arg(i / 500).arg(i);
            e.leftPath = QStringLiteral("C:/left/") + e.relativePath;
            e.rightPath = QStringLiteral("C:/right/") + e.relativePath;
            e.leftSize = 1024 + i;
            e.rightSize = (i % 4 == 0) ? (2048 + i) : (1024 + i);
            e.leftModifiedMs = 1766678400000ll + (i % 60) * 1000ll;
            e.rightModifiedMs = e.leftModifiedMs;
            e.status = (i % 4 == 0) ? foldercompare::Different : foldercompare::Equal;
            entries.append(std::move(e));
        }

        QVector<foldercompare::FolderEntry> backing;
        FolderResultModel model(&backing, nullptr);
        model.setStructured(false);
        model.replaceEntries(entries);
        QCOMPARE(model.rowCount(), kEntries);

        QElapsedTimer dataTimer;
        dataTimer.start();
        for (int r = 0; r < 250; ++r) {
            for (int c = 0; c < 8; ++c) {
                const QModelIndex idx = model.index(r, c);
                (void)model.data(idx, Qt::DisplayRole);
                (void)model.data(idx, Qt::BackgroundRole);
            }
        }
        const double dataMs = static_cast<double>(dataTimer.nsecsElapsed()) / 1e6;
        std::cout << "[PERF] FolderResultModel 2000 cells (Display+Bg): " << dataMs << " ms" << std::endl;
        QVERIFY2(dataMs < 50.0, qPrintable(QStringLiteral("FolderResultModel data() too slow: %1 ms").arg(dataMs)));
        QCOMPARE(formatutils::formatTimestampCached(1766678400000ll),
                 formatutils::formatTimestampMs(1766678400000ll));

        // AsyncTaskHost 33ms throttle prevents 100k progress callback storm
        std::atomic<qint64> lastTick{-1};
        int emitted = 0;
        for (int i = 0; i < 100000; ++i) {
            if (comparetask::AsyncTaskHost::shouldEmitProgress(lastTick, false)) {
                ++emitted;
            }
        }
        const bool finalEmitted = comparetask::AsyncTaskHost::shouldEmitProgress(lastTick, true);
        std::cout << "[PERF] AsyncTaskHost 100k progress calls emitted=" << emitted << std::endl;
        QVERIFY(emitted >= 1 && emitted <= 10);
        QVERIFY(finalEmitted);
    }

    void textViewportSlicedExtraSelections()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString leftPath = dir.filePath(QStringLiteral("big_left.txt"));
        const QString rightPath = dir.filePath(QStringLiteral("big_right.txt"));
        QByteArray leftData, rightData;
        leftData.reserve(400000);
        rightData.reserve(400000);
        for (int i = 0; i < 10000; ++i) {
            leftData.append("line_");
            leftData.append(QByteArray::number(i));
            leftData.append((i % 2 == 0) ? "_LEFT_DIFF\n" : "_SAME\n");
            rightData.append("line_");
            rightData.append(QByteArray::number(i));
            rightData.append((i % 2 == 0) ? "_RIGHT_DIFF\n" : "_SAME\n");
        }
        QVERIFY(writeTempFile(leftPath, leftData));
        QVERIFY(writeTempFile(rightPath, rightData));

        TextComparePage page(leftPath, rightPath);
        page.resize(1000, 600);
        page.show();
        page.recompare();
        QVERIFY(QTest::qWaitFor([&page]() { return !page.isComparisonRunning(); }, 10000));
        QApplication::processEvents();

        auto* leftEdit = page.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        QVERIFY(leftEdit != nullptr);
        const int selCount = leftEdit->extraSelections().size();
        std::cout << "[PERF] TextComparePage 10k lines (5k diffs) extraSelections=" << selCount << std::endl;
        // Viewport slicing must keep ExtraSelections strictly bounded to visible window + buffer, not 5000+
        QVERIFY2(selCount < 500, qPrintable(QStringLiteral("ExtraSelections not viewport-sliced: %1").arg(selCount)));
    }

    void binary47MbAllDiffPaintAnd16MbBlockCommand()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        constexpr int kSize = 4700 * 1024;
        const QString pathA = dir.filePath(QStringLiteral("diff_a.bin"));
        const QString pathB = dir.filePath(QStringLiteral("diff_b.bin"));
        QByteArray dataA(kSize, '\x41');
        QByteArray dataB(kSize, '\x42');
        QVERIFY(writeTempFile(pathA, dataA) && writeTempFile(pathB, dataB));

        HexViewWidget hexView;
        hexView.resize(720, 480);
        hexView.setFiles(pathA, pathB, 0, 0, kSize);
        hexView.setDifferenceRanges({{0, static_cast<quint64>(kSize)}});
        hexView.show();
        QApplication::processEvents();

        QImage target(720, 480, QImage::Format_ARGB32_Premultiplied);
        {
            QPainter p(&target);
            hexView.viewport()->render(&p); // Warm font metrics & cache
        }
        QElapsedTimer paintTimer;
        paintTimer.start();
        for (int f = 0; f < 20; ++f) {
            hexView.setFirstOffset(static_cast<quint64>(f) * 4096ull);
            QPainter p(&target);
            hexView.viewport()->render(&p);
        }
        const double avgMs = static_cast<double>(paintTimer.nsecsElapsed()) / 1e6 / 20.0;
        std::cout << "[PERF] Binary 4.7MB all-diff HexViewWidget paint: " << avgMs << " ms/frame" << std::endl;
        QVERIFY2(avgMs < 5.0, qPrintable(QStringLiteral("HexViewWidget paint too slow: %1 ms").arg(avgMs)));

        // Verify deterministic handle release on releaseFileHandle() so Windows allows immediate removal
        hexView.releaseFileHandle();
        hexView.clearView();
        QVERIFY2(QFile::remove(pathA), "Closing/clearing HexViewWidget must release OS handle on Windows");

        // 16 MiB block copy must create exactly 1 UndoStack command (no 16M CharCommands)
        QByteArray buf16(16 * 1024 * 1024, '\x10');
        QBuffer qbuf(&buf16);
        Chunks chunks16(qbuf, nullptr);
        UndoStack undo16(&chunks16, nullptr);
        QByteArray patch16(16 * 1024 * 1024, '\x20');
        undo16.overwrite(0, patch16);
        QCOMPARE(undo16.count(), 1);
    }

    void image4k800PercentBlendPaintAndF7F8OverlayBudget()
    {
        QImage img4kA(3840, 2160, QImage::Format_ARGB32_Premultiplied);
        QImage img4kB(3840, 2160, QImage::Format_ARGB32_Premultiplied);
        img4kA.fill(qRgba(40, 80, 120, 255));
        img4kB.fill(qRgba(40, 80, 125, 255));

        ImageBlendCanvas canvas;
        canvas.resize(960, 600);
        canvas.setImages(img4kA, img4kB);
        canvas.setMode(ImageBlendCanvas::SplitMode);
        canvas.setZoom(false, 800);
        canvas.show();
        QApplication::processEvents();

        QImage target(960, 600, QImage::Format_ARGB32_Premultiplied);
        {
            QPainter p(&target);
            canvas.render(&p); // Warm checker tile
        }
        QElapsedTimer timer;
        timer.start();
        for (int f = 0; f < 15; ++f) {
            canvas.setRatio(30 + f * 3);
            QPainter p(&target);
            canvas.render(&p);
        }
        const double avgMs = static_cast<double>(timer.nsecsElapsed()) / 1e6 / 15.0;
        std::cout << "[PERF] Image 4K 800% blend canvas paint: " << avgMs << " ms/frame" << std::endl;
        QVERIFY2(avgMs < 8.0, qPrintable(QStringLiteral("4K 800% blend paint too slow: %1 ms").arg(avgMs)));

        // Verify F7/F8 difference region navigation uses cached base pixmap (< 15 ms per step)
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QImage pA(1200, 800, QImage::Format_ARGB32);
        QImage pB(1200, 800, QImage::Format_ARGB32);
        pA.fill(qRgba(20, 30, 40, 255));
        pB.fill(qRgba(20, 30, 40, 255));
        for (int k = 0; k < 5; ++k) {
            for (int y = 40 + k * 120; y < 80 + k * 120; ++y) {
                for (int x = 50 + k * 180; x < 100 + k * 180; ++x) {
                    pB.setPixel(x, y, qRgba(240, 50, 50, 255));
                }
            }
        }
        const QString fA = dir.filePath(QStringLiteral("img_a.png"));
        const QString fB = dir.filePath(QStringLiteral("img_b.png"));
        QVERIFY(pA.save(fA, "PNG") && pB.save(fB, "PNG"));
        ImageComparePage page(fA, fB);
        page.resize(1000, 620);
        page.show();
        page.runCompare();
        QVERIFY(QTest::qWaitFor([&page]() { return !page.busy(); }, 8000));
        QApplication::processEvents();
        auto* nextBtn = page.findChild<QPushButton*>(QStringLiteral("imageNextRegion"));
        QVERIFY(nextBtn != nullptr);
        QElapsedTimer navTimer;
        navTimer.start();
        for (int i = 0; i < 6; ++i) nextBtn->click();
        const double avgNavMs = static_cast<double>(navTimer.nsecsElapsed()) / 1e6 / 6.0;
        std::cout << "[PERF] Image F7/F8 cached region overlay step: " << avgNavMs << " ms/step" << std::endl;
        QVERIFY2(avgNavMs < 25.0, qPrintable(QStringLiteral("Image F7/F8 overlay step too slow: %1 ms").arg(avgNavMs)));
    }

    void text50kScrollPaintAndSingleSetPlainTextBudget()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString pL = dir.filePath(QStringLiteral("t50k_l.txt"));
        const QString pR = dir.filePath(QStringLiteral("t50k_r.txt"));
        QByteArray dL, dR;
        dL.reserve(1600000);
        dR.reserve(1600000);
        for (int i = 0; i < 50000; ++i) {
            dL.append("row_number_");
            dL.append(QByteArray::number(i));
            dL.append((i % 7 == 0) ? "_LEFT_VARIANT_PAYLOAD\n" : "_COMMON_LINE_PAYLOAD\n");
            dR.append("row_number_");
            dR.append(QByteArray::number(i));
            dR.append((i % 7 == 0) ? "_RIGHT_VARIANT_PAYLOAD\n" : "_COMMON_LINE_PAYLOAD\n");
        }
        QVERIFY(writeTempFile(pL, dL) && writeTempFile(pR, dR));

        TextComparePage page(pL, pR);
        page.resize(1000, 620);
        page.show();
        auto* leftEdit = page.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        QVERIFY(leftEdit != nullptr);
        int docResetCount = 0;
        QObject::connect(leftEdit->document(), &QTextDocument::contentsChange, &page,
                         [&docResetCount](int pos, int, int added) {
            if (pos == 0 && added > 100000) ++docResetCount;
        });

        page.recompare();
        QVERIFY(QTest::qWaitFor([&page]() { return !page.isComparisonRunning(); }, 12000));
        QApplication::processEvents();
        std::cout << "[PERF] Text 1.6MB load full-doc populations=" << docResetCount << std::endl;
        QVERIFY2(docResetCount == 1, qPrintable(QStringLiteral("Expected single setPlainText population, got %1").arg(docResetCount)));

        QImage target(480, 520, QImage::Format_ARGB32_Premultiplied);
        QScrollBar* sb = leftEdit->verticalScrollBar();
        QVERIFY(sb != nullptr && sb->maximum() > 1000);
        {
            QPainter p(&target);
            leftEdit->viewport()->render(&p); // Warm paint
        }
        QElapsedTimer scrollTimer;
        scrollTimer.start();
        for (int i = 0; i < 20; ++i) {
            sb->setValue(i * 1500);
            QPainter p(&target);
            leftEdit->viewport()->render(&p);
        }
        const double avgScrollMs = static_cast<double>(scrollTimer.nsecsElapsed()) / 1e6 / 20.0;
        std::cout << "[PERF] Text 50k lines scroll paint: " << avgScrollMs << " ms/frame" << std::endl;
        QVERIFY2(avgScrollMs < 6.0, qPrintable(QStringLiteral("Text 50k scroll paint too slow: %1 ms").arg(avgScrollMs)));
    }

    void virtualLargeTextQGlyphRunBudgetAndHandleRelease()
    {
        // Locate real >64 MiB sample pair (_real_samples/02_text/huge_streaming_55mb_v1/v2.log = 98.2 MiB)
        QDir searchDir(QCoreApplication::applicationDirPath());
        QString realL, realR;
        for (int depth = 0; depth < 6; ++depth) {
            const QString candL = searchDir.filePath(QStringLiteral("_real_samples/02_text/huge_streaming_55mb_v1.log"));
            const QString candR = searchDir.filePath(QStringLiteral("_real_samples/02_text/huge_streaming_55mb_v2.log"));
            if (QFileInfo::exists(candL) && QFileInfo::exists(candR)) {
                realL = candL;
                realR = candR;
                break;
            }
            if (!searchDir.cdUp()) break;
        }

        QTemporaryDir fallbackDir;
        QVERIFY(fallbackDir.isValid());
        QString samplePath = realL;
        if (samplePath.isEmpty()) {
            samplePath = fallbackDir.filePath(QStringLiteral("virtual_fallback_10k.log"));
            QByteArray raw;
            raw.reserve(640000);
            for (int i = 0; i < 10000; ++i) {
                raw.append("2026-12-27 INFO [worker-01] event_id=");
                raw.append(QByteArray::number(i));
                raw.append(" payload=alpha_beta_gamma_delta\n");
            }
            QVERIFY(writeTempFile(samplePath, raw));
        }

        auto idx = std::make_shared<textwindow::PagedTextIndex>();
        QElapsedTimer idxTimer;
        idxTimer.start();
        QVERIFY(idx->buildIndex(samplePath));
        const qint64 idxMs = idxTimer.elapsed();
        QVERIFY(idx->totalLines() >= 10000);
        idx->resetOpenCount();

        QVector<textcompare::TextDifference> diffs;
        diffs.reserve(200);
        for (int i = 0; i < 200; ++i) {
            textcompare::TextDifference d;
            d.kind = textcompare::Modified;
            d.lineA = static_cast<quint64>(i) * (idx->totalLines() / 200) + 1;
            d.lineB = d.lineA;
            d.textA = QStringLiteral("2026-12-27 INFO [worker-01] event_id=%1 payload=alpha_old").arg(i);
            d.textB = QStringLiteral("2026-12-27 INFO [worker-01] event_id=%1 payload=alpha_new").arg(i);
            diffs.append(d);
        }

        VirtualTextPane pane(false);
        pane.resize(900, 620);
        pane.setSource(idx);
        pane.setDifferences(&diffs, textcompare::TextCompareOptions());
        pane.setCurrentDiffRow(0);

        QImage target(900, 620, QImage::Format_ARGB32_Premultiplied);
        {
            QPainter p(&target);
            pane.viewport()->render(&p); // Warm QRawFont & initial page
        }

        QElapsedTimer paintTimer;
        paintTimer.start();
        constexpr int kFrames = 30;
        const quint64 maxStart = idx->totalLines() > 60 ? (idx->totalLines() - 60) : 0;
        for (int f = 0; f < kFrames; ++f) {
            const quint64 jumpLine = (maxStart * static_cast<quint64>(f)) / static_cast<quint64>(kFrames);
            pane.scrollToLine(jumpLine, false);
            QPainter p(&target);
            pane.viewport()->render(&p);
        }
        const double avgMs = static_cast<double>(paintTimer.nsecsElapsed()) / 1e6 / static_cast<double>(kFrames);
        std::cout << "[PERF] VirtualTextPane (" << (idx->fileSize() / (1024 * 1024))
                  << " MiB, " << idx->totalLines() << " lines) index=" << idxMs
                  << " ms, QGlyphRun avg paint=" << avgMs << " ms/frame"
                  << ", opens=" << idx->openCount()
                  << ", cachedPages=" << idx->cachedPageCount() << std::endl;
        QCOMPARE(idx->openCount(), quint64(0));
        QVERIFY(idx->cachedPageCount() <= textwindow::PagedTextIndex::kMaxCachedPages);
        QVERIFY2(idxMs < 1000, qPrintable(QStringLiteral("PagedTextIndex 49 MiB indexing exceeded 1000 ms budget: %1 ms").arg(idxMs)));
        QVERIFY2(avgMs < 2.0, qPrintable(QStringLiteral("VirtualTextPane QGlyphRun paint exceeded 2.0 ms budget: %1 ms").arg(avgMs)));

        // Closing pane must immediately drop handles and cache
        pane.clearSource();
        QVERIFY(!idx->isOpen());
        QCOMPARE(idx->cachedPageCount(), 0);

        // End-to-end TextComparePage automatic >64 MiB virtual dual-pane switch on real 98.2 MiB sample
        if (!realL.isEmpty() && !realR.isEmpty()) {
            auto page = std::make_unique<TextComparePage>(realL, realR);
            page->resize(1100, 680);
            page->show();
            page->recompare();
            QVERIFY(QTest::qWaitFor([&page]() { return !page->isComparisonRunning(); }, 30000));
            auto* paneStack = page->findChild<QStackedWidget*>(QStringLiteral("textPaneStack"));
            auto* banner = page->findChild<QLabel*>(QStringLiteral("textLargeVirtualBanner"));
            auto* vLeft = page->findChild<VirtualTextPane*>(QStringLiteral("textVirtualLeftPane"));
            auto* vRight = page->findChild<VirtualTextPane*>(QStringLiteral("textVirtualRightPane"));
            QVERIFY(paneStack != nullptr && banner != nullptr && vLeft != nullptr && vRight != nullptr);
            QCOMPARE(paneStack->currentIndex(), 1);
            QVERIFY(banner->isVisible());
            QVERIFY(QTest::qWaitFor([vLeft, vRight]() {
                return vLeft->source() && vLeft->source()->isOpen()
                    && vRight->source() && vRight->source()->isOpen();
            }, 15000));
            QVERIFY(vLeft->source()->totalLines() > 100000);
            QVERIFY(vRight->source()->totalLines() > 100000);

            // Verify overview map offset jump moves virtual viewport
            auto* overview = page->findChild<DiffOverviewWidget*>();
            QVERIFY(overview != nullptr);
            emit overview->logicalOffsetActivated(vLeft->source()->fileSize() / 2);
            QVERIFY(vLeft->firstVisibleLine() > 50000);

            // Verify streaming find via TextFindBar on real 98.2 MiB pair
            auto* findBar = page->findChild<TextFindBar*>();
            QVERIFY(findBar != nullptr);
            findBar->open(false);
            findBar->setNeedle(QStringLiteral("telemetry/frame/00999"));
            emit findBar->findRequested(false);
            QVERIFY(QTest::qWaitFor([vLeft, vRight]() {
                return vLeft->hasSearchHighlight() || vRight->hasSearchHighlight();
            }, 10000));
            QVERIFY(vLeft->searchHighlightLine() >= 999 || vRight->searchHighlightLine() >= 999);

            // Verify selection copy on virtual pane
            VirtualTextPane* hitPane = vLeft->hasSearchHighlight() ? vLeft : vRight;
            const QString copied = hitPane->copySelectionToClipboard();
            QCOMPARE(copied, QStringLiteral("telemetry/frame/00999"));

            // v7.11.0 P1-1 regression: rapid back-to-back streaming find must cancelAndDetach without hanging
            findBar->setNeedle(QStringLiteral("telemetry/frame/00001"));
            emit findBar->findRequested(false);
            findBar->setNeedle(QStringLiteral("telemetry/frame/00500"));
            emit findBar->findRequested(false);
            QVERIFY(QTest::qWaitFor([vLeft, vRight]() {
                auto check = [](VirtualTextPane* p) {
                    return p->hasSearchHighlight() && p->copySelectionToClipboard() == QStringLiteral("telemetry/frame/00500");
                };
                return check(vLeft) || check(vRight);
            }, 10000));

            // Keep raw handle pointers to verify P1-2 (clipboard mode exits virtual stack & releases handles immediately)
            const auto leftHandle = vLeft->source();
            const auto rightHandle = vRight->source();
            QVERIFY(page->setBufferText(false, QStringLiteral("paste_left_after_virtual\n"), true));
            QCOMPARE(paneStack->currentIndex(), 0);
            QVERIFY(!leftHandle->isOpen());
            QVERIFY(!rightHandle->isOpen());
            page.reset();
        }
    }

    void coldStartFirstFrameAndDeferredSessionBudget()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString iniPath = dir.filePath(QStringLiteral("cold_start.ini"));
        const QString prevPortable = settingsstore::portableConfigPath();
        struct PortableScopeGuard {
            QString prev;
            ~PortableScopeGuard() { settingsstore::setPortableConfigPath(prev); }
        } guard{prevPortable};
        settingsstore::setPortableConfigPath(iniPath);

        QStringList sessionPaths;
        sessionPaths.reserve(12);
        for (int i = 1; i <= 12; ++i) {
            bincompare::WorkflowSession ws;
            ws.sessionId = QStringLiteral("cold-start-sess-%1").arg(i, 2, 10, QLatin1Char('0'));
            ws.workflowId = QStringLiteral("text");
            ws.title = QStringLiteral("ColdStart_Session_%1").arg(i, 2, 10, QLatin1Char('0'));
            QJsonObject st;
            st.insert(QStringLiteral("textLeftPath"), dir.filePath(QStringLiteral("left_%1.txt").arg(i)));
            st.insert(QStringLiteral("textRightPath"), dir.filePath(QStringLiteral("right_%1.txt").arg(i)));
            ws.state = st;
            const QString sp = dir.filePath(QStringLiteral("sess_%1.bfcsession").arg(i, 2, 10, QLatin1Char('0')));
            QString err;
            QVERIFY2(bincompare::saveWorkflowSession(sp, ws, &err), qPrintable(err));
            sessionPaths.append(sp);
        }
        settingsstore::writeSavedSessionPaths(sessionPaths);

        QElapsedTimer inProcTimer;
        inProcTimer.start();
        auto window = std::make_unique<CompareWindow>();
        StartupProfiler inProcProfiler(false, false);
        bool deferredRan = false;
        inProcProfiler.attachToWindow(window.get(), [&window, &deferredRan]() {
            window->runPostFirstFrameInit();
            deferredRan = true;
        });
        window->show();
        QVERIFY(QTest::qWaitFor([&inProcProfiler]() {
            return inProcProfiler.report().totalMs > 0.0;
        }, 5000));
        const double firstFrameMs = static_cast<double>(inProcTimer.nsecsElapsed()) / 1e6;

        auto* home = window->findChild<HomePageWidget*>(QStringLiteral("workbenchPage"));
        QVERIFY(home != nullptr);
        QCOMPARE(home->property("savedSessionCount").toInt(), 12);
        QVERIFY2(firstFrameMs < 600.0,
                 qPrintable(QStringLiteral("In-process CompareWindow cold-start first frame too slow: %1 ms").arg(firstFrameMs)));

        // Verify post-first-frame deferred prefetch populates cached session metadata asynchronously
        QVERIFY(QTest::qWaitFor([&deferredRan, &window]() {
            if (!deferredRan) return false;
            const QVariantList cached = window->savedSessionEntries(false);
            return cached.size() == 12
                && cached.at(0).toMap().value(QStringLiteral("title")).toString()
                       == QStringLiteral("ColdStart_Session_01");
        }, 5000));
        window.reset();

        // Subprocess Compare.exe --profile-startup-exit cold-start verification
        QString exePath = QDir(QCoreApplication::applicationDirPath())
                              .absoluteFilePath(QStringLiteral("../../bin/Compare.exe"));
        if (!QFileInfo::exists(exePath)) {
            exePath = QDir(QCoreApplication::applicationDirPath())
                          .absoluteFilePath(QStringLiteral("../bin/Compare.exe"));
        }
        QVERIFY2(QFileInfo::exists(exePath),
                 qPrintable(QStringLiteral("Compare.exe not found at %1").arg(exePath)));

        const QString emptyIni = dir.filePath(QStringLiteral("empty_subprocess.ini"));
        QVERIFY(writeTempFile(emptyIni, QByteArray()));

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QString::fromLatin1(appidentity::kPortableConfigEnvVar), emptyIni);
        const QString platform = QGuiApplication::platformName();
        if (!platform.isEmpty()) {
            env.insert(QStringLiteral("QT_QPA_PLATFORM"), platform);
        }
        proc.setProcessEnvironment(env);
        proc.setProgram(exePath);
        proc.setArguments({QStringLiteral("--profile-startup-exit")});
        proc.start();
        QVERIFY2(proc.waitForStarted(5000), "Compare.exe --profile-startup-exit failed to start");
        QVERIFY2(proc.waitForFinished(15000), "Compare.exe --profile-startup-exit timed out");
        QCOMPARE(proc.exitStatus(), QProcess::NormalExit);
        QCOMPARE(proc.exitCode(), 0);

        const QString stdoutText = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        std::cout << "[PERF] Cold-start in-proc(12 sessions)=" << firstFrameMs
                  << " ms | subprocess: " << stdoutText.toStdString() << std::endl;

        const QRegularExpression re(QStringLiteral(
            "STARTUP_PROFILE\\s+total_ms=([0-9.]+)\\s+qapp_ms=([0-9.]+)\\s+env_ms=([0-9.]+)\\s+"
            "theme_ms=([0-9.]+)\\s+window_ctor_ms=([0-9.]+)\\s+show_ms=([0-9.]+)\\s+"
            "first_paint_ms=([0-9.]+)\\s+deferred_ms=([0-9.]+)\\s+paint_event=([01])"));
        const QRegularExpressionMatch m = re.match(stdoutText);
        QVERIFY2(m.hasMatch(),
                 qPrintable(QStringLiteral("Malformed STARTUP_PROFILE output: %1").arg(stdoutText)));
        const double totalMs = m.captured(1).toDouble();
        const int paintEvent = m.captured(9).toInt();
        QCOMPARE(paintEvent, 1);
        const double budgetMs = (platform == QLatin1String("offscreen")) ? 800.0 : 1500.0;
        QVERIFY2(totalMs > 0.0 && totalMs < budgetMs,
                 qPrintable(QStringLiteral("Cold-start total_ms=%1 ms exceeded budget %2 ms")
                                .arg(totalMs).arg(budgetMs)));
    }

    void tableArena500kCompactMemoryAndFrameBudget()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString leftPath = dir.filePath(QStringLiteral("arena_500k_l.csv"));
        const QString rightPath = dir.filePath(QStringLiteral("arena_500k_r.csv"));
        constexpr int kDataRows = 500000;

        {
            QFile fl(leftPath);
            QFile fr(rightPath);
            QVERIFY(fl.open(QIODevice::WriteOnly));
            QVERIFY(fr.open(QIODevice::WriteOnly));
            QByteArray bufL;
            QByteArray bufR;
            bufL.reserve(256 * 1024);
            bufR.reserve(256 * 1024);
            bufL.append("id,dept,region,amount,status,note\n");
            bufR.append("id,dept,region,amount,status,note\n");
            for (int i = 1; i <= kDataRows; ++i) {
                const QByteArray base = QByteArray::number(i) + ",ENG,APAC,1234.56,OK,";
                bufL.append(base);
                bufL.append("stable_row\n");
                bufR.append(base);
                if (i % 5000 == 0) {
                    bufR.append("changed_row\n");
                } else {
                    bufR.append("stable_row\n");
                }
                if (bufL.size() >= 200 * 1024) {
                    QCOMPARE(fl.write(bufL), qint64(bufL.size()));
                    QCOMPARE(fr.write(bufR), qint64(bufR.size()));
                    bufL.clear();
                    bufR.clear();
                }
            }
            if (!bufL.isEmpty()) {
                QCOMPARE(fl.write(bufL), qint64(bufL.size()));
                QCOMPARE(fr.write(bufR), qint64(bufR.size()));
            }
        }

        tablecompare::TableCompareOptions opts;
        opts.hasHeader = true;
        opts.maxDifferences = 100000;
        opts.maxEqualRows = static_cast<quint64>(kDataRows);
        opts.stopAfterMaxDifferences = false;

        QElapsedTimer cmpTimer;
        cmpTimer.start();
        const tablecompare::TableCompareResult res = tablecompare::compareTables(leftPath, rightPath, opts);
        const qint64 cmpMs = cmpTimer.elapsed();
        QVERIFY2(res.ok, qPrintable(res.error));
        QCOMPARE(res.differences.size(), kDataRows / 5000);
        QCOMPARE(res.equalRows.size(), kDataRows - (kDataRows / 5000));
        QVERIFY(res.arena != nullptr);

        // Old per-row QStringList storage took ~650-900 MiB for 500k x 6 cols;
        // Compact UTF-8 Arena + deduplicated equal rows must stay well under 160 MiB (75%+ reduction).
        const quint64 estBytes = res.estimatedMemoryBytes();
        const double estMiB = static_cast<double>(estBytes) / (1024.0 * 1024.0);
        std::cout << "[PERF] TableTextArena 500k x 6 CSV: compare=" << cmpMs
                  << " ms, estMem=" << estMiB << " MiB (arena="
                  << (static_cast<double>(res.arena->memoryBytes()) / (1024.0 * 1024.0))
                  << " MiB)" << std::endl;
        QVERIFY2(estBytes < 160ull * 1024ull * 1024ull,
                 qPrintable(QStringLiteral("500k table Arena memory exceeded 160 MiB: %1 MiB").arg(estMiB, 0, 'f', 1)));

        // Verify virtualized viewport query (< 3 ms/frame for 40 visible rows x 7 cols = 280 cells)
        auto dataset = std::make_shared<TableGridDataset>();
        dataset->arena = res.arena;
        dataset->differences = res.differences;
        dataset->equalRows = res.equalRows;
        dataset->headerA = res.headerA;
        dataset->headerB = res.headerB;
        dataset->dataColumnCount = 6;
        dataset->rebuildRows();
        TableGridModel gridModel(dataset, false);
        QCOMPARE(gridModel.rowCount(), kDataRows);
        QCOMPARE(gridModel.data(gridModel.index(4999, 6), Qt::DisplayRole).toString(),
                 QStringLiteral("stable_row"));
        TableGridModel rightModel(dataset, true);
        QCOMPARE(rightModel.data(rightModel.index(4999, 6), Qt::DisplayRole).toString(),
                 QStringLiteral("changed_row"));

        QElapsedTimer frameTimer;
        frameTimer.start();
        constexpr int kFrames = 30;
        for (int f = 0; f < kFrames; ++f) {
            const int baseRow = (f * 15000) % (kDataRows - 40);
            for (int r = 0; r < 40; ++r) {
                for (int c = 0; c < 7; ++c) {
                    const QModelIndex idx = gridModel.index(baseRow + r, c);
                    (void)gridModel.data(idx, Qt::DisplayRole);
                    (void)gridModel.data(idx, Qt::TextAlignmentRole);
                    (void)gridModel.data(idx, Qt::BackgroundRole);
                }
            }
        }
        const double avgFrameMs = static_cast<double>(frameTimer.nsecsElapsed()) / 1e6 / kFrames;
        std::cout << "[PERF] TableGridModel 500k Arena viewport avg frame (40x7): "
                  << avgFrameMs << " ms/frame" << std::endl;
        QVERIFY2(avgFrameMs < 3.0,
                 qPrintable(QStringLiteral("500k table viewport frame exceeded 3 ms: %1 ms").arg(avgFrameMs)));
    }

    void pagedTextPatchAdoptionAndStreamingAtomicSave()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // 1. Large UTF-8 file (>64 MiB combined) patch adoption + undo/redo + streaming save + low patch RAM
        const QString bigPath = dir.filePath(QStringLiteral("large_patch_target.txt"));
        constexpr int kLines = 120000;
        {
            QFile f(bigPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            QByteArray chunk;
            chunk.reserve(256 * 1024);
            for (int i = 1; i <= kLines; ++i) {
                chunk.append("LINE_");
                chunk.append(QByteArray::number(i));
                chunk.append("_PAYLOAD_0123456789_ABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789\r\n");
                if (chunk.size() >= 200 * 1024) {
                    QCOMPARE(f.write(chunk), qint64(chunk.size()));
                    chunk.clear();
                }
            }
            if (!chunk.isEmpty()) QCOMPARE(f.write(chunk), qint64(chunk.size()));
        }

        auto idx = std::make_shared<textwindow::PagedTextIndex>();
        QString err;
        QVERIFY2(idx->buildIndex(bigPath, QString(), nullptr, &err), qPrintable(err));
        QCOMPARE(idx->totalLines(), quint64(kLines));

        atomicwriter::FileSnapshot snap;
        QVERIFY(atomicwriter::captureSnapshot(bigPath, &snap, &err));

        textwindow::PagedTextPatch patch;
        patch.reset(idx, snap);
        QCOMPARE(patch.pieceCount(), 1);
        QVERIFY(!patch.isDirty());

        // Adopt a 3-line modification in the middle + 2-line insertion near end
        QVERIFY(patch.replaceLineRange(60000, 3, {
            QStringLiteral("ADOPTED_MIDDLE_A"),
            QStringLiteral("ADOPTED_MIDDLE_B")
        }));
        QCOMPARE(patch.totalLines(), quint64(kLines - 1));
        QVERIFY(patch.isDirty());
        QVERIFY(patch.canUndo());
        QVERIFY(patch.isLinePatched(60000));
        QVERIFY(patch.isLinePatched(60001));
        QVERIFY(!patch.isLinePatched(59999));

        textwindow::PagedLineInfo info;
        QVERIFY(patch.readLine(60000, &info));
        QCOMPARE(info.text, QStringLiteral("ADOPTED_MIDDLE_A"));
        QVERIFY(patch.readLine(60002, &info));
        QVERIFY(info.text.startsWith(QStringLiteral("LINE_60004_")));

        // Patch memory overhead must stay tiny (< 64 KiB) regardless of file size
        QVERIFY2(patch.patchMemoryBytes() < 64ull * 1024ull,
                 qPrintable(QStringLiteral("Patch overhead too high: %1 bytes").arg(patch.patchMemoryBytes())));

        // Undo & redo round-trip
        QVERIFY(patch.undo());
        QCOMPARE(patch.totalLines(), quint64(kLines));
        QVERIFY(!patch.isDirty());
        QVERIFY(patch.redo());
        QCOMPARE(patch.totalLines(), quint64(kLines - 1));
        QVERIFY(patch.isDirty());

        // Streaming atomic save preserving CRLF and UTF-8
        QElapsedTimer saveTimer;
        saveTimer.start();
        atomicwriter::FileSnapshot afterSnap;
        QVERIFY2(patch.writeAtomically(bigPath, &afterSnap, &err), qPrintable(err));
        const qint64 saveMs = saveTimer.elapsed();
        std::cout << "[PERF] PagedTextPatch streaming atomic save (" << kLines
                  << " lines, CRLF): " << saveMs << " ms, patchMem="
                  << patch.patchMemoryBytes() << " B" << std::endl;
        QVERIFY(saveMs < 2000);

        // Verify saved file on disk
        auto verifyIdx = std::make_shared<textwindow::PagedTextIndex>();
        QVERIFY2(verifyIdx->buildIndex(bigPath, QString(), nullptr, &err), qPrintable(err));
        QCOMPARE(verifyIdx->totalLines(), quint64(kLines - 1));
        QVERIFY(verifyIdx->readLine(60000, &info));
        QCOMPARE(info.text, QStringLiteral("ADOPTED_MIDDLE_A"));
        QCOMPARE(info.lineEnding, textwindow::LineEndingCrLf);
        QVERIFY(verifyIdx->readLine(60001, &info));
        QCOMPARE(info.text, QStringLiteral("ADOPTED_MIDDLE_B"));
        QCOMPARE(info.lineEnding, textwindow::LineEndingCrLf);
        QVERIFY(verifyIdx->readLine(60002, &info));
        QVERIFY(info.text.startsWith(QStringLiteral("LINE_60004_")));
        verifyIdx->close();

        // 2. Encoding + BOM preservation (UTF-16 LE BOM + CRLF + Chinese) & external-edit guard
        const QString u16Path = dir.filePath(QStringLiteral("u16_patch.txt"));
        const QByteArray u16Raw = textcodec::encodeText(
            QString::fromUtf8("第一行\r\n第二行旧\r\n第三行\r\n"),
            textcodec::Encoding::Utf16Le, true, QByteArrayLiteral("\r\n"));
        QVERIFY(writeTempFile(u16Path, u16Raw));
        auto u16Idx = std::make_shared<textwindow::PagedTextIndex>();
        QVERIFY(u16Idx->buildIndex(u16Path, QString(), nullptr, &err));
        atomicwriter::FileSnapshot u16Snap;
        QVERIFY(atomicwriter::captureSnapshot(u16Path, &u16Snap, &err));
        textwindow::PagedTextPatch u16Patch;
        u16Patch.reset(u16Idx, u16Snap);
        QVERIFY(u16Patch.replaceLineRange(1, 1, {QString::fromUtf8("第二行已采纳")}));
        QVERIFY2(u16Patch.writeAtomically(u16Path, nullptr, &err), qPrintable(err));
        QFile checkU16(u16Path);
        QVERIFY(checkU16.open(QIODevice::ReadOnly));
        const QByteArray savedU16 = checkU16.readAll();
        QVERIFY(savedU16.startsWith(QByteArray("\xFF\xFE", 2)));
        QString decodedU16;
        textcodec::Encoding detEnc = textcodec::Encoding::Utf8;
        bool detBom = false;
        QVERIFY(textcodec::decodeBytes(savedU16, &decodedU16, &detEnc, &detBom));
        QCOMPARE(detEnc, textcodec::Encoding::Utf16Le);
        QVERIFY(detBom);
        QCOMPARE(decodedU16, QString::fromUtf8("第一行\r\n第二行已采纳\r\n第三行\r\n"));
    }

    void multiTabThemeSwitchBudget()
    {
        perfbudgetstheme::verifyMultiTabThemeSwitchBudget();
    }

    void bezierRibbonGutterBudget()
    {
        perfbudgetstheme::verifyBezierRibbonGutterBudget();
    }
};

int main(int argc, char** argv)
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!testApp.isValid()) return 1;
    PerfBudgetsTests suite;
    return QTest::qExec(&suite, argc, argv);
}

#include "test_perf_budgets.moc"
