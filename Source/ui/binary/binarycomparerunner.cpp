#include "binarycomparerunner.h"
#include "asynctaskhost.h"
#include "atomicdocumentwriter.h"
#include "binarypatch.h"
#include "filereplacer.h"
#include "filesearcher.h"
#include "formatutils.h"

#include <QIODevice>
#include <QMetaObject>
#include <QPointer>
#include <QUuid>

#include <algorithm>
#include <atomic>

namespace {
inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}
constexpr int kMaxNavHistoryEntries = 128;
} // namespace

BinaryCompareRunner::BinaryCompareRunner(QObject* parent)
    : QObject(parent),
      compareTaskHost_(new comparetask::AsyncTaskHost(this)),
      searchTaskHost_(new comparetask::AsyncTaskHost(this)),
      replaceTaskHost_(new comparetask::AsyncTaskHost(this))
{
}

BinaryCompareRunner::~BinaryCompareRunner()
{
    cancelAndWait();
}

void BinaryCompareRunner::cancelAndWait()
{
    if (compareTaskHost_) compareTaskHost_->cancelAndWait();
    recompareTempDir_.reset();
    if (searchTaskHost_) searchTaskHost_->cancelAndWait();
    if (replaceTaskHost_) replaceTaskHost_->cancelAndWait();
}

bool BinaryCompareRunner::isBusy() const
{
    return isCompareRunning() || isSearchRunning() || isReplaceRunning();
}

bool BinaryCompareRunner::isCompareRunning() const
{
    return compareTaskHost_ && compareTaskHost_->isRunning();
}

bool BinaryCompareRunner::isSearchRunning() const
{
    return searchTaskHost_ && searchTaskHost_->isRunning();
}

bool BinaryCompareRunner::isReplaceRunning() const
{
    return replaceTaskHost_ && replaceTaskHost_->isRunning();
}

void BinaryCompareRunner::cancelActiveTask(bool* isSearchOut, bool* isReplaceOut)
{
    const bool isReplace = isReplaceRunning();
    const bool isSearch = isSearchRunning();
    const bool isCompare = isCompareRunning();
    if (isSearchOut) *isSearchOut = isSearch;
    if (isReplaceOut) *isReplaceOut = isReplace;
    if (isCompare) {
        compareTaskHost_->requestCancel();
    } else if (isSearch) {
        searchTaskHost_->requestCancel();
    } else if (isReplace) {
        replaceTaskHost_->requestCancel();
    }
}

