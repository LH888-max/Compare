#include "taskframework.h"
#include "filecomparer.h"
#include "foldercomparer.h"
#include "htmltableparser.h"
#include "textcomparer.h"
#include "xlsx_table_adapter.h"

#include <QTemporaryDir>

#include <QDataStream>
#include <QFileInfo>
#include <QThread>

#include <algorithm>
#include <limits>
#include <utility>

namespace comparetask {

namespace {

constexpr quint64 kSparseIndexStride = 64;

} // namespace

void TaskCancellation::requestCancel() { cancelRequested_.store(true); }
void TaskCancellation::requestPause() { pauseRequested_.store(true); }
void TaskCancellation::resume() { pauseRequested_.store(false); }
bool TaskCancellation::isCancelRequested() const { return cancelRequested_.load(); }
bool TaskCancellation::isPauseRequested() const { return pauseRequested_.load(); }

bool TaskCancellation::waitIfPaused()
{
    while (pauseRequested_.load()) {
        if (cancelRequested_.load()) {
            return false;
        }
        QThread::msleep(1);
    }
    return !cancelRequested_.load();
}

TaskMemoryBudget::TaskMemoryBudget(quint64 limitBytes) : limitBytes_(limitBytes) {}
quint64 TaskMemoryBudget::limitBytes() const { return limitBytes_; }
quint64 TaskMemoryBudget::usedBytes() const { return usedBytes_.load(); }
quint64 TaskMemoryBudget::peakBytes() const { return peakBytes_.load(); }

bool TaskMemoryBudget::reserve(quint64 bytes)
{
    quint64 current = usedBytes_.load();
    for (;;) {
        if (limitBytes_ != 0 && bytes > limitBytes_ - std::min(current, limitBytes_)) {
            return false;
        }
        if (usedBytes_.compare_exchange_weak(current, current + bytes)) {
            quint64 peak = peakBytes_.load();
            while (peak < current + bytes && !peakBytes_.compare_exchange_weak(peak, current + bytes)) {}
            return true;
        }
    }
}

void TaskMemoryBudget::release(quint64 bytes)
{
    quint64 current = usedBytes_.load();
    while (current != 0 && !usedBytes_.compare_exchange_weak(current, bytes >= current ? 0 : current - bytes)) {}
}

QVector<TaskResultChunk> TaskView::chunksInRange(const TaskResultSink &sink,
                                                            quint64 offset,
                                                            quint64 length) const
{
    const quint64 end = (length > std::numeric_limits<quint64>::max() - offset)
        ? std::numeric_limits<quint64>::max() : offset + length;
    QVector<TaskResultChunk> result;
    for (const TaskResultChunk &chunk : sink.chunks()) {
        const quint64 chunkEnd = (static_cast<quint64>(chunk.payload.size()) >
                                  std::numeric_limits<quint64>::max() - chunk.offset)
            ? std::numeric_limits<quint64>::max()
            : chunk.offset + static_cast<quint64>(chunk.payload.size());
        if (chunk.offset < end && chunkEnd > offset) result.push_back(chunk);
    }
    return result;
}

QByteArray TaskView::dataInRange(const TaskResultSink &sink,
                                            quint64 offset,
                                            quint64 length) const
{
    return sink.readRange(offset, length);
}

MemorySink::MemorySink(TaskMemoryBudget *budget) : budget_(budget) {}
MemorySink::~MemorySink()
{
    if (budget_ && bytes_ != 0) {
        budget_->release(bytes_);
    }
}

bool MemorySink::append(quint64 offset, const QByteArray &payload)
{
    if (finalized_) {
        error_ = QStringLiteral("结果已完成，不能继续写入");
        return false;
    }
    const quint64 amount = static_cast<quint64>(payload.size());
    if (budget_ && !budget_->reserve(amount)) {
        error_ = QStringLiteral("结果超出内存预算");
        return false;
    }
    entries_.push_back({offset, payload});
    bytes_ += amount;
    return true;
}

QByteArray MemorySink::readAll() const
{
    QByteArray result;
    result.reserve(static_cast<int>(std::min<quint64>(bytes_, static_cast<quint64>(std::numeric_limits<int>::max()))));
    for (const Entry &entry : entries_) {
        result.append(entry.payload);
    }
    return result;
}

QVector<TaskResultChunk> MemorySink::chunks() const
{
    QVector<TaskResultChunk> result;
    result.reserve(entries_.size());
    for (const Entry &entry : entries_) {
        result.push_back({entry.offset, entry.payload});
    }
    return result;
}

QByteArray MemorySink::readRange(quint64 offset, quint64 length) const
{
    const quint64 end = (length > std::numeric_limits<quint64>::max() - offset)
        ? std::numeric_limits<quint64>::max() : offset + length;
    QByteArray result;
    for (const Entry &entry : entries_) {
        const quint64 entryEnd = (static_cast<quint64>(entry.payload.size()) >
                                   std::numeric_limits<quint64>::max() - entry.offset)
            ? std::numeric_limits<quint64>::max()
            : entry.offset + static_cast<quint64>(entry.payload.size());
        if (entry.offset < end && entryEnd > offset) result.append(entry.payload);
    }
    return result;
}

quint64 MemorySink::sizeBytes() const { return bytes_; }
bool MemorySink::finalize() { finalized_ = true; return true; }
bool MemorySink::isFinalized() const { return finalized_; }
QString MemorySink::errorString() const { return error_; }

FileSink::FileSink(const QString &path) : path_(path)
{
    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly)) return;
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    while (!stream.atEnd()) {
        quint64 offset = 0;
        quint64 length = 0;
        stream >> offset >> length;
        if (stream.status() != QDataStream::Ok || length > static_cast<quint64>(std::numeric_limits<int>::max())) {
            bytes_ = 0;
            return;
        }
        if ((chunkCount_ % kSparseIndexStride) == 0) {
            sparseIndex_.push_back({offset, file.pos()});
        }
        if (!file.seek(file.pos() + static_cast<qint64>(length))) {
            bytes_ = 0;
            return;
        }
        bytes_ += length;
        ++chunkCount_;
    }
}

