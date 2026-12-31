#include "textdiffribbon.h"

#include "apptheme_tokens.h"
#include "i18n.h"
#include "textmergewidgets.h"

#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QSplitter>
#include <QSplitterHandle>

#include <algorithm>

namespace textdiffribbon {

void paintBezierRibbon(QPainter& painter,
                       qreal xLeft,
                       qreal xRight,
                       qreal topA,
                       qreal bottomA,
                       qreal topB,
                       qreal bottomB,
                       const QColor& baseColor,
                       bool current,
                       bool hovered,
                       bool dark)
{
    const qreal span = xRight - xLeft;
    const qreal cx1 = xLeft + span * 0.45;
    const qreal cx2 = xRight - span * 0.45;

    QColor fill = baseColor;
    fill.setAlpha(current ? (dark ? 62 : 34)
                          : (hovered ? (dark ? 50 : 28) : (dark ? 32 : 18)));
    QColor edge = baseColor;
    edge.setAlpha(current ? (dark ? 118 : 74)
                          : (hovered ? (dark ? 88 : 56) : (dark ? 52 : 34)));

    QPainterPath ribbon;
    ribbon.moveTo(xLeft, topA);
    ribbon.cubicTo(cx1, topA, cx2, topB, xRight, topB);
    ribbon.lineTo(xRight, bottomB);
    ribbon.cubicTo(cx2, bottomB, cx1, bottomA, xLeft, bottomA);
    ribbon.closeSubpath();

    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    painter.drawPath(ribbon);

    QPainterPath edges;
    edges.moveTo(xLeft, topA);
    edges.cubicTo(cx1, topA, cx2, topB, xRight, topB);
    edges.moveTo(xLeft, bottomA);
    edges.cubicTo(cx1, bottomA, cx2, bottomB, xRight, bottomB);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(edge, 0.75));
    painter.drawPath(edges);

    QColor tick = baseColor;
    tick.setAlpha(current ? (dark ? 160 : 128) : (hovered ? (dark ? 132 : 98) : (dark ? 92 : 68)));
    painter.setPen(Qt::NoPen);
    painter.setBrush(tick);
    const qreal hA = qMax<qreal>(2.0, bottomA - topA);
    const qreal hB = qMax<qreal>(2.0, bottomB - topB);
    painter.drawRoundedRect(QRectF(xLeft, topA, 2.0, hA), 1.0, 1.0);
    painter.drawRoundedRect(QRectF(xRight - 2.0, topB, 2.0, hB), 1.0, 1.0);
}

} // namespace textdiffribbon

MergeDiffGutter::MergeDiffGutter(MergeCodeEdit* leftPane,
                                 MergeCodeEdit* rightPane,
                                 bool rightGutter,
                                 QWidget* parent)
    : QWidget(parent),
      leftPane_(leftPane),
      rightPane_(rightPane),
      rightGutter_(rightGutter)
{
    setObjectName(rightGutter ? QStringLiteral("mergeBaseRightGutter")
                              : QStringLiteral("mergeLeftBaseGutter"));
    setAccessibleName(rightGutter ? i18n::tr("基准与右侧差异连接沟槽")
                                  : i18n::tr("左侧与基准差异连接沟槽"));
    setToolTip(i18n::tr("拖动空白区可调整窗格宽度（双击均分）；点击差异连接带可跳转至对应区块"));
    setMinimumWidth(18);
    setCursor(Qt::SplitHCursor);
    setMouseTracking(true);
    setProperty("hoveredSection", -1);
    setProperty("visibleBridgeCount", 0);
}

void MergeDiffGutter::setSelectHandler(const std::function<void(int)>& handler)
{
    selectHandler_ = handler;
}

void MergeDiffGutter::setResetSplitHandler(const std::function<void()>& handler)
{
    resetSplitHandler_ = handler;
}

