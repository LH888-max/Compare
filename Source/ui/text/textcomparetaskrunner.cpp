#include "textcomparetaskrunner.h"
#include "diffoverviewwidget.h"
#include "textpreviewedit.h"

#include <QMetaObject>
#include <QPointer>
#include <QTextBlock>
#include <QTextCursor>
#include <QUuid>
#include <algorithm>
#include <memory>

TextCompareTaskRunner::TextCompareTaskRunner(QObject* parent)
    : QObject(parent),
      compareTaskHost_(new comparetask::AsyncTaskHost(this)),
      largeWindowHost_(new comparetask::AsyncTaskHost(this))
{
    qRegisterMetaType<QVector<textcompare::TextDifference>>("QVector<textcompare::TextDifference>");
    qRegisterMetaType<textcompare::TextProgress>("textcompare::TextProgress");
    qRegisterMetaType<comparetask::TaskState>("comparetask::TaskState");
    qRegisterMetaType<comparetask::TaskSummary>("comparetask::TaskSummary");
    qRegisterMetaType<texttask::TextTaskResult>("texttask::TextTaskResult");
}

TextCompareTaskRunner::~TextCompareTaskRunner()
{
    cancelAndWait();
}

bool TextCompareTaskRunner::isRunning() const
{
    return compareTaskHost_ && compareTaskHost_->isRunning();
}

double TextCompareTaskRunner::elapsedSeconds() const
{
    return compareTimer_.isValid() ? (compareTimer_.elapsed() / 1000.0) : 0.0;
}

void TextCompareTaskRunner::setLargeWindowTargetBlocks(int blockA, int blockB)
{
    largeWindowTargetBlockA_ = blockA;
    largeWindowTargetBlockB_ = blockB;
}

