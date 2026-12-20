#include "comparewindow_internal.h"
#include "dropoverlay.h"
#include "toastwidget.h"
#include "workflowrouter.h"

#include <QPainter>
#include <QPen>

using namespace comparewindow_detail;

bool CompareWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == sessionTabs_ && event) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::MiddleButton) {
                const int idx = sessionTabs_->tabAt(me->position().toPoint());
                if (idx >= 0) {
                    closeSession(idx);
                    return true;
                }
            } else if (me->button() == Qt::LeftButton) {
                tabTearIndex_ = sessionTabs_->tabAt(me->position().toPoint());
                tabTearPressPos_ = me->globalPosition().toPoint();
                tabTearDragging_ = (tabTearIndex_ >= 0);
            }
        } else if (event->type() == QEvent::MouseMove && tabTearDragging_) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (!(me->buttons() & Qt::LeftButton)) {
                tabTearDragging_ = false;
            } else {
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
    QWidget* target = qobject_cast<QWidget*>(watched);
    if (!target || !event) {
        return QMainWindow::eventFilter(watched, event);
    }
    QWidget* owner = target;
    while (owner && owner != this) {
        owner = owner->parentWidget();
    }
    if (owner != this) {
        return QMainWindow::eventFilter(watched, event);
    }

    IWorkflowPage* wfPage = dropWorkflowPage(target, this);
    if (!wfPage && workflowStack_) {
        wfPage = workflowContract(workflowStack_->currentWidget());
    }

    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove ||
        event->type() == QEvent::Drop) {
        auto* drop = static_cast<QDropEvent*>(event);
        if (drop->mimeData()->hasUrls() && wfPage && wfPage->rejectBusyDrop()) {
            drop->ignore();
            return true;
        }
    }

    if (event->type() == QEvent::DragEnter) {
        QDragEnterEvent* drag = static_cast<QDragEnterEvent*>(event);
        if (drag->mimeData()->hasUrls()) {
            drag->acceptProposedAction();
            if (dropOverlay_ && workflowStack_) {
                const QPoint local = workflowStack_->mapFromGlobal(
                    target->mapToGlobal(drag->position().toPoint()));
                dropOverlay_->showForPosition(local, drag->mimeData()->urls().size());
            }
            showStatus(text("可以在当前页面释放本地文件或文件夹。"));
            return true;
        }
    } else if (event->type() == QEvent::DragMove) {
        QDragMoveEvent* drag = static_cast<QDragMoveEvent*>(event);
        if (drag->mimeData()->hasUrls()) {
            drag->acceptProposedAction();
            if (dropOverlay_ && workflowStack_) {
                const QPoint local = workflowStack_->mapFromGlobal(
                    target->mapToGlobal(drag->position().toPoint()));
                dropOverlay_->showForPosition(local, drag->mimeData()->urls().size());
            }
            showStatus(text("松开以载入比较输入。"));
            return true;
        }
    } else if (event->type() == QEvent::Drop) {
        QDropEvent* drop = static_cast<QDropEvent*>(event);
        if (dropOverlay_) dropOverlay_->hideOverlay();
        if (drop->mimeData()->hasUrls()) {
            QVariantList urls;
            for (const QUrl& url : drop->mimeData()->urls()) {
                urls.append(QVariant::fromValue(url));
            }
            handleDrop(urls, target, drop->position());
            drop->acceptProposedAction();
            return true;
        }
    } else if (event->type() == QEvent::DragLeave) {
        if (dropOverlay_) dropOverlay_->hideOverlay();
        clearStatus();
    }
    return QMainWindow::eventFilter(watched, event);
}

void CompareWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    if (toastWidget_ && toastWidget_->isVisible()) {
        toastWidget_->reposition();
    }
    if (dropOverlay_ && dropOverlay_->isVisible() && workflowStack_) {
        dropOverlay_->setGeometry(workflowStack_->rect());
    }
}

void CompareWindow::showToast(const QString& message,
                              const QString& actionText,
                              std::function<void()> onAction)
{
    if (toastWidget_) {
        toastWidget_->showMessage(message, actionText, std::move(onAction));
    }
}

