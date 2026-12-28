#include "comparewindow.h"

#include "apptheme.h"
#include "dropoverlay.h"
#include "externalchangebanner.h"
#include "folderchildnavigator.h"
#include "helpdialog.h"
#include "iworkflowpage.h"
#include "preferencesbus.h"
#include "sessiondefaults.h"
#include "settingsdialog.h"
#include "settingsstore.h"
#include "splitsessionview.h"
#include "tabsessionstore.h"
#include "titlebar.h"
#include "toastwidget.h"
#include "windowdroprouter.h"
#include "windowmenuactionbinder.h"
#include "workflowfactory.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPixmapCache>
#include <QShowEvent>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabBar>
#include <QTimer>
#include <QUuid>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <windowsx.h>
#endif

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

IWorkflowPage* workflowContract(QWidget* page)
{
    return page ? dynamic_cast<IWorkflowPage*>(page) : nullptr;
}

} // namespace

QVariantList CompareWindow::savedSessionEntries(bool allowDiskRead) const
{
    return store_->savedSessionEntries(allowDiskRead);
}
QVariantList CompareWindow::savedEntries() const { return store_->savedEntries(); }
bool CompareWindow::isDarkTheme() const { return apptheme::isDark(); }
QString CompareWindow::themeMode() const { return apptheme::modeKey(apptheme::currentMode()); }
void CompareWindow::setThemeMode(const QString& mode)
{
    apptheme::setMode(apptheme::parseMode(mode));
    PreferencesBus::instance().notifyThemeChanged();
}
void CompareWindow::openCmdPalette() { showCmdPalette(); }
void CompareWindow::showCmdPalette() { if (menuBinder_) menuBinder_->openCmdPalette(isOnWorkflowPage()); }
bool CompareWindow::openStartupArguments(const QStringList& args) { return dropRouter_ && dropRouter_->openStartupArguments(args); }
bool CompareWindow::openExplorerComparison(const QStringList& paths) { return dropRouter_ && dropRouter_->openExplorerComparison(paths); }
bool CompareWindow::isActiveWorkflowBusy() const { return store_ && store_->hasRunningTask(); }
void CompareWindow::resetToWorkbenchForHarness()
{
    if (store_) {
        store_->cancelAllTasks();
    }
    clearOpenSessions();
    showWorkbench();
}
void CompareWindow::openDroppedUrls(const QVariantList& urls) { if (dropRouter_) dropRouter_->handleDrop(urls, this, this, workflowStack_); }
bool CompareWindow::renameSavedSession(int i, const QString& t, QString* e) { return store_->renameSavedSession(i, t, e); }
bool CompareWindow::removeSavedSession(int i, QString* e) { return store_->removeSavedSession(i, e); }
bool CompareWindow::lockSaved(int i, bool l, QString* e) { return store_->lockSaved(i, l, e); }
void CompareWindow::setHomeSessionFolder(int i, const QString& f) { store_->setHomeSessionFolder(i, f); }
void CompareWindow::togglePinHomeSession(int i) { store_->togglePinHomeSession(i); }

void CompareWindow::dragEnterEvent(QDragEnterEvent* e) { if (dropRouter_) dropRouter_->handleDragEnterEvent(this, workflowStack_, dropOverlay_, e); }
void CompareWindow::dragMoveEvent(QDragMoveEvent* e) { if (dropRouter_) dropRouter_->handleDragMoveEvent(this, workflowStack_, dropOverlay_, e); }
void CompareWindow::dragLeaveEvent(QDragLeaveEvent* e) { if (dropOverlay_) dropOverlay_->hideOverlay(); QMainWindow::dragLeaveEvent(e); }
void CompareWindow::dropEvent(QDropEvent* e) { if (dropRouter_) dropRouter_->handleDropEvent(this, workflowStack_, dropOverlay_, e); }

