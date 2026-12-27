#include "textmergewidgets.h"
#include "apptheme.h"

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

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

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
        if (col == 0) tip = text("点击采纳左侧内容（右键可切换两侧顺序）");
        else if (col == 1) tip = text("点击采纳基准内容（右键可切换两侧顺序）");
        else if (col == 2) tip = text("点击采纳右侧内容（右键可切换两侧顺序）");
        else tip = text("点击循环切换此区块来源（左 / 基准 / 右 / 先左后右 / 先右后左）");
        gutter_->setToolTip(tip);
    } else if (clickable && col == 1 && !hasBaseSource_) {
        gutter_->setCursor(Qt::ForbiddenCursor);
        gutter_->setToolTip(text("两方合并模式无基准文件"));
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

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSizePolicy>
#include <QSplitter>
#include <QVBoxLayout>

#include "workflowux.h"

namespace textmergewidgets {

QWidget* createPathField(const QString& badge,
                         const QString& toolTip,
                         QLineEdit* edit,
                         QPushButton* button,
                         QWidget* parent)
{
    auto* container = new QFrame(parent);
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    auto* label = new QLabel(badge, container);
    label->setToolTip(toolTip);
    label->setAccessibleName(toolTip);
    label->setBuddy(edit);
    label->setProperty("paneHeader", true);
    workflowux::configurePathField(label, edit, button, toolTip + QString::fromUtf8("路径"));
    label->setMinimumWidth(32);
    label->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    label->setAlignment(Qt::AlignCenter);
    edit->setMinimumWidth(0);
    layout->addWidget(label);
    layout->addWidget(edit, 1);
    layout->addWidget(button);
    return container;
}

QWidget* createSourcePane(const QString& title,
                          QPlainTextEdit* editor,
                          QWidget* parent,
                          QWidget* headerTrailing,
                          QWidget* headerExtra,
                          QWidget* trailingWidget)
{
    auto* pane = new QFrame(parent);
    pane->setProperty("surfacePane", true);
    auto* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    if (!title.isEmpty() || headerTrailing || headerExtra) {
        auto* headerRow = new QWidget(pane);
        auto* headerLayout = new QHBoxLayout(headerRow);
        headerLayout->setContentsMargins(8, 4, 8, 4);
        headerLayout->setSpacing(8);
        if (!title.isEmpty()) {
            auto* header = new QLabel(title, headerRow);
            header->setProperty("paneHeader", true);
            headerLayout->addWidget(header);
        }
        if (headerExtra) {
            headerExtra->setParent(headerRow);
            headerLayout->addWidget(headerExtra);
        }
        headerLayout->addStretch(1);
        if (headerTrailing) {
            headerTrailing->setParent(headerRow);
            headerLayout->addWidget(headerTrailing, 1);
        }
        layout->addWidget(headerRow);
        auto* divider = new QFrame(pane);
        divider->setProperty("unifiedDivider", true);
        layout->addWidget(divider);
    }
    if (trailingWidget) {
        auto* bodyRow = new QWidget(pane);
        auto* bodyLay = new QHBoxLayout(bodyRow);
        bodyLay->setContentsMargins(0, 0, 0, 0);
        bodyLay->setSpacing(0);
        bodyLay->addWidget(editor, 1);
        trailingWidget->setParent(bodyRow);
        bodyLay->addWidget(trailingWidget, 0);
        layout->addWidget(bodyRow, 1);
    } else {
        layout->addWidget(editor, 1);
    }
    return pane;
}

void updatePathGridStretch(QGridLayout* pathLayout, QSplitter* sourceSplitter)
{
    if (!pathLayout) return;
    int s0 = 1, s1 = 1, s2 = 1;
    if (sourceSplitter && sourceSplitter->sizes().size() == 3) {
        const QList<int> sizes = sourceSplitter->sizes();
        if (sizes.at(0) > 0 && sizes.at(1) > 0 && sizes.at(2) > 0) {
            s0 = sizes.at(0);
            s1 = sizes.at(1);
            s2 = sizes.at(2);
        }
    }
    pathLayout->setColumnStretch(0, s0);
    pathLayout->setColumnStretch(1, s1);
    pathLayout->setColumnStretch(2, s2);
}

} // namespace textmergewidgets

MergeConflictTableModel::MergeConflictTableModel(QObject* parent)
    : QAbstractTableModel(parent)
{
}

void MergeConflictTableModel::setRows(QVector<MergeConflictTableRow> rows)
{
    beginResetModel();
    rows_ = std::move(rows);
    endResetModel();
}

int MergeConflictTableModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

int MergeConflictTableModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 3;
}

QVariant MergeConflictTableModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || role != Qt::DisplayRole) return {};
    const int row = index.row();
    if (row < 0 || row >= rows_.size()) return {};
    const MergeConflictTableRow& item = rows_.at(row);
    switch (index.column()) {
    case 0:
        return QString::number(item.number);
    case 1:
        return QStringLiteral("%1-%2").arg(item.baseStartLine).arg(item.baseEndLine);
    case 2:
        return QString::fromUtf8("第 %1-%2 行").arg(item.outputStartLine).arg(item.outputEndLine);
    default:
        return {};
    }
}

QVariant MergeConflictTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
    switch (section) {
    case 0:
        return QString::fromUtf8("冲突序号");
    case 1:
        return QString::fromUtf8("基准行范围");
    case 2:
        return QString::fromUtf8("结果行范围");
    default:
        return {};
    }
}
