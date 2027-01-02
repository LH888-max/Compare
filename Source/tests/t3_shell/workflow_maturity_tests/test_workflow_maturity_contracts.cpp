#include "bfc_ui_test_support.h"
#include "appversion.h"
#include "comparesession.h"
#include "compareworkspace.h"
#include "comparewindow.h"
#include "crashdump.h"
#include "emptystateoverlay.h"
#include "iworkflowpage.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrecoverycontroller.h"
#include "sessionrulesdialog.h"
#include "settingsstore.h"
#include "shellstatus.h"
#include "workflowfactory.h"
#include "workflowux.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QShortcut>
#include <QSplitter>
#include <QtTest>

#include <memory>

namespace {

bool isCancelButton(const QAbstractButton* btn)
{
    if (!btn) return false;
    const QString name = btn->objectName().toLower();
    const QString text = btn->text().toLower();
    return name.contains(QStringLiteral("cancel"))
        || text.contains(QStringLiteral("取消"))
        || text.contains(QStringLiteral("cancel"));
}

bool hasContextMenuCapability(QWidget* page, const QString& wfId)
{
    if (wfId == QLatin1String("image")) {
        // ImageComparePage installs context-menu event filters on preview QLabels and ImageBlendCanvas.
        return page->findChild<QWidget*>(QStringLiteral("imageBlendPane")) != nullptr
            && page->findChild<QLabel*>(QStringLiteral("imageLeftPreview")) != nullptr;
    }
    if (wfId == QLatin1String("binary")) {
        return page->findChild<QWidget*>(QStringLiteral("leftHexView")) != nullptr
            && page->findChild<QWidget*>(QStringLiteral("rightHexView")) != nullptr;
    }
    for (QAbstractItemView* view : page->findChildren<QAbstractItemView*>()) {
        if (view->contextMenuPolicy() == Qt::CustomContextMenu) {
            return true;
        }
    }
    for (QPlainTextEdit* edit : page->findChildren<QPlainTextEdit*>()) {
        if (edit->contextMenuPolicy() == Qt::CustomContextMenu) {
            return true;
        }
    }
    return false;
}

} // namespace

class WorkflowMaturityContractsTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void allRegisteredWorkflowsMeetMaturityContracts();
    void quickFilterCtrlFAndEscReturnFocus();
    void frozenHistoricalSessionsValidateAndRestore();
    void crashDumpRecoveryGuidanceAndOnceOnlyPrompt();
};

void WorkflowMaturityContractsTests::initTestCase()
{
    // Register every workflow descriptor via CompareWindow (same single source of truth as production).
    CompareWindow bootstrap;
    Q_UNUSED(bootstrap);
    const QStringList ids = workflowfactory::registeredWorkflowIds();
    QVERIFY2(ids.size() >= 11,
             qPrintable(QStringLiteral("Expected >= 11 registered workflows, got %1").arg(ids.size())));
}

