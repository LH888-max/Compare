#ifndef BFC_DROPOVERLAY_H
#define BFC_DROPOVERLAY_H

#include <QWidget>

class DropOverlay final : public QWidget {
    Q_OBJECT

public:
    explicit DropOverlay(QWidget* parent = nullptr);

    void showForPosition(const QPoint& localPos,
                         int urlCount,
                         int zoneCount = 2,
                         const QRect& targetRect = QRect());
    void hideOverlay();
    int activeSide() const { return activeSide_; } // 0 = all, 1 = left, 2 = right, 3 = base
    int zoneCount() const { return zoneCount_; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    int activeSide_ = 0;
    int urlCount_ = 1;
    int zoneCount_ = 2;
};

#endif // BFC_DROPOVERLAY_H