bool FileSink::append(quint64 offset, const QByteArray &payload)
{
    if (finalized_) {
        error_ = QStringLiteral("结果已完成，不能继续写入");
        return false;
    }
    QFile file(path_);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append)) {
        error_ = QStringLiteral("无法写入结果分片：%1").arg(file.errorString());
        return false;
    }
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    const qint64 recordStart = file.size();
    stream << offset << static_cast<quint64>(payload.size());
    const qint64 payloadFileOffset = recordStart + static_cast<qint64>(sizeof(quint64) * 2);
    if (stream.writeRawData(payload.constData(), payload.size()) != payload.size()) {
        error_ = QStringLiteral("结果分片写入不完整");
        return false;
    }
    if ((chunkCount_ % kSparseIndexStride) == 0) {
        sparseIndex_.push_back({offset, payloadFileOffset});
    }
    ++chunkCount_;
    bytes_ += static_cast<quint64>(payload.size());
    return true;
}

QByteArray FileSink::readAll() const
{
    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    QByteArray result;
    while (!stream.atEnd()) {
        quint64 offset = 0;
        quint64 length = 0;
        stream >> offset >> length;
        Q_UNUSED(offset);
        if (stream.status() != QDataStream::Ok || length > static_cast<quint64>(std::numeric_limits<int>::max())) {
            break;
        }
        QByteArray payload(static_cast<int>(length), Qt::Uninitialized);
        if (stream.readRawData(payload.data(), payload.size()) != payload.size()) {
            break;
        }
        result.append(payload);
    }
    return result;
}

QVector<TaskResultChunk> FileSink::chunks() const
{
    QVector<TaskResultChunk> result;
    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly)) return result;
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    while (!stream.atEnd()) {
        quint64 offset = 0;
        quint64 length = 0;
        stream >> offset >> length;
        if (stream.status() != QDataStream::Ok || length > static_cast<quint64>(std::numeric_limits<int>::max())) break;
        QByteArray payload(static_cast<int>(length), Qt::Uninitialized);
        if (stream.readRawData(payload.data(), payload.size()) != payload.size()) break;
        result.push_back({offset, payload});
    }
    return result;
}

