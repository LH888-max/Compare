#include "virtualtextpane.h"
#include "apptheme.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>
#include <climits>

namespace {

inline QString trText(const char* value)
{
    return QString::fromUtf8(value);
}

bool isWordChar(QChar ch)
{
    return ch.isLetterOrNumber() || ch == QLatin1Char('_');
}

} // namespace

VirtualTextPane::VirtualTextPane(bool rightSide, QWidget* parent)
    : QAbstractScrollArea(parent),
      rightSide_(rightSide),
      placeholderText_(trText("正在构建超大文本分页索引..."))
{
    setObjectName(rightSide ? QStringLiteral("textVirtualRightPane")
                            : QStringLiteral("textVirtualLeftPane"));
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setFont(apptheme::monoFont());
    viewport()->setCursor(Qt::IBeamCursor);
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent, true);

    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (updatingScrollBars_ || !source_) return;
        const quint64 total = displayTotalLines();
        const quint64 vis = static_cast<quint64>(visibleLineCount());
        const quint64 maxLine = total > vis ? (total - vis) : 0;
        quint64 target = 0;
        if (maxLine <= static_cast<quint64>(INT_MAX)) {
            target = static_cast<quint64>((std::max)(0, val));
        } else {
            const int sbMax = (std::max)(1, verticalScrollBar()->maximum());
            target = static_cast<quint64>(
                (static_cast<long double>((std::max)(0, val)) / static_cast<long double>(sbMax))
                * static_cast<long double>(maxLine));
        }
        applyFirstLine(target, true);
    });
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (updatingScrollBars_) return;
        viewport()->update();
        emit scrolledHorizontal(val);
    });
}

VirtualTextPane::~VirtualTextPane()
{
    clearSource();
}

void VirtualTextPane::setPlaceholderText(const QString& text)
{
    placeholderText_ = text;
    viewport()->update();
}

void VirtualTextPane::setSource(const std::shared_ptr<textwindow::PagedTextIndex>& source)
{
    source_ = source;
    firstLine_ = 0;
    anchorLine_ = 0;
    anchorCol_ = 0;
    cursorLine_ = 0;
    cursorCol_ = 0;
    searchLen_ = 0;
    maxLineWidthPx_ = 0;
    painterCache_.invalidateInlineCache();
    refreshMaxLineWidthEstimate();
    updateScrollBars();
    viewport()->update();
    emitCursorPosition();
}

void VirtualTextPane::setPatchLayer(const std::shared_ptr<textwindow::PagedTextPatch>& patch)
{
    patch_ = patch;
    notifyPatchChanged();
}

quint64 VirtualTextPane::displayTotalLines() const
{
    if (patch_ && patch_->isOpen()) return patch_->totalLines();
    return source_ ? source_->totalLines() : 0;
}

bool VirtualTextPane::readDisplayLine(quint64 lineIndex0, textwindow::PagedLineInfo* out) const
{
    if (patch_ && patch_->isOpen()) return patch_->readLine(lineIndex0, out);
    return source_ ? source_->readLine(lineIndex0, out) : false;
}

bool VirtualTextPane::isDisplayLinePatched(quint64 lineIndex0) const
{
    return patch_ && patch_->isOpen() && patch_->isLinePatched(lineIndex0);
}

quint64 VirtualTextPane::displayByteOffsetForLine(quint64 lineIndex0) const
{
    if (patch_ && patch_->isOpen()) return patch_->byteOffsetForLine(lineIndex0);
    return source_ ? source_->byteOffsetForLine(lineIndex0) : 0;
}

