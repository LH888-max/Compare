#include "comparewindow_internal.h"

using namespace comparewindow_detail;

void CompareWindow::dragEnterEvent(QDragEnterEvent* event)
{
    auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr);
    if (wf && wf->rejectBusyDrop()) {
        event->ignore();
        return;
    }
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    event->ignore();
}

void CompareWindow::dragMoveEvent(QDragMoveEvent* event)
{
    auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr);
    if (wf && wf->rejectBusyDrop()) {
        event->ignore();
        return;
    }
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    event->ignore();
}

void CompareWindow::dropEvent(QDropEvent* event)
{
    if (!event->mimeData()->hasUrls()) {
        event->ignore();
        return;
    }
    auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr);
    if (wf && wf->rejectBusyDrop()) {
        event->ignore();
        return;
    }
    QVariantList urls;
    for (const QUrl& url : event->mimeData()->urls()) {
        urls.append(QVariant::fromValue(url));
    }
    event->acceptProposedAction();
    handleDrop(urls, this, event->position());
}

bool CompareWindow::openStartupArguments(const QStringList& arguments)
{
    if (arguments.isEmpty()) {
        return openStartup();
    }
    if (hasRunningTask()) {
        const QString busyMessage = text("当前任务正在运行，无法处理新的启动参数。");
        showStatus(busyMessage);
        return false;
    }

    if (arguments.size() == 1) {
        const QString path = QDir::toNativeSeparators(arguments.constFirst());
        if (path.endsWith(QStringLiteral(".bfcworkspace"), Qt::CaseInsensitive)) {
            QString error;
            if (!loadWorkspaceFile(path, &error)) {
                showStatus(text("无法从启动参数载入工作区：") + error);
                return false;
            }
            showStatus(text("已从启动参数恢复完整工作区：") + path, 10000);
            return true;
        }
        if (!path.endsWith(QStringLiteral(".bfcsession"), Qt::CaseInsensitive)) {
            const QString invalidArg = text("启动参数需要一个 .bfcworkspace 工作区、一个 .bfcsession 会话，或两个本地文件/文件夹。");
            showStatus(invalidArg);
            return false;
        }

        QString error;
        if (!loadSessionFile(path, &error)) {
            const QString loadError = text("无法从启动参数载入会话：") + error;
            showStatus(loadError);
            return false;
        }
        showStatus(text("已从启动参数载入会话：") + path, 10000);
        return true;
    }

    if (arguments.size() != 2) {
        const QString invalidCount = text("启动参数只支持一个 .bfcworkspace、一个 .bfcsession，或两个本地文件/文件夹。");
        showStatus(invalidCount);
        return false;
    }

    return openLocalPaths(arguments, text("启动参数"));
}

bool CompareWindow::openStartup()
{
    const QString page = apptheme::startupPage();
    if (page == QLatin1String("binary")) {
        openSession(QStringLiteral("binary"));
        if (auto* bin = activeBinaryPage()) {
            bin->setStatusMessage(
                text("已打开新的二进制比较页，请选择左右文件后按 F5 开始比较；需要会话主页可点击左上角“主页”。"));
        }
        return activeSessionIndex() >= 0
            && sessions_.at(activeSessionIndex()).workflowId == QLatin1String("binary");
    }
    if (page == QLatin1String("text") || page == QLatin1String("folder")) {
        openSession(page);
        return activeSessionIndex() >= 0
            && sessions_.at(activeSessionIndex()).workflowId == page;
    }
    showWorkbench();
    return workflowStack_ && workflowStack_->currentWidget() == workbenchPage_;
}

bool CompareWindow::openExplorerComparison(const QStringList& paths)
{
    return openLocalPaths(paths, text("资源管理器"));
}

