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
#include <QSaveFile>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

int hexCellStep(const QFont& font)
{
    const QFontMetricsF metricsF(font);
    const qreal advance = metricsF.horizontalAdvance(QLatin1Char('0'));
    return qMax(5, static_cast<int>(std::ceil(advance)));
}

int hexBytePitch(int charWidth)
{
    return 2 * charWidth + qMax(4, (charWidth + 1) / 2);
}

int hexAddressGap(int charWidth)
{
    return qMax(8, charWidth);
}

int hexGroupGap(int bytesPerLine, int charWidth)
{
    return bytesPerLine > 8 ? qMax(6, charWidth) : 0;
}

int asciiSeparatorGap(int cellStep)
{
    return qMax(8, cellStep);
}

} // namespace

HexViewWidget::HexViewWidget(QWidget* parent)
    : QAbstractScrollArea(parent),
      startOffset_(0),
      otherStartOffset_(0),
      totalLogicalBytes_(0),
      otherAvailableBytes_(0),
      compareLengthLimit_(0),
      firstLine_(0),
      currentOffset_(0),
      currentLength_(0),
      searchOffset_(0),
      searchLength_(0),
      bytesPerLine_(16),
      differencesOnly_(false),
      sourceDevice_(new QFile(this)),
      otherDevice_(new QFile(this)),
      chunks_(new Chunks(this)),
      undoStack_(new UndoStack(chunks_, this)),
      selectedLogicalOffset_(0),
      hasSelection_(false),
      pendingHexNibble_(-1),
      editingEnabled_(true)
{
    setProperty("bfcZoomTarget", true);
    setFont(apptheme::monoFont());
    setFocusPolicy(Qt::StrongFocus);
    setFrameShape(QFrame::NoFrame);
    verticalScrollBar()->setTracking(true);
    connect(verticalScrollBar(), &QScrollBar::valueChanged,
            this, &HexViewWidget::verticalValueChanged);
    connect(undoStack_, &QUndoStack::indexChanged, this, [this](int) {
        refreshLogicalSize();
        emit editStateChanged(hasEdits());
        updateScrollBars();
        viewport()->update();
        if (peerView_) {
            peerView_->notifyPeerChanged();
        }
    });
    connect(undoStack_, &QUndoStack::cleanChanged, this, [this](bool clean) {
        emit editStateChanged(!clean);
    });
    updateScrollBars();
}

HexViewWidget::~HexViewWidget()
{
    disconnect(undoStack_, 0, this, 0);
    undoStack_->clear();
    if (otherDevice_) {
        otherDevice_->close();
    }
}

void HexViewWidget::setPeerView(HexViewWidget* peer)
{
    peerView_ = peer;
    if (peerView_) {
        if (otherDevice_ && otherDevice_->isOpen()) {
            otherDevice_->close();
        }
        notifyPeerChanged();
    }
}

void HexViewWidget::notifyPeerChanged()
{
    if (peerView_ && peerView_->hasLoadedFile()) {
        otherAvailableBytes_ = peerView_->availableLogicalBytes();
    } else if (peerView_) {
        otherAvailableBytes_ = 0;
    }
    refreshLogicalSize();
    updateScrollBars();
    viewport()->update();
}

bool HexViewWidget::hasLoadedFile() const
{
    return !path_.isEmpty();
}

quint64 HexViewWidget::availableLogicalBytes() const
{
    const qint64 size = chunks_->size();
    quint64 available = size > 0 && startOffset_ < static_cast<quint64>(size)
        ? static_cast<quint64>(size) - startOffset_
        : 0;
    if (compareLengthLimit_ > 0) {
        available = (std::min)(available, compareLengthLimit_);
    }
    return available;
}

void HexViewWidget::setFiles(const QString& path,
                             const QString& otherPath,
                             quint64 startOffset,
                             quint64 otherStartOffset,
                             quint64 compareLength)
{
    path_ = path;
    otherPath_ = otherPath;
    startOffset_ = startOffset;
    otherStartOffset_ = otherStartOffset;
    compareLengthLimit_ = compareLength;
    sourceDevice_->close();
    sourceDevice_->setFileName(path_);
    chunks_->setIODevice(*sourceDevice_);
    const QFileInfo srcInfo(path_);
    loadedFileSize_ = srcInfo.exists() ? srcInfo.size() : -1;
    loadedFileMtimeMs_ = srcInfo.exists() ? srcInfo.lastModified().toMSecsSinceEpoch() : -1;

    otherDevice_->close();
    if (!peerView_ && !otherPath_.isEmpty()) {
        otherDevice_->setFileName(otherPath_);
        otherDevice_->open(QIODevice::ReadOnly);
    }

    if (peerView_ && peerView_->hasLoadedFile()) {
        otherAvailableBytes_ = peerView_->availableLogicalBytes();
    } else {
        const qint64 otherSize = QFileInfo(otherPath_).size();
        otherAvailableBytes_ = otherSize > 0
                && otherStartOffset_ < static_cast<quint64>(otherSize)
            ? static_cast<quint64>(otherSize) - otherStartOffset_
            : 0;
    }
    alignmentSpans_.clear();
    hasAlignmentGaps_ = false;
    totalVisualBytes_ = 0;
    refreshLogicalSize();

    firstLine_ = 0;
    currentLength_ = 0;
    searchLength_ = 0;
    differenceRanges_.clear();
    displayBands_.clear();
    differencesOnly_ = false;
    clearEditState();
    updateScrollBars();
    viewport()->update();
    if (peerView_) {
        peerView_->notifyPeerChanged();
    }
}