bool CompareWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == sessionTabs_ && event) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::MiddleButton) {
                const int idx = sessionTabs_->tabAt(me->position().toPoint());
                if (idx >= 0) { closeSession(idx); return true; }
            } else if (me->button() == Qt::LeftButton) {
                tabTearIndex_ = sessionTabs_->tabAt(me->position().toPoint());
                tabTearPressPos_ = me->globalPosition().toPoint();
                tabTearDragging_ = (tabTearIndex_ >= 0);
            }
        } else if (event->type() == QEvent::MouseMove && tabTearDragging_) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (!(me->buttons() & Qt::LeftButton)) tabTearDragging_ = false;
            else {
                const QPoint gp = me->globalPosition().toPoint();
                const QRect barGlobal(sessionTabs_->mapToGlobal(QPoint(0, 0)), sessionTabs_->size());
                if (gp.y() > barGlobal.bottom() + 36 || gp.y() < barGlobal.top() - 36) {
                    const int idx = tabTearIndex_;
                    tabTearDragging_ = false;
                    tabTearIndex_ = -1;
                    detachSessionToNewWindow(idx, gp);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            tabTearDragging_ = false;
            tabTearIndex_ = -1;
        }
    }
    if (!event) return QMainWindow::eventFilter(watched, event);
    const QEvent::Type evType = event->type();
    if (evType != QEvent::DragEnter && evType != QEvent::DragMove
        && evType != QEvent::Drop && evType != QEvent::DragLeave) {
        return QMainWindow::eventFilter(watched, event);
    }
    QWidget* target = qobject_cast<QWidget*>(watched);
    if (!target) return QMainWindow::eventFilter(watched, event);
    QWidget* owner = target;
    while (owner && owner != this) owner = owner->parentWidget();
    if (owner != this) return QMainWindow::eventFilter(watched, event);
    if (dropRouter_ && dropRouter_->handleWidgetDragDropFilter(target, this, workflowStack_, dropOverlay_, event)) {
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}

void CompareWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    if (toastWidget_ && toastWidget_->isVisible()) toastWidget_->reposition();
    if (dropOverlay_ && dropOverlay_->isVisible()) {
        if (splitView_) {
            dropOverlay_->setGeometry(splitView_->geometry());
        } else if (dropOverlay_->parentWidget()) {
            dropOverlay_->setGeometry(dropOverlay_->parentWidget()->rect());
        }
    }
}

void CompareWindow::showToast(const QString& message, const QString& actionText, std::function<void()> onAction)
{
    if (toastWidget_) toastWidget_->showMessage(message, actionText, std::move(onAction));
}

