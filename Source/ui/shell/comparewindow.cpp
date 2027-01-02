#include "comparewindow.h"

#include "apptheme.h"
#include "appversion.h"
#include "dropoverlay.h"
#include "externalchangebanner.h"
#include "filewatchservice.h"
#include "persistentalertstack.h"
#include "folderchildnavigator.h"
#include "helpdialog.h"
#include "homepagewidget.h"
#include "iworkflowpage.h"
#include "onboardingdialog.h"
#include "preferencesbus.h"
#include "sessiondefaults.h"
#include "sessionrecoverycontroller.h"
#include "settingsstore.h"
#include "splitsessionview.h"
#include "tabsessionstore.h"
#include "titlebar.h"
#include "toastwidget.h"
#include "windowdroprouter.h"
#include "windowmenuactionbinder.h"
#include "windowsessioncontroller.h"
#include "workflowfactory.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPixmapCache>
#include <QScreen>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyleHints>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

namespace {


IWorkflowPage* workflowContract(QWidget* page)
{
    return page ? dynamic_cast<IWorkflowPage*>(page) : nullptr;
}

} // namespace

void CompareWindow::destroyDetachedPage(QWidget* page, QObject* disconnectReceiver)
{
    if (!page) {
        return;
    }
    if (auto* wf = dynamic_cast<IWorkflowPage*>(page)) {
        wf->requestCancel();
    }
    const QString objName = page->objectName();
    if (disconnectReceiver) {
        QObject::disconnect(page, nullptr, disconnectReceiver, nullptr);
    }
    page->hide();
    page->setParent(nullptr);
    page->deleteLater();
    QCoreApplication::sendPostedEvents(page, QEvent::DeferredDelete);
    if (objName.contains(QStringLiteral("image"), Qt::CaseInsensitive)
        || objName.contains(QStringLiteral("media"), Qt::CaseInsensitive)) {
        QPixmapCache::clear();
    }
}

CompareWindow::CompareWindow(QWidget* parent)
    : QMainWindow(parent),
      store_(new TabSessionStore(this)),
      statusRestoreTimer_(new QTimer(this))
{
    qApp->installEventFilter(this);
    static const bool workflowsRegistered = []() {
        workflowfactory::registerWorkflows(workflowfactory::binaryWorkflowDescriptors());
        workflowfactory::registerWorkflows(workflowfactory::folderWorkflowDescriptors());
        workflowfactory::registerWorkflows(workflowfactory::textWorkflowDescriptors());
        workflowfactory::registerWorkflows(workflowfactory::tableWorkflowDescriptors());
        workflowfactory::registerWorkflows(workflowfactory::imageWorkflowDescriptors());
        workflowfactory::registerWorkflows(workflowfactory::archiveWorkflowDescriptors());
        workflowfactory::registerWorkflows(workflowfactory::executableWorkflowDescriptors());
        workflowfactory::registerWorkflows(workflowfactory::mediaWorkflowDescriptors());
        workflowfactory::registerWorkflows(workflowfactory::registryWorkflowDescriptors());
        return true;
    }();
    Q_UNUSED(workflowsRegistered);

    setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
    const QIcon appIcon = (qApp && !qApp->windowIcon().isNull())
        ? qApp->windowIcon()
        : QIcon(QStringLiteral(":/app/app_icon.ico"));
    setWindowIcon(appIcon);
    setWindowTitle(i18n::tr("主页"));
    setAcceptDrops(true);
    resize(1360, 860);
    setMinimumSize(760, 520);
    statusRestoreTimer_->setSingleShot(true);
    connect(statusRestoreTimer_, &QTimer::timeout, this, &CompareWindow::clearStatus);

    connect(store_, &TabSessionStore::homeListsChanged, this, &CompareWindow::homeListsChanged);
    connect(store_, &TabSessionStore::sessionTabChanged, this, [this](int idx) {
        updateSessionTab(idx);
        if (recovery_) recovery_->scheduleSnapshot();
    });

    initSubObjects();
    const bool dark = apptheme::isDark();
    if (qApp && (!qApp->property("bfcAppliedQssDark").isValid()
                 || qApp->property("bfcAppliedQssDark").toBool() != dark
                 || qApp->styleSheet().isEmpty())) {
        apptheme::syncColorScheme(apptheme::currentMode());
        apptheme::applyThemeToApplication(*qApp, dark);
    }
    lastAppliedDark_ = dark ? 1 : 0;
    lastAppliedStyleVersion_ = apptheme::styleVersion();
    connect(&PreferencesBus::instance(), &PreferencesBus::formatsChanged, this, [this]() {
        if (menuBinder_) menuBinder_->updateFormatActions();
    });
    connect(&PreferencesBus::instance(), &PreferencesBus::themeChanged, this, [this](bool) {
        applyStyle();
    });
    connect(&PreferencesBus::instance(), &PreferencesBus::paletteChanged, this, [this]() {
        applyPreferencesToVisiblePages();
    });
    connect(&PreferencesBus::instance(), &PreferencesBus::fontChanged, this, [this](const QFont&) {
        applyPreferencesToVisiblePages();
    });
    connect(&PreferencesBus::instance(), &PreferencesBus::shortcutsChanged, this, [this]() {
        if (menuBinder_) menuBinder_->applyPreferences();
        applyPreferencesToVisiblePages();
    });
    HelpDialog::installGlobalHelpRouter();
    if (QGuiApplication::styleHints()) {
        connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
                this, [this](Qt::ColorScheme) {
            if (apptheme::isSyncingColorScheme() || apptheme::currentMode() != apptheme::Mode::System) {
                return;
            }
            apptheme::invalidateSystemDarkCache();
            applyStyle();
        });
    }

    initWorkspaceShell();
    if (titleBar_) {
        titleBar_->setDark(dark);
    }
    syncMenus();
    showWorkbench();
    if (QCoreApplication::applicationName().compare(QLatin1String("Compare"), Qt::CaseInsensitive) == 0) {
        const QByteArray savedGeo = settingsstore::readMainWindowGeometry();
        if (!savedGeo.isEmpty() && restoreGeometry(savedGeo)) {
            const QRect fg = frameGeometry();
            bool visibleOnScreen = false;
            for (const QScreen* scr : QGuiApplication::screens()) {
                if (scr && scr->availableGeometry().intersects(fg)) {
                    visibleOnScreen = true;
                    break;
                }
            }
            if (!visibleOnScreen) resize(1240, 820);
        }
    }
    if (QGuiApplication::platformName() == QLatin1String("windows")) {
        (void)winId();
        ensureNativeFrame();
    }
}

