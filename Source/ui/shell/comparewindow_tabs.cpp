#include "comparewindow_internal.h"

using namespace comparewindow_detail;

void CompareWindow::cancelTasks()
{
    for (const OpenSession& session : sessions_) {
        if (session.contract && session.contract->isBusy()) {
            session.contract->requestCancel();
        }
    }
}

void CompareWindow::finishClose()
{
    if (!closePending_) {
        return;
    }
    if (hasRunningTask()) {
        cancelTasks();
        QTimer::singleShot(100, this, &CompareWindow::finishClose);
        return;
    }
    close();
}

QString CompareWindow::workflowTitle(const QString& workflowId) const
{
    return workflowfactory::workflowTitle(workflowId);
}

QString CompareWindow::nextSessionTitle(const QString& workflowId) const
{
    const QString base = workflowTitle(workflowId);
    QSet<QString> existingTitles;
    for (const OpenSession& session : sessions_) {
        if (session.workflowId == workflowId) {
            existingTitles.insert(session.title);
        }
    }
    if (!existingTitles.contains(base)) {
        return base;
    }
    for (int number = 2; ; ++number) {
        const QString candidate = base + text(" (")
            + QString::number(number) + text(")");
        if (!existingTitles.contains(candidate)) {
            return candidate;
        }
    }
}

int CompareWindow::sessionIndex(const QString& sessionId) const
{
    for (int index = 0; index < sessions_.size(); ++index) {
        if (sessions_.at(index).sessionId == sessionId) {
            return index;
        }
    }
    return -1;
}

int CompareWindow::activeSessionIndex() const
{
    return sessionIndex(activeSessionId_);
}