void VirtualTextPane::notifyPatchChanged()
{
    const quint64 total = displayTotalLines();
    if (total == 0) {
        firstLine_ = 0;
        cursorLine_ = 0;
        cursorCol_ = 0;
        anchorLine_ = 0;
        anchorCol_ = 0;
    } else {
        if (cursorLine_ >= total) cursorLine_ = total - 1;
        if (anchorLine_ >= total) anchorLine_ = total - 1;
    }
    if (differences_ && !differences_->isEmpty()) {
        setDifferences(differences_, options_);
    }
    painterCache_.invalidateInlineCache();
    refreshMaxLineWidthEstimate();
    updateScrollBars();
    viewport()->update();
    emitCursorPosition();
}

void VirtualTextPane::clearSource()
{
    patch_.reset();
    if (source_) {
        source_->close();
        source_.reset();
    }
    lineDiffTags_.clear();
    differences_ = nullptr;
    currentDiffRow_ = -1;
    firstLine_ = 0;
    anchorLine_ = 0;
    anchorCol_ = 0;
    cursorLine_ = 0;
    cursorCol_ = 0;
    searchLen_ = 0;
    maxLineWidthPx_ = 0;
    painterCache_.invalidateInlineCache();
    updateScrollBars();
    if (viewport()) {
        viewport()->update();
    }
}

void VirtualTextPane::setDifferences(const QVector<textcompare::TextDifference>* differences,
                                     const textcompare::TextCompareOptions& options)
{
    differences_ = differences;
    options_ = options;
    painterCache_.invalidateInlineCache();
    lineDiffTags_.clear();
    if (!differences || differences->isEmpty()) {
        viewport()->update();
        return;
    }
    lineDiffTags_.reserve(differences->size());
    for (int i = 0; i < differences->size(); ++i) {
        const auto& d = differences->at(i);
        const quint64 line1 = rightSide_ ? d.lineB : d.lineA;
        if (line1 == 0) continue;
        quint64 mappedLine0 = line1 - 1;
        if (patch_ && patch_->isOpen()) {
            bool replaced = false;
            mappedLine0 = patch_->mapOriginalLineToVirtual(line1 - 1, &replaced);
            if (replaced) continue;
        }
        virtualtext::LineDiffTag tag;
        tag.lineIndex0 = mappedLine0;
        tag.diffRow = i;
        tag.kind = d.kind;
        tag.minor = d.minor;
        tag.moved = d.moved;
        lineDiffTags_.append(tag);
    }
    std::sort(lineDiffTags_.begin(), lineDiffTags_.end(),
              [](const virtualtext::LineDiffTag& a, const virtualtext::LineDiffTag& b) {
                  return a.lineIndex0 < b.lineIndex0;
              });
    viewport()->update();
}

void VirtualTextPane::clearDifferences()
{
    differences_ = nullptr;
    lineDiffTags_.clear();
    currentDiffRow_ = -1;
    painterCache_.invalidateInlineCache();
    viewport()->update();
}

void VirtualTextPane::setCurrentDiffRow(int row)
{
    if (currentDiffRow_ == row) return;
    currentDiffRow_ = row;
    viewport()->update();
}

void VirtualTextPane::setSearchHighlight(quint64 lineIndex0, int col, int length)
{
    searchLine_ = lineIndex0;
    searchCol_ = (std::max)(0, col);
    searchLen_ = (std::max)(0, length);
    if (searchLen_ > 0) {
        anchorLine_ = lineIndex0;
        anchorCol_ = searchCol_;
        cursorLine_ = lineIndex0;
        cursorCol_ = searchCol_ + searchLen_;
        scrollToLine(lineIndex0, true);
        emitCursorPosition();
    }
    viewport()->update();
}

void VirtualTextPane::clearSearchHighlight()
{
    if (searchLen_ == 0) return;
    searchLen_ = 0;
    viewport()->update();
}

void VirtualTextPane::scrollToLine(quint64 lineIndex0, bool center)
{
    const quint64 total = displayTotalLines();
    if (total == 0) return;
    const quint64 clamped = (std::min)(lineIndex0, total - 1);
    const quint64 vis = static_cast<quint64>(visibleLineCount());
    quint64 targetFirst = clamped;
    if (center && vis > 2) {
        const quint64 half = vis / 2;
        targetFirst = clamped > half ? (clamped - half) : 0;
    }
    applyFirstLine(targetFirst, true);
    syncVerticalBarFromFirstLine();
}

