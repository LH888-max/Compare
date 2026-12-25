#ifndef COLORSWATCHWIDGET_H
#define COLORSWATCHWIDGET_H

#include <QColor>
#include <QWidget>

class ColorSwatchWidget final : public QWidget {
    Q_OBJECT

public:
    explicit ColorSwatchWidget(QWidget* parent = nullptr);

    QColor color() const { return color_; }
    bool hasColor() const { return color_.isValid(); }
    void setColor(const QColor& color);
    void clearColor();

    qreal cornerRadius() const { return cornerRadius_; }
    void setCornerRadius(qreal radius);

    bool dashedWhenEmpty() const { return dashedWhenEmpty_; }
    void setDashedWhenEmpty(bool enabled);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QColor color_;
    qreal cornerRadius_ = 4.0;
    bool dashedWhenEmpty_ = true;
};

#endif // COLORSWATCHWIDGET_H
