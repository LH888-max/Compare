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

QVariantList CompareWindow::savedSessionEntries() const { return store_->savedSessionEntries(); }
QVariantList CompareWindow::savedEntries() const { return store_->savedEntries(); }
bool CompareWindow::isDarkTheme() const { return apptheme::isDark(); }
QString CompareWindow::themeMode() const { return apptheme::modeKey(apptheme::currentMode()); }
QString CompareWindow::accentHex() const { return apptheme::accentColor(apptheme::isDark()).name(); }
QString CompareWindow::accentSoftHex() const { return apptheme::accentSoftColor(apptheme::isDark()).name(); }
QString CompareWindow::accentFgHex() const
{
    QString hex = apptheme::accentColor(apptheme::isDark()).name();
    if (hex.startsWith(QLatin1Char('#'))) hex.remove(0, 1);
    return hex;
}
QVariantMap CompareWindow::themeTokens() const { return apptheme::themeTokensMap(apptheme::isDark()); }
void CompareWindow::setThemeMode(const QString& mode)
{
    apptheme::setMode(apptheme::parseMode(mode));
    PreferencesBus::instance().notifyThemeChanged();
}
void CompareWindow::openCmdPalette() { showCmdPalette(); }
void CompareWindow::showCmdPalette() { if (menuBinder_) menuBinder_->openCmdPalette(isOnWorkflowPage()); }
bool CompareWindow::openStartupArguments(const QStringList& args) { return dropRouter_ && dropRouter_->openStartupArguments(args); }
bool CompareWindow::openExplorerComparison(const QStringList& paths) { return dropRouter_ && dropRouter_->openExplorerComparison(paths); }
void CompareWindow::openDroppedUrls(const QVariantList& urls) { if (dropRouter_) dropRouter_->handleDrop(urls, this, this, workflowStack_); }
bool CompareWindow::renameSavedSession(int i, const QString& t, QString* e) { return store_->renameSavedSession(i, t, e); }
bool CompareWindow::removeSavedSession(int i, QString* e) { return store_->removeSavedSession(i, e); }
bool CompareWindow::lockSaved(int i, bool l, QString* e) { return store_->lockSaved(i, l, e); }
void CompareWindow::setHomeSessionFolder(int i, const QString& f) { store_->setHomeSessionFolder(i, f); }
void CompareWindow::togglePinHomeSession(int i) { store_->togglePinHomeSession(i); }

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
    const bool matchDefault = folderPath.trimmed() == text("默认") || normTarget.isEmpty();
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
    } else if (workflowId == QLatin1String("help") || workflowId == QLatin1String("about")) {
        auto* dialog = new HelpDialog(workflowId == QLatin1String("help")
                                          ? HelpDialog::QuickStartPage
                                          : HelpDialog::SoftwareInformationPage, this);
        dialog->show();
        apptheme::applyWindowFrame(dialog, apptheme::isDark());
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
    const bool dark = apptheme::isDark();
    QPixmapCache::clear();
    apptheme::syncColorScheme(apptheme::currentMode());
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
        if (w->property("bfcThemeAware").toBool()) w->update();
    }
    for (QAbstractItemView* iv : findChildren<QAbstractItemView*>()) {
        if (iv->viewport()) iv->viewport()->update();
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