void VirtualTextPane::scrollToByteOffset(quint64 byteOffset, bool center)
{
    if (!source_ || source_->totalLines() == 0) return;
    const quint64 line0 = source_->lineForByteOffset(byteOffset);
    scrollToLine(line0, center);
}

void VirtualTextPane::setFirstVisibleLineExternal(quint64 lineIndex0)
{
    applyFirstLine(lineIndex0, false);
    syncVerticalBarFromFirstLine();
}

void VirtualTextPane::setHorizontalScrollExternal(int px)
{
    updatingScrollBars_ = true;
    horizontalScrollBar()->setValue(qBound(0, px, horizontalScrollBar()->maximum()));
    updatingScrollBars_ = false;
    viewport()->update();
}

int VirtualTextPane::visibleLineCount() const
{
    const int lh = lineHeight();
    return (std::max)(1, viewport()->height() / (std::max)(1, lh));
}

int VirtualTextPane::lineHeight() const
{
    const_cast<virtualtext::PainterCache&>(painterCache_).ensureMetrics(font());
    return painterCache_.lineHeight;
}

int VirtualTextPane::gutterWidth() const
{
    const_cast<virtualtext::PainterCache&>(painterCache_).ensureMetrics(font());
    quint64 lines = displayTotalLines();
    if (lines == 0) lines = 100;
    int digits = 1;
    while (lines >= 10) {
        lines /= 10;
        ++digits;
    }
    digits = qBound(5, digits, 11);
    return digits * painterCache_.charWidth + 20;
}

quint64 VirtualTextPane::topByteOffset() const
{
    if (displayTotalLines() == 0) return 0;
    return displayByteOffsetForLine(firstLine_);
}

quint64 VirtualTextPane::visibleByteSpan() const
{
    const quint64 total = displayTotalLines();
    if (total == 0) return 1;
    const quint64 startOff = displayByteOffsetForLine(firstLine_);
    const quint64 endLine = (std::min)(
        total - 1,
        firstLine_ + static_cast<quint64>(visibleLineCount()));
    const quint64 endOff = displayByteOffsetForLine(endLine);
    return endOff > startOff ? (endOff - startOff) : quint64(1);
}

bool VirtualTextPane::hasSelection() const
{
    return anchorLine_ != cursorLine_ || anchorCol_ != cursorCol_;
}

void VirtualTextPane::normalizedSelection(quint64* startLine, int* startCol,
                                          quint64* endLine, int* endCol) const
{
    quint64 sl = anchorLine_, el = cursorLine_;
    int sc = anchorCol_, ec = cursorCol_;
    if (sl > el || (sl == el && sc > ec)) {
        std::swap(sl, el);
        std::swap(sc, ec);
    }
    if (startLine) *startLine = sl;
    if (startCol) *startCol = sc;
    if (endLine) *endLine = el;
    if (endCol) *endCol = ec;
}

QString VirtualTextPane::copySelectionToClipboard()
{
    if (!source_ || !source_->isOpen() || !hasSelection()) return QString();
    quint64 sl = 0, el = 0;
    int sc = 0, ec = 0;
    normalizedSelection(&sl, &sc, &el, &ec);
    bool truncated = false;
    const QString copied = (patch_ && patch_->isOpen())
        ? patch_->copyRange(sl, sc, el, ec, 8ll * 1024ll * 1024ll, &truncated)
        : source_->copyRange(sl, sc, el, ec, 8ll * 1024ll * 1024ll, &truncated);
    if (QClipboard* cb = QApplication::clipboard()) {
        cb->setText(copied);
    }
    if (truncated) {
        emit copyFeedback(trText("选区超过 8 MiB，已安全截断复制前 8 MiB 内容到剪贴板。"));
    } else {
        emit copyFeedback(trText("已复制 %1 个字符到剪贴板。").arg(copied.size()));
    }
    return copied;
}