void CompareWindow::updateTabSpinners()
{
    if (!sessionTabs_) return;
    QVector<int> busyIndices;
    for (int i = 0; i < store_->count() && i < sessionTabs_->count(); ++i) {
        const auto& session = store_->at(i);
        if (TabSessionStore::taskRunning(session)) {
            busyIndices.append(i);
        } else if (busySpinnerSessionIds_.remove(session.sessionId)) {
            sessionTabs_->setTabIcon(i, apptheme::icon(apptheme::workflowIcon(session.workflowId)));
        }
    }
    const bool anyBusy = !busyIndices.isEmpty();
    auto* busyGate = findChild<workflowux::DelayedBusyController*>(
        QStringLiteral("bfcTabSpinnerBusyGate"), Qt::FindDirectChildrenOnly);
    if (!busyGate) {
        busyGate = new workflowux::DelayedBusyController(this, 150);
        busyGate->setObjectName(QStringLiteral("bfcTabSpinnerBusyGate"));
    }
    if (anyBusy && !busyGate->isActive()) {
        QPointer<CompareWindow> self(this);
        busyGate->start([self](bool visible) {
            if (self && visible) self->updateTabSpinners();
        });
        return;
    }
    if (anyBusy && !busyGate->isBusyVisible()) {
        return;
    }
    if (!anyBusy) {
        busyGate->stop();
    }
    if (anyBusy) {
        tabSpinnerAngle_ = (tabSpinnerAngle_ + 36) % 360;
        const qreal dpr = devicePixelRatioF();
        QPixmap pm(qRound(14 * dpr), qRound(14 * dpr));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        {
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(apptheme::accentColor(apptheme::isDark()), 2.0, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(QRectF(2.0, 2.0, 10.0, 10.0), -tabSpinnerAngle_ * 16, 250 * 16);
        }
        const QIcon spinIcon(pm);
        for (int idx : busyIndices) {
            busySpinnerSessionIds_.insert(store_->at(idx).sessionId);
            sessionTabs_->setTabIcon(idx, spinIcon);
        }
    } else {
        busySpinnerSessionIds_.clear();
    }
    if (tabSpinnerTimer_) {
        if (anyBusy && !tabSpinnerTimer_->isActive()) tabSpinnerTimer_->start();
        else if (!anyBusy && tabSpinnerTimer_->isActive()) tabSpinnerTimer_->stop();
    }
}

void CompareWindow::closeEvent(QCloseEvent* event)
{
    if (store_->hasRunningTask()) {
        if (!closePending_) {
            const auto choice = QMessageBox::question(
                this, text("比较仍在进行"), text("当前比较尚未完成，关闭窗口将停止当前比较。要继续比较吗？"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (choice == QMessageBox::Yes) { event->ignore(); return; }
            closePending_ = true;
        }
        store_->cancelAllTasks();
        event->ignore();
        QTimer::singleShot(100, this, &CompareWindow::finishClose);
        return;
    }
    closePending_ = false;
    store_->captureState(store_->activeSessionIndex());
    int dirtyCount = 0;
    bool hasUnsavedEdits = false;
    store_->dirtySummary(&dirtyCount, &hasUnsavedEdits, nullptr);
    if (hasUnsavedEdits) {
        QMessageBox box(QMessageBox::Question, text("关闭未保存会话"),
                        text("当前有 %1 个未保存会话（含未保存的文本或字节修改）。是否先保存再关闭？").arg(qMax(1, dirtyCount)),
                        QMessageBox::Save | QMessageBox::Yes | QMessageBox::No, this);
        box.setDefaultButton(QMessageBox::No);
        if (auto* btn = box.button(QMessageBox::Save)) btn->setText(text("保存并关闭"));
        if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(text("放弃并关闭"));
        if (auto* btn = box.button(QMessageBox::No)) btn->setText(text("取消"));
        const int chosen = box.exec();
        if (chosen == QMessageBox::No) { event->ignore(); return; }
        if (chosen == QMessageBox::Save) {
            bool allSaved = true;
            for (const auto& s : store_->sessions()) {
                if (s.contract && s.contract->hasUnsavedChanges() && !s.contract->saveUnsavedChanges()) allSaved = false;
            }
            if (!allSaved) { event->ignore(); return; }
        }
    } else if (dirtyCount > 0
               && QMessageBox::question(this, text("关闭未保存会话"),
                                        text("当前有 %1 个未保存会话（参数或文本修改）。关闭并放弃这些修改吗？").arg(dirtyCount),
                                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        event->ignore();
        return;
    }
    if (QCoreApplication::applicationName().compare(QLatin1String("Compare"), Qt::CaseInsensitive) == 0) {
        settingsstore::writeMainWindowGeometry(saveGeometry());
    }
    store_->saveAutoSession(workflowStack_);
    QMainWindow::closeEvent(event);
}

void CompareWindow::ensureNativeFrame()
{
#ifdef Q_OS_WIN
    if (!testAttribute(Qt::WA_WState_Created) || QGuiApplication::platformName() != QLatin1String("windows")) return;
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!hwnd) return;
    if (!nativeStyleApplied_) {
        const LONG_PTR cur = GetWindowLongPtrW(hwnd, GWL_STYLE);
        const LONG_PTR wanted = cur | WS_CAPTION | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_SYSMENU;
        if (wanted != cur) {
            SetWindowLongPtrW(hwnd, GWL_STYLE, wanted);
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        nativeStyleApplied_ = true;
    }
    apptheme::applyMainChrome(this, apptheme::isDark());
#endif
}

bool CompareWindow::event(QEvent* event)
{
    const bool handled = QMainWindow::event(event);
    if (event && event->type() == QEvent::WinIdChange) { nativeStyleApplied_ = false; ensureNativeFrame(); }
    return handled;
}

void CompareWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (!event) return;
    if (event->type() == QEvent::WindowStateChange && titleBar_) titleBar_->setMaximized(isMaximized());
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && externalCheckTimer_) {
        externalCheckTimer_->start();
    }
}

bool CompareWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result)
{
#ifdef Q_OS_WIN
    if (eventType == QByteArrayLiteral("windows_generic_MSG")
        && QGuiApplication::platformName() == QLatin1String("windows") && message && result) {
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == WM_NCCALCSIZE) {
            if (msg->wParam == TRUE && IsZoomed(msg->hwnd)) {
                MONITORINFO mi = {};
                mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
                    reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam)->rgrc[0] = mi.rcWork;
                }
            }
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCHITTEST) {
            RECT wr = {};
            if (!GetWindowRect(msg->hwnd, &wr)) return false;
            const int x = GET_X_LPARAM(msg->lParam), y = GET_Y_LPARAM(msg->lParam);
            if (!IsZoomed(msg->hwnd)) {
                const int border = qMax(5, qRound(6.0 * devicePixelRatioF()));
                const bool onL = x >= wr.left && x < wr.left + border, onR = x <= wr.right && x > wr.right - border;
                const bool onT = y >= wr.top && y < wr.top + border, onB = y <= wr.bottom && y > wr.bottom - border;
                if (onT && onL) { *result = HTTOPLEFT; return true; }
                if (onT && onR) { *result = HTTOPRIGHT; return true; }
                if (onB && onL) { *result = HTBOTTOMLEFT; return true; }
                if (onB && onR) { *result = HTBOTTOMRIGHT; return true; }
                if (onL) { *result = HTLEFT; return true; }
                if (onR) { *result = HTRIGHT; return true; }
                if (onT) { *result = HTTOP; return true; }
                if (onB) { *result = HTBOTTOM; return true; }
            }
            const int physW = wr.right - wr.left, physH = wr.bottom - wr.top;
            if (titleBar_ && titleBar_->isVisible() && physW > 0 && physH > 0) {
                const QPoint bp = titleBar_->mapFrom(this, QPoint(
                    qRound(double(x - wr.left) * double(width()) / double(physW)),
                    qRound(double(y - wr.top) * double(height()) / double(physH))));
                const auto zone = titleBar_->hitTestLocal(bp);
                if (zone == TitleBar::HitZone::MaxButton) { *result = HTMAXBUTTON; return true; }
                if (zone == TitleBar::HitZone::Caption) { *result = HTCAPTION; return true; }
            }
            *result = HTCLIENT;
            return true;
        }
        if (msg->message == WM_NCMOUSEMOVE) {
            if (titleBar_) titleBar_->setMaxHovered(msg->wParam == HTMAXBUTTON);
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_NONCLIENT | TME_LEAVE, msg->hwnd, 0};
            TrackMouseEvent(&tme);
            return false;
        }
        if (msg->message == WM_NCMOUSELEAVE) {
            if (titleBar_) { titleBar_->setMaxHovered(false); titleBar_->setMaxPressed(false); }
            return false;
        }
        if (msg->message == WM_NCLBUTTONDOWN && msg->wParam == HTMAXBUTTON) {
            if (titleBar_) titleBar_->setMaxPressed(true);
            *result = 0; return true;
        }
        if (msg->message == WM_NCLBUTTONUP && msg->wParam == HTMAXBUTTON) {
            if (titleBar_) { titleBar_->setMaxPressed(false); titleBar_->setMaxHovered(false); }
            isMaximized() ? showNormal() : showMaximized();
            *result = 0; return true;
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

void CompareWindow::syncMenus()
{
    if (menuBinder_) menuBinder_->syncMenus(workflowStack_ ? workflowStack_->currentWidget() : nullptr, workbenchPage_, titleBar_);
}

QLabel* CompareWindow::activeStatusLabel() const
{
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    if (!current || current == workbenchPage_) return nullptr;
    for (QLabel* label : current->findChildren<QLabel*>()) {
        if (label->property("statusRole").toBool()) return label;
    }
    return nullptr;
}

void CompareWindow::showStatus(const QString& message, int timeoutMs)
{
    if (statusRestoreTimer_) statusRestoreTimer_->stop();
    if (QLabel* label = activeStatusLabel()) {
        statusBar()->clearMessage();
        statusBar()->setMaximumHeight(0);
        statusBar()->hide();
        if (savedStatusLabel_ != label) { savedStatusLabel_ = label; savedStatusText_ = label->text(); }
        transientStatusText_ = message;
        label->setText(message);
        if (timeoutMs > 0 && statusRestoreTimer_) statusRestoreTimer_->start(timeoutMs);
        return;
    }
    savedStatusLabel_.clear();
    transientStatusText_.clear();
    statusBar()->showMessage(message, timeoutMs);
}

void CompareWindow::clearStatus()
{
    if (statusRestoreTimer_) statusRestoreTimer_->stop();
    if (savedStatusLabel_) {
        if (!transientStatusText_.isEmpty() && savedStatusLabel_->text() == transientStatusText_) {
            savedStatusLabel_->setText(savedStatusText_);
        }
        savedStatusLabel_.clear();
    }
    transientStatusText_.clear();
    statusBar()->clearMessage();
    statusBar()->setMaximumHeight(0);
    statusBar()->hide();
}

void CompareWindow::showSettings()
{
    auto* dialog = new SettingsDialog(this);
    connect(dialog, &QDialog::accepted, this, [this]() { showStatus(text("设置已保存并应用到所有窗口。"), 8000); });
    dialog->show();
    apptheme::applyWindowFrame(dialog, apptheme::isDark());
}

void CompareWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    ensureNativeFrame();
    if (titleBar_) titleBar_->setMaximized(isMaximized());
    if (!postFirstFrameDone_) {
        QTimer::singleShot(0, this, &CompareWindow::runPostFirstFrameInit);
    }
}