void HexViewWidget::clearView()
{
    path_.clear();
    otherPath_.clear();
    sourceDevice_->close();
    otherDevice_->close();
    loadedFileSize_ = -1;
    loadedFileMtimeMs_ = -1;
    totalLogicalBytes_ = 0;
    totalVisualBytes_ = 0;
    otherAvailableBytes_ = 0;
    compareLengthLimit_ = 0;
    firstLine_ = 0;
    currentLength_ = 0;
    searchLength_ = 0;
    differenceRanges_.clear();
    alignmentSpans_.clear();
    hasAlignmentGaps_ = false;
    displayBands_.clear();
    differencesOnly_ = false;
    clearEditState();
    updateScrollBars();
    viewport()->update();
    if (peerView_) {
        peerView_->notifyPeerChanged();
    }
}

void HexViewWidget::setLineBytes(int bytesPerLine)
{
    if (bytesPerLine < 1 || bytesPerLine > 256 || bytesPerLine_ == bytesPerLine) {
        return;
    }
    const quint64 visualOffset = toLogicalLine(firstLine_) * static_cast<quint64>(bytesPerLine_);
    bytesPerLine_ = bytesPerLine;
    rebuildDifferenceBands();
    firstLine_ = visualOffset / static_cast<quint64>(bytesPerLine_);
    if (differencesOnly_) {
        firstLine_ = toDisplayLine(firstLine_);
    }
    updateScrollBars();
    viewport()->update();
}

int HexViewWidget::bytesPerLine() const
{
    return bytesPerLine_;
}

void HexViewWidget::setShowAsciiColumn(bool visible)
{
    if (showAsciiColumn_ == visible) {
        return;
    }
    showAsciiColumn_ = visible;
    if (!showAsciiColumn_) {
        asciiColumnActive_ = false;
    }
    updateScrollBars();
    viewport()->update();
}

bool HexViewWidget::showAsciiColumn() const
{
    return showAsciiColumn_;
}

void HexViewWidget::scrollOffset(quint64 logicalOffset)
{
    const quint64 visual = logicalToVisualOffset(logicalOffset);
    quint64 targetLine = visual / static_cast<quint64>(bytesPerLine_);
    if (differencesOnly_) {
        targetLine = toDisplayLine(targetLine);
    }
    const quint64 pageLines = visibleLines();
    const quint64 first = targetLine > pageLines / 2 ? targetLine - pageLines / 2 : 0;
    setFirstLine(first, true);
}

void HexViewWidget::ensureLogicalOffsetVisible(quint64 logicalOffset)
{
    const quint64 visual = logicalToVisualOffset(logicalOffset);
    quint64 targetLine = visual / static_cast<quint64>(bytesPerLine_);
    if (differencesOnly_) {
        targetLine = toDisplayLine(targetLine);
    }
    const quint64 pageLines = visibleLines();
    const quint64 fullVisible = pageLines > 1 ? pageLines - 1 : 1;
    if (targetLine < firstLine_) {
        setFirstLine(targetLine, true);
    } else if (targetLine >= firstLine_ + fullVisible) {
        const quint64 nextFirst = targetLine + 1 > fullVisible ? targetLine + 1 - fullVisible : 0;
        setFirstLine(nextFirst, true);
    }
}

void HexViewWidget::setFirstOffset(quint64 logicalOffset)
{
    const quint64 visual = logicalToVisualOffset(logicalOffset);
    quint64 line = visual / static_cast<quint64>(bytesPerLine_);
    if (differencesOnly_) {
        line = toDisplayLine(line);
    }
    setFirstLine(line, false);
}

quint64 HexViewWidget::firstOffset() const
{
    const quint64 visual = toLogicalLine(firstLine_) * static_cast<quint64>(bytesPerLine_);
    if (!hasAlignmentGaps_) {
        return visual;
    }
    quint64 logical = 0;
    visualToLogicalOffset(visual, &logical);
    return logical;
}

void HexViewWidget::setFirstVisualLine(quint64 line)
{
    setFirstLine(line, false);
}

quint64 HexViewWidget::firstVisualLine() const
{
    return firstLine_;
}

quint64 HexViewWidget::visibleByteCount() const
{
    if (differencesOnly_ && totalLines() > 0) {
        const quint64 lastDisplayLine = (std::min)(firstLine_ + visibleLines() - 1,
                                                   totalLines() - 1);
        const quint64 firstLogicalLine = toLogicalLine(firstLine_);
        const quint64 lastLogicalLine = toLogicalLine(lastDisplayLine);
        return (lastLogicalLine - firstLogicalLine + 1)
            * static_cast<quint64>(bytesPerLine_);
    }
    return visibleLines() * static_cast<quint64>(bytesPerLine_);
}

