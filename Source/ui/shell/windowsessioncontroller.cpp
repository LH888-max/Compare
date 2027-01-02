#include "windowsessioncontroller.h"

#include "apptheme.h"
#include "folderchildnavigator.h"
#include "helpdialog.h"
#include "iworkflowpage.h"
#include "sessiondefaults.h"
#include "sessionfolderrulesdialog.h"
#include "sessionfoldertree.h"
#include "sessionscriptexportdialog.h"
#include "settingsstore.h"
#include "splitsessionview.h"
#include "tabsessionstore.h"
#include "windowmenuactionbinder.h"
#include "workflowfactory.h"
#include "workflowid.h"
#include "i18n.h"

#include <QAction>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QStackedWidget>

namespace {


IWorkflowPage* workflowContract(QWidget* page)
{
    return page ? dynamic_cast<IWorkflowPage*>(page) : nullptr;
}

} // namespace

WindowSessionController::WindowSessionController(QMainWindow* owner,
                                                 TabSessionStore* store,
                                                 Callbacks callbacks)
    : owner_(owner),
      store_(store),
      cb_(std::move(callbacks))
{
}

bool WindowSessionController::openStartup()
{
    QStackedWidget* stack = cb_.workflowStack ? cb_.workflowStack() : nullptr;
    const QString page = apptheme::startupPage();
    if (page == QLatin1String("binary")) {
        cb_.openSession(QStringLiteral("binary"));
        if (auto* wf = workflowContract(stack ? stack->currentWidget() : nullptr)) {
            wf->setDropStatus(i18n::tr("已打开新的二进制比较页，请选择左右文件后按 F5 开始比较；需要会话主页可点击左上角“主页”。"));
        }
        const int idx = store_->activeSessionIndex();
        return idx >= 0 && store_->at(idx).workflowId == QLatin1String("binary");
    }
    if (page == QLatin1String("text") || page == QLatin1String("folder")) {
        cb_.openSession(page);
        const int idx = store_->activeSessionIndex();
        return idx >= 0 && store_->at(idx).workflowId == page;
    }
    cb_.showWorkbench();
    return stack && stack->currentWidget() == (cb_.workbenchPage ? cb_.workbenchPage() : nullptr);
}

bool WindowSessionController::saveCurrentSessionFile(const QString& path,
                                                     bool saveAsCopy,
                                                     QString* error)
{
    if (!store_->saveCurrentSessionFile(path, saveAsCopy, error)) return false;
    cb_.showStatus(i18n::tr("会话已保存：") + path, 10000);
    return true;
}

bool WindowSessionController::exportCurrentSessionScript(const QString& path, QString* error)
{
    if (!store_->exportCurrentSessionScript(path, error)) return false;
    cb_.showStatus(i18n::tr("自动化脚本已导出：") + path, 10000);
    return true;
}

bool WindowSessionController::loadSessionFile(const QString& path, QString* error)
{
    bincompare::WorkspaceEntry entry;
    if (!store_->loadSessionEntry(path, &entry, error)) return false;
    QWidget* page = cb_.createWorkflowPage(entry.workflowId);
    if (!page) {
        if (error) *error = i18n::tr("无法创建会话页面：") + entry.workflowId;
        return false;
    }
    if (!TabSessionStore::applyWorkflowState(entry.workflowId, page, entry.state, error)) {
        cb_.destroyDetachedPage(page);
        return false;
    }
    if (auto* wf = workflowContract(page)) wf->onRestoredFromPersistence(false);
    cb_.addSession(entry.sessionId, entry.workflowId, entry.title, page, entry.state,
                   true, entry.locked, QDir::toNativeSeparators(path));
    store_->rememberSession(path);
    cb_.showStatus(i18n::tr("已载入保存的会话：") + path, 10000);
    return true;
}

bool WindowSessionController::saveWorkspaceFile(const QString& path, QString* error)
{
    QRect winGeo = owner_->isMaximized() ? owner_->normalGeometry() : owner_->geometry();
    if (!winGeo.isValid()) winGeo = owner_->geometry();
    return store_->saveWorkspaceFile(path, winGeo, owner_->isMaximized(), error);
}