void MergeDiffGutter::setSections(const QVector<textmerge::TextMergeSection>& sections, bool hasBase)
{
    sections_.clear();
    if (hasBase) {
        sections_.reserve(sections.size());
        for (int i = 0; i < sections.size(); ++i) {
            const auto& sec = sections.at(i);
            if (sec.source == textmerge::SectionSource::Common) continue;
            if (!rightGutter_ && sec.source == textmerge::SectionSource::Right) continue;
            if (rightGutter_ && sec.source == textmerge::SectionSource::Left) continue;

            const quint64 startA1 = rightGutter_ ? sec.baseStartLine : sec.leftStartLine;
            const quint64 countA = rightGutter_ ? sec.baseLineCount : sec.leftLineCount;
            const quint64 startB1 = rightGutter_ ? sec.rightStartLine : sec.baseStartLine;
            const quint64 countB = rightGutter_ ? sec.rightLineCount : sec.baseLineCount;
            if (startA1 == 0 && startB1 == 0) continue;

            Section s;
            s.firstA = startA1 > 0 ? static_cast<int>(startA1 - 1) : 0;
            s.lastA = countA > 0 ? (s.firstA + static_cast<int>(countA) - 1) : (s.firstA - 1);
            s.firstB = startB1 > 0 ? static_cast<int>(startB1 - 1) : 0;
            s.lastB = countB > 0 ? (s.firstB + static_cast<int>(countB) - 1) : (s.firstB - 1);
            s.sectionIndex = i;
            s.source = sec.source;
            sections_.append(s);
        }
    }
    hoveredSection_ = -1;
    setProperty("hoveredSection", -1);
    setProperty("mergeRibbonSectionCount", sections_.size());
    setProperty("visibleBridgeCount", visibleSectionCount());
    setCursor(Qt::SplitHCursor);
    update();
}

void MergeDiffGutter::setCurrentSection(int sectionIndex)
{
    if (currentSection_ == sectionIndex) return;
    currentSection_ = sectionIndex;
    update();
}

void MergeDiffGutter::setHoveredSection(int index)
{
    const int normalized = (index >= 0 && index < sections_.size()) ? index : -1;
    if (hoveredSection_ == normalized) return;
    hoveredSection_ = normalized;
    setProperty("hoveredSection", hoveredSection_);
    setCursor(hoveredSection_ >= 0 ? Qt::PointingHandCursor : Qt::SplitHCursor);
    update();
}

void MergeDiffGutter::refreshLayout()
{
    setProperty("visibleBridgeCount", visibleSectionCount());
    update();
}

int MergeDiffGutter::visibleSectionCount() const
{
    ViewportCtx ctx;
    if (!buildViewportCtx(&ctx) || sections_.isEmpty()) return 0;
    const int minVis = (std::min)(ctx.visFirstA, ctx.visFirstB);
    const auto startIt = std::lower_bound(
        sections_.cbegin(), sections_.cend(), minVis,
        [](const Section& s, int v) {
            return (std::max)((std::max)(s.firstA, s.lastA), (std::max)(s.firstB, s.lastB)) < v;
        });
    int visible = 0;
    int tA = 0, bA = 0, tB = 0, bB = 0;
    for (int i = static_cast<int>(startIt - sections_.cbegin()); i < sections_.size(); ++i) {
        const Section& sec = sections_.at(i);
        if (sec.firstA > ctx.visLastA && sec.firstB > ctx.visLastB) break;
        if (sectionSpan(i, ctx, &tA, &bA, &tB, &bB)) ++visible;
    }
    return visible;
}

int MergeDiffGutter::sectionIndexAtPoint(const QPointF& pos) const
{
    const int idx = sectionAtPoint(pos);
    return (idx >= 0 && idx < sections_.size()) ? sections_.at(idx).sectionIndex : -1;
}

void MergeDiffGutter::mouseMoveEvent(QMouseEvent* event)
{
    setHoveredSection(sectionAtPoint(event->position()));
    event->ignore();
}

void MergeDiffGutter::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        const int idx = sectionAtPoint(event->position());
        if (idx >= 0 && idx < sections_.size()) {
            setHoveredSection(idx);
            if (selectHandler_) selectHandler_(sections_.at(idx).sectionIndex);
            event->accept();
            return;
        }
    }
    event->ignore();
}