void VirtualTextPane::selectAllBounded()
{
    const quint64 total = displayTotalLines();
    if (total == 0) return;
    anchorLine_ = 0;
    anchorCol_ = 0;
    cursorLine_ = total - 1;
    textwindow::PagedLineInfo lastInfo;
    cursorCol_ = readDisplayLine(cursorLine_, &lastInfo) ? static_cast<int>(lastInfo.text.size()) : 0;
    viewport()->update();
    emitCursorPosition();
}

void VirtualTextPane::paintEvent(QPaintEvent* event)
{
    virtualtext::paintVirtualTextPane(this, event);
}

void VirtualTextPane::resizeEvent(QResizeEvent* event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateScrollBars();
}

void VirtualTextPane::wheelEvent(QWheelEvent* event)
{
    if (!event) return;
    if (event->modifiers() & Qt::ControlModifier) {
        const int delta = event->angleDelta().y();
        if (delta != 0) {
            emit fontZoomRequested(delta > 0 ? 1 : -1);
            event->accept();
            return;
        }
    }

    const QPoint pix = event->pixelDelta();
    const QPoint ang = event->angleDelta();

    // Horizontal scroll via horizontal wheel or Shift+wheel
    if ((event->modifiers() & Qt::ShiftModifier) || (ang.x() != 0 && ang.y() == 0) || (pix.x() != 0 && pix.y() == 0)) {
        const int hDelta = pix.x() != 0 ? -pix.x()
            : (ang.x() != 0 ? -(ang.x() / 2) : -(ang.y() / 2));
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() + hDelta);
        event->accept();
        return;
    }

    if (displayTotalLines() == 0) {
        event->ignore();
        return;
    }

    qint64 lineDelta = 0;
    if (!pix.isNull() && pix.y() != 0) {
        wheelPixelRemainder_ += static_cast<qreal>(-pix.y());
        const qreal lh = static_cast<qreal>((std::max)(1, lineHeight()));
        lineDelta = static_cast<qint64>(wheelPixelRemainder_ / lh);
        wheelPixelRemainder_ -= static_cast<qreal>(lineDelta) * lh;
    } else if (ang.y() != 0) {
        wheelPixelRemainder_ = 0.0;
        const int steps = ang.y() / 120;
        lineDelta = steps != 0 ? static_cast<qint64>(-steps * 3) : (ang.y() > 0 ? -1 : 1);
    }
    if (lineDelta != 0) {
        quint64 target = firstLine_;
        if (lineDelta < 0) {
            const quint64 back = static_cast<quint64>(-lineDelta);
            target = firstLine_ > back ? (firstLine_ - back) : 0;
        } else {
            target = firstLine_ + static_cast<quint64>(lineDelta);
        }
        applyFirstLine(target, true);
        syncVerticalBarFromFirstLine();
    }
    event->accept();
}

void VirtualTextPane::mousePressEvent(QMouseEvent* event)
{
    if (!event || displayTotalLines() == 0) {
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }
    if (event->button() == Qt::LeftButton) {
        setFocus(Qt::MouseFocusReason);
        quint64 hitLine = 0;
        int hitCol = 0;
        hitTestPoint(event->pos(), &hitLine, &hitCol);
        cursorLine_ = hitLine;
        cursorCol_ = hitCol;
        if (!(event->modifiers() & Qt::ShiftModifier)) {
            anchorLine_ = hitLine;
            anchorCol_ = hitCol;
        }
        mouseSelecting_ = true;
        viewport()->update();
        emitCursorPosition();
        const int dr = diffRowForLine(hitLine);
        if (dr >= 0) {
            emit diffRowClicked(dr);
        }
        event->accept();
        return;
    }
    QAbstractScrollArea::mousePressEvent(event);
}

