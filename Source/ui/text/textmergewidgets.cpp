#include "textmergewidgets.h"
#include "apptheme_tokens.h"
#include "i18n.h"

#include <QEvent>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFormat>
#include <QToolTip>

namespace {


QColor blendTint(const QColor& base, const QColor& accent, qreal alpha)
{
    const qreal inv = 1.0 - alpha;
    return QColor::fromRgbF(
        base.redF() * inv + accent.redF() * alpha,
        base.greenF() * inv + accent.greenF() * alpha,
        base.blueF() * inv + accent.blueF() * alpha);
}

} // namespace

MergeLineGutter::MergeLineGutter(MergeCodeEdit* editor)
    : QWidget(editor), editor_(editor)
{
    setMouseTracking(true);
}

QSize MergeLineGutter::sizeHint() const
{
    return QSize(editor_->gutterWidth(), 0);
}

void MergeLineGutter::paintEvent(QPaintEvent* event)
{
    editor_->paintGutter(event);
}

void MergeLineGutter::mouseMoveEvent(QMouseEvent* event)
{
    editor_->handleGutterHover(event->pos());
    QWidget::mouseMoveEvent(event);
}

void MergeLineGutter::mousePressEvent(QMouseEvent* event)
{
    editor_->handleGutterPress(event);
}

void MergeLineGutter::leaveEvent(QEvent* event)
{
    editor_->handleGutterLeave();
    QWidget::leaveEvent(event);
}

MergeCodeEdit::MergeCodeEdit(QWidget* parent)
    : QPlainTextEdit(parent),
      gutter_(new MergeLineGutter(this))
{
    gutter_->setObjectName(QStringLiteral("mergeLineNumberArea"));
    setMouseTracking(true);
    if (viewport()) viewport()->setMouseTracking(true);
    connect(this, &QPlainTextEdit::blockCountChanged, this, [this](int) {
        updateGutterWidth();
    });
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect& rect, int dy) {
        if (dy != 0) {
            gutter_->scroll(0, dy);
        } else {
            gutter_->update(0, rect.y(), gutter_->width(), rect.height());
        }
        if (rect.contains(viewport()->rect())) {
            updateGutterWidth();
        }
    });
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
        refreshViewportHighlights();
    });
    updateGutterWidth();
}

void MergeCodeEdit::setSourceBarEnabled(bool enabled)
{
    if (sourceBarEnabled_ == enabled) return;
    sourceBarEnabled_ = enabled;
    updateGutterWidth();
    gutter_->update();
}

void MergeCodeEdit::setHasBaseSource(bool hasBase)
{
    if (hasBaseSource_ == hasBase) return;
    hasBaseSource_ = hasBase;
    gutter_->update();
}

void MergeCodeEdit::setLineDiffTags(const QVector<MergeLineTag>& tags)
{
    lineTags_ = tags;
    refreshViewportHighlights();
    gutter_->update();
}

void MergeCodeEdit::setInlineDiffRanges(const QHash<int, QVector<textcompare::InlineDifferenceRange>>& ranges)
{
    inlineDiffRanges_ = ranges;
    refreshViewportHighlights();
}

void MergeCodeEdit::setOutputLineMetas(const QVector<OutputLineMeta>& metas)
{
    outputMetas_ = metas;
    refreshViewportHighlights();
    gutter_->update();
}

int MergeCodeEdit::sectionIndexAtBlock(int blockNumber) const
{
    if (blockNumber < 0 || blockNumber >= outputMetas_.size()) return -1;
    const OutputLineMeta& meta = outputMetas_.at(blockNumber);
    return meta.clickable ? meta.sectionIndex : -1;
}

int MergeCodeEdit::trackedSectionIndexAtBlock(int blockNumber) const
{
    if (blockNumber < 0 || blockNumber >= outputMetas_.size()) return -1;
    return outputMetas_.at(blockNumber).sectionIndex;
}

MergeLineTag MergeCodeEdit::outputTagAtBlock(int blockNumber) const
{
    if (blockNumber < 0 || blockNumber >= outputMetas_.size()) return MergeLineTag::Normal;
    return outputMetas_.at(blockNumber).tag;
}

void MergeCodeEdit::setProvenanceHighlight(int startLine0, int endLine0, int role)
{
    const int normalizedEnd = qMax(startLine0, endLine0);
    if (provenanceStartLine_ == startLine0 && provenanceEndLine_ == normalizedEnd
        && provenanceRole_ == role) {
        return;
    }
    provenanceStartLine_ = startLine0;
    provenanceEndLine_ = normalizedEnd;
    provenanceRole_ = role;
    setProperty("provenanceStartLine", provenanceStartLine_);
    setProperty("provenanceEndLine", provenanceEndLine_);
    setProperty("provenanceRole", provenanceRole_);
    refreshViewportHighlights();
    gutter_->update();
}

