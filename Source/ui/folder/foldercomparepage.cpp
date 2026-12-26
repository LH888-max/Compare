#include "foldercomparepage.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "folderactionexecutor.h"
#include "folderfilterbar.h"
#include "folderincremental.h"
#include "folderresultmodel.h"
#include "foldersessioncodec.h"
#include "foldersyncpanel.h"
#include "foldertreecontroller.h"
#include "folderwidgets.h"
#include "formatutils.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "sessionrulesdialog.h"
#include "toggleswitch.h"

#include <QAbstractItemDelegate>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <memory>

using namespace foldercommon;

namespace {

FolderComparePage::FileItem toFileItem(const FolderTreeFileItem& item)
{
    return {item.relPath, item.leftPath, item.rightPath, item.status};
}

} // namespace

FolderComparePage::FolderComparePage(QWidget* parent, const workflowux::AppMenus& menus)
    : QWidget(parent),
      tree_(new FolderTreeController(this)),
      actions_(new FolderActionExecutor(this)),
      menuBuilder_(new FolderContextMenuBuilder(this)),
      session_(new FolderSessionCodec(this)),
      leftEdit_(new QLineEdit(this)),
      rightEdit_(new QLineEdit(this)),
      includeEdit_(new QLineEdit(text("*"), this)),
      excludeEdit_(new QLineEdit(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      exactCheck_(new ToggleSwitch(text("精确比较文件内容"), this)),
      hiddenCheck_(new ToggleSwitch(text("包含隐藏文件"), this)),
      emptyDirsCheck_(new ToggleSwitch(text("比较空目录"), this)),
      ignoreFolderStructureCheck_(new ToggleSwitch(text("忽略文件夹结构（按文件名扁平对比）"), this)),
      modifiedTimeCheck_(new ToggleSwitch(text("比较修改时间"), this)),
      ignoreDstCheck_(new ToggleSwitch(text("忽略夏令时 1 小时时差"), this)),
      rulesCompareCheck_(new ToggleSwitch(text("按文本规则比较内容"), this)),
      rulesIgnoreWsCheck_(new ToggleSwitch(text("忽略空白"), this)),
      rulesIgnoreCaseCheck_(new ToggleSwitch(text("忽略大小写"), this)),
      rulesIgnoreEolCheck_(new ToggleSwitch(text("忽略行尾"), this)),
      rulesIgnoreCommentsCheck_(new ToggleSwitch(text("忽略注释"), this)),
      rulesStructuredCheck_(new ToggleSwitch(text("规范化 JSON/XML/INI"), this)),
      rulesIgnoreRegexEdit_(new QLineEdit(this)),
      expandArchivesCheck_(new ToggleSwitch(text("原地展开归档（.zip / .tar / .7z / .rar）"), this)),
      compareAttributesCheck_(new ToggleSwitch(text("比较 NTFS 属性 (R/H/S/A)"), this)),
      compareSymlinksCheck_(new ToggleSwitch(text("比对符号链接与联接目标"), this)),
      compareFileVersionsCheck_(new ToggleSwitch(text("比较 PE 文件版本 (.exe/.dll)"), this)),
      modifiedTimeToleranceSpin_(new QSpinBox(this)),
      filterBar_(new FolderFilterBar(this)),
      quickFilterEdit_(filterBar_->lineEdit()),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      filterCombo_(new QComboBox(this)),
      exportButton_(new QPushButton(text("导出"), this)),
      copyToLeftButton_(new QPushButton(text("复制到左侧"), this)),
      copyToRightButton_(new QPushButton(text("复制到右侧"), this)),
      moveToLeftButton_(new QPushButton(text("移动到左侧"), this)),
      moveToRightButton_(new QPushButton(text("移动到右侧"), this)),
      deleteLeftButton_(new QPushButton(text("删除左侧"), this)),
      deleteRightButton_(new QPushButton(text("删除右侧"), this)),
      renameLeftButton_(new QPushButton(text("重命名左侧"), this)),
      renameRightButton_(new QPushButton(text("重命名右侧"), this)),
      touchButton_(new QPushButton(text("修改时间..."), this)),
      pauseOperationsButton_(new QPushButton(text("暂停操作"), this)),
      retryOperationsButton_(new QPushButton(text("重试失败项"), this)),
      resumeOperationsButton_(new QPushButton(text("恢复未完成任务"), this)),
      discardRecoveryButton_(new QPushButton(text("放弃恢复"), this)),
      syncButton_(new QPushButton(text("文件夹同步"), this)),
      allButton_(new QPushButton(text("全部"), this)),
      differencesButton_(new QPushButton(text("差异"), this)),
      sameButton_(new QPushButton(text("相同"), this)),
      structureButton_(new QPushButton(text("结构"), this)),
      filtersButton_(new QPushButton(text("过滤"), this)),
      expandButton_(new QPushButton(text("展开"), this)),
      collapseButton_(new QPushButton(text("折叠"), this)),
      refreshButton_(new QPushButton(text("刷新"), this)),
      logView_(new QPlainTextEdit(this)),
      advancedButton_(new QToolButton(this)),
      advancedWidget_(new QWidget(this)),
      pairedResults_(new PairedResultView(this)),
      compareTaskHost_(new comparetask::AsyncTaskHost(this))
{
    auto* sessionStatusBar = new workflowux::ShellStatus(text("请选择左右两个文件夹。"), this, false);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    qRegisterMetaType<QVector<foldercompare::FolderEntry>>("QVector<foldercompare::FolderEntry>");
    setWindowTitle(text("递归文件夹比较"));
    resize(1080, 700);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    contentCompareButton_ = new QPushButton(text("内容比对"), this);
    const auto lc = foldercomparewidgets::LayoutControls{
        this, leftEdit_, rightEdit_, leftButton_, rightButton_, filterBar_, advancedWidget_,
        includeEdit_, excludeEdit_, exactCheck_, hiddenCheck_, emptyDirsCheck_, modifiedTimeCheck_,
        modifiedTimeToleranceSpin_, ignoreDstCheck_, rulesCompareCheck_, rulesIgnoreWsCheck_,
        rulesIgnoreCaseCheck_, rulesIgnoreEolCheck_, rulesIgnoreCommentsCheck_, rulesStructuredCheck_,
        rulesIgnoreRegexEdit_, expandArchivesCheck_, compareAttributesCheck_,
        compareSymlinksCheck_, compareFileVersionsCheck_, nullptr, nullptr, startButton_, cancelButton_,
        allButton_, differencesButton_, sameButton_, structureButton_, contentCompareButton_,
        advancedButton_, filtersButton_, expandButton_, collapseButton_, refreshButton_,
        exportButton_, copyToLeftButton_, copyToRightButton_, syncButton_, pairedResults_,
        filterCombo_, logView_, statusLabel_, moveToLeftButton_, moveToRightButton_,
        deleteLeftButton_, deleteRightButton_, renameLeftButton_, renameRightButton_,
        touchButton_, pauseOperationsButton_, retryOperationsButton_, resumeOperationsButton_,
        discardRecoveryButton_
    };
    foldercomparewidgets::configureControlDefaults(lc);
    table_ = pairedResults_->leftView();
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);

    logToggleButton_ = new QToolButton(this);
    logToggleButton_->setObjectName(QStringLiteral("folderLogToggle"));
    logToggleButton_->setCheckable(true);
    logToggleButton_->setAutoRaise(true);
    logToggleButton_->setProperty("statusBarControl", true);
    logToggleButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    logToggleButton_->setIconSize(QSize(11, 11));
    logToggleButton_->setIcon(apptheme::icon(apptheme::IconId::ChevronRight));
    logToggleButton_->setText(text("日志 (0)"));
    logToggleButton_->setToolTip(text("展开或收起底部操作日志抽屉"));
    sessionStatusBar->addIndicator(logToggleButton_);
    const auto updateLogToggle = [this]() {
        const int count = logView_->document()->isEmpty() ? 0 : logView_->document()->blockCount();
        const bool open = logView_->isVisible();
        logToggleButton_->setChecked(open);
        logToggleButton_->setIcon(apptheme::icon(open ? apptheme::IconId::ChevronDown : apptheme::IconId::ChevronRight));
        logToggleButton_->setText(text("日志 (%1)").arg(count));
    };
    connect(logToggleButton_, &QToolButton::toggled, this, [this, updateLogToggle](bool checked) {
        logView_->setVisible(checked);
        updateLogToggle();
    });
    connect(logView_, &QPlainTextEdit::textChanged, this, updateLogToggle);

    model_ = tree_->model();
    QPointer<FolderComparePage> self(this);
    model_->setInlineRenameHandler([self](int entryIndex, bool onRight, const QString& newName) {
        if (!self) return;
        QMetaObject::invokeMethod(
            self,
            [self, entryIndex, onRight, newName]() {
                if (self) self->actions_->commitInlineRename(entryIndex, onRight, newName);
            },
            Qt::QueuedConnection);
    });
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 2, 4}, {1, 3, 5});

    statusSpine_ = new FolderStatusSpine(pairedResults_, this);
    statusSpine_->setContextMenuCallback([this](int row, const QPoint& globalPos) {
        QMenu menu(statusSpine_);
        populateContextMenu(menu, row, 1);
        if (!menu.actions().isEmpty()) menu.exec(globalPos);
    });
    pairedResults_->setCenterWidget(statusSpine_);
    statusSpine_->bindModel();

    breadcrumbBar_ = new FolderBreadcrumbBar(this);
    connect(breadcrumbBar_, &FolderBreadcrumbBar::upRequested, this, &FolderComparePage::navigateParentBase);
    connect(breadcrumbBar_, &FolderBreadcrumbBar::levelSelected, this, &FolderComparePage::navigateToBaseLevel);

    streamRefreshTimer_ = new QTimer(this);
    streamRefreshTimer_->setSingleShot(true);
    streamRefreshTimer_->setInterval(100);
    connect(streamRefreshTimer_, &QTimer::timeout, this, &FolderComparePage::flushStreamingRefresh);
    for (QTableView* view : {table_, pairedResults_->rightView()}) {
        if (auto* del = view->itemDelegate()) {
            connect(del, &QAbstractItemDelegate::closeEditor, this, [this]() {
                if (model_) model_->disarmInlineEdit();
            });
        }
    }

    syncPanel_ = new FolderSyncPanel(menus.session.isEmpty(), this);
    QWidget* pathContent = foldercomparewidgets::buildPathBar(lc);
    foldercomparewidgets::LayoutControls advLc = lc;
    ignoreFolderStructureCheck_->setObjectName(QStringLiteral("folderIgnoreStructureCheck"));
    advLc.ignoreFolderStructureCheck = ignoreFolderStructureCheck_;
    QWidget* sessionAdvancedRow = foldercomparewidgets::buildAdvancedPanel(advLc);
    alignOverridesButton_ = advLc.alignOverridesButton;
    advancedFiltersButton_ = advLc.advancedFiltersButton;
    rulesDialog_ = advLc.rulesDialog;
    connect(alignOverridesButton_, &QPushButton::clicked, this, [this]() {
        if (session_->editAlignmentOverrides(busy())) {
            emit inputsChanged();
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
        }
    });
    connect(advancedFiltersButton_, &QPushButton::clicked, this, [this]() { editAdvancedFilters(); });
    foldercomparewidgets::applyToolbarIcons(lc);
    auto* controls = foldercomparewidgets::buildCommandBar(lc);
    foldercomparewidgets::configurePairedTableViews(pairedResults_);

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathContent, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(breadcrumbBar_);
    sessionContentLayout->addWidget(syncPanel_);
    sessionContentLayout->addWidget(pairedResults_);
    sessionContentLayout->addWidget(logView_);

    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    const FolderShellControls sc{
        leftButton_, rightButton_, startButton_, cancelButton_, exportButton_,
        copyToLeftButton_, copyToRightButton_, moveToLeftButton_, moveToRightButton_,
        deleteLeftButton_, deleteRightButton_, renameLeftButton_, renameRightButton_,
        touchButton_, allButton_, differencesButton_, sameButton_, structureButton_,
        expandButton_, collapseButton_, refreshButton_, filtersButton_, advancedButton_,
        syncButton_, pauseOperationsButton_, retryOperationsButton_, resumeOperationsButton_,
        discardRecoveryButton_, filterCombo_
    };

    FolderShellCallbacks scb;
    scb.startCompare = [this]() { startCompare(); };
    scb.cancelCompare = [this]() { cancelCompare(); };
    scb.printPreview = [this]() { printPreview(); };
    scb.promptExportPdf = [this]() { promptExportPdf(); };
    scb.promptExportCascadeHtml = [this]() { promptExportCascadeHtml(); };
    scb.promptExportFolderPatch = [this]() { promptExportFolderPatch(); };
    scb.refreshSelectedSubset = [this]() { refreshSelectedSubset(); };
    scb.toggleIgnoreStructure = [this](bool enabled) { setIgnoreFolderStructure(enabled); };
    scb.saveSnapshot = [this](bool r) { session_->saveSnapshot(r, busy(), [this](bool run) { setRunning(run); }); };
    scb.loadSnapshot = [this](bool r) {
        session_->loadSnapshot(r, busy(), [this](bool side, const QString& p) { setInputPath(side, p); },
                               [this]() { startCompare(); });
    };
    scb.selectNewer = [this](bool r) { selectNewer(r); };
    scb.selectOrphans = [this](bool r) { selectOrphans(r); };
    scb.selectDifferences = [this]() { selectDifferences(); };
    scb.selectAllNewer = [this]() { selectAllNewer(); };
    scb.selectAllOrphans = [this]() { selectAllOrphans(); };
    scb.editAdvancedFilters = [this]() { editAdvancedFilters(); };
    scb.applyFilter = [this](int i) { tree_->applyFilter(i); };
    menuBuilder_->installShellMenus(shell, this, menus, sc, scb, &menuRefs_);
    layout->addWidget(shell, 1);

    FolderTreeWidgets tw;
    tw.pairedResults = pairedResults_;
    tw.table = table_;
    tw.filterCombo = filterCombo_;
    tw.breadcrumbBar = breadcrumbBar_;
    tw.statusSpine = statusSpine_;
    tw.statusLabel = statusLabel_;
    tw.logView = logView_;
    tw.excludeEdit = excludeEdit_;
    tw.syncPanel = syncPanel_;
    for (int i = 0; i < 3; ++i) tw.filterActions[i] = menuRefs_.filterActions[i];
    tree_->attachWidgets(tw);
    connect(tree_, &FolderTreeController::copyButtonsUpdateRequested, this, &FolderComparePage::updateCopyButtons);
    auto* copyTsvSc = new QShortcut(QKeySequence::Copy, pairedResults_);
    copyTsvSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copyTsvSc, &QShortcut::activated, this, [this]() {
        const QVector<int> sel = tree_->selectedIndices();
        if (sel.isEmpty()) return;
        const auto& entries = tree_->entries();
        QStringList lines;
        lines.reserve(sel.size());
        for (int idx : sel) {
            if (idx < 0 || idx >= entries.size()) continue;
            const auto& e = entries.at(idx);
            const QString ls = e.leftPath.isEmpty() ? QString() : formatutils::formatBytes(e.leftSize, formatutils::ByteUnitStyle::Short, -1);
            const QString rs = e.rightPath.isEmpty() ? QString() : formatutils::formatBytes(e.rightSize, formatutils::ByteUnitStyle::Short, -1);
            const QString lt = e.leftPath.isEmpty() ? QString() : formatutils::formatTimestampCached(e.leftModifiedMs);
            const QString rt = e.rightPath.isEmpty() ? QString() : formatutils::formatTimestampCached(e.rightModifiedMs);
            lines.append(QStringLiteral("%1\t%2\t%3\t%4\t%5\t%6")
                             .arg(e.relativePath, foldercompare::statusName(e.status), ls, rs, lt, rt));
        }
        if (!lines.isEmpty() && QApplication::clipboard()) {
            QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
        }
    });

    FolderSessionWidgets sw{
        this, leftEdit_, rightEdit_, includeEdit_, excludeEdit_, exactCheck_, hiddenCheck_,
        emptyDirsCheck_, modifiedTimeCheck_, ignoreDstCheck_, rulesCompareCheck_,
        rulesIgnoreWsCheck_, rulesIgnoreCaseCheck_, rulesIgnoreEolCheck_, rulesIgnoreCommentsCheck_,
        rulesStructuredCheck_, rulesIgnoreRegexEdit_, expandArchivesCheck_,
        compareAttributesCheck_, compareSymlinksCheck_, compareFileVersionsCheck_,
        modifiedTimeToleranceSpin_, quickFilterEdit_, syncPanel_, alignOverridesButton_,
        advancedFiltersButton_, progressBar_, statusLabel_, ignoreFolderStructureCheck_
    };
    session_->attachWidgets(sw);

    FolderActionContext ac;
    ac.hostWidget = this;
    ac.pairedResults = pairedResults_;
    ac.progressBar = progressBar_;
    ac.statusLabel = statusLabel_;
    ac.logView = logView_;
    ac.pauseButton = pauseOperationsButton_;
    ac.retryButton = retryOperationsButton_;
    ac.resumeButton = resumeOperationsButton_;
    ac.discardButton = discardRecoveryButton_;
    ac.tree = tree_;
    ac.isBusy = [this]() { return busy(); };
    ac.setRunning = [this](bool r) { setRunning(r); };
    ac.requestCompare = [this]() { startCompare(); };
    ac.requestRefreshPaths = [this](const QStringList& f, const QStringList& d) { refreshRelativePaths(f, d); };
    ac.invalidateScanCache = [this]() { if (session_ && session_->scanCache()) session_->scanCache()->invalidateAll(); };
    ac.getRoots = [this]() { return QPair<QString, QString>{leftRoot_, rightRoot_}; };
    ac.alignmentOverridesEmpty = [this]() { return session_->alignmentOverrides().isEmpty(); };
    actions_->attachContext(ac);

    for (auto* edit : {leftEdit_, rightEdit_, includeEdit_, excludeEdit_, rulesIgnoreRegexEdit_})
        connect(edit, &QLineEdit::textChanged, this, &FolderComparePage::inputsChanged);
    for (auto* edit : {includeEdit_, excludeEdit_, rulesIgnoreRegexEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!busy() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
        });
    }
    for (auto* box : {exactCheck_, hiddenCheck_, emptyDirsCheck_, modifiedTimeCheck_,
                      ignoreDstCheck_, rulesCompareCheck_, rulesIgnoreWsCheck_,
                      rulesIgnoreCaseCheck_, rulesIgnoreEolCheck_, rulesIgnoreCommentsCheck_,
                      rulesStructuredCheck_, expandArchivesCheck_, compareAttributesCheck_,
                      compareSymlinksCheck_, compareFileVersionsCheck_}) {
        connect(box, &QCheckBox::toggled, this, [this](bool) {
            emit inputsChanged();
            if (!busy() && !tree_->entries().isEmpty()
                && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
                reapplyFiltersFromCache();
            }
        });
    }
    connect(ignoreFolderStructureCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        if (menuRefs_.ignoreStructureAction && menuRefs_.ignoreStructureAction->isChecked() != checked) {
            QSignalBlocker b(menuRefs_.ignoreStructureAction);
            menuRefs_.ignoreStructureAction->setChecked(checked);
        }
        if (checked && structureButton_ && structureButton_->isChecked()) {
            structureButton_->setChecked(false);
        } else if (!checked && structureButton_ && !structureButton_->isChecked()) {
            structureButton_->setChecked(true);
        }
        emit inputsChanged();
        if (!busy() && !tree_->entries().isEmpty()
            && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            reapplyFiltersFromCache();
        }
    });
    connect(rulesCompareCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        const bool enableSub = checked && !busy();
        for (QCheckBox* sub : {rulesIgnoreWsCheck_, rulesIgnoreCaseCheck_, rulesIgnoreEolCheck_,
                               rulesIgnoreCommentsCheck_, rulesStructuredCheck_}) {
            if (sub) sub->setEnabled(enableSub);
        }
        if (rulesIgnoreRegexEdit_) rulesIgnoreRegexEdit_->setEnabled(enableSub);
    });
    connect(syncPanel_, &FolderSyncPanel::settingsChanged, this, &FolderComparePage::inputsChanged);
    connect(syncPanel_, &FolderSyncPanel::overridesChanged, this,
            [this](const QHash<QString, foldersync::SyncAction>& overrides) {
        model_->setSyncOverrides(overrides);
        if (statusSpine_) statusSpine_->update();
    });
    connect(syncPanel_, &FolderSyncPanel::previewAccepted, this, [this](int count) {
        logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                  + text("已接受同步预览：%1 个文件。").arg(count));
    });
    connect(syncPanel_, &FolderSyncPanel::previewCanceled, this, [this]() {
        statusLabel_->setText(text("同步预览已取消，未修改任何文件。"));
        logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                  + text("同步预览已取消。"));
    });
    connect(syncPanel_, &FolderSyncPanel::executeRequested, this,
            [this](const folderoperation::Plan& plan, bool persistSyncState) {
        if (busy() || plan.operations.isEmpty()) return;
        logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                  + text("开始执行同步预览：%1 个文件。").arg(plan.operations.size()));
        actions_->startOperationPlan(plan, QString(), false, true, persistSyncState);
    });
    connect(modifiedTimeToleranceSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        model_->setTimestampToleranceMs(syncToleranceMs());
        if (statusSpine_) statusSpine_->update();
        if (syncPanel_->isVisible()) updateSyncPreview();
        emit inputsChanged();
    });
    connect(filterBar_, &FolderFilterBar::filterTextChanged, this, [this](const QString& pattern) {
        model_->setQuickFilter(pattern);
        pairedResults_->refreshNavigation();
        if (!tree_->entries().isEmpty()) {
            statusLabel_->setText(text("当前显示 %1 / %2 个结果。")
                                      .arg(model_->visibleFileCount()).arg(tree_->entries().size()));
        }
    });
    connect(filterBar_, &FolderFilterBar::excludePresetRequested, this, [this](const QString& preset) {
        if (busy()) return;
        excludeEdit_->setText(preset);
        if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
    });
    connect(filterBar_, &FolderFilterBar::includePresetRequested, this, [this](const QString& preset) {
        if (busy()) return;
        includeEdit_->setText(preset);
        if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
    });
    connect(filterBar_, &FolderFilterBar::clearRulesRequested, this, [this]() {
        if (busy()) return;
        includeEdit_->setText(text("*"));
        excludeEdit_->clear();
        session_->setAdvancedFilter(FolderAdvancedFilterConfig{});
        if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
    });
    connect(filterBar_, &FolderFilterBar::advancedFilterRequested, this, [this]() { editAdvancedFilters(); });
    connect(filterBar_, &FolderFilterBar::selectDifferencesRequested, this, [this]() { selectDifferences(); });
    connect(filterBar_, &FolderFilterBar::selectAllNewerRequested, this, [this]() { selectAllNewer(); });
    connect(filterBar_, &FolderFilterBar::selectAllOrphansRequested, this, [this]() { selectAllOrphans(); });
    connect(touchButton_, &QPushButton::clicked, this, [this]() { actions_->touchSelected(); });
    connect(leftButton_, &QPushButton::clicked, this, [this]() { browseSide(false); });
    connect(rightButton_, &QPushButton::clicked, this, [this]() { browseSide(true); });
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(startButton_, &QPushButton::clicked, menuRefs_.recompareAction, &QAction::trigger);
    connect(cancelButton_, &QPushButton::clicked, menuRefs_.cancelAction, &QAction::trigger);
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            tree_, &FolderTreeController::applyFilter);
    connect(structureButton_, &QPushButton::toggled, this, [this](bool checked) {
        model_->setStructured(checked);
        pairedResults_->refreshNavigation();
    });
    connect(filtersButton_, &QPushButton::clicked, advancedButton_, &QToolButton::click);
    connect(expandButton_, &QPushButton::clicked, this, [this]() {
        model_->expandAll();
        pairedResults_->refreshNavigation();
    });
    connect(collapseButton_, &QPushButton::clicked, this, [this]() {
        model_->collapseAll();
        pairedResults_->refreshNavigation();
    });
    connect(refreshButton_, &QPushButton::clicked, this, &FolderComparePage::startCompare);
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (quickFilterEdit_) {
            quickFilterEdit_->setFocus(Qt::ShortcutFocusReason);
            quickFilterEdit_->selectAll();
        }
    });
    auto* toggleDirSc = new QShortcut(QKeySequence(Qt::Key_Space), pairedResults_);
    toggleDirSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(toggleDirSc, &QShortcut::activated, this, [this]() {
        const QModelIndex cur = table_->currentIndex();
        if (cur.isValid() && model_->toggleDirectory(cur.row())) pairedResults_->refreshNavigation();
    });
    auto* deleteSc = new QShortcut(QKeySequence(Qt::Key_Delete), pairedResults_);
    deleteSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(deleteSc, &QShortcut::activated, this, [this]() {
        if (busy()) return;
        QWidget* focus = QApplication::focusWidget();
        const bool rightFocus = focus && (focus == pairedResults_->rightView()
                                          || pairedResults_->rightView()->isAncestorOf(focus));
        actions_->startSelectedOperations(folderoperation::DeleteFile, rightFocus);
    });
    auto* copyRightSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Right")), this);
    copyRightSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copyRightSc, &QShortcut::activated, this, [this]() { actions_->startCopy(true); });
    auto* copyLeftSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Left")), this);
    copyLeftSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copyLeftSc, &QShortcut::activated, this, [this]() { actions_->startCopy(false); });
    auto* renameF2Sc = new QShortcut(QKeySequence(Qt::Key_F2), pairedResults_);
    renameF2Sc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(renameF2Sc, &QShortcut::activated, this, [this]() {
        if (busy() || !table_->selectionModel()) return;
        QWidget* focus = QApplication::focusWidget();
        const bool rightFocus = focus && (focus == pairedResults_->rightView()
                                          || pairedResults_->rightView()->isAncestorOf(focus));
        if (tree_->selectedIndices().size() > 1) {
            actions_->renameSelected(rightFocus);
            return;
        }
        const QModelIndex cur = rightFocus ? pairedResults_->rightView()->currentIndex() : table_->currentIndex();
        if (cur.isValid()) beginInlineRename(cur.row(), rightFocus);
    });
    auto* upBaseSc = new QShortcut(QKeySequence(QStringLiteral("Alt+Up")), this);
    upBaseSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(upBaseSc, &QShortcut::activated, this, &FolderComparePage::navigateParentBase);

    tree_->installCrossSideDragDrop(
        this,
        [this]() { return busy(); },
        [this](int src, int dst, bool move) { handleCrossSideDrop(src, dst, move); });

    connect(exportButton_, &QPushButton::clicked, this, [this]() {
        session_->exportReport(tree_->entries(), model_, leftRoot_, rightRoot_);
    });
    connect(copyToLeftButton_, &QPushButton::clicked, this, [this]() { actions_->startCopy(false); });
    connect(copyToRightButton_, &QPushButton::clicked, this, [this]() { actions_->startCopy(true); });
    connect(moveToLeftButton_, &QPushButton::clicked, this, [this]() { actions_->startSelectedOperations(folderoperation::MoveFile, true); });
    connect(moveToRightButton_, &QPushButton::clicked, this, [this]() { actions_->startSelectedOperations(folderoperation::MoveFile, false); });
    connect(deleteLeftButton_, &QPushButton::clicked, this, [this]() { actions_->startSelectedOperations(folderoperation::DeleteFile, false); });
    connect(deleteRightButton_, &QPushButton::clicked, this, [this]() { actions_->startSelectedOperations(folderoperation::DeleteFile, true); });
    connect(renameLeftButton_, &QPushButton::clicked, this, [this]() { actions_->renameSelected(false); });
    connect(renameRightButton_, &QPushButton::clicked, this, [this]() { actions_->renameSelected(true); });
    connect(pauseOperationsButton_, &QPushButton::clicked, this, [this]() { actions_->togglePause(); });
    connect(retryOperationsButton_, &QPushButton::clicked, this, [this]() { actions_->retryOperations(); });
    connect(resumeOperationsButton_, &QPushButton::clicked, this, [this]() { actions_->resumeOperations(); });
    connect(discardRecoveryButton_, &QPushButton::clicked, this, [this]() { actions_->discardOperationRecovery(); });
    connect(syncButton_, &QPushButton::clicked, this, &FolderComparePage::syncSuggested);
    connect(contentCompareButton_, &QPushButton::clicked, this, [this](bool checked) {
        if (exactCheck_->isChecked() != checked) exactCheck_->setChecked(checked);
        if (!leftRoot_.isEmpty() && !rightRoot_.isEmpty() && !busy()) reapplyFiltersFromCache();
    });
    connect(exactCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        if (contentCompareButton_ && contentCompareButton_->isChecked() != checked)
            contentCompareButton_->setChecked(checked);
    });
    connect(ignoreDstCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        model_->setIgnoreDstHour(checked);
        if (statusSpine_) statusSpine_->update();
        if (syncPanel_->isVisible()) updateSyncPreview();
    });
    connect(advancedButton_, &QToolButton::toggled, this, [this](bool checked) {
        advancedButton_->setArrowType(Qt::NoArrow);
        workflowux::setDisclosureButton(advancedButton_, checked);
        if (!rulesDialog_) return;
        if (checked) rulesDialog_->openRules();
        else if (rulesDialog_->isVisible()) rulesDialog_->reject();
    });
    if (rulesDialog_) {
        connect(rulesDialog_, &QDialog::finished, this, [this](int) {
            if (advancedButton_ && advancedButton_->isChecked()) {
                advancedButton_->setChecked(false);
            }
        });
    }
    connect(table_->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FolderComparePage::updateCopyButtons);
    connect(pairedResults_, &PairedResultView::rowActivated, this, &FolderComparePage::openSelectedFile);
    pairedResults_->setMenuHook([this](QMenu& menu, int row, int viewSide) { populateContextMenu(menu, row, viewSide); });
    workflowux::configureExport(exportButton_, text("当前筛选后可见的文件夹结果"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView(), statusSpine_});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_, startButton_,
                                cancelButton_, advancedButton_, filterCombo_, exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