bool CompareWindow::openLocalPaths(const QStringList& paths, const QString& sourceName)
{
    if (paths.size() != 2) {
        const QString msg = sourceName + text("需要两个本地文件或两个本地文件夹。");
        showStatus(msg);
        return false;
    }

    const QString leftPath = QDir::toNativeSeparators(paths.at(0));
    const QString rightPath = QDir::toNativeSeparators(paths.at(1));
    const QFileInfo leftInfo(leftPath);
    const QFileInfo rightInfo(rightPath);
    if (!leftInfo.exists() || !rightInfo.exists()) {
        const QString msg = sourceName + text("路径不存在，请重新选择两个本地项目。");
        showStatus(msg);
        return false;
    }

    if (leftInfo.isDir() && rightInfo.isDir()) {
        showFolderCompare();
        auto* folder = qobject_cast<FolderCompareDialog*>(workflowStack_->currentWidget());
        if (!folder || folder->rejectBusyDrop()) return false;
        folder->dropFolders({leftPath, rightPath}, std::nullopt);
        return true;
    }

    if (leftInfo.isFile() && rightInfo.isFile()) {
        return openRoutedFiles(leftPath, rightPath, sourceName);
    }

    const QString mismatch = sourceName + text("项目类型不一致：请使用两个文件，或两个文件夹。");
    showStatus(mismatch);
    return false;
}

int CompareWindow::childIndex(const QString& parentId, const QString& relPath) const
{
    if (parentId.isEmpty() || relPath.isEmpty()) {
        return -1;
    }
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    for (int i = 0; i < sessions_.size(); ++i) {
        const OpenSession& s = sessions_.at(i);
        if (s.parentId == parentId
            && QString::compare(QDir::fromNativeSeparators(s.relPath),
                                normRel, Qt::CaseInsensitive) == 0) {
            return i;
        }
    }
    return -1;
}

QString CompareWindow::childTitle(const QString& leftPath,
                                  const QString& rightPath,
                                  const QString& relPath) const
{
    const QString leftName = leftPath.trimmed().isEmpty()
        ? QString()
        : QFileInfo(leftPath.trimmed()).fileName();
    const QString rightName = rightPath.trimmed().isEmpty()
        ? QString()
        : QFileInfo(rightPath.trimmed()).fileName();
    if (!leftName.isEmpty() && !rightName.isEmpty()
        && QString::compare(leftName, rightName, Qt::CaseInsensitive) != 0) {
        return leftName + QString::fromUtf8(" ↔ ") + rightName;
    }
    if (!leftName.isEmpty()) {
        return leftName;
    }
    if (!rightName.isEmpty()) {
        return rightName;
    }
    const QString relName = QFileInfo(QDir::fromNativeSeparators(relPath.trimmed())).fileName();
    return relName.isEmpty() ? text("文件比较") : relName;
}

QString CompareWindow::routeForFiles(const QString& leftPath,
                                     const QString& rightPath) const
{
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const QString routeLeft = leftPath.isEmpty() ? rightPath : leftPath;
    const QString routeRight = rightPath.isEmpty() ? leftPath : rightPath;
    const QString wf = formatregistry::routeWorkflow(routeLeft, routeRight);
    if (singleSide) {
        if (wf == QLatin1String("text") || wf == QLatin1String("image")) {
            return wf;
        }
        if (wf == QLatin1String("registry")) {
            return QStringLiteral("text");
        }
        if (wf == QLatin1String("table")) {
            const QString ext = QFileInfo(routeLeft).suffix().toLower();
            if (ext != QLatin1String("xlsx")) {
                return QStringLiteral("text");
            }
        }
        return QStringLiteral("binary");
    }
    return wf;
}

void CompareWindow::syncChildActions()
{
    bool hasParent = false;
    bool canCopyRight = false;
    bool canCopyLeft = false;
    const int idx = activeSessionIndex();
    if (idx >= 0 && workflowStack_ && workflowStack_->currentWidget() != workbenchPage_) {
        const OpenSession& s = sessions_.at(idx);
        if (!s.parentId.isEmpty()) {
            const int pIdx = sessionIndex(s.parentId);
            auto* folder = pIdx >= 0
                ? qobject_cast<FolderCompareDialog*>(sessions_.at(pIdx).page)
                : nullptr;
            if (folder) {
                hasParent = true;
                const FolderCompareDialog::FileItem item = folder->findByRel(s.relPath);
                canCopyRight = !item.leftPath.isEmpty();
                canCopyLeft = !item.rightPath.isEmpty();
            }
        }
    }
    if (nextFileAction_) nextFileAction_->setEnabled(hasParent);
    if (prevFileAction_) prevFileAction_->setEnabled(hasParent);
    if (parentDirAction_) parentDirAction_->setEnabled(hasParent);
    if (copyRightNextAction_) copyRightNextAction_->setEnabled(canCopyRight);
    if (copyLeftNextAction_) copyLeftNextAction_->setEnabled(canCopyLeft);
}