bool WindowSessionController::applyWorkspace(const bincompare::CompareWorkspace& workspace,
                                             QString* error)
{
    QVector<TabSessionStore::OpenSession> staged;
    for (const auto& entry : workspace.entries) {
        QWidget* page = cb_.createWorkflowPage(entry.workflowId);
        if (!page) {
            if (error) *error = i18n::tr("无法创建工作区页面：") + entry.workflowId;
            for (const auto& s : staged) cb_.destroyDetachedPage(s.page);
            return false;
        }
        if (!TabSessionStore::applyWorkflowState(entry.workflowId, page, entry.state, error)) {
            cb_.destroyDetachedPage(page);
            for (const auto& s : staged) cb_.destroyDetachedPage(s.page);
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
    cb_.clearOpenSessions();
    for (const auto& s : staged) {
        cb_.addSession(s.sessionId, s.workflowId, s.title, s.page, s.state, false, s.locked, QString());
        if (!store_->isEmpty() && !TabSessionStore::isReadOnlyWorkflow(s.workflowId)) {
            (*store_)[store_->count() - 1].trackParamDirty = true;
        }
    }
    if (owner_->isMaximized()) owner_->showNormal();
    owner_->resize(workspace.windowWidth, workspace.windowHeight);
    owner_->move(workspace.windowX, workspace.windowY);
    if (workspace.maximized) owner_->showMaximized();
    if (workspace.activeSessionId == QLatin1String("workbench")) {
        cb_.showWorkbench();
    } else if (!cb_.activateSession(store_->sessionIndex(workspace.activeSessionId))) {
        if (error) *error = i18n::tr("无法激活工作区会话：") + workspace.activeSessionId;
        return false;
    }
    return true;
}

bool WindowSessionController::loadWorkspaceFile(const QString& path, QString* error)
{
    bincompare::CompareWorkspace workspace;
    if (!store_->loadWorkspaceData(path, &workspace, error)) return false;
    store_->captureState(store_->activeSessionIndex());
    int dirtyCount = 0;
    bool hasBinaryEdits = false;
    store_->dirtySummary(&dirtyCount, nullptr, &hasBinaryEdits);
    if ((dirtyCount > 0 || hasBinaryEdits)
        && QMessageBox::question(
               owner_, i18n::tr("载入工作区"),
               i18n::tr("载入会关闭当前 %1 个未保存会话（参数或文本修改）%2。继续并放弃这些修改吗？")
                   .arg(dirtyCount).arg(hasBinaryEdits ? i18n::tr("，以及未保存的字节修改") : QString()),
               QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        if (error) error->clear();
        return false;
    }
    return applyWorkspace(workspace, error);
}

void WindowSessionController::renameHomeSession(int index, const QString& title)
{
    QString error;
    if (!store_->renameSavedSession(index, title, &error)) {
        QMessageBox::warning(owner_, i18n::tr("重命名会话失败"), error);
    }
}

void WindowSessionController::removeHomeSession(int index)
{
    if (QMessageBox::question(owner_, i18n::tr("删除保存记录"),
                              i18n::tr("只从 Compare 的保存会话列表中移除此记录；不会删除会话文件或左右输入文件。继续吗？"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!store_->removeSavedSession(index, &error)) {
        QMessageBox::warning(owner_, i18n::tr("删除会话失败"), error);
    }
}

void WindowSessionController::lockHome(int index, bool locked)
{
    QString error;
    if (!store_->lockSaved(index, locked, &error)) {
        QMessageBox::warning(owner_, i18n::tr("修改锁定状态失败"), error);
    }
}

void WindowSessionController::setHomeSessionInheritRules(int index, bool inherit)
{
    QString error;
    if (!store_->setSavedSessionInheritRules(index, inherit, &error)) {
        QMessageBox::warning(owner_, i18n::tr("修改继承设置失败"), error);
    } else {
        cb_.showStatus(inherit
                           ? i18n::tr("已启用分组规则继承：下次打开将自动继承父分组规则。")
                           : i18n::tr("已关闭分组规则继承：该会话将仅使用自身保存的规则。"),
                       5000);
    }
}

void WindowSessionController::promptHomeSessionFolder(int index)
{
    const QStringList paths = store_->rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    const QString current = settingsstore::readSavedSessionFolder(paths.at(index));
    bool ok = false;
    const QString folder = QInputDialog::getText(
        owner_, i18n::tr("设置会话分组"),
        i18n::tr("请输入分组路径（支持多级，用 / 分隔，例如：项目/后端/API；留空归入“默认”）："),
        QLineEdit::Normal, current, &ok).trimmed();
    if (!ok) return;
    store_->setHomeSessionFolder(index, folder);
}

void WindowSessionController::promptCreateHomeSessionFolder(const QString& parentPath)
{
    const QString normParent = settingsstore::normalizeSessionFolderPath(parentPath);
    bool ok = false;
    const QString name = QInputDialog::getText(
        owner_,
        normParent.isEmpty() ? i18n::tr("新建会话分组") : i18n::tr("新建子分组"),
        normParent.isEmpty()
            ? i18n::tr("请输入新分组名称（支持多级，如：项目/后端）：")
            : i18n::tr("在「%1」下新建子分组名称：").arg(normParent),
        QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    const QString fullPath = normParent.isEmpty() ? name : (normParent + QLatin1Char('/') + name);
    QString error;
    if (!store_->createSessionFolder(fullPath, &error)) {
        QMessageBox::warning(owner_, i18n::tr("新建分组失败"), error);
    } else {
        cb_.showStatus(i18n::tr("已新建会话分组「%1」。").arg(settingsstore::normalizeSessionFolderPath(fullPath)), 4500);
    }
}

void WindowSessionController::promptRenameHomeSessionFolder(const QString& folderPath)
{
    const QString norm = settingsstore::normalizeSessionFolderPath(folderPath);
    if (norm.isEmpty()) return;
    bool ok = false;
    const QString next = QInputDialog::getText(
        owner_, i18n::tr("重命名或移动分组"),
        i18n::tr("请输入新的分组路径（支持 / 调整层级，子分组与规则将同步迁移）："),
        QLineEdit::Normal, norm, &ok).trimmed();
    if (!ok) return;
    QString error;
    if (!store_->renameOrMoveSessionFolder(norm, next, &error)) {
        QMessageBox::warning(owner_, i18n::tr("重命名分组失败"), error);
    } else {
        cb_.showStatus(i18n::tr("分组已更新为「%1」。").arg(settingsstore::normalizeSessionFolderPath(next)), 4500);
    }
}

bool WindowSessionController::moveHomeSessionFolder(const QString& sourceFolderPath,
                                                    const QString& targetParentPath)
{
    const QString src = settingsstore::normalizeSessionFolderPath(sourceFolderPath);
    if (src.isEmpty()) return false;
    const QString leaf = src.section(QLatin1Char('/'), -1);
    const QString dstParent = settingsstore::normalizeSessionFolderPath(targetParentPath);
    const QString dst = dstParent.isEmpty() ? leaf : (dstParent + QLatin1Char('/') + leaf);
    if (dst == src) return false;
    QString error;
    if (!store_->renameOrMoveSessionFolder(src, dst, &error)) {
        cb_.showStatus(error, 5000);
        return false;
    }
    cb_.showStatus(i18n::tr("已将分组「%1」移动到「%2」。").arg(src, dst), 4500);
    return true;
}

void WindowSessionController::promptDeleteHomeSessionFolder(const QString& folderPath)
{
    const QString norm = settingsstore::normalizeSessionFolderPath(folderPath);
    if (norm.isEmpty()) return;
    if (QMessageBox::question(
            owner_, i18n::tr("删除会话分组"),
            i18n::tr("将删除分组「%1」及其子分组和分组规则；分组内的已保存会话不会删除，会自动移至上级分组。继续吗？").arg(norm),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!store_->deleteSessionFolder(norm, true, &error)) {
        QMessageBox::warning(owner_, i18n::tr("删除分组失败"), error);
    } else {
        cb_.showStatus(i18n::tr("已删除分组「%1」。").arg(norm), 4500);
    }
}

void WindowSessionController::editHomeSessionFolderRules(const QString& folderPath)
{
    const QString norm = settingsstore::normalizeSessionFolderPath(folderPath);
    if (norm.isEmpty()) return;
    SessionFolderRulesDialog dlg(norm, owner_);
    if (dlg.exec() != QDialog::Accepted) return;
    sessionfoldertree::writeOwnFolderRules(norm, dlg.configuredRules());
    store_->notifySessionFolderRulesChanged();
    const int count = dlg.configuredRules().ruleCount();
    cb_.showStatus(count > 0
                       ? i18n::tr("已保存分组「%1」的 %2 项继承规则。").arg(norm).arg(count)
                       : i18n::tr("已清空分组「%1」的自定义规则。").arg(norm),
                   5000);
}

int WindowSessionController::openHomeSessionFolder(const QString& folderPath)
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
                cb_.startWorkflowCompare(s.page);
            }
        }
        cb_.showStatus(i18n::tr("已批量打开分组中的 %1 个会话。").arg(opened), 4500);
    }
    return opened;
}

void WindowSessionController::launchWorkflow(const QString& workflowId)
{
    if (workflowId == QLatin1String("clipboard")) {
        cb_.openSession(QStringLiteral("text"));
        const int idx = store_->activeSessionIndex();
        if (idx >= 0) {
            if (auto* clip = dynamic_cast<IClipboardWorkflowPage*>(store_->at(idx).page)) {
                clip->enterWorkflowClipboardMode();
            }
        }
    } else if (workflowId == QLatin1String("help")) {
        QString activeWorkflow;
        if (cb_.isOnWorkflowPage() && store_) {
            const int idx = store_->activeSessionIndex();
            if (idx >= 0 && idx < store_->count()) activeWorkflow = store_->at(idx).workflowId;
        }
        HelpDialog::openForWorkflow(activeWorkflow, owner_);
    } else if (workflowId == QLatin1String("about")) {
        HelpDialog::openPage(HelpDialog::SoftwareInformationPage, owner_);
    } else if (workflowId == QLatin1String("settings")) {
        cb_.showSettings();
    } else {
        cb_.openSession(workflowId);
    }
}

void WindowSessionController::openHomeSession(const QString& group, int index)
{
    QStackedWidget* stack = cb_.workflowStack ? cb_.workflowStack() : nullptr;
    if (group == QLatin1String("saved")) {
        const QStringList paths = store_->rememberedSessionPaths();
        if (index < 0 || index >= paths.size()) return;
        QString error;
        if (!loadSessionFile(paths.at(index), &error)) {
            QMessageBox::warning(owner_, i18n::tr("载入失败"), error);
            return;
        }
        const int idx = store_->activeSessionIndex();
        if (idx >= 0) {
            const auto& s = store_->at(idx);
            const QStringList vis = workflowfactory::visibleSessionPaths(s.workflowId, s.state);
            if (!vis.value(0).trimmed().isEmpty() && !vis.value(1).trimmed().isEmpty()
                && QFileInfo::exists(vis.value(0).trimmed()) && QFileInfo::exists(vis.value(1).trimmed())) {
                cb_.startWorkflowCompare(s.page);
            }
        }
        return;
    }
    if (group == QLatin1String("auto") && index >= 0) {
        const QList<settingsstore::AutoSessionRecord> history =
            settingsstore::readAutoSessionHistory(settingsstore::kMaxAutoSessionHistory);
        if (index >= history.size()) return;
        const settingsstore::AutoSessionRecord& record = history.at(index);
        const QString targetWf = record.workflowId.trimmed().isEmpty()
            ? QStringLiteral("binary") : record.workflowId.trimmed();
        int idx = store_->activeSessionIndex();
        bool reuse = idx >= 0 && store_->at(idx).workflowId == targetWf
            && stack && stack->currentWidget() == store_->at(idx).page
            && store_->at(idx).contract && !store_->at(idx).contract->isBusy()
            && !store_->at(idx).contract->hasUnsavedChanges();
        if (reuse) {
            const QStringList paths = workflowfactory::visibleSessionPaths(
                targetWf, store_->at(idx).contract->workflowSessionState());
            reuse = paths.value(0).trimmed().isEmpty() && paths.value(1).trimmed().isEmpty();
        }
        if (!reuse) { cb_.openSession(targetWf); idx = store_->activeSessionIndex(); }
        if (idx < 0 || !store_->at(idx).contract) return;
        QString err;
        if (!store_->at(idx).contract->restoreWorkflowSessionState(record.state, &err)) return;
        const QStringList vis = workflowfactory::visibleSessionPaths(record.workflowId, record.state);
        const bool canAuto = !vis.value(0).trimmed().isEmpty() && !vis.value(1).trimmed().isEmpty()
            && QFileInfo::exists(vis.value(0).trimmed()) && QFileInfo::exists(vis.value(1).trimmed());
        store_->at(idx).contract->setDropStatus(canAuto
            ? i18n::tr("已恢复上次比较会话，正在开始比较。")
            : i18n::tr("已从主页恢复上次比较会话，请确认路径后按 F5 开始比较。"));
        store_->saveAutoSession(stack);
        if (canAuto) cb_.startWorkflowCompare(store_->at(idx).page);
    }
}

void WindowSessionController::editHomeSession(const QString& group, int index)
{
    if (group != QLatin1String("saved")) return;
    const QStringList paths = store_->rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    QString error;
    if (!loadSessionFile(paths.at(index), &error)) QMessageBox::warning(owner_, i18n::tr("载入失败"), error);
}

bool WindowSessionController::toggleSplitSession(int index)
{
    SplitSessionView* splitView = cb_.splitView ? cb_.splitView() : nullptr;
    QStackedWidget* stack = cb_.workflowStack ? cb_.workflowStack() : nullptr;
    if (!splitView || !stack || !store_) return false;
    if (index < 0 && splitView->isSplitActive()) {
        splitView->clearSecondary(stack);
        cb_.showStatus(i18n::tr("已取消分屏视图。"), 4000);
        return false;
    }
    if (store_->count() < 2) {
        cb_.showStatus(i18n::tr("请至少打开两个会话标签后再使用分屏视图。"), 5000);
        return false;
    }
    int activeIdx = store_->activeSessionIndex();
    if (activeIdx < 0 || !cb_.isOnWorkflowPage()) {
        cb_.activateSession(0);
        activeIdx = store_->activeSessionIndex();
    }
    int targetIdx = index;
    if (targetIdx < 0 || targetIdx >= store_->count() || targetIdx == activeIdx) {
        targetIdx = (activeIdx + 1) % store_->count();
    }
    const auto& target = store_->at(targetIdx);
    if (!target.page) return false;
    if (splitView->isSplitActive() && splitView->secondarySessionId() == target.sessionId) {
        splitView->clearSecondary(stack);
        cb_.showStatus(i18n::tr("已取消分屏视图。"), 4000);
        return false;
    }
    cb_.embedWorkflowPage(target.workflowId, target.page);
    const QString disp = sessionDisplayTitle(targetIdx);
    splitView->setSecondarySession(target.sessionId, disp, target.page);
    cb_.showStatus(i18n::tr("已在右侧分屏打开「%1」。").arg(disp), 5000);
    return true;
}

QString WindowSessionController::sessionDisplayTitle(int index) const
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
            && (session.title == base || session.title.startsWith(base + i18n::tr(" (")));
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
                displayTitle = (ln.compare(rn, Qt::CaseInsensitive) == 0) ? ln : (ln + i18n::tr(" ↔ ") + rn);
            } else {
                displayTitle = !ln.isEmpty() ? ln : rn;
            }
        }
    }
    return displayTitle;
}

