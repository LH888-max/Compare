#ifndef STARTUPPROFILER_H
#define STARTUPPROFILER_H

#include <QObject>
#include <QPointer>
#include <QString>

#include <chrono>
#include <functional>

class QEvent;
class QWidget;

class StartupProfiler final : public QObject {
    Q_OBJECT

public:
    using Clock = std::chrono::steady_clock;

    struct Report {
        double totalMs = 0.0;
        double qappMs = 0.0;
        double envMs = 0.0;
        double themeMs = 0.0;
        double windowCtorMs = 0.0;
        double showMs = 0.0;
        double firstPaintMs = 0.0;
        double deferredMs = 0.0;
        bool usedPaintEvent = false;
    };

    explicit StartupProfiler(bool enabled,
                             bool exitAfterFirstFrame = false,
                             QObject* parent = nullptr);
    ~StartupProfiler() override = default;

    bool isEnabled() const noexcept { return enabled_; }
    bool exitAfterFirstFrame() const noexcept { return exitAfterFirstFrame_; }

    void setInitialMarks(Clock::time_point tStart,
                         Clock::time_point tQApp,
                         Clock::time_point tEnv,
                         Clock::time_point tTheme,
                         Clock::time_point tWindowCtor);
    void markQAppReady();
    void markEnvReady();
    void markThemeReady();
    void markWindowConstructed();
    void markShowIssued();

    void attachToWindow(QWidget* window, std::function<void()> onDeferredInit = {});

    QString formatReport() const;
    const Report& report() const noexcept { return report_; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    static double elapsedMs(Clock::time_point from, Clock::time_point to) noexcept;
    void handleFirstFrame(bool fromPaintEvent);
    void runDeferredPhase();

    bool enabled_ = false;
    bool exitAfterFirstFrame_ = false;
    bool firstFrameHandled_ = false;
    bool deferredExecuted_ = false;

    Clock::time_point tStart_;
    Clock::time_point tQApp_;
    Clock::time_point tEnv_;
    Clock::time_point tTheme_;
    Clock::time_point tWindowCtor_;
    Clock::time_point tShow_;
    Clock::time_point tFirstFrame_;

    QPointer<QWidget> window_;
    std::function<void()> onDeferredInit_;
    Report report_;
};

#endif // STARTUPPROFILER_H
