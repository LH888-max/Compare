#include "tableoverviewbar.h"

#include "apptheme.h"

#include <QMouseEvent>
#include <QPainter>

TableOverviewBar::TableOverviewBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("tableDifferenceOverview"));
    setAccessibleName(QStringLiteral("表格差异概览"));
    setToolTip(QStringLiteral("表格差异概览：点击可跳转到对应行"));
    setCursor(Qt::PointingHandCursor);
    setProperty("bfcThemeAware", true);
    setFixedHeight(16);
}

void TableOverviewBar::setRows(int totalRows, const QVector<int>& diffRows)
{
    totalRows_ = qMax(0, totalRows);
    diffRows_ = diffRows;
    selectedRow_ = -1;
    firstRow_ = 0;
    visibleRows_ = 0;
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
    const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QRect lane = rect().adjusted(8, 3, -8, -3);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(tk.border);
    painter.setBrush(tk.sunken);
    painter.drawRoundedRect(lane.adjusted(0, 0, -1, -1), 3, 3);
    if (totalRows_ <= 0) return;

    const QColor diffColor = tk.danger;
    for (int row : diffRows_) {
        const int x = lane.left() + int(qint64(row) * qMax(1, lane.width() - 1) / totalRows_);
        painter.fillRect(QRect(x, lane.top() + 1, 1, qMax(1, lane.height() - 2)), diffColor);
    }
    if (visibleRows_ > 0) {
        const int x0 = lane.left() + int(qint64(firstRow_) * lane.width() / totalRows_);
        const int x1 = lane.left() + int(qint64(firstRow_ + visibleRows_) * lane.width() / totalRows_);
        QColor box = apptheme::accentColor(dark);
        box.setAlpha(42);
        painter.fillRect(QRect(x0, lane.top() + 1, qMax(3, x1 - x0), qMax(1, lane.height() - 2)), box);
        painter.setPen(QPen(apptheme::accentColor(dark), 1));
        painter.drawRect(QRect(x0, lane.top(), qMax(3, x1 - x0), lane.height() - 1));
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