void WorkflowMaturityContractsTests::allRegisteredWorkflowsMeetMaturityContracts()
{
    const QStringList ids = workflowfactory::registeredWorkflowIds();
    QVERIFY(ids.size() >= 11);

    for (const QString& wfId : ids) {
        const QByteArray ctx = QStringLiteral("[workflow=%1] ").arg(wfId).toUtf8();
        workflowux::AppMenus menus;
        workflowfactory::HostBridge bridge;
        std::unique_ptr<QWidget> page(
            workflowfactory::createWorkflowPage(wfId, QString(), QString(), nullptr, menus, bridge));
        QVERIFY2(page != nullptr, (ctx + "createWorkflowPage returned null").constData());
        page->resize(1120, 740);
        page->show();
        QCoreApplication::processEvents();

        // 1. Unified CompareShellHeader (#sessionHeader / #sessionCommandRow / #sessionPathBar), zero legacy pathFrame
        auto* shellHeader = dynamic_cast<workflowux::CompareShellHeader*>(
            page->findChild<QWidget*>(QStringLiteral("sessionHeader")));
        auto* commandRow = page->findChild<QWidget*>(QStringLiteral("sessionCommandRow"));
        auto* pathBar = page->findChild<QWidget*>(QStringLiteral("sessionPathBar"));
        QVERIFY2(shellHeader != nullptr, (ctx + "missing CompareShellHeader (#sessionHeader)").constData());
        QVERIFY2(commandRow != nullptr, (ctx + "missing #sessionCommandRow").constData());
        QVERIFY2(pathBar != nullptr, (ctx + "missing #sessionPathBar").constData());
        QVERIFY2(page->findChild<QWidget*>(QStringLiteral("pathFrame")) == nullptr,
                 (ctx + "forbidden legacy hand-written #pathFrame found").constData());

        // 2. Unified ShellStatus: 14px bottom-right progress bar + auto show/hide on setRange(0, 0)
        workflowux::ShellStatus* status = nullptr;
        for (QWidget* w : page->findChildren<QWidget*>()) {
            if (auto* candidate = dynamic_cast<workflowux::ShellStatus*>(w)) {
                status = candidate;
                break;
            }
        }
        QVERIFY2(status != nullptr, (ctx + "missing workflowux::ShellStatus").constData());
        QProgressBar* bar = status->progressBar();
        QVERIFY2(bar != nullptr, (ctx + "ShellStatus::progressBar() is null").constData());
        QVERIFY2(!bar->isVisible(), (ctx + "progress bar should be hidden when idle").constData());
        QVERIFY2(bar->minimumHeight() <= 14 && bar->maximumHeight() <= 16,
                 qPrintable(QStringLiteral("%1progress bar height must be 14px (min=%2 max=%3)")
                                .arg(QString::fromUtf8(ctx))
                                .arg(bar->minimumHeight())
                                .arg(bar->maximumHeight())));

        bar->setRange(0, 0);
        status->messageLabel()->setText(QStringLiteral("Running indeterminate test..."));
        QTRY_VERIFY_WITH_TIMEOUT(bar->isVisible(), 1000);
        QVERIFY2(bar->height() <= 16,
                 qPrintable(QStringLiteral("%1visible progress bar height=%2 > 16")
                                .arg(QString::fromUtf8(ctx))
                                .arg(bar->height())));
        QVERIFY2(bar->geometry().left() >= status->messageLabel()->geometry().right() - 4,
                 (ctx + "progress bar should be positioned to the right of status message").constData());

        bar->setRange(0, 1000);
        bar->setValue(0);
        status->messageLabel()->setText(QStringLiteral("Idle"));
        QTRY_VERIFY_WITH_TIMEOUT(!bar->isVisible(), 1500);

        status->setProgressIndeterminate(true);
        QVERIFY2(bar->isVisible(), (ctx + "setProgressIndeterminate(true) must show bar immediately").constData());
        status->setProgressIndeterminate(false);
        QTRY_VERIFY_WITH_TIMEOUT(!bar->isVisible(), 1500);

        // 3. Cancel button in top command row (never inside ShellStatus)
        const QList<QAbstractButton*> statusButtons = status->findChildren<QAbstractButton*>();
        for (const QAbstractButton* sb : statusButtons) {
            QVERIFY2(!isCancelButton(sb),
                     (ctx + "cancel button must live in top command bar, not ShellStatus").constData());
        }
        bool foundToolbarCancel = false;
        for (const QAbstractButton* cb : commandRow->findChildren<QAbstractButton*>()) {
            if (isCancelButton(cb)) {
                foundToolbarCancel = true;
                QVERIFY2(!cb->isEnabled(), (ctx + "cancel button should start disabled when idle").constData());
                break;
            }
        }
        QVERIFY2(foundToolbarCancel, (ctx + "missing cancel button in top #sessionCommandRow").constData());

        // 4. EmptyStateOverlay present and visible in initial empty state
        const QList<EmptyStateOverlay*> overlays = page->findChildren<EmptyStateOverlay*>();
        QVERIFY2(!overlays.isEmpty(), (ctx + "missing EmptyStateOverlay").constData());
        bool anyOverlayVisible = false;
        for (const EmptyStateOverlay* ov : overlays) {
            if (ov->isVisible()) {
                anyOverlayVisible = true;
                break;
            }
        }
        QVERIFY2(anyOverlayVisible, (ctx + "no EmptyStateOverlay is visible in initial empty state").constData());

        // 5. Layout persistence wired (persistSplitter or persistHeaderWidths)
        bool hasPersistedLayout = false;
        for (const QSplitter* sp : page->findChildren<QSplitter*>()) {
            if (sp->property("bfcSplitterPersisted").toBool()) {
                hasPersistedLayout = true;
                break;
            }
        }
        if (!hasPersistedLayout) {
            for (const QHeaderView* hdr : page->findChildren<QHeaderView*>()) {
                if (hdr->property("bfcHeaderPersisted").toBool()) {
                    hasPersistedLayout = true;
                    break;
                }
            }
        }
        QVERIFY2(hasPersistedLayout,
                 (ctx + "missing workflowux::persistSplitter() or persistHeaderWidths()").constData());

        // 6. Standard shortcuts (recompare + cancelTask), zero WindowShortcut leakage, linked font zoom
        bool hasRecompare = false;
        bool hasCancelTask = false;
        for (const QShortcut* sc : page->findChildren<QShortcut*>()) {
            QVERIFY2(sc->context() == Qt::WidgetWithChildrenShortcut,
                     qPrintable(QStringLiteral("%1QShortcut '%2' leaked WindowShortcut scope")
                                    .arg(QString::fromUtf8(ctx), sc->key().toString())));
            const QString id = sc->property("customShortcutId").toString();
            if (id == QLatin1String("recompare")) hasRecompare = true;
            if (id == QLatin1String("cancelTask")) hasCancelTask = true;
        }
        QVERIFY2(hasRecompare, (ctx + "missing installStandardShortcuts() recompare binding").constData());
        QVERIFY2(hasCancelTask, (ctx + "missing installStandardShortcuts() cancelTask binding").constData());

        if (wfId != QLatin1String("image")) {
            bool hasZoomTarget = false;
            for (const QWidget* w : page->findChildren<QWidget*>()) {
                if (w->property("bfcZoomTarget").toBool()) {
                    hasZoomTarget = true;
                    break;
                }
            }
            QVERIFY2(hasZoomTarget, (ctx + "missing workflowux::installLinkedFontZoom()").constData());
        }

        // 7. Unified SegmentedGroup and SessionRulesDialog
        QVERIFY2(!page->findChildren<SegmentedGroup*>().isEmpty(),
                 (ctx + "missing SegmentedGroup in command bar").constData());
        const QList<SessionRulesDialog*> rulesDialogs = page->findChildren<SessionRulesDialog*>();
        QVERIFY2(!rulesDialogs.isEmpty(), (ctx + "missing SessionRulesDialog").constData());
        for (const SessionRulesDialog* rd : rulesDialogs) {
            QVERIFY2(!rd->isVisible(), (ctx + "SessionRulesDialog should start closed").constData());
        }

        // 8. Context menu capability on main view
        QVERIFY2(hasContextMenuCapability(page.get(), wfId),
                 (ctx + "missing context menu capability on main view").constData());
    }
}

