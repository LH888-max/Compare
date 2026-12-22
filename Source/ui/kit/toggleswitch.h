#ifndef TOGGLESWITCH_H
#define TOGGLESWITCH_H

#include <QCheckBox>

class QPropertyAnimation;

// Apple-style capsule toggle switch inheriting QCheckBox so existing
// findChild<QCheckBox*>(), signals, checked state, and accessibility work unchanged.
class ToggleSwitch : public QCheckBox {
    Q_OBJECT
    Q_PROPERTY(qreal thumbPos READ thumbPos WRITE setThumbPos)

public:
    explicit ToggleSwitch(QWidget* parent = nullptr);
    explicit ToggleSwitch(const QString& text, QWidget* parent = nullptr);

    qreal thumbPos() const { return thumbPos_; }
    void setThumbPos(qreal pos);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    bool hitButton(const QPoint& pos) const override;
    void paintEvent(QPaintEvent* event) override;
    void nextCheckState() override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void init();
    void animateTo(bool checked);

    qreal thumbPos_ = 0.0;
    bool hovered_ = false;
    QPropertyAnimation* anim_ = nullptr;
};

#endif // TOGGLESWITCH_H
