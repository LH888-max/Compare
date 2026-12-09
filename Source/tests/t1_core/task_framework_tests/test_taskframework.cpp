#include <QtTest>

#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QThread>
#include <QSignalSpy>

#include <atomic>

#include "taskframework.h"
#include "asynctaskhost.h"
#include "tableadapter.h"
#include "filecomparer.h"
#include "binarysession.h"
#include "texttask.h"
#include <QEventLoop>
#include <QMutex>
#include <QSemaphore>
#include <QTimer>

using namespace comparetask;

class TaskFrameworkTest final : public QObject {
    Q_OBJECT

private slots:
    void memoryBound();
    void memorySink();
    void sinkReplay();
    void sinkRange();
    void sinkCorrupt();
    void viewRange();
    void publishProgress();
    void controllerHonorsCancellation();
    void controllerConfig();
    void runBinary();
    void staticCancelFail();
    void runTextFolder();
    void staticBinaryWorker();
    void pauseResume();
    void binaryTelemetry();
    void queuedWork();
    void runAdapters();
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

void TaskFrameworkTest::memoryBound()
{
    TaskMemoryBudget budget(4);
    QVERIFY(budget.reserve(4));
    QVERIFY(!budget.reserve(1));
    QCOMPARE(budget.usedBytes(), quint64(4));
    QCOMPARE(budget.peakBytes(), quint64(4));
    budget.release(2);
    QCOMPARE(budget.usedBytes(), quint64(2));
}

void TaskFrameworkTest::memorySink()
{
    TaskMemoryBudget budget(8);
    MemorySink sink(&budget);
    QVERIFY(sink.append(10, QByteArrayLiteral("abc")));
    QCOMPARE(sink.readAll(), QByteArrayLiteral("abc"));
    QCOMPARE(sink.chunks().size(), 1);
    QCOMPARE(sink.chunks().at(0).offset, quint64(10));
    QCOMPARE(sink.readRange(10, 1), QByteArrayLiteral("abc"));
    QCOMPARE(sink.readRange(0, 3), QByteArray());
    QVERIFY(sink.finalize());
    QVERIFY(!sink.append(11, QByteArrayLiteral("x")));
    QCOMPARE(sink.sizeBytes(), quint64(3));
}

void TaskFrameworkTest::sinkReplay()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString path = temp.filePath(QStringLiteral("result.part"));
    FileSink sink(path);
    QVERIFY(sink.append(3, QByteArrayLiteral("left")));
    QVERIFY(sink.append(9, QByteArrayLiteral("right")));
    QVERIFY(sink.finalize());
    QCOMPARE(sink.readAll(), QByteArrayLiteral("leftright"));
    QCOMPARE(sink.chunks().size(), 2);
    QCOMPARE(sink.chunks().at(0).offset, quint64(3));
    QCOMPARE(sink.readRange(9, 1), QByteArrayLiteral("right"));
    FileSink reopened(path);
    QCOMPARE(reopened.readAll(), QByteArrayLiteral("leftright"));
    QVERIFY(reopened.validate());
    QCOMPARE(reopened.readRange(3, 4), QByteArrayLiteral("left"));
    TaskView viewModel;
    QCOMPARE(viewModel.dataInRange(reopened, 9, 1), QByteArrayLiteral("right"));
}

void TaskFrameworkTest::sinkRange()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString path = temp.filePath(QStringLiteral("indexed.part"));
    FileSink sink(path);
    for (quint64 index = 0; index < 130; ++index) {
        QVERIFY(sink.append(index * 4, QByteArrayLiteral("x")));
    }
    QVERIFY(sink.finalize());

    FileSink reopened(path);
    QCOMPARE(reopened.readRange(512, 8), QByteArrayLiteral("xx"));
    QCOMPARE(reopened.readRange(516, 4), QByteArrayLiteral("x"));
    QVERIFY(reopened.validate());
}

void TaskFrameworkTest::sinkCorrupt()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString path = temp.filePath(QStringLiteral("corrupt.part"));
    FileSink sink(path);
    QVERIFY(sink.append(0, QByteArrayLiteral("payload")));
    QVERIFY(sink.finalize());
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite));
    QVERIFY(file.resize(file.size() - 1));
    file.close();

    FileSink reopened(path);
    QVERIFY(!reopened.validate());
    QVERIFY(reopened.errorString().contains(QStringLiteral("损坏或被截断")));
}

