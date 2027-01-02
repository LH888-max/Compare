#include "diffoverviewwidget.h"
#include "apptheme.h"
#include "apptheme_tokens.h"
#include "preferencesbus.h"
#include "workflowux.h"
#include "i18n.h"

#include <QApplication>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPolygon>
#include <QToolTip>
#include <QVariant>

#include <algorithm>
#include <cstdlib>
#include <limits>

DiffOverviewWidget::DiffOverviewWidget(QWidget* parent)
    : QWidget(parent),
      totalBytes_(0),
      viewportOffset_(0),
      viewportBytes_(0),
      differenceColor_(apptheme::tokens(apptheme::isDark()).danger),
      selectedDifferenceColor_(apptheme::accentColor(apptheme::isDark())),
      selectedIndex_(-1),
      dragAnchorY_(0),
      draggingViewport_(false),
      currentMarkerVisible_(false)
{
    setProperty("bfcThemeAware", true);
    setMinimumWidth(16);
    setMaximumWidth(40);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    setMouseTracking(true);
    setCursor(Qt::OpenHandCursor);
    setAccessibleName(i18n::tr("二进制差异概览"));
    setToolTip(i18n::tr("差异概览：点击差异可跳转，拖动灰色视口可连续浏览文件"));
    auto refreshTheme = [this]() {
        laneCache_.invalidate();
        update();
    };
    connect(&PreferencesBus::instance(), &PreferencesBus::themeChanged, this, refreshTheme);
    connect(&PreferencesBus::instance(), &PreferencesBus::preferencesChanged, this, refreshTheme);
}

void DiffOverviewWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)) {
        laneCache_.invalidate();
        update();
    }
}

void DiffOverviewWidget::setDifferences(const QVector<bincompare::DifferenceRange>& differences,
                                        const bincompare::CompareOptions& options,
                                        quint64 totalBytes)
{
    differences_ = differences;
    options_ = options;
    totalBytes_ = totalBytes;
    viewportOffset_ = 0;
    viewportBytes_ = 0;
    selectedIndex_ = differences_.isEmpty() ? -1 : 0;
    laneCache_.invalidate();
    update();
}

void DiffOverviewWidget::setOverviewBins(const QVector<quint8>& bins, quint64 totalBytes)
{
    overviewBins_ = bins;
    if (totalBytes > 0) {
        totalBytes_ = totalBytes;
    }
    laneCache_.invalidate();
    update();
}

void DiffOverviewWidget::clearDifferences()
{
    differences_.clear();
    overviewBins_.clear();
    totalBytes_ = 0;
    viewportOffset_ = 0;
    viewportBytes_ = 0;
    selectedIndex_ = -1;
    laneCache_.clear();
    update();
}

void DiffOverviewWidget::setBookmarks(const QVector<quint64>& bookmarks)
{
    bookmarks_ = bookmarks;
    laneCache_.invalidate();
    update();
}

void DiffOverviewWidget::clearBookmarks()
{
    bookmarks_.clear();
    laneCache_.invalidate();
    update();
}

void DiffOverviewWidget::setDifferenceColors(const QColor& color,
                                             const QColor& selectedColor)
{
    differenceColor_ = color;
    selectedDifferenceColor_ = selectedColor;
    hasCustomColors_ = true;
    laneCache_.invalidate();
    update();
}

void DiffOverviewWidget::showMarker(bool visible)
{
    if (currentMarkerVisible_ == visible) {
        return;
    }
    currentMarkerVisible_ = visible;
    update();
}

void DiffOverviewWidget::setSelectedIndex(int index)
{
    if (index < 0 || index >= differences_.size()) {
        selectedIndex_ = -1;
    } else {
        selectedIndex_ = index;
    }
    update();
}

void DiffOverviewWidget::setViewport(quint64 logicalOffset, quint64 visibleBytes)
{
    viewportOffset_ = totalBytes_ > 0
        ? (std::min)(logicalOffset, totalBytes_)
        : 0;
    viewportBytes_ = visibleBytes;
    update();
}

QColor DiffOverviewWidget::differenceColor() const
{
    return differenceColor_;
}

QColor DiffOverviewWidget::selectedDifferenceColor() const
{
    return selectedDifferenceColor_;
}

bool DiffOverviewWidget::currentMarkerVisible() const
{
    return currentMarkerVisible_;
}

int DiffOverviewWidget::selectedIndex() const
{
    return selectedIndex_;
}

