#include "comparewindow_internal.h"
#include "dropoverlay.h"
#include "workflowrouter.h"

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
        if (dropOverlay_ && workflowStack_) {
            const QPoint local = workflowStack_->mapFromGlobal(mapToGlobal(event->position().toPoint()));
            dropOverlay_->showForPosition(local, event->mimeData()->urls().size());
        }
        return;
    }
    event->ignore();
}

void CompareWindow::dragMoveEvent(QDragMoveEvent* event)
{
    auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr);
    if (wf && wf->rejectBusyDrop()) {
        if (dropOverlay_) dropOverlay_->hideOverlay();
        event->ignore();
        return;
    }
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        if (dropOverlay_ && workflowStack_) {
            const QPoint local = workflowStack_->mapFromGlobal(mapToGlobal(event->position().toPoint()));
            dropOverlay_->showForPosition(local, event->mimeData()->urls().size());
        }
        return;
    }
    event->ignore();
}

void CompareWindow::dragLeaveEvent(QDragLeaveEvent* event)
{
    if (dropOverlay_) dropOverlay_->hideOverlay();
    QMainWindow::dragLeaveEvent(event);
}

void CompareWindow::dropEvent(QDropEvent* event)
{
    if (dropOverlay_) dropOverlay_->hideOverlay();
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
            const QString invalidArg = text("启动参数需要一个 .bfcworkspace 工作区、一个 .bfcsession 会话，或两个/三个本地文件/文件夹。");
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

    if ((arguments.size() == 4 || arguments.size() == 5) && arguments.at(0) == QLatin1String("--merge")) {
        return openLocalPaths(arguments.mid(1), text("启动参数"));
    }

    if (arguments.size() != 2 && arguments.size() != 3) {
        const QString invalidCount = text("启动参数只支持一个 .bfcworkspace、一个 .bfcsession，或两个/三个本地文件/文件夹。");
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
        if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
            wf->setDropStatus(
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
    if (paths.size() == 3 || paths.size() == 4) {
        const QString leftPath = QDir::toNativeSeparators(paths.at(0));
        const QString rightPath = QDir::toNativeSeparators(paths.at(1));
        const QString basePath = QDir::toNativeSeparators(paths.at(2));
        const QString outputPath = paths.size() == 4 ? QDir::toNativeSeparators(paths.at(3)) : QString();
        const QFileInfo leftInfo(leftPath);
        const QFileInfo rightInfo(rightPath);
        const QFileInfo baseInfo(basePath);
        if (!baseInfo.exists() || !leftInfo.exists() || !rightInfo.exists()) {
            showStatus(sourceName + text("路径不存在，请重新选择三个本地项目。"));
            return false;
        }
        if (baseInfo.isDir() && leftInfo.isDir() && rightInfo.isDir()) {
            openSession(QStringLiteral("foldermerge"));
            if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
                wf->startWorkflowThreeWayMerge(basePath, leftPath, rightPath, outputPath, nullptr, nullptr);
                showStatus(text("已从") + sourceName + text("打开三方文件夹合并并开始分析。"), 6000);
                return true;
            }
            return false;
        }
        if (baseInfo.isFile() && leftInfo.isFile() && rightInfo.isFile()) {
            openSession(QStringLiteral("merge"));
            if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
                wf->startWorkflowThreeWayMerge(basePath, leftPath, rightPath, outputPath, nullptr, nullptr);
                showStatus(text("已从") + sourceName + text("打开三方文本合并并开始合并。"), 6000);
                return true;
            }
            return false;
        }
        showStatus(sourceName + text("项目类型不一致：请使用三个文件，或三个文件夹。"));
        return false;
    }

    if (paths.size() != 2) {
        const QString msg = sourceName + text("需要两个或三个本地文件，或两个或三个本地文件夹。");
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
        auto* folder = folderParentContract(workflowStack_->currentWidget());
        if (!folder || folder->rejectBusyDrop()) return false;
        folder->handleDropPaths({leftPath, rightPath}, nullptr, QPointF(-1, -1), std::nullopt);
        return true;
    }

    if (leftInfo.isFile() && rightInfo.isFile()) {
        return openRoutedFiles(leftPath, rightPath, sourceName);
    }

    const QString mismatch = sourceName + text("项目类型不一致：请使用两个文件，或两个文件夹。");
    showStatus(mismatch);
    return false;
}

