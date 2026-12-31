#include "textpreviewedit.h"

#include "apptheme.h"
#include "textwraplayout.h"
#include "i18n.h"

#include <QContextMenuEvent>
#include <QEvent>
#include <QFocusEvent>
#include <QFont>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPointer>
#include <QResizeEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextLine>
#include <QTextOption>
#include <QToolButton>

#include <algorithm>

LineArea::LineArea(TextPreviewEdit* editor, const QString& objectName)
    : QWidget(editor), editor_(editor)
{
    setObjectName(objectName);
    setAccessibleName(i18n::tr("文本行号"));
    setProperty("lineNumbersVisible", true);
    setMouseTracking(true);
}

QSize LineArea::sizeHint() const
{
    return QSize(editor_->lineWidth(), 0);
}

void LineArea::paintEvent(QPaintEvent* event)
{
    editor_->paintLineArea(event);
}

void LineArea::mousePressEvent(QMouseEvent* event)
{
    if (event && event->button() == Qt::LeftButton) {
        editor_->handleLineAreaClick(event->pos());
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void LineArea::mouseMoveEvent(QMouseEvent* event)
{
    if (event) {
        editor_->handleLineAreaHover(event->pos());
    }
    QWidget::mouseMoveEvent(event);
}

TextPreviewEdit::TextPreviewEdit(const QString& lineNumberObjectName,
                                 const QString& copyButtonObjectName,
                                 Qt::ArrowType copyArrow,
                                 QWidget* parent)
    : QPlainTextEdit(parent),
      lineNumberArea_(new LineArea(this, lineNumberObjectName)),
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
    copyButton_->setProperty("inlineGutterCopy", true);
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

void TextPreviewEdit::setEmptySide(bool empty)
{
    if (emptySide_ == empty) return;
    emptySide_ = empty;
    setProperty("emptySide", empty);
    viewport()->update();
}

int TextPreviewEdit::lineWidth() const
{
    if (!lineNumbersVisible_) {
        return copyButton_->width() + 24;
    }
    quint64 maximumLine = (std::max)(static_cast<quint64>((std::max)(1, blockCount())),
                                     cachedMaxSourceLine_);
    int digits = 1;
    while (maximumLine >= 10) {
        maximumLine /= 10;
        ++digits;
    }
    return 48 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void TextPreviewEdit::setLineNumbers(bool visible)
{
    if (lineNumbersVisible_ == visible) return;
    lineNumbersVisible_ = visible;
    lineNumberArea_->setProperty("lineNumbersVisible", visible);
    setLineWidth();
    lineNumberArea_->update();
    placeCopy();
}

void TextPreviewEdit::setSourceLines(const QVector<quint64>& sourceLines)
{
    sourceLines_ = sourceLines;
    quint64 maxVal = 0;
    for (quint64 line : sourceLines_) {
        if (line > maxVal) maxVal = line;
    }
    cachedMaxSourceLine_ = maxVal;
    setLineWidth();
    lineNumberArea_->update();
}

void TextPreviewEdit::setShowLineEndings(bool visible)
{
    if (showLineEndings_ == visible) return;
    showLineEndings_ = visible;
    setProperty("showLineEndings", visible);
    viewport()->update();
}

bool TextPreviewEdit::showLineEndings() const
{
    return showLineEndings_;
}

void TextPreviewEdit::setLineEndings(const QVector<quint8>& endings, quint8 defaultEnding)
{
    lineEndings_ = endings;
    defaultLineEnding_ = defaultEnding;
    viewport()->update();
}

quint8 TextPreviewEdit::lineEndingAt(int blockNumber) const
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

void TextPreviewEdit::setLayoutChangedHandler(const std::function<void()>& handler)
{
    layoutChanged_ = handler;
}

quint64 TextPreviewEdit::sourceLineAt(int blockNumber) const
{
    if (blockNumber >= 0 && blockNumber < sourceLines_.size()) {
        return sourceLines_.at(blockNumber);
    }
    return static_cast<quint64>(blockNumber + 1);
}

int TextPreviewEdit::blockForSourceLine(quint64 sourceLine) const
{
    if (sourceLine == 0) return -1;
    if (sourceLines_.isEmpty()) {
        const int b = static_cast<int>(sourceLine - 1);
        return (b >= 0 && b < document()->blockCount()) ? b : -1;
    }
    return static_cast<int>(sourceLines_.indexOf(sourceLine));
}

void TextPreviewEdit::setBookmarks(const QMap<int, quint64>& bookmarks)
{
    bookmarks_ = bookmarks;
    lineNumberArea_->update();
}

void TextPreviewEdit::setBookmarkToggleHandler(const std::function<void(quint64)>& handler)
{
    bookmarkToggleActivated_ = handler;
}

void TextPreviewEdit::setAlignLines(const QSet<quint64>& lines)
{
    manualAlignmentLines_ = lines;
    lineNumberArea_->update();
}

void TextPreviewEdit::setPendingAlignSourceRange(quint64 firstLine, quint64 lastLine)
{
    if (pendingAlignSourceFirst_ == firstLine && pendingAlignSourceLast_ == lastLine) return;
    pendingAlignSourceFirst_ = firstLine;
    pendingAlignSourceLast_ = lastLine;
    lineNumberArea_->update();
    viewport()->update();
}

void TextPreviewEdit::setPendingAlignTargetMode(bool active)
{
    if (pendingAlignTargetMode_ == active) return;
    pendingAlignTargetMode_ = active;
    hoveredAlignBlock_ = -1;
    setMouseTracking(active);
    viewport()->setMouseTracking(active);
    viewport()->setCursor(active ? Qt::CrossCursor : Qt::IBeamCursor);
    viewport()->update();
}

void TextPreviewEdit::setEscapeHandler(const std::function<bool()>& handler)
{
    escapeHandler_ = handler;
}

void TextPreviewEdit::handleLineAreaClick(const QPoint& pos)
{
    if (pos.x() > 18 || !bookmarkToggleActivated_) return;
    const int blk = cursorForPosition(QPoint(2, pos.y())).blockNumber();
    if (blk < 0) return;
    const quint64 srcLine = sourceLineAt(blk);
    if (srcLine > 0) {
        bookmarkToggleActivated_(srcLine);
    }
}

void TextPreviewEdit::handleLineAreaHover(const QPoint& pos)
{
    if (pos.x() <= 18 && bookmarkToggleActivated_) {
        lineNumberArea_->setCursor(Qt::PointingHandCursor);
    } else {
        lineNumberArea_->unsetCursor();
    }
}

quint64 TextPreviewEdit::maximumSourceLine() const
{
    return cachedMaxSourceLine_;
}

void TextPreviewEdit::setAlignHandler(const std::function<bool(quint64)>& handler)
{
    manualAlignmentTargetActivated_ = handler;
}

void TextPreviewEdit::setVisibleBlocks(const QVector<bool>& visibleBlocks)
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

void TextPreviewEdit::setFoldHandler(const std::function<void(int)>& handler)
{
    foldActivated_ = handler;
}

void TextPreviewEdit::setContextMenuHook(const std::function<void(QMenu*, int)>& hook)
{
    contextMenuHook_ = hook;
}

int TextPreviewEdit::foldedCount(int blockNumber) const
{
    return foldedRunLengths_.value(blockNumber, 0);
}

bool TextPreviewEdit::expandFoldAt(int blockNumber)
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

void TextPreviewEdit::setCopyHandler(const std::function<void(int)>& handler)
{
    copyActivated_ = handler;
}

void TextPreviewEdit::setFocusHandler(const std::function<void()>& handler)
{
    focusActivated_ = handler;
}

void TextPreviewEdit::setCopyAction(int blockNumber, bool enabled, const QString& toolTip)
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

void TextPreviewEdit::setCopyActions(const QVector<CopyMarker>& markers)
{
    copyMarkers_ = markers;
    std::stable_sort(copyMarkers_.begin(), copyMarkers_.end(),
                     [](const CopyMarker& a, const CopyMarker& b) {
                         return a.blockNumber < b.blockNumber;
                     });
    placeCopy();
}

void TextPreviewEdit::setCopyName(const QString& name)
{
    copyAccessibleName_ = name;
    copyButton_->setAccessibleName(name);
    for (QToolButton* button : extraCopyButtons_) {
        button->setAccessibleName(name);
    }
}

QToolButton* TextPreviewEdit::copyButton() const
{
    return copyButton_;
}

void TextPreviewEdit::placeCopy()
{
    // Bounded visible-viewport button pool: allocate only for markers visible on screen.
    constexpr int kMaxCopyButtonPool = 64;
    int visFirst = 0, visLast = -1;
    const bool hasVis = visibleBlockRange(&visFirst, &visLast);
    int poolIdx = 0;

    if (hasVis && !copyMarkers_.isEmpty()) {
        auto it = std::lower_bound(
            copyMarkers_.cbegin(), copyMarkers_.cend(), visFirst,
            [](const CopyMarker& m, int blk) { return m.blockNumber < blk; });
        for (; it != copyMarkers_.cend() && it->blockNumber <= visLast && poolIdx < kMaxCopyButtonPool; ++it) {
            if (it->blockNumber < 0) continue;
            const int centerY = blockCenterY(it->blockNumber);
            if (centerY < 0 || centerY >= lineNumberArea_->height()) continue;

            QToolButton* button = nullptr;
            if (poolIdx == 0) {
                button = copyButton_;
            } else {
                const int extraIdx = poolIdx - 1;
                if (extraIdx >= extraCopyButtons_.size()) {
                    auto* b = new QToolButton(lineNumberArea_);
                    b->setObjectName(copyName_ + QStringLiteral("_section%1").arg(extraCopyButtons_.size() + 2));
                    b->setIcon(copyIcon_);
                    b->setIconSize(QSize(16, 16));
                    b->setAutoRaise(true);
                    b->setFixedSize(18, 18);
                    b->setFocusPolicy(Qt::StrongFocus);
                    b->setProperty("inlineGutterCopy", true);
                    b->setAccessibleName(copyAccessibleName_);
                    b->setProperty("textDifferenceRow", -1);
                    b->hide();
                    connect(b, &QToolButton::clicked, this, [this, b]() {
                        if (copyActivated_) {
                            copyActivated_(b->property("textDifferenceRow").toInt());
                        }
                    });
                    extraCopyButtons_.append(b);
                }
                button = extraCopyButtons_.at(extraIdx);
            }
            button->setEnabled(it->enabled);
            button->setToolTip(it->toolTip);
            button->setAccessibleDescription(it->toolTip);
            button->setAccessibleName(copyAccessibleName_);
            button->setProperty("textDifferenceRow", it->differenceRow);
            button->move(lineNumberArea_->width() - button->width() - 1,
                         centerY - button->height() / 2);
            if (!button->isVisible()) button->show();
            button->raise();
            ++poolIdx;
        }
    }

    // Hide any unused pool buttons (preserve copyButton_ metadata for first marker when scrolled off-screen).
    if (poolIdx == 0) {
        if (!copyMarkers_.isEmpty()) {
            const CopyMarker& first = copyMarkers_.first();
            copyButton_->setEnabled(first.enabled);
            copyButton_->setToolTip(first.toolTip);
            copyButton_->setAccessibleDescription(first.toolTip);
            copyButton_->setProperty("textDifferenceRow", first.differenceRow);
        } else {
            copyButton_->setProperty("textDifferenceRow", -1);
        }
        copyButton_->hide();
    }
    const int hideFrom = poolIdx > 0 ? (poolIdx - 1) : 0;
    for (int i = hideFrom; i < extraCopyButtons_.size(); ++i) {
        extraCopyButtons_.at(i)->setProperty("textDifferenceRow", -1);
        extraCopyButtons_.at(i)->hide();
    }
}

int TextPreviewEdit::blockCenterY(int blockNumber) const
{
    const QTextBlock block = document()->findBlockByNumber(blockNumber);
    if (!block.isValid() || !block.isVisible()) {
        return -1;
    }
    const QTextCursor cursor(block);
    const QRect rect = cursorRect(cursor);
    return rect.center().y();
}

int TextPreviewEdit::blockTopY(int blockNumber) const
{
    const QTextBlock block = document()->findBlockByNumber(blockNumber);
    if (!block.isValid() || !block.isVisible()) {
        return -1;
    }
    return qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
}

int TextPreviewEdit::blockBottomY(int blockNumber) const
{
    const QTextBlock block = document()->findBlockByNumber(blockNumber);
    if (!block.isValid() || !block.isVisible()) {
        return -1;
    }
    const int top = blockTopY(blockNumber);
    return top + qRound(blockBoundingRect(block).height());
}

bool TextPreviewEdit::blockVerticalSpan(int firstBlock, int lastBlock, int* topY, int* bottomY,
                                        bool* hasValidBlock) const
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

bool TextPreviewEdit::visibleBlockRange(int* firstOut, int* lastOut) const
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

void TextPreviewEdit::paintLineArea(QPaintEvent* event)
{
    QPainter painter(lineNumberArea_);
    const bool dark = apptheme::isDarkPalette(this);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    painter.fillRect(event->rect(), apptheme::editorGutterColor(dark));
    painter.setPen(tk.border);
    painter.drawLine(lineNumberArea_->width() - 1, event->rect().top(),
                     lineNumberArea_->width() - 1, event->rect().bottom());

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            if (lineNumbersVisible_ && foldedCount(blockNumber) == 0) {
                const quint64 sourceLine = sourceLineAt(blockNumber);
                painter.setPen(tk.textMuted);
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
                painter.setPen(apptheme::bookmarkBorderColor(dark));
                painter.setBrush(apptheme::bookmarkColor(dark));
                painter.drawRoundedRect(markerRect, 2, 2);
                painter.setPen(Qt::white);
                painter.drawText(markerRect, Qt::AlignCenter,
                                 QString::number(bookmarkNumber));
            }
            if (manualAlignmentLines_.contains(sourceLineAt(blockNumber))) {
                painter.fillRect(QRect(17, top + 2, 3,
                                       (std::max)(8, fontMetrics().height() - 4)),
                                 apptheme::manualAlignmentColor(dark));
            }
            if (pendingAlignSourceFirst_ > 0 && srcLine >= pendingAlignSourceFirst_
                && srcLine <= pendingAlignSourceLast_) {
                painter.fillRect(QRect(17, top + 1, 4,
                                       (std::max)(10, fontMetrics().height() - 2)),
                                 tk.accent);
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

void TextPreviewEdit::paintEvent(QPaintEvent* event)
{
    QPlainTextEdit::paintEvent(event);
    QPainter painter(viewport());
    if (emptySide_) {
        const bool dark = apptheme::isDarkPalette(this);
        painter.save();
        painter.setClipRect(event->rect());
        QColor emptyPen = apptheme::tokens(dark).borderStrong;
        emptyPen.setAlpha(dark ? 70 : 55);
        painter.setPen(emptyPen);
        const QRect r = viewport()->rect();
        for (int x = r.left() - r.height(); x < r.right(); x += 10) {
            painter.drawLine(x, r.bottom(), x + r.height(), r.top());
        }
        painter.restore();
        return;
    }
    const bool drawEolBadges = showLineEndings_
        || document()->defaultTextOption().flags().testFlag(QTextOption::ShowTabsAndSpaces);
    const bool dark = apptheme::isDarkPalette(this);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    while (block.isValid() && top <= event->rect().bottom()) {
        const quint64 srcLine = sourceLineAt(blockNumber);
        if (block.isVisible() && bottom >= event->rect().top()) {
            if (pendingAlignSourceFirst_ > 0 && srcLine >= pendingAlignSourceFirst_
                && srcLine <= pendingAlignSourceLast_) {
                QColor band = tk.accent;
                band.setAlpha(dark ? 54 : 34);
                painter.fillRect(QRect(0, top, viewport()->width(), bottom - top), band);
                painter.setPen(QPen(tk.accent, 1.5, Qt::DashLine));
                painter.drawLine(0, top, viewport()->width(), top);
                painter.drawLine(0, bottom - 1, viewport()->width(), bottom - 1);
            } else if (pendingAlignTargetMode_ && blockNumber == hoveredAlignBlock_ && srcLine > 0) {
                QColor hoverBand = tk.accent;
                hoverBand.setAlpha(dark ? 44 : 26);
                painter.fillRect(QRect(0, top, viewport()->width(), bottom - top), hoverBand);
                painter.setPen(QPen(tk.accent, 1.0));
                painter.drawLine(0, top, viewport()->width(), top);
            }
        }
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
            const qreal basePt = foldFont.pointSizeF();
            if (basePt > 0.0) {
                foldFont.setPointSizeF(qMax(8.0, basePt - 1.0));
            }
            painter.setFont(foldFont);
            const QString label = i18n::tr("↕ 展开 %1 行相同代码").arg(foldedLines);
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
                    const qreal basePt = badgeFont.pointSizeF() > 0.0 ? badgeFont.pointSizeF() : 9.0;
                    badgeFont.setPointSizeF(qBound(6.5, basePt * 0.72, 8.5));
                    painter.setFont(badgeFont);
                    const int badgeW = painter.fontMetrics().horizontalAdvance(tag) + 6;
                    const int badgeH = (std::max)(11, lineH - 3);
                    const QRect badgeRect(xEnd, lineTop + (lineH - badgeH) / 2, badgeW, badgeH);
                    const QColor crlfBg = QColor(tk.accent.red(), tk.accent.green(), tk.accent.blue(), dark ? 48 : 26);
                    QColor otherBg = tk.borderStrong;
                    otherBg.setAlpha(dark ? 42 : 28);
                    QColor bg = (eol == textwindow::LineEndingCrLf) ? crlfBg : otherBg;
                    QColor fg = (eol == textwindow::LineEndingCrLf)
                        ? (dark ? tk.accentHover : tk.accentFill)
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

void TextPreviewEdit::mousePressEvent(QMouseEvent* event)
{
    const int blockNumber = cursorForPosition(event->position().toPoint()).blockNumber();
    if (event->button() == Qt::LeftButton && foldedCount(blockNumber) > 0) {
        if (foldActivated_) {
            foldActivated_(blockNumber);
        } else {
            expandFoldAt(blockNumber);
        }
        event->accept();
        return;
    }
    const int clickedBlock = cursorForPosition(event->position().toPoint()).blockNumber();
    QPlainTextEdit::mousePressEvent(event);
    if (focusActivated_) focusActivated_();
    if (event->button() == Qt::LeftButton && manualAlignmentTargetActivated_) {
        const int targetBlock = clickedBlock >= 0 ? clickedBlock : textCursor().blockNumber();
        if (manualAlignmentTargetActivated_(sourceLineAt(targetBlock))) {
            event->accept();
        }
    }
}

void TextPreviewEdit::mouseMoveEvent(QMouseEvent* event)
{
    if (pendingAlignTargetMode_ && event) {
        const int blk = cursorForPosition(event->position().toPoint()).blockNumber();
        if (blk != hoveredAlignBlock_) {
            hoveredAlignBlock_ = blk;
            viewport()->update();
        }
    }
    QPlainTextEdit::mouseMoveEvent(event);
}

void TextPreviewEdit::leaveEvent(QEvent* event)
{
    if (hoveredAlignBlock_ >= 0) {
        hoveredAlignBlock_ = -1;
        viewport()->update();
    }
    QPlainTextEdit::leaveEvent(event);
}

void TextPreviewEdit::keyPressEvent(QKeyEvent* event)
{
    if (event && event->key() == Qt::Key_Escape && escapeHandler_ && escapeHandler_()) {
        event->accept();
        return;
    }
    QPlainTextEdit::keyPressEvent(event);
}

void TextPreviewEdit::focusInEvent(QFocusEvent* event)
{
    QPlainTextEdit::focusInEvent(event);
    if (focusActivated_) focusActivated_();
}

void TextPreviewEdit::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu* menu = createStandardContextMenu(event->pos());
    if (!menu) return;
    const int blockNumber = cursorForPosition(event->pos()).blockNumber();
    if (contextMenuHook_) {
        contextMenuHook_(menu, blockNumber);
    }
    QPointer<QMenu> menuGuard(menu);
    menu->exec(event->globalPos());
    if (menuGuard) {
        menuGuard->deleteLater();
    }
}

void TextPreviewEdit::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    setLineWidth();
    placeCopy();
    if (layoutChanged_) layoutChanged_();
}

void TextPreviewEdit::changeEvent(QEvent* event)
{
    QPlainTextEdit::changeEvent(event);
    if (event && (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)) {
        setLineWidth();
        placeCopy();
        if (layoutChanged_) layoutChanged_();
    }
}

void TextPreviewEdit::setLineWidth()
{
    const int w = lineWidth();
    if (w != lastLineAreaWidth_) {
        lastLineAreaWidth_ = w;
        setViewportMargins(w + 2, 0, 2, 0);
    }
    const QRect cr = contentsRect();
    const QRect vp = viewport() ? viewport()->geometry() : cr;
    const QRect targetGeo(
        vp.width() > 0 ? (std::max)(0, vp.left() - w - 2) : cr.left(),
        vp.height() > 0 ? vp.top() : cr.top(), w,
        vp.height() > 0 ? vp.height() : cr.height());
    if (lineNumberArea_->geometry() != targetGeo) {
        lineNumberArea_->setGeometry(targetGeo);
    }
}
