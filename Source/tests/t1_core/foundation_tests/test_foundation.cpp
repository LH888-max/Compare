#include "asynctaskhost.h"
#include "atomicdocumentwriter.h"
#include "filecomparer.h"

#include <QEventLoop>
#include <QFile>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

class FoundationTests : public QObject {
    Q_OBJECT

private slots:
    void atomicWriterPreservesUtf8BomGb18030Utf16();
    void atomicWriterDetectsExternalModification();
    void asyncTaskHostLifecycleAndCancel();
    void asyncTaskHostDestructorWaitsSafely();
    void fileComparerSkipsPostLimitReads();
};

void FoundationTests::atomicWriterPreservesUtf8BomGb18030Utf16()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString sample = QString::fromUtf8("第一行中文\n第二行测试\n");

    // 1. UTF-8 with BOM + CRLF
    {
        const QString path = dir.filePath(QStringLiteral("utf8bom.txt"));
        QString err;
        QVERIFY2(atomicwriter::writeTextWithEncoding(
                     path, sample, textcodec::Encoding::Utf8Bom, true, QByteArrayLiteral("\r\n"), &err),
                 qPrintable(err));
        atomicwriter::FileSnapshot snap;
        QVERIFY2(atomicwriter::captureSnapshot(path, &snap, &err), qPrintable(err));
        QCOMPARE(snap.encoding, textcodec::Encoding::Utf8Bom);
        QVERIFY(snap.hasBom);
        QCOMPARE(snap.lineEnding, QByteArrayLiteral("\r\n"));

        atomicwriter::FileSnapshot updated;
        QVERIFY2(atomicwriter::writeTextDocument(
                     path, QString::fromUtf8("已修改内容\n新行"), &snap, &updated, &err),
                 qPrintable(err));
        QVERIFY(updated.valid);
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray raw = f.readAll();
        QVERIFY(raw.startsWith("\xEF\xBB\xBF"));
        QVERIFY(raw.contains("\r\n"));
    }

    // 2. GB18030 + LF
    {
        const QString path = dir.filePath(QStringLiteral("gbk.csv"));
        QString err;
        QVERIFY2(atomicwriter::writeTextWithEncoding(
                     path, QString::fromUtf8("编号,名称\n1,对比大师\n"),
                     textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\n"), &err),
                 qPrintable(err));
        atomicwriter::FileSnapshot snap;
        QVERIFY2(atomicwriter::captureSnapshot(path, &snap, &err), qPrintable(err));
        QCOMPARE(snap.encoding, textcodec::Encoding::Gb18030);
        QVERIFY(!snap.hasBom);

        QVERIFY2(atomicwriter::writeTextDocument(
                     path, QString::fromUtf8("编号,名称\n1,新版对比大师\n"), &snap, nullptr, &err),
                 qPrintable(err));
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QString decoded;
        textcodec::Encoding enc = textcodec::Encoding::Utf8;
        QVERIFY(textcodec::decodeBytes(f.readAll(), &decoded, &enc));
        QCOMPARE(enc, textcodec::Encoding::Gb18030);
        QVERIFY(decoded.contains(QString::fromUtf8("新版对比大师")));
    }

    // 3. UTF-16LE with BOM
    {
        const QString path = dir.filePath(QStringLiteral("utf16.txt"));
        QString err;
        QVERIFY2(atomicwriter::writeTextWithEncoding(
                     path, sample, textcodec::Encoding::Utf16Le, true, QByteArrayLiteral("\r\n"), &err),
                 qPrintable(err));
        atomicwriter::FileSnapshot snap;
        QVERIFY2(atomicwriter::captureSnapshot(path, &snap, &err), qPrintable(err));
        QCOMPARE(snap.encoding, textcodec::Encoding::Utf16Le);
        QVERIFY(snap.hasBom);
    }
}

void FoundationTests::atomicWriterDetectsExternalModification()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("guarded.txt"));
    QString err;
    QVERIFY(atomicwriter::writeTextWithEncoding(
        path, QStringLiteral("v1\n"), textcodec::Encoding::Utf8, false, QByteArrayLiteral("\n"), &err));

    atomicwriter::FileSnapshot snap;
    QVERIFY(atomicwriter::captureSnapshot(path, &snap, &err));

    // Modify externally
    QVERIFY(atomicwriter::writeBytes(path, QByteArrayLiteral("v2-external\n"), &err));

    QString saveErr;
    QVERIFY(!atomicwriter::writeTextDocument(path, QStringLiteral("v3-local\n"), &snap, nullptr, &saveErr));
    QVERIFY(saveErr.contains(QString::fromUtf8("外部")));
}