void CompareWindow::scheduleExternalFileSnapshot(const QString& sessionId)
{
    if (!externalChangeBanner_ || sessionId.isEmpty()) return;
    pendingExternalSnapshotIds_.insert(sessionId);
    if (externalSnapshotTimer_) externalSnapshotTimer_->start();
}

void CompareWindow::refreshExternalFileSnapshot(const QString& sessionId)
{
    if (!externalChangeBanner_ || sessionId.isEmpty()) return;
    const int idx = store_->sessionIndex(sessionId);
    if (idx < 0 || idx >= store_->count()) return;
    const auto& s = store_->at(idx);
    if (!s.page || TabSessionStore::taskRunning(s)) return;
    const QJsonObject st = TabSessionStore::workflowState(s.workflowId, s.page);
    externalChangeBanner_->recordSnapshot(sessionId, workflowfactory::monitoredSessionPaths(s.workflowId, st));
}

bool CompareWindow::checkActiveExternalChanges()
{
    if (!externalChangeBanner_ || !isOnWorkflowPage()) return false;
    auto checkIdx = [this](int idx) -> bool {
        if (idx < 0 || idx >= store_->count()) return false;
        const auto& s = store_->at(idx);
        if (!s.page || TabSessionStore::taskRunning(s)) return false;
        const QJsonObject st = TabSessionStore::workflowState(s.workflowId, s.page);
        return externalChangeBanner_->checkSession(
            s.sessionId,
            workflowfactory::monitoredSessionPaths(s.workflowId, st),
            TabSessionStore::pageHasUnsavedEdits(s));
    };
    if (checkIdx(store_->activeSessionIndex())) return true;
    if (splitView_ && splitView_->isSplitActive()) {
        const int secIdx = store_->sessionIndex(splitView_->secondarySessionId());
        if (secIdx >= 0 && secIdx != store_->activeSessionIndex() && checkIdx(secIdx)) {
            return true;
        }
    }
    return false;
}