void CompareWindow::updateTabSpinners()
{
    if (!sessionTabs_) return;
    bool anyBusy = false;
    tabSpinnerAngle_ = (tabSpinnerAngle_ + 36) % 360;
    const QColor accent = apptheme::accentColor(apptheme::isDark());
    QPixmap pm(14, 14);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        QPen pen(accent, 2.0, Qt::SolidLine, Qt::RoundCap);
        p.setPen(pen);
        p.drawArc(QRectF(2.0, 2.0, 10.0, 10.0), -tabSpinnerAngle_ * 16, 250 * 16);
    }
    const QIcon spinIcon(pm);
    for (int i = 0; i < sessions_.size() && i < sessionTabs_->count(); ++i) {
        if (taskRunning(sessions_.at(i))) {
            anyBusy = true;
            sessionTabs_->setTabIcon(i, spinIcon);
        } else if (!sessionTabs_->tabIcon(i).isNull()) {
            sessionTabs_->setTabIcon(i, QIcon());
        }
    }
    if (tabSpinnerTimer_) {
        if (anyBusy && !tabSpinnerTimer_->isActive()) tabSpinnerTimer_->start();
        else if (!anyBusy && tabSpinnerTimer_->isActive()) tabSpinnerTimer_->stop();
    }
}

void CompareWindow::closeEvent(QCloseEvent* event)
{
    if (hasRunningTask()) {
        if (!closePending_) {
            const QMessageBox::StandardButton choice = QMessageBox::question(
                this, text("比较仍在进行"),
                text("当前比较尚未完成，关闭窗口将停止当前比较。要继续比较吗？"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (choice == QMessageBox::Yes) {
                event->ignore();
                return;
            }
            closePending_ = true;
        }
        cancelTasks();
        event->ignore();
        QTimer::singleShot(100, this, &CompareWindow::finishClose);
        return;
    }
    closePending_ = false;
    captureSessionState(activeSessionIndex());
    int dirtyCount = 0;
    bool hasUnsavedEdits = false;
    for (const OpenSession& session : sessions_) {
        const bool contentDirty = pageHasUnsavedEdits(session);
        if (contentDirty) {
            hasUnsavedEdits = true;
        }
        if (hasBlockingParamDirty(session) || contentDirty) {
            ++dirtyCount;
        }
    }
    if (hasUnsavedEdits) {
        QMessageBox box(QMessageBox::Question,
                        text("关闭未保存会话"),
                        text("当前有 %1 个未保存会话（含未保存的文本或字节修改）。是否先保存再关闭？")
                            .arg(qMax(1, dirtyCount)),
                        QMessageBox::Save | QMessageBox::Yes | QMessageBox::No,
                        this);
        box.setDefaultButton(QMessageBox::No);
        if (auto* btn = box.button(QMessageBox::Save)) btn->setText(text("保存并关闭"));
        if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(text("放弃并关闭"));
        if (auto* btn = box.button(QMessageBox::No)) btn->setText(text("取消"));
        const int chosen = box.exec();
        if (chosen == QMessageBox::No) {
            event->ignore();
            return;
        }
        if (chosen == QMessageBox::Save) {
            bool allSaved = true;
            for (const OpenSession& session : sessions_) {
                if (session.contract && session.contract->hasUnsavedChanges()
                    && !session.contract->saveUnsavedChanges()) {
                    allSaved = false;
                }
            }
            if (!allSaved) {
                event->ignore();
                return;
            }
        }
    } else if (dirtyCount > 0
               && QMessageBox::question(
                      this,
                      text("关闭未保存会话"),
                      text("当前有 %1 个未保存会话（参数或文本修改）。关闭并放弃这些修改吗？")
                          .arg(dirtyCount),
                      QMessageBox::Yes | QMessageBox::No,
                      QMessageBox::No) != QMessageBox::Yes) {
        event->ignore();
        return;
    }
    if (QCoreApplication::applicationName().compare(QLatin1String("Compare"), Qt::CaseInsensitive) == 0) {
        settingsstore::writeMainWindowGeometry(saveGeometry());
    }
    saveAutoSession();
    QMainWindow::closeEvent(event);
}

void CompareWindow::ensureNativeFrame()
{
#ifdef Q_OS_WIN
    if (!testAttribute(Qt::WA_WState_Created)
        || QGuiApplication::platformName() != QLatin1String("windows")) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!hwnd) {
        return;
    }
    if (!nativeStyleApplied_) {
        const LONG_PTR current = GetWindowLongPtrW(hwnd, GWL_STYLE);
        const LONG_PTR wanted = current | WS_CAPTION | WS_THICKFRAME
            | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_SYSMENU;
        if (wanted != current) {
            SetWindowLongPtrW(hwnd, GWL_STYLE, wanted);
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                         SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE
                             | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        nativeStyleApplied_ = true;
    }
    apptheme::applyMainChrome(this, apptheme::isDark());
#endif
}

bool CompareWindow::event(QEvent* event)
{
    const bool handled = QMainWindow::event(event);
    if (event && event->type() == QEvent::WinIdChange) {
        nativeStyleApplied_ = false;
        ensureNativeFrame();
    }
    return handled;
}

void CompareWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event && event->type() == QEvent::WindowStateChange && titleBar_) {
        titleBar_->setMaximized(isMaximized());
    }
}

