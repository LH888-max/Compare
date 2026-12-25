#include "hexviewinteraction.h"

#include "apptheme.h"
#include "hexviewwidget.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMenu>
#include <QMetaMethod>

#include <algorithm>

bool HexViewInteraction::handleKeyPress(HexViewWidget* v, QKeyEvent* event)
{
    if ((event->modifiers() & Qt::ControlModifier) && !(event->modifiers() & Qt::AltModifier)) {
        if (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Equal) {
            if (v->isSignalConnected(QMetaMethod::fromSignal(&HexViewWidget::fontZoomRequested))) {
                emit v->fontZoomRequested(1);
            } else {
                QFont f = v->font();
                f.setPointSize(qBound(8, (f.pointSize() > 0 ? f.pointSize() : 10) + 1, 24));
                v->setFont(f);
            }
            event->accept();
            return true;
        }
        if (event->key() == Qt::Key_Minus) {
            if (v->isSignalConnected(QMetaMethod::fromSignal(&HexViewWidget::fontZoomRequested))) {
                emit v->fontZoomRequested(-1);
            } else {
                QFont f = v->font();
                f.setPointSize(qBound(8, (f.pointSize() > 0 ? f.pointSize() : 10) - 1, 24));
                v->setFont(f);
            }
            event->accept();
            return true;
        }
        if (event->key() == Qt::Key_0) {
            if (v->isSignalConnected(QMetaMethod::fromSignal(&HexViewWidget::fontZoomRequested))) {
                emit v->fontZoomRequested(0);
            } else {
                v->setFont(apptheme::monoFont());
            }
            event->accept();
            return true;
        }
    }
    if (event->matches(QKeySequence::Copy)) {
        if (!v->path_.isEmpty() && v->totalLogicalBytes_ > 0) {
            const quint64 target = v->hasSelection_ ? v->selectionStart() : v->firstOffset();
            const quint64 len = v->hasSelection_
                ? (std::min)(v->selectionLength(), static_cast<quint64>(65536))
                : static_cast<quint64>(v->bytesPerLine_);
            const quint64 lineStart = (target / static_cast<quint64>(v->bytesPerLine_))
                * static_cast<quint64>(v->bytesPerLine_);
            const QByteArray bytes = v->hasSelection_
                ? v->readWindow(v->path_, v->startOffset_ + target, static_cast<int>(len), true)
                : v->readWindow(v->path_, v->startOffset_ + lineStart, v->bytesPerLine_, true);
            if (QClipboard* cb = QApplication::clipboard()) {
                if (v->asciiColumnActive_ && v->hasSelection_) {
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
        return true;
    }
    if (event->matches(QKeySequence::Paste) && v->hasSelection_ && v->editingEnabled_) {
        if (QClipboard* cb = QApplication::clipboard()) {
            const QString clip = cb->text().trimmed();
            if (!clip.isEmpty()) {
                QByteArray parsed;
                if (!v->asciiColumnActive_) {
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
                    const quint64 pos = v->selectionStart();
                    const quint64 avail = v->totalLogicalBytes_ > pos ? (v->totalLogicalBytes_ - pos) : 0;
                    if (avail > 0) {
                        const int n = static_cast<int>((std::min)(avail, static_cast<quint64>(parsed.size())));
                        v->replaceBytes(pos, parsed.left(n));
                        v->selectedLogicalOffset_ = (std::min)(pos + static_cast<quint64>(n), v->totalLogicalBytes_ - 1);
                        v->selectionAnchorOffset_ = v->selectedLogicalOffset_;
                        v->pendingHexNibble_ = -1;
                        v->emitSelectionChanged();
                    }
                }
            }
        }
        event->accept();
        return true;
    }
    if (event->matches(QKeySequence::Undo)) {
        v->undoEdit();
        v->emitSelectionChanged();
        event->accept();
        return true;
    }
    if (event->matches(QKeySequence::Redo)) {
        v->redoEdit();
        v->emitSelectionChanged();
        event->accept();
        return true;
    }
    if (event->key() == Qt::Key_Tab && v->hasSelection_ && v->showAsciiColumn_) {
        v->asciiColumnActive_ = !v->asciiColumnActive_;
        v->pendingHexNibble_ = -1;
        v->viewport()->update();
        event->accept();
        return true;
    }
    if (v->hasSelection_ && v->availableLogicalBytes() > 0) {
        const quint64 ownCount = v->availableLogicalBytes();
        const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
        bool moved = false;
        if (event->key() == Qt::Key_Left && v->selectedLogicalOffset_ > 0) {
            --v->selectedLogicalOffset_;
            moved = true;
        } else if (event->key() == Qt::Key_Right && v->selectedLogicalOffset_ + 1 < ownCount) {
            ++v->selectedLogicalOffset_;
            moved = true;
        } else if (event->key() == Qt::Key_Up) {
            v->selectedLogicalOffset_ = v->selectedLogicalOffset_ >= static_cast<quint64>(v->bytesPerLine_)
                ? v->selectedLogicalOffset_ - static_cast<quint64>(v->bytesPerLine_) : 0;
            moved = true;
        } else if (event->key() == Qt::Key_Down) {
            v->selectedLogicalOffset_ = (std::min)(
                v->selectedLogicalOffset_ + static_cast<quint64>(v->bytesPerLine_),
                ownCount - 1);
            moved = true;
        }
        if (moved) {
            if (!shift) v->selectionAnchorOffset_ = v->selectedLogicalOffset_;
            v->pendingHexNibble_ = -1;
            v->ensureLogicalOffsetVisible(v->selectedLogicalOffset_);
            v->viewport()->update();
            v->emitSelectionChanged();
            event->accept();
            return true;
        }
    }
    if (v->hasSelection_ && v->editingEnabled_) {
        if (event->key() == Qt::Key_Insert) {
            v->insertBytes(v->selectedLogicalOffset_, QByteArray(1, char(0)));
            v->pendingHexNibble_ = -1;
            v->emitSelectionChanged();
            event->accept();
            return true;
        }
        if (event->key() == Qt::Key_Delete) {
            const quint64 start = v->selectionStart();
            const quint64 len = v->selectionLength();
            v->removeBytes(start, len);
            if (v->totalLogicalBytes_ > 0) {
                v->selectedLogicalOffset_ = (std::min)(start, v->totalLogicalBytes_ - 1);
                v->selectionAnchorOffset_ = v->selectedLogicalOffset_;
            } else {
                v->hasSelection_ = false;
            }
            v->pendingHexNibble_ = -1;
            v->emitSelectionChanged();
            event->accept();
            return true;
        }
        if (v->asciiColumnActive_) {
            const QString txt = event->text();
            if (txt.size() == 1 && txt.at(0).unicode() >= 32 && txt.at(0).unicode() <= 126) {
                v->replaceByte(v->selectedLogicalOffset_, static_cast<unsigned char>(txt.at(0).toLatin1()));
                if (v->selectedLogicalOffset_ + 1 < v->totalLogicalBytes_) {
                    ++v->selectedLogicalOffset_;
                    v->selectionAnchorOffset_ = v->selectedLogicalOffset_;
                }
                v->viewport()->update();
                v->emitSelectionChanged();
                event->accept();
                return true;
            }
        } else {
            const QString input = event->text().toUpper();
            if ((input.size() == 1 && input.at(0).isDigit())
                || (input.size() == 1 && input.at(0) >= QLatin1Char('A')
                    && input.at(0) <= QLatin1Char('F'))) {
                const int nibble = input.at(0).isDigit()
                    ? input.at(0).digitValue()
                    : input.at(0).unicode() - QLatin1Char('A').unicode() + 10;
                if (v->pendingHexNibble_ < 0) {
                    v->pendingHexNibble_ = nibble;
                    v->viewport()->update();
                } else {
                    v->replaceByte(v->selectedLogicalOffset_,
                                static_cast<unsigned char>((v->pendingHexNibble_ << 4) | nibble));
                    v->pendingHexNibble_ = -1;
                    if (v->selectedLogicalOffset_ + 1 < v->totalLogicalBytes_) {
                        ++v->selectedLogicalOffset_;
                        v->selectionAnchorOffset_ = v->selectedLogicalOffset_;
                    }
                    v->viewport()->update();
                    v->emitSelectionChanged();
                }
                event->accept();
                return true;
            }
        }
    }
    quint64 line = v->firstLine_;
    const quint64 page = (std::max)(static_cast<quint64>(1), v->visibleLines() - 1);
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
        line = v->maximumFirstLine();
    } else {
        return false;
    }
    v->setFirstLine(line, true);
    event->accept();

    return true;
}

void HexViewInteraction::showContextMenu(HexViewWidget* v, QContextMenuEvent* event)
{
    if (v->path_.isEmpty() || v->totalLogicalBytes_ == 0) {
        return;
    }
    const quint64 target = v->hasSelection_ ? v->selectedLogicalOffset_ : v->firstOffset();
    const quint64 absOff = v->startOffset_ + target;
    const quint64 lineStart = (target / static_cast<quint64>(v->bytesPerLine_))
        * static_cast<quint64>(v->bytesPerLine_);

    QMenu menu(v);
    QAction* copyOff = menu.addAction(QString::fromUtf8("复制当前偏移 (0x%1)").arg(v->offsetText(absOff)));
    QObject::connect(copyOff, &QAction::triggered, v, [v, absOff]() {
        if (QClipboard* cb = QApplication::clipboard()) {
            cb->setText(QStringLiteral("0x") + v->offsetText(absOff));
        }
    });
    if (v->hasSelection_) {
        QAction* copyByte = menu.addAction(v->selectionLength() > 1
            ? QString::fromUtf8("复制选中字节 (%1 字节 Hex)").arg(v->selectionLength())
            : QString::fromUtf8("复制选中字节 (Hex)"));
        QObject::connect(copyByte, &QAction::triggered, v, [v]() {
            const quint64 start = v->selectionStart();
            const quint64 len = (std::min)(v->selectionLength(), quint64(65536));
            const QByteArray b = v->readWindow(v->path_, v->startOffset_ + start, len, true);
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
    QObject::connect(copyLine, &QAction::triggered, v, [v, lineStart]() {
        const QByteArray rowBytes = v->readWindow(v->path_, v->startOffset_ + lineStart, v->bytesPerLine_, true);
        QStringList hexes;
        QString ascii;
        for (char ch : rowBytes) {
            const unsigned char byteVal = static_cast<unsigned char>(ch);
            hexes.append(QString::number(byteVal, 16).rightJustified(2, QLatin1Char('0')).toUpper());
            ascii.append((byteVal >= 32 && byteVal <= 126) ? QChar(ch) : QLatin1Char('.'));
        }
        const QString line = v->offsetText(v->startOffset_ + lineStart)
            + QStringLiteral("  ") + hexes.join(QLatin1Char(' '))
            + QStringLiteral("  ") + ascii;
        if (QClipboard* cb = QApplication::clipboard()) {
            cb->setText(line);
        }
    });
    if (v->editingEnabled_) {
        menu.addSeparator();
        QAction* undoAct = menu.addAction(QString::fromUtf8("撤销 (Ctrl+Z)"));
        undoAct->setEnabled(v->canUndoEdit());
        QObject::connect(undoAct, &QAction::triggered, v, [v]() { v->undoEdit(); });
        QAction* redoAct = menu.addAction(QString::fromUtf8("重做 (Ctrl+Y)"));
        redoAct->setEnabled(v->canRedoEdit());
        QObject::connect(redoAct, &QAction::triggered, v, [v]() { v->redoEdit(); });
    }
    if (v->editingEnabled_ && v->hasSelection_) {
        menu.addSeparator();
        if (v->peerView_) {
            QAction* copyOtherAct = menu.addAction(QString::fromUtf8("复制选中内容到对侧"));
            QObject::connect(copyOtherAct, &QAction::triggered, v, &HexViewWidget::copyToOtherRequested);
        }
        QAction* insAct = menu.addAction(QString::fromUtf8("插入 00 字节 (Insert)"));
        QObject::connect(insAct, &QAction::triggered, v, [v]() {
            v->insertBytes(v->selectedLogicalOffset_, QByteArray(1, char(0)));
        });
        QAction* delAct = menu.addAction(v->selectionLength() > 1
            ? QString::fromUtf8("删除选中字节 (%1 字节) (Delete)").arg(v->selectionLength())
            : QString::fromUtf8("删除当前字节 (Delete)"));
        QObject::connect(delAct, &QAction::triggered, v, [v]() {
            v->removeBytes(v->selectionStart(), v->selectionLength());
        });
    }
    menu.exec(event->globalPos());
}