void CompareWindow::runPostFirstFrameInit()
{
    if (postFirstFrameDone_) return;
    postFirstFrameDone_ = true;
    if (menuBinder_) menuBinder_->ensureMenuIconsLoaded();
    if (store_) store_->prefetchSavedSessionMetaAsync();
    if (recovery_) recovery_->checkStartupAlertsAndRecovery();
    const bool isPrimaryApp = QCoreApplication::applicationName().compare(
        QLatin1String("Compare"), Qt::CaseInsensitive) == 0;
    const bool harnessOrSkip = !qEnvironmentVariable("BFC_DPI_HARNESS_READY_FILE").isEmpty()
        || qEnvironmentVariableIntValue("BFC_SKIP_ONBOARDING") != 0;
    if (isPrimaryApp && !harnessOrSkip && !settingsstore::readOnboardingCompleted()) {
        const bool hasExistingSessions = store_ && (!store_->savedEntries().isEmpty() || store_->count() > 0);
        if (hasExistingSessions) {
            settingsstore::writeOnboardingCompleted(true);
        } else if (!isOnWorkflowPage()) {
            auto* dlg = new OnboardingDialog(this);
            dlg->setAttribute(Qt::WA_DeleteOnClose, true);
            apptheme::applyWindowFrame(dlg, apptheme::isDark());
            connect(dlg, &QDialog::accepted, this, [this, dlgPtr = QPointer<OnboardingDialog>(dlg)]() {
                if (dlgPtr && dlgPtr->languageChanged()) {
                    QTimer::singleShot(0, this, &CompareWindow::promptLosslessLanguageRestart);
                }
            });
            dlg->show();
        }
    }
}

bool CompareWindow::tryRestoreRecoveryWorkspace(QString* error)
{
    return recovery_ && recovery_->tryRestoreRecoveryWorkspace(error);
}

CompareWindow::~CompareWindow()
{
    qApp->removeEventFilter(this);
    if (fileWatchService_) {
        fileWatchService_->clear();
    }
    if (splitView_) {
        splitView_->clearSecondary(workflowStack_);
    }
    for (const auto& session : store_->sessions()) {
        if (session.page) {
            disconnect(session.page, nullptr, this, nullptr);
        }
    }
    if (workbenchPage_) {
        if (workflowStack_) {
            workflowStack_->removeWidget(workbenchPage_);
        }
        destroyDetachedPage(workbenchPage_, this);
        workbenchPage_ = nullptr;
    }
}