bool CompareWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result)
{
#ifdef Q_OS_WIN
    if (eventType == QByteArrayLiteral("windows_generic_MSG")
        && QGuiApplication::platformName() == QLatin1String("windows")
        && message && result) {
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == WM_NCCALCSIZE) {
            if (msg->wParam == TRUE) {
                auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam);
                if (IsZoomed(msg->hwnd)) {
                    HMONITOR monitor = MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi = {};
                    mi.cbSize = sizeof(mi);
                    if (monitor && GetMonitorInfoW(monitor, &mi)) {
                        params->rgrc[0] = mi.rcWork;
                    }
                }
            }
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCHITTEST) {
            RECT wr = {};
            if (!GetWindowRect(msg->hwnd, &wr)) {
                return false;
            }
            const int x = GET_X_LPARAM(msg->lParam);
            const int y = GET_Y_LPARAM(msg->lParam);
            if (!IsZoomed(msg->hwnd)) {
                const int border = qMax(5, qRound(6.0 * devicePixelRatioF()));
                const bool onLeft = x >= wr.left && x < wr.left + border;
                const bool onRight = x <= wr.right && x > wr.right - border;
                const bool onTop = y >= wr.top && y < wr.top + border;
                const bool onBottom = y <= wr.bottom && y > wr.bottom - border;
                if (onTop && onLeft) { *result = HTTOPLEFT; return true; }
                if (onTop && onRight) { *result = HTTOPRIGHT; return true; }
                if (onBottom && onLeft) { *result = HTBOTTOMLEFT; return true; }
                if (onBottom && onRight) { *result = HTBOTTOMRIGHT; return true; }
                if (onLeft) { *result = HTLEFT; return true; }
                if (onRight) { *result = HTRIGHT; return true; }
                if (onTop) { *result = HTTOP; return true; }
                if (onBottom) { *result = HTBOTTOM; return true; }
            }
            const int physW = wr.right - wr.left;
            const int physH = wr.bottom - wr.top;
            if (titleBar_ && titleBar_->isVisible() && physW > 0 && physH > 0) {
                const int lx = qRound(double(x - wr.left) * double(width()) / double(physW));
                const int ly = qRound(double(y - wr.top) * double(height()) / double(physH));
                const QPoint barPos = titleBar_->mapFrom(this, QPoint(lx, ly));
                const TitleBar::HitZone zone = titleBar_->hitTestLocal(barPos);
                if (zone == TitleBar::HitZone::MaxButton) {
                    *result = HTMAXBUTTON;
                    return true;
                }
                if (zone == TitleBar::HitZone::Caption) {
                    *result = HTCAPTION;
                    return true;
                }
            }
            *result = HTCLIENT;
            return true;
        }
        if (msg->message == WM_NCMOUSEMOVE) {
            if (titleBar_) {
                titleBar_->setMaxHovered(msg->wParam == HTMAXBUTTON);
            }
            TRACKMOUSEEVENT tme = {};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_NONCLIENT | TME_LEAVE;
            tme.hwndTrack = msg->hwnd;
            TrackMouseEvent(&tme);
            return false;
        }
        if (msg->message == WM_NCMOUSELEAVE) {
            if (titleBar_) {
                titleBar_->setMaxHovered(false);
                titleBar_->setMaxPressed(false);
            }
            return false;
        }
        if (msg->message == WM_NCLBUTTONDOWN && msg->wParam == HTMAXBUTTON) {
            if (titleBar_) {
                titleBar_->setMaxPressed(true);
            }
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCLBUTTONUP && msg->wParam == HTMAXBUTTON) {
            if (titleBar_) {
                titleBar_->setMaxPressed(false);
                titleBar_->setMaxHovered(false);
            }
            if (isMaximized()) {
                showNormal();
            } else {
                showMaximized();
            }
            *result = 0;
            return true;
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

void CompareWindow::syncMenus()
{
    if (!classicMenuBar_) {
        return;
    }
    const auto hasVisibleAction = [](auto& self, const QMenu* menu) -> bool {
        if (!menu) return false;
        for (QAction* act : menu->actions()) {
            if (!act || act->isSeparator() || !act->isVisible()) continue;
            if (QMenu* sub = act->menu()) {
                if (self(self, sub)) return true;
            } else {
                return true;
            }
        }
        return false;
    };
    const QList<QAction*> oldActions = classicMenuBar_->actions();
    for (QAction* action : oldActions) {
        classicMenuBar_->removeAction(action);
    }
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    QMenuBar* embeddedMenus = nullptr;
    if (current && current != workbenchPage_) {
        embeddedMenus = current->findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
        for (QMenuBar* bar : current->findChildren<QMenuBar*>(QStringLiteral("sessionMenuBar"))) {
            bar->hide();
        }
    }
    if (embeddedMenus) {
        for (QAction* action : embeddedMenus->actions()) {
            if (!action || !action->isVisible()) continue;
            if (QMenu* sub = action->menu()) {
                if (!hasVisibleAction(hasVisibleAction, sub)) continue;
            }
            classicMenuBar_->addAction(action);
        }
    } else {
        for (QMenu* menu : defaultMenus_) {
            if (!hasVisibleAction(hasVisibleAction, menu)) continue;
            classicMenuBar_->addMenu(menu);
        }
    }
    classicMenuBar_->hide();
    classicMenuBar_->setMaximumHeight(0);
    if (titleBar_) {
        titleBar_->setHomeActive(!current || current == workbenchPage_);
    }
    syncChildActions();
    updateSessionDefaultActions();
}

void CompareWindow::openQuickSwitch()
{
    QMenu* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("quickSwitchMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);

    if (!sessions_.isEmpty()) {
        for (int i = 0; i < sessions_.size(); ++i) {
            const OpenSession& session = sessions_.at(i);
            const QString prefix = (i == activeSessionIndex()) ? text("● ") : text("○ ");
            QAction* tabAction = menu->addAction(prefix + session.title);
            connect(tabAction, &QAction::triggered, this, [this, i]() {
                activateSession(i);
            });
        }
        menu->addSeparator();
    }
    QAction* homeAction = menu->addAction(apptheme::icon(apptheme::IconId::Home), text("返回现代主页"));
    connect(homeAction, &QAction::triggered, this, &CompareWindow::showWorkbench);
    if (newSessionMenu_) {
        menu->addMenu(newSessionMenu_);
    }
    menu->addSeparator();
    QAction* toggleThemeAction = menu->addAction(
        apptheme::icon(isDarkTheme() ? apptheme::IconId::Sun : apptheme::IconId::Moon),
        isDarkTheme() ? text("切换到现代浅色") : text("切换到石墨深色"));
    connect(toggleThemeAction, &QAction::triggered, this, [this]() {
        setThemeMode(isDarkTheme() ? QStringLiteral("light") : QStringLiteral("dark"));
    });
    if (appMenus_.settings) {
        menu->addAction(appMenus_.settings);
    }

    QPoint popupPos;
    if (titleBar_ && titleBar_->searchButton() && titleBar_->searchButton()->isVisible()) {
        QToolButton* btn = titleBar_->searchButton();
        popupPos = btn->mapToGlobal(QPoint(0, btn->height() + 4));
    } else if (titleBar_) {
        popupPos = mapToGlobal(QPoint(qMax(12, width() / 2 - 120), titleBar_->height() + 4));
    } else {
        popupPos = mapToGlobal(QPoint(24, 42));
    }
    menu->popup(popupPos);
}

QLabel* CompareWindow::activeStatusLabel() const
{
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    if (!current || current == workbenchPage_) {
        return nullptr;
    }
    for (QLabel* label : current->findChildren<QLabel*>()) {
        if (label->property("statusRole").toBool()) {
            return label;
        }
    }
    return nullptr;
}

void CompareWindow::showStatus(const QString& message, int timeoutMs)
{
    if (statusRestoreTimer_) {
        statusRestoreTimer_->stop();
    }
    if (QLabel* label = activeStatusLabel()) {
        statusBar()->clearMessage();
        statusBar()->setMaximumHeight(0);
        statusBar()->hide();
        if (savedStatusLabel_ != label) {
            savedStatusLabel_ = label;
            savedStatusText_ = label->text();
        }
        transientStatusText_ = message;
        label->setText(message);
        if (timeoutMs > 0 && statusRestoreTimer_) {
            statusRestoreTimer_->start(timeoutMs);
        }
        return;
    }
    savedStatusLabel_.clear();
    transientStatusText_.clear();
    statusBar()->showMessage(message, timeoutMs);
}

void CompareWindow::clearStatus()
{
    if (statusRestoreTimer_) {
        statusRestoreTimer_->stop();
    }
    if (savedStatusLabel_) {
        if (!transientStatusText_.isEmpty()
            && savedStatusLabel_->text() == transientStatusText_) {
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
    SettingsDialog* dialog = new SettingsDialog(this);
    connect(dialog, &QDialog::accepted, this, [this]() {
        showStatus(text("设置已保存并应用到所有窗口。"), 8000);
    });
    dialog->show();
    apptheme::applyWindowFrame(dialog, apptheme::isDark());
}

void CompareWindow::updateFormatActions()
{
    struct ActionBinding {
        QAction* action;
        const char* id;
    };
    const ActionBinding bindings[] = {
        {binaryCompareAction_, "binary"},
        {textCompareAction_, "text"},
        {textMergeAction_, "text"},
        {tableCompareAction_, "table"},
        {imageCompareAction_, "picture"},
        {archiveCompareAction_, "archive"},
        {executableCompareAction_, "executable"},
        {mediaCompareAction_, "media"},
        {registryCompareAction_, "registry"}
    };
    for (const ActionBinding& binding : bindings) {
        QAction* action = binding.action;
        QString baseToolTip = action->property("formatBaseToolTip").toString();
        if (baseToolTip.isEmpty()) {
            baseToolTip = action->toolTip();
            action->setProperty("formatBaseToolTip", baseToolTip);
        }
        const bool enabled = formatregistry::isEnabled(QString::fromLatin1(binding.id));
        action->setEnabled(enabled);
        const QString toolTip = enabled
            ? baseToolTip
            : baseToolTip + text(" 当前已在设置中禁用，可在工具 → 设置 → 格式与归档中重新启用。");
        action->setToolTip(toolTip);
        action->setStatusTip(toolTip);
        action->setWhatsThis(toolTip);
    }
}

void CompareWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    ensureNativeFrame();
    if (titleBar_) {
        titleBar_->setMaximized(isMaximized());
    }
}

void CompareWindow::applyStyle()
{
    const bool dark = apptheme::isDark();
    QPixmapCache::clear();
    if (qApp) {
        qApp->setPalette(apptheme::buildPalette(dark));
    }
    setStyleSheet(apptheme::buildStyleSheet(dark));
    ensureNativeFrame();
    if (titleBar_) {
        titleBar_->setDark(dark);
        titleBar_->setMaximized(isMaximized());
    }
    if (classicMenuBar_) {
        classicMenuBar_->update();
    }

    if (sessionTabs_) {
        for (int i = 0; i < sessionTabs_->count(); ++i) {
            if (QWidget* btn = sessionTabs_->tabButton(i, QTabBar::RightSide)) {
                btn->update();
            }
        }
        sessionTabs_->update();
    }

    for (const OpenSession& entry : sessions_) {
        if (entry.contract) {
            entry.contract->applyPreferences();
        }
    }
    workflowux::refreshCustomShortcuts(this);
    const QList<QAbstractItemView*> itemViews = findChildren<QAbstractItemView*>();
    for (QAbstractItemView* iv : itemViews) {
        if (iv->viewport()) iv->viewport()->update();
    }

    emit themeChanged();
}

bool CompareWindow::openRoutedFiles(const QString& leftPath,
                                    const QString& rightPath,
                                    const QString& sourceName,
                                    const QString& parentId,
                                    const QString& relPath)
{
    const auto finishChild = [this, &parentId, &relPath, &leftPath, &rightPath]() {
        if (!parentId.isEmpty()) {
            bindChild(activeSessionIndex(), parentId, relPath, leftPath, rightPath);
        }
    };
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const QString workflowId = routeForFiles(leftPath, rightPath);
    if (singleSide) {
        const bool isRight = leftPath.isEmpty();
        const QString& targetPath = isRight ? rightPath : leftPath;
        if (workflowId == QLatin1String("text")) {
            openSession(QStringLiteral("text"));
            if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
                wf->previewWorkflowSingleSide(isRight, targetPath);
                finishChild();
                showStatus(text("已从") + sourceName + text("打开单侧文本内容预览。"), 6000);
                return true;
            }
        }
        if (workflowId == QLatin1String("image")) {
            openSession(QStringLiteral("image"));
            if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
                wf->previewWorkflowSingleSide(isRight, targetPath);
                finishChild();
                showStatus(text("已从") + sourceName + text("打开单侧图像预览。"), 6000);
                return true;
            }
        }
        openSession(QStringLiteral("binary"));
        if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
            wf->previewWorkflowSingleSide(isRight, targetPath);
            finishChild();
            wf->setDropStatus(text("已从") + sourceName + text("打开单侧二进制预览。"));
            return true;
        }
        return false;
    }
    if (workflowId != QLatin1String("binary")) {
        openSession(workflowId);
        if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
            if (wf->openWorkflowPair(leftPath, rightPath, true)) {
                finishChild();
                showStatus(text("已从") + sourceName
                               + text("按类型自动打开两个文件并开始比较。"), 6000);
                return true;
            }
        }
    }

    openSession(QStringLiteral("binary"));
    if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
        finishChild();
        wf->setDropStatus(text("已从") + sourceName
                          + text("载入两个文件，正在自动比较。"));
        wf->openWorkflowPair(leftPath, rightPath, true);
        return true;
    }
    return false;
}

