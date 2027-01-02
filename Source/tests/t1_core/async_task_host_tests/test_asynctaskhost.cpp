#include <QtTest>

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QMutex>
#include <QPointer>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QWaitCondition>

#include <atomic>

#include "asynctaskhost.h"
#include "binarysession.h"
#include "crashdump.h"
#include "filecomparer.h"
#include "tableadapter.h"
#include "texttask.h"

using namespace comparetask;

class AsyncTaskHostTest final : public QObject {
    Q_OBJECT

private slots:
    void asyncHostLifecycleAndProgress();
    void asyncHostThrottlesRapidProgress();
    void asyncHostDestroysDuringCallbackSafely();
    void asyncHostRejectsConcurrentStart();
    void asyncHostDestructorCancelsSafely();
    void crashDumpWritesValidMiniDump();
    void dropTargetSide();
    void dropUnsafe();
    void threadCancel();
    void requestIdentity();
    void resultGeneration();
    void resultFields();
    void invalidInput();
    void sharedCancel();
    void cancelInvalid();
    void runTable();
};

void AsyncTaskHostTest::asyncHostLifecycleAndProgress()
{
    AsyncTaskHost host;
    QSignalSpy busySpy(&host, &AsyncTaskHost::busyChanged);
    QSignalSpy progressSpy(&host, &AsyncTaskHost::progressUpdated);
    QSignalSpy finishedSpy(&host, &AsyncTaskHost::taskFinished);

    AsyncTaskOutcome observed;
    QVector<int> progressValues;
    QEventLoop loop;
    QVERIFY(!host.isRunning());
    QVERIFY(!host.isCancelRequested());

    QVERIFY(host.start(
        [](const std::atomic_bool& canceled, const AsyncTaskHost::ProgressReporter& report) {
            if (canceled.load(std::memory_order_acquire)) {
                return AsyncTaskOutcome{false, true, QString()};
            }
            report(1, 3, QStringLiteral("阶段一"));
            {
                QMutex waitMutex;
                QWaitCondition waitCond;
                QMutexLocker locker(&waitMutex);
                waitCond.wait(&waitMutex, AsyncTaskHost::kProgressThrottleIntervalMs + 10);
            }
            report(2, 3, QStringLiteral("阶段二"));
            {
                QMutex waitMutex;
                QWaitCondition waitCond;
                QMutexLocker locker(&waitMutex);
                waitCond.wait(&waitMutex, AsyncTaskHost::kProgressThrottleIntervalMs + 10);
            }
            report(3, 3, QStringLiteral("完成"));
            return AsyncTaskOutcome{true, false, QString()};
        },
        [&](const AsyncTaskOutcome& out) {
            observed = out;
            loop.quit();
        },
        [&](int current, int total, const QString&) {
            QCOMPARE(total, 3);
            progressValues.append(current);
        }));

    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();

    QVERIFY(!host.isRunning());
    QVERIFY(observed.ok);
    QVERIFY(!observed.canceled);
    QVERIFY(observed.error.isEmpty());
    QCOMPARE(progressValues.size(), 3);
    QCOMPARE(progressValues.last(), 3);
    QVERIFY(busySpy.count() >= 2);
    QCOMPARE(busySpy.first().at(0).toBool(), true);
    QCOMPARE(busySpy.last().at(0).toBool(), false);
    QCOMPARE(progressSpy.count(), 3);
    QCOMPARE(finishedSpy.count(), 1);
    QCOMPARE(finishedSpy.first().at(0).toBool(), true);
    QCOMPARE(finishedSpy.first().at(1).toBool(), false);
}

void AsyncTaskHostTest::asyncHostThrottlesRapidProgress()
{
    AsyncTaskHost host;
    QSignalSpy progressSpy(&host, &AsyncTaskHost::progressUpdated);
    QVector<int> progressValues;
    QEventLoop loop;
    AsyncTaskOutcome observed;

    constexpr int kIterations = 5000;
    QVERIFY(host.start(
        [](const std::atomic_bool& canceled, const AsyncTaskHost::ProgressReporter& report) {
            for (int i = 1; i <= kIterations; ++i) {
                if (canceled.load(std::memory_order_acquire)) {
                    return AsyncTaskOutcome{false, true, QString()};
                }
                report(i, kIterations, QStringLiteral("高频进度"));
            }
            return AsyncTaskOutcome{true, false, QString()};
        },
        [&](const AsyncTaskOutcome& out) {
            observed = out;
            loop.quit();
        },
        [&](int current, int total, const QString&) {
            QCOMPARE(total, kIterations);
            progressValues.append(current);
        }));

    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();

    QVERIFY(observed.ok);
    QVERIFY(!host.isRunning());
    QVERIFY2(progressValues.size() >= 2 && progressValues.size() <= 30,
             qPrintable(QStringLiteral("Expected throttled progress count in [2,30], got %1")
                            .arg(progressValues.size())));
    QCOMPARE(progressValues.last(), kIterations);
    QCOMPARE(progressSpy.count(), progressValues.size());
}

