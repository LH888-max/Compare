#include "textminimapwidget.h"

#include "apptheme_tokens.h"
#include "i18n.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kMinimapWidth = 56;
constexpr int kMinimapPaddingX = 4;

} // namespace

TextMinimapWidget::TextMinimapWidget(QPlainTextEdit* editor,
                                     bool rightSide,
                                     QWidget* parent)
    : QWidget(parent),
      editor_(editor),
      rightSide_(rightSide)
{
    setObjectName(rightSide ? QStringLiteral("textRightMinimap")
                            : QStringLiteral("textLeftMinimap"));
    setFixedWidth(kMinimapWidth);
    setCursor(Qt::PointingHandCursor);
    setProperty("bfcThemeAware", true);
    setToolTip(i18n::tr("代码缩略图：点击或拖动快速定位代码与差异"));
    setVisible(false);

    if (editor_) {
        if (QScrollBar* sb = editor_->verticalScrollBar()) {
            connect(sb, &QScrollBar::valueChanged, this, [this]() {
                if (isVisible()) update();
            });
            connect(sb, &QScrollBar::rangeChanged, this, [this]() {
                if (isVisible()) update();
            });
        }
        if (QTextDocument* doc = editor_->document()) {
            connect(doc, &QTextDocument::contentsChanged, this, [this]() {
                laneCache_.invalidate();
                if (isVisible()) update();
            });
        }
    }
}

void TextMinimapWidget::setDifferences(const QVector<textcompare::TextDifference>& differences,
                                       const QVector<int>& diffBlocks)
{
    diffMarks_.clear();
    const int n = qMin(differences.size(), diffBlocks.size());
    diffMarks_.reserve(n);
    for (int i = 0; i < n; ++i) {
        const int blk = diffBlocks.at(i);
        if (blk < 0) continue;
        const auto& d = differences.at(i);
        const bool missingThisSide = rightSide_ ? (d.lineB == 0) : (d.lineA == 0);
        DiffMark mark = DiffMark::Different;
        if (missingThisSide) mark = DiffMark::Missing;
        else if (d.moved) mark = DiffMark::Moved;
        else if (d.minor) mark = DiffMark::Minor;
        diffMarks_.insert(blk, mark);
    }
    laneCache_.invalidate();
    if (isVisible()) update();
}

void TextMinimapWidget::setBlockMarks(const QHash<int, DiffMark>& marks)
{
    diffMarks_ = marks;
    laneCache_.invalidate();
    if (isVisible()) update();
}

void TextMinimapWidget::clearDifferences()
{
    diffMarks_.clear();
    laneCache_.clear();
    if (isVisible()) update();
}

void TextMinimapWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);

    if (!editor_ || !editor_->document()) {
        painter.fillRect(rect(), tk.sidebar);
        painter.fillRect(QRect(0, 0, 1, height()), tk.border);
        return;
    }
    QTextDocument* doc = editor_->document();
    const int totalBlocks = qMax(1, doc->blockCount());
    const int h = height();
    if (h < 16) return;

    const int maxRows = qMax(1, h / 2);
    const double contentSpan = (totalBlocks <= maxRows) ? (totalBlocks * 2.0) : static_cast<double>(h);

    const QPixmap& staticMap = laneCache_.ensure(
        size(), devicePixelRatioF(), dark,
        [&](QPainter& p) {
            p.fillRect(rect(), tk.sidebar);
            p.fillRect(QRect(0, 0, 1, h), tk.border);

            const int drawRows = qMin(totalBlocks, maxRows);
            const double step = static_cast<double>(totalBlocks) / static_cast<double>(drawRows);
            const int barAreaLeft = kMinimapPaddingX + 4;
            const int barAreaWidth = qMax(8, width() - barAreaLeft - kMinimapPaddingX);

            QColor codeColor = tk.textSecondary;
            codeColor.setAlpha(dark ? 115 : 95);
            const QColor diffCol = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
            const QColor minorCol = apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark);
            const QColor movedCol = apptheme::diffColor(apptheme::DiffColorRole::Moved, dark);
            const QColor sideCol = apptheme::diffColor(
                rightSide_ ? apptheme::DiffColorRole::RightOnly : apptheme::DiffColorRole::LeftOnly, dark);

            // Deduplicate per pixel row when rendering cached minimap stripes.
            const int baseStripeH = (totalBlocks <= maxRows)
                ? 2
                : qMax(2, static_cast<int>(std::ceil(contentSpan / static_cast<double>(totalBlocks))));
            QVector<quint8> rowMarks(h, 0);
            for (auto it = diffMarks_.constBegin(); it != diffMarks_.constEnd(); ++it) {
                const int blkNum = it.key();
                const DiffMark mark = it.value();
                if (mark == DiffMark::None || blkNum < 0 || blkNum >= totalBlocks) continue;
                const int y = (totalBlocks <= maxRows)
                    ? (blkNum * 2)
                    : qBound(0, static_cast<int>((static_cast<double>(blkNum) / totalBlocks) * contentSpan), h - baseStripeH);
                const quint8 rank = static_cast<quint8>(mark);
                if (y >= 0 && y < h && (rowMarks[y] == 0 || rank == static_cast<quint8>(DiffMark::Different))) {
                    rowMarks[y] = rank;
                }
            }
            for (int y = 0; y < h; ++y) {
                if (rowMarks[y] == 0) continue;
                const DiffMark mark = static_cast<DiffMark>(rowMarks[y]);
                QColor stripe = diffCol;
                if (mark == DiffMark::Minor) stripe = minorCol;
                else if (mark == DiffMark::Moved) stripe = movedCol;
                else if (mark == DiffMark::Missing) stripe = sideCol;

                QColor wash = stripe;
                wash.setAlpha(dark ? 70 : 52);
                p.fillRect(QRect(1, y, width() - 1, baseStripeH), wash);
                p.fillRect(QRect(1, y, 3, baseStripeH), stripe);
            }

            for (int row = 0; row < drawRows; ++row) {
                const int blkNum = qBound(0, static_cast<int>(row * step), totalBlocks - 1);
                const int y = (totalBlocks <= maxRows)
                    ? (row * 2)
                    : qBound(0, static_cast<int>((static_cast<double>(row) / drawRows) * h), h - 2);
                const int rowH = (totalBlocks <= maxRows) ? 2 : qMax(1, static_cast<int>(std::ceil(static_cast<double>(h) / drawRows)));

                const QTextBlock block = doc->findBlockByNumber(blkNum);
                if (block.isValid() && block.isVisible()) {
                    const QString line = block.text();
                    int firstNonSpace = 0;
                    while (firstNonSpace < line.size() && line.at(firstNonSpace).isSpace()) {
                        ++firstNonSpace;
                    }
                    const int trimmedLen = line.size() - firstNonSpace;
                    if (trimmedLen > 0) {
                        const int indentPx = qMin(barAreaWidth / 2, firstNonSpace / 2);
                        const int barPx = qBound(2, static_cast<int>((trimmedLen / 96.0) * barAreaWidth),
                                                 qMax(2, barAreaWidth - indentPx));
                        p.fillRect(QRect(barAreaLeft + indentPx, y, barPx, qMax(1, rowH - 1)), codeColor);
                    }
                }
            }
        });
    painter.drawPixmap(0, 0, staticMap);

    // Translucent viewport lens
    const QScrollBar* sb = editor_->verticalScrollBar();
    const int firstVis = sb ? sb->value() : 0;
    const int pageStep = sb ? qMax(1, sb->pageStep()) : totalBlocks;
    const int maxLensTop = qMax(0, h - 12);
    const int lensTop = qBound(0, static_cast<int>((static_cast<double>(firstVis) / totalBlocks) * contentSpan), maxLensTop);
    const int maxLensH = qMax(1, h - lensTop);
    const int lensH = qBound(qMin(12, maxLensH),
                             static_cast<int>((static_cast<double>(pageStep) / totalBlocks) * contentSpan),
                             maxLensH);
    QColor lensFill = tk.accentSoft;
    lensFill.setAlpha(dark ? 90 : 72);
    painter.fillRect(QRect(1, lensTop, width() - 1, lensH), lensFill);
    painter.setPen(QPen(tk.accentBorder, 1.0));
    painter.drawRect(QRectF(1.5, lensTop + 0.5, width() - 2.5, lensH - 1.0));
}

void TextMinimapWidget::scrollToY(int y)
{
    if (!editor_ || !editor_->verticalScrollBar() || height() <= 0) return;
    QScrollBar* sb = editor_->verticalScrollBar();
    const int totalBlocks = qMax(1, editor_->document() ? editor_->document()->blockCount() : 1);
    const int maxRows = qMax(1, height() / 2);
    const double contentSpan = (totalBlocks <= maxRows) ? (totalBlocks * 2.0) : static_cast<double>(height());
    const double ratio = qBound(0.0, static_cast<double>(y) / qMax(1.0, contentSpan), 1.0);
    const int target = qRound(ratio * totalBlocks) - sb->pageStep() / 2;
    sb->setValue(qBound(sb->minimum(), target, sb->maximum()));
}

void TextMinimapWidget::mousePressEvent(QMouseEvent* event)
{
    if (event && event->button() == Qt::LeftButton) {
        dragging_ = true;
        scrollToY(static_cast<int>(event->position().y()));
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TextMinimapWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (dragging_ && event && (event->buttons() & Qt::LeftButton)) {
        scrollToY(static_cast<int>(event->position().y()));
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void TextMinimapWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (dragging_ && event && event->button() == Qt::LeftButton) {
        dragging_ = false;
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}
