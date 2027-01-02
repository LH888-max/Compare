#include "hexviewwidget.h"
#include "apptheme_tokens.h"
#include "third_party/qhexedit2/chunks.h"
#include "third_party/qhexedit2/commands.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QEvent>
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
      editingEnabled_(true),
      painterCache_(HexViewPainter::createCache())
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
    releaseFileHandle();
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
    loadedFileModified_ = srcInfo.exists() ? srcInfo.lastModified() : QDateTime();
    loadedFileMtimeMs_ = loadedFileModified_.isValid() ? loadedFileModified_.toMSecsSinceEpoch() : -1;

    otherDevice_->close();
    HexViewPainter::invalidateReadCache(painterCache_.get());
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
    HexViewPainter::invalidateReadCache(painterCache_.get());
    loadedFileSize_ = -1;
    loadedFileMtimeMs_ = -1;
    loadedFileModified_ = QDateTime();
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

void HexViewWidget::setBookmarks(const QVector<quint64>& logicalOffsets)
{
    bookmarks_ = logicalOffsets;
    std::sort(bookmarks_.begin(), bookmarks_.end());
    bookmarks_.erase(std::unique(bookmarks_.begin(), bookmarks_.end()), bookmarks_.end());
    viewport()->update();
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

void HexViewWidget::paintEvent(QPaintEvent* event)
{
    HexViewPainter::paint(this, event);
}

void HexViewWidget::resizeEvent(QResizeEvent* event)
{
    QAbstractScrollArea::resizeEvent(event);
    firstLine_ = (std::min)(firstLine_, maximumFirstLine());
    updateScrollBars();
}

void HexViewWidget::changeEvent(QEvent* event)
{
    QAbstractScrollArea::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
        HexViewPainter::invalidateMetrics(painterCache_.get());
        updateScrollBars();
        viewport()->update();
    }
}