QByteArray FileSink::readRange(quint64 offset, quint64 length) const
{
    const quint64 end = (length > std::numeric_limits<quint64>::max() - offset)
        ? std::numeric_limits<quint64>::max() : offset + length;
    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly)) return {};
    if (length == 0) return {};
    qint64 start = 0;
    for (const SparseIndexEntry &entry : sparseIndex_) {
        if (entry.offset > offset) break;
        start = entry.payloadFileOffset - static_cast<qint64>(sizeof(quint64) * 2);
    }
    if (!file.seek(start)) return {};
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    QByteArray result;
    while (!stream.atEnd()) {
        quint64 chunkOffset = 0;
        quint64 chunkLength = 0;
        stream >> chunkOffset >> chunkLength;
        if (stream.status() != QDataStream::Ok || chunkLength > static_cast<quint64>(std::numeric_limits<int>::max())) {
            break;
        }
        if (chunkOffset >= end) break;
        const quint64 chunkEnd = (chunkLength > std::numeric_limits<quint64>::max() - chunkOffset)
            ? std::numeric_limits<quint64>::max()
            : chunkOffset + chunkLength;
        const bool visible = chunkOffset < end && chunkEnd > offset;
        if (visible) {
            QByteArray payload(static_cast<int>(chunkLength), Qt::Uninitialized);
            if (stream.readRawData(payload.data(), payload.size()) != payload.size()) break;
            result.append(payload);
        } else if (!file.seek(file.pos() + static_cast<qint64>(chunkLength))) {
            break;
        }
    }
    return result;
}

quint64 FileSink::sizeBytes() const { return bytes_; }
bool FileSink::finalize() { finalized_ = true; return true; }
bool FileSink::isFinalized() const { return finalized_; }
bool FileSink::validate() const
{
    QFile file(path_);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) {
        error_ = QStringLiteral("无法读取结果分片：%1").arg(file.errorString());
        return false;
    }
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    while (!stream.atEnd()) {
        const qint64 headerStart = file.pos();
        quint64 offset = 0;
        quint64 length = 0;
        stream >> offset >> length;
        Q_UNUSED(offset);
        if (stream.status() != QDataStream::Ok || file.pos() < headerStart ||
            length > static_cast<quint64>(std::numeric_limits<int>::max()) ||
            length > static_cast<quint64>(file.size() - file.pos())) {
            error_ = QStringLiteral("结果分片损坏或被截断");
            return false;
        }
        if (!file.seek(file.pos() + static_cast<qint64>(length))) {
            error_ = QStringLiteral("结果分片损坏或被截断");
            return false;
        }
    }
    if (file.pos() != file.size()) {
        error_ = QStringLiteral("结果分片尾部不完整");
        return false;
    }
    return true;
}
QString FileSink::errorString() const { return error_; }
QString FileSink::path() const { return path_; }

TaskContext::TaskContext(TaskCancellation &cancellation,
                         TaskMemoryBudget &memory,
                         TaskResultSink &sink,
                         std::function<void(const TaskProgress &)> progressCallback)
    : cancellation_(cancellation), memory_(memory), sink_(sink), progressCallback_(std::move(progressCallback))
{
    timer_.start();
}

TaskCancellation &TaskContext::cancellation() { return cancellation_; }
TaskMemoryBudget &TaskContext::memory() { return memory_; }
TaskResultSink &TaskContext::sink() { return sink_; }

bool TaskContext::reportProgress(QString phase, quint64 current, quint64 total)
{
    if (total < progress_.total) {
        total = progress_.total;
    }
    current = std::max(progress_.current, current);
    if (total != 0) {
        current = std::min(current, total);
    }
    progress_.phase = std::move(phase);
    progress_.current = current;
    progress_.total = total;
    progress_.elapsedMs = timer_.elapsed();
    progress_.rate = progress_.elapsedMs > 0
        ? (static_cast<double>(current) * 1000.0 / static_cast<double>(progress_.elapsedMs))
        : 0.0;
    if (progressCallback_) {
        progressCallback_(progress_);
    }
    return !cancellation_.isCancelRequested();
}

bool TaskContext::waitIfPaused() { return cancellation_.waitIfPaused(); }
const TaskProgress &TaskContext::progress() const { return progress_; }