void CompareWindow::openDroppedUrls(const QVariantList& urls)
{
    handleDrop(urls, this);
}

void CompareWindow::openDroppedPath(const QString& path, bool rightSide)
{
    const QString normalized = QDir::toNativeSeparators(path);
    const QFileInfo info(normalized);
    if (!info.exists() || (!info.isFile() && !info.isDir())) {
        const QString msg = text("拖放路径不存在或不是普通文件/文件夹：") + normalized;
        showStatus(msg);
        return;
    }

    QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : 0;
    if (auto* wf = workflowContract(page)) {
        if (wf->handleDropPaths({normalized}, page, QPointF(-1, -1), rightSide)) {
            return;
        }
    }

    if (info.isDir()) {
        showFolderCompare();
        page = workflowStack_->currentWidget();
        auto* folderPage = folderParentContract(page);
        if (!folderPage) {
            showStatus(text("当前页面无法接收文件夹拖放。"));
            return;
        }
        folderPage->handleDropPaths({normalized}, nullptr, QPointF(-1, -1), rightSide);
        return;
    }

    const QString routed = routeForFiles(normalized, QString());
    const QString targetWorkflow = bincompare::supportsWorkspace(routed)
        ? routed : QStringLiteral("binary");
    if (activeSessionIndex() < 0
        || sessions_.at(activeSessionIndex()).workflowId != targetWorkflow
        || workflowStack_->currentWidget() != sessions_.at(activeSessionIndex()).page) {
        openSession(targetWorkflow);
    }
    if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
        wf->handleDropPaths({normalized}, nullptr, QPointF(-1, -1), rightSide);
    }
}

