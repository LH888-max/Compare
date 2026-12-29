#include "hexviewwidget.h"
#include "apptheme.h"
#include "third_party/qhexedit2/chunks.h"
#include "third_party/qhexedit2/commands.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMenu>
#include <QMetaMethod>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include "atomicdocumentwriter.h"
#include <QScrollBar>
#include <QSignalBlocker>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>

#include "hexviewinteraction.h"
#include "hexviewwidget_internal.h"

using namespace hexview_detail;

bool HexViewWidget::replaceByte(quint64 logicalOffset, unsigned char value)
{
    if (!editingEnabled_ || logicalOffset >= totalLogicalBytes_
            || startOffset_ > static_cast<quint64>((std::numeric_limits<qint64>::max)()) - logicalOffset)
        return false;
    const qint64 absolute = static_cast<qint64>(startOffset_ + logicalOffset);
    if (absolute < 0 || absolute >= chunks_->size()) return false;
    undoStack_->overwrite(absolute, static_cast<char>(value));
    emit contentsEdited();
    return true;
}

bool HexViewWidget::replaceBytes(quint64 logicalOffset, const QByteArray& bytes)
{
    if (!editingEnabled_ || bytes.isEmpty() || bytes.size() > 1024 * 1024
            || startOffset_ > static_cast<quint64>((std::numeric_limits<qint64>::max)()) - logicalOffset)
        return false;
    const qint64 absolute = static_cast<qint64>(startOffset_ + logicalOffset);
    if (absolute < 0 || absolute > chunks_->size() - bytes.size()) return false;
    undoStack_->overwrite(absolute, bytes);
    selectedLogicalOffset_ = logicalOffset;
    hasSelection_ = true;
    emit contentsEdited();
    return true;
}

bool HexViewWidget::insertBytes(quint64 logicalOffset, const QByteArray& bytes)
{
    if (!editingEnabled_ || bytes.isEmpty()
            || startOffset_ > static_cast<quint64>((std::numeric_limits<qint64>::max)()) - logicalOffset)
        return false;
    const qint64 absolute = static_cast<qint64>(startOffset_ + logicalOffset);
    if (absolute < 0 || absolute > chunks_->size()) return false;
    lengthMutated_ = true;
    undoStack_->insert(absolute, bytes);
    selectedLogicalOffset_ = logicalOffset + static_cast<quint64>(bytes.size());
    hasSelection_ = totalLogicalBytes_ > 0;
    emit contentsEdited();
    return true;
}

bool HexViewWidget::removeBytes(quint64 logicalOffset, quint64 length)
{
    if (!editingEnabled_ || length == 0 || length > 1024 * 1024
            || startOffset_ > static_cast<quint64>((std::numeric_limits<qint64>::max)()) - logicalOffset)
        return false;
    const qint64 absolute = static_cast<qint64>(startOffset_ + logicalOffset);
    if (absolute < 0 || absolute >= chunks_->size()) return false;
    const qint64 available = chunks_->size() - absolute;
    const qint64 count = static_cast<qint64>((std::min)(length, static_cast<quint64>(available)));
    lengthMutated_ = true;
    undoStack_->removeAt(absolute, count);
    if (selectedLogicalOffset_ >= totalLogicalBytes_ && totalLogicalBytes_ > 0)
        selectedLogicalOffset_ = totalLogicalBytes_ - 1;
    emit contentsEdited();
    return true;
}