FolderComparePage::~FolderComparePage()
{
    if (session_) session_->cancelAndWait();
    if (compareTaskHost_) compareTaskHost_->cancelAndWait();
    if (actions_) actions_->cancelAndWait();
}

void FolderComparePage::browseSide(bool rightSide)
{
    const QString path = workflowux::browseExistingDirectory(
        this, rightSide ? text("选择右侧文件夹 B") : text("选择左侧文件夹 A"),
        inputPath(rightSide), inputPath(!rightSide),
        syncFocusedMode_ ? QStringLiteral("foldersync") : QStringLiteral("folder"));
    if (!path.isEmpty() && !busy()) {
        setInputPath(rightSide, path);
        if (!inputPath(!rightSide).isEmpty()) startCompare();
    }
}

void FolderComparePage::setRunning(bool running)
{
    const bool hasEntries = !tree_->entries().isEmpty();
    const foldercomparewidgets::LayoutControls lc{
        this, leftEdit_, rightEdit_, leftButton_, rightButton_, filterBar_, advancedWidget_,
        includeEdit_, excludeEdit_, exactCheck_, hiddenCheck_, emptyDirsCheck_, modifiedTimeCheck_,
        modifiedTimeToleranceSpin_, ignoreDstCheck_, rulesCompareCheck_, rulesIgnoreWsCheck_,
        rulesIgnoreCaseCheck_, rulesIgnoreEolCheck_, rulesIgnoreCommentsCheck_, rulesStructuredCheck_,
        rulesIgnoreRegexEdit_, expandArchivesCheck_, compareAttributesCheck_,
        compareSymlinksCheck_, compareFileVersionsCheck_, alignOverridesButton_,
        advancedFiltersButton_, startButton_, cancelButton_,
        allButton_, differencesButton_, sameButton_, structureButton_, contentCompareButton_,
        advancedButton_, filtersButton_, expandButton_, collapseButton_, refreshButton_,
        exportButton_, copyToLeftButton_, copyToRightButton_, syncButton_, pairedResults_,
        filterCombo_, logView_, statusLabel_, moveToLeftButton_, moveToRightButton_,
        deleteLeftButton_, deleteRightButton_, renameLeftButton_, renameRightButton_,
        touchButton_, pauseOperationsButton_, retryOperationsButton_, resumeOperationsButton_,
        discardRecoveryButton_
    };
    foldercomparewidgets::applyRunningControls(lc, running, hasEntries, actions_->isRunning());
    if (menuRefs_.refreshSelectedAction) menuRefs_.refreshSelectedAction->setEnabled(!running && hasEntries);
    if (menuRefs_.exportCascadeHtmlAction) menuRefs_.exportCascadeHtmlAction->setEnabled(!running && hasEntries);
    if (menuRefs_.exportFolderPatchAction) menuRefs_.exportFolderPatchAction->setEnabled(!running && hasEntries);
    menuRefs_.recompareAction->setEnabled(!running);
    menuRefs_.cancelAction->setEnabled(running);
    for (QAction* action : menuRefs_.filterActions) {
        if (action) action->setEnabled(!running && hasEntries);
    }
    if (menuRefs_.printPreviewAction) menuRefs_.printPreviewAction->setEnabled(canPrint());
    if (menuRefs_.exportPdfAction) menuRefs_.exportPdfAction->setEnabled(canPrint());
    if (syncPanel_) syncPanel_->setControlsEnabled(!running);
    if (!running) updateCopyButtons();
    emit busyChanged();
}

