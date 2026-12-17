#include "foldercomparedialog_internal.h"

using namespace foldercomparedialog_detail;

void FolderCompareDialog::initShellMenus(workflowux::CompareShell* shell,
                                         const workflowux::AppMenus& menus)
{
    recompareAction_ = new QAction(text("重新比较"), shell);
    recompareAction_->setObjectName(QStringLiteral("folderStartButtonMenuAction"));
    connect(recompareAction_, &QAction::triggered, this, &FolderCompareDialog::startCompare);
    connect(recompareAction_, &QAction::changed, startButton_, [this]() {
        startButton_->setEnabled(recompareAction_->isEnabled());
    });
    workflowux::SessionShellCommands shellCommands;
    cancelAction_ = new QAction(text("取消"), shell);
    cancelAction_->setObjectName(QStringLiteral("folderCancelButtonMenuAction"));
    connect(cancelAction_, &QAction::triggered, this, &FolderCompareDialog::cancelCompare);
    connect(cancelAction_, &QAction::changed, cancelButton_, [this]() {
        cancelButton_->setEnabled(cancelAction_->isEnabled());
    });
    shellCommands.session = {{text("重新比较"), nullptr, recompareAction_},
                             {text("取消"), nullptr, cancelAction_}};
    printPreviewAction_ = new QAction(text("打印预览..."), shell);
    printPreviewAction_->setObjectName(QStringLiteral("folderPrintPreviewAction"));
    printPreviewAction_->setEnabled(false);
    connect(printPreviewAction_, &QAction::triggered, this, &FolderCompareDialog::printPreview);
    exportPdfAction_ = new QAction(text("导出 PDF..."), shell);
    exportPdfAction_->setObjectName(QStringLiteral("folderExportPdfAction"));
    exportPdfAction_->setEnabled(false);
    connect(exportPdfAction_, &QAction::triggered, this, &FolderCompareDialog::promptExportPdf);
    exportCascadeHtmlAction_ = new QAction(text("导出级联 HTML 报告 (含子文件差异)..."), shell);
    exportCascadeHtmlAction_->setObjectName(QStringLiteral("folderExportCascadeHtmlAction"));
    exportCascadeHtmlAction_->setEnabled(false);
    connect(exportCascadeHtmlAction_, &QAction::triggered,
            this, &FolderCompareDialog::promptExportCascadeHtml);
    exportFolderPatchAction_ = new QAction(text("导出多文件差异补丁 (.patch)..."), shell);
    exportFolderPatchAction_->setObjectName(QStringLiteral("folderExportPatchAction"));
    exportFolderPatchAction_->setEnabled(false);
    connect(exportFolderPatchAction_, &QAction::triggered,
            this, &FolderCompareDialog::promptExportFolderPatch);
    refreshSelectedAction_ = new QAction(text("刷新选中项/子目录"), shell);
    refreshSelectedAction_->setObjectName(QStringLiteral("folderRefreshSelectedAction"));
    refreshSelectedAction_->setShortcut(QKeySequence(QStringLiteral("Shift+F5")));
    refreshSelectedAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    refreshSelectedAction_->setEnabled(false);
    connect(refreshSelectedAction_, &QAction::triggered,
            this, &FolderCompareDialog::refreshSelectedSubset);
    auto* saveLeftSnapAct = new QAction(text("保存左侧目录快照 (.bfcsnap)..."), this);
    saveLeftSnapAct->setObjectName(QStringLiteral("folderSaveLeftSnapshotAction"));
    connect(saveLeftSnapAct, &QAction::triggered, this, [this]() { saveSnapshot(false); });
    auto* saveRightSnapAct = new QAction(text("保存右侧目录快照 (.bfcsnap)..."), this);
    saveRightSnapAct->setObjectName(QStringLiteral("folderSaveRightSnapshotAction"));
    connect(saveRightSnapAct, &QAction::triggered, this, [this]() { saveSnapshot(true); });
    auto* loadLeftSnapAct = new QAction(text("加载快照到左侧 (.bfcsnap)..."), this);
    loadLeftSnapAct->setObjectName(QStringLiteral("folderLoadLeftSnapshotAction"));
    connect(loadLeftSnapAct, &QAction::triggered, this, [this]() { loadSnapshot(false); });
    auto* loadRightSnapAct = new QAction(text("加载快照到右侧 (.bfcsnap)..."), this);
    loadRightSnapAct->setObjectName(QStringLiteral("folderLoadRightSnapshotAction"));
    connect(loadRightSnapAct, &QAction::triggered, this, [this]() { loadSnapshot(true); });
    shellCommands.file = {{text("选择左侧文件夹..."), leftButton_},
                          {text("选择右侧文件夹..."), rightButton_},
                          {QString(), nullptr, saveLeftSnapAct},
                          {QString(), nullptr, saveRightSnapAct},
                          {QString(), nullptr, loadLeftSnapAct},
                          {QString(), nullptr, loadRightSnapAct},
                          {text("导出报告..."), exportButton_},
                          {QString(), nullptr, exportCascadeHtmlAction_},
                          {QString(), nullptr, exportFolderPatchAction_},
                          {QString(), nullptr, printPreviewAction_},
                          {QString(), nullptr, exportPdfAction_}};
    auto* selectLeftNewerAct = new QAction(text("选中左侧较新文件"), this);
    selectLeftNewerAct->setObjectName(QStringLiteral("folderSelectLeftNewerAction"));
    connect(selectLeftNewerAct, &QAction::triggered, this, [this]() { selectNewer(false); });
    auto* selectRightNewerAct = new QAction(text("选中右侧较新文件"), this);
    selectRightNewerAct->setObjectName(QStringLiteral("folderSelectRightNewerAction"));
    connect(selectRightNewerAct, &QAction::triggered, this, [this]() { selectNewer(true); });
    auto* selectLeftOrphanAct = new QAction(text("选中左侧孤立项"), this);
    selectLeftOrphanAct->setObjectName(QStringLiteral("folderSelectLeftOrphansAction"));
    connect(selectLeftOrphanAct, &QAction::triggered, this, [this]() { selectOrphans(false); });
    auto* selectRightOrphanAct = new QAction(text("选中右侧孤立项"), this);
    selectRightOrphanAct->setObjectName(QStringLiteral("folderSelectRightOrphansAction"));
    connect(selectRightOrphanAct, &QAction::triggered, this, [this]() { selectOrphans(true); });
    shellCommands.edit = {{text("复制到左侧"), copyToLeftButton_},
                          {text("复制到右侧"), copyToRightButton_},
                          {text("移动到左侧"), moveToLeftButton_},
                          {text("移动到右侧"), moveToRightButton_},
                          {text("删除左侧"), deleteLeftButton_},
                          {text("删除右侧"), deleteRightButton_},
                          {text("重命名左侧"), renameLeftButton_},
                          {text("重命名右侧"), renameRightButton_},
                          {text("修改时间 (Touch)..."), touchButton_},
                          {QString(), nullptr, selectLeftNewerAct},
                          {QString(), nullptr, selectRightNewerAct},
                          {QString(), nullptr, selectLeftOrphanAct},
                          {QString(), nullptr, selectRightOrphanAct}};
    const QList<QPushButton*> shellFilterButtons = {allButton_, differencesButton_, sameButton_};
    for (int i = 0; i < shellFilterButtons.size(); ++i) {
        auto* button = shellFilterButtons.at(i);
        auto* action = new QAction(button->text(), shell);
        filterActions_[i] = action;
        action->setObjectName(button->objectName() + QStringLiteral("MenuAction"));
        action->setCheckable(true);
        action->setChecked(i == filterCombo_->currentIndex());
        action->setToolTip(button->toolTip());
        connect(action, &QAction::changed, button, [action, button]() {
            button->setEnabled(action->isEnabled());
            button->setChecked(action->isChecked());
        });
        connect(button, &QPushButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::triggered, this, [this, i]() {
            if (filterCombo_->currentIndex() == i) applyFilter(i);
            else filterCombo_->setCurrentIndex(i);
        });
    }
    auto* leftOnlyAct = new QAction(text("仅左侧"), shell);
    connect(leftOnlyAct, &QAction::triggered, this, [this]() { filterCombo_->setCurrentIndex(3); });
    auto* rightOnlyAct = new QAction(text("仅右侧"), shell);
    connect(rightOnlyAct, &QAction::triggered, this, [this]() { filterCombo_->setCurrentIndex(4); });
    auto* readErrAct = new QAction(text("仅读取错误"), shell);
    connect(readErrAct, &QAction::triggered, this, [this]() { filterCombo_->setCurrentIndex(5); });
    auto* leftNewerAct = new QAction(text("仅左侧较新"), shell);
    connect(leftNewerAct, &QAction::triggered, this, [this]() { filterCombo_->setCurrentIndex(6); });
    auto* rightNewerAct = new QAction(text("仅右侧较新"), shell);
    connect(rightNewerAct, &QAction::triggered, this, [this]() { filterCombo_->setCurrentIndex(7); });
    shellCommands.view = {{text("全部"), nullptr, filterActions_[0]},
                          {text("差异"), nullptr, filterActions_[1]},
                          {text("相同"), nullptr, filterActions_[2]},
                          {QString(), nullptr, leftOnlyAct},
                          {QString(), nullptr, rightOnlyAct},
                          {QString(), nullptr, readErrAct},
                          {QString(), nullptr, leftNewerAct},
                          {QString(), nullptr, rightNewerAct},
                          {text("结构"), structureButton_}, {text("展开全部"), expandButton_},
                          {text("折叠全部"), collapseButton_}, {text("刷新"), refreshButton_},
                          {QString(), nullptr, refreshSelectedAction_}};
    shellCommands.tools = {{text("高级规则"), advancedButton_}, {text("名称过滤"), filtersButton_},
                           {text("文件夹同步"), syncButton_}, {text("暂停/继续操作"), pauseOperationsButton_},
                           {text("重试失败项"), retryOperationsButton_}, {text("恢复未完成任务"), resumeOperationsButton_},
                           {text("放弃恢复"), discardRecoveryButton_}};
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell, text("递归文件夹比较"), shellCommands, menus);
}

