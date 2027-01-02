#include "comparewindow.h"

#include "iworkflowpage.h"
#include "splitsessionview.h"
#include "windowsessioncontroller.h"
#include "i18n.h"

#include <QApplication>
#include <QStackedWidget>

namespace {


IWorkflowPage* workflowContract(QWidget* page)
{
    return page ? dynamic_cast<IWorkflowPage*>(page) : nullptr;
}

} // namespace

bool CompareWindow::openStartup() { return sessionCtrl_ && sessionCtrl_->openStartup(); }
bool CompareWindow::saveCurrentSessionFile(const QString& p, bool c, QString* e) { return sessionCtrl_ && sessionCtrl_->saveCurrentSessionFile(p, c, e); }
bool CompareWindow::exportCurrentSessionScript(const QString& p, QString* e) { return sessionCtrl_ && sessionCtrl_->exportCurrentSessionScript(p, e); }
bool CompareWindow::loadSessionFile(const QString& p, QString* e) { return sessionCtrl_ && sessionCtrl_->loadSessionFile(p, e); }
bool CompareWindow::saveWorkspaceFile(const QString& p, QString* e) { return sessionCtrl_ && sessionCtrl_->saveWorkspaceFile(p, e); }
bool CompareWindow::applyWorkspace(const bincompare::CompareWorkspace& ws, QString* e) { return sessionCtrl_ && sessionCtrl_->applyWorkspace(ws, e); }
bool CompareWindow::loadWorkspaceFile(const QString& p, QString* e) { return sessionCtrl_ && sessionCtrl_->loadWorkspaceFile(p, e); }
void CompareWindow::renameHomeSession(int i, const QString& t) { if (sessionCtrl_) sessionCtrl_->renameHomeSession(i, t); }
void CompareWindow::removeHomeSession(int i) { if (sessionCtrl_) sessionCtrl_->removeHomeSession(i); }
void CompareWindow::lockHome(int i, bool l) { if (sessionCtrl_) sessionCtrl_->lockHome(i, l); }
void CompareWindow::setHomeSessionInheritRules(int i, bool inh) { if (sessionCtrl_) sessionCtrl_->setHomeSessionInheritRules(i, inh); }
void CompareWindow::promptHomeSessionFolder(int i) { if (sessionCtrl_) sessionCtrl_->promptHomeSessionFolder(i); }
void CompareWindow::promptCreateHomeSessionFolder(const QString& p) { if (sessionCtrl_) sessionCtrl_->promptCreateHomeSessionFolder(p); }
void CompareWindow::promptRenameHomeSessionFolder(const QString& f) { if (sessionCtrl_) sessionCtrl_->promptRenameHomeSessionFolder(f); }
bool CompareWindow::moveHomeSessionFolder(const QString& s, const QString& t) { return sessionCtrl_ && sessionCtrl_->moveHomeSessionFolder(s, t); }
void CompareWindow::promptDeleteHomeSessionFolder(const QString& f) { if (sessionCtrl_) sessionCtrl_->promptDeleteHomeSessionFolder(f); }
void CompareWindow::editHomeSessionFolderRules(const QString& f) { if (sessionCtrl_) sessionCtrl_->editHomeSessionFolderRules(f); }
int CompareWindow::openHomeSessionFolder(const QString& f) { return sessionCtrl_ ? sessionCtrl_->openHomeSessionFolder(f) : 0; }
void CompareWindow::launchWorkflow(const QString& id) { if (sessionCtrl_) sessionCtrl_->launchWorkflow(id); }
void CompareWindow::openHomeSession(const QString& g, int i) { if (sessionCtrl_) sessionCtrl_->openHomeSession(g, i); }
void CompareWindow::editHomeSession(const QString& g, int i) { if (sessionCtrl_) sessionCtrl_->editHomeSession(g, i); }
bool CompareWindow::isSplitViewActive() const { return splitView_ && splitView_->isSplitActive(); }
bool CompareWindow::toggleSplitSession(int i) { return sessionCtrl_ && sessionCtrl_->toggleSplitSession(i); }
QString CompareWindow::sessionDisplayTitle(int i) const { return sessionCtrl_ ? sessionCtrl_->sessionDisplayTitle(i) : QString(); }
bool CompareWindow::detachSessionToNewWindow(int i, const QPoint& gp) { return sessionCtrl_ && sessionCtrl_->detachSessionToNewWindow(i, gp); }
void CompareWindow::saveSession() { if (sessionCtrl_) sessionCtrl_->saveSession(); }
void CompareWindow::saveSessionAs() { if (sessionCtrl_) sessionCtrl_->saveSessionAs(); }
void CompareWindow::exportSessionScript() { if (sessionCtrl_) sessionCtrl_->exportSessionScript(); }
void CompareWindow::saveActiveOrSession() { if (sessionCtrl_) sessionCtrl_->saveActiveOrSession(); }
void CompareWindow::loadSession() { if (sessionCtrl_) sessionCtrl_->loadSession(); }
void CompareWindow::lockSession(bool l) { if (sessionCtrl_) sessionCtrl_->lockSession(l); }
void CompareWindow::saveWorkspaceAs() { if (sessionCtrl_) sessionCtrl_->saveWorkspaceAs(); }
void CompareWindow::loadWorkspace() { if (sessionCtrl_) sessionCtrl_->loadWorkspace(); }
bool CompareWindow::saveActiveSessionAsDefault() { return sessionCtrl_ && sessionCtrl_->saveActiveSessionAsDefault(); }
bool CompareWindow::resetActiveSessionDefault() { return sessionCtrl_ && sessionCtrl_->resetActiveSessionDefault(); }
bool CompareWindow::openRoutedFiles(const QString& l, const QString& r, const QString& s, const QString& pid, const QString& rel)
{
    return sessionCtrl_ && sessionCtrl_->openRoutedFiles(l, r, s, pid, rel);
}
void CompareWindow::openFolderFiles(const QString& l, const QString& r) { if (sessionCtrl_) sessionCtrl_->openFolderFiles(qobject_cast<QWidget*>(sender()), l, r); }
void CompareWindow::openFolderAsText(const QString& l, const QString& r) { if (sessionCtrl_) sessionCtrl_->openFolderAsText(qobject_cast<QWidget*>(sender()), l, r); }
void CompareWindow::openFolderAsTextAtLine(const QString& l, const QString& r, bool rightSide, quint64 line1Based) { if (sessionCtrl_) sessionCtrl_->openFolderAsTextAtLine(qobject_cast<QWidget*>(sender()), l, r, rightSide, line1Based); }
void CompareWindow::openArchiveFiles(const QString& l, const QString& r) { if (sessionCtrl_) sessionCtrl_->openArchiveFiles(l, r); }
void CompareWindow::openTextOffsets(const QString& l, const QString& r, quint64 a, quint64 b) { if (sessionCtrl_) sessionCtrl_->openTextOffsets(l, r, a, b); }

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

void CompareWindow::printActivePage(bool exportPdf)
{
    QWidget* current = focusedOrPrimaryWorkflowPage();
    if (!current || current == workbenchPage_) return;
    if (auto* wf = workflowContract(current); wf && wf->supportsPrint()) {
        exportPdf ? wf->promptWorkflowExportPdf() : wf->printWorkflowPreview();
        return;
    }
    showStatus(i18n::tr("当前视图暂不支持直接打印或导出 PDF，可使用页面内的报告导出功能。"), 6000);
}