void HexViewWidget::setDifferenceRanges(const QVector<QPair<quint64, quint64> >& ranges)
{
    differenceRanges_ = ranges;
    rebuildDifferenceBands();
    firstLine_ = 0;
    updateScrollBars();
    viewport()->update();
}

void HexViewWidget::setAlignmentRanges(const QVector<bincompare::DifferenceRange>& ranges,
                                       quint64 startOffsetA,
                                       quint64 startOffsetB,
                                       bool isRightSide)
{
    alignmentSpans_.clear();
    hasAlignmentGaps_ = false;
    totalVisualBytes_ = 0;

    bool hasLengthDelta = false;
    for (const bincompare::DifferenceRange& d : ranges) {
        if (d.lengthA != d.lengthB) {
            hasLengthDelta = true;
            break;
        }
    }
    if (!hasLengthDelta) {
        updateScrollBars();
        viewport()->update();
        return;
    }

    const quint64 ownAvail = availableLogicalBytes();
    const quint64 peerAvail = peerView_ && peerView_->hasLoadedFile()
        ? peerView_->availableLogicalBytes()
        : otherAvailableBytes_;
    quint64 vis = 0;
    quint64 curOwn = 0;
    quint64 curPeer = 0;
    QVector<QPair<quint64, quint64> > visualDiffs;
    visualDiffs.reserve(ranges.size());

    for (const bincompare::DifferenceRange& d : ranges) {
        if (d.offsetA < startOffsetA || d.offsetB < startOffsetB) {
            continue;
        }
        const quint64 dOwn = isRightSide ? (d.offsetB - startOffsetB) : (d.offsetA - startOffsetA);
        const quint64 dPeer = isRightSide ? (d.offsetA - startOffsetA) : (d.offsetB - startOffsetB);
        const quint64 dOwnLen = isRightSide ? d.lengthB : d.lengthA;
        const quint64 dPeerLen = isRightSide ? d.lengthA : d.lengthB;

        if (dOwn > curOwn || dPeer > curPeer) {
            const quint64 eqOwn = dOwn > curOwn ? (dOwn - curOwn) : 0;
            const quint64 eqPeer = dPeer > curPeer ? (dPeer - curPeer) : 0;
            const quint64 eqVis = (std::max)(eqOwn, eqPeer);
            if (eqVis > 0) {
                alignmentSpans_.append({vis, eqVis, curOwn, eqOwn, curPeer, eqPeer, false});
                vis += eqVis;
                curOwn = dOwn;
                curPeer = dPeer;
            }
        }
        const quint64 diffVis = (std::max)(dOwnLen, dPeerLen);
        if (diffVis > 0) {
            alignmentSpans_.append({vis, diffVis, curOwn, dOwnLen, curPeer, dPeerLen, true});
            visualDiffs.append(qMakePair(vis, diffVis));
            vis += diffVis;
            curOwn += dOwnLen;
            curPeer += dPeerLen;
        }
    }

    const quint64 remOwn = ownAvail > curOwn ? (ownAvail - curOwn) : 0;
    const quint64 remPeer = peerAvail > curPeer ? (peerAvail - curPeer) : 0;
    const quint64 remVis = (std::max)(remOwn, remPeer);
    if (remVis > 0) {
        alignmentSpans_.append({vis, remVis, curOwn, remOwn, curPeer, remPeer, false});
        vis += remVis;
    }

    if (!alignmentSpans_.isEmpty()) {
        hasAlignmentGaps_ = true;
        totalVisualBytes_ = vis;
        differenceRanges_ = visualDiffs;
        rebuildDifferenceBands();
        firstLine_ = (std::min)(firstLine_, maximumFirstLine());
    }
    updateScrollBars();
    viewport()->update();
}

void HexViewWidget::clearAlignmentRanges()
{
    if (!hasAlignmentGaps_ && alignmentSpans_.isEmpty()) {
        return;
    }
    alignmentSpans_.clear();
    hasAlignmentGaps_ = false;
    totalVisualBytes_ = 0;
    rebuildDifferenceBands();
    firstLine_ = (std::min)(firstLine_, maximumFirstLine());
    updateScrollBars();
    viewport()->update();
}

bool HexViewWidget::hasAlignmentGaps() const
{
    return hasAlignmentGaps_;
}

quint64 HexViewWidget::totalVisualBytes() const
{
    return effectiveVisualBytes();
}

int HexViewWidget::findAlignmentSpan(quint64 visualOffset) const
{
    if (alignmentSpans_.isEmpty()) {
        return -1;
    }
    int lo = 0;
    int hi = alignmentSpans_.size() - 1;
    while (lo <= hi) {
        const int mid = lo + (hi - lo) / 2;
        const AlignmentSpan& span = alignmentSpans_.at(mid);
        if (visualOffset < span.visualStart) {
            hi = mid - 1;
        } else if (visualOffset >= span.visualStart + span.visualLength) {
            lo = mid + 1;
        } else {
            return mid;
        }
    }
    return -1;
}