int DiffOverviewWidget::differenceCount() const
{
    return differences_.size();
}

QSize DiffOverviewWidget::sizeHint() const
{
    return QSize(16, 120);
}

void DiffOverviewWidget::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const QPalette colors = palette();
    const bool dark = apptheme::isDarkPalette(colors);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const int insetX = width() <= 20 ? 3 : 8;
    const QRect lane = rect().adjusted(insetX, 6, -insetX, -6);

    const QPixmap& staticLane = laneCache_.ensure(
        size(), devicePixelRatioF(), dark,
        [&](QPainter& p) {
            p.fillRect(rect(), colors.color(QPalette::Base));
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(tk.sunken);
            p.drawRoundedRect(lane, 4.0, 4.0);
            p.restore();

            QColor activeDiffColor = hasCustomColors_ ? differenceColor_ : tk.danger;
            if (!hasCustomColors_) {
                activeDiffColor.setAlpha(dark ? 170 : 148);
            }

            p.save();
            p.setClipRect(lane.adjusted(1, 1, -1, -1));
            if (!overviewBins_.isEmpty()) {
                const int binCount = overviewBins_.size();
                const int available = (std::max)(1, lane.height());
                QColor denseColor = activeDiffColor;
                denseColor.setAlpha(dark ? 155 : 130);
                QColor sparseColor = activeDiffColor;
                sparseColor.setAlpha(dark ? 95 : 75);
                for (int b = 0; b < binCount; ++b) {
                    const quint8 lvl = overviewBins_.at(b);
                    if (lvl == 0) continue;
                    const int y0 = lane.top() + static_cast<int>(static_cast<quint64>(b) * available / binCount);
                    const int y1 = lane.top() + static_cast<int>(static_cast<quint64>(b + 1) * available / binCount);
                    const int bh = (std::max)(2, y1 - y0);
                    p.fillRect(QRect(lane.left() + 1, y0, qMax(1, lane.width() - 2), bh),
                               lvl >= 2 ? denseColor : sparseColor);
                }
            }
            int lastY = -1;
            int lastH = 0;
            const int barW = qMax(1, lane.width() - 2);
            for (int i = 0; i < differences_.size(); ++i) {
                const int y = yForDifference(i);
                const int h = heightForDifference(i);
                if (y == lastY && h <= lastH) continue;
                lastY = y;
                lastH = h;
                p.fillRect(QRect(lane.left() + 1, y, barW, h), activeDiffColor);
            }
            p.restore();

            p.setPen(QPen(apptheme::bookmarkColor(dark), 2));
            for (int i = 0; i < bookmarks_.size(); ++i) {
                const int y = yAtOffset(bookmarks_.at(i));
                p.drawLine(lane.left() - 2, y, lane.right() + 2, y);
            }
        },
        apptheme::styleVersion());
    painter.drawPixmap(0, 0, staticLane);

    if (selectedIndex_ >= 0 && selectedIndex_ < differences_.size()) {
        const QColor activeSelectedColor = hasCustomColors_ ? selectedDifferenceColor_ : tk.accent;
        painter.save();
        painter.setClipRect(lane.adjusted(1, 1, -1, -1));
        painter.fillRect(QRect(lane.left() + 1, yForDifference(selectedIndex_),
                               qMax(1, lane.width() - 2), heightForDifference(selectedIndex_)),
                         activeSelectedColor);
        painter.restore();
    }

    const QRect indicator = viewportIndicatorRect();
    QColor indicatorColor = apptheme::accentColor(dark);
    indicatorColor.setAlpha(dark ? 42 : 24);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(indicatorColor);
    painter.drawRoundedRect(indicator.adjusted(0, 0, -1, -1), 3.0, 3.0);
    painter.setBrush(Qt::NoBrush);
    QColor vpEdge = apptheme::accentColor(dark);
    vpEdge.setAlpha(dark ? 165 : 130);
    painter.setPen(QPen(vpEdge, 1.0));
    painter.drawRoundedRect(indicator.adjusted(0, 0, -1, -1), 3.0, 3.0);
    painter.restore();

    if (currentMarkerVisible_ && selectedIndex_ >= 0 && selectedIndex_ < differences_.size()) {
        const int centerY = yForDifference(selectedIndex_)
            + heightForDifference(selectedIndex_) / 2;
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QColor markerColor = tk.accentFill;
        if (width() <= 20) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(markerColor);
            painter.drawRoundedRect(QRectF(lane.left() - 1.0, centerY - 2.0,
                                           lane.width() + 2.0, 4.0), 2.0, 2.0);
        } else {
            const int markerHalfHeight = 5;
            const QPolygon marker({
                QPoint(lane.left() - 1, centerY),
                QPoint((std::max)(0, lane.left() - 8), centerY - markerHalfHeight),
                QPoint((std::max)(0, lane.left() - 8), centerY + markerHalfHeight)
            });
            painter.setPen(QPen(markerColor, 1));
            painter.setBrush(markerColor);
            painter.drawPolygon(marker);
        }
        painter.restore();
    }
}

void DiffOverviewWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || totalBytes_ == 0) {
        return;
    }
    const QRect indicator = viewportIndicatorRect();
    pointerPressed_ = true;
    draggingViewport_ = false;
    pressPos_ = event->pos();
    pressedDiffIndex_ = differenceAtY(event->pos().y());
    dragAnchorY_ = indicator.contains(event->pos())
        ? (event->pos().y() - indicator.top())
        : (indicator.height() / 2);
    event->accept();
}

void DiffOverviewWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!pointerPressed_ || !(event->buttons() & Qt::LeftButton)) {
        const int hovered = differenceAtY(event->pos().y());
        if (hovered >= 0 && hovered < differences_.size()) {
            const bincompare::DifferenceRange& d = differences_.at(hovered);
            const bool lineBased = property("textOverviewLineBased").toBool();
            const QString tip = lineBased
                ? i18n::tr("差异 %1 / %2 · 第 %3 行（%4 行）")
                      .arg(hovered + 1).arg(differences_.size())
                      .arg(d.offsetA + 1).arg(qMax<quint64>(1, d.length))
                : i18n::tr("差异 %1 / %2 · 偏移 0x%3 · %4 字节")
                      .arg(hovered + 1).arg(differences_.size())
                      .arg(QString::number(d.offsetA, 16).toUpper())
                      .arg(d.length);
            workflowux::showPlainToolTip(event->globalPosition().toPoint(), tip, this);
        } else if (!overviewBins_.isEmpty() && totalBytes_ > 0) {
            const int insetX = width() <= 20 ? 3 : 8;
            const QRect lane = rect().adjusted(insetX, 6, -insetX, -6);
            const int relY = qBound(0, event->pos().y() - lane.top(), (std::max)(0, lane.height() - 1));
            const int binIdx = qBound(0, relY * overviewBins_.size() / (std::max)(1, lane.height()),
                                      overviewBins_.size() - 1);
            if (overviewBins_.at(binIdx) > 0) {
                const quint64 approxOff = static_cast<quint64>(binIdx) * totalBytes_
                    / static_cast<quint64>(overviewBins_.size());
                const int pct = binIdx * 100 / overviewBins_.size();
                workflowux::showPlainToolTip(event->globalPosition().toPoint(),
                                             i18n::tr("全文件差异概览 · 约 %1%（偏移 0x%2）· 点击跳转")
                                                 .arg(pct)
                                                 .arg(QString::number(approxOff, 16).toUpper()),
                                             this);
            }
        }
        return;
    }
    if (!draggingViewport_) {
        if ((event->pos() - pressPos_).manhattanLength() < QApplication::startDragDistance()) {
            return;
        }
        draggingViewport_ = true;
        setCursor(Qt::ClosedHandCursor);
    }
    emit logicalOffsetActivated(topLogicalOffset(event->pos().y() - dragAnchorY_));
    event->accept();
}

void DiffOverviewWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || !pointerPressed_) {
        return;
    }
    const bool wasDragging = draggingViewport_;
    draggingViewport_ = false;
    pointerPressed_ = false;
    setCursor(Qt::OpenHandCursor);
    if (wasDragging) {
        emit logicalOffsetActivated(topLogicalOffset(event->pos().y() - dragAnchorY_));
    } else if (pressedDiffIndex_ >= 0) {
        setSelectedIndex(pressedDiffIndex_);
        emit differenceActivated(pressedDiffIndex_);
    } else if (!viewportIndicatorRect().contains(pressPos_)) {
        emit logicalOffsetActivated(topLogicalOffset(pressPos_.y() - dragAnchorY_));
    }
    pressedDiffIndex_ = -1;
    event->accept();
}

