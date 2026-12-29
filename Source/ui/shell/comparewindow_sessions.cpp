#include "comparewindow.h"

#include "apptheme.h"
#include "helpdialog.h"
#include "iworkflowpage.h"
#include "sessiondefaults.h"
#include "settingsstore.h"
#include "splitsessionview.h"
#include "tabsessionstore.h"
#include "windowmenuactionbinder.h"
#include "workflowfactory.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QStackedWidget>
#include <QUuid>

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

void CompareWindow::renameHomeSession(int index, const QString& title)
{
    QString error;
    if (!renameSavedSession(index, title, &error)) QMessageBox::warning(this, text("重命名会话失败"), error);
}

void CompareWindow::removeHomeSession(int index)
{
    if (QMessageBox::question(this, text("删除保存记录"),
                              text("只从 Compare 的保存会话列表中移除此记录；不会删除会话文件或左右输入文件。继续吗？"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    QString error;
    if (!removeSavedSession(index, &error)) QMessageBox::warning(this, text("删除会话失败"), error);
}

void CompareWindow::lockHome(int index, bool locked)
{
    QString error;
    if (!lockSaved(index, locked, &error)) QMessageBox::warning(this, text("修改锁定状态失败"), error);
}

void CompareWindow::promptHomeSessionFolder(int index)
{
    const QStringList paths = store_->rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    const QString current = settingsstore::readSavedSessionFolder(paths.at(index));
    bool ok = false;
    const QString folder = QInputDialog::getText(
        this, text("设置会话分组"),
        text("请输入分组路径（支持多级，用 / 分隔，例如：项目/后端/API；留空归入“默认”）："),
        QLineEdit::Normal, current, &ok).trimmed();
    if (!ok) return;
    store_->setHomeSessionFolder(index, folder);
}

int CompareWindow::openHomeSessionFolder(const QString& folderPath)
{
    const QString normTarget = settingsstore::normalizeSessionFolderPath(folderPath);
    const bool matchDefault = normTarget.isEmpty();
    const QStringList paths = store_->rememberedSessionPaths();
    int opened = 0;
    for (const QString& p : paths) {
        const QString f = settingsstore::readSavedSessionFolder(p);
        const bool match = matchDefault ? f.isEmpty() : (f == normTarget || f.startsWith(normTarget + QLatin1Char('/')));
        QString error;
        if (match && loadSessionFile(p, &error)) ++opened;
    }
    if (opened > 0) {
        const int idx = store_->activeSessionIndex();
        if (idx >= 0) {
            const auto& s = store_->at(idx);
            const QStringList vis = workflowfactory::visibleSessionPaths(s.workflowId, s.state);
            if (!vis.value(0).trimmed().isEmpty() && !vis.value(1).trimmed().isEmpty()
                && QFileInfo::exists(vis.value(0).trimmed()) && QFileInfo::exists(vis.value(1).trimmed())) {
                startWorkflowCompare(s.page);
            }
        }
        showStatus(text("已批量打开分组中的 %1 个会话。").arg(opened), 4500);
    }
    return opened;
}

void CompareWindow::launchWorkflow(const QString& workflowId)
{
    if (workflowId == QLatin1String("clipboard")) {
        openSession(QStringLiteral("text"));
        const int idx = store_->activeSessionIndex();
        if (idx >= 0) {
            if (auto* clip = dynamic_cast<IClipboardWorkflowPage*>(store_->at(idx).page)) {
                clip->enterWorkflowClipboardMode();
            }
        }
    } else if (workflowId == QLatin1String("help")) {
        QString activeWorkflow;
        if (isOnWorkflowPage() && store_) {
            const int idx = store_->activeSessionIndex();
            if (idx >= 0 && idx < store_->count()) activeWorkflow = store_->at(idx).workflowId;
        }
        HelpDialog::openForWorkflow(activeWorkflow, this);
    } else if (workflowId == QLatin1String("about")) {
        HelpDialog::openPage(HelpDialog::SoftwareInformationPage, this);
    } else if (workflowId == QLatin1String("settings")) {
        showSettings();
    } else {
        openSession(workflowId);
    }
}

void CompareWindow::openHomeSession(const QString& group, int index)
{
    if (group == QLatin1String("saved")) {
        const QStringList paths = store_->rememberedSessionPaths();
        if (index < 0 || index >= paths.size()) return;
        QString error;
        if (!loadSessionFile(paths.at(index), &error)) {
            QMessageBox::warning(this, text("载入失败"), error);
            return;
        }
        const int idx = store_->activeSessionIndex();
        if (idx >= 0) {
            const auto& s = store_->at(idx);
            const QStringList vis = workflowfactory::visibleSessionPaths(s.workflowId, s.state);
            if (!vis.value(0).trimmed().isEmpty() && !vis.value(1).trimmed().isEmpty()
                && QFileInfo::exists(vis.value(0).trimmed()) && QFileInfo::exists(vis.value(1).trimmed())) {
                startWorkflowCompare(s.page);
            }
        }
        return;
    }
    if (group == QLatin1String("auto") && index == 0) {
        settingsstore::AutoSessionRecord record;
        if (!settingsstore::readAutoSessionRecord(&record)) return;
        const QString targetWf = record.workflowId.trimmed().isEmpty()
            ? QStringLiteral("binary") : record.workflowId.trimmed();
        int idx = store_->activeSessionIndex();
        bool reuse = idx >= 0 && store_->at(idx).workflowId == targetWf
            && workflowStack_ && workflowStack_->currentWidget() == store_->at(idx).page
            && store_->at(idx).contract && !store_->at(idx).contract->isBusy()
            && !store_->at(idx).contract->hasUnsavedChanges();
        if (reuse) {
            const QStringList paths = workflowfactory::visibleSessionPaths(
                targetWf, store_->at(idx).contract->workflowSessionState());
            reuse = paths.value(0).trimmed().isEmpty() && paths.value(1).trimmed().isEmpty();
        }
        if (!reuse) { openSession(targetWf); idx = store_->activeSessionIndex(); }
        if (idx < 0 || !store_->at(idx).contract) return;
        QString err;
        if (!store_->at(idx).contract->restoreWorkflowSessionState(record.state, &err)) return;
        const QStringList vis = workflowfactory::visibleSessionPaths(record.workflowId, record.state);
        const bool canAuto = !vis.value(0).trimmed().isEmpty() && !vis.value(1).trimmed().isEmpty()
            && QFileInfo::exists(vis.value(0).trimmed()) && QFileInfo::exists(vis.value(1).trimmed());
        store_->at(idx).contract->setDropStatus(canAuto
            ? text("已恢复上次比较会话，正在开始比较。")
            : text("已从主页恢复上次比较会话，请确认路径后按 F5 开始比较。"));
        store_->saveAutoSession(workflowStack_);
        if (canAuto) startWorkflowCompare(store_->at(idx).page);
    }
}

void CompareWindow::editHomeSession(const QString& group, int index)
{
    if (group != QLatin1String("saved")) return;
    const QStringList paths = store_->rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    QString error;
    if (!loadSessionFile(paths.at(index), &error)) QMessageBox::warning(this, text("载入失败"), error);
}

CompareWindow* CompareWindow::openNewWindow()
{
    auto* win = new CompareWindow();
    win->setAttribute(Qt::WA_DeleteOnClose);
    win->move(pos() + QPoint(28, 28));
    win->show();
    win->raise();
    win->activateWindow();
    return win;
}

bool CompareWindow::isSplitViewActive() const
{
    return splitView_ && splitView_->isSplitActive();
}

bool CompareWindow::toggleSplitSession(int index)
{
    if (!splitView_ || !workflowStack_ || !store_) return false;
    if (index < 0 && splitView_->isSplitActive()) {
        splitView_->clearSecondary(workflowStack_);
        showStatus(text("已取消分屏视图。"), 4000);
        return false;
    }
    if (store_->count() < 2) {
        showStatus(text("请至少打开两个会话标签后再使用分屏视图。"), 5000);
        return false;
    }
    int activeIdx = store_->activeSessionIndex();
    if (activeIdx < 0 || !isOnWorkflowPage()) {
        activateSession(0);
        activeIdx = store_->activeSessionIndex();
    }
    int targetIdx = index;
    if (targetIdx < 0 || targetIdx >= store_->count() || targetIdx == activeIdx) {
        targetIdx = (activeIdx + 1) % store_->count();
    }
    const auto& target = store_->at(targetIdx);
    if (!target.page) return false;
    if (splitView_->isSplitActive() && splitView_->secondarySessionId() == target.sessionId) {
        splitView_->clearSecondary(workflowStack_);
        showStatus(text("已取消分屏视图。"), 4000);
        return false;
    }
    embedWorkflowPage(target.workflowId, target.page);
    const QString disp = sessionDisplayTitle(targetIdx);
    splitView_->setSecondarySession(target.sessionId, disp, target.page);
    showStatus(text("已在右侧分屏打开「%1」。").arg(disp), 5000);
    return true;
}

QWidget* CompareWindow::focusedOrPrimaryWorkflowPage() const
{
    if (splitView_ && splitView_->isSplitActive()) {
        if (QWidget* sec = splitView_->secondaryPage()) {
            if (QWidget* fw = QApplication::focusWidget()) {
                if (fw == sec || sec->isAncestorOf(fw)) return sec;
            }
        }
    }
    return workflowStack_ ? workflowStack_->currentWidget() : nullptr;
}

QString CompareWindow::sessionDisplayTitle(int index) const
{
    if (!store_ || index < 0 || index >= store_->count()) return {};
    const auto& session = store_->at(index);
    QString displayTitle = session.title;
    if (const auto* desc = workflowfactory::findWorkflow(session.workflowId)) {
        const QString lp = !desc->leftPathKey.isEmpty()
            ? session.state.value(desc->leftPathKey).toString().trimmed() : QString();
        const QString rp = !desc->rightPathKey.isEmpty()
            ? session.state.value(desc->rightPathKey).toString().trimmed() : QString();
        const QString base = TabSessionStore::workflowTitle(session.workflowId);
        const bool isDefaultTitle = session.savedPath.isEmpty()
            && (session.title == base || session.title.startsWith(base + text(" (")));
        if (isDefaultTitle && (!lp.isEmpty() || !rp.isEmpty())) {
            const auto shortName = [](const QString& raw) -> QString {
                if (raw.isEmpty()) return {};
                const QString cleaned = QDir::cleanPath(QDir::fromNativeSeparators(raw));
                const QFileInfo fi(cleaned);
                return fi.fileName().isEmpty() ? cleaned : fi.fileName();
            };
            const QString ln = shortName(lp);
            const QString rn = shortName(rp);
            if (!ln.isEmpty() && !rn.isEmpty()) {
                displayTitle = (ln.compare(rn, Qt::CaseInsensitive) == 0) ? ln : (ln + text(" ↔ ") + rn);
            } else {
                displayTitle = !ln.isEmpty() ? ln : rn;
            }
        }
    }
    return displayTitle;
}

bool CompareWindow::detachSessionToNewWindow(int index, const QPoint& globalPos)
{
    if (index < 0 || index >= store_->count()) return false;
    if (splitView_ && splitView_->secondarySessionId() == store_->at(index).sessionId) {
        splitView_->clearSecondary(workflowStack_);
    }
    if (TabSessionStore::taskRunning(store_->at(index))) {
        showStatus(text("当前标签任务仍在运行，请等待结束后再移出到新窗口。"), 6000);
        return false;
    }
    store_->captureState(index);
    const auto snapshot = store_->at(index);
    auto* win = new CompareWindow();
    win->setAttribute(Qt::WA_DeleteOnClose);
    win->move(!globalPos.isNull() ? globalPos - QPoint(120, 24) : pos() + QPoint(32, 32));
    win->show();
    QString error;
    if (QWidget* newPage = win->createWorkflowPage(snapshot.workflowId)) {
        TabSessionStore::applyWorkflowState(snapshot.workflowId, newPage, snapshot.state, &error);
        win->addSession(QUuid::createUuid().toString(QUuid::WithoutBraces),
                        snapshot.workflowId, snapshot.title, newPage,
                        snapshot.state, true, snapshot.locked, snapshot.savedPath);
    }
    win->raise();
    win->activateWindow();
    if (store_->count() > 1) closeSession(index);
    return true;
}

void CompareWindow::saveSession()
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0) { showStatus(text("当前没有可保存的会话。"), 5000); return; }
    if (store_->at(idx).savedPath.isEmpty()) { saveSessionAs(); return; }
    QString error;
    if (!saveCurrentSessionFile(store_->at(idx).savedPath, false, &error)) {
        QMessageBox::warning(this, text("保存会话失败"), error);
    }
}

void CompareWindow::saveSessionAs()
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0) { showStatus(text("当前没有可保存的会话。"), 5000); return; }
    QString path = QFileDialog::getSaveFileName(
        this, text("会话另存为"), store_->at(idx).title + text(".bfcsession"),
        text("Compare 会话 (*.bfcsession)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += text(".bfcsession");
    QString error;
    if (!saveCurrentSessionFile(path, true, &error)) QMessageBox::warning(this, text("会话另存失败"), error);
}

void CompareWindow::exportSessionScript()
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0) { showStatus(text("当前没有可导出的活动比较会话。"), 5000); return; }
    QString path = QFileDialog::getSaveFileName(
        this, text("导出自动化脚本 (@script.txt)"), store_->at(idx).title + QStringLiteral("_script.txt"),
        text("Compare 自动化脚本 (*.txt)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".txt");
    QString error;
    if (!exportCurrentSessionScript(path, &error)) QMessageBox::warning(this, text("导出脚本失败"), error);
}

void CompareWindow::saveActiveOrSession()
{
    if (auto* wf = workflowContract(focusedOrPrimaryWorkflowPage());
        wf && wf->hasUnsavedChanges()) {
        wf->saveUnsavedChanges();
        return;
    }
    const int idx = store_->activeSessionIndex();
    if (idx >= 0 && !store_->at(idx).savedPath.isEmpty()) { saveSession(); return; }
    showStatus(text("当前没有未保存的文件修改；如需保存会话配置，请使用菜单「会话 → 保存会话」。"), 5000);
}

void CompareWindow::loadSession()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("载入会话"), QString(), text("Compare 会话 (*.bfcsession);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QString error;
    if (!loadSessionFile(path, &error)) QMessageBox::warning(this, text("载入会话失败"), error);
}

void CompareWindow::lockSession(bool locked)
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0 || store_->at(idx).savedPath.isEmpty()) {
        if (menuBinder_ && menuBinder_->lockSessionAction()) menuBinder_->lockSessionAction()->setChecked(false);
        showStatus(text("请先保存当前会话，再切换锁定状态。"), 5000);
        return;
    }
    const int savedIndex = store_->rememberedSessionPaths().indexOf(store_->at(idx).savedPath);
    QString error;
    if (savedIndex < 0 || !lockSaved(savedIndex, locked, &error)) {
        if (menuBinder_ && menuBinder_->lockSessionAction()) menuBinder_->lockSessionAction()->setChecked(store_->at(idx).locked);
        QMessageBox::warning(this, text("修改锁定状态失败"), error);
        return;
    }
    (*store_)[idx].locked = locked;
    updateSessionTab(idx);
    showStatus(locked ? text("会话已锁定。") : text("会话已解锁。"), 10000);
}