bool HexViewWidget::replaceRange(quint64 logicalOffset,
                                 quint64 removeLength,
                                 const QByteArray& replacement)
{
    if (!editingEnabled_
            || (removeLength == 0 && replacement.isEmpty())
            || removeLength > 16ull * 1024ull * 1024ull
            || replacement.size() > 16 * 1024 * 1024
            || startOffset_ > static_cast<quint64>((std::numeric_limits<qint64>::max)()) - logicalOffset) {
        return false;
    }
    const qint64 absolute = static_cast<qint64>(startOffset_ + logicalOffset);
    if (absolute < 0 || absolute > chunks_->size()) {
        return false;
    }
    const quint64 available = static_cast<quint64>(chunks_->size() - absolute);
    const quint64 actualRemove = (std::min)(removeLength, available);
    if (actualRemove > 0 && actualRemove == static_cast<quint64>(replacement.size())) {
        undoStack_->overwrite(absolute, replacement);
    } else if (actualRemove == 0) {
        lengthMutated_ = true;
        undoStack_->insert(absolute, replacement);
    } else if (replacement.isEmpty()) {
        lengthMutated_ = true;
        undoStack_->removeAt(absolute, static_cast<qint64>(actualRemove));
    } else {
        lengthMutated_ = true;
        undoStack_->beginMacro(QString::fromUtf8("复制替换字节块"));
        undoStack_->removeAt(absolute, static_cast<qint64>(actualRemove));
        undoStack_->insert(absolute, replacement);
        undoStack_->endMacro();
    }
    if (totalLogicalBytes_ > 0) {
        selectedLogicalOffset_ = (std::min)(logicalOffset, totalLogicalBytes_ - 1);
        selectionAnchorOffset_ = selectedLogicalOffset_;
        hasSelection_ = true;
    } else {
        hasSelection_ = false;
    }
    emit contentsEdited();
    return true;
}

bool HexViewWidget::undoEdit()
{
    if (!editingEnabled_ || !undoStack_->canUndo()) return false;
    undoStack_->undo();
    emit contentsEdited();
    return true;
}

bool HexViewWidget::redoEdit()
{
    if (!editingEnabled_ || !undoStack_->canRedo()) return false;
    undoStack_->redo();
    emit contentsEdited();
    return true;
}

bool HexViewWidget::canUndoEdit() const { return undoStack_->canUndo(); }
bool HexViewWidget::canRedoEdit() const { return undoStack_->canRedo(); }

void HexViewWidget::releaseFileHandle()
{
    if (chunks_) {
        chunks_->releaseDevice();
    }
    if (otherDevice_ && otherDevice_->isOpen()) {
        otherDevice_->close();
    }
    HexViewPainter::invalidateReadCache(painterCache_.get());
}

void HexViewWidget::setFileAccessSuspended(bool suspended)
{
    if (chunks_) {
        chunks_->setReadSuspended(suspended);
    }
    HexViewPainter::invalidateReadCache(painterCache_.get());
    if (!suspended) {
        viewport()->update();
    }
}

atomicwriter::FileSnapshot HexViewWidget::currentExpectedSnapshot() const
{
    atomicwriter::FileSnapshot snap;
    if (path_.isEmpty() || loadedFileSize_ < 0 || !loadedFileModified_.isValid()) {
        return snap;
    }
    snap.path = QFileInfo(path_).absoluteFilePath();
    snap.size = loadedFileSize_;
    snap.modified = loadedFileModified_;
    snap.valid = true;
    return snap;
}

bool HexViewWidget::saveEdits(QString* error)
{
    if (!hasEdits()) return true;
    const QFileInfo currentInfo(path_);
    if (!currentInfo.exists() || !currentInfo.isFile()
        || (loadedFileSize_ >= 0 && currentInfo.size() != loadedFileSize_)
        || (loadedFileMtimeMs_ >= 0
            && currentInfo.lastModified().toMSecsSinceEpoch() != loadedFileMtimeMs_)) {
        if (error) *error = QString::fromUtf8("源文件读取不完整或已被外部程序修改，请重新加载后再保存。");
        return false;
    }
    const atomicwriter::FileSnapshot expectedSnap = currentExpectedSnapshot();
    lastSaveInPlace_ = false;
    const bool written = atomicwriter::writeStream(
            path_,
            [this](QIODevice& output, QString* writerErr) {
                const bool ok = chunks_->write(output);
                // Suspend & close persistent read handle before atomic commit replaces path_ on Windows.
                chunks_->setReadSuspended(true);
                if (!ok) {
                    if (writerErr) {
                        *writerErr = QString::fromUtf8("源文件读取不完整或已被外部修改。");
                    }
                    return false;
                }
                return true;
            },
            expectedSnap.valid ? &expectedSnap : nullptr,
            error);
    chunks_->setReadSuspended(false);
    if (!written) {
        return false;
    }
    sourceDevice_->close();
    sourceDevice_->setFileName(path_);
    chunks_->setIODevice(*sourceDevice_);
    const QFileInfo savedInfo(path_);
    loadedFileSize_ = savedInfo.exists() ? savedInfo.size() : -1;
    loadedFileModified_ = savedInfo.exists() ? savedInfo.lastModified() : QDateTime();
    loadedFileMtimeMs_ = loadedFileModified_.isValid() ? loadedFileModified_.toMSecsSinceEpoch() : -1;
    clearEditState();
    refreshLogicalSize();
    return true;
}