void AsyncTaskHostTest::asyncHostDestroysDuringCallbackSafely()
{
    // Delete host inside taskFinished signal slot; QPointer must prevent UAF before onFinished.
    {
        auto* host = new AsyncTaskHost();
        QPointer<AsyncTaskHost> weakHost(host);
        bool onFinishedCalled = false;
        QEventLoop loop;

        QObject::connect(host, &AsyncTaskHost::taskFinished, host, [&]() {
            delete host;
            QTimer::singleShot(20, &loop, &QEventLoop::quit);
        });
        QVERIFY(host->start(
            [](const std::atomic_bool&, const AsyncTaskHost::ProgressReporter&) {
                return AsyncTaskOutcome{true, false, QString()};
            },
            [&](const AsyncTaskOutcome&) {
                onFinishedCalled = true;
            }));
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        loop.exec();
        QVERIFY(!weakHost);
        QVERIFY(!onFinishedCalled);
    }

    // Delete host inside busyChanged(true) slot; start() must not touch destroyed thread/self.
    {
        auto* host = new AsyncTaskHost();
        QPointer<AsyncTaskHost> weakHost(host);
        QObject::connect(host, &AsyncTaskHost::busyChanged, host, [&](bool running) {
            if (running) {
                delete host;
            }
        });
        const bool started = host->start(
            [](const std::atomic_bool&, const AsyncTaskHost::ProgressReporter&) {
                return AsyncTaskOutcome{true, false, QString()};
            });
        QVERIFY(!started);
        QVERIFY(!weakHost);
    }
}

void AsyncTaskHostTest::crashDumpWritesValidMiniDump()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dumpDir = dir.filePath(QStringLiteral("nested/crashdumps"));
    crashdump::installUnhandledExceptionFilter(dumpDir);
    QVERIFY(QDir(dumpDir).exists());
    QVERIFY(crashdump::lastInstalledDumpDirectory().contains(QStringLiteral("crashdumps")));

    const QString dumpPath = dir.filePath(QStringLiteral("nested/crashdumps/probe.dmp"));
    QString error;
    const bool ok = crashdump::writeMiniDumpForCurrentProcess(dumpPath, &error);
#ifdef Q_OS_WIN
    QVERIFY2(ok, qPrintable(error));
    QFile file(dumpPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray magic = file.read(4);
    QCOMPARE(magic, QByteArrayLiteral("MDMP"));
    QVERIFY(file.size() > 64);
    file.close();

    // Batch 4: latestCrashDumpInfo, recovery guidance, and retention pruning
    const std::optional<crashdump::CrashDumpInfo> info =
        crashdump::latestCrashDumpInfo(0, dumpDir);
    QVERIFY(info.has_value());
    QCOMPARE(info->fileName, QStringLiteral("probe.dmp"));
    QVERIFY(info->sizeBytes > 64);

    const QString guide = crashdump::buildCrashRecoveryGuidance(
        *info, QStringLiteral("v9.2.0"), QStringLiteral("20261231_120000"));
    QVERIFY(guide.contains(QStringLiteral("probe.dmp")));
    QVERIFY(guide.contains(QStringLiteral("v9.2.0")));
    QVERIFY(guide.contains(QStringLiteral("v9.2.0_20261231_120000")));

    // Create 4 extra dumps and prune to maxKeep=2
    for (int i = 0; i < 4; ++i) {
        QFile extra(QDir(dumpDir).filePath(QStringLiteral("extra_%1.dmp").arg(i)));
        QVERIFY(extra.open(QIODevice::WriteOnly));
        QCOMPARE(extra.write("MDMP1234"), static_cast<qint64>(8));
    }
    const int pruned = crashdump::pruneOldCrashDumps(2, dumpDir);
    QCOMPARE(pruned, 3);
    QCOMPARE(QDir(dumpDir).entryList({QStringLiteral("*.dmp")}, QDir::Files).size(), 2);
#else
    QVERIFY(!ok);
#endif
    crashdump::uninstallUnhandledExceptionFilter();
}