bool CompareWindow::confirmLeaveEdits(const OpenSession& session,
                                      const QString& title,
                                      const QString& prompt,
                                      const QString& saveText,
                                      const QString& discardText)
{
    if (!pageHasUnsavedEdits(session)) {
        return true;
    }
    QMessageBox box(QMessageBox::Question, title, prompt,
                    QMessageBox::Save | QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::No);
    if (auto* btn = box.button(QMessageBox::Save)) btn->setText(saveText);
    if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(discardText);
    if (auto* btn = box.button(QMessageBox::No)) btn->setText(text("取消"));
    const int chosen = box.exec();
    if (chosen == QMessageBox::No) {
        return false;
    }
    if (chosen == QMessageBox::Save) {
        return session.contract ? session.contract->saveUnsavedChanges() : true;
    }
    if (chosen == QMessageBox::Yes) {
        if (session.contract) {
            session.contract->discardUnsavedChanges();
        }
    }
    return true;
}

bool CompareWindow::loadChildFile(int index,
                                  const QString& parentId,
                                  const QString& relPath,
                                  const QString& leftPath,
                                  const QString& rightPath)
{
    if (index < 0 || index >= sessions_.size()) {
        return false;
    }
    const QString targetWf = routeForFiles(leftPath, rightPath);
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const bool isRight = leftPath.isEmpty();
    const QString& singlePath = isRight ? rightPath : leftPath;

    OpenSession& s = sessions_[index];
    if (s.workflowId != targetWf) {
        QWidget* newPage = createWorkflowPage(targetWf);
        if (!newPage) {
            return false;
        }
        QWidget* oldPage = s.page;
        if (oldPage) {
            if (classicMenuBar_) {
                for (QAction* act : classicMenuBar_->actions()) {
                    classicMenuBar_->removeAction(act);
                }
            }
            workflowStack_->removeWidget(oldPage);
            oldPage->deleteLater();
        }
        newPage->setObjectName(targetWf + QStringLiteral("WorkflowPage"));
        newPage->setAttribute(Qt::WA_DeleteOnClose, false);
        if (newPage->isWindow()) {
            newPage->setWindowFlags(Qt::Widget);
        }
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
        if (workflowStack_->indexOf(newPage) < 0) {
            workflowStack_->addWidget(newPage);
        }
        s.workflowId = targetWf;
        s.page = newPage;
        s.contract = workflowContract(newPage);
        Q_ASSERT(s.contract != nullptr);
        if (s.contract) {
            s.contract->setWorkflowSessionId(s.sessionId);
        }
        trackDirty(s.sessionId, targetWf, newPage);
        activateWorkflowPage(targetWf, s.title, newPage);
    }

    QWidget* page = sessions_.at(index).page;
    if (singleSide) {
        if (targetWf == QLatin1String("text")) {
            if (auto* td = qobject_cast<TextCompareDialog*>(page)) {
                td->previewSingleSide(isRight, singlePath);
            }
        } else if (targetWf == QLatin1String("image")) {
            if (auto* id = qobject_cast<ImageCompareDialog*>(page)) {
                id->previewSingleSide(isRight, singlePath);
            }
        } else if (auto* bin = qobject_cast<BinaryComparePage*>(page)) {
            bin->previewSingleSide(isRight, singlePath);
        }
    } else if (targetWf == QLatin1String("text")) {
        if (auto* td = qobject_cast<TextCompareDialog*>(page)) {
            td->openPair(leftPath, rightPath);
        }
    } else if (targetWf != QLatin1String("binary")) {
        auto setPath = [page](const QString& name, const QString& path) {
            if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                edit->setText(path);
                return true;
            }
            if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                combo->setCurrentText(path);
                return true;
            }
            return false;
        };
        setPath(targetWf + QStringLiteral("LeftPath"), leftPath);
        setPath(targetWf + QStringLiteral("RightPath"), rightPath);
        startWorkflowCompare(page);
    } else if (auto* bin = qobject_cast<BinaryComparePage*>(page)) {
        bin->openPair(leftPath, rightPath, true);
    }

    bindChild(index, parentId, relPath, leftPath, rightPath);
    return true;
}