void FoundationTests::asyncTaskHostLifecycleAndCancel()
{
    comparetask::AsyncTaskHost host;
    QVERIFY(!host.isRunning());

    bool callbackSawIdle = false;
    bool callbackOk = false;
    int progressCalls = 0;

    QEventLoop loop;
    QVERIFY(host.start(
        [](const std::atomic_bool& canceled,
           const comparetask::AsyncTaskHost::ProgressReporter& report) {
            report(1, 2, QStringLiteral("step1"));
            if (canceled.load()) {
                return comparetask::AsyncTaskOutcome{false, true, QString()};
            }
            report(2, 2, QStringLiteral("step2"));
            return comparetask::AsyncTaskOutcome{true, false, QString()};
        },
        [&](const comparetask::AsyncTaskOutcome& outcome) {
            callbackSawIdle = !host.isRunning();
            callbackOk = outcome.ok && !outcome.canceled;
            loop.quit();
        },
        [&](int, int, const QString&) {
            ++progressCalls;
        }));
    QVERIFY(host.isRunning());
    // Reject concurrent start while busy
    QVERIFY(!host.start([](const std::atomic_bool&, const comparetask::AsyncTaskHost::ProgressReporter&) {
        return comparetask::AsyncTaskOutcome{true, false, QString()};
    }));
    loop.exec();
    QVERIFY(callbackSawIdle);
    QVERIFY(callbackOk);
    QVERIFY(!host.isRunning());
    QVERIFY(progressCalls >= 1);

    // Cancellation path
    bool sawCanceled = false;
    QSemaphore cancelStarted;
    QEventLoop cancelLoop;
    QVERIFY(host.start(
        [&cancelStarted](const std::atomic_bool& canceled,
                         const comparetask::AsyncTaskHost::ProgressReporter&) {
            cancelStarted.release();
            while (!canceled.load(std::memory_order_acquire)) {
                QThread::yieldCurrentThread();
            }
            return comparetask::AsyncTaskOutcome{false, true, QString()};
        },
        [&](const comparetask::AsyncTaskOutcome& outcome) {
            sawCanceled = outcome.canceled && !outcome.ok;
            cancelLoop.quit();
        }));
    QVERIFY(cancelStarted.tryAcquire(1, 5000));
    host.requestCancel();
    cancelLoop.exec();
    QVERIFY(sawCanceled);
    QVERIFY(!host.isRunning());
}

void FoundationTests::asyncTaskHostDestructorWaitsSafely()
{
    std::atomic_bool exited{false};
    QSemaphore started;
    {
        comparetask::AsyncTaskHost host;
        QVERIFY(host.start([&exited, &started](const std::atomic_bool& canceled,
                                               const comparetask::AsyncTaskHost::ProgressReporter&) {
            started.release();
            while (!canceled.load(std::memory_order_acquire)) {
                QThread::yieldCurrentThread();
            }
            exited.store(true);
            return comparetask::AsyncTaskOutcome{false, true, QString()};
        }));
        QVERIFY(started.tryAcquire(1, 5000));
    }
    QVERIFY(exited.load());
}

void FoundationTests::fileComparerSkipsPostLimitReads()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pathA = dir.filePath(QStringLiteral("limit_a.bin"));
    const QString pathB = dir.filePath(QStringLiteral("limit_b.bin"));
    const quint64 totalSize = 32ull * 1024ull * 1024ull;

    {
        QFile fa(pathA);
        QVERIFY(fa.open(QIODevice::WriteOnly));
        QVERIFY(fa.resize(static_cast<qint64>(totalSize)));
        QVERIFY(fa.seek(0));
        QCOMPARE(fa.write(QByteArray::fromHex("1100220033004400")), static_cast<qint64>(8));
    }
    {
        QFile fb(pathB);
        QVERIFY(fb.open(QIODevice::WriteOnly));
        QVERIFY(fb.resize(static_cast<qint64>(totalSize)));
        QVERIFY(fb.seek(0));
        QCOMPARE(fb.write(QByteArray::fromHex("AA00BB00CC00DD00")), static_cast<qint64>(8));
    }

    bincompare::CompareOptions opts;
    opts.bufferSize = 64 * 1024;
    opts.maxDifferences = 2;
    opts.stopAfterMaxDifferences = false;

    int progressCalls = 0;
    QElapsedTimer timer;
    timer.start();
    const bincompare::CompareResult res = bincompare::compareFiles(
        pathA.toUtf8().toStdString(),
        pathB.toUtf8().toStdString(),
        opts,
        []() { return false; },
        [&progressCalls](const bincompare::CompareProgress&) { ++progressCalls; });
    const qint64 elapsedMs = timer.elapsed();

    QVERIFY2(res.ok && res.error.empty(), res.error.c_str());
    QVERIFY(!res.equal);
    QVERIFY(res.maxDifferencesReached);
    QCOMPARE(res.bytesCompared, totalSize);
    QCOMPARE(res.differences.size(), static_cast<std::size_t>(2));
    QCOMPARE(res.differences.at(0).offsetA, static_cast<quint64>(0));
    QCOMPARE(res.differences.at(0).lengthA, static_cast<quint64>(1));
    QCOMPARE(res.differences.at(1).offsetA, static_cast<quint64>(2));
    QCOMPARE(res.differences.at(1).lengthA, static_cast<quint64>(1));
    // Must short-circuit after the first 64 KiB block rather than scanning all 512 blocks.
    QVERIFY2(res.readOperations <= 4, qPrintable(QString::number(res.readOperations)));
    QVERIFY2(progressCalls <= 8, qPrintable(QString::number(progressCalls)));
    QVERIFY2(elapsedMs < 2000, qPrintable(QString::number(elapsedMs)));
}

QTEST_GUILESS_MAIN(FoundationTests)

#include "test_foundation.moc"
