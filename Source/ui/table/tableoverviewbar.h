#ifndef TABLEOVERVIEWBAR_H
#define TABLEOVERVIEWBAR_H

#include "cachedoverviewlane.h"

#include <QVector>
#include <QWidget>

class TableOverviewBar : public QWidget {
    Q_OBJECT

public:
    explicit TableOverviewBar(QWidget* parent = nullptr);

    void setRows(int totalRows, const QVector<int>& diffRows);
    void setViewport(int firstRow, int visibleRows);
    void setSelectedRow(int row);
    int totalRows() const { return totalRows_; }
    int differenceCount() const { return diffRows_.size(); }

signals:
    void rowActivated(int row);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    int rowAtX(int x) const;

    int totalRows_ = 0;
    int firstRow_ = 0;
    int visibleRows_ = 0;
    int selectedRow_ = -1;
    QVector<int> diffRows_;
    mutable overviewcache::CachedOverviewLane laneCache_;
};

#endif // TABLEOVERVIEWBAR_H
