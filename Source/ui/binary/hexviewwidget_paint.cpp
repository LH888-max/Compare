#include "hexviewwidget.h"
#include "apptheme.h"
#include "hexviewwidget_internal.h"

#include <QEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>

#include <algorithm>
#include <limits>

using namespace hexview_detail;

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

void fillCellBackground(QPainter& painter,
                        const QRect& rect,
                        const CellState& cell,
                        const PaintPalette& pal)
{
    if (cell.isVirtualGap) {
        painter.fillRect(rect, pal.gapBg);
    } else if (!cell.hasByte) {
        if (cell.different) painter.fillRect(rect, pal.missingBg);
    } else if (cell.selected && cell.multiSelected) {
        painter.fillRect(rect, pal.multiSelBg);
    } else if (cell.edited) {
        painter.fillRect(rect, pal.editBg);
    } else if (cell.search) {
        painter.fillRect(rect, pal.searchBg);
    } else if (cell.current && cell.different) {
        painter.fillRect(rect, pal.currentDiffBg);
    } else if (cell.different) {
        painter.fillRect(rect, pal.diffBg);
    } else if (cell.current) {
        painter.fillRect(rect, pal.currentFocusBg);
    }

    if (cell.hasByte && cell.current) {
        painter.setPen(pal.focusEdge);
        painter.drawLine(rect.topLeft(), rect.topRight());
        painter.drawLine(rect.bottomLeft(), rect.bottomRight());
    }
}

void paintHexAndAsciiBackground(QPainter& painter,
                                int rowY,
                                int lineHeight,
                                int charWidth,
                                int hexCellX,
                                int asciiCellX,
                                bool showAsciiColumn,
                                const CellState& cell,
                                const PaintPalette& pal)
{
    const QRect tokenRect(hexCellX - 1, rowY, 2 * charWidth + 2, lineHeight);
    fillCellBackground(painter, tokenRect, cell, pal);
    if (cell.showPendingNibble) {
        painter.fillRect(tokenRect, pal.editBg);
    }
    if (showAsciiColumn) {
        const QRect asciiRect(asciiCellX, rowY, charWidth, lineHeight);
        fillCellBackground(painter, asciiRect, cell, pal);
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
    const QRect tokenRect(hexCellX - 1, rowY, 2 * charWidth + 2, lineHeight);
    const bool highlighted = cell.hasByte
        && (cell.edited || cell.search || cell.current || cell.different);
    const QColor fg = cell.hasByte
        ? (cell.different ? pal.diffFg : (highlighted ? pal.hiFg : pal.textColor))
        : pal.mutedTextColor;

    const QString token = cell.showPendingNibble
        ? (QString::number(cell.pendingNibble, 16).toUpper() + QLatin1Char('_'))
        : (cell.hasByte
               ? QString::number(cell.value, 16).rightJustified(2, QLatin1Char('0')).toUpper()
               : (cell.isVirtualGap ? QString::fromUtf8("··") : QStringLiteral("--")));

    painter.setPen(cell.showPendingNibble ? pal.selectBorder : fg);
    painter.drawText(QRect(hexCellX, rowY, 2 * charWidth, lineHeight),
                     Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                     token);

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
                         QString(ascii));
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

    const bool dark = backgroundColor.lightnessF() < 0.5;
    PaintPalette pal;
    pal.textColor = textColor;
    pal.mutedTextColor = mutedTextColor;
    pal.editBg = dark ? QColor(28, 58, 92) : QColor(202, 228, 255);
    pal.searchBg = dark ? QColor(66, 54, 20) : QColor(254, 243, 199);
    pal.diffBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    pal.currentDiffBg = apptheme::accentSoftColor(dark);
    pal.currentFocusBg = apptheme::accentSoftColor(dark);
    pal.missingBg = dark ? QColor(36, 26, 30) : QColor(253, 244, 245);
    pal.gapBg = dark ? QColor(34, 42, 54) : QColor(238, 242, 248);
    pal.diffFg = dark ? QColor(252, 165, 165) : QColor(185, 28, 28);
    pal.hiFg = dark ? QColor(240, 246, 252) : QColor(30, 41, 59);
    pal.selectBorder = apptheme::accentColor(dark);
    pal.focusEdge = pal.selectBorder;
    pal.focusEdge.setAlpha(140);
    pal.multiSelBg = dark ? QColor(36, 72, 118, 160) : QColor(186, 220, 255, 180);
    pal.bookmarkColor = QColor(0x7d, 0x5b, 0xd6);

    // Column header bar (偏移 | 00 01 ... 0F | ASCII)
    const QColor headerBg = dark ? QColor(26, 32, 42) : QColor(241, 245, 249);
    painter.fillRect(QRect(0, 0, viewport()->width(), headerH), headerBg);
    painter.setPen(mutedTextColor);
    painter.drawText(QRect(offsetX, 0, digits * charWidth, headerH),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QString::fromUtf8("偏移"));
    for (int col = 0; col < bytesPerLine_; ++col) {
        const int gap = col >= 8 ? groupGap : 0;
        const int colX = hexX + col * bytePitch + gap;
        const QString colLabel = QString::number(col, 16).rightJustified(2, QLatin1Char('0')).toUpper();
        painter.drawText(QRect(colX, 0, 2 * charWidth, headerH),
                         Qt::AlignHCenter | Qt::AlignVCenter,
                         colLabel);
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
        painter.setPen(QColor(148, 163, 184, 55));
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
                painter.setPen(QColor(155, 162, 170));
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

        for (int column = 0; column < bytesPerLine_; ++column) {
            const int gap = column >= 8 ? groupGap : 0;
            const int cellX = hexX + column * bytePitch + gap;
            const int asciiCellX = asciiX + column * charWidth;
            paintHexAndAsciiBackground(painter, rowY, lineHeight, charWidth,
                                       cellX, asciiCellX, showAsciiColumn_,
                                       rowCells.at(column), pal);
        }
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
