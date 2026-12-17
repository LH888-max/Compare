#ifndef BFC_DROPOVERLAY_H
#define BFC_DROPOVERLAY_H

#include <QWidget>

class DropOverlay final : public QWidget {
    Q_OBJECT

public:
    explicit DropOverlay(QWidget* parent = nullptr);

    void showForPosition(const QPoint& localPos, int urlCount);
    void hideOverlay();
    int activeSide() const { return activeSide_; } // 0 = both, 1 = left, 2 = right

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    int activeSide_ = 0;
    int urlCount_ = 1;
};

#endif // BFC_DROPOVERLAY_H
