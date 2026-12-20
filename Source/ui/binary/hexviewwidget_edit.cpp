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
    lastSaveInPlace_ = false;
    const bool canInPlace = !lengthMutated_
        && loadedFileSize_ >= 0
        && chunks_->size() == loadedFileSize_;
    bool savedOk = false;
    if (canInPlace) {
        QFile inPlace(path_);
        if (inPlace.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) {
            if (chunks_->writeInPlace(inPlace) && inPlace.flush()) {
                inPlace.close();
                savedOk = true;
                lastSaveInPlace_ = true;
            } else {
                inPlace.close();
            }
        }
    }
    if (!savedOk) {
        if (!atomicwriter::writeStream(
                path_,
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
                error)) {
            return false;
        }
    }
    sourceDevice_->close();
    sourceDevice_->setFileName(path_);
    chunks_->setIODevice(*sourceDevice_);
    const QFileInfo savedInfo(path_);
    loadedFileSize_ = savedInfo.exists() ? savedInfo.size() : -1;
    loadedFileMtimeMs_ = savedInfo.exists() ? savedInfo.lastModified().toMSecsSinceEpoch() : -1;
    clearEditState();
    refreshLogicalSize();
    return true;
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
    if (!otherDevice_->seek(static_cast<qint64>(otherStartOffset_ + otherLogicalOffset))) {
        return QByteArray();
    }
    return otherDevice_->read(want);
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
    for (int i = 0; i < displayBands_.size(); ++i) {
        const DisplayBand& band = displayBands_.at(i);
        if (displayLine < band.displayStart + band.lineCount) {
            return band.startLine + (displayLine - band.displayStart);
        }
    }
    const DisplayBand& last = displayBands_.last();
    return last.startLine + last.lineCount - 1;
}