bool FolderCompareDialog::busy() const
{
    return (compareTaskHost_ && compareTaskHost_->isRunning())
        || (operationTaskHost_ && operationTaskHost_->isRunning())
        || (snapshotTaskHost_ && snapshotTaskHost_->isRunning());
}

bool FolderCompareDialog::canRecompare() const
{
    return recompareAction_ && recompareAction_->isEnabled();
}

QString FolderCompareDialog::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void FolderCompareDialog::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

QJsonObject FolderCompareDialog::sessionState() const
{
    QJsonObject state{
        {QStringLiteral("folderLeftPath"), leftEdit_->text()},
        {QStringLiteral("folderRightPath"), rightEdit_->text()},
        {QStringLiteral("folderIncludePatterns"), includeEdit_->text()},
        {QStringLiteral("folderExcludePatterns"), excludeEdit_->text()},
        {QStringLiteral("folderExactContent"), exactCheck_->isChecked()},
        {QStringLiteral("folderIncludeHidden"), hiddenCheck_->isChecked()},
        {QStringLiteral("folderCompareEmptyDirs"), emptyDirsCheck_->isChecked()},
        {QStringLiteral("folderCompareModifiedTime"), modifiedTimeCheck_->isChecked()},
        {QStringLiteral("folderIgnoreDstHour"), ignoreDstCheck_->isChecked()},
        {QStringLiteral("folderCompareRules"), rulesCompareCheck_->isChecked()},
        {QStringLiteral("folderExpandArchives"), expandArchivesCheck_->isChecked()},
        {QStringLiteral("folderSyncBackup"), syncBackupCheck_->isChecked()},
        {QStringLiteral("folderModifiedTimeTolerance"), modifiedTimeToleranceSpin_->value()}
    };
    if (rulesCompareCheck_->isChecked()) {
        state.insert(QStringLiteral("folderRulesIgnoreWs"), rulesIgnoreWsCheck_->isChecked());
        state.insert(QStringLiteral("folderRulesIgnoreCase"), rulesIgnoreCaseCheck_->isChecked());
        state.insert(QStringLiteral("folderRulesIgnoreEol"), rulesIgnoreEolCheck_->isChecked());
        state.insert(QStringLiteral("folderRulesIgnoreComments"), rulesIgnoreCommentsCheck_->isChecked());
        if (rulesStructuredCheck_) {
            state.insert(QStringLiteral("folderRulesStructured"), rulesStructuredCheck_->isChecked());
        }
        if (rulesIgnoreRegexEdit_ && !rulesIgnoreRegexEdit_->text().trimmed().isEmpty()) {
            state.insert(QStringLiteral("folderRulesIgnoreRegex"), rulesIgnoreRegexEdit_->text().trimmed());
        }
    }
    if (quickFilterEdit_ && !quickFilterEdit_->text().isEmpty()) {
        state.insert(QStringLiteral("folderQuickFilter"), quickFilterEdit_->text());
    }
    if (syncOperationCombo_ && syncOperationCombo_->currentIndex() > 0) {
        state.insert(QStringLiteral("folderSyncOperation"), syncOperationCombo_->currentIndex());
    }
    return state;
}

