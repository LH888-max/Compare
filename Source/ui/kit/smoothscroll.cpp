#include "smoothscroll.h"
#include "apptheme.h"

#include <QAbstractScrollArea>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPointer>
#include <QScreen>
#include <QScrollBar>
#include <QTimer>
#include <QWheelEvent>

#include <cmath>

namespace {

bool smoothEnabled()
{
    if (QCoreApplication::instance()
        && QCoreApplication::instance()->property("bfcForceSmoothScrollForTest").toBool()) {
        return true;
    }
    if (!apptheme::smoothScrolling()) return false;
    return QGuiApplication::platformName() != QLatin1String("offscreen");
}

int nativeFrameIntervalMs(const QWidget* widget)
{
    QScreen* screen = widget ? widget->screen() : nullptr;
    if (!screen) screen = QGuiApplication::primaryScreen();
    const qreal hz = screen ? screen->refreshRate() : 60.0;
    const qreal clampedHz = qBound(60.0, hz > 1.0 ? hz : 60.0, 240.0);
    return qBound(4, qRound(1000.0 / clampedHz), 16);
}

class SmoothScrollAnimator final : public QObject {
public:
    explicit SmoothScrollAnimator(QScrollBar* bar)
        : QObject(bar), bar_(bar), timer_(new QTimer(this))
    {
        timer_->setTimerType(Qt::PreciseTimer);
        timer_->setInterval(nativeFrameIntervalMs(bar));
        connect(timer_, &QTimer::timeout, this, &SmoothScrollAnimator::step);
        if (bar_) {
            connect(bar_, &QScrollBar::sliderPressed, this, &SmoothScrollAnimator::stopAndSync);
            connect(bar_, &QScrollBar::actionTriggered, this, [this](int action) {
                if (!applying_ && action != QAbstractSlider::SliderNoAction) {
                    stopAndSync();
                }
            });
            connect(bar_, &QScrollBar::valueChanged, this, [this](int value) {
                if (!applying_ && timer_->isActive() && value != lastAppliedValue_) {
                    stopAndSync();
                }
            });
        }
    }

    void setPartner(QScrollBar* partner)
    {
        partner_ = partner;
    }

    void stopPartner()
    {
        if (!partner_) return;
        if (auto* anim = static_cast<SmoothScrollAnimator*>(
                partner_->findChild<QObject*>(QStringLiteral("bfcSmoothAnimator"), Qt::FindDirectChildrenOnly))) {
            anim->stopAndSync();
        }
    }

    void addDelta(double deltaSteps)
    {
        if (!bar_) return;
        stopPartner();
        if (!timer_->isActive()) {
            timer_->setInterval(nativeFrameIntervalMs(bar_));
            current_ = static_cast<double>(bar_->value());
            target_ = current_;
            lastAppliedValue_ = bar_->value();
            clock_.restart();
        }
        target_ = qBound(static_cast<double>(bar_->minimum()),
                         target_ + deltaSteps,
                         static_cast<double>(bar_->maximum()));
        if (!timer_->isActive()) timer_->start();
    }

    void stopAndSync()
    {
        if (timer_->isActive()) {
            timer_->stop();
        }
        if (bar_) {
            current_ = static_cast<double>(bar_->value());
            target_ = current_;
            lastAppliedValue_ = bar_->value();
        }
    }

    bool isRunning() const { return timer_ && timer_->isActive(); }

    void scrollTo(int value)
    {
        if (!bar_) return;
        stopPartner();
        const int clamped = qBound(bar_->minimum(), value, bar_->maximum());
        if (!smoothEnabled() || qAbs(clamped - bar_->value()) <= 1) {
            timer_->stop();
            applyValue(clamped);
            return;
        }
        timer_->setInterval(nativeFrameIntervalMs(bar_));
        current_ = static_cast<double>(bar_->value());
        target_ = static_cast<double>(clamped);
        lastAppliedValue_ = bar_->value();
        clock_.restart();
        if (!timer_->isActive()) timer_->start();
    }

private:
    void applyValue(int value)
    {
        if (!bar_) return;
        applying_ = true;
        lastAppliedValue_ = value;
        bar_->setValue(value);
        applying_ = false;
    }

