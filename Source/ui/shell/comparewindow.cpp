#include "comparewindow.h"

#include "apptheme.h"
#include "appversion.h"
#include "dropoverlay.h"
#include "externalchangebanner.h"
#include "folderchildnavigator.h"
#include "helpdialog.h"
#include "homepagewidget.h"
#include "iworkflowpage.h"
#include "preferencesbus.h"
#include "sessiondefaults.h"
#include "settingsstore.h"
#include "splitsessionview.h"
#include "tabsessionstore.h"
#include "titlebar.h"
#include "toastwidget.h"
#include "windowdroprouter.h"
#include "windowmenuactionbinder.h"
#include "workflowfactory.h"
#include "workflowux.h"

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

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

void destroyDetachedPage(QWidget* page, QObject* disconnectReceiver = nullptr)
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

IWorkflowPage* workflowContract(QWidget* page)
{
    return page ? dynamic_cast<IWorkflowPage*>(page) : nullptr;
}

} // namespace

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
        workflowfactory::registerWorkflows(workflowfactory::viewerWorkflowDescriptors());
        return true;
    }();
    Q_UNUSED(workflowsRegistered);

    setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
    setWindowIcon(QIcon(QStringLiteral(":/app/app_icon.ico")));
    setWindowTitle(text("Compare 对比大师"));
    setAcceptDrops(true);
    resize(1360, 860);
    setMinimumSize(760, 520);
    statusRestoreTimer_->setSingleShot(true);
    connect(statusRestoreTimer_, &QTimer::timeout, this, &CompareWindow::clearStatus);

    connect(store_, &TabSessionStore::homeListsChanged, this, &CompareWindow::homeListsChanged);
    connect(store_, &TabSessionStore::sessionTabChanged, this, &CompareWindow::updateSessionTab);

    initSubObjects();
    applyStyle();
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
    if (QGuiApplication::styleHints()) {
        connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
                this, [this](Qt::ColorScheme) {
            apptheme::invalidateSystemDarkCache();
            if (apptheme::currentMode() == apptheme::Mode::System) {
                applyStyle();
            }
        });
    }

    initWorkspaceShell();
    if (titleBar_) {
        titleBar_->setDark(apptheme::isDark());
    }
    syncMenus();
    showWorkbench();
    QTimer::singleShot(0, store_, &TabSessionStore::prefetchSavedSessionMetaAsync);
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
}

CompareWindow::~CompareWindow()
{
    qApp->removeEventFilter(this);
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
            showStatus(text("当前比较页暂不支持从公共菜单重新比较。"), 5000);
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
    dropRouter_ = std::make_unique<WindowDropRouter>(std::move(dropCb));
}