int DiffOverviewWidget::yForDifference(int index) const
{
    if (index < 0 || index >= differences_.size()) {
        return 0;
    }

    const int available = (std::max)(1, height() - 16);
    if (totalBytes_ == 0) {
        return 8 + index * available / (std::max)(1, static_cast<int>(differences_.size()));
    }

    const bincompare::DifferenceRange& diff = differences_.at(index);
    const quint64 logicalOffset = diff.offsetA >= options_.startOffsetA
        ? diff.offsetA - options_.startOffsetA
        : 0;
    const quint64 clampedOffset = (std::min)(logicalOffset, totalBytes_);
    return 8 + static_cast<int>(clampedOffset * static_cast<quint64>(available) / totalBytes_);
}

int DiffOverviewWidget::heightForDifference(int index) const
{
    if (property("textOverviewLineBased").toBool()) {
        return index == selectedIndex_ ? 4 : 3;
    }
    if (index < 0 || index >= differences_.size() || totalBytes_ == 0) {
        return 4;
    }

    const int available = (std::max)(1, height() - 16);
    const quint64 length = (std::min)(differences_.at(index).length, totalBytes_);
    const quint64 scaled = length * static_cast<quint64>(available) / totalBytes_;
    const quint64 clamped = (std::min)(scaled, static_cast<quint64>(40));
    return static_cast<int>((std::max)(static_cast<quint64>(3), clamped));
}

int DiffOverviewWidget::yAtOffset(quint64 logicalOffset) const
{
    const int available = (std::max)(1, height() - 16);
    if (totalBytes_ == 0) {
        return 8;
    }
    const quint64 clampedOffset = (std::min)(logicalOffset, totalBytes_);
    return 8 + static_cast<int>(clampedOffset * static_cast<quint64>(available) / totalBytes_);
}

int DiffOverviewWidget::differenceAtY(int y) const
{
    if (differences_.isEmpty()) {
        return -1;
    }

    int bestIndex = -1;
    int bestDistance = (std::numeric_limits<int>::max)();
    for (int i = 0; i < differences_.size(); ++i) {
        const int center = yForDifference(i) + heightForDifference(i) / 2;
        const int distance = std::abs(center - y);
        if (distance < bestDistance) {
            bestDistance = distance;
            bestIndex = i;
        }
    }
    if (bestIndex < 0) {
        return -1;
    }
    const int hitDistance = heightForDifference(bestIndex) / 2 + 5;
    return bestDistance <= hitDistance ? bestIndex : -1;
}

QRect DiffOverviewWidget::viewportIndicatorRect() const
{
    const int insetX = width() <= 20 ? 1 : 3;
    const QRect lane = rect().adjusted(insetX, 6, -insetX, -6);
    if (lane.height() <= 0) {
        return QRect();
    }
    if (totalBytes_ == 0) {
        return QRect(lane.left(), lane.top(), lane.width(), 18);
    }
    const quint64 visible = (std::min)(viewportBytes_, totalBytes_);
    const int height = (std::min)(lane.height(),
        (std::max)(18, static_cast<int>(static_cast<long double>(visible)
                                       * lane.height() / totalBytes_)));
    const quint64 maximumOffset = totalBytes_ > visible ? totalBytes_ - visible : 0;
    const quint64 clamped = (std::min)(viewportOffset_, maximumOffset);
    const int travel = (std::max)(0, lane.height() - height);
    const int top = maximumOffset == 0
        ? lane.top()
        : lane.top() + static_cast<int>(static_cast<long double>(clamped)
                                        * travel / maximumOffset);
    return QRect(lane.left(), top, lane.width(), height);
}

quint64 DiffOverviewWidget::topLogicalOffset(int top) const
{
    const int insetX = width() <= 20 ? 1 : 3;
    const QRect lane = rect().adjusted(insetX, 6, -insetX, -6);
    const int indicatorHeight = viewportIndicatorRect().height();
    const int travel = (std::max)(0, lane.height() - indicatorHeight);
    const quint64 visible = (std::min)(viewportBytes_, totalBytes_);
    const quint64 maximumOffset = totalBytes_ > visible ? totalBytes_ - visible : 0;
    if (travel == 0 || maximumOffset == 0) {
        return 0;
    }
    const int clampedTop = (std::max)(lane.top(), (std::min)(top, lane.top() + travel));
    return static_cast<quint64>(static_cast<long double>(clampedTop - lane.top())
                                * maximumOffset / travel);
}