void WorkflowMaturityContractsTests::quickFilterCtrlFAndEscReturnFocus()
{
    struct QuickFilterCase {
        QString wfId;
        QString editName;
    };
    const QList<QuickFilterCase> cases = {
        {workflowid::id(workflowid::kArchive), QStringLiteral("archiveQuickFilter")},
        {workflowid::id(workflowid::kExecutable), QStringLiteral("executableQuickFilter")},
        {workflowid::id(workflowid::kMedia), QStringLiteral("mediaQuickFilter")},
        {workflowid::id(workflowid::kRegistry), QStringLiteral("registryQuickFilter")},
        {workflowid::id(workflowid::kFolderMerge), QStringLiteral("folderMergeFilterEdit")},
    };

    for (const auto& c : cases) {
        const QByteArray ctx = QStringLiteral("[quickFilter=%1] ").arg(c.wfId).toUtf8();
        workflowux::AppMenus menus;
        workflowfactory::HostBridge bridge;
        std::unique_ptr<QWidget> page(
            workflowfactory::createWorkflowPage(c.wfId, QString(), QString(), nullptr, menus, bridge));
        QVERIFY2(page != nullptr, (ctx + "page creation failed").constData());
        page->resize(1120, 740);
        page->show();
        QApplication::setActiveWindow(page.get());
        QCoreApplication::processEvents();

        auto* filterEdit = page->findChild<QLineEdit*>(c.editName);
        QVERIFY2(filterEdit != nullptr, (ctx + "missing quick filter QLineEdit").constData());

        QShortcut* findSc = nullptr;
        QShortcut* escSc = nullptr;
        for (QShortcut* sc : page->findChildren<QShortcut*>()) {
            if (sc->property("customShortcutId").toString() == QLatin1String("cancelTask")) {
                escSc = sc;
            }
            if (sc->key() == QKeySequence::Find
                || sc->property("customShortcutId").toString() == QLatin1String("find")) {
                findSc = sc;
            }
        }
        QVERIFY2(findSc != nullptr, (ctx + "missing Ctrl+F QShortcut").constData());
        QVERIFY2(escSc != nullptr, (ctx + "missing Esc cancelTask QShortcut").constData());

        emit findSc->activated();
        QCoreApplication::processEvents();
        QVERIFY2(filterEdit->hasFocus(), (ctx + "Ctrl+F did not focus quick filter edit").constData());

        filterEdit->setText(QStringLiteral("probe_filter_text"));
        emit escSc->activated();
        QCoreApplication::processEvents();
        QVERIFY2(filterEdit->text().isEmpty(), (ctx + "Esc did not clear quick filter text").constData());
        QVERIFY2(!filterEdit->hasFocus(), (ctx + "Esc did not return focus to main viewport").constData());
    }
}

