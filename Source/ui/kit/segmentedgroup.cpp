#include "segmentedgroup.h"
#include "apptheme.h"

#include <QAbstractButton>
#include <QEasingCurve>
#include <QEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QPaintEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSizePolicy>
#include <QVariantAnimation>

SegmentedGroup::SegmentedGroup(QWidget* parent)
    : QFrame(parent),
      layout_(new QHBoxLayout(this))
{
    setObjectName(QStringLiteral("segmentedGroup"));
    setProperty("bfcThemeAware", true);
    setFrameShape(QFrame::NoFrame);
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    layout_->setContentsMargins(2, 2, 2, 2);
    layout_->setSpacing(2);

    anim_ = new QVariantAnimation(this);
    anim_->setDuration(140);
    anim_->setEasingCurve(QEasingCurve::OutCubic);
    connect(anim_, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        if (destroying_) return;
        thumbRect_ = value.toRectF();
        update();
    });
}

SegmentedGroup::~SegmentedGroup()
{
    destroying_ = true;
    if (anim_) {
        anim_->stop();
    }
    for (const QPointer<QAbstractButton>& ptr : buttons_) {
        if (ptr) {
            ptr->removeEventFilter(this);
        }
    }
    buttons_.clear();
}

void SegmentedGroup::addButton(QAbstractButton* button)
{
    if (!button || destroying_ || buttons_.contains(button)) {
        return;
    }
    button->setProperty("segmentedItem", true);
    button->setProperty("bfcThemeAware", true);
    button->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    button->installEventFilter(this);
    buttons_.append(button);
    layout_->addWidget(button);

    connect(button, &QAbstractButton::toggled, this, [this]() {
        if (!destroying_) {
            refreshSelection(true);
        }
    });
    connect(button, &QObject::destroyed, this, [this, raw = button]() {
        if (destroying_) return;
        for (int i = buttons_.size() - 1; i >= 0; --i) {
            if (buttons_.at(i).isNull() || buttons_.at(i).data() == raw) {
                buttons_.removeAt(i);
            }
        }
    });
    refreshSelection(false);
}

void SegmentedGroup::setButtons(const QList<QAbstractButton*>& buttons)
{
    for (QAbstractButton* btn : buttons) {
        addButton(btn);
    }
}

QList<QAbstractButton*> SegmentedGroup::buttons() const
{
    QList<QAbstractButton*> result;
    result.reserve(buttons_.size());
    for (const QPointer<QAbstractButton>& ptr : buttons_) {
        if (ptr) result.append(ptr.data());
    }
    return result;
}

QRectF SegmentedGroup::targetThumbRect() const
{
    if (destroying_) return QRectF();
    for (const QPointer<QAbstractButton>& ptr : buttons_) {
        if (ptr && ptr->isVisible() && ptr->isChecked()) {
            return QRectF(ptr->geometry());
        }
    }
    return QRectF();
}

void SegmentedGroup::animateThumbTo(const QRectF& target, bool animate)
{
    if (destroying_) return;
    if (target.isEmpty()) {
        if (anim_) anim_->stop();
        hasThumb_ = false;
        thumbRect_ = QRectF();
        update();
        return;
    }
    const bool skipAnim = !animate
        || !hasThumb_
        || !isVisible()
        || QGuiApplication::platformName() == QLatin1String("offscreen");
    if (skipAnim || !anim_) {
        if (anim_) anim_->stop();
        thumbRect_ = target;
        hasThumb_ = true;
        update();
        return;
    }
    if (thumbRect_ == target) {
        return;
    }
    anim_->stop();
    anim_->setStartValue(thumbRect_);
    anim_->setEndValue(target);
    anim_->start();
    hasThumb_ = true;
}

void SegmentedGroup::refreshSelection(bool animate)
{
    if (destroying_) return;
    animateThumbTo(targetThumbRect(), animate);
    updateDividers();
}

void SegmentedGroup::updateDividers()
{
    if (!destroying_) update();
}

void SegmentedGroup::resizeEvent(QResizeEvent* event)
{
    QFrame::resizeEvent(event);
    if (!destroying_) refreshSelection(false);
}

void SegmentedGroup::showEvent(QShowEvent* event)
{
    QFrame::showEvent(event);
    if (destroying_) return;
    if (layout_) layout_->activate();
    refreshSelection(false);
}

bool SegmentedGroup::eventFilter(QObject* watched, QEvent* event)
{
    if (!destroying_ && event && (event->type() == QEvent::Resize
                                  || event->type() == QEvent::Move
                                  || event->type() == QEvent::Show
                                  || event->type() == QEvent::Hide)) {
        Q_UNUSED(watched);
        refreshSelection(false);
    }
    return QFrame::eventFilter(watched, event);
}

void SegmentedGroup::paintEvent(QPaintEvent*)
{
    if (destroying_) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);

    // Recessed Apple track
    const QRectF trackRect = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(dark ? QColor(255, 255, 255, 22) : QColor(0, 0, 0, 14), 1.0));
    p.setBrush(dark ? tk.sunken : tk.segmentedTrack);
    p.drawRoundedRect(trackRect, 8.0, 8.0);

    // Subtle hairline dividers between adjacent unselected buttons
    QList<QAbstractButton*> visibleButtons;
    for (const QPointer<QAbstractButton>& ptr : buttons_) {
        if (ptr && ptr->isVisible()) {
            visibleButtons.append(ptr.data());
        }
    }
    p.setPen(QPen(dark ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 22), 1.0));
    for (int i = 0; i + 1 < visibleButtons.size(); ++i) {
        const QAbstractButton* a = visibleButtons.at(i);
        const QAbstractButton* b = visibleButtons.at(i + 1);
        if (!a->isChecked() && !b->isChecked()) {
            const qreal x = (a->geometry().right() + b->geometry().left()) * 0.5 + 0.5;
            p.drawLine(QPointF(x, trackRect.top() + 5.0),
                       QPointF(x, trackRect.bottom() - 5.0));
        }
    }

    // Elevated sliding thumb behind the checked button
    if (hasThumb_ && !thumbRect_.isEmpty()) {
        const QRectF pill = thumbRect_.adjusted(0.5, 0.5, -0.5, -0.5);
        // Subtle gravity shadow
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, dark ? 72 : 24));
        p.drawRoundedRect(pill.translated(0.0, 1.0), 6.0, 6.0);

        const QColor thumbBg = dark ? QColor(QStringLiteral("#48484A")) : tk.surface;
        const QColor thumbBorder = dark ? QColor(255, 255, 255, 48) : QColor(0, 0, 0, 18);
        p.setPen(QPen(thumbBorder, 0.75));
        p.setBrush(thumbBg);
        p.drawRoundedRect(pill, 6.0, 6.0);
    }
}
