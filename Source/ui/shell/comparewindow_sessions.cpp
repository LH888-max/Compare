#include "comparewindow_internal.h"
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