quint64 HexViewWidget::logicalToVisualOffset(quint64 logicalOffset) const
{
    if (!hasAlignmentGaps_ || alignmentSpans_.isEmpty()) {
        return logicalOffset;
    }
    int lo = 0;
    int hi = alignmentSpans_.size() - 1;
    while (lo <= hi) {
        const int mid = lo + (hi - lo) / 2;
        const AlignmentSpan& span = alignmentSpans_.at(mid);
        if (logicalOffset < span.ownStart) {
            hi = mid - 1;
        } else if (logicalOffset >= span.ownStart + span.ownLength) {
            lo = mid + 1;
        } else {
            return span.visualStart + (logicalOffset - span.ownStart);
        }
    }
    // If logicalOffset lands at a zero-length own span (insertion gap on this side),
    // return the first span whose ownStart == logicalOffset.
    for (const AlignmentSpan& span : alignmentSpans_) {
        if (span.ownStart >= logicalOffset) {
            return span.visualStart;
        }
    }
    return totalVisualBytes_;
}

bool HexViewWidget::visualToLogicalOffset(quint64 visualOffset,
                                          quint64* logicalOut,
                                          bool* isGapOut,
                                          quint64* peerLogicalOut,
                                          bool* peerIsGapOut) const
{
    if (!hasAlignmentGaps_ || alignmentSpans_.isEmpty()) {
        const bool inOwn = visualOffset < availableLogicalBytes();
        const bool inPeer = visualOffset < otherAvailableBytes_;
        if (logicalOut) *logicalOut = visualOffset;
        if (isGapOut) *isGapOut = !inOwn;
        if (peerLogicalOut) *peerLogicalOut = visualOffset;
        if (peerIsGapOut) *peerIsGapOut = !inPeer;
        return inOwn;
    }
    const int idx = findAlignmentSpan(visualOffset);
    if (idx < 0) {
        if (logicalOut) *logicalOut = availableLogicalBytes();
        if (isGapOut) *isGapOut = true;
        if (peerLogicalOut) *peerLogicalOut = otherAvailableBytes_;
        if (peerIsGapOut) *peerIsGapOut = true;
        return false;
    }
    const AlignmentSpan& span = alignmentSpans_.at(idx);
    const quint64 delta = visualOffset - span.visualStart;
    const bool ownGap = delta >= span.ownLength;
    const bool peerGap = delta >= span.peerLength;
    if (logicalOut) *logicalOut = span.ownStart + (ownGap ? span.ownLength : delta);
    if (isGapOut) *isGapOut = ownGap;
    if (peerLogicalOut) *peerLogicalOut = span.peerStart + (peerGap ? span.peerLength : delta);
    if (peerIsGapOut) *peerIsGapOut = peerGap;
    return !ownGap;
}

void HexViewWidget::setDifferencesOnly(bool enabled)
{
    if (differencesOnly_ == enabled) {
        return;
    }
    const quint64 visualLine = toLogicalLine(firstLine_);
    differencesOnly_ = enabled;
    firstLine_ = enabled ? toDisplayLine(visualLine) : visualLine;
    updateScrollBars();
    viewport()->update();
    emit firstOffsetChanged(firstOffset());
    emit firstVisualLineChanged(firstLine_);
}

bool HexViewWidget::differencesOnly() const
{
    return differencesOnly_;
}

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
        QSaveFile output(path_);
        if (!output.open(QIODevice::WriteOnly)) {
            if (error) *error = QString::fromUtf8("无法创建临时保存文件：") + output.errorString();
            return false;
        }
        if (!chunks_->write(output)) {
            const QString detail = output.error() != QFileDevice::NoError
                ? output.errorString()
                : QString::fromUtf8("源文件读取不完整或已被外部修改。");
            if (error) *error = QString::fromUtf8("写入临时保存文件失败：") + detail;
            output.cancelWriting();
            return false;
        }
        if (!output.commit()) {
            if (error) *error = QString::fromUtf8("保存文件失败：") + output.errorString();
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
        if (error) *error = QString::fromUtf8("动态重比快照路径为空。");
        return false;
    }
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly)) {
        if (error) *error = QString::fromUtf8("无法创建动态重比快照：") + output.errorString();
        return false;
    }
    if (!chunks_->write(output)) {
        const QString detail = output.error() != QFileDevice::NoError
            ? output.errorString()
            : QString::fromUtf8("源文件读取不完整或已被外部修改。");
        if (error) *error = QString::fromUtf8("写入动态重比快照失败：") + detail;
        output.cancelWriting();
        return false;
    }
    if (!output.commit()) {
        if (error) *error = QString::fromUtf8("完成动态重比快照失败：") + output.errorString();
        return false;
    }
    return true;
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

