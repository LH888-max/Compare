#ifndef TEXTCOMPAREDIALOG_PREVIEW_H
#define TEXTCOMPAREDIALOG_PREVIEW_H

class TextPreviewEdit;

class LineArea : public QWidget {
public:
    LineArea(TextPreviewEdit* editor, const QString& objectName);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    TextPreviewEdit* editor_;
};

class TextPreviewEdit : public QPlainTextEdit {
public:
    struct CopyMarker {
        int blockNumber;
        int differenceRow;
        bool enabled;
        QString toolTip;
    };

    TextPreviewEdit(const QString& lineNumberObjectName,
                    const QString& copyButtonObjectName,
                    Qt::ArrowType copyArrow,
                    QWidget* parent)
        : QPlainTextEdit(parent), lineNumberArea_(new LineArea(this,
                                                                        lineNumberObjectName)),
          copyButton_(new QToolButton(lineNumberArea_)),
          copyName_(copyButtonObjectName)
    {
        QTextDocument* syncedDoc = new QTextDocument(this);
        syncedDoc->setDocumentLayout(new SyncedWrapLayout(syncedDoc));
        setDocument(syncedDoc);
        copyButton_->setObjectName(copyButtonObjectName);
        copyIcon_ = apptheme::icon(
            copyArrow == Qt::RightArrow ? apptheme::IconId::CopyRight : apptheme::IconId::CopyLeft);
        copyButton_->setIcon(copyIcon_);
        copyButton_->setIconSize(QSize(14, 14));
        copyButton_->setAutoRaise(true);
        copyButton_->setFixedSize(18, 18);
        copyButton_->setFocusPolicy(Qt::StrongFocus);
        copyButton_->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; border: 1px solid transparent; "
            "border-radius: 5px; padding: 0; }"
            "QToolButton:hover { background: rgba(37, 99, 235, 34); "
            "border-color: rgba(37, 99, 235, 115); }"
            "QToolButton:focus { border: 1px solid #2563EB; }"));
        copyButton_->setProperty("textDifferenceRow", -1);
        copyButton_->hide();
        connect(copyButton_, &QToolButton::clicked, this, [this]() {
            if (copyActivated_) {
                copyActivated_(copyButton_->property("textDifferenceRow").toInt());
            }
        });
        connect(this, &QPlainTextEdit::blockCountChanged,
                this, [this]() { setLineWidth(); });
        connect(this, &QPlainTextEdit::updateRequest,
                this, [this](const QRect& rect, int dy) {
            if (dy != 0) {
                lineNumberArea_->scroll(0, dy);
            } else {
                lineNumberArea_->update(0, rect.y(), lineNumberArea_->width(), rect.height());
            }
            if (rect.contains(viewport()->rect())) {
                setLineWidth();
            }
            placeCopy();
        });
        setLineWidth();
    }

    void setEmptySide(bool empty)
    {
        if (emptySide_ == empty) return;
        emptySide_ = empty;
        setProperty("emptySide", empty);
        viewport()->update();
    }

    int lineWidth() const
    {
        if (!lineNumbersVisible_) {
            return copyButton_->width() + 24;
        }
        quint64 maximumLine = static_cast<quint64>((std::max)(1, blockCount()));
        for (quint64 line : sourceLines_) {
            maximumLine = (std::max)(maximumLine, line);
        }
        int digits = 1;
        while (maximumLine >= 10) {
            maximumLine /= 10;
            ++digits;
        }
        return 48 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    }

    void setLineNumbers(bool visible)
    {
        if (lineNumbersVisible_ == visible) return;
        lineNumbersVisible_ = visible;
        lineNumberArea_->setProperty("lineNumbersVisible", visible);
        setLineWidth();
        lineNumberArea_->update();
        placeCopy();
    }

    void setSourceLines(const QVector<quint64>& sourceLines)
    {
        sourceLines_ = sourceLines;
        setLineWidth();
        lineNumberArea_->update();
    }

    void setShowLineEndings(bool visible)
    {
        if (showLineEndings_ == visible) return;
        showLineEndings_ = visible;
        setProperty("showLineEndings", visible);
        viewport()->update();
    }

    bool showLineEndings() const
    {
        return showLineEndings_;
    }

    void setLineEndings(const QVector<quint8>& endings, quint8 defaultEnding)
    {
        lineEndings_ = endings;
        defaultLineEnding_ = defaultEnding;
        viewport()->update();
    }

    quint8 lineEndingAt(int blockNumber) const
    {
        if (sourceLineAt(blockNumber) == 0) {
            return textwindow::LineEndingNone;
        }
        if (blockNumber >= 0 && blockNumber < lineEndings_.size()) {
            return lineEndings_.at(blockNumber);
        }
        if (blockNumber >= 0 && blockNumber + 1 < document()->blockCount()) {
            return defaultLineEnding_;
        }
        return textwindow::LineEndingNone;
    }

    void setLayoutChangedHandler(const std::function<void()>& handler)
    {
        layoutChanged_ = handler;
    }

    quint64 sourceLineAt(int blockNumber) const
    {
        if (blockNumber >= 0 && blockNumber < sourceLines_.size()) {
            return sourceLines_.at(blockNumber);
        }
        return static_cast<quint64>(blockNumber + 1);
    }

    int blockForSourceLine(quint64 sourceLine) const
    {
        if (sourceLine == 0) return -1;
        if (sourceLines_.isEmpty()) {
            const int b = static_cast<int>(sourceLine - 1);
            return (b >= 0 && b < document()->blockCount()) ? b : -1;
        }
        return static_cast<int>(sourceLines_.indexOf(sourceLine));
    }

    void setBookmarks(const QMap<int, quint64>& bookmarks)
    {
        bookmarks_ = bookmarks;
        lineNumberArea_->update();
    }

    void setAlignLines(const QSet<quint64>& lines)
    {
        manualAlignmentLines_ = lines;
        lineNumberArea_->update();
    }

    quint64 maximumSourceLine() const
    {
        quint64 maximum = 0;
        for (quint64 line : sourceLines_) {
            maximum = (std::max)(maximum, line);
        }
        return maximum;
    }

    void setAlignHandler(
        const std::function<bool(quint64)>& handler)
    {
        manualAlignmentTargetActivated_ = handler;
    }

    void setVisibleBlocks(const QVector<bool>& visibleBlocks)
    {
        const int blockCount = document()->blockCount();
        foldedRunLengths_.fill(0, blockCount);
        QVector<bool> effectiveVisibility(blockCount, true);
        int runIndex = 0;
        while (runIndex < blockCount) {
            if (runIndex >= visibleBlocks.size() || visibleBlocks.at(runIndex)) {
                ++runIndex;
                continue;
            }
            const int runStart = runIndex;
            while (runIndex < blockCount && runIndex < visibleBlocks.size()
                   && !visibleBlocks.at(runIndex)) {
                ++runIndex;
            }
            foldedRunLengths_[runStart] = runIndex - runStart;
            for (int hidden = runStart + 1; hidden < runIndex; ++hidden) {
                effectiveVisibility[hidden] = false;
            }
        }

        QTextBlock block = document()->firstBlock();
        int index = 0;
        bool anyChanged = false;
        while (block.isValid()) {
            const bool visible = effectiveVisibility.value(index, true);
            const int targetLines = visible ? 1 : 0;
            const int targetState = foldedRunLengths_.value(index, 0) > 0
                ? foldedRunLengths_.at(index) : -1;
            if (block.isVisible() != visible || block.lineCount() != targetLines
                || block.userState() != targetState) {
                block.setVisible(visible);
                block.setLineCount(targetLines);
                block.setUserState(targetState);
                anyChanged = true;
            }
            block = block.next();
            ++index;
        }
        if (anyChanged) {
            document()->markContentsDirty(0, document()->characterCount());
        }
        viewport()->update();
        lineNumberArea_->update();
        placeCopy();
    }

    void setFoldHandler(const std::function<void(int)>& handler)
    {
        foldActivated_ = handler;
    }

    void setContextMenuHook(const std::function<void(QMenu*, int)>& hook)
    {
        contextMenuHook_ = hook;
    }

    int foldedCount(int blockNumber) const
    {
        return foldedRunLengths_.value(blockNumber, 0);
    }

    bool expandFoldAt(int blockNumber)
    {
        const int count = foldedCount(blockNumber);
        if (count <= 0) return false;
        QTextBlock block = document()->findBlockByNumber(blockNumber);
        for (int index = 0; index < count && block.isValid(); ++index) {
            block.setVisible(true);
            block.setLineCount(1);
            block.setUserState(-1);
            block = block.next();
        }
        foldedRunLengths_[blockNumber] = 0;
        document()->markContentsDirty(0, document()->characterCount());
        viewport()->update();
        lineNumberArea_->update();
        placeCopy();
        return true;
    }

    void setCopyHandler(const std::function<void(int)>& handler)
    {
        copyActivated_ = handler;
    }

    void setFocusHandler(const std::function<void()>& handler)
    {
        focusActivated_ = handler;
    }

    void setCopyAction(int blockNumber,
                       bool enabled,
                       const QString& toolTip)
    {
        QVector<CopyMarker> markers;
        if (blockNumber >= 0) {
            CopyMarker marker;
            marker.blockNumber = blockNumber;
            marker.differenceRow = 0;
            marker.enabled = enabled;
            marker.toolTip = toolTip;
            markers.append(marker);
        }
        setCopyActions(markers);
    }

    void setCopyActions(const QVector<CopyMarker>& markers)
    {
        copyMarkers_ = markers;
        while (extraCopyButtons_.size() + 1 < copyMarkers_.size()) {
            QToolButton* button = new QToolButton(lineNumberArea_);
            button->setObjectName(copyName_ + QStringLiteral("_section%1")
                                      .arg(extraCopyButtons_.size() + 2));
            button->setIcon(copyIcon_);
            button->setIconSize(QSize(16, 16));
            button->setAutoRaise(true);
            button->setFixedSize(18, 18);
            button->setFocusPolicy(Qt::StrongFocus);
            button->setStyleSheet(copyButton_->styleSheet());
            button->setAccessibleName(copyAccessibleName_);
            button->setProperty("textDifferenceRow", -1);
            button->hide();
            connect(button, &QToolButton::clicked, this, [this, button]() {
                if (copyActivated_) {
                    copyActivated_(button->property("textDifferenceRow").toInt());
                }
            });
            extraCopyButtons_.append(button);
        }

        QList<QToolButton*> buttons;
        buttons.append(copyButton_);
        for (QToolButton* button : extraCopyButtons_) {
            buttons.append(button);
        }
        for (int i = 0; i < buttons.size(); ++i) {
            QToolButton* button = buttons.at(i);
            if (i >= copyMarkers_.size()) {
                button->setProperty("textDifferenceRow", -1);
                button->hide();
                continue;
            }
            const CopyMarker& marker = copyMarkers_.at(i);
            button->setEnabled(marker.enabled);
            button->setToolTip(marker.toolTip);
            button->setAccessibleDescription(marker.toolTip);
            button->setAccessibleName(copyAccessibleName_);
            button->setProperty("textDifferenceRow", marker.differenceRow);
        }
        placeCopy();
    }

    void setCopyName(const QString& name)
    {
        copyAccessibleName_ = name;
        copyButton_->setAccessibleName(name);
        for (QToolButton* button : extraCopyButtons_) {
            button->setAccessibleName(name);
        }
    }

    QToolButton* copyButton() const
    {
        return copyButton_;
    }

    void placeCopy()
    {
        QList<QToolButton*> buttons;
        buttons.append(copyButton_);
        for (QToolButton* button : extraCopyButtons_) {
            buttons.append(button);
        }
        for (int i = 0; i < buttons.size(); ++i) {
            QToolButton* button = buttons.at(i);
            if (i >= copyMarkers_.size()) {
                button->hide();
                continue;
            }
            const int blockNumber = copyMarkers_.at(i).blockNumber;
            if (blockNumber < 0) {
                button->hide();
                continue;
            }
            const int centerY = blockCenterY(blockNumber);
            if (centerY < 0 || centerY >= lineNumberArea_->height()) {
                button->hide();
                continue;
            }
            button->move(lineNumberArea_->width() - button->width() - 1,
                         centerY - button->height() / 2);
            button->show();
            button->raise();
        }
    }

    int blockCenterY(int blockNumber) const
    {
        const QTextBlock block = document()->findBlockByNumber(blockNumber);
        if (!block.isValid() || !block.isVisible()) {
            return -1;
        }
        const QTextCursor cursor(block);
        const QRect rect = cursorRect(cursor);
        return rect.center().y();
    }

    int blockTopY(int blockNumber) const
    {
        const QTextBlock block = document()->findBlockByNumber(blockNumber);
        if (!block.isValid() || !block.isVisible()) {
            return -1;
        }
        return qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    }

    int blockBottomY(int blockNumber) const
    {
        const QTextBlock block = document()->findBlockByNumber(blockNumber);
        if (!block.isValid() || !block.isVisible()) {
            return -1;
        }
        const int top = blockTopY(blockNumber);
        return top + qRound(blockBoundingRect(block).height());
    }

    // Returns true if any part of [firstBlock, lastBlock] intersects the viewport.
    // Always writes viewport-clipped topY/bottomY into [-4, viewportH + 4] when valid blocks exist.
    bool blockVerticalSpan(int firstBlock, int lastBlock, int* topY, int* bottomY, bool* hasValidBlock = nullptr) const
    {
        if (hasValidBlock) *hasValidBlock = false;
        const int count = document()->blockCount();
        if (firstBlock < 0 || lastBlock < firstBlock || firstBlock >= count) {
            return false;
        }
        const int clampedLast = (std::min)(lastBlock, count - 1);
        int vFirst = firstBlock;
        while (vFirst <= clampedLast) {
            const QTextBlock b = document()->findBlockByNumber(vFirst);
            if (b.isValid() && b.isVisible()) break;
            ++vFirst;
        }
        if (vFirst > clampedLast) return false;
        int vLast = clampedLast;
        while (vLast >= vFirst) {
            const QTextBlock b = document()->findBlockByNumber(vLast);
            if (b.isValid() && b.isVisible()) break;
            --vLast;
        }
        if (vLast < vFirst) return false;
        if (hasValidBlock) *hasValidBlock = true;

        const int vpH = (std::max)(1, viewport()->height());
        const QTextBlock firstVisBlk = firstVisibleBlock();
        const int firstVis = firstVisBlk.isValid() ? firstVisBlk.blockNumber() : 0;

        if (vLast < firstVis) {
            if (topY) *topY = -4;
            if (bottomY) *bottomY = -2;
            return false;
        }

        int yTop = -4;
        if (vFirst >= firstVis) {
            const QTextBlock blkFirst = document()->findBlockByNumber(vFirst);
            yTop = qRound(blockBoundingGeometry(blkFirst).translated(contentOffset()).top());
            if (yTop > vpH + 4) {
                if (topY) *topY = vpH + 2;
                if (bottomY) *bottomY = vpH + 4;
                return false;
            }
        }

        const int walkStart = (std::max)(vFirst, firstVis);
        QTextBlock walkBlk = document()->findBlockByNumber(walkStart);
        int curTop = qRound(blockBoundingGeometry(walkBlk).translated(contentOffset()).top());
        int yBottom = curTop;
        while (walkBlk.isValid() && walkBlk.blockNumber() <= vLast) {
            if (walkBlk.isVisible()) {
                const int h = (std::max)(1, qRound(blockBoundingRect(walkBlk).height()));
                yBottom = curTop + h;
                curTop = yBottom;
                if (yBottom >= vpH + 4) {
                    yBottom = vpH + 4;
                    break;
                }
            }
            walkBlk = walkBlk.next();
        }
        if (yTop < -4) yTop = -4;
        if (yBottom < yTop + 2) yBottom = yTop + 2;
        if (topY) *topY = yTop;
        if (bottomY) *bottomY = yBottom;
        return yBottom >= 0 && yTop <= vpH;
    }

    bool visibleBlockRange(int* firstOut, int* lastOut) const
    {
        QTextBlock blk = firstVisibleBlock();
        if (!blk.isValid()) return false;
        const int firstNum = blk.blockNumber();
        int lastNum = firstNum;
        const int vpH = (std::max)(1, viewport()->height());
        int top = qRound(blockBoundingGeometry(blk).translated(contentOffset()).top());
        while (blk.isValid() && top <= vpH) {
            lastNum = blk.blockNumber();
            if (blk.isVisible()) {
                top += (std::max)(1, qRound(blockBoundingRect(blk).height()));
            }
            blk = blk.next();
        }
        if (firstOut) *firstOut = firstNum;
        if (lastOut) *lastOut = lastNum;
        return true;
    }

    void paintLineArea(QPaintEvent* event)
    {
        QPainter painter(lineNumberArea_);
        painter.fillRect(event->rect(), palette().color(QPalette::AlternateBase));
        painter.setPen(palette().color(QPalette::Mid));
        painter.drawLine(lineNumberArea_->width() - 1, event->rect().top(),
                         lineNumberArea_->width() - 1, event->rect().bottom());

        QTextBlock block = firstVisibleBlock();
        int blockNumber = block.blockNumber();
        int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
        int bottom = top + qRound(blockBoundingRect(block).height());
        while (block.isValid() && top <= event->rect().bottom()) {
            if (block.isVisible() && bottom >= event->rect().top()) {
                if (lineNumbersVisible_
                    && foldedCount(blockNumber) == 0) {
                    const quint64 sourceLine = sourceLineAt(blockNumber);
                    painter.setPen(palette().color(QPalette::Text));
                    painter.drawText(18, top, lineNumberArea_->width() - 43,
                                     fontMetrics().height(), Qt::AlignRight,
                                     sourceLine == 0 ? QString() : QString::number(sourceLine));
                }
                const quint64 srcLine = sourceLineAt(blockNumber);
                int bookmarkNumber = -1;
                if (srcLine != 0) {
                    for (auto bm = bookmarks_.cbegin(); bm != bookmarks_.cend(); ++bm) {
                        if (bm.value() == srcLine) { bookmarkNumber = bm.key(); break; }
                    }
                }
                if (bookmarkNumber >= 0) {
                    const QRect markerRect(2, top + 1, 14,
                                           (std::max)(12, fontMetrics().height() - 2));
                    painter.setPen(QColor(91, 61, 143));
                    painter.setBrush(QColor(125, 91, 182));
                    painter.drawRoundedRect(markerRect, 2, 2);
                    painter.setPen(Qt::white);
                    painter.drawText(markerRect, Qt::AlignCenter,
                                     QString::number(bookmarkNumber));
                }
                if (manualAlignmentLines_.contains(sourceLineAt(blockNumber))) {
                    painter.fillRect(QRect(17, top + 2, 3,
                                           (std::max)(8, fontMetrics().height() - 4)),
                                     QColor(0, 137, 123));
                }
            }
            block = block.next();
            ++blockNumber;
            top = bottom;
            if (block.isValid()) {
                bottom = top + qRound(blockBoundingRect(block).height());
            }
        }
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPlainTextEdit::paintEvent(event);
        QPainter painter(viewport());
        if (emptySide_) {
            const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
            painter.save();
            painter.setClipRect(event->rect());
            painter.setPen(QColor(100, 116, 139, dark ? 42 : 34));
            const QRect r = viewport()->rect();
            for (int x = r.left() - r.height(); x < r.right(); x += 10) {
                painter.drawLine(x, r.bottom(), x + r.height(), r.top());
            }
            painter.restore();
            return;
        }
        const bool drawEolBadges = showLineEndings_
            || document()->defaultTextOption().flags().testFlag(QTextOption::ShowTabsAndSpaces);
        const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
        const apptheme::Tokens tk = apptheme::tokens(dark);
        QTextBlock block = firstVisibleBlock();
        int blockNumber = block.blockNumber();
        int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
        int bottom = top + qRound(blockBoundingRect(block).height());
        while (block.isValid() && top <= event->rect().bottom()) {
            const int foldedLines = foldedCount(blockNumber);
            if (block.isVisible() && foldedLines > 0 && bottom >= event->rect().top()) {
                const QRect rowRect(0, top, viewport()->width(), bottom - top);
                painter.save();
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.fillRect(rowRect, tk.sunken);
                QPen linePen(tk.border, 1.0, Qt::DashLine);
                painter.setPen(linePen);
                painter.drawLine(rowRect.left(), rowRect.top(), rowRect.right(), rowRect.top());
                painter.drawLine(rowRect.left(), rowRect.bottom(), rowRect.right(), rowRect.bottom());

                QFont foldFont = painter.font();
                foldFont.setPixelSize(11);
                painter.setFont(foldFont);
                const QString label = QString::fromUtf8("↕ 展开 %1 行相同代码").arg(foldedLines);
                const int textWidth = painter.fontMetrics().horizontalAdvance(label);
                const int pillW = (std::min)(rowRect.width() - 16, textWidth + 22);
                const int pillH = (std::max)(14, rowRect.height() - 2);
                const QRect pillRect(rowRect.center().x() - pillW / 2,
                                     rowRect.center().y() - pillH / 2,
                                     pillW, pillH);
                painter.setPen(QPen(tk.borderStrong, 1.0));
                painter.setBrush(tk.elevated);
                painter.drawRoundedRect(pillRect, pillH / 2.0, pillH / 2.0);
                painter.setPen(tk.textSecondary);
                painter.drawText(pillRect, Qt::AlignCenter, label);
                painter.restore();
            } else if (drawEolBadges && block.isVisible() && foldedLines == 0
                       && bottom >= event->rect().top()) {
                const quint8 eol = lineEndingAt(blockNumber);
                if (eol != textwindow::LineEndingNone) {
                    const QString tag = (eol == textwindow::LineEndingCrLf)
                        ? QStringLiteral("CRLF")
                        : (eol == textwindow::LineEndingCr ? QStringLiteral("CR") : QStringLiteral("LF"));
                    const QTextLayout* layout = block.layout();
                    int xEnd = qRound(contentOffset().x()) + 4;
                    int lineTop = top;
                    int lineH = fontMetrics().height();
                    if (layout && layout->lineCount() > 0) {
                        const QTextLine lastLine = layout->lineAt(layout->lineCount() - 1);
                        xEnd = qRound(contentOffset().x() + lastLine.naturalTextWidth()) + 6;
                        lineTop = top + qRound(lastLine.y());
                        lineH = (std::max)(12, qRound(lastLine.height()));
                    } else {
                        xEnd = qRound(contentOffset().x()) + fontMetrics().horizontalAdvance(block.text()) + 6;
                    }
                    if (xEnd < viewport()->width() - 4) {
                        painter.save();
                        painter.setRenderHint(QPainter::Antialiasing, true);
                        QFont badgeFont = painter.font();
                        badgeFont.setPixelSize((std::max)(9, (std::min)(11, lineH - 4)));
                        painter.setFont(badgeFont);
                        const int badgeW = painter.fontMetrics().horizontalAdvance(tag) + 6;
                        const int badgeH = (std::max)(11, lineH - 3);
                        const QRect badgeRect(xEnd, lineTop + (lineH - badgeH) / 2, badgeW, badgeH);
                        QColor bg = (eol == textwindow::LineEndingCrLf)
                            ? (dark ? QColor(59, 130, 246, 46) : QColor(37, 99, 235, 24))
                            : (dark ? QColor(148, 163, 184, 38) : QColor(100, 116, 139, 22));
                        QColor fg = (eol == textwindow::LineEndingCrLf)
                            ? (dark ? QColor(147, 197, 253) : QColor(29, 78, 216))
                            : tk.textSecondary;
                        painter.setPen(Qt::NoPen);
                        painter.setBrush(bg);
                        painter.drawRoundedRect(badgeRect, 3.0, 3.0);
                        painter.setPen(fg);
                        painter.drawText(badgeRect, Qt::AlignCenter, tag);
                        painter.restore();
                    }
                }
            }
            block = block.next();
            ++blockNumber;
            top = bottom;
            if (block.isValid()) {
                bottom = top + qRound(blockBoundingRect(block).height());
            }
        }
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        const int blockNumber = cursorForPosition(event->position().toPoint()).blockNumber();
        if (event->button() == Qt::LeftButton
            && foldedCount(blockNumber) > 0) {
            if (foldActivated_) {
                foldActivated_(blockNumber);
            } else {
                expandFoldAt(blockNumber);
            }
            event->accept();
            return;
        }
        QPlainTextEdit::mousePressEvent(event);
        if (focusActivated_) focusActivated_();
        if (event->button() == Qt::LeftButton && manualAlignmentTargetActivated_) {
            const int targetBlock = textCursor().blockNumber();
            if (manualAlignmentTargetActivated_(sourceLineAt(targetBlock))) {
                event->accept();
            }
        }
    }

    void focusInEvent(QFocusEvent* event) override
    {
        QPlainTextEdit::focusInEvent(event);
        if (focusActivated_) focusActivated_();
    }

    void contextMenuEvent(QContextMenuEvent* event) override
    {
        QMenu* menu = createStandardContextMenu(event->pos());
        if (!menu) return;
        const int blockNumber = cursorForPosition(event->pos()).blockNumber();
        if (contextMenuHook_) {
            contextMenuHook_(menu, blockNumber);
        }
        menu->exec(event->globalPos());
        delete menu;
    }

    void resizeEvent(QResizeEvent* event) override
    {
        QPlainTextEdit::resizeEvent(event);
        setLineWidth();
        placeCopy();
        if (layoutChanged_) layoutChanged_();
    }

    void changeEvent(QEvent* event) override
    {
        QPlainTextEdit::changeEvent(event);
        if (event && (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)) {
            setLineWidth();
            placeCopy();
            if (layoutChanged_) layoutChanged_();
        }
    }