void FolderComparePage::populateContextMenu(QMenu& menu, int row, int viewSide)
{
    FolderContextMenuCallbacks cb;
    cb.isBusy = [this]() { return busy(); };
    cb.setSubfolderAsBase = [this](const QString& d) { setSubfolderAsBase(d); };
    cb.refreshRelativePaths = [this](const QStringList& f, const QStringList& d) { refreshRelativePaths(f, d); };
    cb.copyRight = [this]() { actions_->startCopy(true); };
    cb.copyLeft = [this]() { actions_->startCopy(false); };
    cb.moveRight = [this]() { actions_->startSelectedOperations(folderoperation::MoveFile, false); };
    cb.moveLeft = [this]() { actions_->startSelectedOperations(folderoperation::MoveFile, true); };
    cb.copyToExternal = [this](bool rightSide) { actions_->startTransferToExternalFolder(false, rightSide); };
    cb.moveToExternal = [this](bool rightSide) { actions_->startTransferToExternalFolder(true, rightSide); };
    cb.deleteLeft = [this]() { actions_->startSelectedOperations(folderoperation::DeleteFile, false); };
    cb.deleteRight = [this]() { actions_->startSelectedOperations(folderoperation::DeleteFile, true); };
    cb.applyQuickExclude = [this](const QString& p) { applyQuickExclude(p); };
    cb.renameSelected = [this](bool r) { actions_->renameSelected(r); };
    cb.beginInlineRename = [this](int r, bool right) { beginInlineRename(r, right); };
    cb.touchSelected = [this]() { actions_->touchSelected(); };
    cb.openSelectedFile = [this](int r) { openSelectedFile(r, 1); };
    cb.openAsText = [this](const QString& l, const QString& r) { emit openAsTextRequested(l, r); };
    cb.resolveVirtualPath = [this](const QString& p, bool* snap, QString* err) {
        return actions_->resolveVirtualPath(p, snap, err);
    };
    menuBuilder_->populateContextMenu(menu, row, viewSide, tree_, pairedResults_,
                                      statusLabel_, leftRoot_, rightRoot_, cb);
}

