#include "comparewindow.h"

#include "apptheme.h"
#include "dropoverlay.h"
#include "externalchangebanner.h"
#include "filewatchservice.h"
#include "folderchildnavigator.h"
#include "helpdialog.h"
#include "iworkflowpage.h"
#include "i18n.h"
#include "preferencesbus.h"
#include "sessiondefaults.h"
#include "sessionrecoverycontroller.h"
#include "settingsdialog.h"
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
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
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
#include <QProcess>
#include <QTimer>
#include <QUuid>

#ifdef Q_OS_WIN
#include <cwchar>
#include <qt_windows.h>
#include <windowsx.h>
#ifndef WM_DWMCOLORIZATIONCOLORCHANGED
#define WM_DWMCOLORIZATIONCOLORCHANGED 0x0320
#endif
#endif

namespace {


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
QStringList CompareWindow::allSessionFolders() const { return store_ ? store_->allSessionFolders() : QStringList{}; }
bool CompareWindow::createHomeSessionFolder(const QString& f, QString* e) { return store_ && store_->createSessionFolder(f, e); }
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
        if (TabSessionStore::taskRunning(session)) busyIndices.append(i);
        else if (busySpinnerSessionIds_.remove(session.sessionId)) {
            sessionTabs_->setTabIcon(i, apptheme::icon(apptheme::workflowIcon(session.workflowId)));
        }
    }
    const bool anyBusy = !busyIndices.isEmpty();
    auto* busyGate = findChild<workflowux::DelayedBusyController*>(QStringLiteral("bfcTabSpinnerBusyGate"), Qt::FindDirectChildrenOnly);
    if (!busyGate) {
        busyGate = new workflowux::DelayedBusyController(this, 150);
        busyGate->setObjectName(QStringLiteral("bfcTabSpinnerBusyGate"));
    }
    if (anyBusy && !busyGate->isActive()) {
        QPointer<CompareWindow> self(this);
        busyGate->start([self](bool visible) { if (self && visible) self->updateTabSpinners(); });
        return;
    }
    if (anyBusy && !busyGate->isBusyVisible()) return;
    if (!anyBusy) busyGate->stop();
    if (anyBusy) {
        tabSpinnerAngle_ = (tabSpinnerAngle_ + 36) % 360;
        const qreal dpr = devicePixelRatioF();
        QPixmap pm(qRound(14 * dpr), qRound(14 * dpr));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(apptheme::accentColor(apptheme::isDark()), 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(2.0, 2.0, 10.0, 10.0), -tabSpinnerAngle_ * 16, 250 * 16);
        p.end();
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

namespace {

bool confirmDirtySessionsBeforeClose(QWidget* parent, TabSessionStore* store)
{
    if (!store) return true;
    int dirtyCount = 0;
    bool hasUnsavedEdits = false;
    store->dirtySummary(&dirtyCount, &hasUnsavedEdits, nullptr);
    if (hasUnsavedEdits) {
        QMessageBox box(QMessageBox::Question, i18n::tr("关闭未保存会话"),
                        i18n::tr("当前有 %1 个未保存会话（含未保存的文本或字节修改）。是否先保存再关闭？").arg(qMax(1, dirtyCount)),
                        QMessageBox::Save | QMessageBox::Yes | QMessageBox::No, parent);
        box.setDefaultButton(QMessageBox::No);
        if (auto* btn = box.button(QMessageBox::Save)) btn->setText(i18n::tr("保存并关闭"));
        if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(i18n::tr("放弃并关闭"));
        if (auto* btn = box.button(QMessageBox::No)) btn->setText(i18n::tr("取消"));
        const int chosen = box.exec();
        if (chosen == QMessageBox::No) return false;
        if (chosen == QMessageBox::Save) {
            bool allSaved = true;
            for (const auto& s : store->sessions()) {
                if (s.contract && s.contract->hasUnsavedChanges() && !s.contract->saveUnsavedChanges()) allSaved = false;
            }
            if (!allSaved) return false;
        }
    } else if (dirtyCount > 0
               && QMessageBox::question(parent, i18n::tr("关闭未保存会话"),
                                        i18n::tr("当前有 %1 个未保存会话（参数或文本修改）。关闭并放弃这些修改吗？").arg(dirtyCount),
                                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return false;
    }
    return true;
}

} // namespace

void CompareWindow::closeEvent(QCloseEvent* event)
{
    if (losslessRestarting_) {
        // promptLosslessLanguageRestart() already confirmed dirty sessions, persisted
        // geometry/auto-session, and wrote the single prepareLosslessRestart() snapshot.
        closePending_ = false;
        QMainWindow::closeEvent(event);
        return;
    }
    if (store_->hasRunningTask()) {
        if (!closePending_) {
            const auto choice = QMessageBox::question(
                this, i18n::tr("比较仍在进行"), i18n::tr("当前比较尚未完成，关闭窗口将停止当前比较。要继续比较吗？"),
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
    if (!confirmDirtySessionsBeforeClose(this, store_)) {
        event->ignore();
        return;
    }
    if (QCoreApplication::applicationName().compare(QLatin1String("Compare"), Qt::CaseInsensitive) == 0) {
        settingsstore::writeMainWindowGeometry(saveGeometry());
    }
    if (recovery_) {
        recovery_->markCleanExit();
    }
    store_->saveAutoSession(workflowStack_);
    for (QDialog* childDlg : findChildren<QDialog*>(QString(), Qt::FindDirectChildrenOnly)) {
        if (childDlg && childDlg->isVisible()) {
            childDlg->close();
        }
    }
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
        if (msg->message == WM_ERASEBKGND) {
            if (HDC hdc = reinterpret_cast<HDC>(msg->wParam)) {
                RECT rc = {};
                if (GetClientRect(msg->hwnd, &rc)) {
                    const QColor bg = apptheme::tokens(apptheme::isDark()).canvas;
                    HBRUSH brush = CreateSolidBrush(RGB(bg.red(), bg.green(), bg.blue()));
                    if (brush) {
                        FillRect(hdc, &rc, brush);
                        DeleteObject(brush);
                    }
                }
            }
            *result = 1;
            return true;
        }
        if (msg->message == WM_DWMCOLORIZATIONCOLORCHANGED
            || (msg->message == WM_SETTINGCHANGE && msg->lParam != 0
                && wcscmp(reinterpret_cast<const wchar_t*>(msg->lParam), L"ImmersiveColorSet") == 0)) {
            if (!apptheme::isSyncingColorScheme()) {
                apptheme::invalidateSystemDarkCache();
                PreferencesBus::instance().notifyThemeChanged();
            }
            return false;
        }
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
    if (auto* existing = findChild<SettingsDialog*>(QString(), Qt::FindDirectChildrenOnly)) {
        existing->show();
        existing->raise();
        existing->activateWindow();
        return;
    }
    auto* dialog = new SettingsDialog(this);
    connect(dialog, &QDialog::accepted, this, [this]() { showStatus(i18n::tr("设置已保存并应用到所有窗口。"), 8000); });
    connect(dialog, &SettingsDialog::languageRestartRequested,
            this, &CompareWindow::promptLosslessLanguageRestart, Qt::QueuedConnection);
    dialog->show();
    apptheme::applyWindowFrame(dialog, apptheme::isDark());
}

void CompareWindow::promptLosslessLanguageRestart()
{
    if (QCoreApplication::applicationName().compare(QLatin1String("Compare"), Qt::CaseInsensitive) != 0) {
        showStatus(i18n::tr("界面语言已保存，将在下次启动时生效。"), 8000);
        return;
    }
    if (store_->hasRunningTask()) {
        QMessageBox::information(this, i18n::tr("比较仍在进行"),
                                 i18n::tr("界面语言已保存，下次重启后生效。"));
        return;
    }
    const QMessageBox::StandardButton choice = QMessageBox::question(
        this,
        i18n::tr("切换界面语言"),
        i18n::tr("界面语言已保存，需要重启程序以完整生效。\n\n是否立即无损重启？当前打开的标签页与工作区将在重启后自动恢复。"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::Yes);
    if (choice != QMessageBox::Yes) {
        showStatus(i18n::tr("界面语言已保存，下次重启后生效。"), 8000);
        return;
    }
    store_->captureState(store_->activeSessionIndex());
    // Confirm/save dirty sessions BEFORE writing auto-restore state or launching the replacement process.
    if (!confirmDirtySessionsBeforeClose(this, store_)) {
        showStatus(i18n::tr("界面语言已保存，下次重启后生效。"), 8000);
        return;
    }
    settingsstore::writeMainWindowGeometry(saveGeometry());
    store_->saveAutoSession(workflowStack_);
    if (recovery_) {
        recovery_->prepareLosslessRestart();
    }
    const QString exePath = QCoreApplication::applicationFilePath();
    if (!QProcess::startDetached(exePath, QStringList{QStringLiteral("--new-window")})) {
        settingsstore::writeAutoRestoreOnce(false);
        QMessageBox::warning(this, i18n::tr("切换界面语言"),
                             i18n::tr("未能自动重启程序，请手动关闭并重新启动 Compare。"));
        return;
    }
    losslessRestarting_ = true;
    for (QWidget* top : QApplication::topLevelWidgets()) {
        if (auto* otherWin = qobject_cast<CompareWindow*>(top); otherWin && otherWin != this) {
            if (otherWin->store_ && !otherWin->store_->hasRunningTask()) {
                int otherDirty = 0;
                otherWin->store_->dirtySummary(&otherDirty, nullptr, nullptr);
                if (otherDirty == 0) {
                    otherWin->losslessRestarting_ = true;
                    otherWin->close();
                }
            }
        }
    }
    close();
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

void CompareWindow::suppressLiveWatchBriefly(const QString& sessionId, qint64 durationMs)
{
    if (sessionId.isEmpty() || durationMs <= 0) return;
    liveWatchSuppressUntilMs_.insert(sessionId, QDateTime::currentMSecsSinceEpoch() + durationMs);
}

void CompareWindow::refreshExternalFileSnapshot(const QString& sessionId)
{
    if (!externalChangeBanner_ || sessionId.isEmpty()) return;
    const int idx = store_->sessionIndex(sessionId);
    if (idx < 0 || idx >= store_->count()) return;
    const auto& s = store_->at(idx);
    if (!s.page || TabSessionStore::taskRunning(s)) return;
    const QJsonObject st = TabSessionStore::workflowState(s.workflowId, s.page);
    const QStringList monitored = workflowfactory::monitoredSessionPaths(s.workflowId, st);
    externalChangeBanner_->recordSnapshot(sessionId, monitored);
    pendingLiveChanges_.remove(sessionId);
    if (fileWatchService_) {
        if (workflowfactory::supportsLiveWatch(s.workflowId)) {
            fileWatchService_->watchSession(sessionId, monitored);
        } else {
            fileWatchService_->unwatchSession(sessionId);
        }
    }
}

void CompareWindow::onLiveSessionPathsChanged(const QString& sessionId, const QStringList& changedPaths)
{
    if (sessionId.isEmpty() || changedPaths.isEmpty() || !externalChangeBanner_) return;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (liveWatchSuppressUntilMs_.value(sessionId, 0) > nowMs) {
        return;
    }
    const int idx = store_->sessionIndex(sessionId);
    if (idx < 0 || idx >= store_->count()) return;
    const auto& s = store_->at(idx);
    if (!s.page || TabSessionStore::taskRunning(s)) return;

    const bool isDirWorkflow = (s.workflowId == QLatin1String("folder")
                                || s.workflowId == QLatin1String("folder_merge"));
    if (!isDirWorkflow && !externalChangeBanner_->hasActualFileChanges(sessionId)) {
        return;
    }

    const bool hasUnsaved = TabSessionStore::pageHasUnsavedEdits(s);
    const bool isVisibleSession = isOnWorkflowPage()
        && (idx == store_->activeSessionIndex()
            || (splitView_ && splitView_->isSplitActive()
                && splitView_->secondarySessionId() == sessionId));

    if (!hasUnsaved && settingsstore::readAutoReloadExternalChanges()) {
        pendingLiveChanges_.remove(sessionId);
        suppressLiveWatchBriefly(sessionId, 800);
        refreshExternalFileSnapshot(sessionId);
        if (startWorkflowCompare(s.page) && isVisibleSession) {
            showStatus(isDirWorkflow
                           ? i18n::tr("检测到文件夹外部变化，已自动刷新。")
                           : i18n::tr("检测到文件外部变化，已自动重新加载。"),
                       4000);
        }
        return;
    }

    if (!isVisibleSession) {
        pendingLiveChanges_.insert(sessionId, changedPaths);
        return;
    }

    pendingLiveChanges_.remove(sessionId);
    if (!isDirWorkflow) {
        const QJsonObject st = TabSessionStore::workflowState(s.workflowId, s.page);
        if (externalChangeBanner_->checkSession(
                sessionId,
                workflowfactory::monitoredSessionPaths(s.workflowId, st),
                hasUnsaved)) {
            return;
        }
    }
    externalChangeBanner_->notifyLiveChanges(sessionId, changedPaths, hasUnsaved);
}

bool CompareWindow::checkActiveExternalChanges()
{
    if (!externalChangeBanner_ || !isOnWorkflowPage()) return false;
    auto checkIdx = [this](int idx) -> bool {
        if (idx < 0 || idx >= store_->count()) return false;
        const auto& s = store_->at(idx);
        if (!s.page || TabSessionStore::taskRunning(s)) return false;
        const bool hasUnsaved = TabSessionStore::pageHasUnsavedEdits(s);
        if (pendingLiveChanges_.contains(s.sessionId)) {
            const QStringList pending = pendingLiveChanges_.take(s.sessionId);
            if (externalChangeBanner_->notifyLiveChanges(s.sessionId, pending, hasUnsaved)) {
                return true;
            }
        }
        const QJsonObject st = TabSessionStore::workflowState(s.workflowId, s.page);
        return externalChangeBanner_->checkSession(
            s.sessionId,
            workflowfactory::monitoredSessionPaths(s.workflowId, st),
            hasUnsaved);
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
    if (applyingStyle_) return;
    applyingStyle_ = true;
    struct Guard { bool& f; ~Guard() { f = false; } } guard{applyingStyle_};

    const bool dark = apptheme::isDark();
    if (menuBinder_) menuBinder_->applyClassicMenuVisibility();
    const quint64 ver = apptheme::styleVersion();
    const bool appReady = qApp && qApp->property("bfcAppliedQssDark").isValid()
        && qApp->property("bfcAppliedQssDark").toBool() == dark
        && qApp->property("bfcAppliedQssVersion").toULongLong() == ver
        && !qApp->styleSheet().isEmpty();
    if (lastAppliedDark_ == (dark ? 1 : 0) && lastAppliedStyleVersion_ == ver && appReady) {
        emit themeChanged();
        return;
    }

    const bool prevUpdates = updatesEnabled();
    if (prevUpdates) setUpdatesEnabled(false);
    struct UpdatesRestorer { QWidget* w; bool on; ~UpdatesRestorer() { if (on) { w->setUpdatesEnabled(true); w->update(); } } } ur{this, prevUpdates};

    lastAppliedDark_ = dark ? 1 : 0;
    lastAppliedStyleVersion_ = ver;
    if (qApp) apptheme::applyThemeToApplication(*qApp, dark);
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
    for (QWidget* w : findChildren<QWidget*>()) {
        if (!w->isVisible()) continue;
        if (w->property("bfcThemeAware").toBool()) w->update();
        else if (auto* iv = qobject_cast<QAbstractItemView*>(w)) if (iv->viewport()) iv->viewport()->update();
    }
    emit themeChanged();
}