void CompareWindow::stepChildFile(int dir)
{
    const int idx = activeSessionIndex();
    if (idx < 0 || !workflowStack_ || workflowStack_->currentWidget() == workbenchPage_) {
        return;
    }
    const QString parentId = sessions_.at(idx).parentId;
    const QString curRel = sessions_.at(idx).relPath;
    if (parentId.isEmpty()) {
        return;
    }
    const int parentIdx = sessionIndex(parentId);
    auto* folder = parentIdx >= 0
        ? qobject_cast<FolderCompareDialog*>(sessions_.at(parentIdx).page)
        : nullptr;
    if (!folder) {
        detachChildren(parentId);
        return;
    }
    if (folder->busy()) {
        showStatus(text("父文件夹正在运行任务，请等待完成后再切换差异文件。"), 6000);
        return;
    }
    if (taskRunning(sessions_.at(idx))) {
        showStatus(text("请先结束当前子会话中的比较任务再切换文件。"), 6000);
        return;
    }
    const FolderCompareDialog::FileItem next = folder->stepDiffFile(curRel, dir);
    if (!next.valid()) {
        showStatus(dir > 0 ? text("已到达父文件夹最后一个差异文件。")
                           : text("已到达父文件夹第一个差异文件。"), 5000);
        return;
    }
    if (!confirmLeaveEdits(sessions_.at(idx),
                           text("切换差异文件"),
                           text("当前文件包含未保存的文本或字节修改。是否先保存再切换？"),
                           text("保存并切换"),
                           text("放弃并切换"))) {
        return;
    }
    const int existing = childIndex(parentId, next.relPath);
    if (existing >= 0 && existing != idx) {
        activateSession(existing);
        folder->selectRel(next.relPath);
        int pos = 0;
        int total = 0;
        folder->diffPos(next.relPath, &pos, &total);
        showStatus(text("子会话 %1/%2：%3").arg(pos).arg(total).arg(sessions_.at(existing).title), 5000);
        return;
    }
    if (loadChildFile(idx, parentId, next.relPath, next.leftPath, next.rightPath)) {
        folder->selectRel(next.relPath);
        int pos = 0;
        int total = 0;
        folder->diffPos(next.relPath, &pos, &total);
        showStatus(text("子会话 %1/%2：%3").arg(pos).arg(total).arg(sessions_.at(idx).title), 5000);
    }
}

void CompareWindow::gotoParentFolder()
{
    const int idx = activeSessionIndex();
    if (idx < 0 || !workflowStack_ || workflowStack_->currentWidget() == workbenchPage_) {
        return;
    }
    const QString parentId = sessions_.at(idx).parentId;
    const QString curRel = sessions_.at(idx).relPath;
    if (parentId.isEmpty()) {
        return;
    }
    const int parentIdx = sessionIndex(parentId);
    if (parentIdx < 0) {
        detachChildren(parentId);
        return;
    }
    if (activateSession(parentIdx)) {
        if (auto* folder = qobject_cast<FolderCompareDialog*>(sessions_.at(parentIdx).page)) {
            folder->selectRel(curRel);
        }
    }
}

