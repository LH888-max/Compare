#include "folderchildnavigator.h"

#include "iworkflowpage.h"
#include "workflowrouter.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAbstractButton>
#include <QDir>
#include <QFileInfo>
#include <QMenuBar>
#include <QMessageBox>
#include <QStackedWidget>
#include <QTabBar>
#include <QWidget>

namespace {


IWorkflowPage* contractOf(QWidget* page)
{
    return page ? dynamic_cast<IWorkflowPage*>(page) : nullptr;
}

} // namespace

FolderChildNavigator::FolderChildNavigator(TabSessionStore* store, Callbacks callbacks)
    : store_(store), callbacks_(std::move(callbacks))
{
}

IFolderChildHost* FolderChildNavigator::folderHost(QWidget* page)
{
    return page ? dynamic_cast<IFolderChildHost*>(page) : nullptr;
}

const IFolderChildHost* FolderChildNavigator::folderHost(const QWidget* page)
{
    return page ? dynamic_cast<const IFolderChildHost*>(page) : nullptr;
}

QString FolderChildNavigator::routeForFiles(const QString& leftPath, const QString& rightPath)
{
    return workflowrouter::routeFiles(leftPath, rightPath);
}

QString FolderChildNavigator::childTitle(const QString& leftPath,
                                         const QString& rightPath,
                                         const QString& relPath)
{
    const QString leftName = leftPath.trimmed().isEmpty()
        ? QString() : QFileInfo(leftPath.trimmed()).fileName();
    const QString rightName = rightPath.trimmed().isEmpty()
        ? QString() : QFileInfo(rightPath.trimmed()).fileName();
    if (!leftName.isEmpty() && !rightName.isEmpty()
        && QString::compare(leftName, rightName, Qt::CaseInsensitive) != 0) {
        return leftName + QString::fromUtf8(" ↔ ") + rightName;
    }
    if (!leftName.isEmpty()) return leftName;
    if (!rightName.isEmpty()) return rightName;
    const QString relName = QFileInfo(QDir::fromNativeSeparators(relPath.trimmed())).fileName();
    return relName.isEmpty() ? i18n::tr("文件比较") : relName;
}

FolderChildNavigator::ActionState FolderChildNavigator::computeActionState() const
{
    ActionState state;
    if (!store_ || (callbacks_.isOnWorkflowPage && !callbacks_.isOnWorkflowPage())) {
        return state;
    }
    const int idx = store_->activeSessionIndex();
    if (idx < 0) return state;
    const auto& s = store_->at(idx);
    if (s.parentId.isEmpty()) return state;
    const int pIdx = store_->sessionIndex(s.parentId);
    auto* folder = pIdx >= 0 ? folderHost(store_->at(pIdx).page) : nullptr;
    if (!folder) return state;
    state.hasParent = true;
    const WorkflowChildItem item = folder->findChildByRel(s.relPath);
    state.canCopyRight = !item.leftPath.isEmpty();
    state.canCopyLeft = !item.rightPath.isEmpty();
    return state;
}

void FolderChildNavigator::syncChildActions() const
{
    if (callbacks_.onChildActionsChanged) {
        callbacks_.onChildActionsChanged(computeActionState());
    }
}

bool FolderChildNavigator::confirmLeaveEdits(QWidget* parent,
                                             const TabSessionStore::OpenSession& session,
                                             const QString& title,
                                             const QString& prompt,
                                             const QString& saveText,
                                             const QString& discardText) const
{
    if (!TabSessionStore::pageHasUnsavedEdits(session)) {
        return true;
    }
    QMessageBox box(QMessageBox::Question, title, prompt,
                    QMessageBox::Save | QMessageBox::Yes | QMessageBox::No, parent);
    box.setDefaultButton(QMessageBox::No);
    if (auto* btn = box.button(QMessageBox::Save)) btn->setText(saveText);
    if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(discardText);
    if (auto* btn = box.button(QMessageBox::No)) btn->setText(i18n::tr("取消"));
    const int chosen = box.exec();
    if (chosen == QMessageBox::No) {
        return false;
    }
    if (chosen == QMessageBox::Save) {
        return session.contract ? session.contract->saveUnsavedChanges() : true;
    }
    if (chosen == QMessageBox::Yes && session.contract) {
        session.contract->discardUnsavedChanges();
    }
    return true;
}

