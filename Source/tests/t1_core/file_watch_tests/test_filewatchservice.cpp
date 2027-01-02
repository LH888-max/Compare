#include "filewatchservice.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TestFileWatchService final : public QObject {
    Q_OBJECT

private slots:
    void watchesFileDebouncesAndIgnoresUnrelatedSiblings()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString targetPath = dir.filePath(QStringLiteral("left.txt"));
        const QString otherPath = dir.filePath(QStringLiteral("unrelated.txt"));
        const QString sentinelPath = dir.filePath(QStringLiteral("sentinel.txt"));
        {
            QFile f(targetPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("initial\n");
            QFile s(sentinelPath);
            QVERIFY(s.open(QIODevice::WriteOnly));
            s.write("0\n");
        }

        comparetask::FileWatchService svc;
        svc.setDebounceMs(60);
        QSignalSpy spy(&svc, &comparetask::FileWatchService::sessionPathsChanged);

        svc.watchSession(QStringLiteral("s1"), {targetPath});
        svc.watchSession(QStringLiteral("sentinel"), {sentinelPath});
        QCOMPARE(svc.watchedSessionCount(), 2);
        QCOMPARE(svc.activeWatchHandleCount(), 1);

        auto countFor = [&](const QString& sid) {
            int n = 0;
            for (int i = 0; i < spy.count(); ++i) {
                if (spy.at(i).at(0).toString() == sid) ++n;
            }
            return n;
        };

        // Touching an unrelated sibling should not trigger session s1; use sentinel session
        // in the same directory as a deterministic barrier for OS notification delivery.
        {
            QFile f(otherPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("noise\n");
            QFile s(sentinelPath);
            QVERIFY(s.open(QIODevice::WriteOnly | QIODevice::Truncate));
            s.write("1\n");
        }
        QVERIFY(QTest::qWaitFor([&]() { return countFor(QStringLiteral("sentinel")) >= 1; }, 3000));
        QCOMPARE(countFor(QStringLiteral("s1")), 0);

        // Burst writes to the watched file should coalesce into a single debounced emission
        for (int i = 0; i < 4; ++i) {
            QFile f(targetPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(QByteArray("burst-") + QByteArray::number(i));
        }
        QVERIFY(QTest::qWaitFor([&]() { return countFor(QStringLiteral("s1")) >= 1; }, 3000));
        {
            QFile s(sentinelPath);
            QVERIFY(s.open(QIODevice::WriteOnly | QIODevice::Truncate));
            s.write("2\n");
        }
        QVERIFY(QTest::qWaitFor([&]() { return countFor(QStringLiteral("sentinel")) >= 2; }, 3000));
        QCOMPARE(countFor(QStringLiteral("s1")), 1);
        int s1Index = -1;
        for (int i = 0; i < spy.count(); ++i) {
            if (spy.at(i).at(0).toString() == QStringLiteral("s1")) {
                s1Index = i;
                break;
            }
        }
        QVERIFY(s1Index >= 0);
        const QStringList changed = spy.at(s1Index).at(1).toStringList();
        QVERIFY(!changed.isEmpty());
        QCOMPARE(QDir::cleanPath(changed.first()).toCaseFolded(),
                 QDir::cleanPath(targetPath).toCaseFolded());

        // Closing both sessions immediately releases the underlying Win32 directory handle
        svc.unwatchSession(QStringLiteral("s1"));
        QCOMPARE(svc.watchedSessionCount(), 1);
        QCOMPARE(svc.activeWatchHandleCount(), 1);
        svc.unwatchSession(QStringLiteral("sentinel"));
        QCOMPARE(svc.watchedSessionCount(), 0);
        QCOMPARE(svc.activeWatchHandleCount(), 0);
    }

    void watchesRecursiveDirectoryWithSingleHandleAndReleasesDeterministically()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.filePath(QStringLiteral("tree"));
        const QString nested = root + QStringLiteral("/a/b/c");
        QVERIFY(QDir().mkpath(nested));

        comparetask::FileWatchService svc;
        svc.setDebounceMs(50);
        QSignalSpy spy(&svc, &comparetask::FileWatchService::sessionPathsChanged);

        // Two sessions watching the same directory tree share 1 handle
        svc.watchSession(QStringLiteral("folder1"), {root});
        svc.watchSession(QStringLiteral("folder2"), {root});
        QCOMPARE(svc.activeWatchHandleCount(), 1);

        {
            QFile f(nested + QStringLiteral("/deep.txt"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("nested change\n");
        }
        QVERIFY(QTest::qWaitFor([&]() { return spy.count() >= 2; }, 3000));
        QSet<QString> notifiedSessions;
        for (int i = 0; i < spy.count(); ++i) {
            notifiedSessions.insert(spy.at(i).at(0).toString());
        }
        QVERIFY(notifiedSessions.contains(QStringLiteral("folder1")));
        QVERIFY(notifiedSessions.contains(QStringLiteral("folder2")));

        svc.unwatchSession(QStringLiteral("folder1"));
        QCOMPARE(svc.activeWatchHandleCount(), 1);

        svc.unwatchSession(QStringLiteral("folder2"));
        QCOMPARE(svc.activeWatchHandleCount(), 0);

        // Deterministic handle release must allow immediate deletion of the watched root directory
        QVERIFY(QDir(root).removeRecursively());
    }
};

QTEST_MAIN(TestFileWatchService)
#include "test_filewatchservice.moc"