void WorkflowMaturityContractsTests::frozenHistoricalSessionsValidateAndRestore()
{
    const QDir fixDir(QString::fromUtf8(BFC_MIGRATION_FIXTURES_DIR));
    const QStringList sessionFiles = {
        QStringLiteral("v8_0_1_folder.bfcsession"),
        QStringLiteral("v8_0_1_binary.bfcsession"),
        QStringLiteral("v9_0_0_text.bfcsession"),
        QStringLiteral("v9_0_0_table.bfcsession"),
    };
    for (const QString& fileName : sessionFiles) {
        bincompare::WorkflowSession sess;
        QString err;
        QVERIFY2(bincompare::loadWorkflowSession(fixDir.filePath(fileName), &sess, &err),
                 qPrintable(fileName + QStringLiteral(": ") + err));
        QVERIFY2(workflowfactory::validateWorkflowState(sess.workflowId, sess.state, &err),
                 qPrintable(fileName + QStringLiteral(" schema rejected: ") + err));
        workflowux::AppMenus menus;
        workflowfactory::HostBridge bridge;
        std::unique_ptr<QWidget> page(
            workflowfactory::createWorkflowPage(sess.workflowId, QString(), QString(), nullptr, menus, bridge));
        QVERIFY(page != nullptr);
        auto* wf = dynamic_cast<IWorkflowPage*>(page.get());
        QVERIFY(wf != nullptr);
        QVERIFY2(wf->restoreWorkflowSessionState(sess.state, &err),
                 qPrintable(fileName + QStringLiteral(" restore failed: ") + err));
    }

    bincompare::CompareWorkspace ws;
    QString wsErr;
    QVERIFY2(bincompare::loadCompareWorkspace(
                 fixDir.filePath(QStringLiteral("v9_1_0_workspace.bfcworkspace")), &ws, &wsErr),
             qPrintable(wsErr));
    for (const bincompare::WorkspaceEntry& entry : ws.entries) {
        QVERIFY2(workflowfactory::validateWorkflowState(entry.workflowId, entry.state, &wsErr),
                 qPrintable(entry.sessionId + QStringLiteral(" workspace entry rejected: ") + wsErr));
    }
}

void WorkflowMaturityContractsTests::crashDumpRecoveryGuidanceAndOnceOnlyPrompt()
{
    const QString prevAppName = QCoreApplication::applicationName();
    QCoreApplication::setApplicationName(QStringLiteral("Compare"));
    const QString dumpDir = crashdump::dumpDirectory();
    QVERIFY(QDir().mkpath(dumpDir));
    const QString probeDump = QDir(dumpDir).filePath(QStringLiteral("Compare_e2e_probe_9999.dmp"));
    {
        QFile f(probeDump);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(f.write("MDMP_PROBE_PAYLOAD_1234567890"), static_cast<qint64>(29));
    }
    struct CleanupGuard {
        QString appName;
        QString dumpFile;
        ~CleanupGuard() {
            QFile::remove(dumpFile);
            settingsstore::writeLastPromptedCrashDump(QString());
            settingsstore::writeCleanExitFlag(true);
            QCoreApplication::setApplicationName(appName);
        }
    } cleanup{prevAppName, probeDump};

    settingsstore::clearRecoveryWorkspace();
    settingsstore::writeLastPromptedCrashDump(QString());
    settingsstore::writeCleanExitFlag(false);

    int toastCount = 0;
    QString lastToastMsg;
    QString lastToastAction;
    QString lastStatusMsg;
    SessionRecoveryController::Callbacks cbs;
    cbs.showToast = [&](const QString& msg, const QString& actionLabel, std::function<void()>) {
        ++toastCount;
        lastToastMsg = msg;
        lastToastAction = actionLabel;
    };
    cbs.showStatus = [&](const QString& msg, int) {
        lastStatusMsg = msg;
    };

    SessionRecoveryController ctrl(cbs);
    ctrl.checkStartupAlertsAndRecovery();

    QCOMPARE(toastCount, 1);
    QVERIFY(lastToastMsg.contains(QStringLiteral("Compare_e2e_probe_9999.dmp")));
    QVERIFY(!lastToastAction.isEmpty());
    QVERIFY(lastStatusMsg.contains(QStringLiteral(BINARY_FILE_COMPARER_VERSION)));
    QVERIFY(ctrl.lastCrashGuidanceText().contains(QStringLiteral("Compare_e2e_probe_9999.dmp")));
    QVERIFY(ctrl.lastCrashGuidanceText().contains(QStringLiteral(BINARY_FILE_COMPARER_BUILD)));
    QCOMPARE(settingsstore::readLastPromptedCrashDump(), QStringLiteral("Compare_e2e_probe_9999.dmp"));

    // Second startup after clean exit must not re-nag on the already-acknowledged crash dump
    settingsstore::writeCleanExitFlag(true);
    ctrl.checkStartupAlertsAndRecovery();
    QCOMPARE(toastCount, 1);
}

int main(int argc, char** argv)
{
    bfctest::BfcUiTestApp uiApp(argc, argv);
    if (!uiApp.isValid()) {
        return 1;
    }
    WorkflowMaturityContractsTests tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_workflow_maturity_contracts.moc"
