#include "bfc_ui_test_support.h"
#include "apptheme.h"
#include "appversion.h"
#include "comparesession.h"
#include "compareworkspace.h"
#include "comparewindow.h"
#include "crashdump.h"
#include "emptystateoverlay.h"
#include "iworkflowpage.h"
#include "pairedresultview.h"
#include "persistentalertstack.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrecoverycontroller.h"
#include "sessionrulesdialog.h"
#include "settingsdialog.h"
#include "settingsintegrationpage.h"
#include "settingsstore.h"
#include "shellstatus.h"
#include "toastwidget.h"
#include "toggleswitch.h"
#include "workflowfactory.h"
#include "workflowux.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QShortcut>
#include <QSlider>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTableView>
#include <QTableWidget>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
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
    void crashDumpRecoveryGuidanceAndOnceOnlyPrompt();
    void batch0UxKitPrimitivesAndMruContracts();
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
        QAction hostSessionAction(QStringLiteral("HostSession"));
        workflowux::AppMenus menus;
        menus.session.append(&hostSessionAction);
        workflowfactory::HostBridge bridge;
        std::unique_ptr<QWidget> page(
            workflowfactory::createWorkflowPage(wfId, QString(), QString(), nullptr, menus, bridge));
        QVERIFY2(page != nullptr, (ctx + "createWorkflowPage returned null").constData());
        page->resize(1280, 800);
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

        // 3. Cancel button in top command row (never inside ShellStatus), hidden when idle (Reload<->Cancel dynamic slot)
        QVERIFY2(!status->messageLabel()->wordWrap(),
                 (ctx + "ShellStatus message label must not set wordWrap(true)").constData());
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
                QVERIFY2(!cb->isVisible(), (ctx + "cancel button should start hidden when idle (dynamic Reload<->Cancel slot)").constData());
                break;
            }
        }
        QVERIFY2(foundToolbarCancel, (ctx + "missing cancel button in top #sessionCommandRow").constData());

        // 3b. BC5 Viewport area budget: main #sessionContent must occupy >= 72% of page area at 1280x800
        if (QWidget* contentArea = page->findChild<QWidget*>(QStringLiteral("sessionContent"))) {
            const double pageArea = static_cast<double>(page->width()) * static_cast<double>(page->height());
            const double contentAreaPx = static_cast<double>(contentArea->width()) * static_cast<double>(contentArea->height());
            const double ratio = pageArea > 0.0 ? (contentAreaPx / pageArea) : 0.0;
            QVERIFY2(ratio >= 0.72,
                     qPrintable(QStringLiteral("%1main #sessionContent area ratio=%2 < 0.72 at 1280x800")
                                    .arg(QString::fromUtf8(ctx))
                                    .arg(ratio, 0, 'f', 3)));
        }

        // 3c. Responsive search guard on Table workflow at 1280x800 and split 640x800
        if (wfId == QLatin1String("table")) {
            auto* tableSearch = page->findChild<QLineEdit*>(QStringLiteral("tableSearchEdit"));
            auto* tableViewSeg = page->findChild<QWidget*>(QStringLiteral("tableViewSegment"));
            auto* tableCount = page->findChild<QLabel*>(QStringLiteral("tableFilterCount"));
            QVERIFY2(tableSearch && tableSearch->isVisible(),
                     (ctx + "tableSearchEdit must remain visible at 1280x800").constData());
            QVERIFY2(tableViewSeg && tableViewSeg->isVisible(),
                     (ctx + "tableViewSegment must remain visible at 1280x800").constData());
            QVERIFY2(tableCount && tableCount->isVisible(),
                     (ctx + "tableFilterCount must remain visible at 1280x800").constData());
            page->resize(640, 800);
            QCoreApplication::processEvents();
            QVERIFY2(tableSearch->isVisible(),
                     (ctx + "tableSearchEdit must remain visible in 640x800 split screen so Ctrl+F never focuses hidden input").constData());
            page->resize(1280, 800);
            QCoreApplication::processEvents();
        }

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

        // 7. Unified SegmentedGroup and SessionRulesDialog (Batch 2 UX Guard #4: every dialog must bind applyHandler)
        QVERIFY2(!page->findChildren<SegmentedGroup*>().isEmpty(),
                 (ctx + "missing SegmentedGroup in command bar").constData());
        const QList<SessionRulesDialog*> rulesDialogs = page->findChildren<SessionRulesDialog*>();
        QVERIFY2(!rulesDialogs.isEmpty(), (ctx + "missing SessionRulesDialog").constData());
        for (SessionRulesDialog* rd : rulesDialogs) {
            QVERIFY2(!rd->isVisible(), (ctx + "SessionRulesDialog should start closed").constData());
            QVERIFY2(rd->hasApplyHandler(),
                     (ctx + "SessionRulesDialog must bind setApplyHandler() for transactional commit").constData());
            // Verify transactional edit & silent rollback on reject
            if (auto* firstCheck = rd->findChild<QCheckBox*>()) {
                const bool orig = firstCheck->isChecked();
                rd->openRules();
                QVERIFY2(rd->isEditing(), (ctx + "SessionRulesDialog should report isEditing() while open").constData());
                firstCheck->setChecked(!orig);
                QCoreApplication::processEvents();
                rd->reject();
                QVERIFY2(!rd->isEditing(), (ctx + "SessionRulesDialog should clear isEditing() after reject").constData());
                QVERIFY2(firstCheck->isChecked() == orig,
                         (ctx + "SessionRulesDialog reject() must roll back modified checkbox").constData());
            }
        }

        // 7b. Batch 2 workflow-specific guards: archive tree bar / view menu / encrypted banner, PE & Media real rules
        if (wfId == QLatin1String("archive")) {
            auto* treeBar = page->findChild<QWidget*>(QStringLiteral("archiveTreeActionBar"));
            auto* encBanner = page->findChild<QWidget*>(QStringLiteral("archiveEncryptedBanner"));
            QVERIFY2(treeBar && treeBar->isVisible(),
                     (ctx + "archiveTreeActionBar must be visible initially when tree mode is enabled").constData());
            QVERIFY2(encBanner && !encBanner->isVisible(),
                     (ctx + "archiveEncryptedBanner should start hidden until encrypted archive is detected").constData());
            QMenu* archViewMenu = page->findChild<QMenu*>(QStringLiteral("viewMenu"));
            QVERIFY2(archViewMenu && archViewMenu->actions().size() >= 5,
                     (ctx + "ArchiveComparePage must expose complete View menu").constData());
        } else if (wfId == QLatin1String("executable")) {
            QVERIFY2(page->findChild<QCheckBox*>(QStringLiteral("executableIgnoreTimestamp")) != nullptr,
                     (ctx + "ExecutableComparePage rules must include ignore TimeDateStamp option").constData());
            QVERIFY2(page->findChild<QCheckBox*>(QStringLiteral("executableIgnoreChecksum")) != nullptr,
                     (ctx + "ExecutableComparePage rules must include ignore CheckSum option").constData());
        } else if (wfId == QLatin1String("media")) {
            QVERIFY2(page->findChild<QCheckBox*>(QStringLiteral("mediaIgnoreCase")) != nullptr,
                     (ctx + "MediaComparePage rules must include ignore case option").constData());
            QVERIFY2(page->findChild<QCheckBox*>(QStringLiteral("mediaIgnoreTrimWhitespace")) != nullptr,
                     (ctx + "MediaComparePage rules must include ignore trim whitespace option").constData());
        }

        // 8. Context menu capability on main view
        QVERIFY2(hasContextMenuCapability(page.get(), wfId),
                 (ctx + "missing context menu capability on main view").constData());

        // 9. UX Guard #3 & BC5 OptionalPanel guard:
        //    Every single one of the 11 workflow pages must expose a non-empty View menu (#viewMenu),
        //    and any registered optional panel must default hidden & appear in View menu.
        const QList<QWidget*> optPanels = page->findChildren<QWidget*>();
        QMenu* viewMenu = page->findChild<QMenu*>(QStringLiteral("viewMenu"));
        QVERIFY2(viewMenu != nullptr && !viewMenu->actions().isEmpty(),
                 (ctx + "every workflow page must expose a non-empty View menu (#viewMenu)").constData());
        for (const QWidget* panel : optPanels) {
            if (!panel->property("bfcOptionalPanel").toBool()) continue;
            const bool defVis = panel->property("bfcOptionalPanelDefaultVisible").toBool();
            QVERIFY2(!defVis, (ctx + "OptionalPanel must default hidden for BC5 restraint").constData());
            QVERIFY2(!panel->isVisible(),
                     (ctx + "OptionalPanel should start hidden on clean default profile").constData());
            bool foundToggle = false;
            const QString wantTitle = panel->property("bfcOptionalPanelTitle").toString();
            for (const QAction* act : viewMenu->actions()) {
                if (act && act->isCheckable()
                    && (act->property("bfcOptionalPanelAction").toBool()
                        || act->text() == wantTitle)) {
                    foundToggle = true;
                    break;
                }
            }
            QVERIFY2(foundToggle,
                     (ctx + "OptionalPanel toggle action missing from viewMenu").constData());
        }

        // 9b. Batch 3 tree-view, restrained-column & zero ghost pill contracts
        if (wfId == QLatin1String("folder")) {
            auto* filterBadge = page->findChild<QToolButton*>(QStringLiteral("folderActiveFilterBadge"));
            QVERIFY2(filterBadge != nullptr, (ctx + "missing folderActiveFilterBadge").constData());
            QVERIFY2(filterBadge->isHidden() && filterBadge->property("bfcCommandHidden").toBool(),
                     (ctx + "folderActiveFilterBadge must stay hidden on default filter").constData());
        } else if (wfId == QLatin1String("folder_merge")) {
            auto* mergeTable = page->findChild<QTableView*>(QStringLiteral("folderMergeResults"));
            QVERIFY2(mergeTable != nullptr, (ctx + "missing folderMergeResults table").constData());
            for (int c = 3; c <= 8; ++c) {
                QVERIFY2(mergeTable->isColumnHidden(c),
                         qPrintable(QStringLiteral("%1folderMergeResults detail column %2 must be hidden by default")
                                        .arg(QString::fromUtf8(ctx)).arg(c)));
            }
        } else if (wfId == QLatin1String("registry")) {
            auto* regTree = page->findChild<QTreeView*>(QStringLiteral("registryTreeView"));
            QVERIFY2(regTree != nullptr && !regTree->isHidden(),
                     (ctx + "RegistryComparePage must default to hierarchical QTreeView#registryTreeView").constData());
        }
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

    // Verify PersistentAlertStack keeps distinct alerts non-overlapping and ToastWidget wraps long text
    QWidget host;
    host.resize(640, 480);
    PersistentAlertStack stack(&host);
    stack.showBanner(QStringLiteral("portable_readonly"), QStringLiteral("Portable directory is read-only."));
    stack.showBanner(QStringLiteral("crash_recovery"), QStringLiteral("Previous session can be restored."));
    QCOMPARE(stack.bannerCount(), 2);
    QVERIFY(stack.hasBanner(QStringLiteral("portable_readonly")));
    QVERIFY(stack.hasBanner(QStringLiteral("crash_recovery")));
    stack.dismissBanner(QStringLiteral("portable_readonly"));
    QCOMPARE(stack.bannerCount(), 1);
    QVERIFY(stack.hasBanner(QStringLiteral("crash_recovery")));

    ToastWidget toast(&host);
    auto* toastLbl = toast.findChild<QLabel*>(QStringLiteral("compareToastMessage"));
    QVERIFY(toastLbl != nullptr && toastLbl->wordWrap());
}