void CompareWindow::applyPreferencesToVisiblePages()
{
    QWidget* activePage = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    const QString secondaryId = (splitView_ && splitView_->isSplitActive())
        ? splitView_->secondarySessionId()
        : QString();
    for (const auto& entry : store_->sessions()) {
        if (!entry.contract || !entry.page) continue;
        if (entry.page == activePage || (!secondaryId.isEmpty() && entry.sessionId == secondaryId)) {
            entry.page->setProperty("bfcPrefsDirty", false);
            entry.contract->applyPreferences();
        } else {
            entry.page->setProperty("bfcPrefsDirty", true);
        }
    }
}

void CompareWindow::applyStyle()
{
    if (applyingStyle_) {
        return;
    }
    struct ApplyGuard {
        bool& active;
        explicit ApplyGuard(bool& flag) : active(flag) { active = true; }
        ~ApplyGuard() { active = false; }
    } guard(applyingStyle_);

    const bool dark = apptheme::isDark();
    const quint64 ver = apptheme::styleVersion();
    const bool appAlreadyApplied = qApp
        && qApp->property("bfcAppliedQssDark").isValid()
        && qApp->property("bfcAppliedQssDark").toBool() == dark
        && qApp->property("bfcAppliedQssVersion").toULongLong() == ver
        && !qApp->styleSheet().isEmpty();
    if (lastAppliedDark_ == (dark ? 1 : 0)
        && lastAppliedStyleVersion_ == ver
        && appAlreadyApplied) {
        emit themeChanged();
        return;
    }

    struct ScopedUpdatesGuard {
        QWidget* widget = nullptr;
        bool prev = true;
        explicit ScopedUpdatesGuard(QWidget* w) : widget(w), prev(w ? w->updatesEnabled() : true)
        {
            if (widget && prev) {
                widget->setUpdatesEnabled(false);
            }
        }
        ~ScopedUpdatesGuard()
        {
            if (widget && prev) {
                widget->setUpdatesEnabled(true);
                widget->update();
            }
        }
    } updatesGuard(this);

    lastAppliedDark_ = dark ? 1 : 0;
    lastAppliedStyleVersion_ = ver;
    QPixmapCache::clear();
    if (qApp) {
        apptheme::applyThemeToApplication(*qApp, dark);
    }
    ensureNativeFrame();
    apptheme::refreshTopLevelFrames(dark);
    if (titleBar_) { titleBar_->setDark(dark); titleBar_->setMaximized(isMaximized()); }
    if (splitView_) splitView_->applyTheme();
    if (sessionTabs_) {
        for (int i = 0; i < sessionTabs_->count(); ++i) {
            if (i < store_->count() && !TabSessionStore::taskRunning(store_->at(i))) {
                sessionTabs_->setTabIcon(i, apptheme::icon(apptheme::workflowIcon(store_->at(i).workflowId)));
            }
            if (QWidget* btn = sessionTabs_->tabButton(i, QTabBar::RightSide)) btn->update();
        }
        sessionTabs_->update();
    }
    applyPreferencesToVisiblePages();
    if (menuBinder_) menuBinder_->applyPreferences();
    for (QWidget* w : findChildren<QWidget*>()) {
        if (!w->isVisible()) continue;
        if (w->property("bfcThemeAware").toBool()) {
            w->update();
        } else if (auto* iv = qobject_cast<QAbstractItemView*>(w)) {
            if (iv->viewport()) iv->viewport()->update();
        }
    }
    emit themeChanged();
}

