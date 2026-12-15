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
            const bool showPendingNibble = isCursor && !asciiColumnActive_ && pendingHexNibble_ >= 0;
            const QString token = showPendingNibble
                ? (QString::number(pendingHexNibble_, 16).toUpper() + QLatin1Char('_'))
                : (hasByte
                       ? QString::number(value, 16).rightJustified(2, QLatin1Char('0')).toUpper()
                       : (isVirtualGap ? QString::fromUtf8("··") : QStringLiteral("--")));
            if (showPendingNibble) {
                painter.fillRect(tokenRect, editBg);
                painter.setPen(selectBorder);
            }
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