void HexViewWidget::paintEvent(QPaintEvent*)
{
    QPainter painter(viewport());
    const QPalette currentPalette = viewport()->palette();
    const QColor backgroundColor = currentPalette.color(QPalette::Base);
    const QColor textColor = currentPalette.color(QPalette::Text);
    const QColor mutedTextColor = currentPalette.color(QPalette::PlaceholderText);
    painter.fillRect(viewport()->rect(), backgroundColor);
    painter.setFont(font());

    if (path_.isEmpty() || effectiveVisualBytes() == 0) {
        painter.setPen(mutedTextColor);
        painter.drawText(QRect(12, 12, viewport()->width() - 24, 40),
                         Qt::AlignLeft | Qt::AlignTop,
                         QString::fromUtf8("请选择文件并开始比对"));
        return;
    }

    const QFontMetrics metrics(font());
    const int charWidth = hexCellStep(font());
    const int lineHeight = (std::max)(16, metrics.height() + 3);
    const int lines = static_cast<int>((std::min)(visibleLines(),
                                                   static_cast<quint64>((std::numeric_limits<int>::max)())));
    const quint64 firstVisual = toLogicalLine(firstLine_) * static_cast<quint64>(bytesPerLine_);
    const quint64 requested64 = static_cast<quint64>(lines) * static_cast<quint64>(bytesPerLine_);
    const int requested = requested64 > static_cast<quint64>((std::numeric_limits<int>::max)())
        ? (std::numeric_limits<int>::max)()
        : static_cast<int>(requested64);
    const QByteArray bulkBytes = (!hasAlignmentGaps_ && !differencesOnly_)
        ? readOwnLogical(firstVisual, requested)
        : QByteArray();
    const QByteArray bulkOtherBytes = (!hasAlignmentGaps_ && !differencesOnly_)
        ? readOtherLogical(firstVisual, requested)
        : QByteArray();
    const int digits = offsetDigits();
    const int scrollX = horizontalScrollBar()->value();
    const int offsetX = 6 - scrollX;
    const int bytePitch = hexBytePitch(charWidth);
    const int hexX = offsetX + digits * charWidth + hexAddressGap(charWidth);
    const int groupGap = hexGroupGap(bytesPerLine_, charWidth);
    const int sepGap = asciiSeparatorGap(charWidth);
    const int dividerX = hexX + bytesPerLine_ * bytePitch + groupGap + sepGap / 2;
    const int asciiX = dividerX + (sepGap + 1) / 2;

    const bool dark = backgroundColor.lightnessF() < 0.5;
    const QColor editBg = dark ? QColor(28, 58, 92) : QColor(202, 228, 255);
    const QColor searchBg = dark ? QColor(66, 54, 20) : QColor(254, 243, 199);
    const QColor diffBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor currentDiffBg = dark ? diffBg.lighter(130) : diffBg.darker(108);
    const QColor currentFocusBg = apptheme::accentSoftColor(dark);
    const QColor missingBg = dark ? QColor(36, 26, 30) : QColor(253, 244, 245);
    const QColor gapBg = dark ? QColor(34, 42, 54) : QColor(238, 242, 248);
    const QColor diffFg = dark ? QColor(252, 165, 165) : QColor(185, 28, 28);
    const QColor hiFg = dark ? QColor(240, 246, 252) : QColor(30, 41, 59);
    const QColor selectBorder = apptheme::accentColor(dark);
    QColor focusEdge = selectBorder;
    focusEdge.setAlpha(140);
    const QColor multiSelBg = dark ? QColor(36, 72, 118, 160) : QColor(186, 220, 255, 180);

    if (showAsciiColumn_) {
        painter.setPen(currentPalette.color(QPalette::Mid));
        painter.drawLine(dividerX, 0, dividerX, viewport()->height());
    }
    if (bytesPerLine_ > 8) {
        const int midGroupX = hexX + 8 * bytePitch + groupGap / 2;
        painter.setPen(QColor(148, 163, 184, 55));
        painter.drawLine(midGroupX, 0, midGroupX, viewport()->height());
    }

    const quint64 visualLimit = effectiveVisualBytes();
    const quint64 selStart = selectionStart();
    const quint64 selEnd = selectionEnd();

    for (int line = 0; line < lines; ++line) {
        const quint64 displayLine = firstLine_ + static_cast<quint64>(line);
        if (displayLine >= totalLines()) {
            break;
        }
        const quint64 visualRow = toLogicalLine(displayLine)
            * static_cast<quint64>(bytesPerLine_);
        if (visualRow >= visualLimit) {
            break;
        }
        if (differencesOnly_ && line > 0) {
            const quint64 previousLogicalLine = toLogicalLine(displayLine - 1);
            if (visualRow / static_cast<quint64>(bytesPerLine_) > previousLogicalLine + 1) {
                painter.setPen(QColor(155, 162, 170));
                painter.drawLine(0, line * lineHeight, viewport()->width(), line * lineHeight);
            }
        }
        const int baseline = line * lineHeight + metrics.ascent() + 2;

        if (!hasAlignmentGaps_) {
            const QByteArray visibleBytes = differencesOnly_
                ? readOwnLogical(visualRow, bytesPerLine_)
                : bulkBytes;
            const QByteArray visibleOtherBytes = differencesOnly_
                ? readOtherLogical(visualRow, bytesPerLine_)
                : bulkOtherBytes;
            const int lineBase = differencesOnly_ ? 0 : line * bytesPerLine_;
            const quint64 absolute = startOffset_ + visualRow;
            const QString address = offsetText(absolute).rightJustified(digits, QLatin1Char('0'));
            painter.setPen(mutedTextColor);
            painter.drawText(offsetX, baseline, address);

            for (int column = 0; column < bytesPerLine_; ++column) {
                const int index = lineBase + column;
                const bool hasByte = index < visibleBytes.size();
                const bool hasOther = index < visibleOtherBytes.size();
                const unsigned char value = hasByte
                    ? static_cast<unsigned char>(visibleBytes.at(index))
                    : 0;
                const unsigned char otherValue = hasOther
                    ? static_cast<unsigned char>(visibleOtherBytes.at(index))
                    : 0;
                const bool different = hasByte != hasOther || (hasByte && value != otherValue);
                const quint64 logicalByte = visualRow + static_cast<quint64>(column);
                const quint64 absoluteByte = absolute + static_cast<quint64>(column);
                const bool current = currentLength_ > 0
                    && logicalByte >= currentOffset_
                    && logicalByte - currentOffset_ < currentLength_;
                const bool search = searchLength_ > 0
                    && absoluteByte >= searchOffset_
                    && absoluteByte - searchOffset_ < searchLength_;
                const bool edited = hasByte && byteEdited(logicalByte);
                const bool selected = hasByte && hasSelection_ && logicalByte >= selStart && logicalByte <= selEnd;
                const bool isCursor = hasByte && hasSelection_ && logicalByte == selectedLogicalOffset_;
                const int gap = column >= 8 ? groupGap : 0;
                const int x = hexX + column * bytePitch + gap;
                const QRect tokenRect(x - 1, line * lineHeight, 2 * charWidth + 2, lineHeight);

                if (!hasByte) {
                    if (different) painter.fillRect(tokenRect, missingBg);
                } else if (selected && selectionLength() > 1) {
                    painter.fillRect(tokenRect, multiSelBg);
                } else if (edited) {
                    painter.fillRect(tokenRect, editBg);
                } else if (search) {
                    painter.fillRect(tokenRect, searchBg);
                } else if (current && different) {
                    painter.fillRect(tokenRect, currentDiffBg);
                } else if (different) {
                    painter.fillRect(tokenRect, diffBg);
                } else if (current) {
                    painter.fillRect(tokenRect, currentFocusBg);
                }

                if (hasByte && current) {
                    painter.setPen(focusEdge);
                    painter.drawLine(tokenRect.topLeft(), tokenRect.topRight());
                    painter.drawLine(tokenRect.bottomLeft(), tokenRect.bottomRight());
                }

                const bool highlighted = hasByte && (edited || search || current || different);
                painter.setPen(hasByte
                    ? (different ? diffFg : (highlighted ? hiFg : textColor))
                    : mutedTextColor);
                const QString token = hasByte
                    ? QString::number(value, 16).rightJustified(2, QLatin1Char('0')).toUpper()
                    : QStringLiteral("--");
                painter.drawText(QRect(x, line * lineHeight, 2 * charWidth, lineHeight),
                                 Qt::AlignHCenter | Qt::AlignVCenter,
                                 token);
                if (isCursor) {
                    painter.setPen(QPen(selectBorder, asciiColumnActive_ ? 1 : 2));
                    painter.drawRect(tokenRect.adjusted(0, 0, -1, -1));
                }

                if (showAsciiColumn_) {
                    const int asciiCellX = asciiX + column * charWidth;
                    const QRect asciiRect(asciiCellX, line * lineHeight, charWidth, lineHeight);
                    if (!hasByte) {
                        if (different) painter.fillRect(asciiRect, missingBg);
                    } else if (selected && selectionLength() > 1) {
                        painter.fillRect(asciiRect, multiSelBg);
                    } else if (edited) {
                        painter.fillRect(asciiRect, editBg);
                    } else if (search) {
                        painter.fillRect(asciiRect, searchBg);
                    } else if (current && different) {
                        painter.fillRect(asciiRect, currentDiffBg);
                    } else if (different) {
                        painter.fillRect(asciiRect, diffBg);
                    } else if (current) {
                        painter.fillRect(asciiRect, currentFocusBg);
                    }
                    if (hasByte && current) {
                        painter.setPen(focusEdge);
                        painter.drawLine(asciiRect.topLeft(), asciiRect.topRight());
                        painter.drawLine(asciiRect.bottomLeft(), asciiRect.bottomRight());
                    }
                    painter.setPen(hasByte
                        ? (different ? diffFg : (highlighted ? hiFg : textColor))
                        : mutedTextColor);
                    const QChar ascii = hasByte && value >= 32 && value <= 126
                        ? QChar(static_cast<char>(value))
                        : QLatin1Char('.');
                    painter.drawText(asciiRect, Qt::AlignHCenter | Qt::AlignVCenter, QString(ascii));
                    if (isCursor) {
                        painter.setPen(QPen(selectBorder, asciiColumnActive_ ? 2 : 1));
                        painter.drawRect(asciiRect.adjusted(0, 0, -1, -1));
                    }
                }
            }
            continue;
        }

        // Virtual-gap aligned rendering path
        bool rowHasOwnAddress = false;
        quint64 rowFirstOwnLogical = 0;
        struct SlotInfo {
            bool inRange = false;
            bool ownGap = true;
            bool peerGap = true;
            quint64 ownLogical = 0;
            quint64 peerLogical = 0;
        };
        QVector<SlotInfo> rowSlots(bytesPerLine_);
        quint64 minOwn = (std::numeric_limits<quint64>::max)();
        quint64 maxOwn = 0;
        quint64 minPeer = (std::numeric_limits<quint64>::max)();
        quint64 maxPeer = 0;
        for (int column = 0; column < bytesPerLine_; ++column) {
            const quint64 vSlot = visualRow + static_cast<quint64>(column);
            if (vSlot >= visualLimit) break;
            SlotInfo& slot = rowSlots[column];
            slot.inRange = true;
            visualToLogicalOffset(vSlot, &slot.ownLogical, &slot.ownGap,
                                  &slot.peerLogical, &slot.peerGap);
            if (!slot.ownGap) {
                if (!rowHasOwnAddress) {
                    rowHasOwnAddress = true;
                    rowFirstOwnLogical = slot.ownLogical;
                }
                if (slot.ownLogical < minOwn) minOwn = slot.ownLogical;
                if (slot.ownLogical > maxOwn) maxOwn = slot.ownLogical;
            }
            if (!slot.peerGap) {
                if (slot.peerLogical < minPeer) minPeer = slot.peerLogical;
                if (slot.peerLogical > maxPeer) maxPeer = slot.peerLogical;
            }
        }
        const QByteArray rowOwnBuf = minOwn <= maxOwn
            ? readOwnLogical(minOwn, static_cast<int>(maxOwn - minOwn + 1))
            : QByteArray();
        const QByteArray rowPeerBuf = minPeer <= maxPeer
            ? readOtherLogical(minPeer, static_cast<int>(maxPeer - minPeer + 1))
            : QByteArray();

        const QString address = rowHasOwnAddress
            ? offsetText(startOffset_ + rowFirstOwnLogical).rightJustified(digits, QLatin1Char('0'))
            : QString(digits, QChar(0x00B7));
        painter.setPen(mutedTextColor);
        painter.drawText(offsetX, baseline, address);

        for (int column = 0; column < bytesPerLine_; ++column) {
            const SlotInfo& slot = rowSlots.at(column);
            const bool hasByte = slot.inRange && !slot.ownGap
                && slot.ownLogical >= minOwn
                && (slot.ownLogical - minOwn) < static_cast<quint64>(rowOwnBuf.size());
            const bool hasOther = slot.inRange && !slot.peerGap
                && slot.peerLogical >= minPeer
                && (slot.peerLogical - minPeer) < static_cast<quint64>(rowPeerBuf.size());
            const bool isVirtualGap = slot.inRange && slot.ownGap && hasOther;
            const unsigned char value = hasByte
                ? static_cast<unsigned char>(rowOwnBuf.at(static_cast<int>(slot.ownLogical - minOwn)))
                : 0;
            const unsigned char otherValue = hasOther
                ? static_cast<unsigned char>(rowPeerBuf.at(static_cast<int>(slot.peerLogical - minPeer)))
                : 0;
            const bool different = hasByte != hasOther || (hasByte && value != otherValue);
            const quint64 logicalByte = slot.ownLogical;
            const quint64 absoluteByte = startOffset_ + logicalByte;
            const bool current = hasByte && currentLength_ > 0
                && logicalByte >= currentOffset_
                && logicalByte - currentOffset_ < currentLength_;
            const bool search = hasByte && searchLength_ > 0
                && absoluteByte >= searchOffset_
                && absoluteByte - searchOffset_ < searchLength_;
            const bool edited = hasByte && byteEdited(logicalByte);
            const bool selected = hasByte && hasSelection_ && logicalByte >= selStart && logicalByte <= selEnd;
            const bool isCursor = hasByte && hasSelection_ && logicalByte == selectedLogicalOffset_;
            const int gap = column >= 8 ? groupGap : 0;
            const int x = hexX + column * bytePitch + gap;
            const QRect tokenRect(x - 1, line * lineHeight, 2 * charWidth + 2, lineHeight);

            if (isVirtualGap) {
                painter.fillRect(tokenRect, gapBg);
            } else if (!hasByte) {
                if (different) painter.fillRect(tokenRect, missingBg);
            } else if (selected && selectionLength() > 1) {
                painter.fillRect(tokenRect, multiSelBg);
            } else if (edited) {
                painter.fillRect(tokenRect, editBg);
            } else if (search) {
                painter.fillRect(tokenRect, searchBg);
            } else if (current && different) {
                painter.fillRect(tokenRect, currentDiffBg);
            } else if (different) {
                painter.fillRect(tokenRect, diffBg);
            } else if (current) {
                painter.fillRect(tokenRect, currentFocusBg);
            }

            if (hasByte && current) {
                painter.setPen(focusEdge);
                painter.drawLine(tokenRect.topLeft(), tokenRect.topRight());
                painter.drawLine(tokenRect.bottomLeft(), tokenRect.bottomRight());
            }

            const bool highlighted = hasByte && (edited || search || current || different);
            painter.setPen(hasByte
                ? (different ? diffFg : (highlighted ? hiFg : textColor))
                : mutedTextColor);
            const QString token = hasByte
                ? QString::number(value, 16).rightJustified(2, QLatin1Char('0')).toUpper()
                : (isVirtualGap ? QString::fromUtf8("··") : QStringLiteral("--"));
            painter.drawText(QRect(x, line * lineHeight, 2 * charWidth, lineHeight),
                             Qt::AlignHCenter | Qt::AlignVCenter,
                             token);
            if (isCursor) {
                painter.setPen(QPen(selectBorder, asciiColumnActive_ ? 1 : 2));
                painter.drawRect(tokenRect.adjusted(0, 0, -1, -1));
            }

            if (showAsciiColumn_) {
                const int asciiCellX = asciiX + column * charWidth;
                const QRect asciiRect(asciiCellX, line * lineHeight, charWidth, lineHeight);
                if (isVirtualGap) {
                    painter.fillRect(asciiRect, gapBg);
                } else if (!hasByte) {
                    if (different) painter.fillRect(asciiRect, missingBg);
                } else if (selected && selectionLength() > 1) {
                    painter.fillRect(asciiRect, multiSelBg);
                } else if (edited) {
                    painter.fillRect(asciiRect, editBg);
                } else if (search) {
                    painter.fillRect(asciiRect, searchBg);
                } else if (current && different) {
                    painter.fillRect(asciiRect, currentDiffBg);
                } else if (different) {
                    painter.fillRect(asciiRect, diffBg);
                } else if (current) {
                    painter.fillRect(asciiRect, currentFocusBg);
                }
                if (hasByte && current) {
                    painter.setPen(focusEdge);
                    painter.drawLine(asciiRect.topLeft(), asciiRect.topRight());
                    painter.drawLine(asciiRect.bottomLeft(), asciiRect.bottomRight());
                }
                painter.setPen(hasByte
                    ? (different ? diffFg : (highlighted ? hiFg : textColor))
                    : mutedTextColor);
                const QChar ascii = hasByte
                    ? ((value >= 32 && value <= 126) ? QChar(static_cast<char>(value)) : QLatin1Char('.'))
                    : (isVirtualGap ? QLatin1Char(' ') : QLatin1Char('.'));
                painter.drawText(asciiRect, Qt::AlignHCenter | Qt::AlignVCenter, QString(ascii));
                if (isCursor) {
                    painter.setPen(QPen(selectBorder, asciiColumnActive_ ? 2 : 1));
                    painter.drawRect(asciiRect.adjusted(0, 0, -1, -1));
                }
            }
        }
    }
}