bool FolderComparePage::busy() const
{
    return (compareTaskHost_ && compareTaskHost_->isRunning())
        || (actions_ && actions_->isRunning())
        || (session_ && session_->isRunning());
}

bool FolderComparePage::canRecompare() const
{
    return menuRefs_.recompareAction && menuRefs_.recompareAction->isEnabled();
}

QString FolderComparePage::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void FolderComparePage::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

QJsonObject FolderComparePage::sessionState() const { return session_->sessionState(); }

bool FolderComparePage::restoreState(const QJsonObject& state, QString* error)
{
    return session_->restoreState(state, busy(), syncFocusedMode_, error);
}

void FolderComparePage::setDropStatus(const QString& message) { statusLabel_->setText(message); }

bool FolderComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("文件夹任务正在运行，请等待任务结束后再替换输入。"));
    return true;
}

std::optional<bool> FolderComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos, {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
}

void FolderComparePage::dropFolders(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2
        || !std::all_of(paths.cbegin(), paths.cend(), [](const QString& p) { return QFileInfo(p).isDir(); })) {
        setDropStatus(text("请拖入一个或两个本地文件夹。"));
        return;
    }
    if (paths.size() == 2) {
        setInputPath(false, paths.first());
        setInputPath(true, paths.last());
    } else {
        setInputPath(side.value_or(!inputPath(false).isEmpty() && inputPath(true).isEmpty()), paths.first());
    }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

