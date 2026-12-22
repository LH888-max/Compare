#include "colorswatchwidget.h"
#include "apptheme.h"

#include <QPainter>
#include <QPainterPath>

ColorSwatchWidget::ColorSwatchWidget(QWidget* parent)
    : QWidget(parent)
{
    setProperty("bfcThemeAware", true);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void ColorSwatchWidget::setColor(const QColor& color)
{
    if (color_ == color && color_.isValid() == color.isValid()) {
        return;
    }
    color_ = color;
    update();
}

void ColorSwatchWidget::clearColor()
{
    if (!color_.isValid()) {
        return;
    }
    color_ = QColor();
    update();
}

void ColorSwatchWidget::setCornerRadius(qreal radius)
{
    const qreal clamped = qMax<qreal>(0.0, radius);
    if (qFuzzyCompare(cornerRadius_, clamped)) {
        return;
    }
    cornerRadius_ = clamped;
    update();
}

void ColorSwatchWidget::setDashedWhenEmpty(bool enabled)
{
    if (dashedWhenEmpty_ == enabled) {
        return;
    }
    dashedWhenEmpty_ = enabled;
    update();
}

QSize ColorSwatchWidget::sizeHint() const
{
    return QSize(22, 22);
}

QSize ColorSwatchWidget::minimumSizeHint() const
{
    return QSize(14, 14);
}

void ColorSwatchWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    if (box.isEmpty()) {
        return;
    }

    QPainterPath clip;
    clip.addRoundedRect(box, cornerRadius_, cornerRadius_);

    if (!color_.isValid()) {
        p.setPen(QPen(tk.borderStrong, 1.0, dashedWhenEmpty_ ? Qt::DashLine : Qt::SolidLine));
        p.setBrush(tk.sunken);
        p.drawPath(clip);
        return;
    }

    if (color_.alpha() < 255) {
        p.save();
        p.setClipPath(clip);
        const int cell = 5;
        const QColor c1 = dark ? QColor(QStringLiteral("#3A3A3C")) : QColor(QStringLiteral("#FFFFFF"));
        const QColor c2 = dark ? QColor(QStringLiteral("#2C2C2E")) : QColor(QStringLiteral("#E5E5EA"));
        for (int y = 0; y < height(); y += cell) {
            for (int x = 0; x < width(); x += cell) {
                p.fillRect(x, y, cell, cell, (((x / cell) + (y / cell)) % 2 == 0) ? c1 : c2);
            }
        }
        p.fillRect(rect(), color_);
        p.restore();
        p.setBrush(Qt::NoBrush);
    } else {
        p.setBrush(color_);
    }

    p.setPen(QPen(tk.borderStrong, 1.0));
    p.drawRoundedRect(box, cornerRadius_, cornerRadius_);
}
