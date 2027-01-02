#ifndef BFC_SESSIONRECOVERYCONTROLLER_H
#define BFC_SESSIONRECOVERYCONTROLLER_H

#include <QObject>
#include <QString>
#include <functional>

class QTimer;

namespace bincompare {
struct CompareWorkspace;
}

class SessionRecoveryController : public QObject {
    Q_OBJECT

public:
    struct Callbacks {
        std::function<bool()> hasSessions;
        std::function<bool()> isRestoring;
        std::function<bincompare::CompareWorkspace()> buildWorkspace;
        std::function<bool(const bincompare::CompareWorkspace&, QString*)> applyWorkspace;
        std::function<void(const QString&, const QString&, std::function<void()>)> showToast;
        std::function<void(const QString& id,
                           const QString& message,
                           const QString& primaryActionText,
                           std::function<void()> primaryAction,
                           const QString& secondaryActionText,
                           std::function<void()> secondaryAction)> showPersistentBanner;
        std::function<void(const QString& id)> dismissPersistentBanner;
        std::function<void(const QString&, int)> showStatus;
    };

    explicit SessionRecoveryController(Callbacks callbacks, QObject* parent = nullptr);

    void scheduleSnapshot();
    void flushSnapshot();
    void prepareLosslessRestart();
    void checkStartupAlertsAndRecovery();
    bool tryRestoreRecoveryWorkspace(QString* error = nullptr);
    void markCleanExit();
    QString lastCrashGuidanceText() const { return lastCrashGuidance_; }

private:
    static bool isPrimaryApp();

    Callbacks callbacks_;
    QTimer* snapshotTimer_ = nullptr;
    QString lastCrashGuidance_;
};

#endif // BFC_SESSIONRECOVERYCONTROLLER_H