bool WindowSessionController::detachSessionToNewWindow(int index, const QPoint& globalPos)
{
    if (index < 0 || index >= store_->count()) return false;
    if (store_->count() <= 1) {
        cb_.showStatus(i18n::tr("当前窗口仅剩这一个会话标签，无需移出到独立新窗口。"), 4500);
        return false;
    }
    SplitSessionView* splitView = cb_.splitView ? cb_.splitView() : nullptr;
    QStackedWidget* stack = cb_.workflowStack ? cb_.workflowStack() : nullptr;
    if (splitView && splitView->secondarySessionId() == store_->at(index).sessionId) {
        splitView->clearSecondary(stack);
    }
    if (TabSessionStore::taskRunning(store_->at(index))) {
        cb_.showStatus(i18n::tr("当前标签任务仍在运行，请等待结束后再移出到新窗口。"), 6000);
        return false;
    }
    store_->captureState(index);
    const auto snapshot = store_->at(index);
    const QPoint targetPos = !globalPos.isNull() ? globalPos - QPoint(120, 24) : owner_->pos() + QPoint(32, 32);
    cb_.spawnDetachedWindow(snapshot.workflowId, snapshot.title, snapshot.state,
                            snapshot.locked, snapshot.savedPath, targetPos);
    if (store_->count() > 1) cb_.closeSession(index);
    return true;
}