void CompareWindow::initSubObjects()
{
    SessionRecoveryController::Callbacks recCb;
    recCb.hasSessions = [this]() { return store_ && store_->count() > 0; };
    recCb.isRestoring = [this]() { return restoringSessionState_; };
    recCb.buildWorkspace = [this]() {
        QRect g = isMaximized() ? normalGeometry() : geometry();
        return store_->buildWorkspace(g.isValid() ? g : geometry(), isMaximized());
    };
    recCb.applyWorkspace = [this](const bincompare::CompareWorkspace& ws, QString* e) { return applyWorkspace(ws, e); };
    recCb.showToast = [this](const QString& m, const QString& a, std::function<void()> fn) { showToast(m, a, std::move(fn)); };
    recCb.showPersistentBanner = [this](const QString& id,
                                        const QString& msg,
                                        const QString& pText,
                                        std::function<void()> pFn,
                                        const QString& sText,
                                        std::function<void()> sFn) {
        if (persistentAlerts_) {
            persistentAlerts_->showBanner(id, msg, pText, std::move(pFn), sText, std::move(sFn));
        }
    };
    recCb.dismissPersistentBanner = [this](const QString& id) {
        if (persistentAlerts_) persistentAlerts_->dismissBanner(id);
    };
    recCb.showStatus = [this](const QString& m, int ms) { showStatus(m, ms); };
    recovery_ = new SessionRecoveryController(std::move(recCb), this);

    WindowMenuActionBinder::Callbacks menuCb;
    menuCb.saveSession = [this]() { saveSession(); };
    menuCb.saveSessionAs = [this]() { saveSessionAs(); };
    menuCb.exportSessionScript = [this]() { exportSessionScript(); };
    menuCb.saveActiveOrSession = [this]() { saveActiveOrSession(); };
    menuCb.loadSession = [this]() { loadSession(); };
    menuCb.lockSession = [this](bool locked) { lockSession(locked); };
    menuCb.saveWorkspaceAs = [this]() { saveWorkspaceAs(); };
    menuCb.loadWorkspace = [this]() { loadWorkspace(); };
    menuCb.saveActiveSessionAsDefault = [this]() { saveActiveSessionAsDefault(); };
    menuCb.resetActiveSessionDefault = [this]() { resetActiveSessionDefault(); };
    menuCb.launchWorkflow = [this](const QString& id) { launchWorkflow(id); };
    menuCb.showWorkbench = [this]() { showWorkbench(); };
    menuCb.showSettings = [this]() { showSettings(); };
    menuCb.showCmdPalette = [this]() { showCmdPalette(); };
    menuCb.openNewWindow = [this]() { openNewWindow(); };
    menuCb.activateSession = [this](int idx) { activateSession(idx); };
    menuCb.closeSession = [this](int idx) { closeSession(idx); };
    menuCb.detachSession = [this](int idx) { detachSessionToNewWindow(idx); };
    menuCb.toggleSplitSession = [this](int idx) { toggleSplitSession(idx); };
    menuCb.isSplitViewActive = [this]() { return isSplitViewActive(); };
    menuCb.newTab = [this]() {
        const int idx = store_->activeSessionIndex();
        const QString wfId = (idx >= 0 && isOnWorkflowPage())
            ? store_->at(idx).workflowId : QStringLiteral("text");
        openSession(wfId);
    };
    menuCb.closeActiveTab = [this]() {
        const int idx = store_->activeSessionIndex();
        if (idx >= 0 && isOnWorkflowPage()) closeSession(idx);
    };
    menuCb.cycleTab = [this](int delta) {
        if (store_->count() > 1) {
            const int cur = store_->activeSessionIndex();
            activateSession((cur + delta + store_->count()) % store_->count());
        }
    };
    menuCb.recompareActive = [this]() {
        QWidget* current = focusedOrPrimaryWorkflowPage();
        if (!current || current == workbenchPage_) return;
        startWorkflowCompare(current);
    };
    menuCb.dispatchViewRecompare = [this]() {
        QWidget* targetPage = focusedOrPrimaryWorkflowPage();
        IWorkflowPage* contract = workflowContract(targetPage);
        if (!contract) {
            showStatus(i18n::tr("当前比较页暂不支持从公共菜单重新比较。"), 5000);
            return;
        }
        if (!contract->supportsMenuRecompare()) {
            return;
        }
        QPointer<QWidget> page(targetPage);
        if (page) {
            QTimer::singleShot(0, page, [page]() {
                if (auto* wf = workflowContract(page)) {
                    wf->triggerRecompare();
                }
            });
        }
    };
    menuCb.focusPrimaryInput = [this]() { focusPrimaryInput(); };
    menuCb.printActivePage = [this](bool exportPdf) { printActivePage(exportPdf); };
    menuCb.stepChildFile = [this](int dir) {
        if (childNav_) childNav_->stepChildFile(dir, this, workflowStack_);
    };
    menuCb.gotoParentFolder = [this]() {
        if (childNav_) childNav_->gotoParentFolder();
    };
    menuCb.copyChildAndNext = [this](bool toRight) {
        if (childNav_) childNav_->copyChildAndNext(toRight, this, workflowStack_);
    };
    menuCb.setThemeMode = [this](const QString& mode) { setThemeMode(mode); };
    menuCb.openHomeSession = [this](const QString& group, int idx) { openHomeSession(group, idx); };
    menuCb.showToast = [this](const QString& msg) { showToast(msg); };
    menuCb.syncChildActions = [this]() {
        if (childNav_) childNav_->syncChildActions();
    };
    menuCb.updateSessionDefaultActions = [this]() {
        const int idx = store_->activeSessionIndex();
        const bool onWf = idx >= 0 && isOnWorkflowPage();
        const QString wfId = onWf ? store_->at(idx).workflowId : QString();
        const bool running = onWf && TabSessionStore::taskRunning(store_->at(idx));
        menuBinder_->updateSessionDefaultActions(onWf, wfId, running);
    };
    menuBinder_ = new WindowMenuActionBinder(this, store_, std::move(menuCb));
    menuBinder_->buildMenusAndShortcuts();

    FolderChildNavigator::Callbacks navCb;
    navCb.isOnWorkflowPage = [this]() { return isOnWorkflowPage(); };
    navCb.showStatus = [this](const QString& msg, int ms) { showStatus(msg, ms); };
    navCb.activateSession = [this](int idx) { return activateSession(idx); };
    navCb.createWorkflowPage = [this](const QString& wfId) { return createWorkflowPage(wfId); };
    navCb.trackDirty = [this](const QString& sid, const QString& wfId, QWidget* page) {
        trackDirty(sid, wfId, page);
    };
    navCb.activateWorkflowPage = [this](const QString& wfId, const QString& title, QWidget* page) {
        activateWorkflowPage(wfId, title, page);
    };
    navCb.updateSessionTab = [this](int idx) { updateSessionTab(idx); };
    navCb.setWindowTitle = [this](const QString& title) { setWindowTitle(title); };
    navCb.onChildActionsChanged = [this](const FolderChildNavigator::ActionState& st) {
        if (menuBinder_) menuBinder_->updateChildActions(st.hasParent, st.canCopyRight, st.canCopyLeft);
    };
    navCb.clearClassicMenuBar = [this]() {
        if (menuBinder_) menuBinder_->clearClassicMenuBar();
    };
    childNav_ = std::make_unique<FolderChildNavigator>(store_, std::move(navCb));

    WindowDropRouter::Callbacks dropCb;
    dropCb.hasRunningTask = [this]() { return store_->hasRunningTask(); };
    dropCb.showStatus = [this](const QString& msg, int ms) {
        if (ms < 0) clearStatus();
        else showStatus(msg, ms);
    };
    dropCb.loadWorkspaceFile = [this](const QString& p, QString* e) { return loadWorkspaceFile(p, e); };
    dropCb.loadSessionFile = [this](const QString& p, QString* e) { return loadSessionFile(p, e); };
    dropCb.openSession = [this](const QString& wfId) { openSession(wfId); };
    dropCb.showFolderCompare = [this]() { openSession(QStringLiteral("folder")); };
    dropCb.openStartupPage = [this]() { return openStartup(); };
    dropCb.currentPage = [this]() { return workflowStack_ ? workflowStack_->currentWidget() : nullptr; };
    dropCb.activeSessionIndex = [this]() { return store_->activeSessionIndex(); };
    dropCb.activeSessionWorkflowId = [this]() {
        const int i = store_->activeSessionIndex();
        return i >= 0 ? store_->at(i).workflowId : QString();
    };
    dropCb.activeSessionPage = [this]() {
        const int i = store_->activeSessionIndex();
        return i >= 0 ? store_->at(i).page : nullptr;
    };
    dropCb.openRoutedFiles = [this](const QString& l, const QString& r, const QString& src) {
        return openRoutedFiles(l, r, src);
    };
    dropCb.mergeSavedReceiver = this;
    dropCb.onMergeOutputSaved = [this](const QString&) {
        mergeToolOutputSaved_ = true;
    };
    dropRouter_ = std::make_unique<WindowDropRouter>(std::move(dropCb));

    WindowSessionController::Callbacks sessCb;
    sessCb.workflowStack = [this]() { return workflowStack_; };
    sessCb.splitView = [this]() { return splitView_; };
    sessCb.menuBinder = [this]() { return menuBinder_; };
    sessCb.childNav = [this]() { return childNav_.get(); };
    sessCb.workbenchPage = [this]() { return workbenchPage_; };
    sessCb.isOnWorkflowPage = [this]() { return isOnWorkflowPage(); };
    sessCb.openSession = [this](const QString& wfId) { openSession(wfId); };
    sessCb.createWorkflowPage = [this](const QString& wfId) { return createWorkflowPage(wfId); };
    sessCb.embedWorkflowPage = [this](const QString& wfId, QWidget* p) { embedWorkflowPage(wfId, p); };
    sessCb.addSession = [this](const QString& sid, const QString& wfId, const QString& title,
                               QWidget* page, const QJsonObject& st, bool act, bool locked, const QString& sp) {
        addSession(sid, wfId, title, page, st, act, locked, sp);
    };
    sessCb.activateSession = [this](int idx) { return activateSession(idx); };
    sessCb.closeSession = [this](int idx) { closeSession(idx); };
    sessCb.clearOpenSessions = [this]() { clearOpenSessions(); };
    sessCb.updateSessionTab = [this](int idx) { updateSessionTab(idx); };
    sessCb.showWorkbench = [this]() { showWorkbench(); };
    sessCb.showSettings = [this]() { showSettings(); };
    sessCb.showStatus = [this](const QString& m, int ms) { showStatus(m, ms); };
    sessCb.startWorkflowCompare = [this](QWidget* p) { return startWorkflowCompare(p); };
    sessCb.focusedOrPrimaryWorkflowPage = [this]() { return focusedOrPrimaryWorkflowPage(); };
    sessCb.destroyDetachedPage = [](QWidget* p) { destroyDetachedPage(p); };
    sessCb.spawnDetachedWindow = [this](const QString& wfId, const QString& title, const QJsonObject& st,
                                        bool locked, const QString& savedPath, const QPoint& targetPos) {
        auto* win = new CompareWindow();
        win->setAttribute(Qt::WA_DeleteOnClose);
        win->move(targetPos);
        win->show();
        QString error;
        if (QWidget* newPage = win->createWorkflowPage(wfId)) {
            TabSessionStore::applyWorkflowState(wfId, newPage, st, &error);
            win->addSession(QUuid::createUuid().toString(QUuid::WithoutBraces),
                            wfId, title, newPage, st, true, locked, savedPath);
        }
        win->raise();
        win->activateWindow();
    };
    sessionCtrl_ = std::make_unique<WindowSessionController>(this, store_, std::move(sessCb));
}