void CompareWindow::initWorkspaceShell()
{
    sessionTabs_ = workflowux::createTitle(this, text("二进制比较"));
    sessionTabs_->removeTab(0);
    sessionTabs_->setIconSize(QSize(13, 13));
    sessionTabs_->setTabsClosable(true);
    sessionTabs_->setMovable(true);
    sessionTabs_->setSelectionBehaviorOnRemove(QTabBar::SelectPreviousTab);
    sessionTabs_->setAccessibleName(text("会话标签"));
    sessionTabs_->setToolTip(text("选择、关闭、拖动重排或向下拖出到独立新窗口"));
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
    workflowStack_->setObjectName(text("workflowStack"));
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
    workbenchPage_->setObjectName(text("workbenchPage"));
    workflowStack_->addWidget(workbenchPage_);

    auto* workspaceShell = new QWidget(this);
    workspaceShell->setObjectName(QStringLiteral("workspaceShell"));
    auto* layout = new QVBoxLayout(workspaceShell);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(titleBar_);
    if (menuBinder_ && menuBinder_->classicMenuBar()) layout->addWidget(menuBinder_->classicMenuBar());
    externalChangeBanner_ = new ExternalChangeBanner(workspaceShell);
    connect(externalChangeBanner_, &ExternalChangeBanner::reloadRequested, this, [this](const QString& sid) {
        const int idx = store_->sessionIndex(sid);
        if (idx < 0 || idx >= store_->count()) return;
        const auto& s = store_->at(idx);
        if (!s.page || TabSessionStore::taskRunning(s)) return;
        if (s.contract && s.contract->hasUnsavedChanges() && !s.contract->resolveUnsavedChanges()) {
            checkActiveExternalChanges();
            return;
        }
        refreshExternalFileSnapshot(sid);
        startWorkflowCompare(s.page);
    });
    layout->addWidget(externalChangeBanner_);
    splitView_ = new SplitSessionView(workflowStack_, workspaceShell);
    connect(splitView_, &SplitSessionView::closeSplitRequested, this, [this]() {
        if (splitView_ && splitView_->isSplitActive()) {
            splitView_->clearSecondary(workflowStack_);
            showStatus(text("已取消分屏视图。"), 4000);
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
    bridge.onAutoSessionRequested = [this]() { store_->saveAutoSession(workflowStack_); };
    bridge.onOpenFilesRequested = [this](QWidget*, const QString& l, const QString& r) { openFolderFiles(l, r); };
    bridge.onOpenAsTextRequested = [this](QWidget*, const QString& l, const QString& r) { openFolderAsText(l, r); };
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
                            showStatus(text("已将合并结果回传到文件夹合并：%1").arg(rel), 8000);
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
        QMessageBox::warning(this, text("无法新建会话"), text("当前工作区最多只能打开 64 个会话。"));
        return;
    }
    QWidget* page = createWorkflowPage(workflowId);
    if (!page) return;
    sessiondefaults::applyToPage(workflowId, workflowContract(page));
    const QString sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    addSession(sessionId, workflowId, store_->nextSessionTitle(workflowId),
               page, TabSessionStore::workflowState(workflowId, page), true);
}

void CompareWindow::addSession(const QString& sessionId,
                               const QString& workflowId,
                               const QString& title,
                               QWidget* page,
                               const QJsonObject& state,
                               bool activate,
                               bool locked,
                               const QString& savedPath)
{
    if (!sessionTabs_ || !workflowStack_ || !page) return;
    embedWorkflowPage(workflowId, page);
    IWorkflowPage* contract = workflowContract(page);
    Q_ASSERT(contract != nullptr);

    TabSessionStore::OpenSession session;
    session.sessionId = sessionId;
    session.workflowId = workflowId;
    session.title = title;
    session.page = page;
    session.contract = contract;
    session.state = state;
    session.baselineState = state;
    session.savedPath = savedPath;
    session.locked = locked;
    session.dirty = false;
    session.trackParamDirty = !savedPath.isEmpty();
    store_->append(session);
    if (contract) contract->setWorkflowSessionId(sessionId);
    trackDirty(sessionId, workflowId, page);

    synchronizingSessionTabs_ = true;
    const int tabIndex = sessionTabs_->addTab(title);
    sessionTabs_->setTabData(tabIndex, sessionId);
    sessionTabs_->setTabToolTip(tabIndex, title);
    auto* closeButton = new QToolButton(sessionTabs_);
    closeButton->setObjectName(QStringLiteral("sessionTabCloseButton"));
    closeButton->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeButton->setIconSize(QSize(12, 12));
    closeButton->setAutoRaise(true);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setToolTip(text("关闭会话"));
    closeButton->setAccessibleName(text("关闭会话"));
    connect(closeButton, &QToolButton::clicked, this, [this, sessionId]() {
        if (!sessionTabs_) return;
        for (int i = 0; i < sessionTabs_->count(); ++i) {
            if (sessionTabs_->tabData(i).toString() == sessionId) {
                emit sessionTabs_->tabCloseRequested(i);
                return;
            }
        }
    });
    sessionTabs_->setTabButton(tabIndex, QTabBar::RightSide, closeButton);
    synchronizingSessionTabs_ = false;
    updateSessionTab(tabIndex);
    if (activate) activateSession(tabIndex);
}

void CompareWindow::trackDirty(const QString& sessionId, const QString& workflowId, QWidget* page)
{
    if (!page || page->property("sessionDirtyTrackingInstalled").toBool()) return;
    page->setProperty("sessionDirtyTrackingInstalled", true);
    IWorkflowPage* contract = workflowContract(page);
    if (!contract) return;
    contract->bindHostSignals(
        this,
        [this, sessionId]() {
            store_->markDirty(sessionId, restoringSessionState_);
            scheduleExternalFileSnapshot(sessionId);
        },
        [this, sessionId, workflowId, page]() {
            const int idx = store_->sessionIndex(sessionId);
            if (idx < 0) return;
            updateSessionTab(idx);
            if (!TabSessionStore::taskRunning(store_->at(idx))) {
                scheduleExternalFileSnapshot(sessionId);
            }
            if (idx == store_->activeSessionIndex() && menuBinder_) {
                menuBinder_->setViewActions(workflowId, page);
            }
        },
        [this, sessionId]() {
            const int idx = store_->sessionIndex(sessionId);
            if (idx >= 0) {
                updateSessionTab(idx);
                if (!TabSessionStore::pageHasUnsavedEdits(store_->at(idx))) {
                    scheduleExternalFileSnapshot(sessionId);
                }
            }
        });
    contract->bindDocumentSavedSignal(this, [this, sessionId]() {
        refreshExternalFileSnapshot(sessionId);
    });
    refreshExternalFileSnapshot(sessionId);
}

void CompareWindow::updateSessionTab(int index)
{
    if (!sessionTabs_ || index < 0 || index >= store_->count()) return;
    const auto& session = store_->at(index);
    const bool dirty = TabSessionStore::hasBlockingParamDirty(session)
        || TabSessionStore::pageHasUnsavedEdits(session);
    const bool running = TabSessionStore::taskRunning(session);
    const QString displayTitle = sessionDisplayTitle(index);
    QString leftPathTip, rightPathTip;
    if (const auto* desc = workflowfactory::findWorkflow(session.workflowId)) {
        if (!desc->leftPathKey.isEmpty()) leftPathTip = session.state.value(desc->leftPathKey).toString().trimmed();
        if (!desc->rightPathKey.isEmpty()) rightPathTip = session.state.value(desc->rightPathKey).toString().trimmed();
    }
    const QString label = (running ? text("[比较中] ") : QString())
        + (session.locked ? text("[锁定] ") : QString())
        + displayTitle + (dirty ? QString::fromUtf8(" \xE2\x97\x8F") : QString());
    sessionTabs_->setTabText(index, label);
    if (running && tabSpinnerTimer_ && !tabSpinnerTimer_->isActive()) {
        updateTabSpinners();
    } else if (!running) {
        sessionTabs_->setTabIcon(index, apptheme::icon(apptheme::workflowIcon(session.workflowId)));
    }
    QString tooltip = displayTitle
        + (running ? text("（比较中）") : QString())
        + (session.locked ? text("（已锁定）") : QString());
    if (!leftPathTip.isEmpty() || !rightPathTip.isEmpty()) {
        tooltip += QStringLiteral("\n");
        if (!leftPathTip.isEmpty()) tooltip += text("左：") + QDir::toNativeSeparators(leftPathTip);
        if (!leftPathTip.isEmpty() && !rightPathTip.isEmpty()) tooltip += QStringLiteral("\n");
        if (!rightPathTip.isEmpty()) tooltip += text("右：") + QDir::toNativeSeparators(rightPathTip);
    }
    if (!session.parentId.isEmpty()) {
        const int parentIdx = store_->sessionIndex(session.parentId);
        const QString parentTitle = parentIdx >= 0 ? store_->at(parentIdx).title : text("文件夹比较");
        tooltip += text(" — 来自 ") + parentTitle;
        if (!session.relPath.isEmpty()) tooltip += text(" / ") + session.relPath;
    }
    sessionTabs_->setTabToolTip(index, tooltip);
    if (splitView_ && splitView_->secondarySessionId() == session.sessionId) {
        splitView_->updateSecondaryTitle(displayTitle);
    }
    if (index == store_->activeSessionIndex() && menuBinder_) {
        menuBinder_->updateActiveSessionMenuState(false, true, session.locked,
                                                  !session.savedPath.isEmpty(), running);
        menuBinder_->updateSessionDefaultActions(isOnWorkflowPage(), session.workflowId, running);
    }
}

void CompareWindow::focusSession(int index)
{
    if (index < 0 || index >= store_->count()) return;
    const auto& session = store_->at(index);
    if (!session.page) return;
    QWidget* target = nullptr;
    if (!session.focusObjectName.isEmpty()) target = session.page->findChild<QWidget*>(session.focusObjectName);
    if (!target) {
        const QString primaryFocus = workflowfactory::primaryFocusObjectName(session.workflowId);
        if (!primaryFocus.isEmpty()) target = session.page->findChild<QWidget*>(primaryFocus);
    }
    if (target && target->isEnabled()) target->setFocus(Qt::OtherFocusReason);
    else session.page->setFocus(Qt::OtherFocusReason);
}

bool CompareWindow::activateSession(int index)
{
    if (index < 0 || index >= store_->count()) return false;
    const int previousIndex = store_->activeSessionIndex();
    if (previousIndex == index) {
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(index);
        synchronizingSessionTabs_ = false;
        updateSessionTab(index);
        focusSession(index);
        return true;
    }
    store_->captureState(previousIndex);
    const auto& session = store_->at(index);
    if (splitView_ && splitView_->secondarySessionId() == session.sessionId) {
        splitView_->clearSecondary(workflowStack_);
        if (previousIndex >= 0 && previousIndex < store_->count() && previousIndex != index) {
            const auto& prev = store_->at(previousIndex);
            if (prev.page) {
                splitView_->setSecondarySession(prev.sessionId, sessionDisplayTitle(previousIndex), prev.page);
            }
        }
    }
    store_->setActiveSessionId(session.sessionId);
    activateWorkflowPage(session.workflowId, session.title, session.page);
    synchronizingSessionTabs_ = true;
    sessionTabs_->setCurrentIndex(index);
    synchronizingSessionTabs_ = false;
    updateSessionTab(index);
    focusSession(index);
    return true;
}

void CompareWindow::closeSession(int index)
{
    if (index < 0 || index >= store_->count()) return;
    if (index == store_->activeSessionIndex()) store_->captureState(index);
    const auto session = store_->at(index);
    if (TabSessionStore::taskRunning(session)) {
        session.contract->requestCancel();
        if (session.workflowId == QLatin1String("text")) {
            showStatus(text("正在取消文本比较，取消完成后可再次关闭会话。"), 10000);
        }
        return;
    }
    if (TabSessionStore::pageHasUnsavedEdits(session)) {
        QMessageBox box(QMessageBox::Question, text("关闭未保存会话"),
                        text("该会话包含未保存的文本或字节修改。是否先保存再关闭？"),
                        QMessageBox::Save | QMessageBox::Yes | QMessageBox::No, this);
        box.setDefaultButton(QMessageBox::No);
        if (auto* btn = box.button(QMessageBox::Save)) btn->setText(text("保存并关闭"));
        if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(text("放弃并关闭"));
        if (auto* btn = box.button(QMessageBox::No)) btn->setText(text("取消"));
        const int chosen = box.exec();
        if (chosen == QMessageBox::No) return;
        if (chosen == QMessageBox::Save && session.contract && !session.contract->saveUnsavedChanges()) return;
    } else if (TabSessionStore::hasBlockingParamDirty(session)
               && QMessageBox::question(this, text("关闭未保存会话"),
                                        text("该已保存会话包含未保存的参数修改。关闭并放弃这些修改吗？"),
                                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString closedWfId = session.workflowId;
    const QString closedTitle = session.title;
    const QJsonObject closedState = TabSessionStore::workflowState(session.workflowId, session.page);
    const QString closedSavedPath = session.savedPath;
    const bool closedLocked = session.locked;
    const bool wasActive = session.sessionId == store_->activeSessionId();
    store_->removeAt(index);
    synchronizingSessionTabs_ = true;
    sessionTabs_->removeTab(index);
    synchronizingSessionTabs_ = false;
    if (childNav_) childNav_->detachChildren(session.sessionId);
    if (externalChangeBanner_) externalChangeBanner_->clearSession(session.sessionId);
    if (splitView_ && splitView_->secondarySessionId() == session.sessionId) {
        splitView_->clearSecondary(workflowStack_);
    } else if (splitView_ && splitView_->isSplitActive() && store_->count() < 2) {
        splitView_->clearSecondary(workflowStack_);
    }
    if (session.page) {
        if (menuBinder_) menuBinder_->clearClassicMenuBar();
        workflowStack_->removeWidget(session.page);
        destroyDetachedPage(session.page, this);
    }
    if (store_->isEmpty()) {
        showWorkbench();
    } else if (wasActive) {
        store_->setActiveSessionId(QString());
        activateSession(index > 0 ? index - 1 : 0);
    } else {
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(store_->activeSessionIndex());
        synchronizingSessionTabs_ = false;
        syncMenus();
    }
    if (isVisible()) {
        showToast(text("已关闭「%1」").arg(closedTitle), text("撤销"),
                  [this, closedWfId, closedState, closedTitle, closedSavedPath, closedLocked]() {
            if (store_->count() >= TabSessionStore::kMaximumOpenSessions) return;
            QWidget* page = createWorkflowPage(closedWfId);
            if (!page) return;
            QString err;
            if (auto* wf = workflowContract(page)) wf->restoreWorkflowSessionState(closedState, &err);
            addSession(QUuid::createUuid().toString(QUuid::WithoutBraces), closedWfId,
                       closedTitle, page, closedState, true, closedLocked, closedSavedPath);
        });
    }
}

void CompareWindow::moveSession(int from, int to)
{
    if (!synchronizingSessionTabs_) store_->move(from, to);
}

void CompareWindow::clearOpenSessions()
{
    if (splitView_) splitView_->clearSecondary(workflowStack_);
    if (externalChangeBanner_) externalChangeBanner_->clearAll();
    if (menuBinder_) menuBinder_->clearClassicMenuBar();
    for (const auto& session : store_->sessions()) {
        if (session.page) {
            workflowStack_->removeWidget(session.page);
            destroyDetachedPage(session.page, this);
        }
    }
    store_->clear();
    synchronizingSessionTabs_ = true;
    while (sessionTabs_->count() > 0) sessionTabs_->removeTab(sessionTabs_->count() - 1);
    synchronizingSessionTabs_ = false;
    syncMenus();
}

void CompareWindow::activateWorkflowPage(const QString& workflowId, const QString& title, QWidget* page)
{
    if (!workflowStack_ || !page) return;
    embedWorkflowPage(workflowId, page);
    if (page->property("bfcPrefsDirty").toBool()) {
        page->setProperty("bfcPrefsDirty", false);
        if (auto* wf = workflowContract(page)) wf->applyPreferences();
    }
    const bool pageChanged = (workflowStack_->currentWidget() != page);
    workflowStack_->setCurrentWidget(page);
    page->show();
    clearStatus();
    statusBar()->setMaximumHeight(0);
    statusBar()->hide();
    if (!pageChanged) syncMenus();
    if (menuBinder_) menuBinder_->setViewActions(workflowId, page);
    setWindowTitle(title);
    activateWindow();
    page->setFocus(Qt::OtherFocusReason);
}

bool CompareWindow::startWorkflowCompare(QWidget* page)
{
    auto* wf = workflowContract(page);
    return wf && wf->triggerRecompare();
}

void CompareWindow::finishClose()
{
    if (!closePending_) return;
    if (store_->hasRunningTask()) {
        store_->cancelAllTasks();
        QTimer::singleShot(100, this, &CompareWindow::finishClose);
        return;
    }
    close();
}

void CompareWindow::showWorkbench()
{
    if (!workflowStack_ || !workbenchPage_) return;
    if (splitView_) splitView_->clearSecondary(workflowStack_);
    store_->captureState(store_->activeSessionIndex());
    store_->setActiveSessionId(QString());
    if (sessionTabs_) {
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(-1);
        synchronizingSessionTabs_ = false;
    }
    const bool pageChanged = (workflowStack_->currentWidget() != workbenchPage_);
    workflowStack_->setCurrentWidget(workbenchPage_);
    if (menuBinder_) menuBinder_->updateActiveSessionMenuState(true, false, false, false, false);
    clearStatus();
    statusBar()->clearMessage();
    statusBar()->hide();
    if (!pageChanged) syncMenus();
    setWindowTitle(text("主页 - Compare 对比大师"));
}

bool CompareWindow::openStartup()
{
    const QString page = apptheme::startupPage();
    if (page == QLatin1String("binary")) {
        openSession(QStringLiteral("binary"));
        if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
            wf->setDropStatus(text("已打开新的二进制比较页，请选择左右文件后按 F5 开始比较；需要会话主页可点击左上角“主页”。"));
        }
        const int idx = store_->activeSessionIndex();
        return idx >= 0 && store_->at(idx).workflowId == QLatin1String("binary");
    }
    if (page == QLatin1String("text") || page == QLatin1String("folder")) {
        openSession(page);
        const int idx = store_->activeSessionIndex();
        return idx >= 0 && store_->at(idx).workflowId == page;
    }
    showWorkbench();
    return workflowStack_ && workflowStack_->currentWidget() == workbenchPage_;
}

bool CompareWindow::saveCurrentSessionFile(const QString& path, bool saveAsCopy, QString* error)
{
    if (!store_->saveCurrentSessionFile(path, saveAsCopy, error)) return false;
    showStatus(text("会话已保存：") + path, 10000);
    return true;
}

bool CompareWindow::exportCurrentSessionScript(const QString& path, QString* error)
{
    if (!store_->exportCurrentSessionScript(path, error)) return false;
    showStatus(text("自动化脚本已导出：") + path, 10000);
    return true;
}

bool CompareWindow::loadSessionFile(const QString& path, QString* error)
{
    bincompare::WorkspaceEntry entry;
    if (!store_->loadSessionEntry(path, &entry, error)) return false;
    QWidget* page = createWorkflowPage(entry.workflowId);
    if (!page) {
        if (error) *error = text("无法创建会话页面：") + entry.workflowId;
        return false;
    }
    if (!TabSessionStore::applyWorkflowState(entry.workflowId, page, entry.state, error)) {
        destroyDetachedPage(page);
        return false;
    }
    if (auto* wf = workflowContract(page)) wf->onRestoredFromPersistence(false);
    addSession(entry.sessionId, entry.workflowId, entry.title, page, entry.state,
               true, entry.locked, QDir::toNativeSeparators(path));
    store_->rememberSession(path);
    showStatus(text("已载入保存的会话：") + path, 10000);
    return true;
}

bool CompareWindow::saveWorkspaceFile(const QString& path, QString* error)
{
    QRect winGeo = isMaximized() ? normalGeometry() : geometry();
    if (!winGeo.isValid()) winGeo = geometry();
    return store_->saveWorkspaceFile(path, winGeo, isMaximized(), error);
}

bool CompareWindow::applyWorkspace(const bincompare::CompareWorkspace& workspace, QString* error)
{
    QVector<TabSessionStore::OpenSession> staged;
    for (const auto& entry : workspace.entries) {
        QWidget* page = createWorkflowPage(entry.workflowId);
        if (!page) {
            if (error) *error = text("无法创建工作区页面：") + entry.workflowId;
            for (const auto& s : staged) {
                destroyDetachedPage(s.page);
            }
            return false;
        }
        if (!TabSessionStore::applyWorkflowState(entry.workflowId, page, entry.state, error)) {
            destroyDetachedPage(page);
            for (const auto& s : staged) {
                destroyDetachedPage(s.page);
            }
            return false;
        }
        if (auto* wf = workflowContract(page)) wf->onRestoredFromPersistence(true);
        const QJsonObject restoredState = TabSessionStore::workflowState(entry.workflowId, page);
        TabSessionStore::OpenSession s;
        s.sessionId = entry.sessionId;
        s.workflowId = entry.workflowId;
        s.title = entry.title;
        s.page = page;
        s.contract = workflowContract(page);
        s.state = restoredState;
        s.baselineState = restoredState;
        s.locked = entry.locked;
        staged.append(s);
    }
    clearOpenSessions();
    for (const auto& s : staged) {
        addSession(s.sessionId, s.workflowId, s.title, s.page, s.state, false, s.locked);
        if (!store_->isEmpty()) (*store_)[store_->count() - 1].trackParamDirty = true;
    }
    if (isMaximized()) showNormal();
    resize(workspace.windowWidth, workspace.windowHeight);
    move(workspace.windowX, workspace.windowY);
    if (workspace.maximized) showMaximized();
    if (workspace.activeSessionId == QLatin1String("workbench")) {
        showWorkbench();
    } else if (!activateSession(store_->sessionIndex(workspace.activeSessionId))) {
        if (error) *error = text("无法激活工作区会话：") + workspace.activeSessionId;
        return false;
    }
    return true;
}

bool CompareWindow::loadWorkspaceFile(const QString& path, QString* error)
{
    bincompare::CompareWorkspace workspace;
    if (!store_->loadWorkspaceData(path, &workspace, error)) return false;
    store_->captureState(store_->activeSessionIndex());
    int dirtyCount = 0;
    bool hasBinaryEdits = false;
    store_->dirtySummary(&dirtyCount, nullptr, &hasBinaryEdits);
    if ((dirtyCount > 0 || hasBinaryEdits)
        && QMessageBox::question(
               this, text("载入工作区"),
               text("载入会关闭当前 %1 个未保存会话（参数或文本修改）%2。继续并放弃这些修改吗？")
                   .arg(dirtyCount).arg(hasBinaryEdits ? text("，以及未保存的字节修改") : QString()),
               QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        if (error) error->clear();
        return false;
    }
    return applyWorkspace(workspace, error);
}