QVariantMap CompareWindow::workflowSessionEntry(
    const bincompare::WorkflowSession& session,
    const QString& path,
    bool available,
    int sourceIndex) const
{
    const QStringList paths = workflowfactory::visibleSessionPaths(session.workflowId, session.state);
    QVariantMap entry;
    entry.insert(QStringLiteral("title"), session.title);
    entry.insert(QStringLiteral("subtitle"),
                 compactPathName(paths.value(0)) + text("  ↔  ")
                     + compactPathName(paths.value(1)));
    entry.insert(QStringLiteral("leftPath"),
                 QDir::toNativeSeparators(paths.value(0)));
    entry.insert(QStringLiteral("rightPath"),
                 QDir::toNativeSeparators(paths.value(1)));
    entry.insert(QStringLiteral("path"), path);
    entry.insert(QStringLiteral("type"), workflowTitle(session.workflowId));
    entry.insert(QStringLiteral("available"), available);
    entry.insert(QStringLiteral("locked"), session.locked);
    entry.insert(QStringLiteral("sourceIndex"), sourceIndex);
    return entry;
}

QVariantList CompareWindow::savedSessionEntries() const
{
    QVariantList entries;
    const QStringList paths = rememberedSessionPaths();
    const auto folderFor = [](const QString& path) -> QString {
        const QString f = settingsstore::readSavedSessionFolder(path);
        return f.isEmpty() ? QString::fromUtf8("默认") : f;
    };
    for (int index = 0; index < paths.size(); ++index) {
        const QString path = paths.at(index);
        const QString folder = folderFor(path);
        const bool pinned = settingsstore::readSavedSessionPinned(path);
        bincompare::WorkflowSession workflowSession;
        QString workflowError;
        if (bincompare::loadWorkflowSession(path,
                                            &workflowSession,
                                            &workflowError)) {
            QVariantMap m = workflowSessionEntry(workflowSession, path, true, index);
            m.insert(QStringLiteral("folder"), folder);
            m.insert(QStringLiteral("pinned"), pinned);
            entries.append(m);
            continue;
        }

        const QFileInfo info(path);
        const QString title = info.completeBaseName().isEmpty()
            ? info.fileName()
            : info.completeBaseName();
        QVariantMap entry;
        entry.insert(QStringLiteral("title"), title.isEmpty() ? path : title);
        entry.insert(QStringLiteral("subtitle"), text("会话文件不可用或格式不受支持"));
        entry.insert(QStringLiteral("path"), path);
        entry.insert(QStringLiteral("type"), text("会话"));
        entry.insert(QStringLiteral("available"), false);
        entry.insert(QStringLiteral("locked"), false);
        entry.insert(QStringLiteral("sourceIndex"), index);
        entry.insert(QStringLiteral("folder"), folder);
        entry.insert(QStringLiteral("pinned"), pinned);
        entries.append(entry);
    }
    return entries;
}

QVariantList CompareWindow::savedEntries() const
{
    QVariantList entries;
    settingsstore::AutoSessionRecord record;
    if (settingsstore::readAutoSessionRecord(&record)) {
        bincompare::WorkflowSession autoSession;
        autoSession.workflowId = record.workflowId;
        autoSession.title = record.title.isEmpty()
            ? text("上次") + workflowTitle(record.workflowId)
            : record.title;
        autoSession.state = record.state;
        entries.append(workflowSessionEntry(autoSession, QString(), true, 0));
    }
    return entries;
}