bool CompareWindow::openRoutedFiles(const QString& leftPath, const QString& rightPath,
                                    const QString& sourceName, const QString& parentId,
                                    const QString& relPath)
{
    const auto finishChild = [this, &parentId, &relPath, &leftPath, &rightPath]() {
        if (!parentId.isEmpty() && childNav_) {
            childNav_->bindChild(store_->activeSessionIndex(), parentId, relPath, leftPath, rightPath);
        }
    };
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const QString workflowId = FolderChildNavigator::routeForFiles(leftPath, rightPath);
    if (singleSide) {
        const bool isRight = leftPath.isEmpty();
        const QString& targetPath = isRight ? rightPath : leftPath;
        const QString targetWf = (workflowId == QLatin1String(workflowid::kText) || workflowId == QLatin1String(workflowid::kImage))
            ? workflowId : workflowid::id(workflowid::kBinary);
        openSession(targetWf);
        if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
            wf->previewWorkflowSingleSide(isRight, targetPath);
            finishChild();
            if (targetWf == QLatin1String(workflowid::kBinary)) wf->setDropStatus(text("已从") + sourceName + text("打开单侧二进制预览。"));
            else showStatus(text("已从") + sourceName + (targetWf == QLatin1String(workflowid::kText) ? text("打开单侧文本内容预览。") : text("打开单侧图像预览。")), 6000);
            return true;
        }
        return false;
    }
    if (workflowId != QLatin1String(workflowid::kBinary)) {
        openSession(workflowId);
        if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
            if (wf->openWorkflowPair(leftPath, rightPath, true)) {
                finishChild();
                showStatus(text("已从") + sourceName + text("按类型自动打开两个文件并开始比较。"), 6000);
                return true;
            }
        }
    }
    openSession(QStringLiteral("binary"));
    if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
        finishChild();
        wf->setDropStatus(text("已从") + sourceName + text("载入两个文件，正在自动比较。"));
        wf->openWorkflowPair(leftPath, rightPath, true);
        return true;
    }
    return false;
}

