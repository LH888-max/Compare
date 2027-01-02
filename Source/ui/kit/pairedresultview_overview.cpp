#include "pairedresultview_overview.h"

#include "apptheme.h"
#include "apptheme_tokens.h"
#include "pairedresultview.h"
#include "preferencesbus.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAbstractItemModel>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTableView>
#include <QToolTip>

#include <algorithm>

namespace pairedresultview_detail {

RowDifferenceOverview::RowDifferenceOverview(QTableView* view, QWidget* parent)
    : QWidget(parent), view_(view), model_(nullptr), role_(Qt::UserRole + 1)
{
    setFixedWidth(15);
    setProperty("bfcThemeAware", true);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setAccessibleName(i18n::tr("差异概览"));
    setToolTip(i18n::tr("差异概览：点击色块跳转到对应差异"));
    connect(view_->verticalScrollBar(), &QScrollBar::valueChanged,
            this, QOverload<>::of(&QWidget::update));
    connect(view_->verticalScrollBar(), &QScrollBar::rangeChanged,
            this, QOverload<>::of(&QWidget::update));
    connect(&PreferencesBus::instance(), &PreferencesBus::themeChanged,
            this, &RowDifferenceOverview::rebuildCache);
    connect(&PreferencesBus::instance(), &PreferencesBus::preferencesChanged,
            this, &RowDifferenceOverview::rebuildCache);
}

void RowDifferenceOverview::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)) {
        rebuildCache();
    }
}

void RowDifferenceOverview::setModel(QAbstractItemModel* model)
{
    model_ = model;
    rebuildCache();
}

void RowDifferenceOverview::setRole(int role)
{
    role_ = role;
    rebuildCache();
}

void RowDifferenceOverview::rebuildCache()
{
    diffEntries_.clear();
    totalRows_ = model_ ? model_->rowCount() : 0;
    if (model_ && totalRows_ > 0) {
        for (int row = 0; row < totalRows_; ++row) {
            const QModelIndex idx = model_->index(row, 0);
            if (idx.data(role_).toBool()) {
                const QVariant colVar = idx.data(PairedResultView::OverviewColorRole);
                diffEntries_.append({row, colVar.canConvert<QColor>() ? colVar.value<QColor>() : QColor()});
            }
        }
    }
    laneCache_.invalidate();
    update();
}

