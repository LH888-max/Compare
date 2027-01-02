#ifndef BFC_PAIREDRESULTVIEW_OVERVIEW_H
#define BFC_PAIREDRESULTVIEW_OVERVIEW_H

#include "cachedoverviewlane.h"

#include <QColor>
#include <QVector>
#include <QWidget>

class QAbstractItemModel;
class QMouseEvent;
class QPaintEvent;
class QTableView;

namespace pairedresultview_detail {

struct OverviewEntry {
    int row;
    QColor color;
};

class RowDifferenceOverview : public QWidget {
public:
    explicit RowDifferenceOverview(QTableView* view, QWidget* parent);

    void setModel(QAbstractItemModel* model);
    void setRole(int role);
    void rebuildCache();

protected:
    void changeEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    int nearestDiffRow(int yPos) const;

    QTableView* view_;
    QAbstractItemModel* model_;
    int role_;
    QVector<OverviewEntry> diffEntries_;
    int totalRows_ = 0;
    mutable overviewcache::CachedOverviewLane laneCache_;
};

} // namespace pairedresultview_detail

#endif // BFC_PAIREDRESULTVIEW_OVERVIEW_H
