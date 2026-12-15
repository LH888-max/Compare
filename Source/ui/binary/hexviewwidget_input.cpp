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