CompareTaskController::CompareTaskController(QObject *parent)
    : QObject(parent), memory_(std::make_unique<TaskMemoryBudget>(memoryLimit_)), sink_(std::make_unique<MemorySink>(memory_.get()))
{
    qRegisterMetaType<TaskState>();
    qRegisterMetaType<TaskProgress>();
    qRegisterMetaType<TaskSummary>();
}

TaskSummary CompareTaskController::execute(const TaskWork &work,
                                           TaskCancellation &cancellation,
                                           TaskMemoryBudget &memory,
                                           TaskResultSink &sink,
                                           std::function<void(const TaskProgress &)> progressCallback)
{
    TaskSummary summary;
    TaskContext context(cancellation, memory, sink, std::move(progressCallback));
    bool ok = false;
    try {
        ok = work ? work(context) : false;
    } catch (const std::exception &exception) {
        summary.error = QString::fromLocal8Bit(exception.what());
    }
    summary.progress = context.progress();
    summary.resultBytes = sink.sizeBytes();
    if (cancellation.isCancelRequested()) {
        summary.state = TaskState::Canceled;
    } else if (!ok) {
        summary.error = summary.error.isEmpty() ? sink.errorString() : summary.error;
        if (summary.error.isEmpty()) summary.error = QStringLiteral("任务失败");
        summary.state = TaskState::Failed;
    } else if (!sink.finalize()) {
        summary.error = sink.errorString();
        summary.state = TaskState::Failed;
    } else {
        summary.state = TaskState::Completed;
    }
    return summary;
}

void CompareTaskController::setState(TaskState state)
{
    if (state_ == state) return;
    state_ = state;
    summary_.state = state;
    emit stateChanged(state_);
}

TaskSummary CompareTaskController::run(const TaskWork &work)
{
    summary_ = {};
    setState(TaskState::Queued);
    setState(TaskState::Running);
    TaskContext context(cancellation_, *memory_, *sink_, [this](const TaskProgress &progress) {
        summary_.progress = progress;
        emit progressChanged(progress);
    });
    bool ok = false;
    try {
        ok = work ? work(context) : false;
    } catch (const std::exception &exception) {
        summary_.error = QString::fromLocal8Bit(exception.what());
    }
    summary_.progress = context.progress();
    summary_.resultBytes = sink_->sizeBytes();
    if (cancellation_.isCancelRequested()) {
        setState(TaskState::Canceled);
    } else if (!ok) {
        if (summary_.error.isEmpty()) summary_.error = sink_->errorString();
        if (summary_.error.isEmpty()) summary_.error = QStringLiteral("任务失败");
        setState(TaskState::Failed);
        emit failed(summary_.error);
    } else if (!sink_->finalize()) {
        summary_.error = sink_->errorString();
        setState(TaskState::Failed);
        emit failed(summary_.error);
    } else {
        if (summary_.resultBytes != 0) {
            emit resultChunkReady(0, summary_.resultBytes);
        }
        setState(TaskState::Completed);
        emit completed(summary_);
    }
    return summary_;
}

void CompareTaskController::requestCancel()
{
    cancellation_.requestCancel();
    if (state_ == TaskState::Running || state_ == TaskState::Paused) setState(TaskState::CancelRequested);
}
void CompareTaskController::requestPause()
{
    if (state_ == TaskState::Running) {
        cancellation_.requestPause();
        setState(TaskState::Pausing);
    }
}
void CompareTaskController::resume()
{
    cancellation_.resume();
    if (state_ == TaskState::Pausing || state_ == TaskState::Paused) setState(TaskState::Running);
}
bool CompareTaskController::setMemoryLimit(quint64 limitBytes)
{
    if (state_ != TaskState::Created || limitBytes == 0) return false;
    memoryLimit_ = limitBytes;
    memory_ = std::make_unique<TaskMemoryBudget>(memoryLimit_);
    sink_ = std::make_unique<MemorySink>(memory_.get());
    return true;
}
bool CompareTaskController::setResultSink(std::unique_ptr<TaskResultSink> sink)
{
    if (state_ != TaskState::Created || !sink) return false;
    sink_ = std::move(sink);
    return true;
}
TaskState CompareTaskController::state() const { return state_; }
const TaskSummary &CompareTaskController::summary() const { return summary_; }
TaskCancellation &CompareTaskController::cancellation() { return cancellation_; }

