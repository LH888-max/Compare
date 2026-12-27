#include "startupprofiler.h"

#include <QCoreApplication>
#include <QEvent>
#include <QIODevice>
#include <QStringConverter>
#include <QTextStream>
#include <QTimer>
#include <QWidget>

#include <cstdio>

StartupProfiler::StartupProfiler(bool enabled, bool exitAfterFirstFrame, QObject* parent)
    : QObject(parent),
      enabled_(enabled),
      exitAfterFirstFrame_(exitAfterFirstFrame),
      tStart_(Clock::now()),
      tQApp_(tStart_),
      tEnv_(tStart_),
      tTheme_(tStart_),
      tWindowCtor_(tStart_),
      tShow_(tStart_),
      tFirstFrame_(tStart_)
{
}

double StartupProfiler::elapsedMs(Clock::time_point from, Clock::time_point to) noexcept
{
    return std::chrono::duration<double, std::milli>(to - from).count();
}

void StartupProfiler::setInitialMarks(Clock::time_point tStart,
                                      Clock::time_point tQApp,
                                      Clock::time_point tEnv,
                                      Clock::time_point tTheme,
                                      Clock::time_point tWindowCtor)
{
    tStart_ = tStart;
    tQApp_ = tQApp;
    tEnv_ = tEnv;
    tTheme_ = tTheme;
    tWindowCtor_ = tWindowCtor;
    tShow_ = tWindowCtor;
    tFirstFrame_ = tWindowCtor;
    report_.qappMs = elapsedMs(tStart_, tQApp_);
    report_.envMs = elapsedMs(tQApp_, tEnv_);
    report_.themeMs = elapsedMs(tEnv_, tTheme_);
    report_.windowCtorMs = elapsedMs(tTheme_, tWindowCtor_);
}

void StartupProfiler::markQAppReady()
{
    tQApp_ = Clock::now();
    report_.qappMs = elapsedMs(tStart_, tQApp_);
}

void StartupProfiler::markEnvReady()
{
    tEnv_ = Clock::now();
    report_.envMs = elapsedMs(tQApp_, tEnv_);
}

void StartupProfiler::markThemeReady()
{
    tTheme_ = Clock::now();
    report_.themeMs = elapsedMs(tEnv_, tTheme_);
}

void StartupProfiler::markWindowConstructed()
{
    tWindowCtor_ = Clock::now();
    report_.windowCtorMs = elapsedMs(tTheme_, tWindowCtor_);
}

void StartupProfiler::markShowIssued()
{
    tShow_ = Clock::now();
    report_.showMs = elapsedMs(tWindowCtor_, tShow_);
}

void StartupProfiler::attachToWindow(QWidget* window, std::function<void()> onDeferredInit)
{
    window_ = window;
    onDeferredInit_ = std::move(onDeferredInit);
    if (!window_) {
        handleFirstFrame(false);
        return;
    }
    window_->installEventFilter(this);
    QPointer<StartupProfiler> self(this);
    QTimer::singleShot(120, this, [self]() {
        if (self && !self->firstFrameHandled_) {
            self->handleFirstFrame(false);
        }
    });
}

bool StartupProfiler::eventFilter(QObject* watched, QEvent* event)
{
    if (!firstFrameHandled_ && watched == window_ && event && event->type() == QEvent::Paint) {
        handleFirstFrame(true);
    }
    return QObject::eventFilter(watched, event);
}

void StartupProfiler::handleFirstFrame(bool fromPaintEvent)
{
    if (firstFrameHandled_) {
        return;
    }
    firstFrameHandled_ = true;
    tFirstFrame_ = Clock::now();
    report_.usedPaintEvent = fromPaintEvent;
    report_.firstPaintMs = elapsedMs(tShow_, tFirstFrame_);
    report_.totalMs = elapsedMs(tStart_, tFirstFrame_);

    if (window_) {
        window_->removeEventFilter(this);
    }

    QPointer<StartupProfiler> self(this);
    QTimer::singleShot(0, this, [self]() {
        if (self) {
            self->runDeferredPhase();
        }
    });
}

void StartupProfiler::runDeferredPhase()
{
    if (deferredExecuted_) {
        return;
    }
    deferredExecuted_ = true;
    const auto tDefStart = Clock::now();
    if (onDeferredInit_) {
        auto fn = std::move(onDeferredInit_);
        fn();
    }
    const auto tDefEnd = Clock::now();
    report_.deferredMs = elapsedMs(tDefStart, tDefEnd);

    if (enabled_) {
        QTextStream out(stdout, QIODevice::WriteOnly);
        out.setEncoding(QStringConverter::Utf8);
        out << formatReport() << Qt::endl;
        out.flush();
    }
    if (exitAfterFirstFrame_) {
        QCoreApplication::quit();
    }
}

QString StartupProfiler::formatReport() const
{
    return QStringLiteral(
               "STARTUP_PROFILE total_ms=%1 qapp_ms=%2 env_ms=%3 theme_ms=%4 "
               "window_ctor_ms=%5 show_ms=%6 first_paint_ms=%7 deferred_ms=%8 paint_event=%9")
        .arg(report_.totalMs, 0, 'f', 2)
        .arg(report_.qappMs, 0, 'f', 2)
        .arg(report_.envMs, 0, 'f', 2)
        .arg(report_.themeMs, 0, 'f', 2)
        .arg(report_.windowCtorMs, 0, 'f', 2)
        .arg(report_.showMs, 0, 'f', 2)
        .arg(report_.firstPaintMs, 0, 'f', 2)
        .arg(report_.deferredMs, 0, 'f', 2)
        .arg(report_.usedPaintEvent ? 1 : 0);
}