void AsyncTaskHostTest::asyncHostRejectsConcurrentStart()
{
    AsyncTaskHost host;
    QSemaphore started;
    QSemaphore release;
    QEventLoop loop;
    bool finished = false;

    QVERIFY(host.start(
        [&](const std::atomic_bool&, const AsyncTaskHost::ProgressReporter&) {
            started.release();
            release.acquire();
            return AsyncTaskOutcome{true, false, QString()};
        },
        [&](const AsyncTaskOutcome&) {
            finished = true;
            loop.quit();
        }));
    QVERIFY(started.tryAcquire(1, 5000));
    QVERIFY(host.isRunning());
    QVERIFY(!host.start([](const std::atomic_bool&, const AsyncTaskHost::ProgressReporter&) {
        return AsyncTaskOutcome{true, false, QString()};
    }));
    release.release();
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    QVERIFY(finished);
    QVERIFY(!host.isRunning());
}

void AsyncTaskHostTest::asyncHostDestructorCancelsSafely()
{
    QSemaphore started;
    std::atomic_bool observedCancel{false};
    {
        AsyncTaskHost host;
        QVERIFY(host.start([&](const std::atomic_bool& canceled, const AsyncTaskHost::ProgressReporter&) {
            started.release();
            while (!canceled.load(std::memory_order_acquire)) {
                QThread::yieldCurrentThread();
            }
            observedCancel.store(true, std::memory_order_release);
            return AsyncTaskOutcome{false, true, QString()};
        }));
        QVERIFY(started.tryAcquire(1, 5000));
    }
    QVERIFY(observedCancel.load(std::memory_order_acquire));
}

void AsyncTaskHostTest::dropTargetSide()
{
    bincompare::BinaryDropRequest request;
    request.paths = {QStringLiteral("left.bin")};
    request.side = bincompare::BinaryInputSide::Right;
    request.rightOccupied = true;

    const bincompare::BinaryDropDecision decision =
        bincompare::decideBinaryDrop(request);
    QVERIFY(decision.accepted);
    QVERIFY(decision.replacementConfirmationRequired);
    QVERIFY(!decision.compareImmediately);
    QVERIFY(decision.error.isEmpty());
}

void AsyncTaskHostTest::dropUnsafe()
{
    bincompare::BinaryDropRequest running;
    running.paths = {QStringLiteral("left.bin")};
    running.running = true;
    const bincompare::BinaryDropDecision runningDecision =
        bincompare::decideBinaryDrop(running);
    QVERIFY(!runningDecision.accepted);
    QVERIFY(runningDecision.error.contains(QStringLiteral("等待")));

    bincompare::BinaryDropRequest tooMany;
    tooMany.paths = {
        QStringLiteral("a.bin"), QStringLiteral("b.bin"), QStringLiteral("c.bin")
    };
    const bincompare::BinaryDropDecision tooManyDecision =
        bincompare::decideBinaryDrop(tooMany);
    QVERIFY(!tooManyDecision.accepted);
    QVERIFY(tooManyDecision.error.contains(QStringLiteral("最多")));
}

void AsyncTaskHostTest::threadCancel()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftPath = temp.filePath(QStringLiteral("left.bin"));
    const QString rightPath = temp.filePath(QStringLiteral("right.bin"));
    QFile left(leftPath), right(rightPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(right.open(QIODevice::WriteOnly));
    const QByteArray payload(1024 * 1024, '\0');
    QCOMPARE(left.write(payload), static_cast<qint64>(payload.size()));
    QCOMPARE(right.write(payload), static_cast<qint64>(payload.size()));
    left.close();
    right.close();

    bincompare::CompareOptions options;
    options.bufferSize = 4096;
    options.progressIntervalBytes = 4096;
    AsyncTaskHost host;
    QSemaphore started;
    QSemaphore proceed;
    bool finishedOk = true;
    bool finishedCanceled = false;
    QString finishedError;
    QEventLoop loop;
    QVERIFY(host.start(
        [&](const std::atomic_bool& canceled, const AsyncTaskHost::ProgressReporter&) {
            started.release();
            proceed.acquire();
            const bincompare::CompareResult res = bincompare::compareFiles(
                leftPath.toUtf8().toStdString(), rightPath.toUtf8().toStdString(), options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); }, {});
            return AsyncTaskOutcome{
                res.ok, res.canceled,
                res.canceled ? QString() : QString::fromUtf8(res.error.c_str())};
        },
        [&](const AsyncTaskOutcome& out) {
            finishedOk = out.ok;
            finishedCanceled = out.canceled;
            finishedError = out.error;
            loop.quit();
        }));
    QVERIFY(started.tryAcquire(1, 5000));
    host.requestCancel();
    proceed.release();
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    QVERIFY(!host.isRunning());
    QVERIFY(!finishedOk);
    QVERIFY(finishedCanceled);
    QVERIFY(finishedError.isEmpty());
}