void CompareWindow::copyChildAndNext(bool toRight)
{
    const int idx = activeSessionIndex();
    if (idx < 0 || !workflowStack_ || workflowStack_->currentWidget() == workbenchPage_) {
        return;
    }
    const QString parentId = sessions_.at(idx).parentId;
    const QString curRel = sessions_.at(idx).relPath;
    if (parentId.isEmpty() || curRel.isEmpty()) {
        return;
    }
    const int parentIdx = sessionIndex(parentId);
    auto* folder = parentIdx >= 0
        ? qobject_cast<FolderCompareDialog*>(sessions_.at(parentIdx).page)
        : nullptr;
    if (!folder) {
        detachChildren(parentId);
        return;
    }
    if (folder->busy()) {
        showStatus(text("父文件夹正在运行任务，请等待完成后再复制文件。"), 6000);
        return;
    }
    if (taskRunning(sessions_.at(idx))) {
        showStatus(text("请先结束当前子会话中的比较任务再复制文件。"), 6000);
        return;
    }
    if (!confirmLeaveEdits(sessions_.at(idx),
                           text("复制文件并切换"),
                           text("当前文件包含未保存的文本或字节修改。是否先保存再复制？"),
                           text("保存并复制"),
                           text("放弃并复制"))) {
        return;
    }
    const FolderCompareDialog::FileItem next = folder->stepDiffFile(curRel, 1);
    QString error;
    if (!folder->copyRel(curRel, toRight, &error)) {
        showStatus(error, 8000);
        QMessageBox::warning(this, text("复制文件失败"), error);
        return;
    }
    if (next.valid()) {
        const int existing = childIndex(parentId, next.relPath);
        if (existing >= 0 && existing != idx) {
            activateSession(existing);
            folder->selectRel(next.relPath);
            showStatus((toRight ? text("已复制到右侧，已切换到下一差异文件：")
                                : text("已复制到左侧，已切换到下一差异文件："))
                           + sessions_.at(existing).title, 5000);
            return;
        }
        if (loadChildFile(idx, parentId, next.relPath, next.leftPath, next.rightPath)) {
            folder->selectRel(next.relPath);
            int pos = 0;
            int total = 0;
            folder->diffPos(next.relPath, &pos, &total);
            showStatus((toRight ? text("已复制到右侧；子会话 %1/%2：%3")
                                : text("已复制到左侧；子会话 %1/%2：%3"))
                           .arg(pos).arg(total).arg(sessions_.at(idx).title), 5000);
        }
        return;
    }
    const FolderCompareDialog::FileItem updated = folder->findByRel(curRel);
    if (updated.valid()) {
        loadChildFile(idx, parentId, updated.relPath, updated.leftPath, updated.rightPath);
        folder->selectRel(updated.relPath);
    }
    showStatus(toRight ? text("已复制到右侧；已到达父文件夹最后一个差异文件。")
                       : text("已复制到左侧；已到达父文件夹最后一个差异文件。"), 6000);
}

void CompareWindow::bindChild(int index,
                              const QString& parentId,
                              const QString& relPath,
                              const QString& leftPath,
                              const QString& rightPath)
{
    if (index < 0 || index >= sessions_.size() || parentId.isEmpty()) {
        return;
    }
    OpenSession& s = sessions_[index];
    s.parentId = parentId;
    s.relPath = QDir::fromNativeSeparators(relPath.trimmed());
    s.title = childTitle(leftPath, rightPath, s.relPath);
    s.state = workflowState(s.workflowId, s.page);
    s.baselineState = s.state;
    s.dirty = false;
    updateSessionTab(index);
    if (index == activeSessionIndex()) {
        setWindowTitle(s.title);
    }
    syncChildActions();
}

void CompareWindow::detachChildren(const QString& parentId,
                                   const FolderCompareDialog* keepExisting)
{
    if (parentId.isEmpty()) {
        return;
    }
    for (int i = 0; i < sessions_.size(); ++i) {
        OpenSession& s = sessions_[i];
        if (s.parentId != parentId) {
            continue;
        }
        if (keepExisting && !s.relPath.isEmpty() && keepExisting->findByRel(s.relPath).valid()) {
            updateSessionTab(i);
            continue;
        }
        s.parentId.clear();
        s.relPath.clear();
        updateSessionTab(i);
    }
    syncChildActions();
}

