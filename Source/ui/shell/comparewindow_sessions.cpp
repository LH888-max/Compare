#include "comparewindow_internal.h"
#include "atomicdocumentwriter.h"
#include "scriptengine.h"
#include "sessiondefaults.h"

using namespace comparewindow_detail;

QStringList CompareWindow::rememberedSessionPaths() const
{
    return settingsstore::readSavedSessionPaths(kHomeSessionLimit);
}

void CompareWindow::rememberSession(const QString& path)
{
    const QString normalized = QDir::toNativeSeparators(path.trimmed());
    if (normalized.isEmpty()) {
        return;
    }

    QStringList paths = rememberedSessionPaths();
    paths.removeAll(normalized);
    paths.prepend(normalized);
    while (paths.size() > kHomeSessionLimit) {
        paths.removeLast();
    }

    settingsstore::writeSavedSessionPaths(paths);
    emit homeListsChanged();
}

void CompareWindow::forgetSession(const QString& path)
{
    const QString normalized = QDir::toNativeSeparators(path.trimmed());
    QStringList paths = rememberedSessionPaths();
    paths.removeAll(normalized);
    settingsstore::writeSavedSessionPaths(paths);
    emit homeListsChanged();
}

bool CompareWindow::currentBinaryState(QJsonObject* state) const
{
    if (!state) {
        return false;
    }
    const auto extract = [&](QWidget* page) {
        const QJsonObject st = workflowState(QStringLiteral("binary"), page);
        if (st.value(QStringLiteral("binaryLeftPath")).toString().trimmed().isEmpty()
            || st.value(QStringLiteral("binaryRightPath")).toString().trimmed().isEmpty()) {
            return false;
        }
        *state = st;
        return true;
    };
    const int activeIdx = activeSessionIndex();
    if (activeIdx >= 0 && sessions_.at(activeIdx).workflowId == QLatin1String("binary")
        && workflowStack_ && workflowStack_->currentWidget() == sessions_.at(activeIdx).page) {
        return extract(sessions_.at(activeIdx).page);
    }
    for (int i = sessions_.size() - 1; i >= 0; --i) {
        if (sessions_.at(i).workflowId == QLatin1String("binary") && sessions_.at(i).page) {
            if (extract(sessions_.at(i).page)) {
                return true;
            }
        }
    }
    return false;
}

bool CompareWindow::currentAutoSession(QString* workflowId,
                                         QString* title,
                                         QJsonObject* state) const
{
    if (!workflowId || !title || !state) {
        return false;
    }
    const auto extract = [&](const OpenSession& s) {
        if (!s.page) {
            return false;
        }
        const QJsonObject st = workflowState(s.workflowId, s.page);
        const QStringList paths = workflowfactory::visibleSessionPaths(s.workflowId, st);
        if (paths.value(0).trimmed().isEmpty() || paths.value(1).trimmed().isEmpty()) {
            return false;
        }
        *workflowId = s.workflowId;
        *title = text("上次") + workflowTitle(s.workflowId);
        *state = st;
        return true;
    };
    const int activeIdx = activeSessionIndex();
    if (activeIdx >= 0 && workflowStack_
        && workflowStack_->currentWidget() == sessions_.at(activeIdx).page
        && extract(sessions_.at(activeIdx))) {
        return true;
    }
    for (int i = sessions_.size() - 1; i >= 0; --i) {
        if (extract(sessions_.at(i))) {
            return true;
        }
    }
    return false;
}

bool CompareWindow::autoSavedSessionState(QJsonObject* state) const
{
    return settingsstore::readAutoBinarySessionState(state);
}