void MergeDiffGutter::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && sectionAtPoint(event->position()) < 0) {
        if (auto* handle = qobject_cast<QSplitterHandle*>(parentWidget())) {
            if (auto* splitter = handle->splitter(); splitter && splitter->count() == 3) {
                const int third = (std::max)(1, (splitter->width() - splitter->handleWidth() * 2) / 3);
                splitter->setSizes({third, third, third});
                if (resetSplitHandler_) resetSplitHandler_();
                event->accept();
                return;
            }
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void MergeDiffGutter::leaveEvent(QEvent* event)
{
    setHoveredSection(-1);
    QWidget::leaveEvent(event);
}

void MergeDiffGutter::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    setProperty("visibleBridgeCount", visibleSectionCount());
}

void MergeDiffGutter::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setClipRect(rect());
    const bool dark = apptheme::isDarkPalette(this);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    painter.fillRect(rect(), tk.surface);
    painter.setPen(tk.border);
    painter.drawLine(0, 0, 0, height());
    painter.drawLine(width() - 1, 0, width() - 1, height());

    ViewportCtx ctx;
    if (!buildViewportCtx(&ctx) || sections_.isEmpty()) return;

    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal xLeft = 1.0;
    const qreal xRight = static_cast<qreal>(width()) - 1.0;
    const QColor conflictCol = apptheme::diffColor(apptheme::DiffColorRole::Conflict, dark);
    const QColor leftCol = tk.accent;
    const QColor rightCol = tk.warning;
    const QColor bothCol = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor movedBase = apptheme::diffColor(apptheme::DiffColorRole::Moved, dark);
    const QColor autoCol = dark ? movedBase.lighter(240) : movedBase.darker(190);

    const int minVis = (std::min)(ctx.visFirstA, ctx.visFirstB);
    const auto startIt = std::lower_bound(
        sections_.cbegin(), sections_.cend(), minVis,
        [](const Section& s, int v) {
            return (std::max)((std::max)(s.firstA, s.lastA), (std::max)(s.firstB, s.lastB)) < v;
        });

    for (int i = static_cast<int>(startIt - sections_.cbegin()); i < sections_.size(); ++i) {
        const Section& sec = sections_.at(i);
        if (sec.firstA > ctx.visLastA && sec.firstB > ctx.visLastB) break;
        int topA = 0, bottomA = 0, topB = 0, bottomB = 0;
        if (!sectionSpan(i, ctx, &topA, &bottomA, &topB, &bottomB)) continue;

        const bool current = (currentSection_ >= 0 && sec.sectionIndex == currentSection_);
        const bool hovered = (i == hoveredSection_);
        QColor base = bothCol;
        if (current) {
            base = tk.accent;
        } else {
            switch (sec.source) {
            case textmerge::SectionSource::Conflict: base = conflictCol; break;
            case textmerge::SectionSource::Left: base = leftCol; break;
            case textmerge::SectionSource::Right: base = rightCol; break;
            case textmerge::SectionSource::AutoMerged: base = autoCol; break;
            default: base = bothCol; break;
            }
        }
        textdiffribbon::paintBezierRibbon(painter, xLeft, xRight, topA, bottomA, topB, bottomB,
                                          base, current, hovered, dark);
    }
}

bool MergeDiffGutter::buildViewportCtx(ViewportCtx* ctx) const
{
    if (!leftPane_ || !rightPane_ || !ctx) return false;
    if (!leftPane_->visibleBlockRange(&ctx->visFirstA, &ctx->visLastA)) return false;
    if (!rightPane_->visibleBlockRange(&ctx->visFirstB, &ctx->visLastB)) return false;
    ctx->vpHA = (std::max)(1, leftPane_->viewport()->height());
    ctx->vpHB = (std::max)(1, rightPane_->viewport()->height());
    QWidget* common = parentWidget();
    while (common && !common->isAncestorOf(leftPane_->viewport())) {
        common = common->parentWidget();
    }
    const int gutterY = common ? mapTo(common, QPoint(0, 0)).y() : y();
    ctx->offA = (common && common->isAncestorOf(leftPane_->viewport()))
        ? (leftPane_->viewport()->mapTo(common, QPoint(0, 0)).y() - gutterY) : 0;
    ctx->offB = (common && common->isAncestorOf(rightPane_->viewport()))
        ? (rightPane_->viewport()->mapTo(common, QPoint(0, 0)).y() - gutterY) : 0;
    return true;
}