void FolderComparePage::recompare()
{
    if (canRecompare()) menuRefs_.recompareAction->trigger();
}

bool FolderComparePage::canPrint() const { return !busy() && !tree_->entries().isEmpty(); }

bool FolderComparePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的文件夹比较结果。");
        return false;
    }
    return session_->exportPdfReport(tree_->entries(), model_, leftRoot_, rightRoot_, path, error);
}

void FolderComparePage::printPreview()
{
    if (!canPrint()) { statusLabel_->setText(text("请先完成文件夹比较再进行打印预览。")); return; }
    session_->printPreview(tree_->entries(), model_, leftRoot_, rightRoot_);
}

void FolderComparePage::promptExportPdf()
{
    if (!canPrint()) { statusLabel_->setText(text("请先完成文件夹比较再导出 PDF。")); return; }
    session_->promptExportPdf(tree_->entries(), model_, leftRoot_, rightRoot_);
}

QVector<foldercompare::AlignmentOverrideRule> FolderComparePage::alignmentOverrides() const
{
    return session_->alignmentOverrides();
}

void FolderComparePage::setAlignmentOverrides(const QVector<foldercompare::AlignmentOverrideRule>& rules)
{
    session_->setAlignmentOverrides(rules);
}

FolderAdvancedFilterConfig FolderComparePage::advancedFilterConfig() const
{
    return session_->advancedFilter();
}