void CompareWindow::initWorkspaceShell()
{
    sessionTabs_ = workflowux::createTitle(this, QString());
    sessionTabs_->setIconSize(QSize(13, 13));
    sessionTabs_->setTabsClosable(true);
    sessionTabs_->setMovable(true);
    sessionTabs_->setSelectionBehaviorOnRemove(QTabBar::SelectPreviousTab);
    sessionTabs_->setAccessibleName(i18n::tr("会话标签"));
    sessionTabs_->setToolTip(i18n::tr("选择、关闭、拖动重排或向下拖出到独立新窗口"));
    sessionTabs_->setContextMenuPolicy(Qt::CustomContextMenu);
    sessionTabs_->installEventFilter(this);
    connect(sessionTabs_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (menuBinder_) menuBinder_->showTabContextMenu(sessionTabs_, pos);
    });
    titleBar_ = new TitleBar(sessionTabs_, this);
    if (menuBinder_) menuBinder_->bindTitleBarMenus(titleBar_);

    connect(titleBar_, &TitleBar::homeClicked, this, &CompareWindow::showWorkbench);
    connect(titleBar_, &TitleBar::searchClicked, this, &CompareWindow::showCmdPalette);
    connect(titleBar_, &TitleBar::themeToggled, this, [this]() {
        setThemeMode(isDarkTheme() ? QStringLiteral("light") : QStringLiteral("dark"));
    });
    connect(titleBar_, &TitleBar::minClicked, this, &QWidget::showMinimized);
    connect(titleBar_, &TitleBar::maxClicked, this, [this]() {
        isMaximized() ? showNormal() : showMaximized();
    });
    connect(titleBar_, &TitleBar::closeClicked, this, &QWidget::close);

    workflowStack_ = new QStackedWidget(this);
    workflowStack_->setObjectName(i18n::tr("workflowStack"));
    connect(workflowStack_, &QStackedWidget::currentChanged, this, [this](int) {
        syncMenus();
        if (externalChangeBanner_) {
            externalChangeBanner_->hideForSessionSwitch(isOnWorkflowPage() ? store_->activeSessionId() : QString());
        }
        if (isActiveWindow() && isOnWorkflowPage() && externalCheckTimer_) {
            externalCheckTimer_->start();
        }
    });
    auto* navigation = new HomePageWidget(this, workflowStack_);
    workbenchPage_ = navigation;
    workbenchPage_->setObjectName(i18n::tr("workbenchPage"));
    workflowStack_->addWidget(workbenchPage_);

    auto* workspaceShell = new QWidget(this);
    workspaceShell->setObjectName(QStringLiteral("workspaceShell"));
    auto* layout = new QVBoxLayout(workspaceShell);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(titleBar_);
    if (menuBinder_ && menuBinder_->classicMenuBar()) layout->addWidget(menuBinder_->classicMenuBar());
    persistentAlerts_ = new PersistentAlertStack(workspaceShell);
    layout->addWidget(persistentAlerts_);
    externalChangeBanner_ = new ExternalChangeBanner(workspaceShell);
    fileWatchService_ = new comparetask::FileWatchService(this);
    connect(fileWatchService_, &comparetask::FileWatchService::sessionPathsChanged,
            this, &CompareWindow::onLiveSessionPathsChanged);
    connect(externalChangeBanner_, &ExternalChangeBanner::reloadRequested, this, [this](const QString& sid) {
        const int idx = store_->sessionIndex(sid);
        if (idx < 0 || idx >= store_->count()) return;
        const auto& s = store_->at(idx);
        if (!s.page || TabSessionStore::taskRunning(s)) return;
        if (s.contract && s.contract->hasUnsavedChanges() && !s.contract->resolveUnsavedChanges()) {
            checkActiveExternalChanges();
            return;
        }
        pendingLiveChanges_.remove(sid);
        suppressLiveWatchBriefly(sid);
        refreshExternalFileSnapshot(sid);
        startWorkflowCompare(s.page);
    });
    layout->addWidget(externalChangeBanner_);
    splitView_ = new SplitSessionView(workflowStack_, workspaceShell);
    connect(splitView_, &SplitSessionView::closeSplitRequested, this, [this]() {
        if (splitView_ && splitView_->isSplitActive()) {
            splitView_->clearSecondary(workflowStack_);
            showStatus(i18n::tr("已取消分屏视图。"), 4000);
        }
    });
    connect(splitView_, &SplitSessionView::promoteSecondaryRequested, this, [this](const QString& sid) {
        const int idx = store_->sessionIndex(sid);
        if (idx >= 0) activateSession(idx);
    });
    layout->addWidget(splitView_, 1);
    setCentralWidget(workspaceShell);

    dropOverlay_ = new DropOverlay(workspaceShell);
    toastWidget_ = new ToastWidget(workspaceShell);
    tabSpinnerTimer_ = new QTimer(this);
    tabSpinnerTimer_->setInterval(120);
    connect(tabSpinnerTimer_, &QTimer::timeout, this, &CompareWindow::updateTabSpinners);
    externalCheckTimer_ = new QTimer(this);
    externalCheckTimer_->setSingleShot(true);
    externalCheckTimer_->setInterval(120);
    connect(externalCheckTimer_, &QTimer::timeout, this, [this]() {
        if (isActiveWindow()) checkActiveExternalChanges();
    });
    externalSnapshotTimer_ = new QTimer(this);
    externalSnapshotTimer_->setSingleShot(true);
    externalSnapshotTimer_->setInterval(150);
    connect(externalSnapshotTimer_, &QTimer::timeout, this, [this]() {
        const QSet<QString> ids = pendingExternalSnapshotIds_;
        pendingExternalSnapshotIds_.clear();
        for (const QString& sid : ids) refreshExternalFileSnapshot(sid);
    });

    connect(sessionTabs_, &QTabBar::currentChanged, this, [this](int index) {
        if (!synchronizingSessionTabs_ && index >= 0) activateSession(index);
    });
    connect(sessionTabs_, &QTabBar::tabBarClicked, this, [this](int index) {
        if (!synchronizingSessionTabs_ && index >= 0 && !isOnWorkflowPage()) activateSession(index);
    });
    connect(sessionTabs_, &QTabBar::tabCloseRequested, this, &CompareWindow::closeSession);
    connect(sessionTabs_, &QTabBar::tabMoved, this, &CompareWindow::moveSession);

    statusBar()->setObjectName(QStringLiteral("workspaceMessageBar"));
    statusBar()->setSizeGripEnabled(false);
    statusBar()->setMinimumHeight(0);
    statusBar()->setMaximumHeight(0);
    connect(statusBar(), &QStatusBar::messageChanged, this, [this](const QString& message) {
        const bool homeActive = workflowStack_ && workflowStack_->currentWidget() == workbenchPage_;
        const bool showWorkspaceBar = homeActive && !message.isEmpty();
        statusBar()->setMaximumHeight(showWorkspaceBar ? 26 : 0);
        statusBar()->setVisible(showWorkspaceBar);
    });
}

