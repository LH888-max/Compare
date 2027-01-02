#include "sessionrecoverycontroller.h"

#include "appversion.h"
#include "compareworkspace.h"
#include "crashdump.h"
#include "i18n.h"
#include "settingsstore.h"
#include "workflowux.h"

#include <QApplication>
#include <QCoreApplication>
#include <QMessageBox>
#include <QPushButton>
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
        const QString roMsg = i18n::tr("便携配置目录当前不可写，新的设置修改暂时无法保存。请将程序移到可写目录，或移除程序目录下的 portable.flag。");
        const QString portableDir = settingsstore::portableDataDir();
        if (callbacks_.showPersistentBanner) {
            callbacks_.showPersistentBanner(
                QStringLiteral("portable_readonly"),
                roMsg,
                portableDir.isEmpty() ? QString() : i18n::tr("打开配置目录"),
                portableDir.isEmpty() ? std::function<void()>{} : [portableDir]() { workflowux::revealInExplorer(portableDir); },
                QString(),
                {});
        } else if (callbacks_.showToast) {
            callbacks_.showToast(roMsg, QString(), {});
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
    auto showGuidanceDialog = [guidance = lastCrashGuidance_, latestDump]() {
        QMessageBox box(QApplication::activeWindow());
        box.setIcon(QMessageBox::Information);
        box.setWindowTitle(i18n::tr("异常退出恢复与诊断指引"));
        box.setText(i18n::tr("上次程序发生异常退出，系统已自动保存诊断文件"));
        box.setInformativeText(guidance);
        QPushButton* revealBtn = nullptr;
        if (!latestDump.isEmpty()) {
            revealBtn = box.addButton(i18n::tr("打开诊断文件位置"), QMessageBox::ActionRole);
        }
        box.addButton(i18n::tr("知道了"), QMessageBox::AcceptRole);
        box.exec();
        if (revealBtn && box.clickedButton() == revealBtn) {
            workflowux::revealInExplorer(latestDump);
        }
    };

    if (hasRecoverableTabs) {
        const int tabCount = pendingWs.entries.size();
        const QString msg = latestDump.isEmpty()
            ? i18n::tr("检测到上次程序异常退出，可恢复退出前打开的 %1 个标签页。").arg(tabCount)
            : i18n::tr("检测到上次程序异常退出（已保存诊断文件 %1），可一键恢复退出前打开的 %2 个标签页。")
                  .arg(latestDumpInfo->fileName)
                  .arg(tabCount);
        auto restoreAction = [this]() {
            QString err;
            if (!tryRestoreRecoveryWorkspace(&err) && !err.isEmpty() && callbacks_.showStatus) {
                callbacks_.showStatus(i18n::tr("恢复上次会话失败：") + err, 8000);
            } else if (callbacks_.dismissPersistentBanner) {
                callbacks_.dismissPersistentBanner(QStringLiteral("crash_recovery"));
            }
        };
        if (callbacks_.showPersistentBanner) {
            callbacks_.showPersistentBanner(
                QStringLiteral("crash_recovery"),
                msg,
                i18n::tr("恢复上次会话"),
                restoreAction,
                latestDump.isEmpty() ? QString() : i18n::tr("查看恢复指引"),
                latestDump.isEmpty() ? std::function<void()>{} : showGuidanceDialog);
        } else if (callbacks_.showToast) {
            callbacks_.showToast(msg, i18n::tr("恢复会话"), restoreAction);
        }
        if (!latestDump.isEmpty() && callbacks_.showStatus) {
            callbacks_.showStatus(
                i18n::tr("崩溃诊断已保存至：%1（版本 %2 · %3）")
                    .arg(latestDump,
                         QStringLiteral(BINARY_FILE_COMPARER_VERSION),
                         QStringLiteral(BINARY_FILE_COMPARER_BUILD)),
                14000);
        }
    } else if (!latestDump.isEmpty()) {
        const QString msg = i18n::tr("检测到上次异常退出的诊断文件（%1），可查看恢复指引或打开目录用于问题排查。")
                                .arg(latestDumpInfo->fileName);
        if (callbacks_.showPersistentBanner) {
            callbacks_.showPersistentBanner(
                QStringLiteral("crash_recovery"),
                msg,
                i18n::tr("查看恢复指引"),
                showGuidanceDialog,
                i18n::tr("打开诊断目录"),
                [latestDump]() { workflowux::revealInExplorer(latestDump); });
        } else if (callbacks_.showToast) {
            callbacks_.showToast(
                msg,
                i18n::tr("打开转储目录"),
                [latestDump]() { workflowux::revealInExplorer(latestDump); });
        }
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