void AsyncTaskHostTest::requestIdentity()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftPath = temp.filePath(QStringLiteral("left.txt"));
    const QString rightPath = temp.filePath(QStringLiteral("right.txt"));
    QFile left(leftPath), right(rightPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(right.open(QIODevice::WriteOnly));
    QVERIFY(left.write("a\nb\nc\n") > 0);
    QVERIFY(right.write("x\ny\nz\n") > 0);
    left.close();
    right.close();

    texttask::TextTaskRequest request;
    request.taskId = QStringLiteral("task-1");
    request.sessionId = QStringLiteral("session-1");
    request.generation = 3;
    request.leftPath = leftPath;
    request.rightPath = rightPath;
    request.options.maxDifferences = 2;
    request.options.stopAfterMaxDifferences = true;
    QString error;
    QVERIFY(texttask::validateRequest(request, &error));
    QCOMPARE(request.options.maxDifferences, quint64(2));
    QVERIFY(error.isEmpty());

    request.sessionId.clear();
    QVERIFY(!texttask::validateRequest(request, &error));
    QVERIFY(error.contains(QStringLiteral("会话")));
}

void AsyncTaskHostTest::resultGeneration()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftPath = temp.filePath(QStringLiteral("left.txt"));
    const QString rightPath = temp.filePath(QStringLiteral("right.txt"));
    QFile left(leftPath), right(rightPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(right.open(QIODevice::WriteOnly));
    QVERIFY(left.write("a\nb\nc\n") > 0);
    QVERIFY(right.write("x\ny\nz\n") > 0);
    left.close();
    right.close();

    texttask::TextTaskRequest request;
    request.taskId = QStringLiteral("task-typed");
    request.sessionId = QStringLiteral("session-typed");
    request.generation = 9;
    request.leftPath = leftPath;
    request.rightPath = rightPath;
    request.options.maxDifferences = 2;
    request.options.stopAfterMaxDifferences = true;
    AsyncTaskHost host;
    texttask::TextTaskResult result;
    bool completed = false;
    QEventLoop loop;
    QVERIFY(host.start(
        [&](const std::atomic_bool& canceled, const AsyncTaskHost::ProgressReporter&) {
            result = texttask::executeTask(request, canceled);
            return AsyncTaskOutcome{result.comparison.ok, result.comparison.canceled,
                                    result.comparison.error};
        },
        [&](const AsyncTaskOutcome&) {
            completed = true;
            loop.quit();
        }));
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    QVERIFY(completed);
    QCOMPARE(result.taskId, QStringLiteral("task-typed"));
    QCOMPARE(result.sessionId, QStringLiteral("session-typed"));
    QCOMPARE(result.generation, quint64(9));
    QVERIFY(result.comparison.ok);
    QVERIFY(result.comparison.maxDifferencesReached);
    QCOMPARE(result.comparison.differences.size(), 2);
}