bool FolderChildNavigator::loadChildFile(int index,
                                         const QString& parentId,
                                         const QString& relPath,
                                         const QString& leftPath,
                                         const QString& rightPath,
                                         QStackedWidget* stack)
{
    if (!store_ || !stack || index < 0 || index >= store_->count()) {
        return false;
    }
    const QString targetWf = routeForFiles(leftPath, rightPath);
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const bool isRight = leftPath.isEmpty();
    const QString& singlePath = isRight ? rightPath : leftPath;

    auto& s = (*store_)[index];
    if (s.workflowId != targetWf) {
        QWidget* newPage = callbacks_.createWorkflowPage ? callbacks_.createWorkflowPage(targetWf) : nullptr;
        if (!newPage) {
            return false;
        }
        if (s.page) {
            if (callbacks_.clearClassicMenuBar) callbacks_.clearClassicMenuBar();
            stack->removeWidget(s.page);
            s.page->deleteLater();
        }
        newPage->setObjectName(targetWf + QStringLiteral("WorkflowPage"));
        newPage->setAttribute(Qt::WA_DeleteOnClose, false);
        if (newPage->isWindow()) newPage->setWindowFlags(Qt::Widget);
        newPage->setMinimumSize(0, 0);
        for (QTabBar* tab : newPage->findChildren<QTabBar*>(QStringLiteral("sessionTabs"))) {
            tab->setObjectName(QStringLiteral("embeddedSessionTitle"));
            tab->hide();
        }
        if (QWidget* nestedTitle = newPage->findChild<QWidget*>(QStringLiteral("textCustomTitleBar"))) {
            nestedTitle->hide();
        }
        for (QMenuBar* bar : newPage->findChildren<QMenuBar*>(QStringLiteral("sessionMenuBar"))) {
            bar->hide();
        }
        workflowux::embedShell(newPage);
        if (stack->indexOf(newPage) < 0) stack->addWidget(newPage);
        s.workflowId = targetWf;
        s.page = newPage;
        s.contract = contractOf(newPage);
        Q_ASSERT(s.contract != nullptr);
        if (s.contract) s.contract->setWorkflowSessionId(s.sessionId);
        if (callbacks_.trackDirty) callbacks_.trackDirty(s.sessionId, targetWf, newPage);
        if (callbacks_.activateWorkflowPage) callbacks_.activateWorkflowPage(targetWf, s.title, newPage);
    }

    if (auto* wf = contractOf(store_->at(index).page)) {
        if (singleSide) {
            wf->previewWorkflowSingleSide(isRight, singlePath);
        } else {
            wf->openWorkflowPair(leftPath, rightPath, true);
        }
    }
    bindChild(index, parentId, relPath, leftPath, rightPath);
    return true;
}

