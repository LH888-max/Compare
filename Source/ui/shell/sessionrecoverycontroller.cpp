#include "sessionrecoverycontroller.h"

#include "appversion.h"
#include "compareworkspace.h"
#include "crashdump.h"
#include "i18n.h"
#include "settingsstore.h"
#include "workflowux.h"

#include <QCoreApplication>
#include <QTimer>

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

void SessionRecoveryController::prepareLosslessRestart()
{
    if (snapshotTimer_) {
        snapshotTimer_->stop();
    }
    flushSnapshot();
    settingsstore::writeAutoRestoreOnce(true);
    settingsstore::writeCleanExitFlag(true);
}

bool SessionRecoveryController::tryRestoreRecoveryWorkspace(QString* error)
{
    const QByteArray raw = settingsstore::readRecoveryWorkspaceJson();
    if (raw.isEmpty()) {
        if (error) *error = i18n::tr("没有可恢复的异常退出会话快照。");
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
        callbacks_.showStatus(i18n::tr("已恢复上次异常退出前的 %1 个标签页会话。").arg(ws.entries.size()), 10000);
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
                i18n::tr("当前便携配置目录不可写，设置修改将无法保存；请移动到可写目录或取消便携标记。"),
                QString(), {});
        }
        if (callbacks_.showStatus) {
            callbacks_.showStatus(roReason, 12000);
        }
    }
    if (settingsstore::consumeAutoRestoreOnce()) {
        settingsstore::writeCleanExitFlag(false);
        QString err;
        if (tryRestoreRecoveryWorkspace(&err) && callbacks_.showStatus) {
            callbacks_.showStatus(i18n::tr("已切换界面语言并自动恢复上次打开的工作区。"), 8000);
        }
        return;
    }
    const bool prevCleanExit = settingsstore::readCleanExitFlag();
    settingsstore::writeCleanExitFlag(false);
    crashdump::pruneOldCrashDumps(10);
    const std::optional<crashdump::CrashDumpInfo> latestDumpInfo = crashdump::latestCrashDumpInfo();
    const bool hasUnpromptedDump = latestDumpInfo.has_value()
        && latestDumpInfo->fileName != settingsstore::readLastPromptedCrashDump();
    if (prevCleanExit && !hasUnpromptedDump) {
        return;
    }
    const QString latestDump = hasUnpromptedDump ? latestDumpInfo->filePath : QString();
    if (hasUnpromptedDump) {
        settingsstore::writeLastPromptedCrashDump(latestDumpInfo->fileName);
        lastCrashGuidance_ = crashdump::buildCrashRecoveryGuidance(
            *latestDumpInfo,
            QStringLiteral(BINARY_FILE_COMPARER_VERSION),
            QStringLiteral(BINARY_FILE_COMPARER_BUILD));
    }
    const QByteArray recoveryJson = settingsstore::readRecoveryWorkspaceJson();
    bincompare::CompareWorkspace pendingWs;
    QString parseErr;
    const bool hasRecoverableTabs = !recoveryJson.isEmpty()
        && bincompare::deserializeCompareWorkspace(recoveryJson, &pendingWs, &parseErr)
        && !pendingWs.entries.isEmpty();
    if (hasRecoverableTabs) {
        const int tabCount = pendingWs.entries.size();
        const QString msg = latestDump.isEmpty()
            ? i18n::tr("检测到上次程序异常退出，可恢复退出前打开的 %1 个标签页。").arg(tabCount)
            : i18n::tr("检测到上次程序异常退出（已生成崩溃诊断文件 %1），可一键恢复退出前打开的 %2 个标签页。")
                  .arg(latestDumpInfo->fileName)
                  .arg(tabCount);
        if (callbacks_.showToast) {
            callbacks_.showToast(msg, i18n::tr("恢复会话"), [this]() {
                QString err;
                if (!tryRestoreRecoveryWorkspace(&err) && !err.isEmpty() && callbacks_.showStatus) {
                    callbacks_.showStatus(i18n::tr("恢复上次会话失败：") + err, 8000);
                }
            });
        }
        if (!latestDump.isEmpty() && callbacks_.showStatus) {
            callbacks_.showStatus(
                i18n::tr("崩溃诊断已保存至：%1（版本 %2 · %3）")
                    .arg(latestDump,
                         QStringLiteral(BINARY_FILE_COMPARER_VERSION),
                         QStringLiteral(BINARY_FILE_COMPARER_BUILD)),
                14000);
        }
    } else if (!latestDump.isEmpty() && callbacks_.showToast) {
        callbacks_.showToast(
            i18n::tr("检测到上次异常退出的崩溃诊断文件（%1），可打开目录查看并用于问题反馈。")
                .arg(latestDumpInfo->fileName),
            i18n::tr("打开转储目录"),
            [latestDump]() { workflowux::revealInExplorer(latestDump); });
        if (callbacks_.showStatus) {
            callbacks_.showStatus(
                i18n::tr("崩溃诊断已保存至：%1（版本 %2 · %3）")
                    .arg(latestDump,
                         QStringLiteral(BINARY_FILE_COMPARER_VERSION),
                         QStringLiteral(BINARY_FILE_COMPARER_BUILD)),
                14000);
        }
    }
}

void SessionRecoveryController::markCleanExit()
{
    if (!isPrimaryApp()) return;
    if (snapshotTimer_) snapshotTimer_->stop();
    settingsstore::clearRecoveryWorkspace();
    settingsstore::writeCleanExitFlag(true);
}