bool CompareWindow::openRoutedFiles(const QString& leftPath,
                                    const QString& rightPath,
                                    const QString& sourceName,
                                    const QString& parentId,
                                    const QString& relPath)
{
    const auto finishChild = [this, &parentId, &relPath, &leftPath, &rightPath]() {
        if (!parentId.isEmpty()) {
            bindChild(activeSessionIndex(), parentId, relPath, leftPath, rightPath);
        }
    };
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const QString workflowId = routeForFiles(leftPath, rightPath);
    if (singleSide) {
        const bool isRight = leftPath.isEmpty();
        const QString& targetPath = isRight ? rightPath : leftPath;
        if (workflowId == QLatin1String("text")) {
            openSession(QStringLiteral("text"));
            if (auto* td = qobject_cast<TextCompareDialog*>(workflowStack_->currentWidget())) {
                td->previewSingleSide(isRight, targetPath);
                finishChild();
                showStatus(text("已从") + sourceName + text("打开单侧文本内容预览。"), 6000);
                return true;
            }
        }
        if (workflowId == QLatin1String("image")) {
            openSession(QStringLiteral("image"));
            if (auto* id = qobject_cast<ImageCompareDialog*>(workflowStack_->currentWidget())) {
                id->previewSingleSide(isRight, targetPath);
                finishChild();
                showStatus(text("已从") + sourceName + text("打开单侧图像预览。"), 6000);
                return true;
            }
        }
        if (auto* bin = ensureBinaryPage()) {
            bin->previewSingleSide(isRight, targetPath);
            finishChild();
            bin->setStatusMessage(text("已从") + sourceName + text("打开单侧二进制预览。"));
            return true;
        }
        return false;
    }
    if (workflowId != QLatin1String("binary")) {
        openSession(workflowId);
        QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        if (page) {
            auto setPath = [page](const QString& name, const QString& path) {
                if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                    edit->setText(path);
                    return true;
                }
                if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                    combo->setCurrentText(path);
                    return true;
                }
                return false;
            };
            const bool leftSet = setPath(workflowId + QStringLiteral("LeftPath"), leftPath);
            const bool rightSet = setPath(workflowId + QStringLiteral("RightPath"), rightPath);
            if (leftSet && rightSet) {
                startWorkflowCompare(page);
                finishChild();
                showStatus(text("已从") + sourceName
                               + text("按类型自动打开两个文件并开始比较。"), 6000);
                return true;
            }
        }
    }

    if (auto* bin = ensureBinaryPage()) {
        finishChild();
        bin->setStatusMessage(text("已从") + sourceName
                                  + text("载入两个文件，正在自动比较。"));
        bin->openPair(leftPath, rightPath, true);
        return true;
    }
    return false;
}

void CompareWindow::openDroppedUrls(const QVariantList& urls)
{
    handleDrop(urls, this);
}

void CompareWindow::openDroppedPath(const QString& path, bool rightSide)
{
    const QString normalized = QDir::toNativeSeparators(path);
    const QFileInfo info(normalized);
    if (!info.exists() || (!info.isFile() && !info.isDir())) {
        const QString msg = text("拖放路径不存在或不是普通文件/文件夹：") + normalized;
        showStatus(msg);
        return;
    }

    QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : 0;
    if (auto* wf = workflowContract(page)) {
        if (wf->handleDropPaths({normalized}, page, QPointF(-1, -1), rightSide)) {
            return;
        }
    }
    const QString pageName = page ? page->objectName() : QString();
    QString workflowPrefix;
    if (pageName.endsWith(QStringLiteral("WorkflowPage"))) {
        workflowPrefix = pageName.left(pageName.size()
                                       - QStringLiteral("WorkflowPage").size());
    }
    if (page && !workflowPrefix.isEmpty()) {
        if (!info.isDir()) {
            const QString leftName = workflowPrefix + QStringLiteral("LeftPath");
            const QString rightName = workflowPrefix + QStringLiteral("RightPath");
            auto setPath = [page](const QString& name, const QString& value) {
                if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                    edit->setText(value);
                    return true;
                }
                if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                    combo->setCurrentText(value);
                    return true;
                }
                return false;
            };
            const QString sideName = rightSide ? rightName : leftName;
            const bool pathSet = setPath(sideName, normalized);
            if (pathSet) {
                const bool leftReady = (page->findChild<QLineEdit*>(leftName)
                                        && !page->findChild<QLineEdit*>(leftName)->text().trimmed().isEmpty())
                    || (page->findChild<QComboBox*>(leftName)
                        && !page->findChild<QComboBox*>(leftName)->currentText().trimmed().isEmpty());
                const bool rightReady = (page->findChild<QLineEdit*>(rightName)
                                         && !page->findChild<QLineEdit*>(rightName)->text().trimmed().isEmpty())
                    || (page->findChild<QComboBox*>(rightName)
                        && !page->findChild<QComboBox*>(rightName)->currentText().trimmed().isEmpty());
                if (leftReady && rightReady) {
                    startWorkflowCompare(page);
                }
                return;
            }
        }
    }

    if (info.isDir()) {
        showFolderCompare();
        page = workflowStack_->currentWidget();
        auto* folderPage = qobject_cast<FolderCompareDialog*>(page);
        if (!folderPage) {
            showStatus(text("当前页面无法接收文件夹拖放。"));
            return;
        }
        folderPage->dropFolders({normalized}, rightSide);
        return;
    }

    if (auto* bin = ensureBinaryPage()) {
        bin->dropFiles({normalized}, rightSide);
    }
}

