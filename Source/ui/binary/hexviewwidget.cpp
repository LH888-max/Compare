#include "hexviewwidget.h"
#include "apptheme.h"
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

namespace {

struct PaintPalette {
    QColor textColor;
    QColor mutedTextColor;
    QColor editBg;
    QColor searchBg;
    QColor diffBg;
    QColor currentDiffBg;
    QColor currentFocusBg;
    QColor missingBg;
    QColor gapBg;
    QColor diffFg;
    QColor hiFg;
    QColor selectBorder;
    QColor focusEdge;
    QColor multiSelBg;
    QColor bookmarkColor;
};

struct CellState {
    bool hasByte = false;
    bool isVirtualGap = false;
    bool different = false;
    bool current = false;
    bool search = false;
    bool edited = false;
    bool selected = false;
    bool multiSelected = false;
    bool isCursor = false;
    bool isBookmarked = false;
    bool showPendingNibble = false;
    int pendingNibble = -1;
    bool asciiColumnActive = false;
    unsigned char value = 0;
};

bool hasBookmarkAt(const QVector<quint64>& bookmarks, quint64 logicalOffset)
{
    return std::binary_search(bookmarks.constBegin(), bookmarks.constEnd(), logicalOffset);
}

const QString& hexByteLookup(unsigned char v)
{
    static const QVector<QString> kTable = []() {
        QVector<QString> t;
        t.reserve(256);
        static constexpr char kHex[] = "0123456789ABCDEF";
        for (int i = 0; i < 256; ++i) {
            QChar chars[2] = {QLatin1Char(kHex[(i >> 4) & 0xF]), QLatin1Char(kHex[i & 0xF])};
            t.append(QString(chars, 2));
        }
        return t;
    }();
    return kTable.at(v);
}

QColor resolveCellBg(const CellState& cell, const PaintPalette& pal)
{
    if (cell.showPendingNibble) return pal.editBg;
    if (cell.isVirtualGap) return pal.gapBg;
    if (!cell.hasByte) return cell.different ? pal.missingBg : QColor();
    if (cell.selected && cell.multiSelected) return pal.multiSelBg;
    if (cell.edited) return pal.editBg;
    if (cell.search) return pal.searchBg;
    if (cell.current && cell.different) return pal.currentDiffBg;
    if (cell.different) return pal.diffBg;
    if (cell.current) return pal.currentFocusBg;
    return QColor();
}

void paintRowBackgroundRuns(QPainter& painter,
                            int rowY,
                            int lineHeight,
                            int charWidth,
                            int hexX,
                            int bytePitch,
                            int groupGap,
                            int asciiX,
                            bool showAsciiColumn,
                            const QVector<CellState>& rowCells,
                            const PaintPalette& pal)
{
    const int n = rowCells.size();
    // 1. Merged contiguous hex background runs (split across the 8-byte group gap if present).
    int col = 0;
    while (col < n) {
        const QColor bg = resolveCellBg(rowCells.at(col), pal);
        if (!bg.isValid()) {
            ++col;
            continue;
        }
        const int runStart = col;
        const int halfLimit = (col < 8 && groupGap > 0) ? qMin(8, n) : n;
        ++col;
        while (col < halfLimit && resolveCellBg(rowCells.at(col), pal) == bg) {
            ++col;
        }
        const int gap = runStart >= 8 ? groupGap : 0;
        const int x0 = hexX + runStart * bytePitch + gap - 1;
        const int x1 = hexX + (col - 1) * bytePitch + gap + 2 * charWidth + 1;
        painter.fillRect(QRect(x0, rowY, x1 - x0, lineHeight), bg);
    }

    // 2. Merged contiguous ASCII background runs.
    if (showAsciiColumn) {
        col = 0;
        while (col < n) {
            const QColor bg = resolveCellBg(rowCells.at(col), pal);
            if (!bg.isValid()) {
                ++col;
                continue;
            }
            const int runStart = col;
            ++col;
            while (col < n && resolveCellBg(rowCells.at(col), pal) == bg) {
                ++col;
            }
            painter.fillRect(QRect(asciiX + runStart * charWidth, rowY,
                                   (col - runStart) * charWidth, lineHeight), bg);
        }
    }

    // 3. Focus edges for current-diff cells.
    painter.setPen(pal.focusEdge);
    for (int i = 0; i < n; ++i) {
        const CellState& c = rowCells.at(i);
        if (!c.hasByte || !c.current) continue;
        const int gap = i >= 8 ? groupGap : 0;
        const int cellX = hexX + i * bytePitch + gap;
        const QRect hr(cellX - 1, rowY, 2 * charWidth + 2, lineHeight);
        painter.drawLine(hr.topLeft(), hr.topRight());
        painter.drawLine(hr.bottomLeft(), hr.bottomRight());
        if (showAsciiColumn) {
            const QRect ar(asciiX + i * charWidth, rowY, charWidth, lineHeight);
            painter.drawLine(ar.topLeft(), ar.topRight());
            painter.drawLine(ar.bottomLeft(), ar.bottomRight());
        }
    }
}

void paintHexAndAsciiForeground(QPainter& painter,
                                int rowY,
                                int lineHeight,
                                int charWidth,
                                int hexCellX,
                                int asciiCellX,
                                bool showAsciiColumn,
                                const CellState& cell,
                                const PaintPalette& pal)
{
    static const QString kGapToken = QString::fromUtf8("··");
    static const QString kMissingToken = QStringLiteral("--");

    const QRect tokenRect(hexCellX - 1, rowY, 2 * charWidth + 2, lineHeight);
    const bool highlighted = cell.hasByte
        && (cell.edited || cell.search || cell.current || cell.different);
    const QColor fg = cell.hasByte
        ? (cell.different ? pal.diffFg : (highlighted ? pal.hiFg : pal.textColor))
        : pal.mutedTextColor;

    painter.setPen(cell.showPendingNibble ? pal.selectBorder : fg);
    if (cell.showPendingNibble) {
        const QString pending = hexByteLookup(static_cast<unsigned char>(cell.pendingNibble & 0xF)).right(1)
            + QLatin1Char('_');
        painter.drawText(QRect(hexCellX, rowY, 2 * charWidth, lineHeight),
                         Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                         pending);
    } else {
        const QString& token = cell.hasByte
            ? hexByteLookup(cell.value)
            : (cell.isVirtualGap ? kGapToken : kMissingToken);
        painter.drawText(QRect(hexCellX, rowY, 2 * charWidth, lineHeight),
                         Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                         token);
    }

    if (cell.hasByte && cell.isBookmarked) {
        painter.fillRect(QRect(tokenRect.left() + 1, tokenRect.bottom() - 2,
                               tokenRect.width() - 2, 2),
                         pal.bookmarkColor);
    }
    if (cell.isCursor) {
        painter.setPen(QPen(pal.selectBorder, cell.asciiColumnActive ? 1 : 2));
        painter.drawRect(tokenRect.adjusted(0, 0, -1, -1));
    }

    if (showAsciiColumn) {
        const QRect asciiRect(asciiCellX, rowY, charWidth, lineHeight);
        painter.setPen(fg);
        const QChar ascii = cell.hasByte
            ? ((cell.value >= 32 && cell.value <= 126) ? QChar(static_cast<char>(cell.value))
                                                       : QLatin1Char('.'))
            : (cell.isVirtualGap ? QChar(0x00B7) : QLatin1Char(' '));
        painter.drawText(asciiRect,
                         Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                         QStringView(&ascii, 1).toString());
        if (cell.isCursor) {
            painter.setPen(QPen(pal.selectBorder, cell.asciiColumnActive ? 2 : 1));
            painter.drawRect(asciiRect.adjusted(0, 0, -1, -1));
        }
    }
}

} // namespace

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
    const int lineHeight = hexLineHeight(metrics);
    const int headerH = hexHeaderHeight(metrics);
    const int bookmarkMargin = hexBookmarkMargin(charWidth);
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
    const int bookmarkX = 4 - scrollX;
    const int offsetX = 6 + bookmarkMargin - scrollX;
    const int bytePitch = hexBytePitch(charWidth);
    const int hexX = offsetX + digits * charWidth + hexAddressGap(charWidth);
    const int groupGap = hexGroupGap(bytesPerLine_, charWidth);
    const int sepGap = asciiSeparatorGap(charWidth);
    const int dividerX = hexX + bytesPerLine_ * bytePitch + groupGap + sepGap / 2;
    const int asciiX = dividerX + (sepGap + 1) / 2;

    const bool dark = apptheme::isDarkColor(backgroundColor);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    auto tintOverSurface = [&](const QColor& c, int alpha) {
        return apptheme::blendOver(QColor(c.red(), c.green(), c.blue(), alpha), tk.surface);
    };
    PaintPalette pal;
    pal.textColor = textColor;
    pal.mutedTextColor = mutedTextColor;
    pal.editBg = tintOverSurface(tk.accent, dark ? 72 : 44);
    pal.searchBg = tintOverSurface(tk.warning, dark ? 76 : 52);
    pal.diffBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    pal.currentDiffBg = apptheme::accentSoftColor(dark);
    pal.currentFocusBg = apptheme::accentSoftColor(dark);
    pal.missingBg = tintOverSurface(tk.danger, dark ? 38 : 22);
    pal.gapBg = tk.sunken;
    pal.diffFg = tk.dangerText;
    pal.hiFg = tk.textPrimary;
    pal.selectBorder = tk.accent;
    pal.focusEdge = pal.selectBorder;
    pal.focusEdge.setAlpha(140);
    pal.multiSelBg = QColor(tk.accent.red(), tk.accent.green(), tk.accent.blue(), dark ? 92 : 56);
    pal.bookmarkColor = apptheme::bookmarkColor(dark);

    // Column header bar (偏移 | 00 01 ... 0F | ASCII)
    painter.fillRect(QRect(0, 0, viewport()->width(), headerH), tk.canvas);
    painter.setPen(mutedTextColor);
    painter.drawText(QRect(offsetX, 0, digits * charWidth, headerH),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QString::fromUtf8("偏移"));
    for (int col = 0; col < bytesPerLine_; ++col) {
        const int gap = col >= 8 ? groupGap : 0;
        const int colX = hexX + col * bytePitch + gap;
        painter.drawText(QRect(colX, 0, 2 * charWidth, headerH),
                         Qt::AlignHCenter | Qt::AlignVCenter,
                         hexByteLookup(static_cast<unsigned char>(col & 0xFF)));
    }
    if (showAsciiColumn_) {
        painter.drawText(QRect(asciiX, 0, bytesPerLine_ * charWidth, headerH),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("ASCII"));
    }
    painter.setPen(currentPalette.color(QPalette::Mid));
    painter.drawLine(0, headerH - 1, viewport()->width(), headerH - 1);

    if (showAsciiColumn_) {
        painter.setPen(currentPalette.color(QPalette::Mid));
        painter.drawLine(dividerX, headerH, dividerX, viewport()->height());
    }
    if (bytesPerLine_ > 8) {
        const int midGroupX = hexX + 8 * bytePitch + groupGap / 2;
        painter.setPen(tk.border);
        painter.drawLine(midGroupX, headerH, midGroupX, viewport()->height());
    }

    const quint64 visualLimit = effectiveVisualBytes();
    const quint64 selStart = selectionStart();
    const quint64 selEnd = selectionEnd();
    const bool multiSel = selectionLength() > 1;

    for (int line = 0; line < lines; ++line) {
        const quint64 displayLine = firstLine_ + static_cast<quint64>(line);
        if (displayLine >= totalLines()) break;
        const quint64 visualRow = toLogicalLine(displayLine) * static_cast<quint64>(bytesPerLine_);
        if (visualRow >= visualLimit) break;

        const int rowY = headerH + line * lineHeight;
        if (differencesOnly_ && line > 0) {
            const quint64 previousLogicalLine = toLogicalLine(displayLine - 1);
            if (visualRow / static_cast<quint64>(bytesPerLine_) > previousLogicalLine + 1) {
                painter.setPen(tk.borderStrong);
                painter.drawLine(0, rowY, viewport()->width(), rowY);
            }
        }
        const int baseline = rowY + metrics.ascent() + 2;

        QString address;
        bool rowBookmarked = false;
        QVector<CellState> rowCells(bytesPerLine_);

        if (!hasAlignmentGaps_) {
            const QByteArray visibleBytes = differencesOnly_
                ? readOwnLogical(visualRow, bytesPerLine_)
                : bulkBytes;
            const QByteArray visibleOtherBytes = differencesOnly_
                ? readOtherLogical(visualRow, bytesPerLine_)
                : bulkOtherBytes;
            const int lineBase = differencesOnly_ ? 0 : line * bytesPerLine_;
            const quint64 absolute = startOffset_ + visualRow;
            address = offsetText(absolute).rightJustified(digits, QLatin1Char('0'));

            for (int column = 0; column < bytesPerLine_; ++column) {
                const int index = lineBase + column;
                const bool hasByte = index < visibleBytes.size();
                const bool hasOther = index < visibleOtherBytes.size();
                const unsigned char value = hasByte ? static_cast<unsigned char>(visibleBytes.at(index)) : 0;
                const unsigned char otherValue = hasOther ? static_cast<unsigned char>(visibleOtherBytes.at(index)) : 0;
                const quint64 logicalByte = visualRow + static_cast<quint64>(column);
                const quint64 absoluteByte = absolute + static_cast<quint64>(column);

                CellState& cell = rowCells[column];
                cell.hasByte = hasByte;
                cell.value = value;
                cell.different = hasByte != hasOther || (hasByte && value != otherValue);
                cell.current = currentLength_ > 0 && logicalByte >= currentOffset_
                    && logicalByte - currentOffset_ < currentLength_;
                cell.search = searchLength_ > 0 && absoluteByte >= searchOffset_
                    && absoluteByte - searchOffset_ < searchLength_;
                cell.edited = hasByte && byteEdited(logicalByte);
                cell.selected = hasByte && hasSelection_ && logicalByte >= selStart && logicalByte <= selEnd;
                cell.multiSelected = multiSel;
                cell.isCursor = hasByte && hasSelection_ && logicalByte == selectedLogicalOffset_;
                cell.isBookmarked = hasByte && hasBookmarkAt(bookmarks_, logicalByte);
                cell.showPendingNibble = cell.isCursor && !asciiColumnActive_ && pendingHexNibble_ >= 0;
                cell.pendingNibble = pendingHexNibble_;
                cell.asciiColumnActive = asciiColumnActive_;
                if (cell.isBookmarked) rowBookmarked = true;
            }
        } else {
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

            address = rowHasOwnAddress
                ? offsetText(startOffset_ + rowFirstOwnLogical).rightJustified(digits, QLatin1Char('0'))
                : QString(digits, QChar(0x00B7));

            for (int column = 0; column < bytesPerLine_; ++column) {
                const SlotInfo& slot = rowSlots.at(column);
                const bool hasByte = slot.inRange && !slot.ownGap && slot.ownLogical >= minOwn
                    && (slot.ownLogical - minOwn) < static_cast<quint64>(rowOwnBuf.size());
                const bool hasOther = slot.inRange && !slot.peerGap && slot.peerLogical >= minPeer
                    && (slot.peerLogical - minPeer) < static_cast<quint64>(rowPeerBuf.size());
                const unsigned char value = hasByte
                    ? static_cast<unsigned char>(rowOwnBuf.at(static_cast<int>(slot.ownLogical - minOwn)))
                    : 0;
                const unsigned char otherValue = hasOther
                    ? static_cast<unsigned char>(rowPeerBuf.at(static_cast<int>(slot.peerLogical - minPeer)))
                    : 0;
                const quint64 logicalByte = slot.ownLogical;
                const quint64 absoluteByte = startOffset_ + logicalByte;

                CellState& cell = rowCells[column];
                cell.hasByte = hasByte;
                cell.isVirtualGap = slot.inRange && slot.ownGap && hasOther;
                cell.value = value;
                cell.different = hasByte != hasOther || (hasByte && value != otherValue);
                cell.current = hasByte && currentLength_ > 0 && logicalByte >= currentOffset_
                    && logicalByte - currentOffset_ < currentLength_;
                cell.search = hasByte && searchLength_ > 0 && absoluteByte >= searchOffset_
                    && absoluteByte - searchOffset_ < searchLength_;
                cell.edited = hasByte && byteEdited(logicalByte);
                cell.selected = hasByte && hasSelection_ && logicalByte >= selStart && logicalByte <= selEnd;
                cell.multiSelected = multiSel;
                cell.isCursor = hasByte && hasSelection_ && logicalByte == selectedLogicalOffset_;
                cell.isBookmarked = hasByte && hasBookmarkAt(bookmarks_, logicalByte);
                cell.showPendingNibble = cell.isCursor && !asciiColumnActive_ && pendingHexNibble_ >= 0;
                cell.pendingNibble = pendingHexNibble_;
                cell.asciiColumnActive = asciiColumnActive_;
                if (cell.isBookmarked) rowBookmarked = true;
            }
        }

        if (rowBookmarked) {
            painter.setPen(pal.bookmarkColor);
            painter.drawText(QRect(bookmarkX, rowY, bookmarkMargin, lineHeight),
                             Qt::AlignHCenter | Qt::AlignVCenter,
                             QString::fromUtf8("◆"));
        }
        painter.setPen(mutedTextColor);
        painter.drawText(offsetX, baseline, address);

        paintRowBackgroundRuns(painter, rowY, lineHeight, charWidth,
                               hexX, bytePitch, groupGap, asciiX,
                               showAsciiColumn_, rowCells, pal);
        for (int column = 0; column < bytesPerLine_; ++column) {
            const int gap = column >= 8 ? groupGap : 0;
            const int cellX = hexX + column * bytePitch + gap;
            const int asciiCellX = asciiX + column * charWidth;
            paintHexAndAsciiForeground(painter, rowY, lineHeight, charWidth,
                                       cellX, asciiCellX, showAsciiColumn_,
                                       rowCells.at(column), pal);
        }
    }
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
        updateScrollBars();
        viewport()->update();
    }
}