TaskScheduler::TaskScheduler(int maxConcurrent) : maxConcurrent_(std::max(1, maxConcurrent)) {}
bool TaskScheduler::enqueue(const TaskWork &work)
{
    if (!work) return false;
    queue_.push_back(work);
    return true;
}
QVector<TaskSummary> TaskScheduler::runAll()
{
    QVector<TaskSummary> summaries;
    while (!queue_.isEmpty()) {
        const TaskWork work = queue_.takeFirst();
        CompareTaskController controller;
        summaries.push_back(controller.run(work));
    }
    return summaries;
}
int TaskScheduler::maxConcurrent() const { return maxConcurrent_; }
int TaskScheduler::queuedCount() const { return queue_.size(); }

namespace {
bool openFiles(const QString &left, const QString &right, QString *error)
{
    const QFileInfo a(left), b(right);
    if (!a.exists() || !b.exists() || !a.isFile() || !b.isFile()) {
        if (error) *error = QStringLiteral("左右输入必须是存在的普通文件");
        return false;
    }
    return true;
}

} // namespace

CompareAdapter::Kind BinaryCompareAdapter::kind() const { return Kind::Binary; }
bool BinaryCompareAdapter::open(const QString &left, const QString &right, QString *error)
{
    if (!openFiles(left, right, error)) return false;
    left_ = left; right_ = right; return true;
}
bool BinaryCompareAdapter::run(TaskContext &context)
{
    if (left_.isEmpty()) return false;
    bool sinkFailed = false;
    const bincompare::CompareResult result = bincompare::compareFiles(
        left_.toUtf8().constData(), right_.toUtf8().constData(), bincompare::CompareOptions(),
        [&context]() { return !context.waitIfPaused(); },
        [&context](const bincompare::CompareProgress &progress) {
            context.reportProgress(QStringLiteral("比较"), progress.bytesCompared, progress.totalBytes);
        });
    for (const bincompare::DifferenceRange &difference : result.differences) {
        if (!context.sink().append(difference.offsetA,
                                   QByteArray::number(difference.offsetA) + ':' + QByteArray::number(difference.length))) {
            sinkFailed = true;
            break;
        }
    }
    if (!result.ok && !result.canceled) return false;
    if (result.canceled || sinkFailed) return false;
    return context.reportProgress(QStringLiteral("完成"), result.bytesCompared, result.totalBytes);
}

CompareAdapter::Kind TextCompareAdapter::kind() const { return Kind::Text; }
bool TextCompareAdapter::open(const QString &left, const QString &right, QString *error)
{
    if (!openFiles(left, right, error)) return false;
    left_ = left; right_ = right; return true;
}
bool TextCompareAdapter::run(TaskContext &context)
{
    if (left_.isEmpty()) return false;
    result_ = textcompare::compareTextFiles(
        left_, right_, options_,
        [&context]() { return !context.waitIfPaused(); },
        [this, &context](const textcompare::TextProgress &progress) {
            context.reportProgress(QStringLiteral("比较"),
                                   std::max(progress.bytesReadA, progress.bytesReadB),
                                   std::max(progress.sizeA, progress.sizeB));
            if (progressCallback_) {
                progressCallback_(progress);
            }
        });
    if (!result_.ok && !result_.canceled) return false;
    if (result_.canceled) return false;
    return context.reportProgress(QStringLiteral("完成"),
                                  std::max(result_.progress.bytesReadA, result_.progress.bytesReadB),
                                  std::max(result_.progress.sizeA, result_.progress.sizeB));
}

void TextCompareAdapter::setOptions(const textcompare::TextCompareOptions &options)
{
    options_ = options;
}

void TextCompareAdapter::setProgressCallback(
    std::function<void(const textcompare::TextProgress &)> callback)
{
    progressCallback_ = std::move(callback);
}

const textcompare::TextCompareResult &TextCompareAdapter::result() const
{
    return result_;
}