void WindowSessionController::saveSession()
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0) { cb_.showStatus(i18n::tr("当前没有可保存的会话。"), 5000); return; }
    if (store_->at(idx).savedPath.isEmpty()) { saveSessionAs(); return; }
    QString error;
    if (!saveCurrentSessionFile(store_->at(idx).savedPath, false, &error)) {
        QMessageBox::warning(owner_, i18n::tr("保存会话失败"), error);
    }
}

void WindowSessionController::saveSessionAs()
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0) { cb_.showStatus(i18n::tr("当前没有可保存的会话。"), 5000); return; }
    QString path = QFileDialog::getSaveFileName(
        owner_, i18n::tr("会话另存为"), store_->at(idx).title + i18n::tr(".bfcsession"),
        i18n::tr("Compare 会话 (*.bfcsession)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += i18n::tr(".bfcsession");
    QString error;
    if (!saveCurrentSessionFile(path, true, &error)) QMessageBox::warning(owner_, i18n::tr("会话另存失败"), error);
}

void WindowSessionController::exportSessionScript()
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0) { cb_.showStatus(i18n::tr("当前没有可导出的活动比较会话。"), 5000); return; }
    const auto& sess = store_->at(idx);
    const QJsonObject state = TabSessionStore::workflowState(sess.workflowId, sess.page);
    SessionScriptExportDialog dlg(sess.workflowId, sess.title, state, owner_);
    dlg.exec();
    if (!dlg.savedScriptPath().isEmpty()) {
        cb_.showStatus(i18n::tr("已导出自动化脚本：") + dlg.savedScriptPath(), 8000);
    }
}