bool HexViewWidget::prepareAsyncSave(QString* targetPathOut,
                                     AsyncSaveWriter* writerOut,
                                     QString* error,
                                     atomicwriter::FileSnapshot* expectedSnapshotOut) const
{
    if (!hasEdits()) return false;
    const QFileInfo currentInfo(path_);
    if (!currentInfo.exists() || !currentInfo.isFile()
        || (loadedFileSize_ >= 0 && currentInfo.size() != loadedFileSize_)
        || (loadedFileMtimeMs_ >= 0
            && currentInfo.lastModified().toMSecsSinceEpoch() != loadedFileMtimeMs_)) {
        if (error) *error = QString::fromUtf8("源文件读取不完整或已被外部程序修改，请重新加载后再保存。");
        return false;
    }
    const QString sourcePath = path_;
    const qint64 logicalSize = chunks_->size();
    const QList<Chunk> dirtyChunks = chunks_->cloneDirtyChunks();
    if (targetPathOut) *targetPathOut = sourcePath;
    if (expectedSnapshotOut) *expectedSnapshotOut = currentExpectedSnapshot();
    if (writerOut) {
        *writerOut = [sourcePath, logicalSize, dirtyChunks](
                         QIODevice& output,
                         const std::function<bool()>& shouldCancel,
                         const std::function<void(qint64, qint64)>& onProgress) {
            return Chunks::writeStreamSnapshot(
                sourcePath, logicalSize, dirtyChunks, output, shouldCancel, onProgress);
        };
    }
    return true;
}

void HexViewWidget::completeAsyncSave()
{
    lastSaveInPlace_ = false;
    sourceDevice_->close();
    sourceDevice_->setFileName(path_);
    chunks_->setIODevice(*sourceDevice_);
    const QFileInfo savedInfo(path_);
    loadedFileSize_ = savedInfo.exists() ? savedInfo.size() : -1;
    loadedFileModified_ = savedInfo.exists() ? savedInfo.lastModified() : QDateTime();
    loadedFileMtimeMs_ = loadedFileModified_.isValid() ? loadedFileModified_.toMSecsSinceEpoch() : -1;
    clearEditState();
    refreshLogicalSize();
}

bool HexViewWidget::writeSnapshot(const QString& path, QString* error) const
{
    if (path.isEmpty()) {
        if (error) *error = QString::fromUtf8("对比临时文件路径为空。");
        return false;
    }
    return atomicwriter::writeStream(
        path,
        [this](QIODevice& output, QString* writerErr) {
            if (!chunks_->write(output)) {
                if (writerErr) {
                    *writerErr = QString::fromUtf8("源文件读取不完整或已被外部修改。");
                }
                return false;
            }
            return true;
        },
        nullptr,
        error);
}

int HexViewWidget::editedByteCount() const
{
    return static_cast<int>((std::min)(chunks_->changedByteCount(),
                                       static_cast<qint64>((std::numeric_limits<int>::max)())));
}
bool HexViewWidget::hasEdits() const { return !undoStack_->isClean(); }

quint64 HexViewWidget::logicalFileSize() const
{
    return chunks_->size() > 0 ? static_cast<quint64>(chunks_->size()) : 0;
}

void HexViewWidget::selectLogicalOffset(quint64 logicalOffset)
{
    if (logicalOffset >= totalLogicalBytes_) return;
    selectedLogicalOffset_ = logicalOffset;
    selectionAnchorOffset_ = logicalOffset;
    hasSelection_ = true;
    pendingHexNibble_ = -1;
    scrollOffset(logicalOffset);
    viewport()->update();
    emitSelectionChanged();
}