void FolderChildNavigator::stepChildFile(int dir, QWidget* parent, QStackedWidget* stack)
{
    if (!store_ || (callbacks_.isOnWorkflowPage && !callbacks_.isOnWorkflowPage())) return;
    const int idx = store_->activeSessionIndex();
    if (idx < 0) return;
    const QString parentId = store_->at(idx).parentId;
    const QString curRel = store_->at(idx).relPath;
    if (parentId.isEmpty()) return;
    const int parentIdx = store_->sessionIndex(parentId);
    QWidget* parentPage = parentIdx >= 0 ? store_->at(parentIdx).page : nullptr;
    auto* folder = folderHost(parentPage);
    auto* folderLife = contractOf(parentPage);
    if (!folder || !folderLife) {
        detachChildren(parentId);
        return;
    }
    if (folderLife->isBusy()) {
        if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("父文件夹正在运行任务，请等待完成后再切换差异文件。"), 6000);
        return;
    }
    if (TabSessionStore::taskRunning(store_->at(idx))) {
        if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("请先结束当前子会话中的比较任务再切换文件。"), 6000);
        return;
    }
    const WorkflowChildItem next = folder->stepDiffChild(curRel, dir);
    if (!next.valid()) {
        if (callbacks_.showStatus) {
            callbacks_.showStatus(dir > 0 ? i18n::tr("已到达父文件夹最后一个差异文件。")
                                          : i18n::tr("已到达父文件夹第一个差异文件。"), 5000);
        }
        return;
    }
    if (!confirmLeaveEdits(parent, store_->at(idx),
                           i18n::tr("切换差异文件"),
                           i18n::tr("当前文件包含未保存的文本或字节修改。是否先保存再切换？"),
                           i18n::tr("保存并切换"),
                           i18n::tr("放弃并切换"))) {
        return;
    }
    const int existing = store_->childIndex(parentId, next.relPath);
    if (existing >= 0 && existing != idx) {
        if (callbacks_.activateSession) callbacks_.activateSession(existing);
        folder->selectChildByRel(next.relPath);
        int pos = 0, total = 0;
        folder->childDiffPosition(next.relPath, &pos, &total);
        if (callbacks_.showStatus) {
            callbacks_.showStatus(i18n::tr("子会话 %1/%2：%3").arg(pos).arg(total).arg(store_->at(existing).title), 5000);
        }
        return;
    }
    if (loadChildFile(idx, parentId, next.relPath, next.leftPath, next.rightPath, stack)) {
        folder->selectChildByRel(next.relPath);
        int pos = 0, total = 0;
        folder->childDiffPosition(next.relPath, &pos, &total);
        if (callbacks_.showStatus) {
            callbacks_.showStatus(i18n::tr("子会话 %1/%2：%3").arg(pos).arg(total).arg(store_->at(idx).title), 5000);
        }
    }
}

void FolderChildNavigator::gotoParentFolder()
{
    if (!store_ || (callbacks_.isOnWorkflowPage && !callbacks_.isOnWorkflowPage())) return;
    const int idx = store_->activeSessionIndex();
    if (idx < 0) return;
    const QString parentId = store_->at(idx).parentId;
    const QString curRel = store_->at(idx).relPath;
    if (parentId.isEmpty()) return;
    const int parentIdx = store_->sessionIndex(parentId);
    if (parentIdx < 0) {
        detachChildren(parentId);
        return;
    }
    if (callbacks_.activateSession && callbacks_.activateSession(parentIdx)) {
        if (auto* folder = folderHost(store_->at(parentIdx).page)) {
            folder->selectChildByRel(curRel);
        }
    }
}