bool CompareWindow::applyAutoSessionState(const QString& workflowId,
                                          const QJsonObject& state,
                                          const QString& statusText,
                                          bool autoCompare)
{
    const QString targetWf = workflowId.trimmed().isEmpty()
        ? QStringLiteral("binary") : workflowId.trimmed();
    int idx = activeSessionIndex();
    bool reuse = idx >= 0 && sessions_.at(idx).workflowId == targetWf
        && workflowStack_ && workflowStack_->currentWidget() == sessions_.at(idx).page
        && sessions_.at(idx).contract && !sessions_.at(idx).contract->isBusy()
        && !sessions_.at(idx).contract->hasUnsavedChanges();
    if (reuse) {
        const QJsonObject st = sessions_.at(idx).contract->workflowSessionState();
        const QStringList paths = workflowfactory::visibleSessionPaths(targetWf, st);
        reuse = paths.value(0).trimmed().isEmpty() && paths.value(1).trimmed().isEmpty();
    }
    if (!reuse) {
        openSession(targetWf);
        idx = activeSessionIndex();
    }
    if (idx < 0 || !sessions_.at(idx).contract) return false;
    QString err;
    if (!sessions_.at(idx).contract->restoreWorkflowSessionState(state, &err)) return false;
    if (!statusText.isEmpty()) sessions_.at(idx).contract->setDropStatus(statusText);
    saveAutoSession();
    if (autoCompare) {
        startWorkflowCompare(sessions_.at(idx).page);
    }
    return true;
}

bool CompareWindow::applyBinarySessionState(const QJsonObject& state,
                                            const QString& statusText)
{
    return applyAutoSessionState(QStringLiteral("binary"), state, statusText, false);
}

void CompareWindow::saveAutoSession()
{
    settingsstore::AutoSessionRecord record;
    if (!currentAutoSession(&record.workflowId, &record.title, &record.state)) {
        return;
    }
    settingsstore::writeAutoSessionRecord(record);
    emit homeListsChanged();
}

bool CompareWindow::saveCurrentSessionFile(const QString& path,
                                           bool saveAsCopy,
                                           QString* error)
{
    const int index = activeSessionIndex();
    if (index < 0) {
        if (error) *error = text("当前没有可保存的会话。");
        return false;
    }
    if (hasRunningTask()) {
        if (error) *error = text("当前任务正在运行，不能保存稳定会话。");
        return false;
    }
    if (path.trimmed().isEmpty()) {
        if (error) *error = text("会话保存路径不能为空。");
        return false;
    }

    captureSessionState(index);
    OpenSession& openSession = sessions_[index];
    if (openSession.locked && !saveAsCopy) {
        if (error) *error = text("会话已锁定，不能覆盖保存；请先解锁或使用会话另存为。");
        return false;
    }

    bincompare::WorkspaceEntry entry;
    entry.sessionId = openSession.sessionId;
    entry.workflowId = openSession.workflowId;
    entry.title = openSession.title;
    entry.state = openSession.state;
    entry.locked = saveAsCopy ? false : openSession.locked;
    if (!validateWorkspaceEntry(entry, error)) {
        return false;
    }

    bincompare::WorkflowSession session;
    session.sessionId = entry.sessionId;
    session.workflowId = entry.workflowId;
    session.title = entry.title;
    session.state = entry.state;
    session.locked = entry.locked;
    if (!bincompare::saveWorkflowSession(path, session, error)) {
        return false;
    }

    openSession.savedPath = QDir::toNativeSeparators(path);
    openSession.locked = session.locked;
    openSession.baselineState = openSession.state;
    openSession.dirty = false;
    openSession.trackParamDirty = true;
    rememberSession(path);
    updateSessionTab(index);
    showStatus(text("会话已保存：") + path, 10000);
    return true;
}

void CompareWindow::saveSession()
{
    const int index = activeSessionIndex();
    if (index < 0) {
        showStatus(text("当前没有可保存的会话。"), 5000);
        return;
    }
    if (sessions_.at(index).savedPath.isEmpty()) {
        saveSessionAs();
        return;
    }
    QString error;
    if (!saveCurrentSessionFile(sessions_.at(index).savedPath, false, &error)) {
        QMessageBox::warning(this, text("保存会话失败"), error);
    }
}