quint64 HexViewWidget::toDisplayLine(quint64 logicalLine) const
{
    if (!differencesOnly_ || displayBands_.isEmpty()) {
        return differencesOnly_ ? 0 : logicalLine;
    }
    for (int i = 0; i < displayBands_.size(); ++i) {
        const DisplayBand& band = displayBands_.at(i);
        if (logicalLine < band.startLine) {
            return band.displayStart;
        }
        if (logicalLine - band.startLine < band.lineCount) {
            return band.displayStart + logicalLine - band.startLine;
        }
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
    const int deltaY = event->angleDelta().y();
    if (deltaY == 0) {
        event->ignore();
        return;
    }
    if (event->modifiers() & Qt::ControlModifier) {
        const int step = deltaY > 0 ? 1 : -1;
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
    if ((event->modifiers() & Qt::ControlModifier) && !(event->modifiers() & Qt::AltModifier)) {
        if (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Equal) {
            if (isSignalConnected(QMetaMethod::fromSignal(&HexViewWidget::fontZoomRequested))) {
                emit fontZoomRequested(1);
            } else {
                QFont f = font();
                f.setPointSize(qBound(8, (f.pointSize() > 0 ? f.pointSize() : 10) + 1, 24));
                setFont(f);
            }
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Minus) {
            if (isSignalConnected(QMetaMethod::fromSignal(&HexViewWidget::fontZoomRequested))) {
                emit fontZoomRequested(-1);
            } else {
                QFont f = font();
                f.setPointSize(qBound(8, (f.pointSize() > 0 ? f.pointSize() : 10) - 1, 24));
                setFont(f);
            }
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_0) {
            if (isSignalConnected(QMetaMethod::fromSignal(&HexViewWidget::fontZoomRequested))) {
                emit fontZoomRequested(0);
            } else {
                setFont(apptheme::monoFont());
            }
            event->accept();
            return;
        }
    }
    if (event->matches(QKeySequence::Copy)) {
        if (!path_.isEmpty() && totalLogicalBytes_ > 0) {
            const quint64 target = hasSelection_ ? selectionStart() : firstOffset();
            const quint64 len = hasSelection_
                ? (std::min)(selectionLength(), static_cast<quint64>(65536))
                : static_cast<quint64>(bytesPerLine_);
            const quint64 lineStart = (target / static_cast<quint64>(bytesPerLine_))
                * static_cast<quint64>(bytesPerLine_);
            const QByteArray bytes = hasSelection_
                ? readWindow(path_, startOffset_ + target, static_cast<int>(len), true)
                : readWindow(path_, startOffset_ + lineStart, bytesPerLine_, true);
            if (QClipboard* cb = QApplication::clipboard()) {
                if (asciiColumnActive_ && hasSelection_) {
                    cb->setText(QString::fromLatin1(bytes));
                } else {
                    QStringList tokens;
                    for (char ch : bytes) {
                        tokens.append(QString::number(static_cast<unsigned char>(ch), 16)
                                          .rightJustified(2, QLatin1Char('0')).toUpper());
                    }
                    if (!tokens.isEmpty()) cb->setText(tokens.join(QLatin1Char(' ')));
                }
            }
        }
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Paste) && hasSelection_ && editingEnabled_) {
        if (QClipboard* cb = QApplication::clipboard()) {
            const QString clip = cb->text().trimmed();
            if (!clip.isEmpty()) {
                QByteArray parsed;
                if (!asciiColumnActive_) {
                    QString compact = clip;
                    compact.remove(QLatin1Char(' '));
                    compact.remove(QLatin1Char('\t'));
                    compact.remove(QLatin1Char('\r'));
                    compact.remove(QLatin1Char('\n'));
                    bool allHex = !compact.isEmpty() && (compact.size() % 2 == 0);
                    for (QChar c : compact) {
                        if (!((c >= QLatin1Char('0') && c <= QLatin1Char('9'))
                              || (c >= QLatin1Char('a') && c <= QLatin1Char('f'))
                              || (c >= QLatin1Char('A') && c <= QLatin1Char('F')))) {
                            allHex = false;
                            break;
                        }
                    }
                    if (allHex) parsed = QByteArray::fromHex(compact.toLatin1());
                }
                if (parsed.isEmpty()) parsed = clip.toUtf8();
                if (!parsed.isEmpty()) {
                    const quint64 pos = selectionStart();
                    const quint64 avail = totalLogicalBytes_ > pos ? (totalLogicalBytes_ - pos) : 0;
                    if (avail > 0) {
                        const int n = static_cast<int>((std::min)(avail, static_cast<quint64>(parsed.size())));
                        replaceBytes(pos, parsed.left(n));
                        selectedLogicalOffset_ = (std::min)(pos + static_cast<quint64>(n), totalLogicalBytes_ - 1);
                        selectionAnchorOffset_ = selectedLogicalOffset_;
                        pendingHexNibble_ = -1;
                        emitSelectionChanged();
                    }
                }
            }
        }
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Undo)) {
        undoEdit();
        emitSelectionChanged();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Redo)) {
        redoEdit();
        emitSelectionChanged();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Tab && hasSelection_ && showAsciiColumn_) {
        asciiColumnActive_ = !asciiColumnActive_;
        pendingHexNibble_ = -1;
        viewport()->update();
        event->accept();
        return;
    }
    if (hasSelection_ && availableLogicalBytes() > 0) {
        const quint64 ownCount = availableLogicalBytes();
        const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
        bool moved = false;
        if (event->key() == Qt::Key_Left && selectedLogicalOffset_ > 0) {
            --selectedLogicalOffset_;
            moved = true;
        } else if (event->key() == Qt::Key_Right && selectedLogicalOffset_ + 1 < ownCount) {
            ++selectedLogicalOffset_;
            moved = true;
        } else if (event->key() == Qt::Key_Up) {
            selectedLogicalOffset_ = selectedLogicalOffset_ >= static_cast<quint64>(bytesPerLine_)
                ? selectedLogicalOffset_ - static_cast<quint64>(bytesPerLine_) : 0;
            moved = true;
        } else if (event->key() == Qt::Key_Down) {
            selectedLogicalOffset_ = (std::min)(
                selectedLogicalOffset_ + static_cast<quint64>(bytesPerLine_),
                ownCount - 1);
            moved = true;
        }
        if (moved) {
            if (!shift) selectionAnchorOffset_ = selectedLogicalOffset_;
            pendingHexNibble_ = -1;
            ensureLogicalOffsetVisible(selectedLogicalOffset_);
            viewport()->update();
            emitSelectionChanged();
            event->accept();
            return;
        }
    }
    if (hasSelection_ && editingEnabled_) {
        if (event->key() == Qt::Key_Insert) {
            insertBytes(selectedLogicalOffset_, QByteArray(1, char(0)));
            pendingHexNibble_ = -1;
            emitSelectionChanged();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Delete) {
            const quint64 start = selectionStart();
            const quint64 len = selectionLength();
            removeBytes(start, len);
            if (totalLogicalBytes_ > 0) {
                selectedLogicalOffset_ = (std::min)(start, totalLogicalBytes_ - 1);
                selectionAnchorOffset_ = selectedLogicalOffset_;
            } else {
                hasSelection_ = false;
            }
            pendingHexNibble_ = -1;
            emitSelectionChanged();
            event->accept();
            return;
        }
        if (asciiColumnActive_) {
            const QString txt = event->text();
            if (txt.size() == 1 && txt.at(0).unicode() >= 32 && txt.at(0).unicode() <= 126) {
                replaceByte(selectedLogicalOffset_, static_cast<unsigned char>(txt.at(0).toLatin1()));
                if (selectedLogicalOffset_ + 1 < totalLogicalBytes_) {
                    ++selectedLogicalOffset_;
                    selectionAnchorOffset_ = selectedLogicalOffset_;
                }
                viewport()->update();
                emitSelectionChanged();
                event->accept();
                return;
            }
        } else {
            const QString input = event->text().toUpper();
            if ((input.size() == 1 && input.at(0).isDigit())
                || (input.size() == 1 && input.at(0) >= QLatin1Char('A')
                    && input.at(0) <= QLatin1Char('F'))) {
                const int nibble = input.at(0).isDigit()
                    ? input.at(0).digitValue()
                    : input.at(0).unicode() - QLatin1Char('A').unicode() + 10;
                if (pendingHexNibble_ < 0) {
                    pendingHexNibble_ = nibble;
                    viewport()->update();
                } else {
                    replaceByte(selectedLogicalOffset_,
                                static_cast<unsigned char>((pendingHexNibble_ << 4) | nibble));
                    pendingHexNibble_ = -1;
                    if (selectedLogicalOffset_ + 1 < totalLogicalBytes_) {
                        ++selectedLogicalOffset_;
                        selectionAnchorOffset_ = selectedLogicalOffset_;
                    }
                    viewport()->update();
                    emitSelectionChanged();
                }
                event->accept();
                return;
            }
        }
    }
    quint64 line = firstLine_;
    const quint64 page = (std::max)(static_cast<quint64>(1), visibleLines() - 1);
    if (event->key() == Qt::Key_Up) {
        line = line > 0 ? line - 1 : 0;
    } else if (event->key() == Qt::Key_Down) {
        ++line;
    } else if (event->key() == Qt::Key_PageUp) {
        line = line > page ? line - page : 0;
    } else if (event->key() == Qt::Key_PageDown) {
        line += page;
    } else if (event->key() == Qt::Key_Home) {
        line = 0;
    } else if (event->key() == Qt::Key_End) {
        line = maximumFirstLine();
    } else {
        QAbstractScrollArea::keyPressEvent(event);
        return;
    }
    setFirstLine(line, true);
    event->accept();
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
    if (path_.isEmpty() || totalLogicalBytes_ == 0) {
        return;
    }
    const quint64 target = hasSelection_ ? selectedLogicalOffset_ : firstOffset();
    const quint64 absOff = startOffset_ + target;
    const quint64 lineStart = (target / static_cast<quint64>(bytesPerLine_))
        * static_cast<quint64>(bytesPerLine_);

    QMenu menu(this);
    QAction* copyOff = menu.addAction(QString::fromUtf8("复制当前偏移 (0x%1)").arg(offsetText(absOff)));
    connect(copyOff, &QAction::triggered, this, [this, absOff]() {
        if (QClipboard* cb = QApplication::clipboard()) {
            cb->setText(QStringLiteral("0x") + offsetText(absOff));
        }
    });
    if (hasSelection_) {
        QAction* copyByte = menu.addAction(selectionLength() > 1
            ? QString::fromUtf8("复制选中字节 (%1 字节 Hex)").arg(selectionLength())
            : QString::fromUtf8("复制选中字节 (Hex)"));
        connect(copyByte, &QAction::triggered, this, [this]() {
            const quint64 start = selectionStart();
            const quint64 len = (std::min)(selectionLength(), quint64(65536));
            const QByteArray b = readWindow(path_, startOffset_ + start, len, true);
            if (!b.isEmpty()) {
                QStringList parts;
                parts.reserve(b.size());
                for (char ch : b) {
                    parts.append(QString::number(static_cast<unsigned char>(ch), 16)
                                     .rightJustified(2, QLatin1Char('0')).toUpper());
                }
                if (QClipboard* cb = QApplication::clipboard()) {
                    cb->setText(parts.join(QLatin1Char(' ')));
                }
            }
        });
    }
    QAction* copyLine = menu.addAction(QString::fromUtf8("复制当前行 (Hex + ASCII)"));
    connect(copyLine, &QAction::triggered, this, [this, lineStart]() {
        const QByteArray rowBytes = readWindow(path_, startOffset_ + lineStart, bytesPerLine_, true);
        QStringList hexes;
        QString ascii;
        for (char ch : rowBytes) {
            const unsigned char v = static_cast<unsigned char>(ch);
            hexes.append(QString::number(v, 16).rightJustified(2, QLatin1Char('0')).toUpper());
            ascii.append((v >= 32 && v <= 126) ? QChar(ch) : QLatin1Char('.'));
        }
        const QString line = offsetText(startOffset_ + lineStart)
            + QStringLiteral("  ") + hexes.join(QLatin1Char(' '))
            + QStringLiteral("  ") + ascii;
        if (QClipboard* cb = QApplication::clipboard()) {
            cb->setText(line);
        }
    });
    if (editingEnabled_) {
        menu.addSeparator();
        QAction* undoAct = menu.addAction(QString::fromUtf8("撤销 (Ctrl+Z)"));
        undoAct->setEnabled(canUndoEdit());
        connect(undoAct, &QAction::triggered, this, [this]() { undoEdit(); });
        QAction* redoAct = menu.addAction(QString::fromUtf8("重做 (Ctrl+Y)"));
        redoAct->setEnabled(canRedoEdit());
        connect(redoAct, &QAction::triggered, this, [this]() { redoEdit(); });
    }
    if (editingEnabled_ && hasSelection_) {
        menu.addSeparator();
        if (peerView_) {
            QAction* copyOtherAct = menu.addAction(QString::fromUtf8("复制选中内容到对侧"));
            connect(copyOtherAct, &QAction::triggered, this, &HexViewWidget::copyToOtherRequested);
        }
        QAction* insAct = menu.addAction(QString::fromUtf8("插入 00 字节 (Insert)"));
        connect(insAct, &QAction::triggered, this, [this]() {
            insertBytes(selectedLogicalOffset_, QByteArray(1, char(0)));
        });
        QAction* delAct = menu.addAction(selectionLength() > 1
            ? QString::fromUtf8("删除选中字节 (%1 字节) (Delete)").arg(selectionLength())
            : QString::fromUtf8("删除当前字节 (Delete)"));
        connect(delAct, &QAction::triggered, this, [this]() {
            removeBytes(selectionStart(), selectionLength());
        });
    }
    menu.exec(event->globalPos());
}
