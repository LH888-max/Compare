#include "apptheme.h"
#include "asynctaskhost.h"
#include "bfc_ui_test_support.h"
#include "cachedoverviewlane.h"
#include "chunks.h"
#include "commands.h"
#include "diffoverviewwidget.h"
#include "folderresultmodel.h"
#include "formatutils.h"
#include "settingsstore.h"
#include "tablegridmodel.h"
#include "tableresultmodel.h"
#include "textcomparepage.h"
#include "textpreviewedit.h"

#include <QApplication>
#include <QBuffer>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPixmap>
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
        dataset->dataColumnCount = 4;
        dataset->headerA = {QStringLiteral("ID"), QStringLiteral("Amount"), QStringLiteral("Date"), QStringLiteral("Note")};
        dataset->headerB = dataset->headerA;
        dataset->differences.reserve(kRows);
        for (int i = 0; i < kRows; ++i) {
            tablecompare::TableDifference d;
            d.kind = (i % 5 == 0) ? tablecompare::Modified : tablecompare::Equal;
            d.rowA = static_cast<quint64>(i + 1);
            d.rowB = static_cast<quint64>(i + 1);
            d.key = QString::number(i + 1);
            d.gridCellsA = {QString::number(i), QStringLiteral("$1,234.56"), QStringLiteral("2026-12-25"), QStringLiteral("alpha text")};
            d.gridCellsB = {QString::number(i), QStringLiteral("$1,234.99"), QStringLiteral("2026-12-25"), QStringLiteral("beta text")};
            if (d.kind == tablecompare::Modified) d.changedColumns = {1, 3};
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
        summaryModel.replaceResults(dataset->differences, eqEmpty, dataset->headerA);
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
};

int main(int argc, char** argv)
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!testApp.isValid()) return 1;
    PerfBudgetsTests suite;
    return QTest::qExec(&suite, argc, argv);
}

#include "test_perf_budgets.moc"