private:
    void setLineWidth()
    {
        const int w = lineWidth();
        setViewportMargins(w + 2, 0, 2, 0);
        const QRect cr = contentsRect();
        const QRect vp = viewport() ? viewport()->geometry() : cr;
        lineNumberArea_->setGeometry(QRect(
            vp.width() > 0 ? (std::max)(0, vp.left() - w - 2) : cr.left(),
            vp.height() > 0 ? vp.top() : cr.top(), w,
            vp.height() > 0 ? vp.height() : cr.height()));
    }

    LineArea* lineNumberArea_;
    QToolButton* copyButton_;
    QString copyName_;
    QString copyAccessibleName_;
    QIcon copyIcon_;
    QVector<QToolButton*> extraCopyButtons_;
    QVector<CopyMarker> copyMarkers_;
    QVector<quint64> sourceLines_;
    QVector<int> foldedRunLengths_;
    QMap<int, quint64> bookmarks_;
    QSet<quint64> manualAlignmentLines_;
    std::function<void(int)> foldActivated_;
    std::function<void(int)> copyActivated_;
    std::function<bool(quint64)> manualAlignmentTargetActivated_;
    std::function<void()> focusActivated_;
    std::function<void(QMenu*, int)> contextMenuHook_;
    std::function<void()> layoutChanged_;
    QVector<quint8> lineEndings_;
    quint8 defaultLineEnding_ = textwindow::LineEndingNone;
    bool showLineEndings_ = false;
    bool lineNumbersVisible_ = true;
    bool emptySide_ = false;
};

inline LineArea::LineArea(TextPreviewEdit* editor,
                                       const QString& objectName)
    : QWidget(editor), editor_(editor)
{
    setObjectName(objectName);
    setAccessibleName(QString::fromUtf8("文本行号"));
    setProperty("lineNumbersVisible", true);
}

inline QSize LineArea::sizeHint() const
{
    return QSize(editor_->lineWidth(), 0);
}

inline void LineArea::paintEvent(QPaintEvent* event)
{
    editor_->paintLineArea(event);
}

#endif // TEXTCOMPAREDIALOG_PREVIEW_H