void CompareWindow::handleDrop(const QVariantList& urls, QWidget* target,
                               const QPointF& dropPosition)
{
    IWorkflowPage* wf = dropWorkflowPage(target, this);
    if (!wf && workflowStack_) {
        wf = workflowContract(workflowStack_->currentWidget());
    }
    if (wf && wf->rejectBusyDrop()) {
        return;
    }
    const auto showDropStatus = [this, wf](const QString& message) {
        if (wf) {
            wf->setDropStatus(message);
        } else {
            showStatus(message);
        }
    };
    if (urls.isEmpty()) {
        showDropStatus(text("拖放内容中没有本地文件或文件夹。"));
        return;
    }
    const int maxDropCount = wf ? wf->maxDropCount() : 2;
    if (urls.size() > maxDropCount) {
        showDropStatus(maxDropCount == 3
                           ? text("三方合并一次最多拖放三个本地文件或文件夹。")
                           : text("一次拖放最多只能比较两个本地文件或文件夹。"));
        return;
    }

    const bool isTextPage = wf && wf->workflowId() == QLatin1String("text");
    QStringList paths;
    for (const QVariant& value : urls) {
        QUrl url = value.toUrl();
        if (!url.isValid()) {
            url = QUrl(value.toString());
        }
        if (!url.isLocalFile()) {
            showDropStatus(text("拖放只支持本地文件或文件夹。"));
            return;
        }
        const QString path = QDir::toNativeSeparators(url.toLocalFile());
        const QFileInfo info(path);
        if (!info.exists() || (!info.isFile() && !info.isDir())) {
            showDropStatus(isTextPage ? text("拖放项目不存在或不是普通文件/文件夹。")
                                      : text("拖放路径不存在或不是普通文件/文件夹：") + path);
            return;
        }
        paths.append(path);
    }

    if (wf && wf->handleDropPaths(paths, target, dropPosition)) {
        return;
    }

    bool rightSide = false;
    bool hasSide = false;
    if (target) {
        QWidget* cur = target;
        while (cur && cur != this) {
            const QString name = cur->objectName();
            if (name.contains(QStringLiteral("right"), Qt::CaseInsensitive)) {
                rightSide = true;
                hasSide = true;
                break;
            }
            if (name.contains(QStringLiteral("left"), Qt::CaseInsensitive)) {
                rightSide = false;
                hasSide = true;
                break;
            }
            cur = cur->parentWidget();
        }
    }
    if (!hasSide && target && dropPosition.x() >= 0 && dropPosition.y() >= 0) {
        const QPoint globalPoint = target->mapToGlobal(dropPosition.toPoint());
        QWidget* page = target;
        while (page && page != this
               && !page->objectName().endsWith(QStringLiteral("WorkflowPage"))) {
            page = page->parentWidget();
        }
        if (!page || page == this) {
            page = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        }
        if (page) {
            if (const auto resolved = workflowux::resolveDropSide(page, globalPoint, {}, {})) {
                rightSide = *resolved;
                hasSide = true;
            }
        }
    }

    if (paths.size() == 1) {
        openDroppedPath(paths.constFirst(), hasSide && rightSide);
        return;
    }
    const QFileInfo first(paths.at(0));
    const QFileInfo second(paths.at(1));
    if (first.isDir() != second.isDir()) {
        showDropStatus(text("拖放的两个项目必须同为文件或同为文件夹。"));
        return;
    }

    QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : 0;
    const QString pageName = page ? page->objectName() : QString();
    QString workflowPrefix;
    if (pageName.endsWith(QStringLiteral("WorkflowPage"))) {
        workflowPrefix = pageName.left(pageName.size()
                                       - QStringLiteral("WorkflowPage").size());
    }
    if (!workflowPrefix.isEmpty() && workflowPrefix != QLatin1String("binary")) {
        auto setPath = [page](const QString& name, const QString& path) {
            if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                edit->setText(path);
                return true;
            }
            if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                combo->setCurrentText(path);
                return true;
            }
            return false;
        };
        const bool leftSet = setPath(workflowPrefix + QStringLiteral("LeftPath"), paths.at(0));
        const bool rightSet = setPath(workflowPrefix + QStringLiteral("RightPath"), paths.at(1));
        if (leftSet && rightSet) {
            if (!startWorkflowCompare(page)) {
                showStatus(text("当前比较页面无法自动开始比较。"));
            }
            return;
        }
    }
    openLocalPaths(paths, text("比较页拖放"));
}