void CompareWindow::saveWorkspaceAs()
{
    const QString path = QFileDialog::getSaveFileName(
        this, text("保存完整工作区"), text("compare-workspace.bfcworkspace"),
        text("Compare 工作区 (*.bfcworkspace)"));
    if (path.isEmpty()) return;
    QString error;
    if (!saveWorkspaceFile(path, &error)) { QMessageBox::warning(this, text("保存工作区失败"), error); return; }
    showStatus(text("完整工作区已保存：") + path, 10000);
}

void CompareWindow::loadWorkspace()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("载入完整工作区"), QString(), text("Compare 工作区 (*.bfcworkspace);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QString error;
    if (!loadWorkspaceFile(path, &error)) {
        if (!error.isEmpty()) QMessageBox::warning(this, text("载入工作区失败"), error);
        return;
    }
    showStatus(text("完整工作区已恢复：") + path, 10000);
}

bool CompareWindow::saveActiveSessionAsDefault()
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0 || !isOnWorkflowPage()) {
        showStatus(text("请先打开一个比较会话页面，再将其规则设为新建默认值。"), 6000);
        return false;
    }
    const auto& session = store_->at(idx);
    if (TabSessionStore::taskRunning(session)) {
        showStatus(text("当前比较任务正在运行，请稍后再保存默认模板。"), 6000);
        return false;
    }
    if (!sessiondefaults::saveDefaultState(session.workflowId,
                                           TabSessionStore::workflowState(session.workflowId, session.page))) {
        showStatus(text("当前工作流暂不支持保存自定义默认模板。"), 6000);
        return false;
    }
    if (menuBinder_) menuBinder_->updateSessionDefaultActions(true, session.workflowId, false);
    showStatus(text("已将当前「%1」规则保存为新建默认模板（%2 项规则）。")
                   .arg(sessiondefaults::workflowDisplayName(session.workflowId))
                   .arg(sessiondefaults::customizedFieldCount(session.workflowId)), 8000);
    return true;
}

bool CompareWindow::resetActiveSessionDefault()
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0 || !isOnWorkflowPage()) return false;
    const QString wfId = store_->at(idx).workflowId;
    if (!sessiondefaults::supportedWorkflowIds().contains(wfId)) return false;
    sessiondefaults::clearDefaultState(wfId);
    if (menuBinder_) menuBinder_->updateSessionDefaultActions(true, wfId, TabSessionStore::taskRunning(store_->at(idx)));
    showStatus(text("已恢复「%1」的新建默认规则为出厂设置。").arg(sessiondefaults::workflowDisplayName(wfId)), 8000);
    return true;
}

void CompareWindow::printActivePage(bool exportPdf)
{
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    if (!current || current == workbenchPage_) return;
    if (auto* wf = workflowContract(current); wf && wf->supportsPrint()) {
        exportPdf ? wf->promptWorkflowExportPdf() : wf->printWorkflowPreview();
        return;
    }
    showStatus(text("当前视图暂不支持直接打印或导出 PDF，可使用页面内的报告导出功能。"), 6000);
}