void TaskFrameworkTest::viewRange()
{
    TaskMemoryBudget budget(64);
    MemorySink sink(&budget);
    QVERIFY(sink.append(10, QByteArrayLiteral("left")));
    QVERIFY(sink.append(30, QByteArrayLiteral("right")));
    TaskView viewModel;
    QCOMPARE(viewModel.chunksInRange(sink, 11, 1).size(), 1);
    QCOMPARE(viewModel.dataInRange(sink, 29, 2), QByteArrayLiteral("right"));
    QCOMPARE(viewModel.dataInRange(sink, 0, 5), QByteArray());
}

void TaskFrameworkTest::publishProgress()
{
    CompareTaskController controller;
    int progressSignals = 0;
    bool completed = false;
    connect(&controller, &CompareTaskController::progressChanged, this, [&](const TaskProgress &) { ++progressSignals; });
    connect(&controller, &CompareTaskController::completed, this, [&](const TaskSummary &) { completed = true; });
    const TaskSummary summary = controller.run([](TaskContext &context) {
        if (!context.reportProgress(QStringLiteral("读取"), 2, 4)) return false;
        if (!context.reportProgress(QStringLiteral("读取"), 4, 4)) return false;
        return context.sink().append(0, QByteArrayLiteral("ok"));
    });
    QCOMPARE(summary.state, TaskState::Completed);
    QCOMPARE(summary.progress.current, quint64(4));
    QVERIFY(progressSignals >= 2);
    QVERIFY(completed);
}

void TaskFrameworkTest::controllerHonorsCancellation()
{
    CompareTaskController controller;
    const TaskSummary summary = controller.run([](TaskContext &context) {
        context.cancellation().requestCancel();
        return context.reportProgress(QStringLiteral("取消"), 1, 10);
    });
    QCOMPARE(summary.state, TaskState::Canceled);
}

void TaskFrameworkTest::controllerConfig()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    auto sink = std::make_unique<FileSink>(temp.filePath(QStringLiteral("controller.part")));
    CompareTaskController controller;
    QVERIFY(controller.setMemoryLimit(1024));
    QVERIFY(controller.setResultSink(std::move(sink)));
    const TaskSummary summary = controller.run([](TaskContext &context) {
        return context.sink().append(4, QByteArrayLiteral("chunk"));
    });
    QCOMPARE(summary.state, TaskState::Completed);
    QCOMPARE(summary.resultBytes, quint64(5));
    QVERIFY(!controller.setMemoryLimit(2048));
}

void TaskFrameworkTest::runBinary()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftPath = temp.filePath(QStringLiteral("left.bin"));
    const QString rightPath = temp.filePath(QStringLiteral("right.bin"));
    QFile left(leftPath), right(rightPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(right.open(QIODevice::WriteOnly));
    left.write("same");
    right.write("same");
    left.close();
    right.close();

    BinaryCompareAdapter adapter;
    QVERIFY(adapter.open(leftPath, rightPath));
    CompareTaskController controller;
    const TaskSummary summary = controller.run([&adapter](TaskContext &context) {
        return adapter.run(context);
    });
    QCOMPARE(summary.state, TaskState::Completed);
    QCOMPARE(summary.progress.current, summary.progress.total);
}

void TaskFrameworkTest::staticCancelFail()
{
    TaskCancellation cancellation;
    TaskMemoryBudget memory(1024);
    MemorySink sink(&memory);
    const TaskSummary canceled = CompareTaskController::execute(
        [](TaskContext &context) {
            context.cancellation().requestCancel();
            return false;
        }, cancellation, memory, sink);
    QCOMPARE(canceled.state, TaskState::Canceled);

    TaskCancellation failedCancellation;
    TaskMemoryBudget failedMemory(1024);
    MemorySink failedSink(&failedMemory);
    const TaskSummary failed = CompareTaskController::execute(
        [](TaskContext &) { return false; }, failedCancellation, failedMemory, failedSink);
    QCOMPARE(failed.state, TaskState::Failed);
    QVERIFY(!failed.error.isEmpty());
}

void TaskFrameworkTest::runTextFolder()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftPath = temp.filePath(QStringLiteral("left.txt"));
    const QString rightPath = temp.filePath(QStringLiteral("right.txt"));
    QFile left(leftPath), right(rightPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(right.open(QIODevice::WriteOnly));
    left.write("line\n");
    right.write("line\n");
    left.close();
    right.close();

    TextCompareAdapter text;
    QVERIFY(text.open(leftPath, rightPath));
    CompareTaskController textController;
    QCOMPARE(textController.run([&text](TaskContext &context) { return text.run(context); }).state,
             TaskState::Completed);

    const QString leftDir = temp.filePath(QStringLiteral("left-dir"));
    const QString rightDir = temp.filePath(QStringLiteral("right-dir"));
    QVERIFY(QDir().mkpath(leftDir));
    QVERIFY(QDir().mkpath(rightDir));
    FolderCompareAdapter folder;
    QVERIFY(folder.open(leftDir, rightDir));
    CompareTaskController folderController;
    QCOMPARE(folderController.run([&folder](TaskContext &context) { return folder.run(context); }).state,
             TaskState::Completed);
}