bool HexViewWidget::hasSelection() const { return hasSelection_; }
quint64 HexViewWidget::selectedLogicalOffset() const { return selectedLogicalOffset_; }
quint64 HexViewWidget::selectionStart() const
{
    return hasSelection_ ? (std::min)(selectionAnchorOffset_, selectedLogicalOffset_) : 0;
}
quint64 HexViewWidget::selectionEnd() const
{
    return hasSelection_ ? (std::max)(selectionAnchorOffset_, selectedLogicalOffset_) : 0;
}
quint64 HexViewWidget::selectionLength() const
{
    return hasSelection_ ? (selectionEnd() - selectionStart() + 1) : 0;
}

QByteArray HexViewWidget::readBytesAt(quint64 logicalOffset, int maxLength) const
{
    if (path_.isEmpty() || maxLength <= 0 || logicalOffset >= totalLogicalBytes_) {
        return QByteArray();
    }
    const quint64 avail = totalLogicalBytes_ - logicalOffset;
    const int want = static_cast<int>((std::min)(avail, static_cast<quint64>(maxLength)));
    return readWindow(path_, startOffset_ + logicalOffset, want, true);
}

void HexViewWidget::emitSelectionChanged()
{
    if (hasSelection_) {
        emit selectionChanged(selectionStart(), selectionLength());
    } else {
        emit selectionChanged(firstOffset(), 0);
    }
}

void HexViewWidget::setEditingEnabled(bool enabled)
{
    editingEnabled_ = enabled;
    pendingHexNibble_ = -1;
}

void HexViewWidget::setCurrentRange(quint64 logicalOffset, quint64 length)
{
    currentOffset_ = logicalOffset;
    currentLength_ = length;
    viewport()->update();
}

void HexViewWidget::setSearchRange(quint64 absoluteOffset, quint64 length)
{
    searchOffset_ = absoluteOffset;
    searchLength_ = length;
    viewport()->update();
}

QString HexViewWidget::offsetText(quint64 absoluteOffset) const
{
    return QString::number(absoluteOffset, 16)
        .rightJustified(offsetDigitsFor(absoluteOffset), QLatin1Char('0')).toUpper();
}

void HexViewWidget::verticalValueChanged(int value)
{
    setFirstLine(lineAtY(value), true);
}

QByteArray HexViewWidget::readWindow(const QString& path, quint64 offset, int length,
                                     bool applyEdits) const
{
    if (path.isEmpty() || length <= 0
            || offset > static_cast<quint64>((std::numeric_limits<qint64>::max)())) {
        return QByteArray();
    }
    if (applyEdits) {
        return chunks_->data(static_cast<qint64>(offset), length);
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || !file.seek(static_cast<qint64>(offset))) {
        return QByteArray();
    }
    return file.read(length);
}

QByteArray HexViewWidget::readOwnLogical(quint64 logicalOffset, int length) const
{
    if (path_.isEmpty() || length <= 0) {
        return QByteArray();
    }
    const quint64 avail = availableLogicalBytes();
    if (logicalOffset >= avail) {
        return QByteArray();
    }
    const int want = static_cast<int>((std::min)(avail - logicalOffset, static_cast<quint64>(length)));
    if (want <= 0 || startOffset_ > static_cast<quint64>((std::numeric_limits<qint64>::max)()) - logicalOffset) {
        return QByteArray();
    }
    return chunks_->data(static_cast<qint64>(startOffset_ + logicalOffset), want);
}

QByteArray HexViewWidget::readOtherLogical(quint64 otherLogicalOffset, int length) const
{
    if (length <= 0) {
        return QByteArray();
    }
    if (peerView_) {
        return peerView_->readOwnLogical(otherLogicalOffset, length);
    }
    if (!otherDevice_ || !otherDevice_->isOpen()) {
        return QByteArray();
    }
    if (otherLogicalOffset >= otherAvailableBytes_) {
        return QByteArray();
    }
    const quint64 avail = compareLengthLimit_ > 0
        ? (std::min)(otherAvailableBytes_, compareLengthLimit_)
        : otherAvailableBytes_;
    if (otherLogicalOffset >= avail) {
        return QByteArray();
    }
    const int want = static_cast<int>((std::min)(avail - otherLogicalOffset, static_cast<quint64>(length)));
    if (want <= 0
        || otherStartOffset_ > static_cast<quint64>((std::numeric_limits<qint64>::max)()) - otherLogicalOffset) {
        return QByteArray();
    }
    return HexViewPainter::readOtherCached(painterCache_.get(),
                                           otherDevice_,
                                           otherStartOffset_ + otherLogicalOffset,
                                           want);
}