void BinaryCompareRunner::startCompareTask(CompareLaunchParams&& params)
{
    recompareTempDir_ = std::move(params.tempDir);
    lastOptions_ = params.options;
    if (!params.isDynamic) {
        lastLeftPath_ = params.pathA;
        lastRightPath_ = params.pathB;
        resetSearch();
    }
    lastModifiedA_ = params.modifiedA;
    lastModifiedB_ = params.modifiedB;
    lastSizeA_ = params.sizeA;
    lastSizeB_ = params.sizeB;
    lastReportStatus_ = binaryreport::Running;
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    lastProgressMs_ = -1;
    lastSizeDifferent_ = false;
    lastMaxDifferencesReached_ = false;
    lastReportError_.clear();
    binaryResultStale_ = false;
    binaryUsesEdits_ = params.usesEdits;
    if (!params.isDynamic) {
        differences_.clear();
        lastOverviewBins_.clear();
        hasCurrentLogicalOffset_ = false;
    }
    timer_.restart();

    struct BinaryRunPayload {
        bincompare::CompareResult result;
        QVector<bincompare::DifferenceRange> differences;
        QVector<quint8> overviewBins;
    };
    auto payload = std::make_shared<BinaryRunPayload>();
    const QString pathA = params.pathA;
    const QString pathB = params.pathB;
    const bincompare::CompareOptions options = params.options;
    const bool isDynamic = params.isDynamic;
    const bool usesEdits = params.usesEdits;
    const QPointer<BinaryCompareRunner> self(this);

    compareTaskHost_->start(
        [self, pathA, pathB, options, payload](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const QByteArray pathAUtf8 = pathA.toUtf8();
            const QByteArray pathBUtf8 = pathB.toUtf8();
            auto lastProgressTick = std::make_shared<std::atomic<qint64>>(-1);
            payload->result = bincompare::compareFiles(
                pathAUtf8.constData(),
                pathBUtf8.constData(),
                options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [self, &canceled, lastProgressTick](const bincompare::CompareProgress& progress) {
                    if (canceled.load(std::memory_order_acquire) || !self) return;
                    const bool isFinal = (progress.totalBytes > 0 && progress.bytesCompared >= progress.totalBytes);
                    if (!comparetask::AsyncTaskHost::shouldEmitProgress(*lastProgressTick, isFinal)) return;
                    const quint64 totalBytes = progress.totalBytes;
                    const quint64 bytesCompared = progress.bytesCompared;
                    const quint64 differencesFound = progress.differencesFound;
                    QMetaObject::invokeMethod(
                        self,
                        [self, totalBytes, bytesCompared, differencesFound]() {
                            if (self && self->compareTaskHost_
                                && self->compareTaskHost_->isRunning()
                                && !self->compareTaskHost_->isCancelRequested()) {
                                emit self->compareProgress(totalBytes, bytesCompared, differencesFound);
                            }
                        },
                        Qt::QueuedConnection);
                });
            payload->differences.reserve(static_cast<int>(payload->result.differences.size()));
            for (const auto& d : payload->result.differences) {
                payload->differences.push_back(d);
            }
            payload->overviewBins.reserve(static_cast<int>(payload->result.overviewBins.size()));
            for (std::uint8_t b : payload->result.overviewBins) {
                payload->overviewBins.push_back(static_cast<quint8>(b));
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = QString::fromUtf8(payload->result.error.c_str());
            if (out.error.isEmpty()) out.error = text("比较过程中发生未知错误");
            return out;
        },
        [self, payload, isDynamic, usesEdits](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->lastOverviewBins_ = payload->overviewBins;
            self->differences_ = payload->differences;
            self->lastTotalBytes_ = payload->result.totalBytes;
            self->lastBytesCompared_ = payload->result.bytesCompared;
            self->lastElapsedMs_ = static_cast<quint64>(qMax<qint64>(0, self->timer_.elapsed()));
            self->lastSizeDifferent_ = payload->result.sizeDifferent;
            self->lastMaxDifferencesReached_ = payload->result.maxDifferencesReached;

            int status = binaryreport::CompletedDifferent;
            QString error;
            if (out.canceled || payload->result.canceled) {
                status = binaryreport::Canceled;
                self->binaryResultStale_ = isDynamic;
                self->lastMaxDifferencesReached_ = false;
                self->lastReportError_.clear();
            } else if (!out.ok || !payload->result.ok) {
                status = binaryreport::Failed;
                self->binaryResultStale_ = isDynamic;
                self->lastMaxDifferencesReached_ = false;
                self->lastReportError_ = out.error;
                error = out.error;
            } else {
                self->binaryResultStale_ = false;
                self->lastReportError_.clear();
                if (payload->result.equal) {
                    status = binaryreport::CompletedEqual;
                } else if (payload->result.maxDifferencesReached
                           && self->lastOptions_.stopAfterMaxDifferences) {
                    status = binaryreport::StoppedAtLimit;
                } else {
                    status = binaryreport::CompletedDifferent;
                }
            }
            self->lastReportStatus_ = static_cast<binaryreport::Status>(status);
            self->recompareTempDir_.reset();
            emit self->compareFinished(status,
                                       payload->result.totalBytes,
                                       payload->result.bytesCompared,
                                       payload->result.equal,
                                       payload->result.sizeDifferent,
                                       payload->result.maxDifferencesReached,
                                       error,
                                       isDynamic,
                                       usesEdits);
            emit self->busyChanged();
        });
}

void BinaryCompareRunner::startSearchTask(const SearchLaunchParams& params)
{
    auto resultBox = std::make_shared<binsearch::SearchResult>();
    const QString path = params.effectivePath;
    const QByteArray pattern = params.pattern;
    const QByteArray mask = params.mask;
    const quint64 startOffset = params.startOffset;
    const quint64 endOffset = params.endOffset;
    const bool backwards = params.backwards;
    const bool targetLeft = params.targetLeft;
    const bool repeat = params.repeat;
    const auto tempSnapDir = params.tempSnapDir;
    const QPointer<BinaryCompareRunner> self(this);

    searchTaskHost_->start(
        [path, tempSnapDir, pattern, mask, startOffset, endOffset, backwards, targetLeft, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            const binsearch::CancelCallback cancel = [&canceled]() {
                return canceled.load(std::memory_order_acquire);
            };
            const binsearch::ProgressCallback progress = [backwards, targetLeft, &report](
                                                             quint64 totalBytes,
                                                             quint64 bytesScanned) {
                const int pct = totalBytes == 0 ? 0
                    : static_cast<int>(qMin<quint64>(1000, bytesScanned * 1000 / totalBytes));
                report(pct, 1000,
                       (backwards ? text("正在反向搜索") : text("正在搜索"))
                           + (targetLeft ? text("左侧 A，已扫描 ") : text("右侧 B，已扫描 "))
                           + formatutils::formatBytes(bytesScanned, formatutils::ByteUnitStyle::Short)
                           + text(" / ")
                           + formatutils::formatBytes(totalBytes, formatutils::ByteUnitStyle::Short));
            };
            *resultBox = backwards
                ? binsearch::searchFileBackwardMasked(path, pattern, mask,
                                                      startOffset, endOffset,
                                                      8ll * 1024ll * 1024ll,
                                                      cancel, progress)
                : binsearch::searchFileMasked(path, pattern, mask,
                                              startOffset, endOffset,
                                              8ll * 1024ll * 1024ll,
                                              cancel, progress);
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error;
            return out;
        },
        [self, repeat, backwards, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            const bool canceled = out.canceled || resultBox->canceled;
            const bool ok = out.ok && resultBox->ok;
            if (!canceled && ok) {
                if (resultBox->found || !repeat) {
                    self->hasSearchResult_ = resultBox->found;
                }
                if (resultBox->found) {
                    self->lastSearchOffset_ = resultBox->offset;
                }
            } else if (!canceled && !ok) {
                self->hasSearchResult_ = false;
            }
            emit self->searchFinished(ok, canceled, resultBox->found,
                                      resultBox->offset, resultBox->bytesScanned,
                                      out.error, repeat, backwards);
            emit self->busyChanged();
        },
        [self](int current, int total, const QString& message) {
            if (self) emit self->searchProgress(current, total, message);
        });
}

void BinaryCompareRunner::startReplaceAllTask(const QByteArray& replacement, const QString& sideName)
{
    hasSearchResult_ = false;
    auto resultBox = std::make_shared<binreplace::ReplaceResult>();
    const QString path = searchPath_;
    const QByteArray pattern = searchPattern_;
    const QByteArray mask = searchMask_;
    const quint64 baseOffset = searchBaseOffset_;
    const quint64 endOffset = searchEndOffset_;
    const QPointer<BinaryCompareRunner> self(this);

    replaceTaskHost_->start(
        [path, pattern, mask, replacement, baseOffset, endOffset, sideName, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = binreplace::replaceMasked(
                path, pattern, mask, replacement, baseOffset, endOffset,
                8ll * 1024ll * 1024ll,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [sideName, &report](quint64 totalBytes, quint64 bytesProcessed, quint64 replacements) {
                    const int pct = totalBytes == 0 ? 0
                        : static_cast<int>(qMin<quint64>(1000, bytesProcessed * 1000 / totalBytes));
                    report(pct, 1000,
                           text("正在全部替换 ") + sideName + text("：")
                               + formatutils::formatBytes(bytesProcessed, formatutils::ByteUnitStyle::Short)
                               + text(" / ")
                               + formatutils::formatBytes(totalBytes, formatutils::ByteUnitStyle::Short)
                               + text("，已替换 ")
                               + QString::number(replacements) + text(" 处"));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error;
            return out;
        },
        [self, sideName, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            emit self->replaceFinished(out.ok && resultBox->ok,
                                       out.canceled || resultBox->canceled,
                                       resultBox->replacements,
                                       resultBox->bytesProcessed,
                                       out.error,
                                       sideName);
            emit self->busyChanged();
        },
        [self](int current, int total, const QString& message) {
            if (self) emit self->replaceProgress(current, total, message);
        });
}

bool BinaryCompareRunner::startSaveEditsTask(
    const QString& targetPath,
    const std::function<bool(QIODevice&,
                             const std::function<bool()>&,
                             const std::function<void(qint64, qint64)>&)>& writer,
    const QString& sideName,
    const std::function<void(bool ok, bool canceled, const QString& error)>& onFinished,
    const atomicwriter::FileSnapshot& expectedSnapshot)
{
    const QPointer<BinaryCompareRunner> self(this);
    return replaceTaskHost_->start(
        [targetPath, writer, sideName, expectedSnapshot](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            comparetask::AsyncTaskOutcome out;
            QString writeErr;
            const bool written = atomicwriter::writeStream(
                targetPath,
                [&writer, &canceled, &report, &sideName](QIODevice& output, QString* err) {
                    const bool ok = writer(
                        output,
                        [&canceled]() { return canceled.load(std::memory_order_acquire); },
                        [&report, &sideName](qint64 done, qint64 total) {
                            const int pct = total <= 0 ? 0
                                : static_cast<int>(qMin<qint64>(1000, done * 1000 / total));
                            report(pct, 1000,
                                   text("正在保存%1字节修改：").arg(sideName)
                                       + formatutils::formatBytes(static_cast<quint64>(qMax<qint64>(0, done)),
                                                                  formatutils::ByteUnitStyle::Short)
                                       + text(" / ")
                                       + formatutils::formatBytes(static_cast<quint64>(qMax<qint64>(0, total)),
                                                                  formatutils::ByteUnitStyle::Short));
                        });
                    if (!ok && err && !canceled.load(std::memory_order_acquire)) {
                        *err = text("源文件读取不完整或已被外部修改。");
                    }
                    return ok;
                },
                expectedSnapshot.valid ? &expectedSnapshot : nullptr,
                &writeErr);
            out.canceled = canceled.load(std::memory_order_acquire);
            out.ok = written && !out.canceled;
            out.error = writeErr;
            return out;
        },
        [self, onFinished](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (onFinished) onFinished(out.ok, out.canceled, out.error);
            emit self->busyChanged();
        },
        [self](int current, int total, const QString& message) {
            if (self) emit self->replaceProgress(current, total, message);
        });
}

void BinaryCompareRunner::startBuildPatchTask(const QString& leftPath,
                                              const QString& rightPath,
                                              const QString& outPath)
{
    auto builtBox = std::make_shared<binpatch::BuildPatchResult>();
    auto errBox = std::make_shared<QString>();
    const QPointer<BinaryCompareRunner> self(this);
    compareTaskHost_->start(
        [leftPath, rightPath, outPath, builtBox, errBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *builtBox = binpatch::buildBinaryPatch(
                leftPath, rightPath, 16ull * 1024ull * 1024ull,
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome out;
            if (builtBox->canceled || canceled.load(std::memory_order_acquire)) {
                out.canceled = true;
                return out;
            }
            if (!builtBox->ok) {
                out.error = builtBox->error;
                return out;
            }
            if (!binpatch::saveBinaryPatch(outPath, builtBox->patch, errBox.get())) {
                out.error = *errBox;
                return out;
            }
            out.ok = true;
            return out;
        },
        [self, outPath, builtBox](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            emit self->patchExportFinished(out.ok, out.canceled, outPath,
                                           builtBox->patch.chunks.size(),
                                           builtBox->changedBytes, out.error);
            emit self->busyChanged();
        });
}

void BinaryCompareRunner::clearResult()
{
    binaryResultStale_ = true;
    lastReportStatus_ = binaryreport::Running;
    lastLeftPath_.clear();
    lastRightPath_.clear();
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    differences_.clear();
    lastOverviewBins_.clear();
}

void BinaryCompareRunner::invalidateForEdit()
{
    binaryResultStale_ = true;
    binaryUsesEdits_ = false;
    lastReportStatus_ = binaryreport::Running;
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    lastProgressMs_ = -1;
    lastSizeDifferent_ = false;
    lastMaxDifferencesReached_ = false;
    lastReportError_.clear();
    differences_.clear();
    lastOverviewBins_.clear();
    hasSearchResult_ = false;
    resetSearchSnapshot();
    hasCurrentLogicalOffset_ = false;
}

void BinaryCompareRunner::resetSearch()
{
    searchPattern_.clear();
    searchMask_.clear();
    searchPath_.clear();
    searchDescription_.clear();
    hasSearchResult_ = false;
}

void BinaryCompareRunner::resetSearchSnapshot()
{
    searchSnapDir_.reset();
    searchSnapPath_.clear();
}

void BinaryCompareRunner::setSearchSnapshot(std::shared_ptr<QTemporaryDir> dir,
                                            const QString& path,
                                            bool left)
{
    searchSnapDir_ = std::move(dir);
    searchSnapPath_ = path;
    searchSnapLeft_ = left;
}

void BinaryCompareRunner::setSearchQuery(const QByteArray& pattern,
                                         const QByteArray& mask,
                                         const QString& description,
                                         const QString& path,
                                         quint64 baseOffset,
                                         quint64 endOffset,
                                         bool targetLeft)
{
    searchPattern_ = pattern;
    searchMask_ = mask;
    searchDescription_ = description;
    searchPath_ = path;
    searchBaseOffset_ = baseOffset;
    searchEndOffset_ = endOffset;
    searchTargetLeft_ = targetLeft;
    hasSearchResult_ = false;
}

void BinaryCompareRunner::setLastCounts(quint64 totalBytes, quint64 bytesCompared)
{
    lastTotalBytes_ = totalBytes;
    lastBytesCompared_ = bytesCompared;
}

void BinaryCompareRunner::setCurrentLogicalOffset(quint64 offset)
{
    currentLogicalOffset_ = offset;
    hasCurrentLogicalOffset_ = true;
}

void BinaryCompareRunner::setLastEndpoints(const QString& leftPath,
                                           const QString& rightPath,
                                           const bincompare::CompareOptions& options)
{
    lastLeftPath_ = leftPath;
    lastRightPath_ = rightPath;
    lastOptions_ = options;
}

void BinaryCompareRunner::markRunningForCompare()
{
    lastReportStatus_ = binaryreport::Running;
}

void BinaryCompareRunner::resetDynamicTempDir()
{
    recompareTempDir_.reset();
}

quint64 BinaryCompareRunner::mapAtoB(quint64 logicalOffset) const
{
    if (differences_.isEmpty()) {
        return logicalOffset;
    }
    const quint64 baseA = lastOptions_.startOffsetA;
    const quint64 baseB = lastOptions_.startOffsetB;
    const quint64 absTarget = baseA + logicalOffset;
    // Find first diff with offsetA > absTarget (differences_ is ordered by offsetA).
    const auto it = std::upper_bound(
        differences_.cbegin(), differences_.cend(), absTarget,
        [](quint64 target, const bincompare::DifferenceRange& d) { return target < d.offsetA; });
    auto scan = it;
    while (scan != differences_.cbegin()) {
        --scan;
        if (scan->offsetA < baseA || scan->offsetB < baseB) continue;
        const quint64 startA = scan->offsetA - baseA;
        const quint64 startB = scan->offsetB - baseB;
        if (scan->lengthA > 0 && logicalOffset - startA < scan->lengthA) {
            return startB;
        }
        const quint64 anchorA = startA + scan->lengthA;
        const quint64 anchorB = startB + scan->lengthB;
        return anchorB + (logicalOffset >= anchorA ? (logicalOffset - anchorA) : 0);
    }
    return logicalOffset;
}

quint64 BinaryCompareRunner::mapBtoA(quint64 logicalOffset) const
{
    if (differences_.isEmpty()) {
        return logicalOffset;
    }
    const quint64 baseA = lastOptions_.startOffsetA;
    const quint64 baseB = lastOptions_.startOffsetB;
    const quint64 absTarget = baseB + logicalOffset;
    const auto it = std::upper_bound(
        differences_.cbegin(), differences_.cend(), absTarget,
        [](quint64 target, const bincompare::DifferenceRange& d) { return target < d.offsetB; });
    auto scan = it;
    while (scan != differences_.cbegin()) {
        --scan;
        if (scan->offsetA < baseA || scan->offsetB < baseB) continue;
        const quint64 startA = scan->offsetA - baseA;
        const quint64 startB = scan->offsetB - baseB;
        if (scan->lengthB > 0 && logicalOffset - startB < scan->lengthB) {
            return startA;
        }
        const quint64 anchorA = startA + scan->lengthA;
        const quint64 anchorB = startB + scan->lengthB;
        return anchorA + (logicalOffset >= anchorB ? (logicalOffset - anchorB) : 0);
    }
    return logicalOffset;
}

void BinaryCompareRunner::recordLogicalOffset(quint64 logicalOffset)
{
    currentLogicalOffset_ = logicalOffset;
    hasCurrentLogicalOffset_ = true;
    if (navHistoryReplaying_) {
        return;
    }
    if (navHistoryIndex_ >= 0 && navHistoryIndex_ < navHistory_.size()
        && navHistory_.at(navHistoryIndex_) == logicalOffset) {
        return;
    }
    if (navHistoryIndex_ + 1 < navHistory_.size()) {
        navHistory_.resize(navHistoryIndex_ + 1);
    }
    navHistory_.append(logicalOffset);
    if (navHistory_.size() > kMaxNavHistoryEntries) {
        navHistory_.removeFirst();
    }
    navHistoryIndex_ = navHistory_.size() - 1;
}

bool BinaryCompareRunner::stepHistoryBack(quint64* offsetOut)
{
    if (navHistoryIndex_ <= 0) return false;
    --navHistoryIndex_;
    if (offsetOut) *offsetOut = navHistory_.at(navHistoryIndex_);
    return true;
}

bool BinaryCompareRunner::stepHistoryForward(quint64* offsetOut)
{
    if (navHistoryIndex_ < 0 || navHistoryIndex_ + 1 >= navHistory_.size()) return false;
    ++navHistoryIndex_;
    if (offsetOut) *offsetOut = navHistory_.at(navHistoryIndex_);
    return true;
}

bool BinaryCompareRunner::toggleBookmark(quint64 targetOffset)
{
    currentLogicalOffset_ = targetOffset;
    hasCurrentLogicalOffset_ = true;
    auto pos = std::lower_bound(bookmarks_.begin(), bookmarks_.end(), targetOffset);
    if (pos != bookmarks_.end() && *pos == targetOffset) {
        bookmarks_.erase(pos);
        return false;
    }
    bookmarks_.insert(pos, targetOffset);
    return true;
}

bool BinaryCompareRunner::prevBookmark(quint64* offsetOut) const
{
    if (bookmarks_.isEmpty()) return false;
    auto pos = std::lower_bound(bookmarks_.constBegin(), bookmarks_.constEnd(), currentLogicalOffset_);
    if (pos == bookmarks_.constBegin()) pos = bookmarks_.constEnd();
    --pos;
    if (offsetOut) *offsetOut = *pos;
    return true;
}

bool BinaryCompareRunner::nextBookmark(quint64* offsetOut) const
{
    if (bookmarks_.isEmpty()) return false;
    auto pos = std::upper_bound(bookmarks_.constBegin(), bookmarks_.constEnd(), currentLogicalOffset_);
    if (pos == bookmarks_.constEnd()) pos = bookmarks_.constBegin();
    if (offsetOut) *offsetOut = *pos;
    return true;
}

void BinaryCompareRunner::clearBookmarks()
{
    bookmarks_.clear();
    restoreBookmarks_ = false;
}

void BinaryCompareRunner::setBookmarks(const QVector<quint64>& marks)
{
    bookmarks_ = marks;
    std::sort(bookmarks_.begin(), bookmarks_.end());
    bookmarks_.erase(std::unique(bookmarks_.begin(), bookmarks_.end()), bookmarks_.end());
}

binaryreport::Data BinaryCompareRunner::currentReportData() const
{
    binaryreport::Data data;
    data.reportId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    data.generatedAt = QDateTime::currentDateTime();
    data.leftPath = lastLeftPath_;
    data.rightPath = lastRightPath_;
    data.modifiedA = lastModifiedA_;
    data.modifiedB = lastModifiedB_;
    data.error = lastReportError_;
    data.status = lastReportStatus_;
    data.sizeA = lastSizeA_;
    data.sizeB = lastSizeB_;
    data.totalBytes = lastTotalBytes_;
    data.bytesCompared = lastBytesCompared_;
    data.elapsedMs = lastElapsedMs_;
    data.sizeDifferent = lastSizeDifferent_;
    data.maxDifferencesReached = lastMaxDifferencesReached_;
    data.options = lastOptions_;
    data.differences = differences_;
    return data;
}

QString BinaryCompareRunner::formatHexOffset(quint64 value)
{
    return QString::number(value, 16).rightJustified(8, QLatin1Char('0')).toUpper();
}