void MergeCodeEdit::clearProvenanceHighlight()
{
    if (provenanceStartLine_ < 0 && provenanceEndLine_ < 0 && provenanceRole_ < 0) return;
    provenanceStartLine_ = -1;
    provenanceEndLine_ = -1;
    provenanceRole_ = -1;
    setProperty("provenanceStartLine", -1);
    setProperty("provenanceEndLine", -1);
    setProperty("provenanceRole", -1);
    refreshViewportHighlights();
    gutter_->update();
}

int MergeCodeEdit::provenanceStartLine() const { return provenanceStartLine_; }
int MergeCodeEdit::provenanceEndLine() const { return provenanceEndLine_; }
int MergeCodeEdit::provenanceRole() const { return provenanceRole_; }

bool MergeCodeEdit::visibleBlockRange(int* firstOut, int* lastOut) const
{
    QTextBlock b = firstVisibleBlock();
    if (!b.isValid()) return false;
    const int first = b.blockNumber();
    int last = first;
    const int vpH = viewport() ? viewport()->height() : height();
    qreal top = blockBoundingGeometry(b).translated(contentOffset()).top();
    while (b.isValid() && top <= vpH) {
        if (b.isVisible()) last = b.blockNumber();
        top += blockBoundingRect(b).height();
        b = b.next();
    }
    if (firstOut) *firstOut = first;
    if (lastOut) *lastOut = last;
    return true;
}

bool MergeCodeEdit::blockVerticalSpan(int firstBlock, int lastBlock,
                                      int* topY, int* bottomY,
                                      bool* hasValidBlock) const
{
    if (hasValidBlock) *hasValidBlock = false;
    if (firstBlock < 0 || lastBlock < firstBlock) return false;
    const int count = document()->blockCount();
    if (count <= 0) return false;
    const int clampedFirst = qBound(0, firstBlock, count - 1);
    const int clampedLast = qBound(clampedFirst, lastBlock, count - 1);
    const QTextBlock bFirst = document()->findBlockByNumber(clampedFirst);
    const QTextBlock bLast = document()->findBlockByNumber(clampedLast);
    if (!bFirst.isValid() || !bLast.isValid()) return false;
    if (hasValidBlock) *hasValidBlock = true;
    const QPointF off = contentOffset();
    const qreal top = blockBoundingGeometry(bFirst).translated(off).top();
    const qreal bot = blockBoundingGeometry(bLast).translated(off).bottom();
    const int vpH = viewport() ? viewport()->height() : height();
    if (topY) *topY = qRound(top);
    if (bottomY) *bottomY = qRound(bot);
    return bot >= 0.0 && top <= static_cast<qreal>(vpH);
}

QVector<MergeCodeEdit::InlinePillSpec> MergeCodeEdit::inlineConflictPillsForBlock(
    const QTextBlock& block, int topY, int lineH) const
{
    QVector<InlinePillSpec> pills;
    if (!sourceBarEnabled_ || !block.isValid() || !viewport()) return pills;
    const int blk = block.blockNumber();
    if (blk < 0 || blk >= outputMetas_.size()) return pills;
    const OutputLineMeta& meta = outputMetas_.at(blk);
    if (!meta.clickable || !meta.sectionFirstLine || meta.tag != MergeLineTag::Conflict) return pills;

    struct PillDef { int code; QString text; };
    QVector<PillDef> defs;
    defs.append({1, i18n::tr("左")});
    if (hasBaseSource_) defs.append({0, i18n::tr("基准")});
    defs.append({2, i18n::tr("右")});
    defs.append({3, i18n::tr("左+右")});
    defs.append({4, i18n::tr("右+左")});

    QFont pillFont = font();
    pillFont.setPointSizeF(qMax<qreal>(7.5, pillFont.pointSizeF() - 1.5));
    pillFont.setWeight(QFont::Medium);
    const QFontMetrics fm(pillFont);
    const int pillH = qBound(14, lineH - 2, 18);
    const int pillY = topY + qMax(0, (lineH - pillH) / 2);
    const int gap = 4;
    int totalW = 0;
    QVector<int> widths;
    widths.reserve(defs.size());
    for (const auto& d : defs) {
        const int w = fm.horizontalAdvance(d.text) + 12;
        widths.append(w);
        totalW += w;
    }
    totalW += gap * qMax(0, defs.size() - 1);

    const int textEndX = qRound(contentOffset().x()) + fontMetrics().horizontalAdvance(block.text()) + 14;
    const int vpW = viewport()->width();
    int x = qMax(textEndX, vpW - totalW - 8);
    if (x + totalW > vpW - 4 && vpW - totalW - 4 >= 8) {
        x = vpW - totalW - 4;
    }
    pills.reserve(defs.size());
    for (int i = 0; i < defs.size(); ++i) {
        pills.append(InlinePillSpec{defs.at(i).code, defs.at(i).text, QRect(x, pillY, widths.at(i), pillH)});
        x += widths.at(i) + gap;
    }
    return pills;
}

