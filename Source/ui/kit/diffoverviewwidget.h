#ifndef DIFFOVERVIEWWIDGET_H
#define DIFFOVERVIEWWIDGET_H

#include "cachedoverviewlane.h"
#include "filecomparer.h"

#include <QColor>
#include <QVector>
#include <QWidget>

class DiffOverviewWidget : public QWidget {
    Q_OBJECT

public:
    explicit DiffOverviewWidget(QWidget* parent = 0);

    void setDifferences(const QVector<bincompare::DifferenceRange>& differences,
                        const bincompare::CompareOptions& options,
                        quint64 totalBytes);
    void setOverviewBins(const QVector<quint8>& bins, quint64 totalBytes);
    void clearDifferences();
    void setBookmarks(const QVector<quint64>& bookmarks);
    void clearBookmarks();
    void setDifferenceColors(const QColor& color, const QColor& selectedColor);
    void showMarker(bool visible);
    void setSelectedIndex(int index);
    void setViewport(quint64 logicalOffset, quint64 visibleBytes);
    QColor differenceColor() const;
    QColor selectedDifferenceColor() const;
    bool currentMarkerVisible() const;
    int selectedIndex() const;
    int differenceCount() const;
    QSize sizeHint() const override;

signals:
    void differenceActivated(int index);
    void logicalOffsetActivated(quint64 logicalOffset);

protected:
    void changeEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    int yForDifference(int index) const;
    int heightForDifference(int index) const;
    int differenceAtY(int y) const;
    int yAtOffset(quint64 logicalOffset) const;
    QRect viewportIndicatorRect() const;
    quint64 topLogicalOffset(int top) const;

    QVector<bincompare::DifferenceRange> differences_;
    QVector<quint8> overviewBins_;
    QVector<quint64> bookmarks_;
    bincompare::CompareOptions options_;
    quint64 totalBytes_;
    quint64 viewportOffset_;
    quint64 viewportBytes_;
    QColor differenceColor_;
    QColor selectedDifferenceColor_;
    bool hasCustomColors_ = false;
    int selectedIndex_;
    int dragAnchorY_;
    bool draggingViewport_;
    bool pointerPressed_ = false;
    QPoint pressPos_;
    int pressedDiffIndex_ = -1;
    bool currentMarkerVisible_;
    mutable overviewcache::CachedOverviewLane laneCache_;
};

#endif // DIFFOVERVIEWWIDGET_H