void TaskFrameworkTest::staticBinaryWorker()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftPath = temp.filePath(QStringLiteral("left.bin"));
    const QString rightPath = temp.filePath(QStringLiteral("right.bin"));
    QFile left(leftPath), right(rightPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(right.open(QIODevice::WriteOnly));
    left.write("worker");
    right.write("worker");
    left.close();
    right.close();

    comparetask::TaskSummary summary;
    QThread *thread = QThread::create([&summary, leftPath, rightPath]() {
        comparetask::BinaryCompareAdapter adapter;
        if (!adapter.open(leftPath, rightPath)) {
            summary.state = comparetask::TaskState::Failed;
            return;
        }
        comparetask::TaskCancellation cancellation;
        comparetask::TaskMemoryBudget memory(1024 * 1024);
        comparetask::MemorySink sink(&memory);
        summary = comparetask::CompareTaskController::execute(
            [&adapter](comparetask::TaskContext &context) { return adapter.run(context); },
            cancellation, memory, sink);
    });
    thread->start();
    QVERIFY(thread->wait(5000));
    delete thread;
    QCOMPARE(summary.state, comparetask::TaskState::Completed);
}

void TaskFrameworkTest::pauseResume()
{
    TaskCancellation cancellation;
    cancellation.requestPause();
    std::atomic_bool entered{false};
    std::atomic_bool resumed{false};
    QThread *thread = QThread::create([&]() {
        entered.store(true);
        resumed.store(cancellation.waitIfPaused());
    });
    thread->start();
    QTRY_VERIFY(entered.load());
    QTest::qWait(20);
    QVERIFY(thread->isRunning());
    QVERIFY(!resumed.load());
    cancellation.resume();
    QVERIFY(thread->wait(5000));
    delete thread;
    QVERIFY(resumed.load());
}

void TaskFrameworkTest::binaryTelemetry()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftPath = temp.filePath(QStringLiteral("left.bin"));
    const QString rightPath = temp.filePath(QStringLiteral("right.bin"));
    QFile left(leftPath), right(rightPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(right.open(QIODevice::WriteOnly));
    const QByteArray bytes(1024 * 1024, '\0');
    QCOMPARE(left.write(bytes), static_cast<qint64>(bytes.size()));
    QCOMPARE(right.write(bytes), static_cast<qint64>(bytes.size()));
    left.close();
    right.close();

    bincompare::CompareOptions options;
    options.bufferSize = 64 * 1024;
    options.progressIntervalBytes = 64 * 1024;
    const bincompare::CompareResult result = bincompare::compareFiles(
        leftPath.toUtf8().constData(), rightPath.toUtf8().constData(), options);
    QVERIFY(result.ok);
    QVERIFY(result.readOperations >= 2);
    QVERIFY(result.peakBufferBytes > 0);
    QVERIFY(result.peakBufferBytes <= 2ull * options.bufferSize);
}

void TaskFrameworkTest::queuedWork()
{
    TaskScheduler scheduler(2);
    QVERIFY(scheduler.enqueue([](TaskContext &context) { return context.reportProgress(QStringLiteral("一"), 1, 1); }));
    QVERIFY(scheduler.enqueue([](TaskContext &context) { return context.reportProgress(QStringLiteral("二"), 1, 1); }));
    QCOMPARE(scheduler.queuedCount(), 2);
    const QVector<TaskSummary> summaries = scheduler.runAll();
    QCOMPARE(summaries.size(), 2);
    QCOMPARE(summaries.at(0).state, TaskState::Completed);
    QCOMPARE(summaries.at(1).state, TaskState::Completed);
    QCOMPARE(scheduler.queuedCount(), 0);
}