bool MergeCodeEdit::hitTestInlineConflictPill(const QPoint& pos, int* blockOut,
                                              int* choiceOut, QString* tipOut) const
{
    if (!sourceBarEnabled_ || !viewport()) return false;
    QTextBlock b = firstVisibleBlock();
    const int vpH = viewport()->height();
    while (b.isValid()) {
        const QRectF geom = blockBoundingGeometry(b).translated(contentOffset());
        const int topY = qRound(geom.top());
        const int lineH = qMax(1, qRound(blockBoundingRect(b).height()));
        if (topY > vpH) break;
        if (b.isVisible() && pos.y() >= topY && pos.y() < topY + lineH) {
            const auto pills = inlineConflictPillsForBlock(b, topY, lineH);
            for (const auto& pill : pills) {
                if (pill.rect.contains(pos)) {
                    if (blockOut) *blockOut = b.blockNumber();
                    if (choiceOut) *choiceOut = pill.choiceCode;
                    if (tipOut) {
                        switch (pill.choiceCode) {
                        case 0: *tipOut = i18n::tr("就地采纳基准并解决此冲突"); break;
                        case 1: *tipOut = i18n::tr("就地采纳左侧并解决此冲突"); break;
                        case 2: *tipOut = i18n::tr("就地采纳右侧并解决此冲突"); break;
                        case 3: *tipOut = i18n::tr("就地采纳两侧（先左后右）并解决此冲突"); break;
                        case 4: *tipOut = i18n::tr("就地采纳两侧（先右后左）并解决此冲突"); break;
                        default: break;
                        }
                    }
                    return true;
                }
            }
            return false;
        }
        b = b.next();
    }
    return false;
}

QRect MergeCodeEdit::inlineConflictPillRect(int blockNumber, int choiceCode) const
{
    if (!sourceBarEnabled_ || blockNumber < 0) return QRect();
    const QTextBlock b = document()->findBlockByNumber(blockNumber);
    if (!b.isValid() || !b.isVisible()) return QRect();
    const QRectF geom = blockBoundingGeometry(b).translated(contentOffset());
    const int topY = qRound(geom.top());
    const int lineH = qMax(1, qRound(blockBoundingRect(b).height()));
    const auto pills = inlineConflictPillsForBlock(b, topY, lineH);
    for (const auto& p : pills) {
        if (p.choiceCode == choiceCode) return p.rect;
    }
    return QRect();
}

int MergeCodeEdit::visibleInlineConflictPillCount() const
{
    if (!sourceBarEnabled_ || !viewport()) return 0;
    int count = 0;
    QTextBlock b = firstVisibleBlock();
    const int vpH = viewport()->height();
    while (b.isValid()) {
        const QRectF geom = blockBoundingGeometry(b).translated(contentOffset());
        const int topY = qRound(geom.top());
        const int lineH = qMax(1, qRound(blockBoundingRect(b).height()));
        if (topY > vpH) break;
        if (b.isVisible()) count += inlineConflictPillsForBlock(b, topY, lineH).size();
        b = b.next();
    }
    return count;
}

void MergeCodeEdit::setActiveHighlightRange(int startLine0, int endLine0)
{
    activeStartLine_ = startLine0;
    activeEndLine_ = endLine0;
    activeCharStart_ = -1;
    activeCharEnd_ = -1;
    refreshViewportHighlights();
}

void MergeCodeEdit::setActiveCharRange(int startPos, int endPos)
{
    activeCharStart_ = startPos;
    activeCharEnd_ = endPos;
    activeStartLine_ = -1;
    activeEndLine_ = -1;
    refreshViewportHighlights();
}

void MergeCodeEdit::clearActiveHighlight()
{
    activeStartLine_ = -1;
    activeEndLine_ = -1;
    activeCharStart_ = -1;
    activeCharEnd_ = -1;
    refreshViewportHighlights();
}

void MergeCodeEdit::setAnchorLines(const QVector<int>& lines0)
{
    anchorLines_ = lines0;
    refreshViewportHighlights();
}

void MergeCodeEdit::setSearchHighlight(int startPos, int endPos)
{
    searchStartPos_ = startPos;
    searchEndPos_ = endPos;
    refreshViewportHighlights();
}