void AsyncTaskHostTest::resultFields()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftPath = temp.filePath(QStringLiteral("left.txt"));
    const QString rightPath = temp.filePath(QStringLiteral("right.txt"));
    QFile left(leftPath), right(rightPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(right.open(QIODevice::WriteOnly));
    QVERIFY(left.write("left\nsame\n") > 0);
    QVERIFY(right.write("right\nsame\n") > 0);
    left.close();
    right.close();

    texttask::TextTaskRequest request;
    request.taskId = QStringLiteral("task-golden");
    request.sessionId = QStringLiteral("session-golden");
    request.generation = 11;
    request.leftPath = leftPath;
    request.rightPath = rightPath;
    AsyncTaskHost host;
    QMutex recordMutex;
    QVector<comparetask::TaskState> states;
    QVector<textcompare::TextProgress> progresses;
    texttask::TextTaskResult result;
    bool completed = false;
    QEventLoop loop;
    QVERIFY(host.start(
        [&](const std::atomic_bool& canceled, const AsyncTaskHost::ProgressReporter&) {
            result = texttask::executeTask(
                request,
                canceled,
                [&](comparetask::TaskState state) {
                    QMutexLocker lock(&recordMutex);
                    states.append(state);
                },
                [&](const textcompare::TextProgress& progress) {
                    QMutexLocker lock(&recordMutex);
                    progresses.append(progress);
                });
            return AsyncTaskOutcome{result.comparison.ok, result.comparison.canceled,
                                    result.comparison.error};
        },
        [&](const AsyncTaskOutcome&) {
            completed = true;
            loop.quit();
        }));
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    QVERIFY(completed);
    QVERIFY(states.size() >= 3);
    QCOMPARE(states.last(), comparetask::TaskState::Completed);
    QVERIFY(!progresses.isEmpty());
    QCOMPARE(result.taskId, QStringLiteral("task-golden"));
    QCOMPARE(result.sessionId, QStringLiteral("session-golden"));
    QCOMPARE(result.generation, quint64(11));

    QCOMPARE(result.taskSummary.state, comparetask::TaskState::Completed);
    QCOMPARE(result.taskSummary.progress.current, quint64(11));
    QCOMPARE(result.taskSummary.progress.total, quint64(11));
    QCOMPARE(result.comparison.progress.sizeA, quint64(10));
    QCOMPARE(result.comparison.progress.sizeB, quint64(11));
    QCOMPARE(result.comparison.progress.bytesReadA, quint64(10));
    QCOMPARE(result.comparison.progress.bytesReadB, quint64(11));
    QCOMPARE(result.comparison.progress.differencesFound, quint64(1));
    QCOMPARE(result.comparison.differences.size(), 1);
    const textcompare::TextDifference& difference = result.comparison.differences.first();
    QCOMPARE(difference.lineA, quint64(1));
    QCOMPARE(difference.lineB, quint64(1));
    QCOMPARE(difference.offsetA, quint64(0));
    QCOMPARE(difference.offsetB, quint64(0));
    QCOMPARE(difference.textA, QStringLiteral("left"));
    QCOMPARE(difference.textB, QStringLiteral("right"));
}

void AsyncTaskHostTest::invalidInput()
{
    texttask::TextTaskRequest request;
    request.taskId = QStringLiteral("task-failed");
    request.sessionId = QStringLiteral("session-failed");
    request.generation = 12;
    request.leftPath = QStringLiteral("missing-left.txt");
    request.rightPath = QStringLiteral("missing-right.txt");
    AsyncTaskHost host;
    QMutex recordMutex;
    QVector<comparetask::TaskState> states;
    texttask::TextTaskResult result;
    bool completed = false;
    QEventLoop loop;
    QVERIFY(host.start(
        [&](const std::atomic_bool& canceled, const AsyncTaskHost::ProgressReporter&) {
            result = texttask::executeTask(
                request,
                canceled,
                [&](comparetask::TaskState state) {
                    QMutexLocker lock(&recordMutex);
                    states.append(state);
                });
            return AsyncTaskOutcome{result.comparison.ok, result.comparison.canceled,
                                    result.comparison.error};
        },
        [&](const AsyncTaskOutcome&) {
            completed = true;
            loop.quit();
        }));
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    QVERIFY(completed);
    QVERIFY(states.size() >= 3);
    QCOMPARE(states.last(), comparetask::TaskState::Failed);
    QCOMPARE(result.taskId, QStringLiteral("task-failed"));
    QCOMPARE(result.sessionId, QStringLiteral("session-failed"));
    QCOMPARE(result.generation, quint64(12));
    QCOMPARE(result.taskSummary.state, comparetask::TaskState::Failed);
    QVERIFY(!result.taskSummary.error.isEmpty());
    QVERIFY(result.taskSummary.error.contains(QStringLiteral("普通文本文件")));
    QVERIFY(!result.comparison.ok);
    QVERIFY(!result.comparison.error.isEmpty());
}

