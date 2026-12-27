#include "foldercomparepage.h"
#include "foldercomparepage_ui.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "folderactionexecutor.h"
#include "folderfilterbar.h"
#include "folderincremental.h"
#include "folderquickpreviewpane.h"
#include "folderresultmodel.h"
#include "foldersessioncodec.h"
#include "foldersyncpanel.h"
#include "foldertreecontroller.h"
#include "folderwidgets.h"
#include "formatutils.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "sessionrulesdialog.h"
#include "settingsstore.h"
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
#include <QSplitter>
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
      ui_(std::make_unique<FolderComparePageUi>()),
      compareTaskHost_(new comparetask::AsyncTaskHost(this))
{
    ui_->leftEdit = new QLineEdit(this);
    ui_->rightEdit = new QLineEdit(this);
    ui_->includeEdit = new QLineEdit(text("*"), this);
    ui_->excludeEdit = new QLineEdit(this);
    ui_->leftButton = new QPushButton(text("浏览..."), this);
    ui_->rightButton = new QPushButton(text("浏览..."), this);
    ui_->exactCheck = new ToggleSwitch(text("精确比较文件内容"), this);
    ui_->hiddenCheck = new ToggleSwitch(text("包含隐藏文件"), this);
    ui_->emptyDirsCheck = new ToggleSwitch(text("比较空目录"), this);
    ui_->ignoreFolderStructureCheck = new ToggleSwitch(text("忽略文件夹结构（按文件名扁平对比）"), this);
    ui_->modifiedTimeCheck = new ToggleSwitch(text("比较修改时间"), this);
    ui_->ignoreDstCheck = new ToggleSwitch(text("忽略夏令时 1 小时时差"), this);
    ui_->rulesCompareCheck = new ToggleSwitch(text("按文本规则比较内容"), this);
    ui_->rulesIgnoreWsCheck = new ToggleSwitch(text("忽略空白"), this);
    ui_->rulesIgnoreCaseCheck = new ToggleSwitch(text("忽略大小写"), this);
    ui_->rulesIgnoreEolCheck = new ToggleSwitch(text("忽略行尾"), this);
    ui_->rulesIgnoreCommentsCheck = new ToggleSwitch(text("忽略注释"), this);
    ui_->rulesStructuredCheck = new ToggleSwitch(text("结构化归一化（JSON/YAML/XML/TOML/INI）"), this);
    ui_->rulesIgnoreRegexEdit = new QLineEdit(this);
    ui_->expandArchivesCheck = new ToggleSwitch(text("原地展开归档（.zip / .tar / .7z / .rar）"), this);
    ui_->compareAttributesCheck = new ToggleSwitch(text("比较 NTFS 属性 (R/H/S/A)"), this);
    ui_->compareSymlinksCheck = new ToggleSwitch(text("比对符号链接与联接目标"), this);
    ui_->compareFileVersionsCheck = new ToggleSwitch(text("比较 PE 文件版本 (.exe/.dll)"), this);
    ui_->modifiedTimeToleranceSpin = new QSpinBox(this);
    ui_->filterBar = new FolderFilterBar(this);
    ui_->quickFilterEdit = ui_->filterBar->lineEdit();
    ui_->startButton = new QPushButton(text("重新比较"), this);
    ui_->cancelButton = new QPushButton(text("取消"), this);
    ui_->filterCombo = new QComboBox(this);
    ui_->exportButton = new QPushButton(text("导出"), this);
    ui_->copyToLeftButton = new QPushButton(text("复制到左侧"), this);
    ui_->copyToRightButton = new QPushButton(text("复制到右侧"), this);
    ui_->moveToLeftButton = new QPushButton(text("移动到左侧"), this);
    ui_->moveToRightButton = new QPushButton(text("移动到右侧"), this);
    ui_->deleteLeftButton = new QPushButton(text("删除左侧"), this);
    ui_->deleteRightButton = new QPushButton(text("删除右侧"), this);
    ui_->renameLeftButton = new QPushButton(text("重命名左侧"), this);
    ui_->renameRightButton = new QPushButton(text("重命名右侧"), this);
    ui_->touchButton = new QPushButton(text("修改时间..."), this);
    ui_->pauseOperationsButton = new QPushButton(text("暂停操作"), this);
    ui_->retryOperationsButton = new QPushButton(text("重试失败项"), this);
    ui_->resumeOperationsButton = new QPushButton(text("恢复未完成任务"), this);
    ui_->discardRecoveryButton = new QPushButton(text("放弃恢复"), this);
    ui_->syncButton = new QPushButton(text("文件夹同步"), this);
    ui_->allButton = new QPushButton(text("全部"), this);
    ui_->differencesButton = new QPushButton(text("差异"), this);
    ui_->sameButton = new QPushButton(text("相同"), this);
    ui_->structureButton = new QPushButton(text("结构"), this);
    ui_->contentCompareButton = new QPushButton(text("内容比对"), this);
    ui_->previewToggleButton = new QPushButton(text("快速预览"), this);
    ui_->filtersButton = new QPushButton(text("过滤"), this);
    ui_->expandButton = new QPushButton(text("展开"), this);
    ui_->collapseButton = new QPushButton(text("折叠"), this);
    ui_->refreshButton = new QPushButton(text("刷新"), this);
    ui_->logView = new QPlainTextEdit(this);
    ui_->advancedButton = new QToolButton(this);
    ui_->advancedWidget = new QWidget(this);
    ui_->pairedResults = new PairedResultView(this);

    auto* sessionStatusBar = new workflowux::ShellStatus(text("请选择左右两个文件夹。"), this, false);
    ui_->progressBar = sessionStatusBar->progressBar();
    ui_->statusLabel = sessionStatusBar->messageLabel();
    qRegisterMetaType<QVector<foldercompare::FolderEntry>>("QVector<foldercompare::FolderEntry>");
    setWindowTitle(text("递归文件夹比较"));
    resize(1080, 700);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    const auto lc = foldercomparewidgets::LayoutControls{
        this, ui_->leftEdit, ui_->rightEdit, ui_->leftButton, ui_->rightButton, ui_->filterBar, ui_->advancedWidget,
        ui_->includeEdit, ui_->excludeEdit, ui_->exactCheck, ui_->hiddenCheck, ui_->emptyDirsCheck, ui_->modifiedTimeCheck,
        ui_->modifiedTimeToleranceSpin, ui_->ignoreDstCheck, ui_->rulesCompareCheck, ui_->rulesIgnoreWsCheck,
        ui_->rulesIgnoreCaseCheck, ui_->rulesIgnoreEolCheck, ui_->rulesIgnoreCommentsCheck, ui_->rulesStructuredCheck,
        ui_->rulesIgnoreRegexEdit, ui_->expandArchivesCheck, ui_->compareAttributesCheck,
        ui_->compareSymlinksCheck, ui_->compareFileVersionsCheck, nullptr, nullptr, ui_->startButton, ui_->cancelButton,
        ui_->allButton, ui_->differencesButton, ui_->sameButton, ui_->structureButton, ui_->contentCompareButton,
        ui_->previewToggleButton, ui_->advancedButton, ui_->filtersButton, ui_->expandButton, ui_->collapseButton, ui_->refreshButton,
        ui_->exportButton, ui_->copyToLeftButton, ui_->copyToRightButton, ui_->syncButton, ui_->pairedResults,
        ui_->filterCombo, ui_->logView, ui_->statusLabel, ui_->moveToLeftButton, ui_->moveToRightButton,
        ui_->deleteLeftButton, ui_->deleteRightButton, ui_->renameLeftButton, ui_->renameRightButton,
        ui_->touchButton, ui_->pauseOperationsButton, ui_->retryOperationsButton, ui_->resumeOperationsButton,
        ui_->discardRecoveryButton
    };
    foldercomparewidgets::configureControlDefaults(lc);
    ui_->table = ui_->pairedResults->leftView();
    ui_->progressBar->setRange(0, 1000);
    ui_->progressBar->setValue(0);

    ui_->logToggleButton = new QToolButton(this);
    ui_->logToggleButton->setObjectName(QStringLiteral("folderLogToggle"));
    ui_->logToggleButton->setCheckable(true);
    ui_->logToggleButton->setAutoRaise(true);
    ui_->logToggleButton->setProperty("statusBarControl", true);
    ui_->logToggleButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    ui_->logToggleButton->setIconSize(QSize(11, 11));
    ui_->logToggleButton->setIcon(apptheme::icon(apptheme::IconId::ChevronRight));
    ui_->logToggleButton->setText(text("日志 (0)"));
    ui_->logToggleButton->setToolTip(text("展开或收起底部操作日志抽屉"));
    sessionStatusBar->addIndicator(ui_->logToggleButton);
    const auto updateLogToggle = [this]() {
        const int count = ui_->logView->document()->isEmpty() ? 0 : ui_->logView->document()->blockCount();
        const bool open = ui_->logView->isVisible();
        ui_->logToggleButton->setChecked(open);
        ui_->logToggleButton->setIcon(apptheme::icon(open ? apptheme::IconId::ChevronDown : apptheme::IconId::ChevronRight));
        ui_->logToggleButton->setText(text("日志 (%1)").arg(count));
    };
    connect(ui_->logToggleButton, &QToolButton::toggled, this, [this, updateLogToggle](bool checked) {
        ui_->logView->setVisible(checked);
        updateLogToggle();
    });
    connect(ui_->logView, &QPlainTextEdit::textChanged, this, updateLogToggle);

    ui_->model = tree_->model();
    QPointer<FolderComparePage> self(this);
    ui_->model->setInlineRenameHandler([self](int entryIndex, bool onRight, const QString& newName) {
        if (!self) return;
        QMetaObject::invokeMethod(
            self,
            [self, entryIndex, onRight, newName]() {
                if (self) self->actions_->commitInlineRename(entryIndex, onRight, newName);
            },
            Qt::QueuedConnection);
    });
    ui_->pairedResults->setModel(ui_->model);
    ui_->pairedResults->setVisibleColumns({0, 1, 2, 4}, {1, 3, 5});

    ui_->statusSpine = new FolderStatusSpine(ui_->pairedResults, this);
    ui_->statusSpine->setContextMenuCallback([this](int row, const QPoint& globalPos) {
        QMenu menu(ui_->statusSpine);
        populateContextMenu(menu, row, 1);
        if (!menu.actions().isEmpty()) menu.exec(globalPos);
    });
    ui_->pairedResults->setCenterWidget(ui_->statusSpine);
    ui_->statusSpine->bindModel();

    ui_->breadcrumbBar = new FolderBreadcrumbBar(this);
    connect(ui_->breadcrumbBar, &FolderBreadcrumbBar::upRequested, this, &FolderComparePage::navigateParentBase);
    connect(ui_->breadcrumbBar, &FolderBreadcrumbBar::levelSelected, this, &FolderComparePage::navigateToBaseLevel);

    streamRefreshTimer_ = new QTimer(this);
    streamRefreshTimer_->setSingleShot(true);
    streamRefreshTimer_->setInterval(33);
    connect(streamRefreshTimer_, &QTimer::timeout, this, &FolderComparePage::flushStreamingRefresh);
    for (QTableView* view : {ui_->table, ui_->pairedResults->rightView()}) {
        if (auto* del = view->itemDelegate()) {
            connect(del, &QAbstractItemDelegate::closeEditor, this, [this]() {
                if (ui_->model) ui_->model->disarmInlineEdit();
            });
        }
    }

    ui_->syncPanel = new FolderSyncPanel(menus.session.isEmpty(), this);
    QWidget* pathContent = foldercomparewidgets::buildPathBar(lc);
    foldercomparewidgets::LayoutControls advLc = lc;
    ui_->ignoreFolderStructureCheck->setObjectName(QStringLiteral("folderIgnoreStructureCheck"));
    advLc.ignoreFolderStructureCheck = ui_->ignoreFolderStructureCheck;
    QWidget* sessionAdvancedRow = foldercomparewidgets::buildAdvancedPanel(advLc);
    ui_->alignOverridesButton = advLc.alignOverridesButton;
    ui_->advancedFiltersButton = advLc.advancedFiltersButton;
    ui_->rulesDialog = advLc.rulesDialog;
    connect(ui_->alignOverridesButton, &QPushButton::clicked, this, [this]() {
        if (session_->editAlignmentOverrides(busy())) {
            emit inputsChanged();
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
        }
    });
    connect(ui_->advancedFiltersButton, &QPushButton::clicked, this, [this]() { editAdvancedFilters(); });
    foldercomparewidgets::applyToolbarIcons(lc);
    auto* controls = foldercomparewidgets::buildCommandBar(lc);
    foldercomparewidgets::configurePairedTableViews(ui_->pairedResults);

    ui_->previewPane = new FolderQuickPreviewPane(this);
    ui_->mainSplitter = new QSplitter(Qt::Vertical, this);
    ui_->mainSplitter->setObjectName(QStringLiteral("folderMainSplitter"));
    ui_->mainSplitter->setChildrenCollapsible(false);
    ui_->mainSplitter->addWidget(ui_->pairedResults);
    ui_->mainSplitter->addWidget(ui_->previewPane);
    ui_->mainSplitter->setStretchFactor(0, 3);
    ui_->mainSplitter->setStretchFactor(1, 1);

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathContent, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(ui_->breadcrumbBar);
    sessionContentLayout->addWidget(ui_->syncPanel);
    sessionContentLayout->addWidget(ui_->mainSplitter, 1);
    sessionContentLayout->addWidget(ui_->logView);

    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    const FolderShellControls sc{
        ui_->leftButton, ui_->rightButton, ui_->startButton, ui_->cancelButton, ui_->exportButton,
        ui_->copyToLeftButton, ui_->copyToRightButton, ui_->moveToLeftButton, ui_->moveToRightButton,
        ui_->deleteLeftButton, ui_->deleteRightButton, ui_->renameLeftButton, ui_->renameRightButton,
        ui_->touchButton, ui_->allButton, ui_->differencesButton, ui_->sameButton, ui_->structureButton,
        ui_->expandButton, ui_->collapseButton, ui_->refreshButton, ui_->filtersButton, ui_->advancedButton,
        ui_->syncButton, ui_->pauseOperationsButton, ui_->retryOperationsButton, ui_->resumeOperationsButton,
        ui_->discardRecoveryButton, ui_->filterCombo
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
    tw.pairedResults = ui_->pairedResults;
    tw.table = ui_->table;
    tw.filterCombo = ui_->filterCombo;
    tw.breadcrumbBar = ui_->breadcrumbBar;
    tw.statusSpine = ui_->statusSpine;
    tw.statusLabel = ui_->statusLabel;
    tw.logView = ui_->logView;
    tw.excludeEdit = ui_->excludeEdit;
    tw.syncPanel = ui_->syncPanel;
    for (int i = 0; i < 3; ++i) tw.filterActions[i] = menuRefs_.filterActions[i];
    tree_->attachWidgets(tw);
    connect(tree_, &FolderTreeController::copyButtonsUpdateRequested, this, &FolderComparePage::updateCopyButtons);
    auto* copyTsvSc = new QShortcut(QKeySequence::Copy, ui_->pairedResults);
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
        this, ui_->leftEdit, ui_->rightEdit, ui_->includeEdit, ui_->excludeEdit, ui_->exactCheck, ui_->hiddenCheck,
        ui_->emptyDirsCheck, ui_->modifiedTimeCheck, ui_->ignoreDstCheck, ui_->rulesCompareCheck,
        ui_->rulesIgnoreWsCheck, ui_->rulesIgnoreCaseCheck, ui_->rulesIgnoreEolCheck, ui_->rulesIgnoreCommentsCheck,
        ui_->rulesStructuredCheck, ui_->rulesIgnoreRegexEdit, ui_->expandArchivesCheck,
        ui_->compareAttributesCheck, ui_->compareSymlinksCheck, ui_->compareFileVersionsCheck,
        ui_->modifiedTimeToleranceSpin, ui_->quickFilterEdit, ui_->syncPanel, ui_->alignOverridesButton,
        ui_->advancedFiltersButton, ui_->progressBar, ui_->statusLabel, ui_->ignoreFolderStructureCheck
    };
    session_->attachWidgets(sw);

    FolderActionContext ac;
    ac.hostWidget = this;
    ac.pairedResults = ui_->pairedResults;
    ac.progressBar = ui_->progressBar;
    ac.statusLabel = ui_->statusLabel;
    ac.logView = ui_->logView;
    ac.pauseButton = ui_->pauseOperationsButton;
    ac.retryButton = ui_->retryOperationsButton;
    ac.resumeButton = ui_->resumeOperationsButton;
    ac.discardButton = ui_->discardRecoveryButton;
    ac.tree = tree_;
    ac.isBusy = [this]() { return busy(); };
    ac.setRunning = [this](bool r) { setRunning(r); };
    ac.requestCompare = [this]() { startCompare(); };
    ac.requestRefreshPaths = [this](const QStringList& f, const QStringList& d) { refreshRelativePaths(f, d); };
    ac.invalidateScanCache = [this]() { if (session_ && session_->scanCache()) session_->scanCache()->invalidateAll(); };
    ac.getRoots = [this]() { return QPair<QString, QString>{leftRoot_, rightRoot_}; };
    ac.alignmentOverridesEmpty = [this]() { return session_->alignmentOverrides().isEmpty(); };
    actions_->attachContext(ac);

    for (auto* edit : {ui_->leftEdit, ui_->rightEdit, ui_->includeEdit, ui_->excludeEdit, ui_->rulesIgnoreRegexEdit})
        connect(edit, &QLineEdit::textChanged, this, &FolderComparePage::inputsChanged);
    for (auto* edit : {ui_->includeEdit, ui_->excludeEdit, ui_->rulesIgnoreRegexEdit}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!busy() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
        });
    }
    for (auto* box : {ui_->exactCheck, ui_->hiddenCheck, ui_->emptyDirsCheck, ui_->modifiedTimeCheck,
                      ui_->ignoreDstCheck, ui_->rulesCompareCheck, ui_->rulesIgnoreWsCheck,
                      ui_->rulesIgnoreCaseCheck, ui_->rulesIgnoreEolCheck, ui_->rulesIgnoreCommentsCheck,
                      ui_->rulesStructuredCheck, ui_->expandArchivesCheck, ui_->compareAttributesCheck,
                      ui_->compareSymlinksCheck, ui_->compareFileVersionsCheck}) {
        connect(box, &QCheckBox::toggled, this, [this](bool) {
            emit inputsChanged();
            if (!busy() && !tree_->entries().isEmpty()
                && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
                reapplyFiltersFromCache();
            }
        });
    }
    connect(ui_->ignoreFolderStructureCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (menuRefs_.ignoreStructureAction && menuRefs_.ignoreStructureAction->isChecked() != checked) {
            QSignalBlocker b(menuRefs_.ignoreStructureAction);
            menuRefs_.ignoreStructureAction->setChecked(checked);
        }
        if (checked && ui_->structureButton && ui_->structureButton->isChecked()) {
            ui_->structureButton->setChecked(false);
        } else if (!checked && ui_->structureButton && !ui_->structureButton->isChecked()) {
            ui_->structureButton->setChecked(true);
        }
        emit inputsChanged();
        if (!busy() && !tree_->entries().isEmpty()
            && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            reapplyFiltersFromCache();
        }
    });
    connect(ui_->rulesCompareCheck, &QCheckBox::toggled, this, [this](bool checked) {
        const bool enableSub = checked && !busy();
        for (QCheckBox* sub : {ui_->rulesIgnoreWsCheck, ui_->rulesIgnoreCaseCheck, ui_->rulesIgnoreEolCheck,
                               ui_->rulesIgnoreCommentsCheck, ui_->rulesStructuredCheck}) {
            if (sub) sub->setEnabled(enableSub);
        }
        if (ui_->rulesIgnoreRegexEdit) ui_->rulesIgnoreRegexEdit->setEnabled(enableSub);
    });
    connect(ui_->syncPanel, &FolderSyncPanel::settingsChanged, this, &FolderComparePage::inputsChanged);
    connect(ui_->syncPanel, &FolderSyncPanel::overridesChanged, this,
            [this](const QHash<QString, foldersync::SyncAction>& overrides) {
        ui_->model->setSyncOverrides(overrides);
        if (ui_->statusSpine) ui_->statusSpine->update();
    });
    connect(ui_->syncPanel, &FolderSyncPanel::previewAccepted, this, [this](int count) {
        ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                      + text("已接受同步预览：%1 个文件。").arg(count));
    });
    connect(ui_->syncPanel, &FolderSyncPanel::previewCanceled, this, [this]() {
        ui_->statusLabel->setText(text("同步预览已取消，未修改任何文件。"));
        ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                      + text("同步预览已取消。"));
    });
    connect(ui_->syncPanel, &FolderSyncPanel::executeRequested, this,
            [this](const folderoperation::Plan& plan, bool persistSyncState) {
        if (busy() || plan.operations.isEmpty()) return;
        ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                                      + text("开始执行同步预览：%1 个文件。").arg(plan.operations.size()));
        actions_->startOperationPlan(plan, QString(), false, true, persistSyncState);
    });
    connect(ui_->modifiedTimeToleranceSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        ui_->model->setTimestampToleranceMs(syncToleranceMs());
        if (ui_->statusSpine) ui_->statusSpine->update();
        if (ui_->syncPanel->isVisible()) updateSyncPreview();
        emit inputsChanged();
    });
    connect(ui_->filterBar, &FolderFilterBar::filterTextChanged, this, [this](const QString& pattern) {
        ui_->model->setQuickFilter(pattern);
        ui_->pairedResults->refreshNavigation();
        if (!tree_->entries().isEmpty()) {
            ui_->statusLabel->setText(text("当前显示 %1 / %2 个结果。")
                                          .arg(ui_->model->visibleFileCount()).arg(tree_->entries().size()));
        }
    });
    connect(ui_->filterBar, &FolderFilterBar::excludePresetRequested, this, [this](const QString& preset) {
        if (busy()) return;
        ui_->excludeEdit->setText(preset);
        if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
    });
    connect(ui_->filterBar, &FolderFilterBar::includePresetRequested, this, [this](const QString& preset) {
        if (busy()) return;
        ui_->includeEdit->setText(preset);
        if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
    });
    connect(ui_->filterBar, &FolderFilterBar::clearRulesRequested, this, [this]() {
        if (busy()) return;
        ui_->includeEdit->setText(text("*"));
        ui_->excludeEdit->clear();
        session_->setAdvancedFilter(FolderAdvancedFilterConfig{});
        if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
    });
    connect(ui_->filterBar, &FolderFilterBar::advancedFilterRequested, this, [this]() { editAdvancedFilters(); });
    connect(ui_->filterBar, &FolderFilterBar::selectDifferencesRequested, this, [this]() { selectDifferences(); });
    connect(ui_->filterBar, &FolderFilterBar::selectAllNewerRequested, this, [this]() { selectAllNewer(); });
    connect(ui_->filterBar, &FolderFilterBar::selectAllOrphansRequested, this, [this]() { selectAllOrphans(); });
    connect(ui_->touchButton, &QPushButton::clicked, this, [this]() { actions_->touchSelected(); });
    connect(ui_->leftButton, &QPushButton::clicked, this, [this]() { browseSide(false); });
    connect(ui_->rightButton, &QPushButton::clicked, this, [this]() { browseSide(true); });
    for (QLineEdit* edit : {ui_->leftEdit, ui_->rightEdit}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(ui_->startButton, &QPushButton::clicked, menuRefs_.recompareAction, &QAction::trigger);
    connect(ui_->cancelButton, &QPushButton::clicked, menuRefs_.cancelAction, &QAction::trigger);
    connect(ui_->filterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            tree_, &FolderTreeController::applyFilter);
    connect(ui_->structureButton, &QPushButton::toggled, this, [this](bool checked) {
        ui_->model->setStructured(checked);
        ui_->pairedResults->refreshNavigation();
    });
    connect(ui_->filtersButton, &QPushButton::clicked, ui_->advancedButton, &QToolButton::click);
    connect(ui_->expandButton, &QPushButton::clicked, this, [this]() {
        ui_->model->expandAll();
        ui_->pairedResults->refreshNavigation();
    });
    connect(ui_->collapseButton, &QPushButton::clicked, this, [this]() {
        ui_->model->collapseAll();
        ui_->pairedResults->refreshNavigation();
    });
    connect(ui_->refreshButton, &QPushButton::clicked, this, &FolderComparePage::startCompare);
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (ui_->quickFilterEdit) {
            ui_->quickFilterEdit->setFocus(Qt::ShortcutFocusReason);
            ui_->quickFilterEdit->selectAll();
        }
    });
    auto* toggleDirSc = new QShortcut(QKeySequence(Qt::Key_Space), ui_->pairedResults);
    toggleDirSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(toggleDirSc, &QShortcut::activated, this, [this]() {
        const QModelIndex cur = ui_->table->currentIndex();
        if (cur.isValid() && ui_->model->toggleDirectory(cur.row())) ui_->pairedResults->refreshNavigation();
    });
    auto* deleteSc = new QShortcut(QKeySequence(Qt::Key_Delete), ui_->pairedResults);
    deleteSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(deleteSc, &QShortcut::activated, this, [this]() {
        if (busy()) return;
        QWidget* focus = QApplication::focusWidget();
        const bool rightFocus = focus && (focus == ui_->pairedResults->rightView()
                                          || ui_->pairedResults->rightView()->isAncestorOf(focus));
        actions_->startSelectedOperations(folderoperation::DeleteFile, rightFocus);
    });
    auto* copyRightSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Right")), this);
    copyRightSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copyRightSc, &QShortcut::activated, this, [this]() { actions_->startCopy(true); });
    auto* copyLeftSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Left")), this);
    copyLeftSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copyLeftSc, &QShortcut::activated, this, [this]() { actions_->startCopy(false); });
    auto* renameF2Sc = new QShortcut(QKeySequence(Qt::Key_F2), ui_->pairedResults);
    renameF2Sc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(renameF2Sc, &QShortcut::activated, this, [this]() {
        if (busy() || !ui_->table->selectionModel()) return;
        QWidget* focus = QApplication::focusWidget();
        const bool rightFocus = focus && (focus == ui_->pairedResults->rightView()
                                          || ui_->pairedResults->rightView()->isAncestorOf(focus));
        if (tree_->selectedIndices().size() > 1) {
            actions_->renameSelected(rightFocus);
            return;
        }
        const QModelIndex cur = rightFocus ? ui_->pairedResults->rightView()->currentIndex() : ui_->table->currentIndex();
        if (cur.isValid()) beginInlineRename(cur.row(), rightFocus);
    });
    auto* upBaseSc = new QShortcut(QKeySequence(QStringLiteral("Alt+Up")), this);
    upBaseSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(upBaseSc, &QShortcut::activated, this, &FolderComparePage::navigateParentBase);

    tree_->installCrossSideDragDrop(
        this,
        [this]() { return busy(); },
        [this](int src, int dst, bool move) { handleCrossSideDrop(src, dst, move); });

    connect(ui_->exportButton, &QPushButton::clicked, this, [this]() {
        session_->exportReport(tree_->entries(), ui_->model, leftRoot_, rightRoot_);
    });
    connect(ui_->copyToLeftButton, &QPushButton::clicked, this, [this]() { actions_->startCopy(false); });
    connect(ui_->copyToRightButton, &QPushButton::clicked, this, [this]() { actions_->startCopy(true); });
    connect(ui_->moveToLeftButton, &QPushButton::clicked, this, [this]() { actions_->startSelectedOperations(folderoperation::MoveFile, true); });
    connect(ui_->moveToRightButton, &QPushButton::clicked, this, [this]() { actions_->startSelectedOperations(folderoperation::MoveFile, false); });
    connect(ui_->deleteLeftButton, &QPushButton::clicked, this, [this]() { actions_->startSelectedOperations(folderoperation::DeleteFile, false); });
    connect(ui_->deleteRightButton, &QPushButton::clicked, this, [this]() { actions_->startSelectedOperations(folderoperation::DeleteFile, true); });
    connect(ui_->renameLeftButton, &QPushButton::clicked, this, [this]() { actions_->renameSelected(false); });
    connect(ui_->renameRightButton, &QPushButton::clicked, this, [this]() { actions_->renameSelected(true); });
    connect(ui_->pauseOperationsButton, &QPushButton::clicked, this, [this]() { actions_->togglePause(); });
    connect(ui_->retryOperationsButton, &QPushButton::clicked, this, [this]() { actions_->retryOperations(); });
    connect(ui_->resumeOperationsButton, &QPushButton::clicked, this, [this]() { actions_->resumeOperations(); });
    connect(ui_->discardRecoveryButton, &QPushButton::clicked, this, [this]() { actions_->discardOperationRecovery(); });
    connect(ui_->syncButton, &QPushButton::clicked, this, &FolderComparePage::syncSuggested);
    connect(ui_->contentCompareButton, &QPushButton::clicked, this, [this](bool checked) {
        if (ui_->exactCheck->isChecked() != checked) ui_->exactCheck->setChecked(checked);
        if (!leftRoot_.isEmpty() && !rightRoot_.isEmpty() && !busy()) reapplyFiltersFromCache();
    });
    connect(ui_->exactCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (ui_->contentCompareButton && ui_->contentCompareButton->isChecked() != checked)
            ui_->contentCompareButton->setChecked(checked);
    });
    connect(ui_->previewToggleButton, &QPushButton::clicked, this, [this](bool checked) {
        setInlinePreviewVisible(checked, true);
    });
    connect(ui_->previewPane, &FolderQuickPreviewPane::closeRequested, this, [this]() {
        setInlinePreviewVisible(false, true);
    });
    connect(ui_->previewPane, &FolderQuickPreviewPane::openFullRequested, this, [this]() {
        const QModelIndex cur = ui_->table ? ui_->table->currentIndex() : QModelIndex();
        if (cur.isValid()) openSelectedFile(cur.row(), 1);
    });
    connect(ui_->ignoreDstCheck, &QCheckBox::toggled, this, [this](bool checked) {
        ui_->model->setIgnoreDstHour(checked);
        if (ui_->statusSpine) ui_->statusSpine->update();
        if (ui_->syncPanel->isVisible()) updateSyncPreview();
    });
    connect(ui_->advancedButton, &QToolButton::toggled, this, [this](bool checked) {
        ui_->advancedButton->setArrowType(Qt::NoArrow);
        workflowux::setDisclosureButton(ui_->advancedButton, checked);
        if (!ui_->rulesDialog) return;
        if (checked) ui_->rulesDialog->openRules();
        else if (ui_->rulesDialog->isVisible()) ui_->rulesDialog->reject();
    });
    if (ui_->rulesDialog) {
        connect(ui_->rulesDialog, &QDialog::finished, this, [this](int) {
            if (ui_->advancedButton && ui_->advancedButton->isChecked()) {
                ui_->advancedButton->setChecked(false);
            }
        });
    }
    connect(ui_->table->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        updateCopyButtons();
        updateQuickPreviewForSelection();
    });
    connect(ui_->table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this]() {
        updateQuickPreviewForSelection();
    });
    connect(ui_->pairedResults, &PairedResultView::rowActivated, this, &FolderComparePage::openSelectedFile);
    ui_->pairedResults->setMenuHook([this](QMenu& menu, int row, int viewSide) { populateContextMenu(menu, row, viewSide); });
    workflowux::configureExport(ui_->exportButton, text("当前筛选后可见的文件夹结果"));
    workflowux::installStandardShortcuts(this, ui_->startButton, ui_->cancelButton);
    workflowux::installLinkedFontZoom(this, {ui_->pairedResults->leftView(), ui_->pairedResults->rightView(), ui_->statusSpine});
    workflowux::setTabSequence({ui_->leftEdit, ui_->leftButton, ui_->rightEdit, ui_->rightButton, ui_->startButton,
                                ui_->cancelButton, ui_->advancedButton, ui_->filterCombo, ui_->exportButton,
                                ui_->pairedResults->leftView()});

    const bool savedPreviewVisible = settingsstore::readCachedValue(
        QLatin1String(settingsstore::kFolderInlinePreview), false).toBool();
    setInlinePreviewVisible(savedPreviewVisible, false);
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
        this, ui_->leftEdit, ui_->rightEdit, ui_->leftButton, ui_->rightButton, ui_->filterBar, ui_->advancedWidget,
        ui_->includeEdit, ui_->excludeEdit, ui_->exactCheck, ui_->hiddenCheck, ui_->emptyDirsCheck, ui_->modifiedTimeCheck,
        ui_->modifiedTimeToleranceSpin, ui_->ignoreDstCheck, ui_->rulesCompareCheck, ui_->rulesIgnoreWsCheck,
        ui_->rulesIgnoreCaseCheck, ui_->rulesIgnoreEolCheck, ui_->rulesIgnoreCommentsCheck, ui_->rulesStructuredCheck,
        ui_->rulesIgnoreRegexEdit, ui_->expandArchivesCheck, ui_->compareAttributesCheck,
        ui_->compareSymlinksCheck, ui_->compareFileVersionsCheck, ui_->alignOverridesButton,
        ui_->advancedFiltersButton, ui_->startButton, ui_->cancelButton,
        ui_->allButton, ui_->differencesButton, ui_->sameButton, ui_->structureButton, ui_->contentCompareButton,
        ui_->previewToggleButton, ui_->advancedButton, ui_->filtersButton, ui_->expandButton, ui_->collapseButton,
        ui_->refreshButton, ui_->exportButton, ui_->copyToLeftButton, ui_->copyToRightButton, ui_->syncButton,
        ui_->pairedResults, ui_->filterCombo, ui_->logView, ui_->statusLabel, ui_->moveToLeftButton, ui_->moveToRightButton,
        ui_->deleteLeftButton, ui_->deleteRightButton, ui_->renameLeftButton, ui_->renameRightButton,
        ui_->touchButton, ui_->pauseOperationsButton, ui_->retryOperationsButton, ui_->resumeOperationsButton,
        ui_->discardRecoveryButton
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
    if (ui_->syncPanel) ui_->syncPanel->setControlsEnabled(!running);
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
    menuBuilder_->populateContextMenu(menu, row, viewSide, tree_, ui_->pairedResults,
                                      ui_->statusLabel, leftRoot_, rightRoot_, cb);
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
    return (rightSide ? ui_->rightEdit : ui_->leftEdit)->text().trimmed();
}