bool FolderCompareDialog::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = text("文件夹任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    leftEdit_->setText(state.value(QStringLiteral("folderLeftPath")).toString());
    rightEdit_->setText(state.value(QStringLiteral("folderRightPath")).toString());
    includeEdit_->setText(state.value(QStringLiteral("folderIncludePatterns")).toString());
    excludeEdit_->setText(state.value(QStringLiteral("folderExcludePatterns")).toString());
    exactCheck_->setChecked(state.value(QStringLiteral("folderExactContent")).toBool(false));
    hiddenCheck_->setChecked(state.contains(QStringLiteral("folderIncludeHidden"))
                                 ? state.value(QStringLiteral("folderIncludeHidden")).toBool()
                                 : true);
    emptyDirsCheck_->setChecked(state.value(QStringLiteral("folderCompareEmptyDirs")).toBool(false));
    modifiedTimeCheck_->setChecked(state.value(QStringLiteral("folderCompareModifiedTime")).toBool(true));
    ignoreDstCheck_->setChecked(state.value(QStringLiteral("folderIgnoreDstHour")).toBool(false));
    rulesCompareCheck_->setChecked(state.value(QStringLiteral("folderCompareRules")).toBool(false));
    if (rulesIgnoreWsCheck_) {
        rulesIgnoreWsCheck_->setChecked(state.value(QStringLiteral("folderRulesIgnoreWs")).toBool(true));
    }
    if (rulesIgnoreCaseCheck_) {
        rulesIgnoreCaseCheck_->setChecked(state.value(QStringLiteral("folderRulesIgnoreCase")).toBool(false));
    }
    if (rulesIgnoreEolCheck_) {
        rulesIgnoreEolCheck_->setChecked(state.value(QStringLiteral("folderRulesIgnoreEol")).toBool(true));
    }
    if (rulesIgnoreCommentsCheck_) {
        rulesIgnoreCommentsCheck_->setChecked(state.value(QStringLiteral("folderRulesIgnoreComments")).toBool(false));
    }
    if (rulesStructuredCheck_) {
        rulesStructuredCheck_->setChecked(state.value(QStringLiteral("folderRulesStructured")).toBool(false));
    }
    if (rulesIgnoreRegexEdit_) {
        rulesIgnoreRegexEdit_->setText(state.value(QStringLiteral("folderRulesIgnoreRegex")).toString());
    }
    expandArchivesCheck_->setChecked(state.value(QStringLiteral("folderExpandArchives")).toBool(false));
    syncBackupCheck_->setChecked(state.value(QStringLiteral("folderSyncBackup")).toBool(syncFocusedMode_));
    modifiedTimeToleranceSpin_->setValue(state.value(QStringLiteral("folderModifiedTimeTolerance")).toInt(2));
    if (quickFilterEdit_) {
        quickFilterEdit_->setText(state.value(QStringLiteral("folderQuickFilter")).toString());
    }
    if (syncOperationCombo_ && state.contains(QStringLiteral("folderSyncOperation"))) {
        const int idx = state.value(QStringLiteral("folderSyncOperation")).toInt(0);
        if (idx >= 0 && idx < syncOperationCombo_->count()) {
            syncOperationCombo_->setCurrentIndex(idx);
        }
    }
    return true;
}

void FolderCompareDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

bool FolderCompareDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("文件夹任务正在运行，请等待任务结束后再替换输入。"));
    return true;
}

std::optional<bool> FolderCompareDialog::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
}

void FolderCompareDialog::dropFolders(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isDir();
        })) {
        setDropStatus(text("请拖入一个或两个本地文件夹。"));
        return;
    }
    if (paths.size() == 2) {
        setInputPath(false, paths.first());
        setInputPath(true, paths.last());
    } else {
        const bool right = side.value_or(!inputPath(false).isEmpty() && inputPath(true).isEmpty());
        if (busy()) return;
        setInputPath(right, paths.first());
    }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

void FolderCompareDialog::recompare()
{
    if (canRecompare()) recompareAction_->trigger();
}

void FolderCompareDialog::exportReport()
{
    if (entries_.isEmpty()) return;
    const QString path = QFileDialog::getSaveFileName(this,
                                                       text("导出文件夹比较报告"),
                                                       text("folder-comparison.html"),
                                                       text("HTML 报告 (*.html);;CSV 文件 (*.csv)"));
    if (path.isEmpty()) return;

    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) filtered.append(entries_.at(i));
    }
    QString error;
    const QString lowerPath = path.toLower();
    const bool isHtml = lowerPath.endsWith(QLatin1String(".html"))
        || lowerPath.endsWith(QLatin1String(".htm"));
    const bool ok = isHtml
        ? foldercompare::saveFolderReportHtml(path, leftRoot_, rightRoot_, filtered, &error)
        : foldercompare::saveFolderReportCsv(path, leftRoot_, rightRoot_, filtered, &error);
    if (!ok) {
        QMessageBox::warning(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("已导出 ")
                          + QString::number(filtered.size())
                          + text(" 个文件夹比较结果：")
                          + path);
}

