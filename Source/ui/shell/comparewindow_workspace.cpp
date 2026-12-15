#include "comparewindow_internal.h"

using namespace comparewindow_detail;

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