void CompareWindow::launchWorkflow(const QString& workflowId)
{
    if (workflowId == QLatin1String("binary")) {
        openSession(QStringLiteral("binary"));
    } else if (workflowId == QLatin1String("folder")) {
        showFolderCompare();
    } else if (workflowId == QLatin1String("foldersync")) {
        openSession(QStringLiteral("foldersync"));
    } else if (workflowId == QLatin1String("text")) {
        showTextCompare();
    } else if (workflowId == QLatin1String("clipboard")) {
        showClipboardCompare();
    } else if (workflowId == QLatin1String("merge")) {
        showTextMerge();
    } else if (workflowId == QLatin1String("foldermerge")) {
        showFolderMerge();
    } else if (workflowId == QLatin1String("image")) {
        showImageCompare();
    } else if (workflowId == QLatin1String("archive")) {
        showArchiveCompare();
    } else if (workflowId == QLatin1String("table")) {
        showTableCompare();
    } else if (workflowId == QLatin1String("executable")) {
        showExecutableCompare();
    } else if (workflowId == QLatin1String("media")) {
        showMediaCompare();
    } else if (workflowId == QLatin1String("registry")) {
        showRegistryCompare();
    } else if (workflowId == QLatin1String("help")) {
        HelpDialog* dialog = new HelpDialog(HelpDialog::QuickStartPage, this);
        dialog->show();
        apptheme::applyWindowFrame(dialog, apptheme::isDark());
    } else if (workflowId == QLatin1String("about")) {
        HelpDialog* dialog = new HelpDialog(HelpDialog::SoftwareInformationPage, this);
        dialog->show();
        apptheme::applyWindowFrame(dialog, apptheme::isDark());
    } else if (workflowId == QLatin1String("settings")) {
        showSettings();
    }
}

void CompareWindow::openHomeSession(const QString& group, int index)
{
    if (group == QLatin1String("saved")) {
        const QStringList paths = rememberedSessionPaths();
        if (index < 0 || index >= paths.size()) {
            return;
        }
        const QString path = paths.at(index);
        QString error;
        if (!loadSessionFile(path, &error)) {
            QMessageBox::warning(this, text("载入失败"), error);
            return;
        }
        const int activeIdx = activeSessionIndex();
        if (activeIdx >= 0) {
            const OpenSession& s = sessions_.at(activeIdx);
            const QStringList vis = workflowfactory::visibleSessionPaths(s.workflowId, s.state);
            const QString p0 = vis.value(0).trimmed();
            const QString p1 = vis.value(1).trimmed();
            if (!p0.isEmpty() && !p1.isEmpty()
                && QFileInfo::exists(p0) && QFileInfo::exists(p1)) {
                startWorkflowCompare(s.page);
            }
        }
        return;
    }

    if (group == QLatin1String("auto") && index == 0) {
        settingsstore::AutoSessionRecord record;
        if (!settingsstore::readAutoSessionRecord(&record)) {
            return;
        }
        const QStringList vis = workflowfactory::visibleSessionPaths(record.workflowId, record.state);
        const QString p0 = vis.value(0).trimmed();
        const QString p1 = vis.value(1).trimmed();
        const bool canAutoCompare = !p0.isEmpty() && !p1.isEmpty()
            && QFileInfo::exists(p0) && QFileInfo::exists(p1);
        applyAutoSessionState(record.workflowId,
                              record.state,
                              canAutoCompare
                                  ? text("已恢复上次比较会话，正在开始比较。")
                                  : text("已从主页恢复上次比较会话，请确认路径后按 F5 开始比较。"),
                              canAutoCompare);
    }
}

void CompareWindow::editHomeSession(const QString& group, int index)
{
    if (group != QLatin1String("saved")) {
        return;
    }

    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        return;
    }
    const QString path = paths.at(index);
    QString error;
    if (!loadSessionFile(path, &error)) {
        QMessageBox::warning(this, text("载入失败"), error);
    }
}