void VirtualTextPane::mouseMoveEvent(QMouseEvent* event)
{
    if (!event || !mouseSelecting_ || displayTotalLines() == 0) {
        QAbstractScrollArea::mouseMoveEvent(event);
        return;
    }
    quint64 hitLine = 0;
    int hitCol = 0;
    hitTestPoint(event->pos(), &hitLine, &hitCol);
    if (hitLine != cursorLine_ || hitCol != cursorCol_) {
        cursorLine_ = hitLine;
        cursorCol_ = hitCol;
        viewport()->update();
        emitCursorPosition();
    }
    event->accept();
}

void VirtualTextPane::mouseReleaseEvent(QMouseEvent* event)
{
    if (event && event->button() == Qt::LeftButton) {
        mouseSelecting_ = false;
    }
    QAbstractScrollArea::mouseReleaseEvent(event);
}

void VirtualTextPane::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (!event || event->button() != Qt::LeftButton || displayTotalLines() == 0) {
        QAbstractScrollArea::mouseDoubleClickEvent(event);
        return;
    }
    quint64 hitLine = 0;
    int hitCol = 0;
    hitTestPoint(event->pos(), &hitLine, &hitCol);
    textwindow::PagedLineInfo info;
    if (!readDisplayLine(hitLine, &info) || info.text.isEmpty()) return;
    const int n = info.text.size();
    int s = qBound(0, hitCol, n - 1);
    int e = s;
    if (isWordChar(info.text.at(s))) {
        while (s > 0 && isWordChar(info.text.at(s - 1))) --s;
        while (e < n && isWordChar(info.text.at(e))) ++e;
    } else {
        e = (std::min)(n, s + 1);
    }
    anchorLine_ = hitLine;
    anchorCol_ = s;
    cursorLine_ = hitLine;
    cursorCol_ = e;
    viewport()->update();
    emitCursorPosition();
    event->accept();
}

void VirtualTextPane::contextMenuEvent(QContextMenuEvent* event)
{
    if (!event) return;
    QMenu menu(this);
    QAction* copyAct = menu.addAction(trText("复制选区 (Ctrl+C)"));
    copyAct->setEnabled(hasSelection());
    connect(copyAct, &QAction::triggered, this, [this]() { copySelectionToClipboard(); });

    QAction* selectAllAct = menu.addAction(trText("全选 (Ctrl+A)"));
    selectAllAct->setEnabled(displayTotalLines() > 0);
    connect(selectAllAct, &QAction::triggered, this, &VirtualTextPane::selectAllBounded);

    menu.addSeparator();
    const bool hasDiffs = differences_ && !differences_->isEmpty();
    QAction* adoptToRightAct = menu.addAction(trText("采纳当前差异块到右侧"));
    adoptToRightAct->setEnabled(hasDiffs && currentDiffRow_ >= 0);
    connect(adoptToRightAct, &QAction::triggered, this, [this]() { emit adoptCurrentDiffRequested(true); });

    QAction* adoptToLeftAct = menu.addAction(trText("采纳当前差异块到左侧"));
    adoptToLeftAct->setEnabled(hasDiffs && currentDiffRow_ >= 0);
    connect(adoptToLeftAct, &QAction::triggered, this, [this]() { emit adoptCurrentDiffRequested(false); });

    QAction* undoAct = menu.addAction(trText("撤销本侧采纳 (Ctrl+Z)"));
    undoAct->setEnabled(patch_ && patch_->canUndo());
    connect(undoAct, &QAction::triggered, this, &VirtualTextPane::undoRequested);

    QAction* redoAct = menu.addAction(trText("重做本侧采纳 (Ctrl+Y)"));
    redoAct->setEnabled(patch_ && patch_->canRedo());
    connect(redoAct, &QAction::triggered, this, &VirtualTextPane::redoRequested);

    QAction* saveAct = menu.addAction(trText("流式原子保存本侧 (Ctrl+S)"));
    saveAct->setEnabled(patch_ && patch_->isDirty());
    connect(saveAct, &QAction::triggered, this, &VirtualTextPane::saveRequested);

    menu.addSeparator();
    QAction* findAct = menu.addAction(trText("流式查找 (Ctrl+F)..."));
    connect(findAct, &QAction::triggered, this, &VirtualTextPane::findRequested);

    QAction* gotoAct = menu.addAction(trText("转到行 (Ctrl+G)..."));
    connect(gotoAct, &QAction::triggered, this, &VirtualTextPane::goToLineRequested);

    if (source_ && source_->isOpen() && displayTotalLines() > 0) {
        menu.addSeparator();
        const quint64 off = displayByteOffsetForLine(cursorLine_);
        QAction* binAct = menu.addAction(trText("在二进制比较中打开此偏移 (0x%1)").arg(off, 0, 16).toUpper());
        connect(binAct, &QAction::triggered, this, [this, off]() {
            emit openBinaryOffsetRequested(off);
        });
    }
    menu.exec(event->globalPos());
}