quint64 HexViewWidget::effectiveVisualBytes() const
{
    return hasAlignmentGaps_ ? totalVisualBytes_ : totalLogicalBytes_;
}

void HexViewWidget::clearEditState()
{
    undoStack_->clear();
    hasSelection_ = false;
    pendingHexNibble_ = -1;
    lengthMutated_ = false;
}

void HexViewWidget::refreshLogicalSize()
{
    const qint64 size = chunks_->size();
    const quint64 available = size > 0 && startOffset_ < static_cast<quint64>(size)
        ? static_cast<quint64>(size) - startOffset_
        : 0;
    totalLogicalBytes_ = (std::max)(available, otherAvailableBytes_);
    if (compareLengthLimit_ > 0)
        totalLogicalBytes_ = (std::min)(totalLogicalBytes_, compareLengthLimit_);
    firstLine_ = (std::min)(firstLine_, maximumFirstLine());
}

bool HexViewWidget::byteEdited(quint64 logicalOffset) const
{
    if (startOffset_ > static_cast<quint64>((std::numeric_limits<qint64>::max)()) - logicalOffset)
        return false;
    const qint64 absolute = static_cast<qint64>(startOffset_ + logicalOffset);
    return absolute >= 0 && absolute < chunks_->size() && chunks_->dataChanged(absolute);
}

quint64 HexViewWidget::physicalTotalLines() const
{
    const quint64 bytes = effectiveVisualBytes();
    if (bytes == 0) {
        return 0;
    }
    return (bytes + static_cast<quint64>(bytesPerLine_) - 1)
        / static_cast<quint64>(bytesPerLine_);
}

quint64 HexViewWidget::totalLines() const
{
    if (!differencesOnly_) {
        return physicalTotalLines();
    }
    if (displayBands_.isEmpty()) {
        return 0;
    }
    const DisplayBand& last = displayBands_.last();
    return last.displayStart + last.lineCount;
}

quint64 HexViewWidget::toLogicalLine(quint64 displayLine) const
{
    if (!differencesOnly_ || displayBands_.isEmpty()) {
        return displayLine;
    }
    const auto it = std::upper_bound(
        displayBands_.cbegin(), displayBands_.cend(), displayLine,
        [](quint64 dl, const DisplayBand& b) { return dl < b.displayStart + b.lineCount; });
    if (it != displayBands_.cend()) {
        return it->startLine + (displayLine - it->displayStart);
    }
    const DisplayBand& last = displayBands_.last();
    return last.startLine + last.lineCount - 1;
}

quint64 HexViewWidget::toDisplayLine(quint64 logicalLine) const
{
    if (!differencesOnly_ || displayBands_.isEmpty()) {
        return differencesOnly_ ? 0 : logicalLine;
    }
    const auto it = std::upper_bound(
        displayBands_.cbegin(), displayBands_.cend(), logicalLine,
        [](quint64 ll, const DisplayBand& b) { return ll < b.startLine + b.lineCount; });
    if (it != displayBands_.cend()) {
        if (logicalLine < it->startLine) {
            return it->displayStart;
        }
        return it->displayStart + (logicalLine - it->startLine);
    }
    return totalLines() - 1;
}