CompareAdapter::Kind FolderCompareAdapter::kind() const { return Kind::Folder; }
bool FolderCompareAdapter::open(const QString &left, const QString &right, QString *error)
{
    const QFileInfo a(left), b(right);
    if (!a.exists() || !b.exists() || !a.isDir() || !b.isDir()) {
        if (error) *error = QStringLiteral("左右输入必须是存在的普通文件夹");
        return false;
    }
    left_ = left; right_ = right; return true;
}
foldercompare::FolderCompareResult FolderCompareAdapter::compare(
    TaskContext &context, const foldercompare::FolderCompareOptions &options,
    foldercompare::ProgressCallback progress) const
{
    QElapsedTimer timer;
    bool enumerating = true;
    return foldercompare::compareFolders(left_, right_, options,
        [&context]() { return !context.waitIfPaused(); },
        [&](const foldercompare::FolderProgress &value) {
            if (timer.isValid() && enumerating == value.enumerating && timer.elapsed() < 50)
                return;
            timer.start();
            enumerating = value.enumerating;
            context.reportProgress(QStringLiteral("扫描文件夹"), value.filesProcessed, value.filesTotal);
            if (progress) progress(value);
        });
}

bool FolderCompareAdapter::run(TaskContext &context)
{
    if (left_.isEmpty()) return false;
    bool sinkFailed = false;
    const auto result = compare(context, {});
    for (const foldercompare::FolderEntry &entry : result.entries) {
        if (entry.status != foldercompare::Equal &&
            !context.sink().append(0, entry.relativePath.toUtf8())) {
            sinkFailed = true;
            break;
        }
    }
    if (!result.ok && !result.canceled) return false;
    if (result.canceled || sinkFailed) return false;
    return context.reportProgress(QStringLiteral("完成"), result.progress.filesProcessed, result.progress.filesTotal);
}

CompareAdapter::Kind TableCompareAdapter::kind() const { return Kind::Table; }

bool TableCompareAdapter::open(const QString &left, const QString &right, QString *error)
{
    const QFileInfo a(left), b(right);
    if (!a.exists() || !b.exists() || !a.isFile() || !b.isFile()) {
        if (error) *error = QStringLiteral("左右输入必须是存在的普通表格文件");
        return false;
    }
    left_ = left;
    right_ = right;
    return true;
}