void WorkflowMaturityContractsTests::batch0UxKitPrimitivesAndMruContracts()
{
    QWidget host;
    host.resize(640, 480);
    host.show();
    QCoreApplication::processEvents();

    // 1. OptionalPanel protocol: default hidden, bidirectional toggle + close + persistence + unified onChanged
    auto* panel = new QWidget(&host);
    panel->setObjectName(QStringLiteral("testOptPanel"));
    auto* toggleBtn = new QToolButton(&host);
    auto* closeBtn = new QToolButton(&host);
    const QString optKey = QStringLiteral("tests/batch0/optPanelVisible");
    settingsstore::removeCachedKey(optKey, false);
    int optChangedCalls = 0;
    bool lastOptVis = false;
    int optActionToggledCalls = 0;
    QAction* optAct = workflowux::registerOptionalPanel(
        &host, panel, QStringLiteral("测试检视面板"), optKey, false, toggleBtn, closeBtn,
        [&](bool vis) { ++optChangedCalls; lastOptVis = vis; });
    QVERIFY(optAct != nullptr);
    QObject::connect(optAct, &QAction::toggled, &host, [&](bool vis) {
        ++optActionToggledCalls;
        QCOMPARE(panel->isVisible(), vis);
    });
    QVERIFY(optAct->isCheckable());
    QVERIFY(!optAct->isChecked());
    QVERIFY(!panel->isVisible());
    QVERIFY(!toggleBtn->isChecked());
    optAct->setChecked(true);
    QVERIFY(panel->isVisible());
    QVERIFY(toggleBtn->isChecked());
    QCOMPARE(optChangedCalls, 1);
    QCOMPARE(optActionToggledCalls, 1);
    QVERIFY(lastOptVis);
    QVERIFY(settingsstore::readCachedValue(optKey, false).toBool());
    closeBtn->click();
    QVERIFY(!panel->isVisible());
    QVERIFY(!optAct->isChecked());
    QVERIFY(!toggleBtn->isChecked());
    QCOMPARE(optChangedCalls, 2);
    QCOMPARE(optActionToggledCalls, 2);
    QVERIFY(!lastOptVis);
    toggleBtn->setChecked(true);
    QVERIFY(panel->isVisible());
    QVERIFY(optAct->isChecked());
    QCOMPARE(optChangedCalls, 3);
    QCOMPARE(optActionToggledCalls, 3);
    QVERIFY(lastOptVis);
    settingsstore::removeCachedKey(optKey, false);

    // 2. Transactional SessionRulesDialog: Apply button, scope label, QRadioButton/QSlider rollback with 0 signals
    SessionRulesDialog dlg(QStringLiteral("事务规则测试"), &host);
    auto* tab = new QWidget(&dlg);
    auto* rb1 = new QRadioButton(QStringLiteral("A"), tab);
    auto* rb2 = new QRadioButton(QStringLiteral("B"), tab);
    rb1->setChecked(true);
    auto* slider = new QSlider(Qt::Horizontal, tab);
    slider->setRange(0, 100);
    slider->setValue(25);
    auto* tabLay = new QVBoxLayout(tab);
    tabLay->addWidget(rb1);
    tabLay->addWidget(rb2);
    tabLay->addWidget(slider);
    dlg.addTab(QStringLiteral("常规"), tab);
    QVERIFY(dlg.findChild<QLabel*>(QStringLiteral("sessionRulesApplyScopeLabel")) != nullptr);
    auto* applyBtn = dlg.findChild<QPushButton*>(QStringLiteral("sessionRulesApplyButton"));
    QVERIFY(applyBtn != nullptr);
    QVERIFY(!dlg.hasApplyHandler());

    int applyCalls = 0;
    dlg.setApplyHandler([&applyCalls]() { ++applyCalls; });
    QVERIFY(dlg.hasApplyHandler());

    dlg.openRules();
    QVERIFY(dlg.isEditing());
    slider->setValue(60);
    applyBtn->click();
    QCOMPARE(applyCalls, 1);
    QVERIFY(dlg.isVisible());
    QVERIFY(dlg.isEditing());

    int sliderSignalsOnReject = 0;
    QObject::connect(slider, &QSlider::valueChanged, &host, [&sliderSignalsOnReject](int) {
        ++sliderSignalsOnReject;
    });
    rb2->setChecked(true);
    slider->setValue(90);
    sliderSignalsOnReject = 0;
    dlg.reject();
    QVERIFY(!dlg.isEditing());
    QCOMPARE(slider->value(), 60); // rolled back to last Applied value, not 25
    QVERIFY(rb1->isChecked());
    QCOMPARE(sliderSignalsOnReject, 0); // silent rollback via QSignalBlocker

    // 3. ResponsiveCommandBar: auxiliary SegmentedGroup overflow fallback & dynamic Reload<->Cancel slot
    ResponsiveCommandBar bar(QStringLiteral("testRespBar"), &host);
    bar.resize(160, 32);
    bar.show();
    auto* reloadBtn = new QToolButton(&bar);
    reloadBtn->setText(QStringLiteral("重新比较"));
    auto* cancelBtn = new QPushButton(QStringLiteral("取消"), &bar);
    bar.addButton(reloadBtn, ResponsiveCommandBar::Essential);
    bar.addButton(cancelBtn, ResponsiveCommandBar::Essential);
    auto* seg = new SegmentedGroup(&bar);
    auto* segA = new QToolButton(seg);
    segA->setText(QStringLiteral("网格"));
    segA->setCheckable(true);
    auto* segB = new QToolButton(seg);
    segB->setText(QStringLiteral("摘要"));
    segB->setCheckable(true);
    seg->setButtons({segA, segB});
    bar.addAuxiliaryWidget(seg, ResponsiveCommandBar::WideOnly);
    workflowux::bindReloadCancelSlot(reloadBtn, cancelBtn, false);
    QCoreApplication::processEvents();
    QVERIFY(!cancelBtn->isVisible());
    QVERIFY(reloadBtn->isVisible());
    QVERIFY(seg->isHidden());
    // Folded SegmentedGroup must appear in overflow menu, while idle hidden Cancel must NOT
    QMetaObject::invokeMethod(bar.overflowMenu(), "aboutToShow");
    bool sawGridInOverflow = false;
    bool sawCancelInOverflow = false;
    for (QAction* act : bar.overflowMenu()->actions()) {
        if (act->isVisible() && act->text() == QStringLiteral("网格")) sawGridInOverflow = true;
        if (act->isVisible() && act->text() == QStringLiteral("取消")) sawCancelInOverflow = true;
    }
    QVERIFY(sawGridInOverflow);
    QVERIFY(!sawCancelInOverflow);
    workflowux::bindReloadCancelSlot(reloadBtn, cancelBtn, true, 0);
    QVERIFY(cancelBtn->isVisible() && cancelBtn->isEnabled());
    QVERIFY(!reloadBtn->isVisible());
    // Also verify 150ms anti-flicker delay keeps Reload visible at t=0ms and flips after delay
    workflowux::bindReloadCancelSlot(reloadBtn, cancelBtn, false);
    QVERIFY(!cancelBtn->isVisible() && reloadBtn->isVisible());
    workflowux::bindReloadCancelSlot(reloadBtn, cancelBtn, true, 40);
    QVERIFY(!cancelBtn->isVisible() && cancelBtn->isEnabled() && reloadBtn->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(cancelBtn->isVisible() && !reloadBtn->isVisible(), 500);
    workflowux::bindReloadCancelSlot(reloadBtn, cancelBtn, false);
    QVERIFY(!cancelBtn->isVisible() && reloadBtn->isVisible());

    // 4. settingsstore 15-entry autoSession MRU ring & deduplication
    settingsstore::removeCachedKey(QStringLiteral("home/autoSession"), false);
    for (int i = 0; i < 18; ++i) {
        settingsstore::AutoSessionRecord rec;
        rec.workflowId = QStringLiteral("text");
        rec.title = QStringLiteral("Session %1").arg(i);
        rec.state.insert(QStringLiteral("leftPath"), QStringLiteral("C:/a_%1.txt").arg(i));
        rec.state.insert(QStringLiteral("rightPath"), QStringLiteral("C:/b_%1.txt").arg(i));
        settingsstore::writeAutoSessionRecord(rec);
    }
    const QList<settingsstore::AutoSessionRecord> mru = settingsstore::readAutoSessionHistory();
    QCOMPARE(mru.size(), settingsstore::kMaxAutoSessionHistory);
    QCOMPARE(mru.first().title, QStringLiteral("Session 17"));
    // Re-writing an earlier entry promotes it to front without duplicating
    settingsstore::AutoSessionRecord promoted = mru.last();
    settingsstore::writeAutoSessionRecord(promoted);
    const QList<settingsstore::AutoSessionRecord> afterPromote = settingsstore::readAutoSessionHistory();
    QCOMPARE(afterPromote.size(), settingsstore::kMaxAutoSessionHistory);
    QCOMPARE(afterPromote.first().title, promoted.title);
    settingsstore::removeCachedKey(QStringLiteral("home/autoSession"), false);

    // 5. SettingsIntegrationPage exposes direct External Converter management entry (no dead-end hint)
    SettingsIntegrationPage integrationPage(&host);
    auto* manageConvBtn = integrationPage.findChild<QPushButton*>(QStringLiteral("settingsManageConvertersBtn"));
    QVERIFY(manageConvBtn != nullptr && manageConvBtn->isEnabled());

    // 6. UX Guard #5: zero global vs page Ctrl+Shift+F shortcut conflict & SettingsDialog Batch 3 polish
    QVERIFY2(apptheme::customShortcut(QStringLiteral("folderMerge")) != QStringLiteral("Ctrl+Shift+F"),
             "folderMerge must not collide with folder Find in Files (Ctrl+Shift+F)");
    const apptheme::Mode savedThemeMode = apptheme::currentMode();
    {
        SettingsDialog settingsDlg(&host);
        auto* navSearch = settingsDlg.findChild<QLineEdit*>(QStringLiteral("settingsNavSearchEdit"));
        auto* fmtTable = settingsDlg.findChild<QTableWidget*>(QStringLiteral("settingsFormatTable"));
        QVERIFY2(navSearch != nullptr, "SettingsDialog must expose sidebar search input");
        QVERIFY2(fmtTable != nullptr && fmtTable->columnCount() == 4,
                 "SettingsDialog format table must be simplified to 4 columns");
        // Live theme preview must roll back even if SettingsDialog is destroyed without reject()
        auto* themeCombo = settingsDlg.findChild<QComboBox*>(QStringLiteral("settingsThemeMode"));
        QVERIFY(themeCombo != nullptr);
        const int altIdx = themeCombo->findData(savedThemeMode == apptheme::Mode::Dark
                                                    ? QStringLiteral("light")
                                                    : QStringLiteral("dark"));
        QVERIFY(altIdx >= 0);
        themeCombo->setCurrentIndex(altIdx);
        QVERIFY(apptheme::currentMode() != savedThemeMode);
    }
    QCoreApplication::processEvents();
    QCOMPARE(apptheme::currentMode(), savedThemeMode);

    // Also verify parent CompareWindow teardown with an open live-previewing SettingsDialog child does not UAF
    {
        CompareWindow parentWin;
        QVERIFY(QMetaObject::invokeMethod(&parentWin, "showSettings", Qt::DirectConnection));
        auto* childSettings = parentWin.findChild<SettingsDialog*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(childSettings != nullptr);
        // Second showSettings() must reuse the same open dialog instance
        QVERIFY(QMetaObject::invokeMethod(&parentWin, "showSettings", Qt::DirectConnection));
        QCOMPARE(parentWin.findChildren<SettingsDialog*>(QString(), Qt::FindDirectChildrenOnly).size(), 1);
        auto* themeCombo = childSettings->findChild<QComboBox*>(QStringLiteral("settingsThemeMode"));
        QVERIFY(themeCombo != nullptr);
        const int altIdx = themeCombo->findData(savedThemeMode == apptheme::Mode::Dark
                                                    ? QStringLiteral("light")
                                                    : QStringLiteral("dark"));
        QVERIFY(altIdx >= 0);
        themeCombo->setCurrentIndex(altIdx);
        QVERIFY(apptheme::currentMode() != savedThemeMode);
    }
    QCoreApplication::processEvents();
    QCOMPARE(apptheme::currentMode(), savedThemeMode);

    // 7. PairedResultView::setBeforeNavigateHook enables nav when all diff rows are collapsed
    QStandardItemModel navModel(2, 1);
    navModel.setData(navModel.index(0, 0), false, Qt::UserRole + 1);
    navModel.setData(navModel.index(1, 0), false, Qt::UserRole + 1);
    PairedResultView navView(&host);
    navView.setModel(&navModel);
    navView.setResultAvailable(true);
    navView.setTotalDifferenceCount(1);
    int hookCalls = 0;
    navView.setBeforeNavigateHook([&]() {
        ++hookCalls;
        navModel.setData(navModel.index(1, 0), true, Qt::UserRole + 1);
        return true;
    });
    QVERIFY(navView.nextButton()->isEnabled());
    QVERIFY(navView.previousButton()->isEnabled());
    navView.selectNextDifference();
    QCOMPARE(hookCalls, 1);
    QCOMPARE(navView.leftView()->currentIndex().row(), 1);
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