void HexViewWidget::rebuildDifferenceBands()
{
    displayBands_.clear();
    const quint64 physicalLines = physicalTotalLines();
    const quint64 totalBytes = effectiveVisualBytes();
    quint64 displayStart = 0;
    for (int i = 0; i < differenceRanges_.size() && physicalLines > 0; ++i) {
        const quint64 offset = differenceRanges_.at(i).first;
        const quint64 length = differenceRanges_.at(i).second;
        if (length == 0 || offset >= totalBytes) {
            continue;
        }
        const quint64 lastByte = length - 1 > totalBytes - 1 - offset
            ? totalBytes - 1
            : offset + length - 1;
        quint64 firstLine = offset / static_cast<quint64>(bytesPerLine_);
        quint64 lastLine = lastByte / static_cast<quint64>(bytesPerLine_);
        firstLine = firstLine > 0 ? firstLine - 1 : 0;
        if (lastLine + 1 < physicalLines) {
            ++lastLine;
        }
        if (!displayBands_.isEmpty()) {
            DisplayBand& previous = displayBands_.last();
            const quint64 previousLast = previous.startLine + previous.lineCount - 1;
            if (firstLine <= previousLast + 1) {
                if (lastLine > previousLast) {
                    previous.lineCount = lastLine - previous.startLine + 1;
                }
                displayStart = previous.displayStart + previous.lineCount;
                continue;
            }
        }
        DisplayBand band;
        band.startLine = firstLine;
        band.lineCount = lastLine - firstLine + 1;
        band.displayStart = displayStart;
        displayBands_.append(band);
        displayStart += band.lineCount;
    }
}

quint64 HexViewWidget::visibleLines() const
{
    const QFontMetrics metrics(font());
    const int lineHeight = hexLineHeight(metrics);
    const int bodyHeight = (std::max)(0, viewport()->height() - hexHeaderHeight(metrics));
    return static_cast<quint64>((std::max)(1, bodyHeight / lineHeight + 1));
}

quint64 HexViewWidget::maximumFirstLine() const
{
    const quint64 lines = totalLines();
    const quint64 page = visibleLines();
    return lines > page ? lines - page : 0;
}

int HexViewWidget::yAtLine(quint64 line) const
{
    const quint64 maximum = maximumFirstLine();
    if (maximum == 0) {
        return 0;
    }
    if (maximum <= static_cast<quint64>((std::numeric_limits<int>::max)())) {
        return static_cast<int>((std::min)(line, maximum));
    }
    return static_cast<int>(static_cast<long double>((std::min)(line, maximum))
                            * kScrollResolution / maximum);
}

quint64 HexViewWidget::lineAtY(int value) const
{
    const quint64 maximum = maximumFirstLine();
    if (maximum <= static_cast<quint64>((std::numeric_limits<int>::max)())) {
        return (std::min)(static_cast<quint64>((std::max)(0, value)), maximum);
    }
    return static_cast<quint64>(static_cast<long double>((std::max)(0, value))
                                * maximum / kScrollResolution);
}

int HexViewWidget::offsetDigits() const
{
    quint64 maximum = startOffset_;
    if (totalLogicalBytes_ > 0
            && maximum <= (std::numeric_limits<quint64>::max)() - totalLogicalBytes_ + 1) {
        maximum += totalLogicalBytes_ - 1;
    }
    return offsetDigitsFor(maximum);
}

int HexViewWidget::offsetDigitsFor(quint64 absoluteOffset) const
{
    return (std::max)(8, static_cast<int>(QString::number(absoluteOffset, 16).size()));
}

int HexViewWidget::contentWidth() const
{
    const int charWidth = hexCellStep(font());
    const int bytePitch = hexBytePitch(charWidth);
    const int groupGap = hexGroupGap(bytesPerLine_, charWidth);
    const int sepGap = asciiSeparatorGap(charWidth);
    const int hexWidth = 6 + hexBookmarkMargin(charWidth)
        + offsetDigits() * charWidth + hexAddressGap(charWidth)
        + bytesPerLine_ * bytePitch + groupGap;
    return showAsciiColumn_
        ? (hexWidth + sepGap + bytesPerLine_ * charWidth + 6)
        : (hexWidth + 6);
}

