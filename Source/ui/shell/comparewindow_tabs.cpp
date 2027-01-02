#include "comparewindow.h"

#include "apptheme.h"
#include "appversion.h"
#include "dropoverlay.h"
#include "externalchangebanner.h"
#include "filewatchservice.h"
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
#include "i18n.h"

#include <QAbstractButton>
#include <QAbstractItemView>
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

void removeSessionTabAt(QTabBar* tabs, int index)
{
    if (!tabs || index < 0 || index >= tabs->count()) {
        return;
    }
    if (QWidget* btn = tabs->tabButton(index, QTabBar::RightSide)) {
        tabs->setTabButton(index, QTabBar::RightSide, nullptr);
        btn->hide();
        btn->setParent(nullptr);
        btn->deleteLater();
    }
    tabs->removeTab(index);
}

} // namespace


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
    closeButton->setToolTip(i18n::tr("关闭会话"));
    closeButton->setAccessibleName(i18n::tr("关闭会话"));
    connect(closeButton, &QToolButton::clicked, this, [this, sessionId]() {
        if (!sessionTabs_) return;
        for (int i = 0; i < sessionTabs_->count(); ++i) {
            if (sessionTabs_->tabData(i).toString() == sessionId) {
                emit sessionTabs_->tabCloseRequested(i);
                return;
            }
        }
    });
    if (QWidget* defaultClose = sessionTabs_->tabButton(tabIndex, QTabBar::RightSide)) {
        defaultClose->hide();
        defaultClose->setParent(nullptr);
        defaultClose->deleteLater();
    }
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
        suppressLiveWatchBriefly(sessionId, 800);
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
    const QString label = (session.locked ? i18n::tr("[锁定] ") : QString())
        + displayTitle + (dirty ? QString::fromUtf8(" \xE2\x97\x8F") : QString());
    sessionTabs_->setTabText(index, label);
    if (running && tabSpinnerTimer_ && !tabSpinnerTimer_->isActive()) {
        updateTabSpinners();
    } else if (!running) {
        sessionTabs_->setTabIcon(index, apptheme::icon(apptheme::workflowIcon(session.workflowId)));
    }
    QString tooltip = displayTitle
        + (running ? i18n::tr("（比较中）") : QString())
        + (session.locked ? i18n::tr("（已锁定）") : QString());
    if (!leftPathTip.isEmpty() || !rightPathTip.isEmpty()) {
        tooltip += QStringLiteral("\n");
        if (!leftPathTip.isEmpty()) tooltip += i18n::tr("左：") + QDir::toNativeSeparators(leftPathTip);
        if (!leftPathTip.isEmpty() && !rightPathTip.isEmpty()) tooltip += QStringLiteral("\n");
        if (!rightPathTip.isEmpty()) tooltip += i18n::tr("右：") + QDir::toNativeSeparators(rightPathTip);
    }
    if (!session.parentId.isEmpty()) {
        const int parentIdx = store_->sessionIndex(session.parentId);
        const QString parentTitle = parentIdx >= 0 ? store_->at(parentIdx).title : i18n::tr("文件夹比较");
        tooltip += i18n::tr(" — 来自 ") + parentTitle;
        if (!session.relPath.isEmpty()) tooltip += i18n::tr(" / ") + session.relPath;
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
            showStatus(i18n::tr("正在取消文本比较，取消完成后可再次关闭会话。"), 10000);
        }
        return;
    }
    if (TabSessionStore::pageHasUnsavedEdits(session)) {
        QMessageBox box(QMessageBox::Question, i18n::tr("关闭未保存会话"),
                        i18n::tr("该会话包含未保存的文本或字节修改。是否先保存再关闭？"),
                        QMessageBox::Save | QMessageBox::Yes | QMessageBox::No, this);
        box.setDefaultButton(QMessageBox::No);
        if (auto* btn = box.button(QMessageBox::Save)) btn->setText(i18n::tr("保存并关闭"));
        if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(i18n::tr("放弃并关闭"));
        if (auto* btn = box.button(QMessageBox::No)) btn->setText(i18n::tr("取消"));
        const int chosen = box.exec();
        if (chosen == QMessageBox::No) return;
        if (chosen == QMessageBox::Save && session.contract && !session.contract->saveUnsavedChanges()) return;
    } else if (TabSessionStore::hasBlockingParamDirty(session)
               && QMessageBox::question(this, i18n::tr("关闭未保存会话"),
                                        i18n::tr("该已保存会话包含未保存的参数修改。关闭并放弃这些修改吗？"),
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
    removeSessionTabAt(sessionTabs_, index);
    synchronizingSessionTabs_ = false;
    if (childNav_) childNav_->detachChildren(session.sessionId);
    if (externalChangeBanner_) externalChangeBanner_->clearSession(session.sessionId);
    if (fileWatchService_) fileWatchService_->unwatchSession(session.sessionId);
    liveWatchSuppressUntilMs_.remove(session.sessionId);
    pendingLiveChanges_.remove(session.sessionId);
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
    if (isVisible() && !suppressSingleCloseToast_) {
        showToast(i18n::tr("已关闭「%1」").arg(closedTitle), i18n::tr("撤销"),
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

void CompareWindow::closeSessionsBatch(const QStringList& sessionIds)
{
    if (sessionIds.isEmpty()) return;
    if (sessionIds.size() == 1) {
        const int idx = store_->sessionIndex(sessionIds.first());
        if (idx >= 0) closeSession(idx);
        return;
    }
    struct ClosedRecord {
        QString workflowId;
        QString title;
        QJsonObject state;
        QString savedPath;
        bool locked = false;
    };
    QVector<ClosedRecord> closed;
    suppressSingleCloseToast_ = true;
    for (const QString& sid : sessionIds) {
        const int cur = store_->sessionIndex(sid);
        if (cur < 0) continue;
        const auto& s = store_->at(cur);
        ClosedRecord rec{
            s.workflowId, s.title,
            TabSessionStore::workflowState(s.workflowId, s.page),
            s.savedPath, s.locked
        };
        closeSession(cur);
        if (store_->sessionIndex(sid) >= 0) {
            break; // User canceled or task still canceling
        }
        closed.append(std::move(rec));
    }
    suppressSingleCloseToast_ = false;
    if (isVisible() && !closed.isEmpty()) {
        const QString msg = (closed.size() == 1)
            ? i18n::tr("已关闭「%1」").arg(closed.first().title)
            : i18n::tr("已关闭 %1 个标签页").arg(closed.size());
        showToast(msg, i18n::tr("撤销全部"), [this, closed]() {
            for (const auto& rec : closed) {
                if (store_->count() >= TabSessionStore::kMaximumOpenSessions) break;
                QWidget* page = createWorkflowPage(rec.workflowId);
                if (!page) continue;
                QString err;
                if (auto* wf = workflowContract(page)) wf->restoreWorkflowSessionState(rec.state, &err);
                addSession(QUuid::createUuid().toString(QUuid::WithoutBraces), rec.workflowId,
                           rec.title, page, rec.state, true, rec.locked, rec.savedPath);
            }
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
    if (fileWatchService_) fileWatchService_->clear();
    liveWatchSuppressUntilMs_.clear();
    pendingLiveChanges_.clear();
    if (menuBinder_) menuBinder_->clearClassicMenuBar();
    for (const auto& session : store_->sessions()) {
        if (session.page) {
            workflowStack_->removeWidget(session.page);
            destroyDetachedPage(session.page, this);
        }
    }
    store_->clear();
    synchronizingSessionTabs_ = true;
    while (sessionTabs_->count() > 0) removeSessionTabAt(sessionTabs_, sessionTabs_->count() - 1);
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
        for (QWidget* w : page->findChildren<QWidget*>()) {
            if (w->property("bfcThemeAware").toBool()) w->update();
            else if (auto* iv = qobject_cast<QAbstractItemView*>(w)) if (iv->viewport()) iv->viewport()->update();
        }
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
    const QString homeTitle = i18n::tr("主页");
    const bool alreadyOnWorkbench = (workflowStack_->currentWidget() == workbenchPage_)
        && store_->activeSessionIndex() < 0
        && (!splitView_ || !splitView_->isSplitActive())
        && windowTitle() == homeTitle;
    if (alreadyOnWorkbench) {
        return;
    }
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
    setWindowTitle(homeTitle);
}
