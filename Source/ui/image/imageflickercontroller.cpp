#include "imageflickercontroller.h"

#include <QTimer>

ImageFlickerController::ImageFlickerController(QObject* parent)
    : QObject(parent),
      timer_(new QTimer(this))
{
    timer_->setInterval(intervalMs_);
    connect(timer_, &QTimer::timeout, this, [this]() {
        showingRight_ = !showingRight_;
        emit showingSideChanged(showingRight_);
        emit stateChanged();
    });
}

void ImageFlickerController::setActive(bool active)
{
    if (active_ == active) return;
    active_ = active;
    if (!active_) {
        timer_->stop();
        if (showingRight_) {
            showingRight_ = false;
            emit showingSideChanged(showingRight_);
        }
    } else {
        syncTimer();
    }
    emit stateChanged();
}

void ImageFlickerController::setPlaying(bool playing)
{
    if (playing_ == playing) return;
    playing_ = playing;
    syncTimer();
    emit stateChanged();
}

void ImageFlickerController::togglePlaying()
{
    setPlaying(!playing_);
}

void ImageFlickerController::setIntervalMs(int ms)
{
    const int clamped = qBound(150, ms, 2000);
    if (intervalMs_ == clamped) return;
    intervalMs_ = clamped;
    timer_->setInterval(intervalMs_);
    emit stateChanged();
}

void ImageFlickerController::stepOnce()
{
    showingRight_ = !showingRight_;
    if (playing_) {
        playing_ = false;
        timer_->stop();
    }
    emit showingSideChanged(showingRight_);
    emit stateChanged();
}

void ImageFlickerController::resetToLeft()
{
    if (!showingRight_) return;
    showingRight_ = false;
    emit showingSideChanged(showingRight_);
    emit stateChanged();
}

void ImageFlickerController::syncTimer()
{
    if (active_ && playing_) {
        timer_->setInterval(intervalMs_);
        if (!timer_->isActive()) timer_->start();
    } else {
        timer_->stop();
    }
}