bool FolderCompareDialog::canPrint() const
{
    return !busy() && !entries_.isEmpty();
}

bool FolderCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的文件夹比较结果。");
        return false;
    }
    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) filtered.append(entries_.at(i));
    }
    printbus::PrintJob job;
    job.title = text("文件夹比较报告");
    job.html = foldercompare::buildFolderReportHtml(leftRoot_, rightRoot_, filtered);
    job.suggestedPdfName = QStringLiteral("Compare_Folder_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void FolderCompareDialog::printPreview()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成文件夹比较再进行打印预览。"));
        return;
    }
    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) filtered.append(entries_.at(i));
    }
    printbus::PrintJob job;
    job.title = text("文件夹比较报告");
    job.html = foldercompare::buildFolderReportHtml(leftRoot_, rightRoot_, filtered);
    job.suggestedPdfName = QStringLiteral("Compare_Folder_Report.pdf");
    printbus::preview(this, job);
}

void FolderCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成文件夹比较再导出 PDF。"));
        return;
    }
    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) filtered.append(entries_.at(i));
    }
    printbus::PrintJob job;
    job.title = text("文件夹比较报告");
    job.html = foldercompare::buildFolderReportHtml(leftRoot_, rightRoot_, filtered);
    job.suggestedPdfName = QStringLiteral("Compare_Folder_Report.pdf");
    QString savedPath;
    if (printbus::promptExportPdf(this, job, &savedPath)) {
        statusLabel_->setText(text("文件夹比较 PDF 已保存：") + QDir::toNativeSeparators(savedPath));
    }
}