void FolderComparePage::setAdvancedFilterConfig(const FolderAdvancedFilterConfig& config)
{
    session_->setAdvancedFilter(config);
    emit inputsChanged();
}

void FolderComparePage::editAdvancedFilters()
{
    if (session_->editAdvancedFilters(busy())) {
        emit inputsChanged();
        if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            reapplyFiltersFromCache();
        }
    }
}

int FolderComparePage::scanCacheHits() const
{
    return session_ && session_->scanCache()
        ? static_cast<int>(session_->scanCache()->stats().hits) : 0;
}

int FolderComparePage::scanCacheMisses() const
{
    return session_ && session_->scanCache()
        ? static_cast<int>(session_->scanCache()->stats().misses) : 0;
}

WorkflowChildItem FolderComparePage::findChildByRel(const QString& relPath) const
{
    const FileItem i = findByRel(relPath); return {i.relPath, i.leftPath, i.rightPath};
}

WorkflowChildItem FolderComparePage::findChildByPaths(const QString& l, const QString& r) const
{
    const FileItem i = findFile(l, r); return {i.relPath, i.leftPath, i.rightPath};
}

WorkflowChildItem FolderComparePage::stepDiffChild(const QString& cur, int dir) const
{
    const FileItem i = stepDiffFile(cur, dir); return {i.relPath, i.leftPath, i.rightPath};
}

