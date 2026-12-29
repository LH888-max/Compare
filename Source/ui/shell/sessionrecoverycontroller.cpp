#include "sessionrecoverycontroller.h"

#include "compareworkspace.h"
#include "crashdump.h"
#include "settingsstore.h"
#include "workflowux.h"

#include <QCoreApplication>
#include <QTimer>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

} // namespace

SessionRecoveryController::SessionRecoveryController(Callbacks callbacks, QObject* parent)
    : QObject(parent),
      callbacks_(std::move(callbacks)),
      snapshotTimer_(new QTimer(this))
{
    snapshotTimer_->setSingleShot(true);
    snapshotTimer_->setInterval(1200);
    connect(snapshotTimer_, &QTimer::timeout, this, &SessionRecoveryController::flushSnapshot);
}

bool SessionRecoveryController::isPrimaryApp()
{
    return QCoreApplication::applicationName().compare(QLatin1String("Compare"), Qt::CaseInsensitive) == 0;
}

void SessionRecoveryController::scheduleSnapshot()
{
    if (!snapshotTimer_ || !isPrimaryApp()) return;
    if (callbacks_.isRestoring && callbacks_.isRestoring()) return;
    snapshotTimer_->start();
}

void SessionRecoveryController::flushSnapshot()
{
    if (callbacks_.isRestoring && callbacks_.isRestoring()) return;
    if (!callbacks_.hasSessions || !callbacks_.hasSessions()) {
        settingsstore::clearRecoveryWorkspace();
        return;
    }
    if (!callbacks_.buildWorkspace) return;
    const bincompare::CompareWorkspace ws = callbacks_.buildWorkspace();
    QByteArray json;
    QString err;
    if (bincompare::serializeCompareWorkspace(ws, &json, &err)) {
        settingsstore::writeRecoveryWorkspaceJson(json);
    }
}

bool SessionRecoveryController::tryRestoreRecoveryWorkspace(QString* error)
{
    const QByteArray raw = settingsstore::readRecoveryWorkspaceJson();
    if (raw.isEmpty()) {
        if (error) *error = text("没有可恢复的异常退出会话快照。");
        return false;
    }
    bincompare::CompareWorkspace ws;
    if (!bincompare::deserializeCompareWorkspace(raw, &ws, error)) {
        settingsstore::clearRecoveryWorkspace();
        return false;
    }
    if (ws.entries.isEmpty()) {
        settingsstore::clearRecoveryWorkspace();
        return false;
    }
    if (!callbacks_.applyWorkspace || !callbacks_.applyWorkspace(ws, error)) {
        return false;
    }
    settingsstore::clearRecoveryWorkspace();
    if (callbacks_.showStatus) {
        callbacks_.showStatus(text("已恢复上次异常退出前的 %1 个标签页会话。").arg(ws.entries.size()), 10000);
    }
    return true;
}

void SessionRecoveryController::checkStartupAlertsAndRecovery()
{
    if (!isPrimaryApp() || !qEnvironmentVariable("BFC_DPI_HARNESS_READY_FILE").isEmpty()) {
        return;
    }
    QString roReason;
    if (settingsstore::isPortableConfigReadOnly(&roReason)) {
        if (callbacks_.showToast) {
            callbacks_.showToast(
                text("当前便携配置目录不可写，设置修改将无法保存；请移动到可写目录或取消便携标记。"),
                QString(), {});
        }
        if (callbacks_.showStatus) {
            callbacks_.showStatus(roReason, 12000);
        }
    }
    const bool prevCleanExit = settingsstore::readCleanExitFlag();
    settingsstore::writeCleanExitFlag(false);
    if (prevCleanExit) {
        return;
    }
    const QByteArray recoveryJson = settingsstore::readRecoveryWorkspaceJson();
    const QString latestDump = crashdump::latestCrashDumpPath();
    bincompare::CompareWorkspace pendingWs;
    QString parseErr;
    const bool hasRecoverableTabs = !recoveryJson.isEmpty()
        && bincompare::deserializeCompareWorkspace(recoveryJson, &pendingWs, &parseErr)
        && !pendingWs.entries.isEmpty();
    if (hasRecoverableTabs) {
        const int tabCount = pendingWs.entries.size();
        const QString msg = latestDump.isEmpty()
            ? text("检测到上次程序异常退出，可恢复退出前打开的 %1 个标签页。").arg(tabCount)
            : text("检测到上次程序异常退出（已生成崩溃诊断文件），可一键恢复退出前打开的 %1 个标签页。").arg(tabCount);
        if (callbacks_.showToast) {
            callbacks_.showToast(msg, text("恢复会话"), [this]() {
                QString err;
                if (!tryRestoreRecoveryWorkspace(&err) && !err.isEmpty() && callbacks_.showStatus) {
                    callbacks_.showStatus(text("恢复上次会话失败：") + err, 8000);
                }
            });
        }
        if (!latestDump.isEmpty() && callbacks_.showStatus) {
            callbacks_.showStatus(text("崩溃转储文件位置：%1").arg(latestDump), 12000);
        }
    } else if (!latestDump.isEmpty() && callbacks_.showToast) {
        callbacks_.showToast(
            text("检测到上次异常退出的崩溃诊断文件，可打开目录查看并用于问题反馈。"),
            text("打开转储目录"),
            [latestDump]() { workflowux::revealInExplorer(latestDump); });
    }
}

void SessionRecoveryController::markCleanExit()
{
    if (!isPrimaryApp()) return;
    if (snapshotTimer_) snapshotTimer_->stop();
    settingsstore::clearRecoveryWorkspace();
    settingsstore::writeCleanExitFlag(true);
}