void HexViewWidget::updateScrollBars()
{
    const quint64 maximum = maximumFirstLine();
    const int verticalMaximum = maximum <= static_cast<quint64>((std::numeric_limits<int>::max)())
        ? static_cast<int>(maximum)
        : kScrollResolution;
    const int pageStep = maximum == 0
        ? 1
        : (std::max)(1, static_cast<int>(static_cast<long double>(visibleLines())
                                          * verticalMaximum / (std::max)(totalLines(), static_cast<quint64>(1))));
    {
        const QSignalBlocker blocker(verticalScrollBar());
        verticalScrollBar()->setRange(0, verticalMaximum);
        verticalScrollBar()->setPageStep(pageStep);
        verticalScrollBar()->setSingleStep(1);
        verticalScrollBar()->setValue(yAtLine(firstLine_));
    }
    horizontalScrollBar()->setRange(0, (std::max)(0, contentWidth() - viewport()->width()));
    horizontalScrollBar()->setPageStep(viewport()->width());
}

void HexViewWidget::setFirstLine(quint64 line, bool notify)
{
    const quint64 clamped = (std::min)(line, maximumFirstLine());
    if (clamped == firstLine_) {
        return;
    }
    firstLine_ = clamped;
    {
        const QSignalBlocker blocker(verticalScrollBar());
        verticalScrollBar()->setValue(yAtLine(firstLine_));
    }
    viewport()->update();
    if (notify) {
        emit firstOffsetChanged(firstOffset());
        emit firstVisualLineChanged(firstLine_);
    }
}

void HexViewWidget::wheelEvent(QWheelEvent* event)
{
    const QPoint pixelDelta = event->pixelDelta();
    const QPoint angleDelta = event->angleDelta();
    if (event->modifiers() & Qt::ControlModifier) {
        const int dy = angleDelta.y() != 0 ? angleDelta.y() : pixelDelta.y();
        if (dy == 0) {
            event->ignore();
            return;
        }
        const int step = dy > 0 ? 1 : -1;
        if (isSignalConnected(QMetaMethod::fromSignal(&HexViewWidget::fontZoomRequested))) {
            emit fontZoomRequested(step);
        } else {
            QFont f = font();
            const int pt = f.pointSize() > 0 ? f.pointSize() : 10;
            f.setPointSize(qBound(8, pt + step, 24));
            setFont(f);
        }
        event->accept();
        return;
    }

    // Horizontal scrolling via touchpad pixelDelta.x, angleDelta.x, or Shift + wheel.
    const int hDelta = (event->modifiers() & Qt::ShiftModifier)
        ? (pixelDelta.y() != 0 ? pixelDelta.y() : angleDelta.y())
        : (pixelDelta.x() != 0 ? pixelDelta.x() : angleDelta.x());
    if (hDelta != 0 && horizontalScrollBar() && horizontalScrollBar()->maximum() > 0) {
        const int shiftPx = (pixelDelta.x() != 0 || ((event->modifiers() & Qt::ShiftModifier) && pixelDelta.y() != 0))
            ? -hDelta
            : -(hDelta / 2);
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() + shiftPx);
        event->accept();
        return;
    }

    // High-precision touchpad vertical pixelDelta.
    if (pixelDelta.y() != 0) {
        const int lineHeight = qMax(12, hexLineHeight(QFontMetrics(font())));
        wheelDeltaRemainder_ += pixelDelta.y();
        const int lineSteps = wheelDeltaRemainder_ / lineHeight;
        if (lineSteps != 0) {
            wheelDeltaRemainder_ -= lineSteps * lineHeight;
            quint64 line = firstLine_;
            if (lineSteps > 0) {
                const quint64 amount = static_cast<quint64>(lineSteps);
                line = line > amount ? line - amount : 0;
            } else {
                line += static_cast<quint64>(-lineSteps);
            }
            setFirstLine(line, true);
        }
        event->accept();
        return;
    }

    const int deltaY = angleDelta.y();
    if (deltaY == 0) {
        event->ignore();
        return;
    }
    wheelDeltaRemainder_ += deltaY;
    const int steps = wheelDeltaRemainder_ / 120;
    if (steps == 0) {
        event->accept();
        return;
    }
    wheelDeltaRemainder_ -= steps * 120;
    const qint64 delta = static_cast<qint64>(steps) * 3;
    quint64 line = firstLine_;
    if (delta > 0) {
        const quint64 amount = static_cast<quint64>(delta);
        line = line > amount ? line - amount : 0;
    } else {
        line += static_cast<quint64>(-delta);
    }
    setFirstLine(line, true);
    event->accept();
}