void RowDifferenceOverview::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QPalette colors = view_->palette();
    const bool dark = apptheme::isDarkPalette(colors);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QRect lane = rect().adjusted(4, 2, -4, -2);

    const QPixmap& staticLane = laneCache_.ensure(
        size(), devicePixelRatioF(), dark,
        [&](QPainter& p) {
            p.setRenderHint(QPainter::Antialiasing, true);
            p.fillRect(rect(), colors.color(QPalette::Base));
            p.setPen(tk.border);
            p.drawLine(rect().right(), rect().top(), rect().right(), rect().bottom());
            p.setPen(Qt::NoPen);
            p.setBrush(colors.color(QPalette::AlternateBase));
            p.drawRoundedRect(lane, 3.0, 3.0);
            if (!model_ || totalRows_ <= 0) {
                return;
            }
            const int rows = totalRows_;
            QColor fallbackDiff = tk.danger;
            fallbackDiff.setAlpha(dark ? 165 : 140);
            int lastY = -1;
            p.save();
            p.setClipRect(lane.adjusted(1, 1, -1, -1));
            for (const OverviewEntry& entry : diffEntries_) {
                const int row = entry.row;
                const int y = lane.top() + static_cast<int>(qint64(row) * lane.height() / rows);
                const int nextY = lane.top() + static_cast<int>(qint64(row + 1) * lane.height() / rows);
                const int h = (std::min)(10, (std::max)(2, nextY - y));
                if (y == lastY && h <= 2) {
                    continue;
                }
                lastY = y;
                QColor c = entry.color.isValid() ? entry.color : fallbackDiff;
                if (entry.color.isValid() && c.alpha() > 175) {
                    c.setAlpha(dark ? 170 : 145);
                }
                p.fillRect(lane.left() + 1, y, qMax(1, lane.width() - 2), h, c);
            }
            p.restore();
        },
        apptheme::styleVersion());
    painter.drawPixmap(0, 0, staticLane);

    if (!model_ || totalRows_ <= 0) {
        return;
    }
    const int current = view_->currentIndex().row();
    if (current >= 0 && current < totalRows_) {
        const auto it = std::lower_bound(
            diffEntries_.cbegin(), diffEntries_.cend(), current,
            [](const OverviewEntry& e, int r) { return e.row < r; });
        if (it != diffEntries_.cend() && it->row == current) {
            const int y = lane.top() + static_cast<int>(qint64(current) * lane.height() / totalRows_);
            const int nextY = lane.top() + static_cast<int>(qint64(current + 1) * lane.height() / totalRows_);
            const int currentH = (std::min)(5, (std::max)(3, nextY - y));
            painter.setPen(Qt::NoPen);
            painter.setBrush(tk.accent);
            painter.drawRoundedRect(QRectF(lane.left(), y, lane.width(), currentH), 1.5, 1.5);
        }
    }
    QScrollBar* scroll = view_->verticalScrollBar();
    const qint64 range = qint64(scroll->maximum()) - scroll->minimum() + scroll->pageStep();
    if (range > 0) {
        const int top = lane.top() + static_cast<int>(
            (qint64(scroll->value()) - scroll->minimum()) * lane.height() / range);
        const int height = (std::max)(10, static_cast<int>(qint64(scroll->pageStep()) * lane.height() / range));
        QColor vpFill = tk.accent;
        vpFill.setAlpha(dark ? 44 : 28);
        QColor vpEdge = tk.accent;
        vpEdge.setAlpha(dark ? 140 : 110);
        painter.setPen(QPen(vpEdge, 1.0));
        painter.setBrush(vpFill);
        painter.drawRoundedRect(QRectF(lane.left() - 1.5, top,
                                       lane.width() + 2.5,
                                       (std::min)(height, lane.bottom() - top + 1)), 3.0, 3.0);
    }
}

void RowDifferenceOverview::mouseMoveEvent(QMouseEvent* event)
{
    if (!model_ || totalRows_ <= 0 || diffEntries_.isEmpty()) {
        return;
    }
    const int bestRow = nearestDiffRow(event->position().toPoint().y());
    if (bestRow >= 0) {
        const QString c0 = model_->index(bestRow, 0).data().toString().trimmed();
        const QString c1 = model_->columnCount() > 1
            ? model_->index(bestRow, 1).data().toString().trimmed() : QString();
        QString preview = i18n::tr("第 %1 行").arg(bestRow + 1);
        if (!c0.isEmpty()) preview += QString::fromUtf8(" · ") + c0.left(48);
        if (!c1.isEmpty()) preview += QString::fromUtf8(" — ") + c1.left(64);
        workflowux::showPlainToolTip(event->globalPosition().toPoint(), preview, this);
    }
}

void RowDifferenceOverview::mousePressEvent(QMouseEvent* event)
{
    if (!model_ || event->button() != Qt::LeftButton || totalRows_ <= 0 || diffEntries_.isEmpty()) {
        return;
    }
    const int bestRow = nearestDiffRow(event->position().toPoint().y());
    if (bestRow >= 0) {
        const QModelIndex index = model_->index(bestRow, 0);
        view_->setCurrentIndex(index);
        view_->selectRow(bestRow);
        view_->scrollTo(index, QAbstractItemView::PositionAtCenter);
    }
}

int RowDifferenceOverview::nearestDiffRow(int yPos) const
{
    const QRect lane = rect().adjusted(4, 2, -4, -2);
    const int approximate = qBound(0,
        static_cast<int>(qint64(yPos - lane.top()) * totalRows_
            / (std::max)(1, lane.height())),
        totalRows_ - 1);
    auto it = std::lower_bound(diffEntries_.cbegin(), diffEntries_.cend(), approximate,
                               [](const OverviewEntry& e, int target) { return e.row < target; });
    if (it == diffEntries_.cbegin()) return it->row;
    if (it == diffEntries_.cend()) return diffEntries_.last().row;
    const int hi = it->row;
    const int lo = (it - 1)->row;
    return (approximate - lo <= hi - approximate) ? lo : hi;
}

} // namespace pairedresultview_detail