    void step()
    {
        if (!bar_) {
            timer_->stop();
            return;
        }
        const double diff = target_ - current_;
        if (std::abs(diff) < 0.6) {
            applyValue(qRound(target_));
            timer_->stop();
            return;
        }
        // Frame-rate independent exponential damping (tau ≈ 38ms -> crisp Apple-like settle).
        const qint64 elapsedMs = clock_.isValid() ? qBound<qint64>(qint64{1}, clock_.restart(), qint64{64}) : 8;
        const double alpha = 1.0 - std::exp(-static_cast<double>(elapsedMs) / 38.0);
        current_ += diff * alpha;
        applyValue(qRound(current_));
    }

    QPointer<QScrollBar> bar_;
    QPointer<QScrollBar> partner_;
    QTimer* timer_;
    QElapsedTimer clock_;
    double current_ = 0.0;
    double target_ = 0.0;
    int lastAppliedValue_ = 0;
    bool applying_ = false;
};

SmoothScrollAnimator* animatorFor(QScrollBar* bar)
{
    if (!bar) return nullptr;
    auto* anim = static_cast<SmoothScrollAnimator*>(
        bar->findChild<QObject*>(QStringLiteral("bfcSmoothAnimator"), Qt::FindDirectChildrenOnly));
    if (!anim) {
        anim = new SmoothScrollAnimator(bar);
        anim->setObjectName(QStringLiteral("bfcSmoothAnimator"));
    }
    return anim;
}

class SmoothWheelFilter final : public QObject {
public:
    explicit SmoothWheelFilter(QAbstractScrollArea* area)
        : QObject(area), area_(area)
    {
        if (area_ && area_->viewport()) {
            area_->viewport()->installEventFilter(this);
        }
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (!area_ || watched != area_->viewport() || event->type() != QEvent::Wheel) {
            return false;
        }
        if (!smoothEnabled()) return false;
        auto* we = static_cast<QWheelEvent*>(event);
        if (we->modifiers().testFlag(Qt::ControlModifier)
            || we->modifiers().testFlag(Qt::ShiftModifier)) {
            return false;
        }
        // High-precision touchpad / pixel-delta events pass directly through to Qt for 1:1 tracking.
        const QPoint pixelDelta = we->pixelDelta();
        if (!pixelDelta.isNull() && pixelDelta.y() != 0) {
            if (QScrollBar* bar = area_->verticalScrollBar()) {
                if (auto* anim = static_cast<SmoothScrollAnimator*>(
                        bar->findChild<QObject*>(QStringLiteral("bfcSmoothAnimator"), Qt::FindDirectChildrenOnly))) {
                    anim->stopAndSync();
                }
            }
            return false;
        }
        if (we->angleDelta().y() == 0) {
            return false;
        }
        QScrollBar* bar = area_->verticalScrollBar();
        if (!bar || bar->maximum() <= bar->minimum()) return false;
        const double notches = static_cast<double>(we->angleDelta().y()) / 120.0;
        const double step = qMax(1.0, static_cast<double>(bar->singleStep()) * 3.0);
        animatorFor(bar)->addDelta(-notches * step);
        we->accept();
        return true;
    }

private:
    QPointer<QAbstractScrollArea> area_;
};

} // namespace

namespace smoothscroll {

void install(QAbstractScrollArea* area)
{
    if (!area || area->property("bfcSmoothScrollInstalled").toBool()) return;
    area->setProperty("bfcSmoothScrollInstalled", true);
    new SmoothWheelFilter(area);
}

void animateTo(QScrollBar* bar, int targetValue)
{
    if (!bar) return;
    if (!smoothEnabled()) {
        bar->setValue(qBound(bar->minimum(), targetValue, bar->maximum()));
        return;
    }
    animatorFor(bar)->scrollTo(targetValue);
}

void stop(QScrollBar* bar)
{
    if (!bar) return;
    if (auto* anim = static_cast<SmoothScrollAnimator*>(
            bar->findChild<QObject*>(QStringLiteral("bfcSmoothAnimator"), Qt::FindDirectChildrenOnly))) {
        anim->stopAndSync();
    }
}

void linkPair(QScrollBar* a, QScrollBar* b)
{
    if (!a || !b || a == b) return;
    animatorFor(a)->setPartner(b);
    animatorFor(b)->setPartner(a);
}

bool isAnimating(QScrollBar* bar)
{
    if (!bar) return false;
    if (auto* anim = static_cast<SmoothScrollAnimator*>(
            bar->findChild<QObject*>(QStringLiteral("bfcSmoothAnimator"), Qt::FindDirectChildrenOnly))) {
        return anim->isRunning();
    }
    return false;
}

} // namespace smoothscroll
