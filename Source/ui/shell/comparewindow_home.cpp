#include "comparewindow_internal.h"

using namespace comparewindow_detail;

QVariantMap CompareWindow::sessionEntry(const bincompare::CompareSession& session,
                                        const QString& title,
                                        const QString& path,
                                        bool available,
                                        int sourceIndex) const
{
    QVariantMap entry;
    entry.insert(QStringLiteral("title"), title);
    entry.insert(QStringLiteral("subtitle"),
                 compactPathName(session.leftPath)
                     + text("  ↔  ")
                     + compactPathName(session.rightPath));
    entry.insert(QStringLiteral("leftPath"), QDir::toNativeSeparators(session.leftPath));
    entry.insert(QStringLiteral("rightPath"), QDir::toNativeSeparators(session.rightPath));
    entry.insert(QStringLiteral("path"), path);
    entry.insert(QStringLiteral("type"), text("二进制比较"));
    entry.insert(QStringLiteral("available"), available);
    entry.insert(QStringLiteral("locked"), false);
    entry.insert(QStringLiteral("legacy"), !path.isEmpty());
    entry.insert(QStringLiteral("sourceIndex"), sourceIndex);
    return entry;
}

QVariantMap CompareWindow::workflowSessionEntry(
    const bincompare::WorkflowSession& session,
    const QString& path,
    bool available,
    int sourceIndex) const
{
    const QStringList paths = visibleSessionPaths(session.workflowId, session.state);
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
    entry.insert(QStringLiteral("legacy"), false);
    entry.insert(QStringLiteral("sourceIndex"), sourceIndex);
    return entry;
}

QVariantList CompareWindow::savedSessionEntries() const
{
    QVariantList entries;
    const QStringList paths = rememberedSessionPaths();
    QSettings settings = settingsstore::open();
    const auto folderFor = [&settings](const QString& path) -> QString {
        const QString key = QString::fromLatin1(settingsstore::kSavedSessionFoldersPrefix)
            + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex());
        const QString f = settings.value(key).toString().trimmed();
        return f.isEmpty() ? QString::fromUtf8("默认") : f;
    };
    for (int index = 0; index < paths.size(); ++index) {
        const QString path = paths.at(index);
        const QString folder = folderFor(path);
        bincompare::WorkflowSession workflowSession;
        QString workflowError;
        if (bincompare::loadWorkflowSession(path,
                                            &workflowSession,
                                            &workflowError)) {
            QVariantMap m = workflowSessionEntry(workflowSession, path, true, index);
            m.insert(QStringLiteral("folder"), folder);
            entries.append(m);
            continue;
        }

        bincompare::CompareSession session;
        QString legacyError;
        const bool loaded = bincompare::loadCompareSession(
            path, &session, &legacyError);
        const QFileInfo info(path);
        const QString title = info.completeBaseName().isEmpty()
            ? info.fileName()
            : info.completeBaseName();
        if (loaded) {
            QVariantMap m = sessionEntry(session, title, path, true, index);
            m.insert(QStringLiteral("folder"), folder);
            entries.append(m);
        } else {
            QVariantMap entry;
            entry.insert(QStringLiteral("title"), title.isEmpty() ? path : title);
            entry.insert(QStringLiteral("subtitle"), text("会话文件不可用或格式不受支持"));
            entry.insert(QStringLiteral("path"), path);
            entry.insert(QStringLiteral("type"), text("二进制比较"));
            entry.insert(QStringLiteral("available"), false);
            entry.insert(QStringLiteral("locked"), false);
            entry.insert(QStringLiteral("legacy"), false);
            entry.insert(QStringLiteral("sourceIndex"), index);
            entry.insert(QStringLiteral("folder"), folder);
            entries.append(entry);
        }
    }
    return entries;
}

QVariantList CompareWindow::savedEntries() const
{
    QVariantList entries;
    bincompare::CompareSession session;
    if (autoSavedSession(&session)) {
        entries.append(sessionEntry(
            session, text("上次二进制比较"), QString(), true, 0));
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
        }
        return;
    }

    if (group == QLatin1String("auto") && index == 0) {
        bincompare::CompareSession session;
        if (!autoSavedSession(&session)) {
            return;
        }
        applyBinarySession(session, text("已从主页恢复上次二进制比较，请按 F5 开始比较。"));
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
            *error = text("旧版或损坏的会话不能直接重命名；请先打开并另存为新版会话。");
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
            *error = text("旧版或损坏的会话不能锁定；请先打开并另存为新版会话。");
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

void CompareWindow::promptHomeSessionFolder(int index)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    const QString path = paths.at(index);
    QSettings settings = settingsstore::open();
    const QString key = QString::fromLatin1(settingsstore::kSavedSessionFoldersPrefix)
        + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex());
    const QString current = settings.value(key).toString().trimmed();
    bool ok = false;
    const QString folder = QInputDialog::getText(
        this, text("设置会话分组"),
        text("请输入分组文件夹名称（留空则归入“默认”）："),
        QLineEdit::Normal, current, &ok).trimmed();
    if (!ok) return;
    if (folder.isEmpty() || folder == text("默认")) {
        settings.remove(key);
    } else {
        settings.setValue(key, folder);
    }
    settings.sync();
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