void WindowSessionController::saveActiveOrSession()
{
    if (auto* wf = workflowContract(cb_.focusedOrPrimaryWorkflowPage());
        wf && wf->hasUnsavedChanges()) {
        wf->saveUnsavedChanges();
        return;
    }
    const int idx = store_->activeSessionIndex();
    if (idx >= 0 && !store_->at(idx).savedPath.isEmpty()) { saveSession(); return; }
    cb_.showStatus(i18n::tr("当前没有未保存的文件修改；如需保存当前会话配置，请按 Ctrl+Shift+S 或使用「会话 → 保存会话」。"), 5000);
}

void WindowSessionController::loadSession()
{
    const QString path = QFileDialog::getOpenFileName(
        owner_, i18n::tr("载入会话"), QString(), i18n::tr("Compare 会话 (*.bfcsession);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QString error;
    if (!loadSessionFile(path, &error)) QMessageBox::warning(owner_, i18n::tr("载入会话失败"), error);
}

void WindowSessionController::lockSession(bool locked)
{
    WindowMenuActionBinder* menuBinder = cb_.menuBinder ? cb_.menuBinder() : nullptr;
    const int idx = store_->activeSessionIndex();
    if (idx < 0 || store_->at(idx).savedPath.isEmpty()) {
        if (menuBinder && menuBinder->lockSessionAction()) menuBinder->lockSessionAction()->setChecked(false);
        cb_.showStatus(i18n::tr("请先保存当前会话，再切换锁定状态。"), 5000);
        return;
    }
    const int savedIndex = store_->rememberedSessionPaths().indexOf(store_->at(idx).savedPath);
    QString error;
    if (savedIndex < 0 || !store_->lockSaved(savedIndex, locked, &error)) {
        if (menuBinder && menuBinder->lockSessionAction()) menuBinder->lockSessionAction()->setChecked(store_->at(idx).locked);
        QMessageBox::warning(owner_, i18n::tr("修改锁定状态失败"), error);
        return;
    }
    (*store_)[idx].locked = locked;
    cb_.updateSessionTab(idx);
    cb_.showStatus(locked ? i18n::tr("会话已锁定。") : i18n::tr("会话已解锁。"), 10000);
}

void WindowSessionController::saveWorkspaceAs()
{
    const QString path = QFileDialog::getSaveFileName(
        owner_, i18n::tr("保存完整工作区"), i18n::tr("compare-workspace.bfcworkspace"),
        i18n::tr("Compare 工作区 (*.bfcworkspace)"));
    if (path.isEmpty()) return;
    QString error;
    if (!saveWorkspaceFile(path, &error)) { QMessageBox::warning(owner_, i18n::tr("保存工作区失败"), error); return; }
    cb_.showStatus(i18n::tr("完整工作区已保存：") + path, 10000);
}

void WindowSessionController::loadWorkspace()
{
    const QString path = QFileDialog::getOpenFileName(
        owner_, i18n::tr("载入完整工作区"), QString(), i18n::tr("Compare 工作区 (*.bfcworkspace);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QString error;
    if (!loadWorkspaceFile(path, &error)) {
        if (!error.isEmpty()) QMessageBox::warning(owner_, i18n::tr("载入工作区失败"), error);
        return;
    }
    cb_.showStatus(i18n::tr("完整工作区已恢复：") + path, 10000);
}

bool WindowSessionController::saveActiveSessionAsDefault()
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0 || !cb_.isOnWorkflowPage()) {
        cb_.showStatus(i18n::tr("请先打开一个比较会话页面，再将其规则设为新建默认值。"), 6000);
        return false;
    }
    const auto& session = store_->at(idx);
    if (TabSessionStore::taskRunning(session)) {
        cb_.showStatus(i18n::tr("当前比较任务正在运行，请稍后再保存默认模板。"), 6000);
        return false;
    }
    if (!sessiondefaults::saveDefaultState(session.workflowId,
                                           TabSessionStore::workflowState(session.workflowId, session.page))) {
        cb_.showStatus(i18n::tr("当前工作流暂不支持保存自定义默认模板。"), 6000);
        return false;
    }
    if (WindowMenuActionBinder* menuBinder = cb_.menuBinder ? cb_.menuBinder() : nullptr) {
        menuBinder->updateSessionDefaultActions(true, session.workflowId, false);
    }
    cb_.showStatus(i18n::tr("已将当前「%1」规则保存为新建默认模板（%2 项规则）。")
                       .arg(sessiondefaults::workflowDisplayName(session.workflowId))
                       .arg(sessiondefaults::customizedFieldCount(session.workflowId)), 8000);
    return true;
}

bool WindowSessionController::resetActiveSessionDefault()
{
    const int idx = store_->activeSessionIndex();
    if (idx < 0 || !cb_.isOnWorkflowPage()) return false;
    const QString wfId = store_->at(idx).workflowId;
    if (!sessiondefaults::supportedWorkflowIds().contains(wfId)) return false;
    sessiondefaults::clearDefaultState(wfId);
    if (WindowMenuActionBinder* menuBinder = cb_.menuBinder ? cb_.menuBinder() : nullptr) {
        menuBinder->updateSessionDefaultActions(true, wfId, TabSessionStore::taskRunning(store_->at(idx)));
    }
    cb_.showStatus(i18n::tr("已恢复「%1」的新建默认规则为出厂设置。").arg(sessiondefaults::workflowDisplayName(wfId)), 8000);
    return true;
}

bool WindowSessionController::openRoutedFiles(const QString& leftPath,
                                              const QString& rightPath,
                                              const QString& sourceName,
                                              const QString& parentId,
                                              const QString& relPath)
{
    QStackedWidget* stack = cb_.workflowStack ? cb_.workflowStack() : nullptr;
    FolderChildNavigator* childNav = cb_.childNav ? cb_.childNav() : nullptr;
    const auto finishChild = [this, childNav, &parentId, &relPath, &leftPath, &rightPath]() {
        if (!parentId.isEmpty() && childNav) {
            childNav->bindChild(store_->activeSessionIndex(), parentId, relPath, leftPath, rightPath);
        }
    };
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const QString workflowId = FolderChildNavigator::routeForFiles(leftPath, rightPath);
    if (singleSide) {
        const bool isRight = leftPath.isEmpty();
        const QString& targetPath = isRight ? rightPath : leftPath;
        const QString targetWf = (workflowId == QLatin1String(workflowid::kText) || workflowId == QLatin1String(workflowid::kImage))
            ? workflowId : workflowid::id(workflowid::kBinary);
        cb_.openSession(targetWf);
        if (auto* wf = workflowContract(stack ? stack->currentWidget() : nullptr)) {
            wf->previewWorkflowSingleSide(isRight, targetPath);
            finishChild();
            if (targetWf == QLatin1String(workflowid::kBinary)) {
                wf->setDropStatus(i18n::tr("已从 %1 打开单侧二进制预览。").arg(sourceName));
            } else {
                cb_.showStatus(
                    targetWf == QLatin1String(workflowid::kText)
                        ? i18n::tr("已从 %1 打开单侧文本内容预览。").arg(sourceName)
                        : i18n::tr("已从 %1 打开单侧图像预览。").arg(sourceName),
                    6000);
            }
            return true;
        }
        return false;
    }
    if (workflowId != QLatin1String(workflowid::kBinary)) {
        cb_.openSession(workflowId);
        if (auto* wf = workflowContract(stack ? stack->currentWidget() : nullptr)) {
            if (wf->openWorkflowPair(leftPath, rightPath, true)) {
                finishChild();
                cb_.showStatus(i18n::tr("已从 %1 按类型自动打开两个文件并开始比较。").arg(sourceName), 6000);
                return true;
            }
        }
    }
    cb_.openSession(QStringLiteral("binary"));
    if (auto* wf = workflowContract(stack ? stack->currentWidget() : nullptr)) {
        finishChild();
        wf->setDropStatus(i18n::tr("已从 %1 载入两个文件，正在自动比较。").arg(sourceName));
        wf->openWorkflowPair(leftPath, rightPath, true);
        return true;
    }
    return false;
}

void WindowSessionController::openFolderFiles(QWidget* senderPage,
                                              const QString& leftPath,
                                              const QString& rightPath)
{
    QStackedWidget* stack = cb_.workflowStack ? cb_.workflowStack() : nullptr;
    QWidget* fw = senderPage;
    if (!FolderChildNavigator::folderHost(fw) && stack) fw = stack->currentWidget();
    QString parentId, relPath;
    if (auto* folder = FolderChildNavigator::folderHost(fw); folder && fw) {
        parentId = store_->findSessionIdByPage(fw);
        relPath = folder->findChildByPaths(leftPath, rightPath).relPath;
    }
    if (relPath.isEmpty()) relPath = QFileInfo(!leftPath.isEmpty() ? leftPath : rightPath).fileName();
    if (!parentId.isEmpty() && !relPath.isEmpty()) {
        if (const int existing = store_->childIndex(parentId, relPath); existing >= 0) {
            cb_.activateSession(existing);
            cb_.showStatus(i18n::tr("已切换到已打开的子会话：%1").arg(store_->at(existing).title), 5000);
            return;
        }
    }
    openRoutedFiles(leftPath, rightPath, i18n::tr("文件夹比较"), parentId, relPath);
}

void WindowSessionController::openFolderAsText(QWidget* senderPage,
                                               const QString& leftPath,
                                               const QString& rightPath)
{
    openFolderAsTextAtLine(senderPage, leftPath, rightPath, false, 0);
}

void WindowSessionController::openFolderAsTextAtLine(QWidget* senderPage,
                                                     const QString& leftPath,
                                                     const QString& rightPath,
                                                     bool rightSide,
                                                     quint64 line1Based)
{
    QStackedWidget* stack = cb_.workflowStack ? cb_.workflowStack() : nullptr;
    FolderChildNavigator* childNav = cb_.childNav ? cb_.childNav() : nullptr;
    QWidget* fw = senderPage;
    if (!FolderChildNavigator::folderHost(fw) && stack) fw = stack->currentWidget();
    QString parentId, relPath;
    if (auto* folder = FolderChildNavigator::folderHost(fw); folder && fw) {
        parentId = store_->findSessionIdByPage(fw);
        relPath = folder->findChildByPaths(leftPath, rightPath).relPath;
    }
    if (relPath.isEmpty()) relPath = QFileInfo(!leftPath.isEmpty() ? leftPath : rightPath).fileName();
    cb_.openSession(QStringLiteral("text"));
    auto* wf = workflowContract(stack ? stack->currentWidget() : nullptr);
    if (!wf) return;
    if (line1Based > 0) {
        wf->openWorkflowPairAtLine(leftPath, rightPath, rightSide, line1Based);
    } else if (leftPath.isEmpty() != rightPath.isEmpty()) {
        wf->previewWorkflowSingleSide(leftPath.isEmpty(), leftPath.isEmpty() ? rightPath : leftPath);
    } else {
        wf->openWorkflowPair(leftPath, rightPath, true);
    }
    if (!parentId.isEmpty() && childNav) {
        childNav->bindChild(store_->activeSessionIndex(), parentId, relPath, leftPath, rightPath);
    }
}

void WindowSessionController::openArchiveFiles(const QString& leftPath, const QString& rightPath)
{
    openRoutedFiles(leftPath, rightPath, i18n::tr("压缩包比较"));
}

void WindowSessionController::openTextOffsets(const QString& leftPath,
                                              const QString& rightPath,
                                              quint64 offsetA,
                                              quint64 offsetB)
{
    QStackedWidget* stack = cb_.workflowStack ? cb_.workflowStack() : nullptr;
    cb_.openSession(QStringLiteral("binary"));
    if (auto* bin = dynamic_cast<IBinaryOffsetPage*>(stack ? stack->currentWidget() : nullptr)) {
        bin->openWorkflowAtOffsets(leftPath, rightPath, offsetA, offsetB);
    }
}