void VirtualTextPane::keyPressEvent(QKeyEvent* event)
{
    const quint64 total = displayTotalLines();
    if (!event || total == 0) {
        QAbstractScrollArea::keyPressEvent(event);
        return;
    }
    if (event->matches(QKeySequence::Undo)) {
        emit undoRequested();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Redo)) {
        emit redoRequested();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Save)) {
        emit saveRequested();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Copy)) {
        copySelectionToClipboard();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::SelectAll)) {
        selectAllBounded();
        event->accept();
        return;
    }
    const bool shift = (event->modifiers() & Qt::ShiftModifier) != 0;
    const bool ctrl = (event->modifiers() & Qt::ControlModifier) != 0;
    const quint64 lastLine = total - 1;
    const quint64 page = static_cast<quint64>((std::max)(1, visibleLineCount() - 1));
    bool moved = false;

    switch (event->key()) {
    case Qt::Key_Up:
        if (cursorLine_ > 0) { --cursorLine_; moved = true; }
        break;
    case Qt::Key_Down:
        if (cursorLine_ < lastLine) { ++cursorLine_; moved = true; }
        break;
    case Qt::Key_PageUp:
        cursorLine_ = cursorLine_ > page ? (cursorLine_ - page) : 0;
        moved = true;
        break;
    case Qt::Key_PageDown:
        cursorLine_ = (std::min)(lastLine, cursorLine_ + page);
        moved = true;
        break;
    case Qt::Key_Home:
        if (ctrl) cursorLine_ = 0;
        cursorCol_ = 0;
        moved = true;
        break;
    case Qt::Key_End: {
        if (ctrl) cursorLine_ = lastLine;
        textwindow::PagedLineInfo li;
        cursorCol_ = readDisplayLine(cursorLine_, &li) ? static_cast<int>(li.text.size()) : 0;
        moved = true;
        break;
    }
    case Qt::Key_Left:
        if (cursorCol_ > 0) {
            --cursorCol_;
            moved = true;
        } else if (cursorLine_ > 0) {
            --cursorLine_;
            textwindow::PagedLineInfo li;
            cursorCol_ = readDisplayLine(cursorLine_, &li) ? static_cast<int>(li.text.size()) : 0;
            moved = true;
        }
        break;
    case Qt::Key_Right: {
        textwindow::PagedLineInfo li;
        const int len = readDisplayLine(cursorLine_, &li) ? static_cast<int>(li.text.size()) : 0;
        if (cursorCol_ < len) {
            ++cursorCol_;
            moved = true;
        } else if (cursorLine_ < lastLine) {
            ++cursorLine_;
            cursorCol_ = 0;
            moved = true;
        }
        break;
    }
    default:
        QAbstractScrollArea::keyPressEvent(event);
        return;
    }

    if (moved) {
        textwindow::PagedLineInfo li;
        if (readDisplayLine(cursorLine_, &li)) {
            cursorCol_ = qBound(0, cursorCol_, static_cast<int>(li.text.size()));
        }
        if (!shift) {
            anchorLine_ = cursorLine_;
            anchorCol_ = cursorCol_;
        }
        ensureCursorVisible();
        viewport()->update();
        emitCursorPosition();
        event->accept();
    }
}

