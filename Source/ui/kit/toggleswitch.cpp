#include "toggleswitch.h"
#include "apptheme.h"

#include <QEasingCurve>
#include <QEnterEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QPaintEvent>
#include <QPainter>
#include <QPropertyAnimation>

namespace {
constexpr int kTrackWidth = 36;
constexpr int kTrackHeight = 20;
constexpr int kThumbSize = 16;
constexpr int kThumbInset = 2;
constexpr int kTextGap = 8;
} // namespace

ToggleSwitch::ToggleSwitch(QWidget* parent)
    : QCheckBox(parent)
{
    init();
}

ToggleSwitch::ToggleSwitch(const QString& text, QWidget* parent)
    : QCheckBox(text, parent)
{
    init();
}

void ToggleSwitch::init()
{
    setProperty("bfcThemeAware", true);
    setAttribute(Qt::WA_Hover, true);
    setCursor(Qt::PointingHandCursor);
    thumbPos_ = isChecked() ? 1.0 : 0.0;

    anim_ = new QPropertyAnimation(this, "thumbPos", this);
    anim_->setDuration(140);
    anim_->setEasingCurve(QEasingCurve::OutCubic);

    connect(this, &QCheckBox::toggled, this, [this](bool checked) {
        animateTo(checked);
    });
}

void ToggleSwitch::setThumbPos(qreal pos)
{
    const qreal clamped = qBound(0.0, pos, 1.0);
    if (!qFuzzyCompare(thumbPos_, clamped)) {
        thumbPos_ = clamped;
        update();
    }
}

QSize ToggleSwitch::sizeHint() const
{
    int w = kTrackWidth + 4;
    int h = kTrackHeight + 4;
    const QString label = text();
    if (!label.isEmpty()) {
        const QFontMetrics fm = fontMetrics();
        w += kTextGap + fm.horizontalAdvance(label);
        h = qMax(h, fm.height() + 4);
    }
    return QSize(w, h);
}

QSize ToggleSwitch::minimumSizeHint() const
{
    return sizeHint();
}

bool ToggleSwitch::hitButton(const QPoint& pos) const
{
    return rect().contains(pos);
}

void ToggleSwitch::nextCheckState()
{
    QCheckBox::nextCheckState();
    animateTo(isChecked());
}

void ToggleSwitch::enterEvent(QEnterEvent* event)
{
    hovered_ = true;
    update();
    QCheckBox::enterEvent(event);
}

void ToggleSwitch::leaveEvent(QEvent* event)
{
    hovered_ = false;
    update();
    QCheckBox::leaveEvent(event);
}

void ToggleSwitch::animateTo(bool checked)
{
    const qreal target = checked ? 1.0 : 0.0;
    const bool skipAnim = !isVisible()
        || QGuiApplication::platformName() == QLatin1String("offscreen");
    if (skipAnim) {
        if (anim_) anim_->stop();
        setThumbPos(target);
        return;
    }
    if (!anim_) {
        setThumbPos(target);
        return;
    }
    anim_->stop();
    anim_->setStartValue(thumbPos_);
    anim_->setEndValue(target);
    anim_->start();
}

void ToggleSwitch::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const bool enabled = isEnabled();

    const int trackY = (height() - kTrackHeight) / 2;
    const QRectF trackRect(2.0, trackY, kTrackWidth, kTrackHeight);
    const qreal radius = kTrackHeight / 2.0;

    // Interpolate track color smoothly between off (neutral gray) and on (Apple blue)
    const QColor offColor = dark ? QColor(255, 255, 255, 48) : QColor(120, 120, 128, 56);
    const QColor onColor = dark ? tk.accent : tk.accent;
    QColor trackColor;
    if (enabled) {
        const QColor offOpaque = apptheme::blendOver(offColor, tk.surface);
        trackColor = QColor(
            qRound(offOpaque.red() + (onColor.red() - offOpaque.red()) * thumbPos_),
            qRound(offOpaque.green() + (onColor.green() - offOpaque.green()) * thumbPos_),
            qRound(offOpaque.blue() + (onColor.blue() - offOpaque.blue()) * thumbPos_));
        if (hovered_ && !isDown()) {
            trackColor = trackColor.lighter(dark ? 110 : 96);
        }
    } else {
        trackColor = tk.sunken;
    }

    p.setPen(Qt::NoPen);
    p.setBrush(trackColor);
    p.drawRoundedRect(trackRect, radius, radius);

    // Subtle inner focus ring when focused via keyboard
    if (hasFocus() && enabled) {
        QColor ring = tk.accent;
        ring.setAlpha(150);
        p.setPen(QPen(ring, 1.8));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(trackRect.adjusted(-1.5, -1.5, 1.5, 1.5), radius + 1.5, radius + 1.5);
    }

    // Sliding white capsule thumb with soft gravity edge
    const qreal travel = kTrackWidth - kThumbSize - kThumbInset * 2;
    const qreal thumbX = trackRect.left() + kThumbInset + travel * thumbPos_;
    const qreal thumbY = trackRect.top() + kThumbInset;
    const qreal stretch = (isDown() && enabled) ? 3.0 : 0.0;
    const qreal drawX = thumbPos_ > 0.5 ? thumbX - stretch : thumbX;
    const QRectF thumbRect(drawX, thumbY, kThumbSize + stretch, kThumbSize);

    // Soft shadow under thumb
    if (enabled) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, dark ? 72 : 34));
        p.drawRoundedRect(thumbRect.translated(0.0, 1.0), kThumbSize / 2.0, kThumbSize / 2.0);
    }

    p.setPen(QPen(enabled ? QColor(0, 0, 0, dark ? 40 : 20) : tk.border, 0.75));
    p.setBrush(enabled ? QColor(255, 255, 255) : (dark ? QColor(142, 142, 147) : QColor(242, 242, 247)));
    p.drawRoundedRect(thumbRect, kThumbSize / 2.0, kThumbSize / 2.0);

    // Optional label text
    const QString label = text();
    if (!label.isEmpty()) {
        const QRect textRect(kTrackWidth + 4 + kTextGap, 0,
                             qMax(0, width() - (kTrackWidth + 4 + kTextGap)), height());
        p.setPen(enabled ? tk.textPrimary : tk.textDisabled);
        p.setFont(font());
        p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextShowMnemonic, label);
    }
}