void HexViewWidget::keyPressEvent(QKeyEvent* event)
{
    if (!HexViewInteraction::handleKeyPress(this, event)) {
        QAbstractScrollArea::keyPressEvent(event);
    }
}

bool HexViewWidget::hitTestByte(const QPoint& pos, quint64* logicalOut, bool* isAsciiOut) const
{
    if (totalLines() == 0 || totalLogicalBytes_ == 0) return false;
    const QFontMetrics metrics(font());
    const int headerH = hexHeaderHeight(metrics);
    if (pos.y() < headerH) return false;
    const int charWidth = hexCellStep(font());
    const int lineHeight = hexLineHeight(metrics);
    const quint64 displayLine = firstLine_ + static_cast<quint64>((pos.y() - headerH) / lineHeight);
    if (displayLine >= totalLines()) return false;
    const int contentX = pos.x() + horizontalScrollBar()->value();
    const int bytePitch = hexBytePitch(charWidth);
    const int hexX = 6 + hexBookmarkMargin(charWidth)
        + offsetDigits() * charWidth + hexAddressGap(charWidth);
    const int groupGap = hexGroupGap(bytesPerLine_, charWidth);
    int column = -1;
    bool inAscii = false;
    for (int i = 0; i < bytesPerLine_; ++i) {
        const int x = hexX + i * bytePitch + (i >= 8 ? groupGap : 0);
        if (contentX >= x - 1 && contentX <= x + 2 * charWidth + 1) {
            column = i;
            break;
        }
    }
    if (column < 0 && showAsciiColumn_) {
        const int asciiX = hexX + bytesPerLine_ * bytePitch + groupGap + asciiSeparatorGap(charWidth);
        if (contentX >= asciiX && contentX < asciiX + bytesPerLine_ * charWidth) {
            column = (contentX - asciiX) / charWidth;
            inAscii = true;
        }
    }
    if (column < 0) return false;
    const quint64 visual = toLogicalLine(displayLine)
        * static_cast<quint64>(bytesPerLine_) + static_cast<quint64>(column);
    if (visual >= effectiveVisualBytes()) return false;
    quint64 logical = visual;
    bool isGap = false;
    if (hasAlignmentGaps_) {
        if (!visualToLogicalOffset(visual, &logical, &isGap) || isGap) {
            return false;
        }
    } else if (logical >= availableLogicalBytes()) {
        return false;
    }
    if (logicalOut) *logicalOut = logical;
    if (isAsciiOut) *isAsciiOut = inAscii;
    return true;
}

void HexViewWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || totalLines() == 0) {
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }
    quint64 logical = 0;
    bool inAscii = false;
    if (hitTestByte(event->pos(), &logical, &inAscii)) {
        asciiColumnActive_ = inAscii;
        selectedLogicalOffset_ = logical;
        if (!event->modifiers().testFlag(Qt::ShiftModifier) || !hasSelection_) {
            selectionAnchorOffset_ = logical;
        }
        hasSelection_ = true;
        mouseSelecting_ = true;
        pendingHexNibble_ = -1;
        setFocus();
        viewport()->update();
        emitSelectionChanged();
    }
    event->accept();
}

void HexViewWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (mouseSelecting_ && (event->buttons() & Qt::LeftButton)) {
        quint64 logical = 0;
        bool inAscii = false;
        if (hitTestByte(event->pos(), &logical, &inAscii)) {
            if (selectedLogicalOffset_ != logical) {
                selectedLogicalOffset_ = logical;
                viewport()->update();
                emitSelectionChanged();
            }
        }
        event->accept();
        return;
    }
    QAbstractScrollArea::mouseMoveEvent(event);
}

void HexViewWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (mouseSelecting_ && event->button() == Qt::LeftButton) {
        mouseSelecting_ = false;
        event->accept();
        return;
    }
    QAbstractScrollArea::mouseReleaseEvent(event);
}

void HexViewWidget::contextMenuEvent(QContextMenuEvent* event)
{
    HexViewInteraction::showContextMenu(this, event);
}