void MergeCodeEdit::clearSearchHighlight()
{
    if (searchStartPos_ < 0 && searchEndPos_ < 0) return;
    searchStartPos_ = -1;
    searchEndPos_ = -1;
    refreshViewportHighlights();
}

int MergeCodeEdit::lineNumberColumnWidth() const
{
    int digits = 1;
    int maxLine = qMax(1, blockCount());
    while (maxLine >= 10) {
        maxLine /= 10;
        ++digits;
    }
    return 14 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

int MergeCodeEdit::gutterWidth() const
{
    const int numW = lineNumberColumnWidth();
    if (!sourceBarEnabled_) return numW;
    return numW + sourceBarColumnWidth() * 3 + 6;
}

QRect MergeCodeEdit::sourceBarCellRect(int blockNumber, int column) const
{
    if (!sourceBarEnabled_ || column < 0 || column > 2 || blockNumber < 0) {
        return QRect();
    }
    const QTextBlock block = document()->findBlockByNumber(blockNumber);
    if (!block.isValid() || !block.isVisible()) return QRect();
    const int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    const int h = qMax(1, qRound(blockBoundingRect(block).height()));
    const int x0 = lineNumberColumnWidth() + 2 + column * (sourceBarColumnWidth() + 1);
    return QRect(x0, top, sourceBarColumnWidth(), h);
}

int MergeCodeEdit::hitTestBlock(int y) const
{
    QTextBlock block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    while (block.isValid() && top <= gutter_->height()) {
        const int h = qRound(blockBoundingRect(block).height());
        if (block.isVisible() && y >= top && y < top + h) {
            return block.blockNumber();
        }
        top += h;
        block = block.next();
    }
    return -1;
}

int MergeCodeEdit::hitTestSourceColumn(int x) const
{
    if (!sourceBarEnabled_) return -1;
    const int barStart = lineNumberColumnWidth() + 2;
    if (x < barStart) return -1;
    const int stride = sourceBarColumnWidth() + 1;
    const int col = (x - barStart) / stride;
    return (col >= 0 && col <= 2) ? col : -1;
}

QColor MergeCodeEdit::diffTintFor(MergeLineTag tag, bool dark) const
{
    const QColor baseBg = palette().color(QPalette::Base);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    switch (tag) {
    case MergeLineTag::LeftDiff: {
        const QColor c = apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
        return blendTint(baseBg, c, dark ? 0.22 : 0.14);
    }
    case MergeLineTag::BaseDiff:
        return blendTint(baseBg, tk.success, dark ? 0.18 : 0.12);
    case MergeLineTag::RightDiff: {
        const QColor c = apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
        return blendTint(baseBg, c, dark ? 0.22 : 0.14);
    }
    case MergeLineTag::BothDiff: {
        const QColor c = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
        return blendTint(baseBg, c, dark ? 0.18 : 0.12);
    }
    case MergeLineTag::Conflict: {
        const QColor c = apptheme::diffColor(apptheme::DiffColorRole::Conflict, dark);
        return blendTint(baseBg, c, dark ? 0.28 : 0.18);
    }
    case MergeLineTag::Manual:
        return blendTint(baseBg, tk.textMuted, dark ? 0.16 : 0.09);
    case MergeLineTag::AutoMerged: {
        const QColor c = apptheme::diffColor(apptheme::DiffColorRole::Moved, dark);
        return blendTint(baseBg, c, dark ? 0.26 : 0.18);
    }
    case MergeLineTag::Normal:
        break;
    }
    return QColor();
}

QColor MergeCodeEdit::barColorFor(int col, bool dark) const
{
    const apptheme::Tokens tk = apptheme::tokens(dark);
    if (col == 0) return tk.accent;
    if (col == 1) return tk.success;
    return tk.warning;
}

void MergeCodeEdit::refreshViewportHighlights()
{
    QList<QTextEdit::ExtraSelection> selections;
    const bool dark = apptheme::isDarkPalette(this);
    QTextDocument* doc = document();
    const int maxPos = qMax(0, doc->characterCount() - 1);

    // 1. Viewport-sliced full-document diff / output source tint
    QTextBlock block = firstVisibleBlock();
    const int firstVisLine = block.isValid() ? block.blockNumber() : 0;
    int lastVisLine = firstVisLine;
    const int viewBottom = viewport()->height() + fontMetrics().height() * 2;
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    while (block.isValid() && top <= viewBottom) {
        const int lineIdx = block.blockNumber();
        lastVisLine = lineIdx;
        MergeLineTag tag = MergeLineTag::Normal;
        if (sourceBarEnabled_) {
            if (lineIdx >= 0 && lineIdx < outputMetas_.size()) {
                tag = outputMetas_.at(lineIdx).tag;
            }
        } else if (lineIdx >= 0 && lineIdx < lineTags_.size()) {
            tag = lineTags_.at(lineIdx);
        }
        if (tag != MergeLineTag::Normal) {
            const QColor tint = diffTintFor(tag, dark);
            if (tint.isValid()) {
                QTextEdit::ExtraSelection sel;
                sel.cursor = QTextCursor(block);
                sel.format.setProperty(QTextFormat::FullWidthSelection, true);
                sel.format.setBackground(tint);
                selections.append(sel);
            }
        }
        const auto inlIt = inlineDiffRanges_.constFind(lineIdx);
        if (inlIt != inlineDiffRanges_.constEnd() && !inlIt.value().isEmpty()) {
            const int blkPos = block.position();
            const int blkLen = block.text().size();
            const apptheme::Tokens tk = apptheme::tokens(dark);
            const QColor inlTone = (tag == MergeLineTag::Conflict) ? tk.danger : tk.accent;
            const QColor inlBg = apptheme::blendOver(
                QColor(inlTone.red(), inlTone.green(), inlTone.blue(), dark ? 96 : 52), tk.surface);
            const QColor inlFg = (tag == MergeLineTag::Conflict) ? tk.dangerText : tk.textPrimary;
            for (const auto& r : inlIt.value()) {
                const int s = qBound(0, r.start, blkLen);
                const int e = qBound(s, r.start + r.length, blkLen);
                if (e <= s) continue;
                QTextEdit::ExtraSelection inlSel;
                inlSel.cursor = QTextCursor(doc);
                inlSel.cursor.setPosition(blkPos + s);
                inlSel.cursor.setPosition(blkPos + e, QTextCursor::KeepAnchor);
                inlSel.format.setBackground(inlBg);
                inlSel.format.setForeground(inlFg);
                selections.append(inlSel);
            }
        }
        top += qRound(blockBoundingRect(block).height());
        block = block.next();
    }

    // 2. Active conflict focus highlight (clamped to visible viewport for O(viewport) performance)
    const apptheme::Tokens activeTk = apptheme::tokens(dark);
    const QColor activeBg = apptheme::blendOver(
        QColor(activeTk.warning.red(), activeTk.warning.green(), activeTk.warning.blue(), dark ? 76 : 48),
        activeTk.surface);
    const QColor activeFg = activeTk.textPrimary;
    if (activeCharStart_ >= 0 && activeCharEnd_ > activeCharStart_) {
        QTextEdit::ExtraSelection sel;
        sel.cursor = QTextCursor(doc);
        sel.cursor.setPosition(qMin(activeCharStart_, maxPos));
        sel.cursor.setPosition(qMin(activeCharEnd_, maxPos), QTextCursor::KeepAnchor);
        sel.format.setBackground(activeBg);
        sel.format.setForeground(activeFg);
        selections.append(sel);
    } else if (activeStartLine_ >= 0) {
        const int endLine = qMax(activeStartLine_, activeEndLine_);
        const int visStart = qMax(activeStartLine_, firstVisLine);
        const int visEnd = qMin(endLine, lastVisLine);
        for (int ln = visStart; ln <= visEnd; ++ln) {
            const QTextBlock b = doc->findBlockByNumber(ln);
            if (!b.isValid()) break;
            QTextEdit::ExtraSelection sel;
            sel.cursor = QTextCursor(b);
            sel.format.setProperty(QTextFormat::FullWidthSelection, true);
            sel.format.setBackground(activeBg);
            selections.append(sel);
        }
    }

    // 2b. Output-to-source provenance reverse highlight (clamped to visible viewport)
    if (provenanceStartLine_ >= 0) {
        const QColor provAccent = (provenanceRole_ == 0) ? activeTk.accent
            : (provenanceRole_ == 1 ? activeTk.success
               : (provenanceRole_ == 2 ? activeTk.warning : activeTk.danger));
        const QColor provBg = apptheme::blendOver(
            QColor(provAccent.red(), provAccent.green(), provAccent.blue(), dark ? 64 : 38),
            activeTk.surface);
        const int visStart = qMax(provenanceStartLine_, firstVisLine);
        const int visEnd = qMin(qMax(provenanceStartLine_, provenanceEndLine_), lastVisLine);
        for (int ln = visStart; ln <= visEnd; ++ln) {
            const QTextBlock b = doc->findBlockByNumber(ln);
            if (!b.isValid()) break;
            QTextEdit::ExtraSelection sel;
            sel.cursor = QTextCursor(b);
            sel.format.setProperty(QTextFormat::FullWidthSelection, true);
            sel.format.setBackground(provBg);
            selections.append(sel);
        }
    }

    // 3. Manual anchor lines
    const QColor anchorBg = apptheme::blendOver(
        QColor(activeTk.success.red(), activeTk.success.green(), activeTk.success.blue(), dark ? 48 : 30),
        activeTk.surface);
    for (int ln : anchorLines_) {
        if (ln < 0) continue;
        const QTextBlock b = doc->findBlockByNumber(ln);
        if (!b.isValid()) continue;
        QTextEdit::ExtraSelection sel;
        sel.cursor = QTextCursor(b);
        sel.format.setProperty(QTextFormat::FullWidthSelection, true);
        sel.format.setBackground(anchorBg);
        selections.append(sel);
    }

    // 4. Current find match highlight
    if (searchStartPos_ >= 0 && searchEndPos_ > searchStartPos_) {
        QTextEdit::ExtraSelection sel;
        sel.cursor = QTextCursor(doc);
        sel.cursor.setPosition(qMin(searchStartPos_, maxPos));
        sel.cursor.setPosition(qMin(searchEndPos_, maxPos), QTextCursor::KeepAnchor);
        sel.format.setBackground(activeTk.warning);
        sel.format.setForeground(dark ? activeTk.canvas : activeTk.textPrimary);
        selections.append(sel);
    }

    setExtraSelections(selections);
}

void MergeCodeEdit::paintGutter(QPaintEvent* event)
{
    QPainter painter(gutter_);
    const bool dark = apptheme::isDarkPalette(this);
    const QColor bg = palette().color(QPalette::AlternateBase);
    painter.fillRect(event->rect(), bg);
    painter.setPen(palette().color(QPalette::Mid));
    painter.drawLine(gutter_->width() - 1, event->rect().top(),
                     gutter_->width() - 1, event->rect().bottom());
    painter.setFont(font());

    const int numW = lineNumberColumnWidth();
    const int barStart = numW + 2;
    const int colW = sourceBarColumnWidth();
    const int stride = colW + 1;

    if (sourceBarEnabled_) {
        painter.setPen(palette().color(QPalette::Mid));
        painter.drawLine(numW, event->rect().top(), numW, event->rect().bottom());
    }

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    const QColor numColor = palette().color(QPalette::PlaceholderText);
    const QColor resolvedNumColor = numColor.isValid() ? numColor : palette().color(QPalette::Text);
    const QColor conflictColor = apptheme::diffColor(apptheme::DiffColorRole::Conflict, dark);
    const apptheme::Tokens gutterTk = apptheme::tokens(dark);
    const QColor manualColor = gutterTk.textSecondary;
    QColor trackColor = gutterTk.borderStrong;
    trackColor.setAlpha(dark ? 38 : 28);

    QFont badgeFont = font();
    badgeFont.setPointSize(qMax(6, badgeFont.pointSize() - 3));
    badgeFont.setBold(true);

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const int h = qMax(1, bottom - top);
            if (!sourceBarEnabled_ && provenanceStartLine_ >= 0
                && blockNumber >= provenanceStartLine_ && blockNumber <= provenanceEndLine_) {
                const QColor provCol = (provenanceRole_ == 0) ? gutterTk.accent
                    : (provenanceRole_ == 1 ? gutterTk.success
                       : (provenanceRole_ == 2 ? gutterTk.warning : gutterTk.danger));
                painter.fillRect(QRect(0, top, 3, h), provCol);
            }
            painter.setFont(font());
            painter.setPen(resolvedNumColor);
            painter.drawText(0, top, numW - 6, fontMetrics().height(),
                             Qt::AlignRight | Qt::AlignVCenter,
                             QString::number(blockNumber + 1));

            if (sourceBarEnabled_) {
                OutputLineMeta meta;
                if (blockNumber >= 0 && blockNumber < outputMetas_.size()) {
                    meta = outputMetas_.at(blockNumber);
                }
                const bool isHoveredRow = (blockNumber == hoverBlock_ && meta.clickable);
                for (int col = 0; col < 3; ++col) {
                    const QRect cell(barStart + col * stride, top, colW, h);
                    const bool baseDisabled = (col == 1 && !hasBaseSource_);
                    bool lit = false;
                    QColor fill = trackColor;
                    if (!baseDisabled) {
                        if (meta.tag == MergeLineTag::Conflict) {
                            lit = true;
                            fill = conflictColor;
                        } else if (meta.tag == MergeLineTag::LeftDiff && col == 0) {
                            lit = true;
                            fill = barColorFor(0, dark);
                        } else if (meta.tag == MergeLineTag::BaseDiff && col == 1) {
                            lit = true;
                            fill = barColorFor(1, dark);
                        } else if (meta.tag == MergeLineTag::RightDiff && col == 2) {
                            lit = true;
                            fill = barColorFor(2, dark);
                        } else if (meta.tag == MergeLineTag::BothDiff && (col == 0 || col == 2)) {
                            lit = true;
                            fill = barColorFor(col, dark);
                        } else if (meta.tag == MergeLineTag::AutoMerged && (col == 0 || col == 2)) {
                            lit = true;
                            const QColor mv = apptheme::diffColor(apptheme::DiffColorRole::Moved, dark);
                            fill = dark ? mv.lighter(240) : mv.darker(190);
                        } else if (meta.tag == MergeLineTag::Manual) {
                            lit = true;
                            fill = manualColor;
                        }
                    }
                    if (isHoveredRow && hoverCol_ == col && !baseDisabled) {
                        fill = barColorFor(col, dark).lighter(dark ? 125 : 115);
                        lit = true;
                    } else if (!lit && meta.clickable && meta.sectionFirstLine && !baseDisabled) {
                        fill = apptheme::blendOver(gutterTk.borderStrong, gutterTk.surface);
                    }
                    painter.fillRect(cell, fill);
                    if (meta.clickable && meta.sectionFirstLine && !baseDisabled) {
                        painter.setFont(badgeFont);
                        if (lit) {
                            painter.setPen(!apptheme::isDarkColor(fill, 0.45) ? gutterTk.textPrimary : QColor(Qt::white));
                        } else {
                            painter.setPen(gutterTk.textPrimary);
                        }
                        const QString glyph = col == 0 ? QStringLiteral("L")
                            : (col == 1 ? QStringLiteral("B") : QStringLiteral("R"));
                        painter.drawText(cell, Qt::AlignCenter, glyph);
                    }
                }
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void MergeCodeEdit::handleGutterHover(const QPoint& pos)
{
    if (!sourceBarEnabled_) {
        gutter_->unsetCursor();
        return;
    }
    const int blk = hitTestBlock(pos.y());
    const int col = hitTestSourceColumn(pos.x());
    const bool clickable = blk >= 0 && blk < outputMetas_.size() && outputMetas_.at(blk).clickable;
    const bool colUsable = !(col == 1 && !hasBaseSource_);

    if (blk != hoverBlock_ || col != hoverCol_) {
        hoverBlock_ = blk;
        hoverCol_ = col;
        gutter_->update();
    }

    if (clickable && colUsable) {
        gutter_->setCursor(Qt::PointingHandCursor);
        QString tip;
        if (col == 0) tip = i18n::tr("点击采纳左侧内容（右键可切换两侧顺序）");
        else if (col == 1) tip = i18n::tr("点击采纳基准内容（右键可切换两侧顺序）");
        else if (col == 2) tip = i18n::tr("点击采纳右侧内容（右键可切换两侧顺序）");
        else tip = i18n::tr("点击循环切换此区块来源（左 / 基准 / 右 / 先左后右 / 先右后左）");
        gutter_->setToolTip(tip);
    } else if (clickable && col == 1 && !hasBaseSource_) {
        gutter_->setCursor(Qt::ForbiddenCursor);
        gutter_->setToolTip(i18n::tr("两方合并模式无基准文件"));
    } else {
        gutter_->unsetCursor();
        gutter_->setToolTip(QString());
    }
}

void MergeCodeEdit::handleGutterPress(QMouseEvent* event)
{
    if (!sourceBarEnabled_ || !event) return;
    const int blk = hitTestBlock(event->pos().y());
    if (blk < 0 || blk >= outputMetas_.size() || !outputMetas_.at(blk).clickable) {
        return;
    }
    if (event->button() == Qt::RightButton) {
        emit gutterContextMenuRequested(blk, gutter_->mapToGlobal(event->pos()));
        return;
    }
    if (event->button() != Qt::LeftButton) return;
    const int col = hitTestSourceColumn(event->pos().x());
    if (col == 1 && !hasBaseSource_) return;
    emit gutterSourceClicked(blk, col);
}

void MergeCodeEdit::handleGutterLeave()
{
    if (hoverBlock_ >= 0 || hoverCol_ >= -1) {
        hoverBlock_ = -1;
        hoverCol_ = -2;
        gutter_->update();
    }
    gutter_->unsetCursor();
}

void MergeCodeEdit::paintEvent(QPaintEvent* event)
{
    QPlainTextEdit::paintEvent(event);
    if (!sourceBarEnabled_ || !viewport() || !event) return;

    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing, true);
    const bool dark = apptheme::isDarkPalette(this);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    QFont pillFont = font();
    pillFont.setPointSizeF(qMax<qreal>(7.5, pillFont.pointSizeF() - 1.5));
    pillFont.setWeight(QFont::Medium);
    painter.setFont(pillFont);

    QTextBlock b = firstVisibleBlock();
    const int vpBottom = event->rect().bottom();
    while (b.isValid()) {
        const QRectF geom = blockBoundingGeometry(b).translated(contentOffset());
        const int topY = qRound(geom.top());
        const int lineH = qMax(1, qRound(blockBoundingRect(b).height()));
        if (topY > vpBottom) break;
        if (b.isVisible() && topY + lineH >= event->rect().top()) {
            const auto pills = inlineConflictPillsForBlock(b, topY, lineH);
            const int blkNum = b.blockNumber();
            for (const auto& pill : pills) {
                const bool hovered = (blkNum == hoverPillBlock_ && pill.choiceCode == hoverPillChoice_);
                const QColor bg = hovered ? tk.accentFill : tk.surface;
                const QColor border = hovered ? tk.accentFill : tk.borderStrong;
                const QColor fg = hovered ? QColor(Qt::white) : tk.textPrimary;
                painter.setPen(QPen(border, 1.0));
                painter.setBrush(bg);
                painter.drawRoundedRect(QRectF(pill.rect).adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);
                painter.setPen(fg);
                painter.drawText(pill.rect, Qt::AlignCenter, pill.label);
            }
        }
        b = b.next();
    }
}

void MergeCodeEdit::mouseMoveEvent(QMouseEvent* event)
{
    if (sourceBarEnabled_ && event) {
        int blk = -1;
        int choice = -1;
        QString tip;
        if (hitTestInlineConflictPill(event->pos(), &blk, &choice, &tip)) {
            if (blk != hoverPillBlock_ || choice != hoverPillChoice_) {
                hoverPillBlock_ = blk;
                hoverPillChoice_ = choice;
                if (viewport()) viewport()->update();
            }
            if (viewport()) {
                viewport()->setCursor(Qt::PointingHandCursor);
                viewport()->setToolTip(tip);
            }
            event->accept();
            return;
        }
        if (hoverPillBlock_ >= 0 || hoverPillChoice_ >= 0) {
            hoverPillBlock_ = -1;
            hoverPillChoice_ = -1;
            if (viewport()) {
                viewport()->setCursor(Qt::IBeamCursor);
                viewport()->setToolTip(QString());
                viewport()->update();
            }
        }
    }
    QPlainTextEdit::mouseMoveEvent(event);
}

void MergeCodeEdit::mousePressEvent(QMouseEvent* event)
{
    if (sourceBarEnabled_ && event && event->button() == Qt::LeftButton) {
        int blk = -1;
        int choice = -1;
        if (hitTestInlineConflictPill(event->pos(), &blk, &choice, nullptr)) {
            hoverPillBlock_ = -1;
            hoverPillChoice_ = -1;
            if (viewport()) {
                viewport()->setCursor(Qt::IBeamCursor);
                viewport()->update();
            }
            emit conflictInlineActionClicked(blk, choice);
            event->accept();
            return;
        }
    }
    QPlainTextEdit::mousePressEvent(event);
}

void MergeCodeEdit::leaveEvent(QEvent* event)
{
    if (hoverPillBlock_ >= 0 || hoverPillChoice_ >= 0) {
        hoverPillBlock_ = -1;
        hoverPillChoice_ = -1;
        if (viewport()) {
            viewport()->setCursor(Qt::IBeamCursor);
            viewport()->setToolTip(QString());
            viewport()->update();
        }
    }
    QPlainTextEdit::leaveEvent(event);
}

void MergeCodeEdit::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    updateGutterWidth();
    refreshViewportHighlights();
}

void MergeCodeEdit::changeEvent(QEvent* event)
{
    QPlainTextEdit::changeEvent(event);
    if (event && (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)) {
        updateGutterWidth();
        gutter_->update();
    } else if (event && event->type() == QEvent::PaletteChange) {
        refreshViewportHighlights();
        gutter_->update();
    }
}

void MergeCodeEdit::updateGutterWidth()
{
    const int w = gutterWidth();
    setViewportMargins(w + 2, 0, 6, 0);
    const QRect cr = contentsRect();
    const QRect vp = viewport() ? viewport()->geometry() : cr;
    gutter_->setGeometry(QRect(
        vp.width() > 0 ? (std::max)(0, vp.left() - w - 2) : cr.left(),
        vp.height() > 0 ? vp.top() : cr.top(),
        w,
        vp.height() > 0 ? vp.height() : cr.height()));
}