void CompareWindow::saveSessionAs()
{
    const int index = activeSessionIndex();
    if (index < 0) {
        showStatus(text("当前没有可保存的会话。"), 5000);
        return;
    }
    const QString suggested = sessions_.at(index).title + text(".bfcsession");
    QString path = QFileDialog::getSaveFileName(
        this, text("会话另存为"), suggested, text("Compare 会话 (*.bfcsession)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += text(".bfcsession");
    }
    QString error;
    if (!saveCurrentSessionFile(path, true, &error)) {
        QMessageBox::warning(this, text("会话另存失败"), error);
    }
}

bool CompareWindow::exportCurrentSessionScript(const QString& path, QString* error)
{
    const int index = activeSessionIndex();
    if (index < 0 || index >= sessions_.size()) {
        if (error) {
            *error = text("当前没有可导出的活动比较会话。");
        }
        return false;
    }
    captureSessionState(index);
    const OpenSession& openSession = sessions_.at(index);
    const QString scriptText =
        scriptengine::generateSessionScript(openSession.workflowId, openSession.state);
    if (!atomicwriter::writeBytes(path, scriptText.toUtf8(), error)) {
        return false;
    }
    showStatus(text("自动化脚本已导出：") + path, 10000);
    return true;
}

void CompareWindow::exportSessionScript()
{
    const int index = activeSessionIndex();
    if (index < 0) {
        showStatus(text("当前没有可导出的活动比较会话。"), 5000);
        return;
    }
    const QString suggested = sessions_.at(index).title + QStringLiteral("_script.txt");
    QString path = QFileDialog::getSaveFileName(
        this, text("导出自动化脚本 (@script.txt)"), suggested,
        text("Compare 自动化脚本 (*.txt)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".txt");
    }
    QString error;
    if (!exportCurrentSessionScript(path, &error)) {
        QMessageBox::warning(this, text("导出脚本失败"), error);
    }
}

bool CompareWindow::loadSessionFile(const QString& path, QString* error)
{
    if (hasRunningTask()) {
        if (error) *error = text("当前任务正在运行，不能载入会话。");
        return false;
    }
    if (sessions_.size() >= kMaximumOpenSessions) {
        if (error) *error = text("当前工作区最多只能打开 64 个会话。");
        return false;
    }

    bincompare::WorkflowSession saved;
    if (!bincompare::loadWorkflowSession(path, &saved, error)) {
        return false;
    }

    bincompare::WorkspaceEntry entry;
    entry.sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    entry.workflowId = saved.workflowId;
    entry.title = saved.title;
    entry.state = saved.state;
    entry.locked = saved.locked;
    if (!validateWorkspaceEntry(entry, error)) {
        return false;
    }

    QWidget* page = createWorkflowPage(entry.workflowId);
    if (!page) {
        if (error) *error = text("无法创建会话页面：") + entry.workflowId;
        return false;
    }
    if (!applyWorkflowState(entry.workflowId, page, entry.state, error)) {
        delete page;
        return false;
    }
    if (auto* wf = workflowContract(page)) {
        wf->onRestoredFromPersistence(false);
    }

    addSession(entry.sessionId,
               entry.workflowId,
               entry.title,
               page,
               entry.state,
               true,
               entry.locked,
               QDir::toNativeSeparators(path));
    rememberSession(path);
    showStatus(text("已载入保存的会话：") + path, 10000);
    return true;
}

void CompareWindow::loadSession()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("载入会话"), QString(),
        text("Compare 会话 (*.bfcsession);;所有文件 (*.*)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!loadSessionFile(path, &error)) {
        QMessageBox::warning(this, text("载入会话失败"), error);
    }
}

void CompareWindow::lockSession(bool locked)
{
    const int index = activeSessionIndex();
    if (index < 0 || sessions_.at(index).savedPath.isEmpty()) {
        lockSessionAction_->setChecked(false);
        showStatus(text("请先保存当前会话，再切换锁定状态。"), 5000);
        return;
    }

    const QStringList paths = rememberedSessionPaths();
    const int savedIndex = paths.indexOf(sessions_.at(index).savedPath);
    QString error;
    if (savedIndex < 0
        || !lockSaved(savedIndex, locked, &error)) {
        lockSessionAction_->setChecked(sessions_.at(index).locked);
        QMessageBox::warning(this, text("修改锁定状态失败"), error);
        return;
    }
    sessions_[index].locked = locked;
    updateSessionTab(index);
    showStatus(
        locked ? text("会话已锁定。") : text("会话已解锁。"), 10000);
}

QJsonObject CompareWindow::workflowState(const QString& workflowId, QWidget* page) const
{
    Q_UNUSED(workflowId);
    if (const auto* wf = workflowContract(page)) {
        return wf->workflowSessionState();
    }
    return {};
}

void CompareWindow::initSessionDefaultActions(QMenu* sessionMenu)
{
    saveSessionDefaultAction_ = new QAction(text("将当前规则设为新建默认值"), this);
    saveSessionDefaultAction_->setObjectName(QStringLiteral("saveSessionDefaultAction"));
    saveSessionDefaultAction_->setIcon(apptheme::icon(apptheme::IconId::Save));
    const QString saveTip = text("把当前工作流页面的对比规则保存为新建会话默认模板（不包含具体文件路径）。");
    saveSessionDefaultAction_->setToolTip(saveTip);
    saveSessionDefaultAction_->setStatusTip(saveTip);
    saveSessionDefaultAction_->setWhatsThis(saveTip);
    saveSessionDefaultAction_->setEnabled(false);

    resetSessionDefaultAction_ = new QAction(text("恢复当前类型新建默认值"), this);
    resetSessionDefaultAction_->setObjectName(QStringLiteral("resetSessionDefaultAction"));
    resetSessionDefaultAction_->setIcon(apptheme::icon(apptheme::IconId::Reset));
    const QString resetTip = text("清除当前工作流类型的自定义默认模板，恢复内置出厂规则。");
    resetSessionDefaultAction_->setToolTip(resetTip);
    resetSessionDefaultAction_->setStatusTip(resetTip);
    resetSessionDefaultAction_->setWhatsThis(resetTip);
    resetSessionDefaultAction_->setEnabled(false);

    connect(saveSessionDefaultAction_, &QAction::triggered, this, [this]() {
        saveActiveSessionAsDefault();
    });
    connect(resetSessionDefaultAction_, &QAction::triggered, this, [this]() {
        resetActiveSessionDefault();
    });

    if (sessionMenu) {
        sessionMenu->addAction(saveSessionDefaultAction_);
        sessionMenu->addAction(resetSessionDefaultAction_);
    }
}

void CompareWindow::updateSessionDefaultActions()
{
    const int idx = activeSessionIndex();
    const bool onWorkflow = idx >= 0 && workflowStack_
        && workflowStack_->currentWidget() != workbenchPage_;
    const QString wfId = onWorkflow ? sessions_.at(idx).workflowId : QString();
    const bool supported = onWorkflow && sessiondefaults::supportedWorkflowIds().contains(wfId);
    if (saveSessionDefaultAction_) {
        saveSessionDefaultAction_->setEnabled(supported && !taskRunning(sessions_.at(idx)));
    }
    if (resetSessionDefaultAction_) {
        resetSessionDefaultAction_->setEnabled(supported && sessiondefaults::hasDefaultState(wfId));
    }
}

bool CompareWindow::saveActiveSessionAsDefault()
{
    const int idx = activeSessionIndex();
    if (idx < 0 || !workflowStack_ || workflowStack_->currentWidget() == workbenchPage_) {
        showStatus(text("请先打开一个比较会话页面，再将其规则设为新建默认值。"), 6000);
        return false;
    }
    const OpenSession& session = sessions_.at(idx);
    if (taskRunning(session)) {
        showStatus(text("当前比较任务正在运行，请稍后再保存默认模板。"), 6000);
        return false;
    }
    const QJsonObject state = workflowState(session.workflowId, session.page);
    if (!sessiondefaults::saveDefaultState(session.workflowId, state)) {
        showStatus(text("当前工作流暂不支持保存自定义默认模板。"), 6000);
        return false;
    }
    updateSessionDefaultActions();
    showStatus(text("已将当前「%1」规则保存为新建默认模板（%2 项规则）。")
                   .arg(sessiondefaults::workflowDisplayName(session.workflowId))
                   .arg(sessiondefaults::customizedFieldCount(session.workflowId)),
               8000);
    return true;
}

bool CompareWindow::resetActiveSessionDefault()
{
    const int idx = activeSessionIndex();
    if (idx < 0 || !workflowStack_ || workflowStack_->currentWidget() == workbenchPage_) {
        return false;
    }
    const QString wfId = sessions_.at(idx).workflowId;
    if (!sessiondefaults::supportedWorkflowIds().contains(wfId)) {
        return false;
    }
    sessiondefaults::clearDefaultState(wfId);
    updateSessionDefaultActions();
    showStatus(text("已恢复「%1」的新建默认规则为出厂设置。")
                   .arg(sessiondefaults::workflowDisplayName(wfId)),
               8000);
    return true;
}

bincompare::CompareWorkspace CompareWindow::currentWorkspace()
{
    captureSessionState(activeSessionIndex());
    bincompare::CompareWorkspace workspace;
    QRect windowGeometry = isMaximized() ? normalGeometry() : geometry();
    if (!windowGeometry.isValid()) {
        windowGeometry = geometry();
    }
    workspace.windowX = windowGeometry.x();
    workspace.windowY = windowGeometry.y();
    workspace.windowWidth = windowGeometry.width();
    workspace.windowHeight = windowGeometry.height();
    workspace.maximized = isMaximized();
    workspace.activeSessionId = activeSessionId_.isEmpty()
        ? QStringLiteral("workbench")
        : activeSessionId_;

    for (int index = 0; index < sessions_.size(); ++index) {
        OpenSession& session = sessions_[index];
        session.state = workflowState(session.workflowId, session.page);
        bincompare::WorkspaceEntry entry;
        entry.sessionId = session.sessionId;
        entry.workflowId = session.workflowId;
        entry.title = session.title;
        entry.state = session.state;
        entry.locked = session.locked;
        workspace.entries.append(entry);
    }
    return workspace;
}

bool CompareWindow::validateWorkspaceForWindow(
    const bincompare::CompareWorkspace& workspace,
    QString* error) const
{
    if (!bincompare::validateCompareWorkspace(workspace, error)) {
        return false;
    }

    for (const bincompare::WorkspaceEntry& entry : workspace.entries) {
        if (!workflowfactory::validateWorkflowState(entry.workflowId, entry.state, error)) {
            return false;
        }
    }
    return true;
}

bool CompareWindow::validateWorkspaceEntry(
    const bincompare::WorkspaceEntry& entry,
    QString* error) const
{
    bincompare::CompareWorkspace workspace;
    workspace.activeSessionId = entry.sessionId;
    workspace.entries.append(entry);
    return validateWorkspaceForWindow(workspace, error);
}

bool CompareWindow::applyWorkflowState(const QString& workflowId,
                                       QWidget* page,
                                       const QJsonObject& state,
                                       QString* error)
{
    if (!page) {
        if (error) *error = text("无法创建工作区页面：") + workflowId;
        return false;
    }
    auto* wf = workflowContract(page);
    if (!wf) {
        if (error) *error = text("不支持恢复工作流：") + workflowId;
        return false;
    }
    return wf->restoreWorkflowSessionState(state, error);
}

bool CompareWindow::applyWorkspace(const bincompare::CompareWorkspace& workspace,
                                   QString* error)
{
    QVector<OpenSession> stagedSessions;
    for (const bincompare::WorkspaceEntry& entry : workspace.entries) {
        QWidget* page = createWorkflowPage(entry.workflowId);
        if (!page) {
            if (error) *error = text("无法创建工作区页面：") + entry.workflowId;
            for (const OpenSession& staged : stagedSessions) {
                delete staged.page;
            }
            return false;
        }
        if (!applyWorkflowState(entry.workflowId, page, entry.state, error)) {
            delete page;
            for (const OpenSession& staged : stagedSessions) {
                delete staged.page;
            }
            return false;
        }
        if (auto* wf = workflowContract(page)) {
            wf->onRestoredFromPersistence(true);
        }
        const QJsonObject restoredState = workflowState(entry.workflowId, page);
        OpenSession session;
        session.sessionId = entry.sessionId;
        session.workflowId = entry.workflowId;
        session.title = entry.title;
        session.page = page;
        session.contract = workflowContract(page);
        session.state = restoredState;
        session.baselineState = restoredState;
        session.locked = entry.locked;
        session.dirty = false;
        stagedSessions.append(session);
    }

    clearOpenSessions();
    for (const OpenSession& session : stagedSessions) {
        addSession(session.sessionId,
                   session.workflowId,
                   session.title,
                   session.page,
                   session.state,
                   false,
                   session.locked);
        if (!sessions_.isEmpty()) {
            sessions_.last().trackParamDirty = true;
        }
    }

    if (isMaximized()) {
        showNormal();
    }
    resize(workspace.windowWidth, workspace.windowHeight);
    move(workspace.windowX, workspace.windowY);
    if (workspace.maximized) {
        showMaximized();
    }

    if (workspace.activeSessionId == QLatin1String("workbench")) {
        showWorkbench();
    } else {
        const int index = sessionIndex(workspace.activeSessionId);
        if (!activateSession(index)) {
            if (error) *error = text("无法激活工作区会话：")
                + workspace.activeSessionId;
            return false;
        }
    }
    return true;
}

bool CompareWindow::hasRunningTask() const
{
    for (const OpenSession& session : sessions_) {
        if (taskRunning(session)) {
            return true;
        }
    }
    return false;
}

bool CompareWindow::saveWorkspaceFile(const QString& path, QString* error)
{
    if (hasRunningTask()) {
        if (error) *error = text("当前任务正在运行，不能保存稳定工作区。");
        return false;
    }
    const bincompare::CompareWorkspace workspace = currentWorkspace();
    if (!validateWorkspaceForWindow(workspace, error)) {
        return false;
    }
    if (!bincompare::saveCompareWorkspace(path, workspace, error)) {
        return false;
    }
    for (int index = 0; index < sessions_.size(); ++index) {
        sessions_[index].baselineState = sessions_.at(index).state;
        sessions_[index].dirty = false;
        sessions_[index].trackParamDirty = true;
        updateSessionTab(index);
    }
    return true;
}

bool CompareWindow::loadWorkspaceFile(const QString& path, QString* error)
{
    if (hasRunningTask()) {
        if (error) *error = text("当前任务正在运行，不能载入工作区。");
        return false;
    }
    bincompare::CompareWorkspace workspace;
    if (!bincompare::loadCompareWorkspace(path, &workspace, error)
        || !validateWorkspaceForWindow(workspace, error)) {
        return false;
    }
    captureSessionState(activeSessionIndex());
    int dirtyCount = 0;
    bool hasBinaryEdits = false;
    for (const OpenSession& session : sessions_) {
        if (session.workflowId == QLatin1String("binary") && pageHasUnsavedEdits(session)) {
            hasBinaryEdits = true;
        }
        if (hasBlockingParamDirty(session) || pageHasUnsavedEdits(session)) {
            ++dirtyCount;
        }
    }
    if ((dirtyCount > 0 || hasBinaryEdits)
        && QMessageBox::question(
               this,
               text("载入工作区"),
               text("载入会关闭当前 %1 个未保存会话（参数或文本修改）%2。继续并放弃这些修改吗？")
                   .arg(dirtyCount)
                   .arg(hasBinaryEdits ? text("，以及未保存的字节修改") : QString()),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        if (error) error->clear();
        return false;
    }
    return applyWorkspace(workspace, error);
}

void CompareWindow::saveWorkspaceAs()
{
    const QString path = QFileDialog::getSaveFileName(
        this,
        text("保存完整工作区"),
        text("compare-workspace.bfcworkspace"),
        text("Compare 工作区 (*.bfcworkspace)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!saveWorkspaceFile(path, &error)) {
        QMessageBox::warning(this, text("保存工作区失败"), error);
        return;
    }
    showStatus(text("完整工作区已保存：") + path, 10000);
}

void CompareWindow::loadWorkspace()
{
    const QString path = QFileDialog::getOpenFileName(
        this,
        text("载入完整工作区"),
        QString(),
        text("Compare 工作区 (*.bfcworkspace);;所有文件 (*.*)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!loadWorkspaceFile(path, &error)) {
        if (!error.isEmpty()) {
            QMessageBox::warning(this, text("载入工作区失败"), error);
        }
        return;
    }
    showStatus(text("完整工作区已恢复：") + path, 10000);
}