bool CompareWindow::renameSavedSession(int index,
                                       const QString& title,
                                       QString* error)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        if (error) *error = text("保存会话索引无效。");
        return false;
    }
    const QString trimmedTitle = title.trimmed();
    if (trimmedTitle.isEmpty() || trimmedTitle.size() > 128) {
        if (error) *error = text("会话名称不能为空且不能超过 128 个字符。");
        return false;
    }

    bincompare::WorkflowSession session;
    QString loadError;
    if (!bincompare::loadWorkflowSession(paths.at(index), &session, &loadError)) {
        if (error) {
            *error = text("会话文件不可用或已损坏，无法重命名。");
        }
        return false;
    }
    if (session.locked) {
        if (error) *error = text("会话已锁定，不能重命名；请先解锁。");
        return false;
    }
    session.title = trimmedTitle;
    if (!bincompare::saveWorkflowSession(paths.at(index), session, error)) {
        return false;
    }
    for (int openIndex = 0; openIndex < sessions_.size(); ++openIndex) {
        if (sessions_.at(openIndex).savedPath == paths.at(index)) {
            sessions_[openIndex].title = trimmedTitle;
            updateSessionTab(openIndex);
        }
    }
    emit homeListsChanged();
    return true;
}

bool CompareWindow::removeSavedSession(int index, QString* error)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        if (error) *error = text("保存会话索引无效。");
        return false;
    }
    bincompare::WorkflowSession session;
    QString loadError;
    if (bincompare::loadWorkflowSession(paths.at(index), &session, &loadError)
        && session.locked) {
        if (error) *error = text("会话已锁定，不能删除保存记录；请先解锁。");
        return false;
    }
    forgetSession(paths.at(index));
    return true;
}

bool CompareWindow::lockSaved(int index,
                                          bool locked,
                                          QString* error)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        if (error) *error = text("保存会话索引无效。");
        return false;
    }
    bincompare::WorkflowSession session;
    QString loadError;
    if (!bincompare::loadWorkflowSession(paths.at(index), &session, &loadError)) {
        if (error) {
            *error = text("会话文件不可用或已损坏，无法锁定。");
        }
        return false;
    }
    session.locked = locked;
    if (!bincompare::saveWorkflowSession(paths.at(index), session, error)) {
        return false;
    }
    for (int openIndex = 0; openIndex < sessions_.size(); ++openIndex) {
        if (sessions_.at(openIndex).savedPath == paths.at(index)) {
            sessions_[openIndex].locked = locked;
            updateSessionTab(openIndex);
        }
    }
    emit homeListsChanged();
    return true;
}

void CompareWindow::renameHomeSession(int index, const QString& title)
{
    QString error;
    if (!renameSavedSession(index, title, &error)) {
        QMessageBox::warning(this, text("重命名会话失败"), error);
    }
}

void CompareWindow::setHomeSessionFolder(int index, const QString& folder)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    settingsstore::writeSavedSessionFolder(paths.at(index), folder);
    emit homeListsChanged();
}

void CompareWindow::togglePinHomeSession(int index)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    const QString path = paths.at(index);
    const bool pinned = settingsstore::readSavedSessionPinned(path);
    settingsstore::writeSavedSessionPinned(path, !pinned);
    emit homeListsChanged();
}

int CompareWindow::openHomeSessionFolder(const QString& folderPath)
{
    const QString normTarget = settingsstore::normalizeSessionFolderPath(folderPath);
    const bool matchDefault = folderPath.trimmed() == text("默认") || normTarget.isEmpty();
    const QStringList paths = rememberedSessionPaths();
    QVector<QWidget*> openedPages;
    for (int i = 0; i < paths.size(); ++i) {
        const QString p = paths.at(i);
        const QString f = settingsstore::readSavedSessionFolder(p);
        const bool match = matchDefault
            ? f.isEmpty()
            : (f == normTarget || f.startsWith(normTarget + QLatin1Char('/')));
        if (!match) continue;
        QString error;
        if (!loadSessionFile(p, &error)) continue;
        const int activeIdx = activeSessionIndex();
        if (activeIdx >= 0) {
            openedPages.append(sessions_.at(activeIdx).page);
        }
    }
    if (!openedPages.isEmpty()) {
        // Trigger auto-compare on the last opened tab after all tabs are loaded
        // so an in-flight task does not block loading subsequent tabs in the batch.
        const int activeIdx = activeSessionIndex();
        if (activeIdx >= 0) {
            const OpenSession& s = sessions_.at(activeIdx);
            const QStringList vis = workflowfactory::visibleSessionPaths(s.workflowId, s.state);
            const QString p0 = vis.value(0).trimmed();
            const QString p1 = vis.value(1).trimmed();
            if (!p0.isEmpty() && !p1.isEmpty()
                && QFileInfo::exists(p0) && QFileInfo::exists(p1)) {
                startWorkflowCompare(s.page);
            }
        }
        showStatus(text("已批量打开分组中的 %1 个会话。").arg(openedPages.size()), 4500);
    }
    return openedPages.size();
}