bool CompareWindow::isOnWorkflowPage() const
{
    return workflowStack_ && workflowStack_->currentWidget() != workbenchPage_;
}

void CompareWindow::focusPrimaryInput()
{
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    // In split view, Ctrl+L must target whichever split pane currently owns keyboard focus.
    if (splitView_ && splitView_->isSplitActive()) {
        if (QWidget* sec = splitView_->secondaryPage()) {
            if (QWidget* focus = QApplication::focusWidget();
                focus && (focus == sec || sec->isAncestorOf(focus))) {
                current = sec;
            }
        }
    }
    if (!current || current == workbenchPage_) return;
    if (auto* wf = workflowContract(current); wf && wf->focusPrimaryInput()) return;
    const QList<QLineEdit*> edits = current->findChildren<QLineEdit*>();
    for (QLineEdit* edit : edits) {
        if (edit->isVisible() && edit->isEnabled()
            && edit->objectName().contains(QStringLiteral("Left"), Qt::CaseInsensitive)) {
            edit->setFocus(Qt::ShortcutFocusReason);
            edit->selectAll();
            return;
        }
    }
    const QList<QComboBox*> combos = current->findChildren<QComboBox*>();
    for (QComboBox* combo : combos) {
        if (combo->isVisible() && combo->isEditable() && combo->lineEdit()
            && combo->objectName().contains(QStringLiteral("Left"), Qt::CaseInsensitive)) {
            combo->lineEdit()->setFocus(Qt::ShortcutFocusReason);
            combo->lineEdit()->selectAll();
            return;
        }
    }
}