FolderComparePage::FileItem FolderComparePage::findFile(const QString& l, const QString& r) const
{
    return toFileItem(tree_->findFile(l, r));
}

FolderComparePage::FileItem FolderComparePage::findByRel(const QString& rel) const
{
    return toFileItem(tree_->findByRel(rel));
}

FolderComparePage::FileItem FolderComparePage::stepDiffFile(const QString& cur, int dir) const
{
    return toFileItem(tree_->stepDiffFile(cur, dir));
}

bool FolderComparePage::selectRel(const QString& rel) { return tree_->selectRel(rel); }
void FolderComparePage::diffPos(const QString& cur, int* pos, int* total) const { tree_->diffPos(cur, pos, total); }
bool FolderComparePage::copyRel(const QString& rel, bool toRight, QString* error) { return actions_->copyRel(rel, toRight, error); }
int FolderComparePage::selectNewer(bool rightSide) { return tree_->selectNewer(rightSide, syncToleranceMs(), ignoreDstCheck_ && ignoreDstCheck_->isChecked()); }
int FolderComparePage::selectOrphans(bool rightSide) { return tree_->selectOrphans(rightSide); }
int FolderComparePage::selectDifferences() { return tree_->selectDifferences(); }
int FolderComparePage::selectAllNewer() { return tree_->selectAllNewer(syncToleranceMs(), ignoreDstCheck_ && ignoreDstCheck_->isChecked()); }
int FolderComparePage::selectAllOrphans() { return tree_->selectAllOrphans(); }
bool FolderComparePage::beginInlineRename(int row, bool onRight) { return actions_->beginInlineRename(row, onRight); }

bool FolderComparePage::setSubfolderAsBase(const QString& dirRel)
{
    const auto target = tree_->resolveSubfolderBase(dirRel, leftRoot_, rightRoot_, busy());
    if (!target) return false;
    leftEdit_->setText(target->first);
    rightEdit_->setText(target->second);
    startCompare();
    return true;
}

bool FolderComparePage::navigateToBaseLevel(int levelIndex)
{
    const auto target = tree_->resolveBaseLevel(levelIndex, busy());
    if (!target) return false;
    leftEdit_->setText(target->first);
    rightEdit_->setText(target->second);
    startCompare();
    return true;
}

bool FolderComparePage::navigateParentBase()
{
    const auto target = tree_->resolveParentBase(leftRoot_, rightRoot_, busy());
    if (!target) return false;
    leftEdit_->setText(target->first);
    rightEdit_->setText(target->second);
    startCompare();
    return true;
}

bool FolderComparePage::applyQuickExclude(const QString& pattern)
{
    return tree_->applyQuickExclude(
        pattern, busy(),
        [this]() { return session_->buildCurrentCompareOptions(); },
        [this]() { updateSyncPreview(); });
}

bool FolderComparePage::handleCrossSideDrop(int sourceSide, int targetSide, bool moveAction)
{
    if (busy() || sourceSide == targetSide || (sourceSide != 1 && sourceSide != 2)
        || (targetSide != 1 && targetSide != 2)) {
        return false;
    }
    const bool toRight = (sourceSide == 1 && targetSide == 2);
    if (moveAction) actions_->startSelectedOperations(folderoperation::MoveFile, !toRight);
    else actions_->startCopy(toRight);
    return true;
}