bool MergeDiffGutter::sectionSpan(int index, const ViewportCtx& ctx,
                                  int* topA, int* bottomA, int* topB, int* bottomB) const
{
    if (index < 0 || index >= sections_.size()) return false;
    const Section& sec = sections_.at(index);
    const int effLastA = (std::max)(sec.firstA, sec.lastA);
    const int effLastB = (std::max)(sec.firstB, sec.lastB);
    const bool aboveA = effLastA < ctx.visFirstA;
    const bool belowA = sec.firstA > ctx.visLastA;
    const bool aboveB = effLastB < ctx.visFirstB;
    const bool belowB = sec.firstB > ctx.visLastB;
    if ((aboveA && aboveB) || (belowA && belowB)) return false;

    const auto computeSide = [](MergeCodeEdit* pane, int first, int last,
                                bool above, bool below, int vpH,
                                int* rawTop, int* rawBot, bool* valid) -> bool {
        if (above) { *rawTop = -4; *rawBot = -2; *valid = true; return false; }
        if (below) { *rawTop = vpH + 2; *rawBot = vpH + 4; *valid = true; return false; }
        if (last < first) {
            int t = 0, b = 0;
            const bool vis = pane->blockVerticalSpan(first, first, &t, &b, valid);
            if (*valid) {
                *rawTop = t;
                *rawBot = t + 2;
            }
            return vis;
        }
        return pane->blockVerticalSpan(first, last, rawTop, rawBot, valid);
    };

    int rawTopA = 0, rawBotA = 0, rawTopB = 0, rawBotB = 0;
    bool validA = true, validB = true;
    const bool visA = computeSide(leftPane_, sec.firstA, sec.lastA, aboveA, belowA, ctx.vpHA, &rawTopA, &rawBotA, &validA);
    const bool visB = computeSide(rightPane_, sec.firstB, sec.lastB, aboveB, belowB, ctx.vpHB, &rawTopB, &rawBotB, &validB);
    if (!validA || !validB || (!visA && !visB)) return false;

    const int clampLo = -4;
    const int clampHi = height() + 4;
    const int tA = qBound(clampLo, rawTopA + ctx.offA, clampHi);
    const int bA = qBound(tA + 2, rawBotA + ctx.offA, clampHi + 2);
    const int tB = qBound(clampLo, rawTopB + ctx.offB, clampHi);
    const int bB = qBound(tB + 2, rawBotB + ctx.offB, clampHi + 2);
    if (topA) *topA = tA;
    if (bottomA) *bottomA = bA;
    if (topB) *topB = tB;
    if (bottomB) *bottomB = bB;
    return true;
}

int MergeDiffGutter::sectionAtPoint(const QPointF& pos) const
{
    ViewportCtx ctx;
    if (!buildViewportCtx(&ctx) || sections_.isEmpty()) return -1;
    const qreal spanW = (std::max)(1.0, static_cast<qreal>(width()) - 3.0);
    const qreal t = qBound(0.0, (pos.x() - 1.5) / spanW, 1.0);
    const qreal s = t * t * (3.0 - 2.0 * t);
    const int minVis = (std::min)(ctx.visFirstA, ctx.visFirstB);
    const auto startIt = std::lower_bound(
        sections_.cbegin(), sections_.cend(), minVis,
        [](const Section& sec, int v) {
            return (std::max)((std::max)(sec.firstA, sec.lastA), (std::max)(sec.firstB, sec.lastB)) < v;
        });
    for (int i = static_cast<int>(startIt - sections_.cbegin()); i < sections_.size(); ++i) {
        const Section& sec = sections_.at(i);
        if (sec.firstA > ctx.visLastA && sec.firstB > ctx.visLastB) break;
        int topA = 0, bottomA = 0, topB = 0, bottomB = 0;
        if (!sectionSpan(i, ctx, &topA, &bottomA, &topB, &bottomB)) continue;
        const qreal topAtX = static_cast<qreal>(topA) + s * static_cast<qreal>(topB - topA);
        const qreal botAtX = static_cast<qreal>(bottomA) + s * static_cast<qreal>(bottomB - bottomA);
        if (pos.y() >= topAtX - 3.0 && pos.y() <= botAtX + 3.0) return i;
    }
    return -1;
}