void TextCompareTaskRunner::startCompare(const QString& leftPath,
                                         const QString& rightPath,
                                         const textcompare::TextCompareOptions& options)
{
    if (isRunning()) return;
    cancelLargeFileWindow();
    largeWindowTargetBlockA_ = -1;
    largeWindowTargetBlockB_ = -1;

    compareTimer_.start();
    texttask::TextTaskRequest request;
    request.taskId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    request.sessionId = taskSessionId_.isEmpty()
        ? QStringLiteral("standalone-text-session") : taskSessionId_;
    request.generation = ++taskGeneration_;
    request.leftPath = leftPath;
    request.rightPath = rightPath;
    request.options = options;
    currentTaskSessionId_ = request.sessionId;
    currentTaskId_ = request.taskId;
    activeTaskRequest_ = request;
    taskResultHandled_ = false;
    updateTaskState(comparetask::TaskState::Created);

    auto resultBox = std::make_shared<texttask::TextTaskResult>();
    resultBox->taskId = request.taskId;
    resultBox->sessionId = request.sessionId;
    resultBox->generation = request.generation;
    QPointer<TextCompareTaskRunner> self(this);

    compareTaskHost_->start(
        [self, request, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *resultBox = texttask::executeTask(
                request,
                canceled,
                [self, request](comparetask::TaskState state) {
                    if (state != comparetask::TaskState::Queued
                        && state != comparetask::TaskState::Running) {
                        return;
                    }
                    if (!self) return;
                    QMetaObject::invokeMethod(
                        self.data(),
                        [self, request, state]() {
                            if (self) {
                                self->handleTaskState(request.taskId, request.sessionId,
                                                      request.generation, state);
                            }
                        },
                        Qt::QueuedConnection);
                },
                [self, request, &canceled](const textcompare::TextProgress& progress) {
                    if (canceled.load(std::memory_order_acquire) || !self) return;
                    QMetaObject::invokeMethod(
                        self.data(),
                        [self, request, progress]() {
                            if (self) {
                                self->handleTaskProgress(request.taskId, request.sessionId,
                                                         request.generation, progress);
                            }
                        },
                        Qt::QueuedConnection);
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->comparison.ok;
            out.canceled = resultBox->comparison.canceled;
            out.error = resultBox->comparison.error;
            return out;
        },
        [self, request, resultBox](const comparetask::AsyncTaskOutcome&) {
            if (!self) return;
            self->handleTaskState(request.taskId, request.sessionId, request.generation,
                                  resultBox->taskSummary.state);
            self->handleTaskResult(*resultBox);
            if (!self->taskResultHandled_
                && self->taskState_ == comparetask::TaskState::CancelRequested) {
                self->taskResultHandled_ = true;
                self->updateTaskState(comparetask::TaskState::Canceled);
                emit self->comparisonCanceled();
            }
            emit self->taskFinished();
        });
}

void TextCompareTaskRunner::requestCancel()
{
    cancelLargeFileWindow();
    if (!isRunning()) return;
    if (taskState_ == comparetask::TaskState::Completed
        || taskState_ == comparetask::TaskState::Failed
        || taskState_ == comparetask::TaskState::Canceled) {
        return;
    }
    compareTaskHost_->requestCancel();
    updateTaskState(comparetask::TaskState::CancelRequested);
}

void TextCompareTaskRunner::cancelAndWait()
{
    cancelLargeFileWindow();
    if (largeWindowHost_) largeWindowHost_->cancelAndWait();
    if (compareTaskHost_) compareTaskHost_->cancelAndWait();
}

void TextCompareTaskRunner::updateTaskState(comparetask::TaskState state)
{
    if (taskState_ == state && state != comparetask::TaskState::Created) {
        return;
    }
    taskState_ = state;
    emit taskStateChanged(currentTaskId_, currentTaskSessionId_, taskGeneration_, state);
}

void TextCompareTaskRunner::handleTaskState(const QString& taskId,
                                            const QString& sessionId,
                                            quint64 generation,
                                            comparetask::TaskState state)
{
    if (taskResultHandled_ || taskId != currentTaskId_
        || sessionId != currentTaskSessionId_
        || generation != taskGeneration_) {
        return;
    }
    if (taskState_ == comparetask::TaskState::CancelRequested
        && (state == comparetask::TaskState::Queued || state == comparetask::TaskState::Running)) {
        return;
    }
    updateTaskState(state);
}

void TextCompareTaskRunner::handleTaskProgress(const QString& taskId,
                                               const QString& sessionId,
                                               quint64 generation,
                                               const textcompare::TextProgress& progress)
{
    if (taskResultHandled_ || taskState_ == comparetask::TaskState::CancelRequested
        || taskId != currentTaskId_
        || sessionId != currentTaskSessionId_
        || generation != taskGeneration_) {
        return;
    }
    emit progressUpdated(progress);
}

void TextCompareTaskRunner::handleTaskResult(const texttask::TextTaskResult& taskResult)
{
    if (taskResultHandled_ || currentTaskId_.isEmpty()
        || taskResult.taskId != currentTaskId_
        || taskResult.sessionId != currentTaskSessionId_
        || taskResult.generation != taskGeneration_) {
        return;
    }
    taskResultHandled_ = true;
    if (taskState_ == comparetask::TaskState::CancelRequested
        && taskResult.taskSummary.state != comparetask::TaskState::Canceled) {
        updateTaskState(comparetask::TaskState::Canceled);
        emit comparisonCanceled();
        return;
    }
    updateTaskState(taskResult.taskSummary.state);
    const textcompare::TextCompareResult& result = taskResult.comparison;
    if (result.canceled) {
        emit comparisonCanceled();
    } else if (!result.ok) {
        const QString error = result.error.isEmpty()
            ? taskResult.taskSummary.error : result.error;
        emit comparisonFailed(error.isEmpty() ? QStringLiteral("任务失败") : error);
    } else {
        updateTaskState(comparetask::TaskState::Completed);
        emit comparisonCompleted(result.equal,
                                 result.maxDifferencesReached,
                                 result.progress.differencesFound,
                                 result.differences,
                                 result.notice);
    }
}

void TextCompareTaskRunner::cancelLargeFileWindow()
{
    ++largeWindowGen_;
    hasPendingLargeWindow_ = false;
    if (largeWindowHost_ && largeWindowHost_->isRunning()) {
        largeWindowHost_->requestCancel();
    }
}

void TextCompareTaskRunner::requestLargeFileWindow(const QString& leftPath,
                                                   const QString& rightPath,
                                                   const QString& leftEnc,
                                                   const QString& rightEnc,
                                                   quint64 offsetA,
                                                   quint64 offsetB,
                                                   quint64 lineHintA,
                                                   quint64 lineHintB,
                                                   int highlightRow)
{
    if (!largeWindowHost_ || leftPath.isEmpty() || rightPath.isEmpty()) return;
    const quint64 gen = ++largeWindowGen_;
    PendingLargeWindow req{leftPath, rightPath, leftEnc, rightEnc,
                           offsetA, offsetB, lineHintA, lineHintB, highlightRow};
    if (largeWindowHost_->isRunning()) {
        hasPendingLargeWindow_ = true;
        pendingLargeWindow_ = req;
        largeWindowHost_->requestCancel();
        return;
    }
    hasPendingLargeWindow_ = false;
    launchLargeFileWindowWorker(gen, req);
}

void TextCompareTaskRunner::launchLargeFileWindowWorker(quint64 gen,
                                                        const PendingLargeWindow& req)
{
    struct WindowPair {
        textwindow::TextWindowSlice left;
        textwindow::TextWindowSlice right;
    };
    auto box = std::make_shared<WindowPair>();
    QPointer<TextCompareTaskRunner> self(this);
    largeWindowHost_->start(
        [req, box](const std::atomic_bool& canceled,
                   const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome outcome;
            if (canceled.load(std::memory_order_acquire)) {
                outcome.canceled = true;
                return outcome;
            }
            box->left = textwindow::readWindowAroundOffset(
                req.leftPath, req.offsetA, req.lineHintA, 40, 40, 256ull * 1024ull, req.leftEnc);
            if (canceled.load(std::memory_order_acquire)) {
                outcome.canceled = true;
                return outcome;
            }
            box->right = textwindow::readWindowAroundOffset(
                req.rightPath, req.offsetB, req.lineHintB, 40, 40, 256ull * 1024ull, req.rightEnc);
            outcome.ok = box->left.ok || box->right.ok;
            return outcome;
        },
        [self, gen, highlightRow = req.highlightRow, box](const comparetask::AsyncTaskOutcome& outcome) {
            if (!self) return;
            if (self->hasPendingLargeWindow_) {
                const PendingLargeWindow next = self->pendingLargeWindow_;
                self->hasPendingLargeWindow_ = false;
                self->launchLargeFileWindowWorker(self->largeWindowGen_, next);
                return;
            }
            if (gen != self->largeWindowGen_ || outcome.canceled || !outcome.ok) {
                return;
            }
            emit self->largeWindowLoaded(box->left, box->right, highlightRow);
        });
}

QString TextCompareTaskRunner::applyLargeWindowSlices(
    const textwindow::TextWindowSlice& leftSlice,
    const textwindow::TextWindowSlice& rightSlice,
    int highlightRow,
    TextPreviewEdit* leftPreview,
    TextPreviewEdit* rightPreview,
    DiffOverviewWidget* overview)
{
    int tA = -1, tB = -1;
    if (leftSlice.ok) {
        leftPreview->setPlainText(leftSlice.lines.join(QLatin1Char('\n')));
        leftPreview->setSourceLines(leftSlice.lineNumbers);
        leftPreview->setLineEndings(leftSlice.lineEndings, textwindow::LineEndingNone);
        tA = highlightRow >= 0 ? leftSlice.targetLineIndex : -1;
    } else {
        leftPreview->clear();
        leftPreview->setSourceLines({});
    }
    if (rightSlice.ok) {
        rightPreview->setPlainText(rightSlice.lines.join(QLatin1Char('\n')));
        rightPreview->setSourceLines(rightSlice.lineNumbers);
        rightPreview->setLineEndings(rightSlice.lineEndings, textwindow::LineEndingNone);
        tB = highlightRow >= 0 ? rightSlice.targetLineIndex : -1;
    } else {
        rightPreview->clear();
        rightPreview->setSourceLines({});
    }
    setLargeWindowTargetBlocks(tA, tB);
    if (leftSlice.ok && leftSlice.targetLineIndex >= 0
        && leftSlice.targetLineIndex < leftPreview->document()->blockCount()) {
        leftPreview->setTextCursor(QTextCursor(leftPreview->document()->findBlockByNumber(leftSlice.targetLineIndex)));
        leftPreview->centerCursor();
    }
    if (rightSlice.ok && rightSlice.targetLineIndex >= 0
        && rightSlice.targetLineIndex < rightPreview->document()->blockCount()) {
        rightPreview->setTextCursor(QTextCursor(rightPreview->document()->findBlockByNumber(rightSlice.targetLineIndex)));
        rightPreview->centerCursor();
    }
    quint64 ws = 0, wl = 1;
    if (leftSlice.ok && rightSlice.ok) {
        ws = (std::min)(leftSlice.windowStartOffset, rightSlice.windowStartOffset);
        wl = (std::max)(
            leftSlice.windowEndOffset > leftSlice.windowStartOffset ? leftSlice.windowEndOffset - leftSlice.windowStartOffset : quint64(1),
            rightSlice.windowEndOffset > rightSlice.windowStartOffset ? rightSlice.windowEndOffset - rightSlice.windowStartOffset : quint64(1));
    } else if (leftSlice.ok) {
        ws = leftSlice.windowStartOffset;
        wl = (std::max)(quint64(1), leftSlice.windowEndOffset - leftSlice.windowStartOffset);
    } else if (rightSlice.ok) {
        ws = rightSlice.windowStartOffset;
        wl = (std::max)(quint64(1), rightSlice.windowEndOffset - rightSlice.windowStartOffset);
    }
    if (overview) overview->setViewport(ws, wl);
    const quint64 lF = leftSlice.lineNumbers.isEmpty() ? 0 : leftSlice.lineNumbers.first();
    const quint64 lL = leftSlice.lineNumbers.isEmpty() ? 0 : leftSlice.lineNumbers.last();
    const quint64 rF = rightSlice.lineNumbers.isEmpty() ? 0 : rightSlice.lineNumbers.first();
    const quint64 rL = rightSlice.lineNumbers.isEmpty() ? 0 : rightSlice.lineNumbers.last();
    return QString::fromUtf8("大文件分窗只读预览：左第 %1–%2 行 · 右第 %3–%4 行（可在左侧概览条点击跳转）")
        .arg(lF).arg(lL).arg(rF).arg(rL);
}