void CompareWindow::openSession(const QString& workflowId)
{
    if (!bincompare::supportsWorkspace(workflowId)) {
        return;
    }
    if (sessions_.size() >= kMaximumOpenSessions) {
        QMessageBox::warning(this,
                             text("无法新建会话"),
                             text("当前工作区最多只能打开 64 个会话。"));
        return;
    }

    QWidget* page = createWorkflowPage(workflowId);
    if (!page) {
        return;
    }
    sessiondefaults::applyToPage(workflowId, workflowContract(page));

    const QString sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    addSession(sessionId,
               workflowId,
               nextSessionTitle(workflowId),
               page,
               workflowState(workflowId, page),
               true);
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
    if (!sessionTabs_ || !workflowStack_ || !page) {
        return;
    }

    page->setObjectName(workflowId + QStringLiteral("WorkflowPage"));
    page->setAttribute(Qt::WA_DeleteOnClose, false);
    if (page->isWindow()) {
        page->setWindowFlags(Qt::Widget);
    }
    page->setMinimumSize(0, 0);
    const QList<QTabBar*> embeddedTabs = page->findChildren<QTabBar*>(
        QStringLiteral("sessionTabs"));
    for (QTabBar* embeddedTab : embeddedTabs) {
        embeddedTab->setObjectName(QStringLiteral("embeddedSessionTitle"));
        embeddedTab->hide();
    }
    if (QWidget* nestedTitleBar = page->findChild<QWidget*>(
            QStringLiteral("textCustomTitleBar"))) {
        nestedTitleBar->hide();
    }
    for (QMenuBar* nestedMenuBar : page->findChildren<QMenuBar*>(
             QStringLiteral("sessionMenuBar"))) {
        nestedMenuBar->hide();
    }
    workflowux::embedShell(page);
    if (workflowStack_->indexOf(page) < 0) {
        workflowStack_->addWidget(page);
    }

    IWorkflowPage* contract = workflowContract(page);
    Q_ASSERT(contract != nullptr);

    OpenSession session;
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
    sessions_.append(session);
    if (contract) {
        contract->setWorkflowSessionId(sessionId);
    }
    trackDirty(sessionId, workflowId, page);

    synchronizingSessionTabs_ = true;
    const int tabIndex = sessionTabs_->addTab(title);
    sessionTabs_->setTabData(tabIndex, sessionId);
    sessionTabs_->setTabToolTip(tabIndex, title);
    QToolButton* closeButton = new QToolButton(sessionTabs_);
    closeButton->setObjectName(QStringLiteral("sessionTabCloseButton"));
    closeButton->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeButton->setIconSize(QSize(12, 12));
    closeButton->setAutoRaise(true);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setToolTip(text("关闭会话"));
    closeButton->setAccessibleName(text("关闭会话"));
    connect(closeButton, &QToolButton::clicked, this, [this, sessionId]() {
        if (!sessionTabs_) {
            return;
        }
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
    if (activate) {
        activateSession(tabIndex);
    }
}

void CompareWindow::captureSessionState(int index)
{
    if (index < 0 || index >= sessions_.size()) {
        return;
    }
    OpenSession& session = sessions_[index];
    QWidget* focus = QApplication::focusWidget();
    if (focus && (focus == session.page || session.page->isAncestorOf(focus))
        && !focus->objectName().isEmpty()) {
        session.focusObjectName = focus->objectName();
    }
    session.state = workflowState(session.workflowId, session.page);
    session.dirty = session.state != session.baselineState;
    updateSessionTab(index);
}

void CompareWindow::trackDirty(const QString& sessionId,
                               const QString& workflowId,
                               QWidget* page)
{
    if (!page || page->property("sessionDirtyTrackingInstalled").toBool()) {
        return;
    }
    page->setProperty("sessionDirtyTrackingInstalled", true);
    IWorkflowPage* contract = workflowContract(page);
    if (!contract) {
        return;
    }

    const auto onInputsChanged = [this, sessionId]() {
        setSessionDirty(sessionId);
    };
    const auto onBusyChanged = [this, sessionId, workflowId, page]() {
        const int index = sessionIndex(sessionId);
        if (index < 0) return;
        updateSessionTab(index);
        if (index == activeSessionIndex()) {
            setViewActions(workflowId, page);
        }
    };
    const auto onDirtyChanged = [this, sessionId]() {
        const int index = sessionIndex(sessionId);
        if (index >= 0) updateSessionTab(index);
    };
    contract->bindHostSignals(this, onInputsChanged, onBusyChanged, onDirtyChanged);
}

void CompareWindow::setSessionDirty(const QString& sessionId)
{
    if (restoringSessionState_ || sessionId.isEmpty()) {
        return;
    }
    const int index = sessionIndex(sessionId);
    if (index < 0) {
        return;
    }
    OpenSession& session = sessions_[index];
    session.state = workflowState(session.workflowId, session.page);
    session.dirty = session.state != session.baselineState;
    updateSessionTab(index);
}

void CompareWindow::updateSessionTab(int index)
{
    if (!sessionTabs_ || index < 0 || index >= sessions_.size()) {
        return;
    }
    const OpenSession& session = sessions_.at(index);
    const bool dirty = hasBlockingParamDirty(session) || pageHasUnsavedEdits(session);
    const bool running = taskRunning(session);

    QString displayTitle = session.title;
    QString leftPathTip;
    QString rightPathTip;
    if (const auto* desc = workflowfactory::findWorkflow(session.workflowId)) {
        if (!desc->leftPathKey.isEmpty()) {
            leftPathTip = session.state.value(desc->leftPathKey).toString().trimmed();
        }
        if (!desc->rightPathKey.isEmpty()) {
            rightPathTip = session.state.value(desc->rightPathKey).toString().trimmed();
        }
        const QString base = workflowTitle(session.workflowId);
        const bool isDefaultTitle = session.savedPath.isEmpty()
            && (session.title == base || session.title.startsWith(base + text(" (")));
        if (isDefaultTitle && (!leftPathTip.isEmpty() || !rightPathTip.isEmpty())) {
            const auto shortName = [](const QString& raw) -> QString {
                if (raw.isEmpty()) return QString();
                const QString cleaned = QDir::cleanPath(QDir::fromNativeSeparators(raw));
                const QFileInfo fi(cleaned);
                return fi.fileName().isEmpty() ? cleaned : fi.fileName();
            };
            const QString ln = shortName(leftPathTip);
            const QString rn = shortName(rightPathTip);
            if (!ln.isEmpty() && !rn.isEmpty()) {
                displayTitle = (ln.compare(rn, Qt::CaseInsensitive) == 0)
                    ? ln : (ln + text(" ↔ ") + rn);
            } else {
                displayTitle = !ln.isEmpty() ? ln : rn;
            }
        }
    }

    const QString label = (running ? text("[比较中] ") : QString())
        + (session.locked ? text("[锁定] ") : QString())
        + displayTitle + (dirty ? QStringLiteral("*") : QString());
    sessionTabs_->setTabText(index, label);
    if (running && tabSpinnerTimer_ && !tabSpinnerTimer_->isActive()) {
        updateTabSpinners();
    } else if (!running && !sessionTabs_->tabIcon(index).isNull()) {
        sessionTabs_->setTabIcon(index, QIcon());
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
        const int parentIdx = sessionIndex(session.parentId);
        const QString parentTitle = parentIdx >= 0
            ? sessions_.at(parentIdx).title
            : text("文件夹比较");
        tooltip += text(" — 来自 ") + parentTitle;
        if (!session.relPath.isEmpty()) {
            tooltip += text(" / ") + session.relPath;
        }
    }
    sessionTabs_->setTabToolTip(index, tooltip);
    if (index == activeSessionIndex() && lockSessionAction_) {
        saveSessionAction_->setEnabled(true);
        saveSessionAsAction_->setEnabled(true);
        if (exportScriptAction_) {
            exportScriptAction_->setEnabled(true);
        }
        lockSessionAction_->setChecked(session.locked);
        lockSessionAction_->setEnabled(!session.savedPath.isEmpty()
                                       && !taskRunning(session));
        updateSessionDefaultActions();
    }
}

bool CompareWindow::taskRunning(const OpenSession& session) const
{
    return session.contract && session.contract->isBusy();
}

bool CompareWindow::pageHasUnsavedEdits(const OpenSession& session) const
{
    return session.contract && session.contract->hasUnsavedChanges();
}

bool CompareWindow::hasBlockingParamDirty(const OpenSession& session) const
{
    return session.trackParamDirty && session.dirty;
}

void CompareWindow::focusSession(OpenSession& session)
{
    QWidget* target = 0;
    if (!session.focusObjectName.isEmpty()) {
        target = session.page->findChild<QWidget*>(session.focusObjectName);
    }
    if (!target) {
        const QString primaryFocus = workflowfactory::primaryFocusObjectName(session.workflowId);
        if (!primaryFocus.isEmpty()) {
            target = session.page->findChild<QWidget*>(primaryFocus);
        }
    }
    if (target && target->isEnabled()) {
        target->setFocus(Qt::OtherFocusReason);
    } else {
        session.page->setFocus(Qt::OtherFocusReason);
    }
}


bool CompareWindow::activateSession(int index)
{
    if (index < 0 || index >= sessions_.size()) {
        return false;
    }
    const int previousIndex = activeSessionIndex();
    if (previousIndex == index) {
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(index);
        synchronizingSessionTabs_ = false;
        updateSessionTab(index);
        focusSession(sessions_[index]);
        return true;
    }

    captureSessionState(previousIndex);
    OpenSession& session = sessions_[index];
    activeSessionId_ = session.sessionId;
    activateWorkflowPage(session.workflowId, session.title, session.page);
    synchronizingSessionTabs_ = true;
    sessionTabs_->setCurrentIndex(index);
    synchronizingSessionTabs_ = false;
    updateSessionTab(index);
    focusSession(session);
    return true;
}

void CompareWindow::closeSession(int index)
{
    if (index < 0 || index >= sessions_.size()) {
        return;
    }
    if (index == activeSessionIndex()) {
        captureSessionState(index);
    }
    const OpenSession session = sessions_.at(index);
    if (taskRunning(session)) {
        session.contract->requestCancel();
        if (session.workflowId == QLatin1String("text")) {
            showStatus(
                text("正在取消文本比较，取消完成后可再次关闭会话。"), 10000);
        }
        return;
    }
    const bool hasEdits = pageHasUnsavedEdits(session);
    if (hasEdits) {
        QMessageBox box(QMessageBox::Question,
                        text("关闭未保存会话"),
                        text("该会话包含未保存的文本或字节修改。是否先保存再关闭？"),
                        QMessageBox::Save | QMessageBox::Yes | QMessageBox::No,
                        this);
        box.setDefaultButton(QMessageBox::No);
        if (auto* btn = box.button(QMessageBox::Save)) btn->setText(text("保存并关闭"));
        if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(text("放弃并关闭"));
        if (auto* btn = box.button(QMessageBox::No)) btn->setText(text("取消"));
        const int chosen = box.exec();
        if (chosen == QMessageBox::No) {
            return;
        }
        if (chosen == QMessageBox::Save) {
            if (session.contract && !session.contract->saveUnsavedChanges()) {
                return;
            }
        }
    } else if (hasBlockingParamDirty(session)
               && QMessageBox::question(this,
                                        text("关闭未保存会话"),
                                        text("该已保存会话包含未保存的参数修改。关闭并放弃这些修改吗？"),
                                        QMessageBox::Yes | QMessageBox::No,
                                        QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    const QString closedWfId = session.workflowId;
    const QString closedTitle = session.title;
    const QJsonObject closedState = workflowState(session.workflowId, session.page);
    const QString closedSavedPath = session.savedPath;
    const bool closedLocked = session.locked;
    const bool wasActive = session.sessionId == activeSessionId_;
    sessions_.removeAt(index);
    synchronizingSessionTabs_ = true;
    sessionTabs_->removeTab(index);
    synchronizingSessionTabs_ = false;
    detachChildren(session.sessionId);
    if (session.page) {
        if (classicMenuBar_) {
            const QList<QAction*> oldActions = classicMenuBar_->actions();
            for (QAction* action : oldActions) {
                classicMenuBar_->removeAction(action);
            }
        }
        workflowStack_->removeWidget(session.page);
        delete session.page;
    }

    if (sessions_.isEmpty()) {
        showWorkbench();
    } else if (wasActive) {
        activeSessionId_.clear();
        activateSession(index > 0 ? index - 1 : 0);
    } else {
        const int currentIndex = activeSessionIndex();
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(currentIndex);
        synchronizingSessionTabs_ = false;
        syncMenus();
    }
    if (isVisible()) {
        showToast(text("已关闭「%1」").arg(closedTitle), text("撤销"),
                  [this, closedWfId, closedState, closedTitle, closedSavedPath, closedLocked]() {
            if (sessions_.size() >= kMaximumOpenSessions) return;
            QWidget* page = createWorkflowPage(closedWfId);
            if (!page) return;
            QString err;
            if (auto* wf = workflowContract(page)) {
                wf->restoreWorkflowSessionState(closedState, &err);
            }
            addSession(QUuid::createUuid().toString(QUuid::WithoutBraces), closedWfId,
                       closedTitle, page, closedState, true, closedLocked, closedSavedPath);
        });
    }
}

void CompareWindow::moveSession(int from, int to)
{
    if (synchronizingSessionTabs_ || from < 0 || to < 0
        || from >= sessions_.size() || to >= sessions_.size() || from == to) {
        return;
    }
    sessions_.move(from, to);
}

void CompareWindow::clearOpenSessions()
{
    if (classicMenuBar_) {
        const QList<QAction*> oldActions = classicMenuBar_->actions();
        for (QAction* action : oldActions) {
            classicMenuBar_->removeAction(action);
        }
    }
    for (const OpenSession& session : sessions_) {
        if (session.page) {
            workflowStack_->removeWidget(session.page);
            delete session.page;
        }
    }
    sessions_.clear();
    activeSessionId_.clear();
    synchronizingSessionTabs_ = true;
    while (sessionTabs_->count() > 0) {
        sessionTabs_->removeTab(sessionTabs_->count() - 1);
    }
    synchronizingSessionTabs_ = false;
    syncMenus();
}

QWidget* CompareWindow::createWorkflowPage(const QString& workflowId)
{
    QString initLeft;
    QString initRight;
    if (const int curIdx = activeSessionIndex();
        curIdx >= 0 && sessions_.at(curIdx).workflowId == QLatin1String("binary")
        && workflowStack_ && workflowStack_->currentWidget() == sessions_.at(curIdx).page) {
        const QJsonObject st = workflowState(QStringLiteral("binary"), sessions_.at(curIdx).page);
        initLeft = st.value(QStringLiteral("binaryLeftPath")).toString().trimmed();
        initRight = st.value(QStringLiteral("binaryRightPath")).toString().trimmed();
    }

    workflowfactory::HostBridge bridge;
    bridge.receiver = this;
    bridge.onAutoSessionRequested = [this]() { saveAutoSession(); };
    bridge.onOpenFilesRequested = [this](QWidget* senderPage, const QString& leftPath, const QString& rightPath) {
        Q_UNUSED(senderPage);
        openFolderFiles(leftPath, rightPath);
    };
    bridge.onOpenAsTextRequested = [this](QWidget* senderPage, const QString& leftPath, const QString& rightPath) {
        Q_UNUSED(senderPage);
        openFolderAsText(leftPath, rightPath);
    };
    bridge.onFolderResultsReset = [this](QWidget* senderPage) {
        for (const OpenSession& s : sessions_) {
            if (s.page == senderPage) {
                detachChildren(s.sessionId, senderPage);
                return;
            }
        }
    };
    bridge.onOpenOffsetsRequested = [this](const QString& leftPath, const QString& rightPath,
                                           quint64 offsetA, quint64 offsetB) {
        openTextOffsets(leftPath, rightPath, offsetA, offsetB);
    };
    bridge.onOpenTwoWayMergeRequested = [this](const QString& leftPath, const QString& rightPath) {
        openSession(QStringLiteral("merge"));
        if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
            wf->startWorkflowTwoWayMerge(leftPath, rightPath);
        }
    };
    bridge.onOpenThreeWayMergeRequested =
        [this](QWidget* senderPage, const QString& basePath, const QString& leftPath,
               const QString& rightPath, const QString& outputPath, const QString& relPath) {
            QPointer<QWidget> sourceMerge(senderPage);
            openSession(QStringLiteral("merge"));
            if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
                wf->startWorkflowThreeWayMerge(
                    basePath, leftPath, rightPath, outputPath, this,
                    [this, sourceMerge, relPath](const QString& savedPath) {
                        if (auto* srcWf = workflowContract(sourceMerge)) {
                            srcWf->markWorkflowRelativePathMerged(relPath, savedPath);
                            showStatus(text("已将合并结果回传到文件夹合并：%1").arg(relPath), 8000);
                        }
                    });
            }
        };
    bridge.onOpenArchiveFilesRequested = [this](const QString& leftPath, const QString& rightPath) {
        openArchiveFiles(leftPath, rightPath);
    };

    return workflowfactory::createWorkflowPage(
        workflowId, initLeft, initRight, workflowStack_, appMenus_, bridge);
}

void CompareWindow::setViewActions(const QString& workflowId, QWidget* page)
{
    if (!viewRecompareAction_) {
        return;
    }

    const bool ordinaryTwoFileView = workflowId == QLatin1String("folder")
        || workflowId == QLatin1String("foldersync")
        || workflowId == QLatin1String("text")
        || workflowId == QLatin1String("image")
        || workflowId == QLatin1String("archive")
        || workflowId == QLatin1String("table")
        || workflowId == QLatin1String("executable")
        || workflowId == QLatin1String("media")
        || workflowId == QLatin1String("registry");
    viewRecompareAction_->setVisible(ordinaryTwoFileView);
    if (!ordinaryTwoFileView || !page) {
        viewRecompareAction_->setEnabled(false);
        return;
    }

    IWorkflowPage* wf = workflowContract(page);
    viewRecompareAction_->setEnabled(wf && wf->canRecompare());
}

void CompareWindow::dispatchViewAction(const QString& commandId)
{
    if (commandId != QLatin1String("recompare")) {
        return;
    }
    const int index = activeSessionIndex();
    if (index < 0 || index >= sessions_.size()) {
        return;
    }
    const OpenSession& session = sessions_.at(index);
    if (session.workflowId == QLatin1String("binary")
        || session.workflowId == QLatin1String("merge")
        || session.workflowId == QLatin1String("foldermerge")) {
        return;
    }
    QPointer<QWidget> page(session.page);
    if (session.contract && page) {
        QTimer::singleShot(0, page, [page]() {
            if (auto* wf = workflowContract(page)) {
                wf->triggerRecompare();
            }
        });
        return;
    }
    const QString commandText = text("重新比较");
    showStatus(text("当前比较页暂不支持从公共菜单")
                   + commandText + text("。"), 5000);
}

void CompareWindow::activateWorkflowPage(const QString& workflowId,
                                         const QString& title,
                                         QWidget* page)
{
    if (!workflowStack_ || !page) {
        return;
    }
    page->setObjectName(workflowId + QStringLiteral("WorkflowPage"));
    page->setAttribute(Qt::WA_DeleteOnClose, false);
    if (page->isWindow()) {
        page->setWindowFlags(Qt::Widget);
    }
    page->setMinimumSize(0, 0);
    const QList<QTabBar*> embeddedTabs = page->findChildren<QTabBar*>(
        QStringLiteral("sessionTabs"));
    for (QTabBar* embeddedTab : embeddedTabs) {
        embeddedTab->setObjectName(QStringLiteral("embeddedSessionTitle"));
        embeddedTab->hide();
    }
    if (QWidget* nestedTitleBar = page->findChild<QWidget*>(
            QStringLiteral("textCustomTitleBar"))) {
        nestedTitleBar->hide();
    }
    for (QMenuBar* nestedMenuBar : page->findChildren<QMenuBar*>(
             QStringLiteral("sessionMenuBar"))) {
        nestedMenuBar->hide();
    }
    if (workflowStack_->indexOf(page) < 0) {
        workflowStack_->addWidget(page);
    }
    workflowStack_->setCurrentWidget(page);
    page->show();
    clearStatus();
    statusBar()->setMaximumHeight(0);
    statusBar()->hide();
    syncMenus();
    setViewActions(workflowId, page);
    setWindowTitle(title);
    activateWindow();
    page->setFocus(Qt::OtherFocusReason);
}

bool CompareWindow::startWorkflowCompare(QWidget* page)
{
    auto* wf = workflowContract(page);
    return wf && wf->triggerRecompare();
}

void CompareWindow::showBinaryWorkspace()
{
    const int currentIndex = activeSessionIndex();
    if (currentIndex < 0
        || sessions_.at(currentIndex).workflowId != QLatin1String("binary")) {
        openSession(QStringLiteral("binary"));
        return;
    }
    activateSession(currentIndex);
    if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
        wf->focusPrimaryInput();
    }
}

void CompareWindow::showFolderCompare()
{
    openSession(QStringLiteral("folder"));
}

void CompareWindow::showTextCompare()
{
    openSession(QStringLiteral("text"));
}

void CompareWindow::showClipboardCompare()
{
    openSession(QStringLiteral("text"));
    const int idx = activeSessionIndex();
    if (idx < 0 || idx >= sessions_.size()) {
        return;
    }
    if (auto* wf = workflowContract(sessions_.at(idx).page)) {
        wf->enterWorkflowClipboardMode();
    }
}

void CompareWindow::showTextMerge()
{
    openSession(QStringLiteral("merge"));
}

void CompareWindow::showFolderMerge()
{
    openSession(QStringLiteral("foldermerge"));
}

void CompareWindow::showImageCompare()
{
    openSession(QStringLiteral("image"));
}

void CompareWindow::showArchiveCompare()
{
    openSession(QStringLiteral("archive"));
}

void CompareWindow::showTableCompare()
{
    openSession(QStringLiteral("table"));
}

void CompareWindow::showExecutableCompare()
{
    openSession(QStringLiteral("executable"));
}

void CompareWindow::showMediaCompare()
{
    openSession(QStringLiteral("media"));
}

void CompareWindow::showRegistryCompare()
{
    openSession(QStringLiteral("registry"));
}

void CompareWindow::saveActiveOrSession()
{
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    if (auto* wf = workflowContract(current); wf && wf->hasUnsavedChanges()) {
        wf->saveUnsavedChanges();
        return;
    }
    const int idx = activeSessionIndex();
    if (idx >= 0 && !sessions_.at(idx).savedPath.isEmpty()) {
        saveSession();
        return;
    }
    showStatus(text("当前没有未保存的文件修改；如需保存会话配置，请使用菜单「会话 → 保存会话」。"), 5000);
}


void CompareWindow::printActivePage(bool exportPdf)
{
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    if (!current || current == workbenchPage_) {
        return;
    }
    if (auto* wf = workflowContract(current); wf && wf->supportsPrint()) {
        exportPdf ? wf->promptWorkflowExportPdf() : wf->printWorkflowPreview();
        return;
    }
    showStatus(text("当前视图暂不支持直接打印或导出 PDF，可使用页面内的报告导出功能。"), 6000);
}