void CompareWindow::handleDrop(const QVariantList& urls, QWidget* target,
                               const QPointF& dropPosition)
{
    IWorkflowPage* wf = dropWorkflowPage(target, this);
    if (!wf && workflowStack_) {
        wf = workflowContract(workflowStack_->currentWidget());
    }
    if (wf && wf->rejectBusyDrop()) {
        return;
    }
    const auto showDropStatus = [this, wf](const QString& message) {
        if (wf) {
            wf->setDropStatus(message);
        } else {
            showStatus(message);
        }
    };
    if (urls.isEmpty()) {
        showDropStatus(text("拖放内容中没有本地文件或文件夹。"));
        return;
    }
    const int maxDropCount = wf ? wf->maxDropCount() : 3;
    if (urls.size() > maxDropCount) {
        showDropStatus(maxDropCount == 3
                           ? text("三方合并一次最多拖放三个本地文件或文件夹。")
                           : text("一次拖放最多只能比较两个本地文件或文件夹。"));
        return;
    }

    const bool isTextPage = wf && wf->workflowId() == QLatin1String("text");
    QStringList paths;
    for (const QVariant& value : urls) {
        QUrl url = value.toUrl();
        if (!url.isValid()) {
            url = QUrl(value.toString());
        }
        if (!url.isLocalFile()) {
            showDropStatus(text("拖放只支持本地文件或文件夹。"));
            return;
        }
        const QString path = QDir::toNativeSeparators(url.toLocalFile());
        const QFileInfo info(path);
        if (!info.exists() || (!info.isFile() && !info.isDir())) {
            showDropStatus(isTextPage ? text("拖放项目不存在或不是普通文件/文件夹。")
                                      : text("拖放路径不存在或不是普通文件/文件夹：") + path);
            return;
        }
        paths.append(path);
    }

    if (wf && (paths.size() == 2 || paths.size() == 3)) {
        const bool allDirs = std::all_of(paths.cbegin(), paths.cend(),
                                         [](const QString& p) { return QFileInfo(p).isDir(); });
        const bool allFiles = std::all_of(paths.cbegin(), paths.cend(),
                                          [](const QString& p) { return QFileInfo(p).isFile(); });
        const QString activeId = wf->workflowId();
        const bool isFolderWorkflow = activeId == QLatin1String("folder")
            || activeId == QLatin1String("foldersync")
            || activeId == QLatin1String("foldermerge");
        if (allDirs) {
            const bool dirCompatible = (paths.size() == 3)
                ? (activeId == QLatin1String("foldermerge"))
                : isFolderWorkflow;
            if (!dirCompatible) {
                openLocalPaths(paths, text("跨类拖放"));
                return;
            }
        } else if (allFiles) {
            const auto isDocExt = [](const QString& p) {
                const QString ext = QFileInfo(p).suffix().toLower();
                return ext == QLatin1String("docx") || ext == QLatin1String("pdf");
            };
            if (paths.size() == 3) {
                if (activeId != QLatin1String("merge")
                    && !std::any_of(paths.cbegin(), paths.cend(), isDocExt)) {
                    openLocalPaths(paths, text("跨类拖放"));
                    return;
                }
            } else if (isFolderWorkflow) {
                openLocalPaths(paths, text("跨类拖放"));
                return;
            } else if (activeId != QLatin1String("binary")) {
                const QString routed = routeForFiles(paths.at(0), paths.at(1));
                const auto isTableNativeExt = [](const QString& p) {
                    const QString ext = QFileInfo(p).suffix().toLower();
                    return ext == QLatin1String("csv") || ext == QLatin1String("tsv")
                        || ext == QLatin1String("tab") || ext == QLatin1String("txt")
                        || ext == QLatin1String("html") || ext == QLatin1String("htm")
                        || ext == QLatin1String("xlsx") || ext == QLatin1String("xlsm")
                        || ext == QLatin1String("ods");
                };
                const bool anyDoc = isDocExt(paths.at(0)) || isDocExt(paths.at(1));
                const bool compatible = (routed == activeId)
                    || (activeId == QLatin1String("table")
                        && isTableNativeExt(paths.at(0)) && isTableNativeExt(paths.at(1)))
                    || (activeId == QLatin1String("merge")
                        && routed == QLatin1String("text") && !anyDoc);
                if (!compatible) {
                    openLocalPaths(paths, text("跨类拖放"));
                    return;
                }
            }
        }
    }

    if (wf && wf->handleDropPaths(paths, target, dropPosition)) {
        return;
    }

    bool rightSide = false;
    bool hasSide = false;
    if (target) {
        QWidget* cur = target;
        while (cur && cur != this) {
            const QString name = cur->objectName();
            if (name.contains(QStringLiteral("right"), Qt::CaseInsensitive)) {
                rightSide = true;
                hasSide = true;
                break;
            }
            if (name.contains(QStringLiteral("left"), Qt::CaseInsensitive)) {
                rightSide = false;
                hasSide = true;
                break;
            }
            cur = cur->parentWidget();
        }
    }
    if (!hasSide && target && dropPosition.x() >= 0 && dropPosition.y() >= 0) {
        const QPoint globalPoint = target->mapToGlobal(dropPosition.toPoint());
        QWidget* page = target;
        while (page && page != this
               && !page->objectName().endsWith(QStringLiteral("WorkflowPage"))) {
            page = page->parentWidget();
        }
        if (!page || page == this) {
            page = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        }
        if (page) {
            if (const auto resolved = workflowux::resolveDropSide(page, globalPoint, {}, {})) {
                rightSide = *resolved;
                hasSide = true;
            }
        }
    }

    if (paths.size() == 1) {
        openDroppedPath(paths.constFirst(), hasSide && rightSide);
        return;
    }
    if (paths.size() == 3) {
        const QFileInfo first(paths.at(0));
        const QFileInfo second(paths.at(1));
        const QFileInfo third(paths.at(2));
        if (first.isDir() != second.isDir() || first.isDir() != third.isDir()) {
            showDropStatus(text("拖放的三个项目必须同为文件或同为文件夹。"));
            return;
        }
        openLocalPaths(paths, text("主页拖放"));
        return;
    }
    const QFileInfo first(paths.at(0));
    const QFileInfo second(paths.at(1));
    if (first.isDir() != second.isDir()) {
        showDropStatus(text("拖放的两个项目必须同为文件或同为文件夹。"));
        return;
    }

    openLocalPaths(paths, text("比较页拖放"));
}