void VirtualTextPane::focusInEvent(QFocusEvent* event)
{
    QAbstractScrollArea::focusInEvent(event);
    emit focused();
    viewport()->update();
}

void VirtualTextPane::focusOutEvent(QFocusEvent* event)
{
    QAbstractScrollArea::focusOutEvent(event);
    viewport()->update();
}

void VirtualTextPane::changeEvent(QEvent* event)
{
    QAbstractScrollArea::changeEvent(event);
    if (event && (event->type() == QEvent::FontChange
                  || event->type() == QEvent::PaletteChange
                  || event->type() == QEvent::StyleChange)) {
        painterCache_.invalidateMetrics();
        updateScrollBars();
        viewport()->update();
    }
}

void VirtualTextPane::updateScrollBars()
{
    updatingScrollBars_ = true;
    const quint64 total = displayTotalLines();
    const quint64 vis = static_cast<quint64>(visibleLineCount());
    const quint64 maxLine = total > vis ? (total - vis) : 0;
    if (firstLine_ > maxLine) firstLine_ = maxLine;

    if (maxLine <= static_cast<quint64>(INT_MAX)) {
        verticalScrollBar()->setRange(0, static_cast<int>(maxLine));
        verticalScrollBar()->setPageStep(static_cast<int>((std::min)(vis, static_cast<quint64>(INT_MAX))));
        verticalScrollBar()->setSingleStep(1);
        verticalScrollBar()->setValue(static_cast<int>(firstLine_));
    } else {
        constexpr int kVirtualMax = 100000000;
        verticalScrollBar()->setRange(0, kVirtualMax);
        verticalScrollBar()->setPageStep(1000);
        verticalScrollBar()->setSingleStep(1);
        const int scaled = static_cast<int>(
            (static_cast<long double>(firstLine_) / static_cast<long double>(maxLine))
            * static_cast<long double>(kVirtualMax));
        verticalScrollBar()->setValue(qBound(0, scaled, kVirtualMax));
    }

    const int textAreaW = (std::max)(1, viewport()->width() - gutterWidth() - 16);
    const int hMax = (std::max)(0, maxLineWidthPx_ - textAreaW);
    horizontalScrollBar()->setRange(0, hMax);
    horizontalScrollBar()->setPageStep(textAreaW);
    horizontalScrollBar()->setSingleStep(painterCache_.charWidth * 4);
    updatingScrollBars_ = false;
}

void VirtualTextPane::applyFirstLine(quint64 newFirstLine, bool emitSignal)
{
    const quint64 total = displayTotalLines();
    const quint64 vis = static_cast<quint64>(visibleLineCount());
    const quint64 maxLine = total > vis ? (total - vis) : 0;
    const quint64 clamped = (std::min)(newFirstLine, maxLine);
    if (firstLine_ == clamped) return;
    firstLine_ = clamped;
    refreshMaxLineWidthEstimate();
    viewport()->update();
    if (emitSignal) {
        emit scrolledVertical(firstLine_);
    }
}

void VirtualTextPane::syncVerticalBarFromFirstLine()
{
    updatingScrollBars_ = true;
    const quint64 total = displayTotalLines();
    const quint64 vis = static_cast<quint64>(visibleLineCount());
    const quint64 maxLine = total > vis ? (total - vis) : 0;
    if (maxLine == 0) {
        verticalScrollBar()->setValue(0);
    } else if (maxLine <= static_cast<quint64>(INT_MAX)) {
        verticalScrollBar()->setValue(static_cast<int>(firstLine_));
    } else {
        const int sbMax = (std::max)(1, verticalScrollBar()->maximum());
        const int scaled = static_cast<int>(
            (static_cast<long double>(firstLine_) / static_cast<long double>(maxLine))
            * static_cast<long double>(sbMax));
        verticalScrollBar()->setValue(qBound(0, scaled, sbMax));
    }
    updatingScrollBars_ = false;
}