void CompareWindow::openFolderFiles(const QString& leftPath, const QString& rightPath)
{
    QWidget* folderWidget = qobject_cast<QWidget*>(sender());
    if (!FolderChildNavigator::folderHost(folderWidget) && workflowStack_) folderWidget = workflowStack_->currentWidget();
    auto* folder = FolderChildNavigator::folderHost(folderWidget);
    QString parentId, relPath;
    if (folder && folderWidget) {
        parentId = store_->findSessionIdByPage(folderWidget);
        relPath = folder->findChildByPaths(leftPath, rightPath).relPath;
    }
    if (relPath.isEmpty()) relPath = QFileInfo(!leftPath.isEmpty() ? leftPath : rightPath).fileName();
    if (!parentId.isEmpty() && !relPath.isEmpty()) {
        const int existing = store_->childIndex(parentId, relPath);
        if (existing >= 0) {
            activateSession(existing);
            showStatus(text("已切换到已打开的子会话：%1").arg(store_->at(existing).title), 5000);
            return;
        }
    }
    openRoutedFiles(leftPath, rightPath, text("文件夹比较"), parentId, relPath);
}

void CompareWindow::openFolderAsText(const QString& leftPath, const QString& rightPath)
{
    QWidget* folderWidget = qobject_cast<QWidget*>(sender());
    if (!FolderChildNavigator::folderHost(folderWidget) && workflowStack_) folderWidget = workflowStack_->currentWidget();
    auto* folder = FolderChildNavigator::folderHost(folderWidget);
    QString parentId, relPath;
    if (folder && folderWidget) {
        parentId = store_->findSessionIdByPage(folderWidget);
        relPath = folder->findChildByPaths(leftPath, rightPath).relPath;
    }
    if (relPath.isEmpty()) relPath = QFileInfo(!leftPath.isEmpty() ? leftPath : rightPath).fileName();
    openSession(QStringLiteral("text"));
    auto* wf = workflowContract(workflowStack_->currentWidget());
    if (!wf) return;
    if (leftPath.isEmpty() != rightPath.isEmpty()) {
        const bool isRight = leftPath.isEmpty();
        wf->previewWorkflowSingleSide(isRight, isRight ? rightPath : leftPath);
    } else {
        wf->openWorkflowPair(leftPath, rightPath, true);
    }
    if (!parentId.isEmpty() && childNav_) childNav_->bindChild(store_->activeSessionIndex(), parentId, relPath, leftPath, rightPath);
}

void CompareWindow::openArchiveFiles(const QString& leftPath, const QString& rightPath)
{
    openRoutedFiles(leftPath, rightPath, text("压缩包比较"));
}

void CompareWindow::openTextOffsets(const QString& leftPath, const QString& rightPath,
                                    quint64 offsetA, quint64 offsetB)
{
    openSession(QStringLiteral("binary"));
    if (auto* bin = dynamic_cast<IBinaryOffsetPage*>(workflowStack_->currentWidget())) {
        bin->openWorkflowAtOffsets(leftPath, rightPath, offsetA, offsetB);
    }
}
