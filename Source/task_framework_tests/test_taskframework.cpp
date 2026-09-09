#include <QtTest>

#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QThread>

#include <atomic>

#include "taskframework.h"
#include "filecomparer.h"

using namespace comparetask;

class TaskFrameworkTest final : public QObject {
    Q_OBJECT

private slots:
    void memoryBudgetIsBounded();
    void inMemorySinkIsFinalized();
    void segmentedSinkCanBeReplayed();
    void segmentedSinkDetectsCorruption();
    void resultViewModelReadsVisibleRange();
    void controllerPublishesProgressAndCompletion();
    void controllerHonorsCancellation();
    void controllerAcceptsConfiguredSinkAndBudget();
    void controllerRunsBinaryAdapter();
    void staticExecuteReportsCancelAndFailure();
    void controllerRunsTextAndFolderAdapters();
    void staticExecuteRunsBinaryAdapterInWorkerThread();
    void pauseResumeRoundTripInWorkerThread();
    void binaryTelemetryIsBounded();
    void schedulerRunsQueuedWork();
    void adaptersValidateAndRun();
};

void TaskFrameworkTest::memoryBudgetIsBounded()
{
    TaskMemoryBudget budget(4);
    QVERIFY(budget.reserve(4));
    QVERIFY(!budget.reserve(1));
    QCOMPARE(budget.usedBytes(), quint64(4));
    QCOMPARE(budget.peakBytes(), quint64(4));
    budget.release(2);
    QCOMPARE(budget.usedBytes(), quint64(2));
}

void TaskFrameworkTest::inMemorySinkIsFinalized()
{
    TaskMemoryBudget budget(8);
    InMemoryResultSink sink(&budget);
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

void TaskFrameworkTest::segmentedSinkCanBeReplayed()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString path = temp.filePath(QStringLiteral("result.part"));
    SegmentedFileResultSink sink(path);
    QVERIFY(sink.append(3, QByteArrayLiteral("left")));
    QVERIFY(sink.append(9, QByteArrayLiteral("right")));
    QVERIFY(sink.finalize());
    QCOMPARE(sink.readAll(), QByteArrayLiteral("leftright"));
    QCOMPARE(sink.chunks().size(), 2);
    QCOMPARE(sink.chunks().at(0).offset, quint64(3));
    QCOMPARE(sink.readRange(9, 1), QByteArrayLiteral("right"));
    SegmentedFileResultSink reopened(path);
    QCOMPARE(reopened.readAll(), QByteArrayLiteral("leftright"));
    QVERIFY(reopened.validate());
    QCOMPARE(reopened.readRange(3, 4), QByteArrayLiteral("left"));
    TaskResultViewModel viewModel;
    QCOMPARE(viewModel.dataInRange(reopened, 9, 1), QByteArrayLiteral("right"));
}

void TaskFrameworkTest::segmentedSinkDetectsCorruption()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString path = temp.filePath(QStringLiteral("corrupt.part"));
    SegmentedFileResultSink sink(path);
    QVERIFY(sink.append(0, QByteArrayLiteral("payload")));
    QVERIFY(sink.finalize());
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite));
    QVERIFY(file.resize(file.size() - 1));
    file.close();

    SegmentedFileResultSink reopened(path);
    QVERIFY(!reopened.validate());
    QVERIFY(reopened.errorString().contains(QStringLiteral("损坏或被截断")));
}

void TaskFrameworkTest::resultViewModelReadsVisibleRange()
{
    TaskMemoryBudget budget(64);
    InMemoryResultSink sink(&budget);
    QVERIFY(sink.append(10, QByteArrayLiteral("left")));
    QVERIFY(sink.append(30, QByteArrayLiteral("right")));
    TaskResultViewModel viewModel;
    QCOMPARE(viewModel.chunksInRange(sink, 11, 1).size(), 1);
    QCOMPARE(viewModel.dataInRange(sink, 29, 2), QByteArrayLiteral("right"));
    QCOMPARE(viewModel.dataInRange(sink, 0, 5), QByteArray());
}

void TaskFrameworkTest::controllerPublishesProgressAndCompletion()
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

void TaskFrameworkTest::controllerAcceptsConfiguredSinkAndBudget()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    auto sink = std::make_unique<SegmentedFileResultSink>(temp.filePath(QStringLiteral("controller.part")));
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

void TaskFrameworkTest::controllerRunsBinaryAdapter()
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

void TaskFrameworkTest::staticExecuteReportsCancelAndFailure()
{
    TaskCancellation cancellation;
    TaskMemoryBudget memory(1024);
    InMemoryResultSink sink(&memory);
    const TaskSummary canceled = CompareTaskController::execute(
        [](TaskContext &context) {
            context.cancellation().requestCancel();
            return false;
        }, cancellation, memory, sink);
    QCOMPARE(canceled.state, TaskState::Canceled);

    TaskCancellation failedCancellation;
    TaskMemoryBudget failedMemory(1024);
    InMemoryResultSink failedSink(&failedMemory);
    const TaskSummary failed = CompareTaskController::execute(
        [](TaskContext &) { return false; }, failedCancellation, failedMemory, failedSink);
    QCOMPARE(failed.state, TaskState::Failed);
    QVERIFY(!failed.error.isEmpty());
}

void TaskFrameworkTest::controllerRunsTextAndFolderAdapters()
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

void TaskFrameworkTest::staticExecuteRunsBinaryAdapterInWorkerThread()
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
        comparetask::InMemoryResultSink sink(&memory);
        summary = comparetask::CompareTaskController::execute(
            [&adapter](comparetask::TaskContext &context) { return adapter.run(context); },
            cancellation, memory, sink);
    });
    thread->start();
    QVERIFY(thread->wait(5000));
    delete thread;
    QCOMPARE(summary.state, comparetask::TaskState::Completed);
}

void TaskFrameworkTest::pauseResumeRoundTripInWorkerThread()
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

void TaskFrameworkTest::binaryTelemetryIsBounded()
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

void TaskFrameworkTest::schedulerRunsQueuedWork()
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

void TaskFrameworkTest::adaptersValidateAndRun()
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
    InMemoryResultSink sink(&budget);
    TaskContext context(cancellation, budget, sink);
    QVERIFY(binary.run(context));
    QVERIFY(sink.sizeBytes() > 0);

    TextCompareAdapter text;
    QVERIFY(text.open(leftPath, rightPath, &error));
    QCOMPARE(text.kind(), CompareAdapter::Kind::Text);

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

QTEST_MAIN(TaskFrameworkTest)
#include "test_taskframework.moc"