void FolderChildNavigator::copyChildAndNext(bool toRight, QWidget* parent, QStackedWidget* stack)
{
    if (!store_ || (callbacks_.isOnWorkflowPage && !callbacks_.isOnWorkflowPage())) return;
    const int idx = store_->activeSessionIndex();
    if (idx < 0) return;
    const QString parentId = store_->at(idx).parentId;
    const QString curRel = store_->at(idx).relPath;
    if (parentId.isEmpty() || curRel.isEmpty()) return;
    const int parentIdx = store_->sessionIndex(parentId);
    QWidget* parentPage = parentIdx >= 0 ? store_->at(parentIdx).page : nullptr;
    auto* folder = folderHost(parentPage);
    auto* folderLife = contractOf(parentPage);
    if (!folder || !folderLife) {
        detachChildren(parentId);
        return;
    }
    if (folderLife->isBusy()) {
        if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("父文件夹正在运行任务，请等待完成后再复制文件。"), 6000);
        return;
    }
    if (TabSessionStore::taskRunning(store_->at(idx))) {
        if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("请先结束当前子会话中的比较任务再复制文件。"), 6000);
        return;
    }
    if (!confirmLeaveEdits(parent, store_->at(idx),
                           i18n::tr("复制文件并切换"),
                           i18n::tr("当前文件包含未保存的文本或字节修改。是否先保存再复制？"),
                           i18n::tr("保存并复制"),
                           i18n::tr("放弃并复制"))) {
        return;
    }
    const WorkflowChildItem next = folder->stepDiffChild(curRel, 1);
    QString error;
    if (!folder->copyChildByRel(curRel, toRight, &error)) {
        if (callbacks_.showStatus) callbacks_.showStatus(error, 8000);
        QMessageBox::warning(parent, i18n::tr("复制文件失败"), error);
        return;
    }
    if (next.valid()) {
        const int existing = store_->childIndex(parentId, next.relPath);
        if (existing >= 0 && existing != idx) {
            if (callbacks_.activateSession) callbacks_.activateSession(existing);
            folder->selectChildByRel(next.relPath);
            if (callbacks_.showStatus) {
                callbacks_.showStatus((toRight ? i18n::tr("已复制到右侧，已切换到下一差异文件：")
                                               : i18n::tr("已复制到左侧，已切换到下一差异文件："))
                                          + store_->at(existing).title, 5000);
            }
            return;
        }
        if (loadChildFile(idx, parentId, next.relPath, next.leftPath, next.rightPath, stack)) {
            folder->selectChildByRel(next.relPath);
            int pos = 0, total = 0;
            folder->childDiffPosition(next.relPath, &pos, &total);
            if (callbacks_.showStatus) {
                callbacks_.showStatus((toRight ? i18n::tr("已复制到右侧；子会话 %1/%2：%3")
                                               : i18n::tr("已复制到左侧；子会话 %1/%2：%3"))
                                          .arg(pos).arg(total).arg(store_->at(idx).title), 5000);
            }
        }
        return;
    }
    const WorkflowChildItem updated = folder->findChildByRel(curRel);
    if (updated.valid()) {
        loadChildFile(idx, parentId, updated.relPath, updated.leftPath, updated.rightPath, stack);
        folder->selectChildByRel(updated.relPath);
    }
    if (callbacks_.showStatus) {
        callbacks_.showStatus(toRight ? i18n::tr("已复制到右侧；已到达父文件夹最后一个差异文件。")
                                      : i18n::tr("已复制到左侧；已到达父文件夹最后一个差异文件。"), 6000);
    }
}

void FolderChildNavigator::bindChild(int index,
                                     const QString& parentId,
                                     const QString& relPath,
                                     const QString& leftPath,
                                     const QString& rightPath)
{
    if (!store_ || index < 0 || index >= store_->count() || parentId.isEmpty()) {
        return;
    }
    auto& s = (*store_)[index];
    s.parentId = parentId;
    s.relPath = QDir::fromNativeSeparators(relPath.trimmed());
    s.title = childTitle(leftPath, rightPath, s.relPath);
    s.state = TabSessionStore::workflowState(s.workflowId, s.page);
    s.baselineState = s.state;
    s.dirty = false;
    if (callbacks_.updateSessionTab) callbacks_.updateSessionTab(index);
    if (index == store_->activeSessionIndex() && callbacks_.setWindowTitle) {
        callbacks_.setWindowTitle(s.title);
    }
    syncChildActions();
}

void FolderChildNavigator::detachChildren(const QString& parentId, const QWidget* keepExisting)
{
    if (!store_ || parentId.isEmpty()) return;
    const auto* keepFolder = folderHost(keepExisting);
    for (int i = 0; i < store_->count(); ++i) {
        auto& s = (*store_)[i];
        if (s.parentId != parentId) continue;
        if (keepFolder && !s.relPath.isEmpty() && keepFolder->findChildByRel(s.relPath).valid()) {
            if (callbacks_.updateSessionTab) callbacks_.updateSessionTab(i);
            continue;
        }
        s.parentId.clear();
        s.relPath.clear();
        if (callbacks_.updateSessionTab) callbacks_.updateSessionTab(i);
    }
    syncChildActions();
}