void AsyncTaskHostTest::sharedCancel()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftPath = temp.filePath(QStringLiteral("left.txt"));
    const QString rightPath = temp.filePath(QStringLiteral("right.txt"));
    QFile left(leftPath), right(rightPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(right.open(QIODevice::WriteOnly));
    const QByteArray payload(1024 * 1024, 'x');
    QCOMPARE(left.write(payload), static_cast<qint64>(payload.size()));
    QCOMPARE(right.write(payload), static_cast<qint64>(payload.size()));
    left.close();
    right.close();

    texttask::TextTaskRequest request;
    request.taskId = QStringLiteral("task-cancel");
    request.sessionId = QStringLiteral("session-cancel");
    request.generation = 1;
    request.leftPath = leftPath;
    request.rightPath = rightPath;
    AsyncTaskHost host;
    QSemaphore started;
    QSemaphore proceed;
    QMutex recordMutex;
    QVector<comparetask::TaskState> states;
    texttask::TextTaskResult result;
    bool completed = false;
    QEventLoop loop;
    QVERIFY(host.start(
        [&](const std::atomic_bool& canceled, const AsyncTaskHost::ProgressReporter&) {
            started.release();
            proceed.acquire();
            result = texttask::executeTask(
                request,
                canceled,
                [&](comparetask::TaskState state) {
                    QMutexLocker lock(&recordMutex);
                    states.append(state);
                });
            return AsyncTaskOutcome{result.comparison.ok, result.comparison.canceled,
                                    result.comparison.error};
        },
        [&](const AsyncTaskOutcome&) {
            completed = true;
            loop.quit();
        }));
    QVERIFY(started.tryAcquire(1, 5000));
    host.requestCancel();
    proceed.release();
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    QVERIFY(completed);
    QCOMPARE(result.taskId, QStringLiteral("task-cancel"));
    QCOMPARE(result.sessionId, QStringLiteral("session-cancel"));
    QCOMPARE(result.generation, quint64(1));
    QCOMPARE(result.taskSummary.state, comparetask::TaskState::Canceled);
    QVERIFY(states.size() >= 3);
    QCOMPARE(states.last(), comparetask::TaskState::Canceled);
    QVERIFY(result.comparison.canceled);
}

void AsyncTaskHostTest::cancelInvalid()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    texttask::TextTaskRequest request;
    request.taskId = QStringLiteral("canceled-read");
    request.sessionId = QStringLiteral("text-session");
    request.generation = 2;
    request.leftPath = dir.filePath(QStringLiteral("missing.txt"));
    request.rightPath = dir.path();
    AsyncTaskHost host;
    QSemaphore started;
    QSemaphore proceed;
    texttask::TextTaskResult result;
    bool completed = false;
    QEventLoop loop;
    QVERIFY(host.start(
        [&](const std::atomic_bool& canceled, const AsyncTaskHost::ProgressReporter&) {
            started.release();
            proceed.acquire();
            result = texttask::executeTask(request, canceled);
            return AsyncTaskOutcome{result.comparison.ok, result.comparison.canceled,
                                    result.comparison.error};
        },
        [&](const AsyncTaskOutcome&) {
            completed = true;
            loop.quit();
        }));
    QVERIFY(started.tryAcquire(1, 5000));
    host.requestCancel();
    proceed.release();
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    QVERIFY(completed);
    QCOMPARE(result.taskId, request.taskId);
    QCOMPARE(result.sessionId, request.sessionId);
    QCOMPARE(result.generation, request.generation);
    QCOMPARE(result.taskSummary.state, comparetask::TaskState::Canceled);
    QVERIFY(result.comparison.canceled);
}

void AsyncTaskHostTest::runTable()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftPath = dir.filePath(QStringLiteral("left.csv"));
    const QString rightPath = dir.filePath(QStringLiteral("right.csv"));
    const QString htmlPath = dir.filePath(QStringLiteral("other.html"));
    const auto write = [](const QString& path, const QByteArray& data) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
    };
    QVERIFY(write(leftPath, "id,name\n1,a\n2,b\n"));
    QVERIFY(write(rightPath, "id,name\n1,a\n2,c\n"));
    QVERIFY(write(htmlPath, "<table><tr><td>1</td></tr></table>"));

    tableadapter::TableFileComparer adapter;
    QString error;
    QVERIFY(adapter.open(leftPath, htmlPath, &error));
    {
        const tablecompare::TableCompareResult crossRes =
            adapter.compare([]() { return false; }, {});
        QVERIFY(crossRes.ok);
        QVERIFY(!crossRes.equal);
    }
    error.clear();
    QVERIFY(!adapter.open(dir.path(), rightPath, &error));
    QVERIFY(error.contains(QStringLiteral("表格文件")));
    QVERIFY(adapter.open(leftPath, rightPath, &error));

    const tablecompare::TableCompareResult result =
        adapter.compare([]() { return false; }, {});
    QVERIFY(result.ok);
    QVERIFY(!result.equal);
    QCOMPARE(result.differences.size(), 1);

    const tablecompare::TableCompareResult canceledResult =
        adapter.compare([]() { return true; }, {});
    QVERIFY(canceledResult.canceled);
}

QTEST_MAIN(AsyncTaskHostTest)
#include "test_asynctaskhost.moc"