void CompareWindow::openFolderFiles(const QString& leftPath, const QString& rightPath)
{
    QWidget* folderWidget = qobject_cast<QWidget*>(sender());
    if (!folderParentContract(folderWidget) && workflowStack_) {
        folderWidget = workflowStack_->currentWidget();
    }
    IWorkflowPage* folder = folderParentContract(folderWidget);
    QString parentId;
    QString relPath;
    if (folder && folderWidget) {
        for (const OpenSession& s : sessions_) {
            if (s.page == folderWidget) {
                parentId = s.sessionId;
                break;
            }
        }
        const WorkflowChildItem item = folder->findChildByPaths(leftPath, rightPath);
        relPath = item.relPath;
    }
    if (relPath.isEmpty()) {
        const QString p = !leftPath.isEmpty() ? leftPath : rightPath;
        relPath = QFileInfo(p).fileName();
    }
    if (!parentId.isEmpty() && !relPath.isEmpty()) {
        const int existing = childIndex(parentId, relPath);
        if (existing >= 0) {
            activateSession(existing);
            showStatus(text("已切换到已打开的子会话：%1").arg(sessions_.at(existing).title), 5000);
            return;
        }
    }

    openRoutedFiles(leftPath, rightPath, text("文件夹比较"), parentId, relPath);
}

void CompareWindow::openFolderAsText(const QString& leftPath, const QString& rightPath)
{
    QWidget* folderWidget = qobject_cast<QWidget*>(sender());
    if (!folderParentContract(folderWidget) && workflowStack_) {
        folderWidget = workflowStack_->currentWidget();
    }
    IWorkflowPage* folder = folderParentContract(folderWidget);
    QString parentId;
    QString relPath;
    if (folder && folderWidget) {
        for (const OpenSession& s : sessions_) {
            if (s.page == folderWidget) { parentId = s.sessionId; break; }
        }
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
    if (!parentId.isEmpty()) bindChild(activeSessionIndex(), parentId, relPath, leftPath, rightPath);
}

void CompareWindow::openArchiveFiles(const QString& leftPath, const QString& rightPath)
{
    openRoutedFiles(leftPath, rightPath, text("压缩包比较"));
}

void CompareWindow::openTextOffsets(const QString& leftPath,
                                    const QString& rightPath,
                                    quint64 offsetA,
                                    quint64 offsetB)
{
    openSession(QStringLiteral("binary"));
    if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
        wf->openWorkflowAtOffsets(leftPath, rightPath, offsetA, offsetB);
    }
}
