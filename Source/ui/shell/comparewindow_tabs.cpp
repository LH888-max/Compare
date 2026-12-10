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
    if (workflowId == QLatin1String("binary")) return text("二进制比较");
    if (workflowId == QLatin1String("folder")) return text("文件夹比较");
    if (workflowId == QLatin1String("foldersync")) return text("文件夹同步");
    if (workflowId == QLatin1String("text")) return text("文本比较");
    if (workflowId == QLatin1String("merge")) return text("三方文本合并");
    if (workflowId == QLatin1String("foldermerge")) return text("三方文件夹合并");
    if (workflowId == QLatin1String("image")) return text("图像比较");
    if (workflowId == QLatin1String("archive")) return text("压缩包比较");
    if (workflowId == QLatin1String("table")) return text("表格比较");
    if (workflowId == QLatin1String("executable")) return text("EXE / DLL 信息比较");
    if (workflowId == QLatin1String("media")) return text("媒体标签比较");
    if (workflowId == QLatin1String("registry")) return text("注册表比较");
    return QString();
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

    if (auto* folder = qobject_cast<FolderCompareDialog*>(page)) {
        connect(folder, &FolderCompareDialog::resultsReset, this, [this, sessionId, folder]() {
            detachChildren(sessionId, folder);
        });
    }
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
    const bool dirty = session.dirty || pageHasUnsavedEdits(session);
    const bool running = taskRunning(session);
    const QString label = (running ? text("[比较中] ") : QString())
        + (session.locked ? text("[锁定] ") : QString())
        + session.title + (dirty ? QStringLiteral("*") : QString());
    sessionTabs_->setTabText(index, label);
    QString tooltip = session.title
        + (running ? text("（比较中）") : QString())
        + (session.locked ? text("（已锁定）") : QString());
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

void CompareWindow::focusSession(OpenSession& session)
{
    QWidget* target = 0;
    if (!session.focusObjectName.isEmpty()) {
        target = session.page->findChild<QWidget*>(session.focusObjectName);
    }
    if (!target) {
        const QVector<WorkspaceControl> controls = workspaceControls(session.workflowId);
        if (!controls.isEmpty()) {
            target = session.page->findChild<QWidget*>(
                QString::fromLatin1(controls.constFirst().objectName));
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

    if (previousIndex >= 0
        && sessions_.at(previousIndex).workflowId == QLatin1String("text")
        && sessions_.at(previousIndex).contract
        && sessions_.at(previousIndex).contract->isBusy()) {
        sessions_.at(previousIndex).contract->requestCancel();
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
    } else if (session.dirty
               && QMessageBox::question(this,
                                        text("关闭未保存会话"),
                                        text("该会话包含未保存的参数修改。关闭并放弃这些修改吗？"),
                                        QMessageBox::Yes | QMessageBox::No,
                                        QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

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
        return;
    }
    if (wasActive) {
        activeSessionId_.clear();
        activateSession(index > 0 ? index - 1 : 0);
    } else {
        const int currentIndex = activeSessionIndex();
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(currentIndex);
        synchronizingSessionTabs_ = false;
        syncMenus();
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

    if (workflowId == QLatin1String("binary")) {
        auto* page = new BinaryComparePage(workflowStack_, appMenus_);
        connect(page, &BinaryComparePage::autoSessionRequested,
                this, &CompareWindow::saveAutoSession);
        return page;
    }
    if (workflowId == QLatin1String("folder") || workflowId == QLatin1String("foldersync")) {
        FolderCompareDialog* page = new FolderCompareDialog(workflowStack_, appMenus_);
        if (workflowId == QLatin1String("foldersync")) {
            page->setSyncFocusedMode(true);
        }
        connect(page, &FolderCompareDialog::openFilesRequested,
                this, &CompareWindow::openFolderFiles);
        connect(page, &FolderCompareDialog::openAsTextRequested,
                this, &CompareWindow::openFolderAsText);
        return page;
    }
    if (workflowId == QLatin1String("text")) {
        TextCompareDialog* page = new TextCompareDialog(initLeft, initRight,
                                                        workflowStack_, appMenus_);
        connect(page, &TextCompareDialog::openOffsetsRequested,
                this, &CompareWindow::openTextOffsets);
        connect(page, &TextCompareDialog::openTextMergeRequested, this,
                [this](const QString& leftPath, const QString& rightPath) {
                    openSession(QStringLiteral("merge"));
                    QWidget* cur = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
                    if (auto* tm = qobject_cast<TextMergeDialog*>(cur)) {
                        tm->startTwoWayMerge(leftPath, rightPath);
                    }
                });
        return page;
    }
    if (workflowId == QLatin1String("merge")) {
        return new TextMergeDialog(QString(), initLeft, initRight,
                                   workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("foldermerge")) {
        auto* page = new FolderMergeDialog(QString(), initLeft, initRight,
                                           workflowStack_, appMenus_);
        QPointer<FolderMergeDialog> sourceMerge(page);
        connect(page, &FolderMergeDialog::openTextMergeRequested, this,
                [this, sourceMerge](const QString& basePath, const QString& leftPath,
                                    const QString& rightPath, const QString& outputPath,
                                    const QString& relPath) {
                    openSession(QStringLiteral("merge"));
                    QWidget* cur = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
                    if (auto* tm = qobject_cast<TextMergeDialog*>(cur)) {
                        if (!basePath.isEmpty()) tm->setInputPath(0, basePath);
                        if (!leftPath.isEmpty()) tm->setInputPath(1, leftPath);
                        if (!rightPath.isEmpty()) tm->setInputPath(2, rightPath);
                        if (!outputPath.isEmpty()) tm->setOutputPath(outputPath);
                        connect(tm, &TextMergeDialog::mergedFileSaved, this,
                                [this, sourceMerge, relPath](const QString& savedPath) {
                                    if (sourceMerge) {
                                        sourceMerge->markRelativePathMerged(relPath, savedPath);
                                        showStatus(text("已将合并结果回传到文件夹合并：%1").arg(relPath), 8000);
                                    }
                                });
                        if (!leftPath.isEmpty() && !rightPath.isEmpty()) {
                            tm->startMerge();
                        }
                    }
                });
        return page;
    }
    if (workflowId == QLatin1String("image")) {
        return new ImageCompareDialog(initLeft, initRight,
                                      workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("archive")) {
        ArchiveCompareDialog* page = new ArchiveCompareDialog(initLeft, initRight,
                                                              workflowStack_, appMenus_);
        connect(page, &ArchiveCompareDialog::openFilesRequested,
                this, &CompareWindow::openArchiveFiles);
        return page;
    }
    if (workflowId == QLatin1String("table")) {
        return new TableCompareDialog(initLeft, initRight,
                                      workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("executable")) {
        return new ExecutableCompareDialog(initLeft, initRight,
                                           workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("media")) {
        return new MediaCompareDialog(initLeft, initRight,
                                      workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("registry")) {
        return new RegistryCompareDialog(initLeft, initRight,
                                         workflowStack_, appMenus_);
    }
    return 0;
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
    if (auto* page = qobject_cast<TextCompareDialog*>(sessions_.at(idx).page)) {
        page->enterClipboardMode();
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
    saveSession();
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
    QMessageBox::information(this, text(exportPdf ? "导出 PDF" : "打印预览"),
                             text("当前视图暂不支持直接打印或导出 PDF，可使用页面内的报告导出功能。"));
}