void CompareWindow::openFolderFiles(const QString& leftPath, const QString& rightPath)
{
    FolderCompareDialog* folder = qobject_cast<FolderCompareDialog*>(sender());
    if (!folder && workflowStack_) {
        folder = qobject_cast<FolderCompareDialog*>(workflowStack_->currentWidget());
    }
    QString parentId;
    QString relPath;
    if (folder) {
        for (const OpenSession& s : sessions_) {
            if (s.page == folder) {
                parentId = s.sessionId;
                break;
            }
        }
        const FolderCompareDialog::FileItem item = folder->findFile(leftPath, rightPath);
        relPath = item.relPath;
    }
    if (relPath.isEmpty()) {
        const QString p = !leftPath.isEmpty() ? leftPath : rightPath;
        relPath = QFileInfo(p).fileName();
    }
    if (!parentId.isEmpty() && !relPath.isEmpty()) {
        const int existing = childIndex(parentId, relPath);
        if (existing >= 0) {
            activateSession(existing);
            showStatus(text("已切换到已打开的子会话：%1").arg(sessions_.at(existing).title), 5000);
            return;
        }
    }

    openRoutedFiles(leftPath, rightPath, text("文件夹比较"), parentId, relPath);
}

void CompareWindow::openFolderAsText(const QString& leftPath, const QString& rightPath)
{
    FolderCompareDialog* folder = qobject_cast<FolderCompareDialog*>(sender());
    if (!folder && workflowStack_) {
        folder = qobject_cast<FolderCompareDialog*>(workflowStack_->currentWidget());
    }
    QString parentId;
    QString relPath;
    if (folder) {
        for (const OpenSession& s : sessions_) {
            if (s.page == folder) {
                parentId = s.sessionId;
                break;
            }
        }
        relPath = folder->findFile(leftPath, rightPath).relPath;
    }
    if (relPath.isEmpty()) {
        const QString p = !leftPath.isEmpty() ? leftPath : rightPath;
        relPath = QFileInfo(p).fileName();
    }
    openSession(QStringLiteral("text"));
    auto* td = qobject_cast<TextCompareDialog*>(workflowStack_->currentWidget());
    if (!td) {
        return;
    }
    if (leftPath.isEmpty() != rightPath.isEmpty()) {
        const bool isRight = leftPath.isEmpty();
        td->previewSingleSide(isRight, isRight ? rightPath : leftPath);
    } else {
        td->openPair(leftPath, rightPath);
    }
    if (!parentId.isEmpty()) {
        bindChild(activeSessionIndex(), parentId, relPath, leftPath, rightPath);
    }
}

void CompareWindow::openArchiveFiles(const QString& leftPath, const QString& rightPath)
{
    openRoutedFiles(leftPath, rightPath, text("压缩包比较"));
}

void CompareWindow::openTextOffsets(const QString& leftPath,
                                    const QString& rightPath,
                                    quint64 offsetA,
                                    quint64 offsetB)
{
    if (auto* bin = ensureBinaryPage()) {
        bin->openAtOffsets(leftPath, rightPath, offsetA, offsetB);
    }
}

