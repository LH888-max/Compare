#include "tableoverviewbar.h"

#include "apptheme_tokens.h"
#include "i18n.h"

#include <QMouseEvent>
#include <QPainter>

TableOverviewBar::TableOverviewBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("tableDifferenceOverview"));
    setAccessibleName(i18n::tr("表格差异概览"));
    setToolTip(i18n::tr("表格差异概览：点击可跳转到对应行"));
    setCursor(Qt::PointingHandCursor);
    setProperty("bfcThemeAware", true);
    setFixedHeight(15);
}

void TableOverviewBar::setRows(int totalRows, const QVector<int>& diffRows)
{
    totalRows_ = qMax(0, totalRows);
    diffRows_ = diffRows;
    selectedRow_ = -1;
    firstRow_ = 0;
    visibleRows_ = 0;
    laneCache_.invalidate();
    update();
}

void TableOverviewBar::setViewport(int firstRow, int visibleRows)
{
    firstRow_ = qMax(0, firstRow);
    visibleRows_ = qMax(1, visibleRows);
    update();
}

void TableOverviewBar::setSelectedRow(int row)
{
    if (selectedRow_ == row) return;
    selectedRow_ = row;
    update();
}

int TableOverviewBar::rowAtX(int x) const
{
    const QRect lane = rect().adjusted(8, 3, -8, -3);
    if (totalRows_ <= 0 || lane.width() <= 0) return -1;
    const qreal ratio = qBound<qreal>(0.0, qreal(x - lane.left()) / lane.width(), 0.999999);
    return qBound(0, int(ratio * totalRows_), totalRows_ - 1);
}

void TableOverviewBar::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const bool dark = apptheme::isDarkPalette(this);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QRect lane = rect().adjusted(8, 2, -8, -2);

    const QPixmap& staticLane = laneCache_.ensure(
        size(), devicePixelRatioF(), dark,
        [&](QPainter& p) {
            p.fillRect(rect(), tk.surface);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(tk.sunken);
            p.drawRoundedRect(lane, 3.5, 3.5);
            if (totalRows_ <= 0) return;

            QColor diffColor = tk.danger;
            diffColor.setAlpha(dark ? 130 : 92);
            p.save();
            p.setClipRect(lane.adjusted(1, 1, -1, -1));
            int lastX = -1;
            const int spanW = qMax(1, lane.width() - 1);
            const int barH = qMax(1, lane.height() - 2);
            for (int row : diffRows_) {
                const int x = lane.left() + int(qint64(row) * spanW / totalRows_);
                if (x == lastX) continue;
                lastX = x;
                p.fillRect(QRect(x, lane.top() + 1, 1, barH), diffColor);
            }
            p.restore();
        });
    painter.drawPixmap(0, 0, staticLane);
    if (totalRows_ <= 0) return;

    if (visibleRows_ > 0) {
        const int x0 = lane.left() + int(qint64(firstRow_) * lane.width() / totalRows_);
        const int x1 = lane.left() + int(qint64(firstRow_ + visibleRows_) * lane.width() / totalRows_);
        QColor box = apptheme::accentColor(dark);
        box.setAlpha(dark ? 54 : 34);
        painter.fillRect(QRect(x0, lane.top(), qMax(4, x1 - x0), lane.height()), box);
        QColor edge = apptheme::accentColor(dark);
        edge.setAlpha(dark ? 170 : 135);
        painter.setPen(QPen(edge, 1));
        painter.drawRoundedRect(QRectF(x0 + 0.5, lane.top() + 0.5, qMax(4, x1 - x0) - 1, lane.height() - 1), 2.5, 2.5);
    }
    if (selectedRow_ >= 0 && selectedRow_ < totalRows_) {
        const int x = lane.left() + int(qint64(selectedRow_) * qMax(1, lane.width() - 1) / totalRows_);
        painter.fillRect(QRect(x - 1, lane.top(), 3, lane.height()), apptheme::accentColor(dark));
    }
}

void TableOverviewBar::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) return;
    const int row = rowAtX(event->pos().x());
    if (row >= 0) emit rowActivated(row);
    event->accept();
}