void FolderComparePage::openSelectedFile(int row, int)
{
    const QModelIndex index = model_->index(row, 0);
    const int entryIndex = index.isValid() ? index.data(Qt::UserRole).toInt() : -1;
    if (entryIndex < 0) {
        if (model_->toggleDirectory(row)) pairedResults_->refreshNavigation();
        return;
    }
    if (entryIndex >= tree_->entries().size()) return;
    const foldercompare::FolderEntry& entry = tree_->entries().at(entryIndex);
    if (entry.isDirectory || (entry.leftPath.isEmpty() && entry.rightPath.isEmpty())) return;
    bool leftSnap = false, rightSnap = false;
    QString err;
    const QString resolvedLeft = actions_->resolveVirtualPath(entry.leftPath, &leftSnap, &err);
    if (!err.isEmpty()) {
        statusLabel_->setText(text("无法提取左侧归档条目：") + err);
        QMessageBox::warning(this, text("无法打开归档文件"), err);
        return;
    }
    const QString resolvedRight = actions_->resolveVirtualPath(entry.rightPath, &rightSnap, &err);
    if (!err.isEmpty()) {
        statusLabel_->setText(text("无法提取右侧归档条目：") + err);
        QMessageBox::warning(this, text("无法打开归档文件"), err);
        return;
    }
    if (resolvedLeft.isEmpty() && resolvedRight.isEmpty()) {
        statusLabel_->setText((leftSnap || rightSnap)
            ? text("目录快照仅保存元数据与 CRC32 校验和，无法直接查看文件内容。")
            : text("当前条目无可打开的本地文件内容。"));
        return;
    }
    emit openFilesRequested(resolvedLeft, resolvedRight);
}

void FolderComparePage::refreshSelectedSubset()
{
    if (busy() || !table_ || !table_->selectionModel()) return;
    QStringList fileRels, dirRels;
    const auto& entries = tree_->entries();
    const QModelIndexList rows = table_->selectionModel()->selectedRows();
    for (const QModelIndex& idx : rows) {
        const int entryIndex = idx.data(Qt::UserRole).toInt();
        if (entryIndex >= 0 && entryIndex < entries.size()) {
            const foldercompare::FolderEntry& entry = entries.at(entryIndex);
            if (entry.isDirectory) dirRels.append(entry.relativePath);
            else {
                fileRels.append(entry.relativePath);
                if (!entry.rightRelativePath.isEmpty()) fileRels.append(entry.rightRelativePath);
            }
            continue;
        }
        const QString dirRel = idx.data(Qt::UserRole + 2).toString();
        if (!dirRel.isEmpty()) dirRels.append(dirRel);
    }
    if (fileRels.isEmpty() && dirRels.isEmpty()) {
        statusLabel_->setText(text("请先在结果列表中选择要局部刷新的文件或子目录。"));
        return;
    }
    refreshRelativePaths(fileRels, dirRels);
}

bool FolderComparePage::refreshRelativePaths(const QStringList& fileRels, const QStringList& dirRels)
{
    if (busy()) return false;
    if (leftRoot_.isEmpty() || rightRoot_.isEmpty()) {
        statusLabel_->setText(text("请先完成文件夹比较，再执行局部刷新。"));
        return false;
    }
    foldercompare::IncrementalRefreshRequest req;
    req.relativeFilePaths = fileRels;
    req.relativeDirPrefixes = dirRels;
    session_->invalidateScanCache();
    const QString left = leftRoot_, right = rightRoot_;
    const QVector<foldercompare::FolderEntry> existing = tree_->entries();
    const foldercompare::FolderCompareOptions options = session_->buildCurrentCompareOptions(true);
    if (options.ignoreFolderStructure) {
        startCompare();
        return true;
    }
    model_->setTimestampToleranceMs(syncToleranceMs());
    model_->setIgnoreDstHour(options.ignoreDstHour);
    progressBar_->setRange(0, 0);
    statusLabel_->setText(text("正在局部刷新选中项..."));
    auto resultBox = std::make_shared<foldercompare::IncrementalRefreshResult>();
    QPointer<FolderComparePage> self(this);
    compareTaskHost_->start(
        [left, right, existing, req, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *resultBox = foldercompare::refreshFolderSubset(
                left, right, existing, req, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("局部刷新失败。") : resultBox->error;
            return out;
        },
        [self, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->progressBar_->setRange(0, 1000);
            self->progressBar_->setValue(1000);
            if (out.canceled || resultBox->canceled) {
                self->statusLabel_->setText(text("局部刷新已取消。"));
            } else if (!out.ok || !resultBox->ok) {
                self->statusLabel_->setText(out.error);
            } else {
                self->model_->replaceEntries(resultBox->mergedEntries);
                self->tree_->refreshTable();
                if (self->syncPanel_->isVisible()) self->updateSyncPreview();
                self->statusLabel_->setText(
                    text("局部刷新完成：更新 %1 项，新增 %2 项，移除 %3 项（当前共 %4 项）。")
                        .arg(resultBox->refreshedItems).arg(resultBox->addedItems)
                        .arg(resultBox->removedItems).arg(self->tree_->entries().size()));
                self->logView_->appendPlainText(
                    QDateTime::currentDateTime().toString(text("HH:mm:ss ")) + self->statusLabel_->text());
            }
            self->setRunning(false);
            self->actions_->updateRecoveryButtons();
        });
    setRunning(true);
    return true;
}

bool FolderComparePage::exportCascadeHtmlReportTo(const QString& path, QString* error) const
{
    return session_->exportCascadeHtmlReportTo(tree_->entries(), model_, leftRoot_, rightRoot_, path, error);
}

bool FolderComparePage::exportFolderPatchTo(const QString& path, QString* error) const
{
    return session_->exportFolderPatchTo(tree_->entries(), model_, leftRoot_, rightRoot_, path, error);
}

void FolderComparePage::promptExportCascadeHtml()
{
    session_->promptExportCascadeHtml(tree_->entries(), model_, leftRoot_, rightRoot_, busy(),
                                      [this](bool r) { setRunning(r); });
}

void FolderComparePage::promptExportFolderPatch()
{
    session_->promptExportFolderPatch(tree_->entries(), model_, leftRoot_, rightRoot_, busy(),
                                      [this](bool r) { setRunning(r); });
}

void FolderComparePage::setIgnoreFolderStructure(bool enabled)
{
    if (ignoreFolderStructureCheck_ && ignoreFolderStructureCheck_->isChecked() != enabled) {
        ignoreFolderStructureCheck_->setChecked(enabled);
    }
}

bool FolderComparePage::ignoreFolderStructure() const
{
    return ignoreFolderStructureCheck_ && ignoreFolderStructureCheck_->isChecked();
}

bool FolderComparePage::transferSelectedToExternalFolder(const QString& destFolder,
                                                         bool moveAction,
                                                         bool rightSide,
                                                         bool keepStructure)
{
    return actions_ && actions_->transferSelectedToExternalFolder(
        destFolder, moveAction, rightSide, keepStructure, false, nullptr);
}

