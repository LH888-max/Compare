#include "textcomparetaskrunner.h"
#include "diffoverviewwidget.h"
#include "textpreviewedit.h"
#include "i18n.h"

#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QTextBlock>
#include <QTextCursor>
#include <QUuid>
#include <algorithm>
#include <atomic>
#include <memory>

namespace {

bool loadPreviewSideOffThread(const QString& path,
                              const QString& overrideEnc,
                              textedit::TextDocumentSnapshot* snap,
                              bool* readOnlyFallbackOut)
{
    QString err;
    if (textcompare::isDocumentTextPath(path)) {
        if (!textcompare::extractDocumentText(path, &snap->text, &err)) return false;
        snap->path = path;
        snap->encoding = textcodec::Encoding::Utf8;
        snap->lineEnding = QByteArray("\n");
        if (readOnlyFallbackOut) *readOnlyFallbackOut = true;
        return true;
    }
    if (textedit::loadTextDocument(path, textsessioncodec::kMaximumPreviewBytes, snap, &err, overrideEnc)) {
        return true;
    }
    if (overrideEnc.trimmed().isEmpty()
        && textedit::loadTextDocument(path, textsessioncodec::kMaximumPreviewBytes, snap, &err,
                                      QStringLiteral("windows-1252"))) {
        return true;
    }
    return false;
}

void preparePreviewPayloadOffThread(const QString& leftPath,
                                    const QString& rightPath,
                                    const textcompare::TextCompareOptions& options,
                                    const QString& leftEnc,
                                    const QString& rightEnc,
                                    const textcompare::TextCompareResult& cmp,
                                    const std::atomic_bool& canceled,
                                    TextCompareTaskRunner::PreparedPreview* out)
{
    if (!out || !cmp.ok || cmp.canceled || canceled.load(std::memory_order_acquire)) return;
    const QFileInfo li(leftPath), ri(rightPath);
    if (!li.exists() || !ri.exists() || li.size() < 0 || ri.size() < 0
        || static_cast<quint64>(li.size()) + static_cast<quint64>(ri.size())
            > textsessioncodec::kMaximumPreviewBytes) {
        return;
    }
    bool roFallback = false;
    if (!loadPreviewSideOffThread(leftPath, leftEnc, &out->leftSnap, &roFallback)
        || canceled.load(std::memory_order_acquire)
        || !loadPreviewSideOffThread(rightPath, rightEnc, &out->rightSnap, &roFallback)
        || canceled.load(std::memory_order_acquire)) {
        return;
    }

    QString procLeft = out->leftSnap.text;
    QString procRight = out->rightSnap.text;
    if (options.structuredFormat != textcompare::StructuredFormat::None) {
        textcompare::StructuredFormat effFmt = options.structuredFormat;
        if (effFmt == textcompare::StructuredFormat::Auto) {
            effFmt = textcompare::detectStructuredFormat(leftPath);
            if (effFmt == textcompare::StructuredFormat::None) {
                effFmt = textcompare::detectStructuredFormat(rightPath);
            }
        }
        if (effFmt != textcompare::StructuredFormat::None) {
            bool anyFmt = false;
            QString formatted;
            if (textcompare::preprocessStructuredText(procLeft, effFmt, &formatted)) {
                procLeft = formatted;
                out->normalizedLeft = formatted;
                anyFmt = true;
            }
            if (textcompare::preprocessStructuredText(procRight, effFmt, &formatted)) {
                procRight = formatted;
                out->normalizedRight = formatted;
                anyFmt = true;
            }
            if (anyFmt) out->activeFormat = effFmt;
        }
    }
    if (canceled.load(std::memory_order_acquire)) return;

    bool lT = false, rT = false;
    out->displayLeft = textsessioncodec::truncateLongLinesForPreview(procLeft, &lT);
    out->displayRight = textsessioncodec::truncateLongLinesForPreview(procRight, &rT);
    if (lT || rT) roFallback = true;
    out->readOnlyFallback = roFallback;

    const bool canAutoLive = !cmp.maxDifferencesReached
        && static_cast<quint64>(li.size()) + static_cast<quint64>(ri.size()) <= 8ull * 1024ull * 1024ull
        && !roFallback
        && out->activeFormat == textcompare::StructuredFormat::None;
    const bool disableAligned = cmp.maxDifferencesReached
        || options.alignMode == textcompare::AlignMode::Unsorted;
    if (!canAutoLive && !disableAligned && !canceled.load(std::memory_order_acquire)) {
        const auto& differences = cmp.differences;
        QVector<textcompare::TextDifference> uniq;
        QVector<int> origToUniq(differences.size(), -1);
        quint64 mA = 0, mB = 0;
        for (int i = 0; i < differences.size(); ++i) {
            const auto& d = differences.at(i);
            if (!uniq.isEmpty() && ((d.lineA != 0 && d.lineA <= mA) || (d.lineB != 0 && d.lineB <= mB))) {
                origToUniq[i] = uniq.size() - 1;
            } else {
                origToUniq[i] = uniq.size();
                uniq.append(d);
            }
            mA = qMax(mA, d.lineA);
            mB = qMax(mB, d.lineB);
        }
        out->aligned = textsessioncodec::alignTextPreview(out->displayLeft, out->displayRight, uniq);
        if (out->aligned.valid) {
            out->diffBlockA.fill(-1, differences.size());
            out->diffBlockB.fill(-1, differences.size());
            for (int i = 0; i < differences.size(); ++i) {
                out->diffBlockA[i] = out->aligned.differenceBlocksA.value(origToUniq.at(i), -1);
                out->diffBlockB[i] = out->aligned.differenceBlocksB.value(origToUniq.at(i), -1);
            }
            out->hasAligned = true;
        }
    }
    out->valid = !canceled.load(std::memory_order_acquire);
}

} // namespace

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
                                         const textcompare::TextCompareOptions& options,
                                         const QString& leftEncodingOverride,
                                         const QString& rightEncodingOverride)
{
    if (isRunning()) return;
    cancelLargeFileWindow();
    largeWindowTargetBlockA_ = -1;
    largeWindowTargetBlockB_ = -1;
    lastPreparedPreview_.reset();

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
    auto previewBox = std::make_shared<PreparedPreview>();
    auto lastProgressTick = std::make_shared<std::atomic<qint64>>(-1);
    QPointer<TextCompareTaskRunner> self(this);

    compareTaskHost_->start(
        [self, request, leftEncodingOverride, rightEncodingOverride, resultBox, previewBox, lastProgressTick](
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
                [self, request, &canceled, lastProgressTick](const textcompare::TextProgress& progress) {
                    if (canceled.load(std::memory_order_acquire) || !self) return;
                    if (!comparetask::AsyncTaskHost::shouldEmitProgress(*lastProgressTick, false)) return;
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
            if (resultBox->comparison.ok && !resultBox->comparison.canceled
                && !canceled.load(std::memory_order_acquire)) {
                preparePreviewPayloadOffThread(
                    request.leftPath, request.rightPath, request.options,
                    leftEncodingOverride, rightEncodingOverride,
                    resultBox->comparison, canceled, previewBox.get());
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->comparison.ok;
            out.canceled = resultBox->comparison.canceled;
            out.error = resultBox->comparison.error;
            return out;
        },
        [self, request, resultBox, previewBox](const comparetask::AsyncTaskOutcome&) {
            if (!self) return;
            self->lastPreparedPreview_ = (previewBox && previewBox->valid) ? previewBox : nullptr;
            self->handleTaskState(request.taskId, request.sessionId, request.generation,
                                  resultBox->taskSummary.state);
            self->handleTaskResult(*resultBox);
            self->lastPreparedPreview_.reset();
            if (!self->taskResultHandled_
                && self->taskState_ == comparetask::TaskState::CancelRequested) {
                self->taskResultHandled_ = true;
                self->updateTaskState(comparetask::TaskState::Canceled);
                emit self->comparisonCanceled();
            }
            emit self->taskFinished();
        });
}

bool TextCompareTaskRunner::takePreparedPreview(PreparedPreview* out)
{
    if (!lastPreparedPreview_ || !lastPreparedPreview_->valid) return false;
    if (out) *out = std::move(*lastPreparedPreview_);
    lastPreparedPreview_.reset();
    return true;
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
        emit comparisonFailed(error.isEmpty() ? i18n::tr("任务失败") : error);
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
    return i18n::tr("大文件分窗只读预览：左第 %1–%2 行 · 右第 %3–%4 行（可在左侧概览条点击跳转）")
        .arg(lF).arg(lL).arg(rF).arg(rL);
}