void FolderComparePage::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? ui_->rightEdit : ui_->leftEdit)->setText(path);
}

QJsonObject FolderComparePage::sessionState() const { return session_->sessionState(); }

bool FolderComparePage::restoreState(const QJsonObject& state, QString* error)
{
    return session_->restoreState(state, busy(), syncFocusedMode_, error);
}

void FolderComparePage::setDropStatus(const QString& message) { ui_->statusLabel->setText(message); }

bool FolderComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("文件夹任务正在运行，请等待任务结束后再替换输入。"));
    return true;
}

std::optional<bool> FolderComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos, {ui_->table, ui_->leftEdit, ui_->leftButton},
        {ui_->pairedResults->rightView(), ui_->rightEdit, ui_->rightButton});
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
    return session_->exportPdfReport(tree_->entries(), ui_->model, leftRoot_, rightRoot_, path, error);
}

void FolderComparePage::printPreview()
{
    if (!canPrint()) { ui_->statusLabel->setText(text("请先完成文件夹比较再进行打印预览。")); return; }
    session_->printPreview(tree_->entries(), ui_->model, leftRoot_, rightRoot_);
}

void FolderComparePage::promptExportPdf()
{
    if (!canPrint()) { ui_->statusLabel->setText(text("请先完成文件夹比较再导出 PDF。")); return; }
    session_->promptExportPdf(tree_->entries(), ui_->model, leftRoot_, rightRoot_);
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
int FolderComparePage::selectNewer(bool rightSide) { return tree_->selectNewer(rightSide, syncToleranceMs(), ui_->ignoreDstCheck && ui_->ignoreDstCheck->isChecked()); }
int FolderComparePage::selectOrphans(bool rightSide) { return tree_->selectOrphans(rightSide); }
int FolderComparePage::selectDifferences() { return tree_->selectDifferences(); }
int FolderComparePage::selectAllNewer() { return tree_->selectAllNewer(syncToleranceMs(), ui_->ignoreDstCheck && ui_->ignoreDstCheck->isChecked()); }
int FolderComparePage::selectAllOrphans() { return tree_->selectAllOrphans(); }
bool FolderComparePage::beginInlineRename(int row, bool onRight) { return actions_->beginInlineRename(row, onRight); }

bool FolderComparePage::exportCascadeHtmlReportTo(const QString& path, QString* error) const
{
    return session_->exportCascadeHtmlReportTo(tree_->entries(), ui_->model, leftRoot_, rightRoot_, path, error);
}

bool FolderComparePage::exportFolderPatchTo(const QString& path, QString* error) const
{
    return session_->exportFolderPatchTo(tree_->entries(), ui_->model, leftRoot_, rightRoot_, path, error);
}

void FolderComparePage::promptExportCascadeHtml()
{
    session_->promptExportCascadeHtml(tree_->entries(), ui_->model, leftRoot_, rightRoot_, busy(),
                                      [this](bool r) { setRunning(r); });
}

void FolderComparePage::promptExportFolderPatch()
{
    session_->promptExportFolderPatch(tree_->entries(), ui_->model, leftRoot_, rightRoot_, busy(),
                                      [this](bool r) { setRunning(r); });
}

void FolderComparePage::setIgnoreFolderStructure(bool enabled)
{
    if (ui_->ignoreFolderStructureCheck && ui_->ignoreFolderStructureCheck->isChecked() != enabled) {
        ui_->ignoreFolderStructureCheck->setChecked(enabled);
    }
}

bool FolderComparePage::ignoreFolderStructure() const
{
    return ui_->ignoreFolderStructureCheck && ui_->ignoreFolderStructureCheck->isChecked();
}

bool FolderComparePage::transferSelectedToExternalFolder(const QString& destFolder,
                                                         bool moveAction,
                                                         bool rightSide,
                                                         bool keepStructure)
{
    return actions_ && actions_->transferSelectedToExternalFolder(
        destFolder, moveAction, rightSide, keepStructure, false, nullptr);
}