void TaskFrameworkTest::runAdapters()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftPath = temp.filePath(QStringLiteral("left.bin"));
    const QString rightPath = temp.filePath(QStringLiteral("right.bin"));
    QFile left(leftPath), right(rightPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QVERIFY(right.open(QIODevice::WriteOnly));
    left.write("abc");
    right.write("axc");
    left.close();
    right.close();

    BinaryCompareAdapter binary;
    QString error;
    QVERIFY(binary.open(leftPath, rightPath, &error));
    QCOMPARE(binary.kind(), CompareAdapter::Kind::Binary);

    TaskCancellation cancellation;
    TaskMemoryBudget budget(1024);
    MemorySink sink(&budget);
    TaskContext context(cancellation, budget, sink);
    QVERIFY(binary.run(context));
    QVERIFY(sink.sizeBytes() > 0);

    TextCompareAdapter text;
    QVERIFY(text.open(leftPath, rightPath, &error));
    QCOMPARE(text.kind(), CompareAdapter::Kind::Text);
    textcompare::TextCompareOptions textOptions;
    textOptions.maxDifferences = 1;
    textOptions.stopAfterMaxDifferences = true;
    text.setOptions(textOptions);
    TaskCancellation textCancellation;
    TaskMemoryBudget textBudget(1024 * 1024);
    MemorySink textSink(&textBudget);
    TaskContext textContext(textCancellation, textBudget, textSink);
    QVERIFY(text.run(textContext));
    QVERIFY(text.result().ok);
    QCOMPARE(text.result().maxDifferencesReached, true);
    QCOMPARE(text.result().differences.size(), 1);

    const QString leftDir = temp.filePath(QStringLiteral("left-dir"));
    const QString rightDir = temp.filePath(QStringLiteral("right-dir"));
    QVERIFY(QDir().mkpath(leftDir));
    QVERIFY(QDir().mkpath(rightDir));
    FolderCompareAdapter folder;
    QVERIFY(folder.open(leftDir, rightDir, &error));
    QCOMPARE(folder.kind(), CompareAdapter::Kind::Folder);

    BinaryCompareAdapter invalid;
    QVERIFY(!invalid.open(temp.filePath(QStringLiteral("missing.bin")), rightPath, &error));
    QVERIFY(error.contains(QStringLiteral("普通文件")));
}

void TaskFrameworkTest::dropTargetSide()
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

void TaskFrameworkTest::dropUnsafe()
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

void TaskFrameworkTest::threadCancel()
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

void TaskFrameworkTest::requestIdentity()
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

void TaskFrameworkTest::resultGeneration()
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

void TaskFrameworkTest::resultFields()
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

void TaskFrameworkTest::invalidInput()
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

void TaskFrameworkTest::sharedCancel()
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

void TaskFrameworkTest::cancelInvalid()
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

void TaskFrameworkTest::runTable()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftPath = dir.filePath(QStringLiteral("left.csv"));
    const QString rightPath = dir.filePath(QStringLiteral("right.csv"));
    const QString htmlPath = dir.filePath(QStringLiteral("other.html"));
    const auto write = [](const QString &path, const QByteArray &data) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
    };
    QVERIFY(write(leftPath, "id,name\n1,a\n2,b\n"));
    QVERIFY(write(rightPath, "id,name\n1,a\n2,c\n"));
    QVERIFY(write(htmlPath, "<table><tr><td>1</td></tr></table>"));

    TableCompareAdapter adapter;
    QCOMPARE(adapter.kind(), CompareAdapter::Kind::Table);
    QString error;
    QVERIFY(adapter.open(leftPath, htmlPath, &error));
    {
        CompareTaskController crossCtrl;
        tablecompare::TableCompareResult crossRes;
        const TaskSummary crossDone = crossCtrl.run([&](TaskContext &context) {
            crossRes = adapter.compare(context, {});
            return crossRes.ok;
        });
        QCOMPARE(crossDone.state, TaskState::Completed);
        QVERIFY(crossRes.ok && !crossRes.equal);
    }
    error.clear();
    QVERIFY(!adapter.open(dir.path(), rightPath, &error));
    QVERIFY(error.contains(QStringLiteral("表格文件")));
    QVERIFY(adapter.open(leftPath, rightPath, &error));

    CompareTaskController controller;
    tablecompare::TableCompareResult result;
    const TaskSummary done = controller.run([&](TaskContext &context) {
        result = adapter.compare(context, {});
        return result.ok;
    });
    QCOMPARE(done.state, TaskState::Completed);
    QVERIFY(result.ok && !result.equal);
    QCOMPARE(result.differences.size(), 1);

    TaskCancellation cancellation;
    cancellation.requestCancel();
    TaskMemoryBudget memory(1024 * 1024);
    MemorySink sink(&memory);
    tablecompare::TableCompareResult canceledResult;
    const TaskSummary canceled = CompareTaskController::execute(
        [&](TaskContext &context) {
            canceledResult = adapter.compare(context, {});
            return canceledResult.ok;
        }, cancellation, memory, sink);
    QCOMPARE(canceled.state, TaskState::Canceled);
    QVERIFY(canceledResult.canceled);
}

QTEST_MAIN(TaskFrameworkTest)
#include "test_taskframework.moc"