void CompareWindow::promptHomeSessionFolder(int index)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    const QString path = paths.at(index);
    const QString current = settingsstore::readSavedSessionFolder(path);
    bool ok = false;
    const QString folder = QInputDialog::getText(
        this, text("设置会话分组"),
        text("请输入分组路径（支持多级，用 / 分隔，例如：项目/后端/API；留空归入“默认”）："),
        QLineEdit::Normal, current, &ok).trimmed();
    if (!ok) return;
    settingsstore::writeSavedSessionFolder(path, folder);
    emit homeListsChanged();
}

CompareWindow* CompareWindow::openNewWindow()
{
    auto* win = new CompareWindow();
    win->setAttribute(Qt::WA_DeleteOnClose);
    const QPoint offset = pos() + QPoint(28, 28);
    win->move(offset);
    win->show();
    win->raise();
    win->activateWindow();
    return win;
}

bool CompareWindow::detachSessionToNewWindow(int index, const QPoint& globalPos)
{
    if (index < 0 || index >= sessions_.size()) return false;
    if (taskRunning(sessions_.at(index))) {
        showStatus(text("当前标签任务仍在运行，请等待结束后再移出到新窗口。"), 6000);
        return false;
    }
    captureSessionState(index);
    const OpenSession snapshot = sessions_.at(index);
    auto* win = new CompareWindow();
    win->setAttribute(Qt::WA_DeleteOnClose);
    if (!globalPos.isNull()) {
        win->move(globalPos - QPoint(120, 24));
    } else {
        win->move(pos() + QPoint(32, 32));
    }
    win->show();
    QString error;
    QWidget* newPage = win->createWorkflowPage(snapshot.workflowId);
    if (newPage) {
        win->applyWorkflowState(snapshot.workflowId, newPage, snapshot.state, &error);
        win->addSession(QUuid::createUuid().toString(QUuid::WithoutBraces),
                        snapshot.workflowId, snapshot.title, newPage,
                        snapshot.state, true, snapshot.locked, snapshot.savedPath);
    }
    win->raise();
    win->activateWindow();
    if (sessions_.size() > 1) {
        closeSession(index);
    }
    return true;
}