tablecompare::TableCompareResult TableCompareAdapter::compare(
    TaskContext &context, const tablecompare::TableCompareOptions &inputOptions,
    tablecompare::ProgressCallback progress) const
{
    tablecompare::TableCompareResult result;
    if (!context.waitIfPaused()) {
        result.canceled = true;
        return result;
    }
    QString leftPath = left_;
    QString rightPath = right_;
    tablecompare::TableCompareOptions options = inputOptions;
    const bool leftHtml = htmltable::isHtmlPath(leftPath);
    const bool rightHtml = htmltable::isHtmlPath(rightPath);
    const bool leftXlsx = xlsxcompare::isXlsxPath(leftPath);
    const bool rightXlsx = xlsxcompare::isXlsxPath(rightPath);
    const char rawLeftDelim = options.delimiter;
    const char rawRightDelim = options.delimiterB != 0 ? options.delimiterB : options.delimiter;
    char leftDelim = rawLeftDelim;
    char rightDelim = rawRightDelim;

    QTemporaryDir tempDir;
    if ((leftXlsx || rightXlsx || leftHtml || rightHtml) && !tempDir.isValid()) {
        result.error = QStringLiteral("无法创建表格转换临时目录。");
        return result;
    }

    xlsxcompare::ReadOptions xlsxOpts;
    xlsxOpts.mergeMode = options.mergeMode == 1
        ? xlsxcompare::MergeMode::TopLeft : xlsxcompare::MergeMode::ExpandFill;
    xlsxOpts.formulaMode = options.formulaMode == 1
        ? xlsxcompare::FormulaMode::FormulaText : xlsxcompare::FormulaMode::CachedValue;
    const xlsxcompare::CancelCallback shouldCancel = [&context]() { return !context.waitIfPaused(); };

    QString leftSheet = !options.leftSheetName.isEmpty()
        ? options.leftSheetName : options.xlsxSheetName;
    QString rightSheet = !options.rightSheetName.isEmpty()
        ? options.rightSheetName : options.xlsxSheetName;
    QString error;
    if (leftXlsx && rightXlsx) {
        if (!xlsxcompare::chooseSheetPair(left_, right_, leftSheet, rightSheet,
                                          &leftSheet, &rightSheet, &error)) {
            result.error = error;
            return result;
        }
    } else if (leftXlsx) {
        leftSheet = xlsxcompare::chooseSingleSheet(left_, leftSheet, &error);
        if (leftSheet.isEmpty()) {
            result.error = error;
            return result;
        }
    } else if (rightXlsx) {
        rightSheet = xlsxcompare::chooseSingleSheet(right_, rightSheet, &error);
        if (rightSheet.isEmpty()) {
            result.error = error;
            return result;
        }
    }

    if (leftXlsx) {
        leftPath = tempDir.filePath(QStringLiteral("left.tsv"));
        if (!xlsxcompare::convertSheetToTsv(left_, leftSheet, leftPath,
                                            &error, shouldCancel, xlsxOpts)) {
            if (context.cancellation().isCancelRequested()) result.canceled = true;
            else result.error = error;
            return result;
        }
        leftDelim = '\t';
        options.leftSheetName = leftSheet;
    } else if (leftHtml) {
        leftPath = tempDir.filePath(QStringLiteral("left.tsv"));
        htmltable::ParseOptions htmlOpts;
        htmlOpts.tableIndex = options.leftHtmlTable;
        htmlOpts.expandMerged = options.mergeMode != 1;
        if (!htmltable::convertToTabSeparated(left_, leftPath, options.hasHeader, &error, htmlOpts)) {
            result.error = error;
            return result;
        }
        leftDelim = '\t';
    }

    if (!context.waitIfPaused()) {
        result.canceled = true;
        return result;
    }

    if (rightXlsx) {
        rightPath = tempDir.filePath(QStringLiteral("right.tsv"));
        if (!xlsxcompare::convertSheetToTsv(right_, rightSheet, rightPath,
                                            &error, shouldCancel, xlsxOpts)) {
            if (context.cancellation().isCancelRequested()) result.canceled = true;
            else result.error = error;
            return result;
        }
        rightDelim = '\t';
        options.rightSheetName = rightSheet;
    } else if (rightHtml) {
        rightPath = tempDir.filePath(QStringLiteral("right.tsv"));
        htmltable::ParseOptions htmlOpts;
        htmlOpts.tableIndex = options.rightHtmlTable;
        htmlOpts.expandMerged = options.mergeMode != 1;
        if (!htmltable::convertToTabSeparated(right_, rightPath, options.hasHeader, &error, htmlOpts)) {
            result.error = error;
            return result;
        }
        rightDelim = '\t';
    }

    options.delimiter = leftDelim;
    options.delimiterB = rightDelim;
    if (leftXlsx && rightXlsx && leftSheet == rightSheet) {
        options.xlsxSheetName = leftSheet;
    }
    QElapsedTimer timer;
    int lastPhase = -1;
    return tablecompare::compareTables(
        leftPath, rightPath, options,
        [&context]() { return !context.waitIfPaused(); },
        [&](const tablecompare::TableProgress &value) {
            const int phase = static_cast<int>(value.phase);
            if (timer.isValid() && lastPhase == phase && timer.elapsed() < 50) return;
            timer.start();
            lastPhase = phase;
            context.reportProgress(QStringLiteral("比较表格"),
                value.bytesReadA + value.bytesReadB, value.sizeA + value.sizeB);
            if (progress) progress(value);
        });
}

bool TableCompareAdapter::run(TaskContext &context)
{
    if (left_.isEmpty()) return false;
    bool sinkFailed = false;
    const auto result = compare(context, {});
    for (const tablecompare::TableDifference &diff : result.differences) {
        if (!context.sink().append(diff.offsetA, diff.key.toUtf8())) {
            sinkFailed = true;
            break;
        }
    }
    if (!result.ok || result.canceled || sinkFailed) return false;
    return context.reportProgress(QStringLiteral("完成"),
        result.progress.bytesReadA + result.progress.bytesReadB,
        result.progress.sizeA + result.progress.sizeB);
}

} // namespace comparetask
