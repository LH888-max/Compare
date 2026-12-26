#ifndef TEXTMINIMAPWIDGET_H
#define TEXTMINIMAPWIDGET_H

#include "cachedoverviewlane.h"
#include "textcomparer.h"

#include <QHash>
#include <QPointer>
#include <QVector>
#include <QWidget>

class QMouseEvent;
class QPaintEvent;
class TextPreviewEdit;

class TextMinimapWidget final : public QWidget {
    Q_OBJECT

public:
    enum class DiffMark : quint8 {
        None = 0,
        Different = 1,
        Minor = 2,
        Moved = 3,
        Missing = 4
    };

    explicit TextMinimapWidget(TextPreviewEdit* editor,
                               bool rightSide,
                               QWidget* parent = nullptr);

    void setDifferences(const QVector<textcompare::TextDifference>& differences,
                        const QVector<int>& diffBlocks);
    void clearDifferences();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void scrollToY(int y);

    QPointer<TextPreviewEdit> editor_;
    bool rightSide_ = false;
    bool dragging_ = false;
    QHash<int, DiffMark> diffMarks_;
    mutable overviewcache::CachedOverviewLane laneCache_;
};

#endif // TEXTMINIMAPWIDGET_H