void CompareWindow::embedWorkflowPage(const QString& workflowId, QWidget* page)
{
    if (!page || page->property("bfcWorkflowEmbedded").toBool()) return;
    page->setProperty("bfcWorkflowEmbedded", true);
    page->setObjectName(workflowId + QStringLiteral("WorkflowPage"));
    page->setAttribute(Qt::WA_DeleteOnClose, false);
    if (page->isWindow()) page->setWindowFlags(Qt::Widget);
    page->setMinimumSize(0, 0);
    for (QTabBar* tab : page->findChildren<QTabBar*>(QStringLiteral("sessionTabs"))) {
        tab->setObjectName(QStringLiteral("embeddedSessionTitle"));
        tab->hide();
    }
    if (QWidget* nestedTitle = page->findChild<QWidget*>(QStringLiteral("textCustomTitleBar"))) {
        nestedTitle->hide();
    }
    for (QMenuBar* bar : page->findChildren<QMenuBar*>(QStringLiteral("sessionMenuBar"))) {
        bar->hide();
    }
    workflowux::embedShell(page);
    if (workflowStack_ && workflowStack_->indexOf(page) < 0) {
        workflowStack_->addWidget(page);
    }
}

QWidget* CompareWindow::createWorkflowPage(const QString& workflowId)
{
    QString initLeft, initRight;
    if (const int curIdx = store_->activeSessionIndex();
        curIdx >= 0 && store_->at(curIdx).workflowId == QLatin1String(workflowid::kBinary)
        && workflowStack_ && workflowStack_->currentWidget() == store_->at(curIdx).page) {
        const QJsonObject st = TabSessionStore::workflowState(workflowid::id(workflowid::kBinary), store_->at(curIdx).page);
        initLeft = st.value(QStringLiteral("binaryLeftPath")).toString().trimmed();
        initRight = st.value(QStringLiteral("binaryRightPath")).toString().trimmed();
    }
    workflowfactory::HostBridge bridge;
    bridge.receiver = this;
    bridge.onAutoSessionRequested = [this]() {
        store_->saveAutoSession(workflowStack_);
        if (recovery_) recovery_->scheduleSnapshot();
    };
    bridge.onOpenFilesRequested = [this](QWidget*, const QString& l, const QString& r) { openFolderFiles(l, r); };
    bridge.onOpenAsTextRequested = [this](QWidget*, const QString& l, const QString& r) { openFolderAsText(l, r); };
    bridge.onOpenAsTextAtLineRequested = [this](QWidget*, const QString& l, const QString& r, bool rightSide, quint64 line1Based) {
        openFolderAsTextAtLine(l, r, rightSide, line1Based);
    };
    bridge.onFolderResultsReset = [this](QWidget* senderPage) {
        const QString sid = store_->findSessionIdByPage(senderPage);
        if (!sid.isEmpty() && childNav_) childNav_->detachChildren(sid, senderPage);
    };
    bridge.onOpenOffsetsRequested = [this](const QString& l, const QString& r, quint64 a, quint64 b) {
        openTextOffsets(l, r, a, b);
    };
    bridge.onOpenTwoWayMergeRequested = [this](const QString& l, const QString& r) {
        openSession(workflowid::id(workflowid::kTextMerge));
        if (auto* merge = dynamic_cast<IMergeWorkflowPage*>(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
            merge->startWorkflowTwoWayMerge(l, r);
        }
    };
    bridge.onOpenDraftTextRequested = [this](const QString& leftText, const QString& rightText, const QString& titleHint) {
        openSession(workflowid::id(workflowid::kText));
        QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        if (auto* clip = dynamic_cast<IClipboardWorkflowPage*>(page)) {
            clip->openWorkflowDraftText(leftText, rightText, titleHint);
        }
        const int idx = store_->activeSessionIndex();
        if (idx >= 0 && !titleHint.isEmpty()) {
            (*store_)[idx].title = titleHint;
            updateSessionTab(idx);
        }
    };
    bridge.onOpenThreeWayMergeRequested =
        [this](QWidget* senderPage, const QString& base, const QString& l,
               const QString& r, const QString& out, const QString& rel) {
            QPointer<QWidget> sourceMerge(senderPage);
            openSession(workflowid::id(workflowid::kTextMerge));
            if (auto* merge = dynamic_cast<IMergeWorkflowPage*>(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
                merge->startWorkflowThreeWayMerge(
                    base, l, r, out, this,
                    [this, sourceMerge, rel](const QString& savedPath) {
                        if (auto* srcMerge = dynamic_cast<IMergeWorkflowPage*>(sourceMerge.data())) {
                            srcMerge->markWorkflowRelativePathMerged(rel, savedPath);
                            showStatus(i18n::tr("已将合并结果回传到文件夹合并：%1").arg(rel), 8000);
                        }
                    });
            }
        };
    bridge.onOpenArchiveFilesRequested = [this](const QString& l, const QString& r) { openArchiveFiles(l, r); };
    const workflowux::AppMenus menus = menuBinder_ ? menuBinder_->appMenus() : workflowux::AppMenus{};
    return workflowfactory::createWorkflowPage(workflowId, initLeft, initRight, workflowStack_, menus, bridge);
}

void CompareWindow::openSession(const QString& workflowId)
{
    if (!bincompare::supportsWorkspace(workflowId)) return;
    if (store_->count() >= TabSessionStore::kMaximumOpenSessions) {
        QMessageBox::warning(this, i18n::tr("无法新建会话"), i18n::tr("当前工作区最多只能打开 64 个会话。"));
        return;
    }
    QWidget* page = createWorkflowPage(workflowId);
    if (!page) return;
    sessiondefaults::applyToPage(workflowId, workflowContract(page));
    const QString sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    addSession(sessionId, workflowId, store_->nextSessionTitle(workflowId),
               page, TabSessionStore::workflowState(workflowId, page), true);
}