void HexViewWidget::resizeEvent(QResizeEvent* event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateScrollBars();
}

void HexViewWidget::changeEvent(QEvent* event)
{
    QAbstractScrollArea::changeEvent(event);
    if (event && event->type() == QEvent::FontChange) {
        updateScrollBars();
        viewport()->update();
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
    const int charWidth = hexCellStep(font());
    const int lineHeight = (std::max)(16, metrics.height() + 3);
    const quint64 displayLine = firstLine_ + static_cast<quint64>(qMax(0, pos.y()) / lineHeight);
    if (displayLine >= totalLines()) return false;
    const int contentX = pos.x() + horizontalScrollBar()->value();
    const int bytePitch = hexBytePitch(charWidth);
    const int hexX = 6 + offsetDigits() * charWidth + hexAddressGap(charWidth);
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
        QAction* copyByte = menu.addAction(QString::fromUtf8("复制选中字节 (Hex)"));
        connect(copyByte, &QAction::triggered, this, [this, target]() {
            const QByteArray b = readWindow(path_, startOffset_ + target, 1, true);
            if (!b.isEmpty()) {
                if (QClipboard* cb = QApplication::clipboard()) {
                    cb->setText(QString::number(static_cast<unsigned char>(b.at(0)), 16)
                                    .rightJustified(2, QLatin1Char('0')).toUpper());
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
        QAction* delAct = menu.addAction(QString::fromUtf8("删除当前字节 (Delete)"));
        connect(delAct, &QAction::triggered, this, [this]() {
            removeBytes(selectedLogicalOffset_, 1);
        });
    }
    menu.exec(event->globalPos());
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
    const int lineHeight = (std::max)(16, QFontMetrics(font()).height() + 3);
    return static_cast<quint64>((std::max)(1, viewport()->height() / lineHeight + 1));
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
    const int hexWidth = 12 + offsetDigits() * charWidth + hexAddressGap(charWidth)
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