void VirtualTextPane::hitTestPoint(const QPoint& pos, quint64* lineOut, int* colOut) const
{
    const int lh = (std::max)(1, lineHeight());
    const int relRow = pos.y() / lh;
    quint64 targetLine = firstLine_;
    if (relRow < 0) {
        const quint64 up = static_cast<quint64>(-relRow);
        targetLine = firstLine_ > up ? (firstLine_ - up) : 0;
    } else {
        targetLine = firstLine_ + static_cast<quint64>(relRow);
    }
    const quint64 total = displayTotalLines();
    if (total > 0) {
        targetLine = (std::min)(targetLine, total - 1);
    } else {
        targetLine = 0;
    }

    int col = 0;
    textwindow::PagedLineInfo info;
    if (readDisplayLine(targetLine, &info)) {
        const qreal relX = static_cast<qreal>(pos.x() - (gutterWidth() + 8) + horizontalScrollBar()->value());
        col = painterCache_.columnAtXOffset(info.text, relX);
    }
    if (lineOut) *lineOut = targetLine;
    if (colOut) *colOut = col;
}

void VirtualTextPane::ensureCursorVisible()
{
    if (displayTotalLines() == 0) return;
    const quint64 vis = static_cast<quint64>(visibleLineCount());
    if (cursorLine_ < firstLine_) {
        applyFirstLine(cursorLine_, true);
        syncVerticalBarFromFirstLine();
    } else if (cursorLine_ >= firstLine_ + vis) {
        applyFirstLine(cursorLine_ - vis + 1, true);
        syncVerticalBarFromFirstLine();
    }
}

void VirtualTextPane::emitCursorPosition()
{
    if (displayTotalLines() == 0) return;
    const quint64 off = displayByteOffsetForLine(cursorLine_);
    emit cursorMoved(cursorLine_ + 1, cursorCol_ + 1, off);
}

void VirtualTextPane::refreshMaxLineWidthEstimate()
{
    const quint64 total = displayTotalLines();
    if (total == 0) {
        maxLineWidthPx_ = 0;
        return;
    }
    painterCache_.ensureMetrics(font());
    const int vis = visibleLineCount();
    int widestChars = 80;
    textwindow::PagedLineInfo info;
    for (int i = 0; i < vis + 2; ++i) {
        const quint64 ln = firstLine_ + static_cast<quint64>(i);
        if (ln >= total) break;
        if (readDisplayLine(ln, &info)) {
            widestChars = (std::max)(widestChars, static_cast<int>(info.text.size()) + 8);
        }
    }
    const int estimatedPx = widestChars * painterCache_.charWidth;
    if (estimatedPx > maxLineWidthPx_) {
        maxLineWidthPx_ = estimatedPx;
        const int textAreaW = (std::max)(1, viewport()->width() - gutterWidth() - 16);
        const int hMax = (std::max)(0, maxLineWidthPx_ - textAreaW);
        updatingScrollBars_ = true;
        horizontalScrollBar()->setRange(0, hMax);
        updatingScrollBars_ = false;
    }
}

int VirtualTextPane::diffRowForLine(quint64 lineIndex0) const
{
    const auto it = std::lower_bound(
        lineDiffTags_.constBegin(), lineDiffTags_.constEnd(), lineIndex0,
        [](const virtualtext::LineDiffTag& t, quint64 ln) { return t.lineIndex0 < ln; });
    if (it != lineDiffTags_.constEnd() && it->lineIndex0 == lineIndex0) {
        return it->diffRow;
    }
    return -1;
}