void CompareWindow::removeHomeSession(int index)
{
    if (QMessageBox::question(
            this,
            text("删除保存记录"),
            text("只从 Compare 的保存会话列表中移除此记录；不会删除会话文件或左右输入文件。继续吗？"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!removeSavedSession(index, &error)) {
        QMessageBox::warning(this, text("删除会话失败"), error);
    }
}

void CompareWindow::lockHome(int index, bool locked)
{
    QString error;
    if (!lockSaved(index, locked, &error)) {
        QMessageBox::warning(this, text("修改锁定状态失败"), error);
    }
}

void CompareWindow::showWorkbench()
{
    if (!workflowStack_ || !workbenchPage_) {
        return;
    }
    captureSessionState(activeSessionIndex());
    activeSessionId_.clear();
    if (sessionTabs_) {
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(-1);
        synchronizingSessionTabs_ = false;
    }
    workflowStack_->setCurrentWidget(workbenchPage_);
    saveSessionAction_->setEnabled(false);
    saveSessionAsAction_->setEnabled(false);
    if (exportScriptAction_) {
        exportScriptAction_->setEnabled(false);
    }
    lockSessionAction_->setChecked(false);
    lockSessionAction_->setEnabled(false);
    clearStatus();
    statusBar()->clearMessage();
    statusBar()->hide();
    syncMenus();
    setWindowTitle(text("主页 - Compare 对比大师"));
}

bool CompareWindow::isDarkTheme() const
{
    return apptheme::isDark();
}

QString CompareWindow::themeMode() const
{
    return apptheme::modeKey(apptheme::currentMode());
}

QString CompareWindow::accentHex() const
{
    return apptheme::accentColor(apptheme::isDark()).name();
}

QString CompareWindow::accentSoftHex() const
{
    return apptheme::accentSoftColor(apptheme::isDark()).name();
}

QString CompareWindow::accentFgHex() const
{
    QString hex = apptheme::accentColor(apptheme::isDark()).name();
    if (hex.startsWith(QLatin1Char('#'))) hex.remove(0, 1);
    return hex;
}

void CompareWindow::openCmdPalette()
{
    showCmdPalette();
}

void CompareWindow::showCmdPalette()
{
    QVector<CmdItem> items;
    const auto addWorkflow = [&](const QString& id, const QString& title,
                                 const QString& kw, apptheme::IconId icon,
                                 const QString& shortcut = QString()) {
        items.append({id, title, text("新建会话"), kw, shortcut, icon,
                      [this, id]() { launchWorkflow(id); }});
    };
    addWorkflow(QStringLiteral("text"), text("文本比较"), QStringLiteral("wb text txt code"),
                apptheme::IconId::TextCompare, QStringLiteral("Ctrl+Shift+T"));
    addWorkflow(QStringLiteral("clipboard"), text("剪贴板即时比较"), QStringLiteral("jtb clip clipboard"),
                apptheme::IconId::Clipboard, QStringLiteral("Ctrl+Shift+C"));
    addWorkflow(QStringLiteral("folder"), text("文件夹比较"), QStringLiteral("wjj dir folder"),
                apptheme::IconId::FolderCompare, QStringLiteral("Ctrl+Shift+D"));
    addWorkflow(QStringLiteral("binary"), text("二进制比较"), QStringLiteral("ejz bin hex binary"),
                apptheme::IconId::Binary);
    addWorkflow(QStringLiteral("image"), text("图像比较"), QStringLiteral("tx tp image png jpg"),
                apptheme::IconId::ImageCompare, QStringLiteral("Ctrl+Shift+I"));
    addWorkflow(QStringLiteral("table"), text("表格比较"), QStringLiteral("bg csv xlsx html table"),
                apptheme::IconId::TableCompare, QStringLiteral("Ctrl+Shift+B"));
    addWorkflow(QStringLiteral("merge"), text("三方文本合并"), QStringLiteral("hb merge 3way"),
                apptheme::IconId::TextMerge, QStringLiteral("Ctrl+Shift+G"));
    addWorkflow(QStringLiteral("foldermerge"), text("文件夹合并"), QStringLiteral("wjjhb folder merge"),
                apptheme::IconId::FolderMerge, QStringLiteral("Ctrl+Shift+F"));
    addWorkflow(QStringLiteral("archive"), text("ZIP / ZIP64 比较"), QStringLiteral("ysb zip tar gz 7z rar archive"),
                apptheme::IconId::ArchiveCompare, QStringLiteral("Ctrl+Shift+Z"));
    addWorkflow(QStringLiteral("executable"), text("EXE / DLL 版本比较"), QStringLiteral("exe dll pe"),
                apptheme::IconId::ExecutableCompare, QStringLiteral("Ctrl+Shift+V"));
    addWorkflow(QStringLiteral("media"), text("媒体标签比较"), QStringLiteral("mt media audio video"),
                apptheme::IconId::MediaCompare, QStringLiteral("Ctrl+Shift+M"));
    addWorkflow(QStringLiteral("registry"), text("注册表导出比较"), QStringLiteral("zcb reg registry"),
                apptheme::IconId::RegistryCompare, QStringLiteral("Ctrl+Shift+R"));

    const QVariantList saved = savedSessionEntries();
    for (int i = 0; i < saved.size() && i < 8; ++i) {
        const QVariantMap entry = saved.at(i).toMap();
        const QString title = entry.value(QStringLiteral("title")).toString();
        items.append({QStringLiteral("saved_%1").arg(i), title, text("已保存会话"),
                      entry.value(QStringLiteral("leftPath")).toString() + QLatin1Char(' ')
                          + entry.value(QStringLiteral("rightPath")).toString(),
                      QString(), apptheme::IconId::Sessions,
                      [this, i]() { openHomeSession(QStringLiteral("saved"), i); }});
    }
    const QVariantList autoSaved = savedEntries();
    for (int i = 0; i < autoSaved.size() && i < 5; ++i) {
        const QVariantMap entry = autoSaved.at(i).toMap();
        const QString title = entry.value(QStringLiteral("title")).toString();
        items.append({QStringLiteral("auto_%1").arg(i), title, text("最近会话"),
                      entry.value(QStringLiteral("leftPath")).toString() + QLatin1Char(' ')
                          + entry.value(QStringLiteral("rightPath")).toString(),
                      QString(), apptheme::IconId::Sessions,
                      [this, i]() { openHomeSession(QStringLiteral("auto"), i); }});
    }

    items.append({QStringLiteral("home"), text("返回现代主页"), text("导航"),
                  QStringLiteral("zy home start"), QString(), apptheme::IconId::Home,
                  [this]() { showWorkbench(); }});
    items.append({QStringLiteral("new_window"), text("新建独立窗口"), text("窗口"),
                  QStringLiteral("xjck new window"), QStringLiteral("Ctrl+N"), apptheme::IconId::Sessions,
                  [this]() { openNewWindow(); }});
    if (activeSessionIndex() >= 0) {
        const int curIdx = activeSessionIndex();
        items.append({QStringLiteral("detach_tab"), text("将当前标签移出到独立新窗口"), text("窗口"),
                      QStringLiteral("bq detach tear out window"), QString(), apptheme::IconId::Sessions,
                      [this, curIdx]() { detachSessionToNewWindow(curIdx); }});
        if (saveSessionDefaultAction_ && saveSessionDefaultAction_->isEnabled()) {
            items.append({QStringLiteral("save_session_default"), text("将当前规则设为新建默认值"), text("会话模板"),
                          QStringLiteral("mr default template save rules"), QString(), apptheme::IconId::Save,
                          [this]() { saveActiveSessionAsDefault(); }});
        }
        if (resetSessionDefaultAction_ && resetSessionDefaultAction_->isEnabled()) {
            items.append({QStringLiteral("reset_session_default"), text("恢复当前类型新建默认值"), text("会话模板"),
                          QStringLiteral("hf reset default template rules"), QString(), apptheme::IconId::Reset,
                          [this]() { resetActiveSessionDefault(); }});
        }
    }
    for (int i = 0; i < sessions_.size(); ++i) {
        const OpenSession& s = sessions_.at(i);
        items.append({QStringLiteral("tab_%1").arg(i),
                      text("切换标签：%1").arg(s.title), text("已打开标签"),
                      s.workflowId + QLatin1Char(' ') + s.title, QString(), apptheme::IconId::Sessions,
                      [this, i]() { activateSession(i); }});
    }
    items.append({QStringLiteral("settings"), text("打开设置"), text("外观与配置"),
                  QStringLiteral("sz settings font theme"), QString(), apptheme::IconId::Settings,
                  [this]() { showSettings(); }});
    items.append({QStringLiteral("theme_system"), text("主题：跟随 Windows 系统"), text("外观与配置"),
                  QStringLiteral("zt xt theme system"), QString(), apptheme::IconId::Monitor,
                  [this]() { setThemeMode(QStringLiteral("system")); }});
    items.append({QStringLiteral("theme_light"), text("主题：切换为现代浅色"), text("外观与配置"),
                  QStringLiteral("zt qs light"), QString(), apptheme::IconId::Sun,
                  [this]() { setThemeMode(QStringLiteral("light")); }});
    items.append({QStringLiteral("theme_dark"), text("主题：切换为现代深色"), text("外观与配置"),
                  QStringLiteral("zt ss dark"), QString(), apptheme::IconId::Moon,
                  [this]() { setThemeMode(QStringLiteral("dark")); }});
    const bool smoothOn = apptheme::smoothScrolling();
    items.append({QStringLiteral("toggle_smooth_scroll"),
                  smoothOn ? text("滚动手感：关闭平滑滚动") : text("滚动手感：开启平滑滚动"),
                  text("外观与配置"), QStringLiteral("gd ph smooth scroll"), QString(),
                  apptheme::IconId::Settings,
                  [this, smoothOn]() {
        apptheme::setSmoothScrolling(!smoothOn);
        showToast(!smoothOn ? text("已开启平滑滚动与差异缓动跳转") : text("已关闭平滑滚动"));
    }});

    if (nextFileAction_ && nextFileAction_->isEnabled()) {
        items.append({QStringLiteral("child_next"), text("下一差异文件（父文件夹）"), text("子会话导航"),
                      QStringLiteral("xy next file diff folder"), QStringLiteral("Ctrl+M"),
                      apptheme::IconId::NextDiff,
                      [this]() { stepChildFile(1); }});
        items.append({QStringLiteral("child_prev"), text("上一差异文件（父文件夹）"), text("子会话导航"),
                      QStringLiteral("sy prev file diff folder"), QStringLiteral("Ctrl+Alt+M"),
                      apptheme::IconId::PrevDiff,
                      [this]() { stepChildFile(-1); }});
        items.append({QStringLiteral("child_parent"), text("返回父文件夹"), text("子会话导航"),
                      QStringLiteral("fh parent folder back"), QStringLiteral("Alt+Up"),
                      apptheme::IconId::FolderCompare,
                      [this]() { gotoParentFolder(); }});
    }
    if (copyRightNextAction_ && copyRightNextAction_->isEnabled()) {
        items.append({QStringLiteral("child_copy_right"), text("复制到右侧并打开下一差异文件"), text("子会话导航"),
                      QStringLiteral("fz copy right next"), QStringLiteral("Alt+Shift+R"),
                      apptheme::IconId::CopyRight,
                      [this]() { copyChildAndNext(true); }});
    }
    if (copyLeftNextAction_ && copyLeftNextAction_->isEnabled()) {
        items.append({QStringLiteral("child_copy_left"), text("复制到左侧并打开下一差异文件"), text("子会话导航"),
                      QStringLiteral("fz copy left next"), QStringLiteral("Alt+Shift+L"),
                      apptheme::IconId::CopyLeft,
                      [this]() { copyChildAndNext(false); }});
    }
    if (viewRecompareAction_ && viewRecompareAction_->isEnabled()) {
        items.append({QStringLiteral("recompare"), text("重新比较当前会话"), text("当前页命令"),
                      QStringLiteral("cx recompare refresh"), QStringLiteral("F5"),
                      apptheme::IconId::Reload,
                      [this]() { viewRecompareAction_->trigger(); }});
    }
    if (workflowStack_ && workflowStack_->currentWidget() != workbenchPage_) {
        items.append({QStringLiteral("print_preview"), text("打印预览当前比较结果"), text("打印与导出"),
                      QStringLiteral("dy print preview report"), QStringLiteral("Ctrl+P"),
                      apptheme::IconId::File,
                      [this]() { printActivePage(false); }});
        items.append({QStringLiteral("export_script"), text("导出当前会话为自动化脚本 (@script.txt)"), text("打印与导出"),
                      QStringLiteral("dc jb script automation export"), QString(),
                      apptheme::IconId::File,
                      [this]() { exportSessionScript(); }});
        items.append({QStringLiteral("export_pdf"), text("导出当前比较结果为 PDF"), text("打印与导出"),
                      QStringLiteral("dc pdf export report"), QString(),
                      apptheme::IconId::Save,
                      [this]() { printActivePage(true); }});
    }

    CmdPalette* palette = new CmdPalette(this);
    palette->setAttribute(Qt::WA_DeleteOnClose);
    palette->setItems(items);
    palette->openCentered(this);
}

void CompareWindow::setThemeMode(const QString& mode)
{
    apptheme::setMode(apptheme::parseMode(mode));
    applyStyle();
}


