#include "foldercomparepage.h"
#include "foldercomparepage_ui.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "folderactionexecutor.h"
#include "folderbatchprogressdrawer.h"
#include "folderfilterbar.h"
#include "folderfindinfilespanel.h"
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
#include "workflowux.h"
#include "i18n.h"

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
    ui_->includeEdit = new QLineEdit(i18n::tr("*"), this);
    ui_->excludeEdit = new QLineEdit(this);
    ui_->leftButton = new QPushButton(i18n::tr("浏览..."), this);
    ui_->rightButton = new QPushButton(i18n::tr("浏览..."), this);
    ui_->exactCheck = new ToggleSwitch(i18n::tr("精确比较文件内容"), this);
    ui_->hiddenCheck = new ToggleSwitch(i18n::tr("包含隐藏文件"), this);
    ui_->emptyDirsCheck = new ToggleSwitch(i18n::tr("比较空目录"), this);
    ui_->ignoreFolderStructureCheck = new ToggleSwitch(i18n::tr("忽略文件夹结构（按文件名扁平对比）"), this);
    ui_->modifiedTimeCheck = new ToggleSwitch(i18n::tr("比较修改时间"), this);
    ui_->ignoreDstCheck = new ToggleSwitch(i18n::tr("忽略夏令时 1 小时时差"), this);
    ui_->rulesCompareCheck = new ToggleSwitch(i18n::tr("按文本规则比较内容"), this);
    ui_->rulesIgnoreWsCheck = new ToggleSwitch(i18n::tr("忽略空白"), this);
    ui_->rulesIgnoreCaseCheck = new ToggleSwitch(i18n::tr("忽略大小写"), this);
    ui_->rulesIgnoreEolCheck = new ToggleSwitch(i18n::tr("忽略行尾"), this);
    ui_->rulesIgnoreCommentsCheck = new ToggleSwitch(i18n::tr("忽略注释"), this);
    ui_->rulesStructuredCheck = new ToggleSwitch(i18n::tr("按结构化格式对比（忽略 JSON/YAML/XML/TOML/INI 键序与缩进差异）"), this);
    ui_->rulesIgnoreRegexEdit = new QLineEdit(this);
    ui_->expandArchivesCheck = new ToggleSwitch(i18n::tr("原地展开归档（.zip / .tar / .7z / .rar）"), this);
    ui_->compareAttributesCheck = new ToggleSwitch(i18n::tr("比较 NTFS 属性 (R/H/S/A)"), this);
    ui_->compareSymlinksCheck = new ToggleSwitch(i18n::tr("比对符号链接与联接目标"), this);
    ui_->compareFileVersionsCheck = new ToggleSwitch(i18n::tr("比较 PE 文件版本 (.exe/.dll)"), this);
    ui_->modifiedTimeToleranceSpin = new QSpinBox(this);
    ui_->filterBar = new FolderFilterBar(this);
    ui_->quickFilterEdit = ui_->filterBar->lineEdit();
    ui_->startButton = new QPushButton(i18n::tr("重新比较"), this);
    ui_->cancelButton = new QPushButton(i18n::tr("取消"), this);
    ui_->filterCombo = new QComboBox(this);
    ui_->exportButton = new QPushButton(i18n::tr("导出"), this);
    ui_->snapshotButton = new QToolButton(this);
    ui_->snapshotButton->setObjectName(QStringLiteral("folderSnapshotButton"));
    ui_->snapshotButton->setText(i18n::tr("快照"));
    ui_->snapshotButton->setToolTip(i18n::tr("保存或加载目录快照 (.bfcsnap)，支持跨时间与离线目录对比"));
    ui_->snapshotButton->setPopupMode(QToolButton::InstantPopup);
    ui_->snapshotButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    ui_->copyToLeftButton = new QPushButton(i18n::tr("复制到左侧"), this);
    ui_->copyToRightButton = new QPushButton(i18n::tr("复制到右侧"), this);
    ui_->moveToLeftButton = new QPushButton(i18n::tr("移动到左侧"), this);
    ui_->moveToRightButton = new QPushButton(i18n::tr("移动到右侧"), this);
    ui_->deleteLeftButton = new QPushButton(i18n::tr("删除左侧"), this);
    ui_->deleteRightButton = new QPushButton(i18n::tr("删除右侧"), this);
    ui_->renameLeftButton = new QPushButton(i18n::tr("重命名左侧"), this);
    ui_->renameRightButton = new QPushButton(i18n::tr("重命名右侧"), this);
    ui_->touchButton = new QPushButton(i18n::tr("修改时间..."), this);
    ui_->pauseOperationsButton = new QPushButton(i18n::tr("暂停操作"), this);
    ui_->retryOperationsButton = new QPushButton(i18n::tr("重试失败项"), this);
    ui_->resumeOperationsButton = new QPushButton(i18n::tr("恢复未完成任务"), this);
    ui_->discardRecoveryButton = new QPushButton(i18n::tr("放弃恢复"), this);
    ui_->syncButton = new QPushButton(i18n::tr("文件夹同步"), this);
    ui_->allButton = new QPushButton(i18n::tr("全部"), this);
    ui_->differencesButton = new QPushButton(i18n::tr("差异"), this);
    ui_->sameButton = new QPushButton(i18n::tr("相同"), this);
    ui_->structureButton = new QPushButton(i18n::tr("结构"), this);
    ui_->contentCompareButton = new QPushButton(i18n::tr("内容比对"), this);
    ui_->previewToggleButton = new QPushButton(i18n::tr("快速预览"), this);
    ui_->findInFilesButton = new QPushButton(i18n::tr("搜索内容"), this);
    ui_->findInFilesButton->setObjectName(QStringLiteral("folderFindInFilesButton"));
    ui_->findInFilesButton->setCheckable(true);
    ui_->findInFilesButton->setToolTip(i18n::tr("在当前差异 / 仅单侧 / 全部文件中后台搜索文本内容 (Ctrl+Shift+F)"));
    ui_->filtersButton = new QPushButton(i18n::tr("过滤"), this);
    ui_->expandButton = new QPushButton(i18n::tr("展开"), this);
    ui_->collapseButton = new QPushButton(i18n::tr("折叠"), this);
    ui_->refreshButton = new QPushButton(i18n::tr("刷新"), this);
    ui_->logView = new QPlainTextEdit(this);
    ui_->advancedButton = new QToolButton(this);
    ui_->advancedWidget = new QWidget(this);
    ui_->pairedResults = new PairedResultView(this);

    auto* sessionStatusBar = new workflowux::ShellStatus(i18n::tr("请选择左右两个文件夹。"), this);
    ui_->progressBar = sessionStatusBar->progressBar();
    ui_->statusLabel = sessionStatusBar->messageLabel();
    qRegisterMetaType<QVector<foldercompare::FolderEntry>>("QVector<foldercompare::FolderEntry>");
    setWindowTitle(i18n::tr("递归文件夹比较"));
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
        ui_->previewToggleButton, ui_->findInFilesButton, ui_->advancedButton, ui_->filtersButton, ui_->expandButton, ui_->collapseButton, ui_->refreshButton,
        ui_->exportButton, ui_->snapshotButton, ui_->copyToLeftButton, ui_->copyToRightButton, ui_->syncButton, ui_->pairedResults,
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
    ui_->logToggleButton->setText(i18n::tr("日志 (0)"));
    ui_->logToggleButton->setToolTip(i18n::tr("展开或收起底部操作日志抽屉"));
    sessionStatusBar->addIndicator(ui_->logToggleButton);
    const auto updateLogToggle = [this]() {
        const int count = ui_->logView->document()->isEmpty() ? 0 : ui_->logView->document()->blockCount();
        const bool open = ui_->logView->isVisible();
        ui_->logToggleButton->setChecked(open);
        ui_->logToggleButton->setIcon(apptheme::icon(open ? apptheme::IconId::ChevronDown : apptheme::IconId::ChevronRight));
        ui_->logToggleButton->setText(i18n::tr("日志 (%1)").arg(count));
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
    ui_->activeFilterBadge = new QToolButton(this);
    ui_->activeFilterBadge->setObjectName(QStringLiteral("folderActiveFilterBadge"));
    ui_->activeFilterBadge->setCheckable(true);
    ui_->activeFilterBadge->setChecked(true);
    ui_->activeFilterBadge->setProperty("filterPill", true);
    ui_->activeFilterBadge->setProperty("bfcCommandHidden", true);
    ui_->activeFilterBadge->setToolTip(i18n::tr("当前已启用视图高级过滤，点击恢复显示全部"));
    ui_->activeFilterBadge->setVisible(false);
    connect(ui_->activeFilterBadge, &QToolButton::clicked, this, [this]() {
        if (ui_->filterCombo) ui_->filterCombo->setCurrentIndex(0);
    });
    controls->addAuxiliaryWidget(ui_->activeFilterBadge, ResponsiveCommandBar::Essential);
    foldercomparewidgets::configurePairedTableViews(ui_->pairedResults);

    ui_->previewPane = new FolderQuickPreviewPane(this);
    ui_->findInFilesPanel = new FolderFindInFilesPanel(this);
    ui_->mainSplitter = new QSplitter(Qt::Vertical, this);
    ui_->mainSplitter->setObjectName(QStringLiteral("folderMainSplitter"));
    ui_->mainSplitter->setChildrenCollapsible(false);
    ui_->mainSplitter->addWidget(ui_->pairedResults);
    ui_->mainSplitter->addWidget(ui_->previewPane);
    ui_->mainSplitter->addWidget(ui_->findInFilesPanel);
    ui_->mainSplitter->setStretchFactor(0, 3);
    ui_->mainSplitter->setStretchFactor(1, 1);
    ui_->mainSplitter->setStretchFactor(2, 1);
    workflowux::persistSplitter(ui_->mainSplitter, QStringLiteral("folder_main"));
    ui_->pairedResults->persistLayout(QStringLiteral("folder"));

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathContent, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    ui_->batchDrawer = new FolderBatchProgressDrawer(this);
    connect(ui_->batchDrawer, &FolderBatchProgressDrawer::pauseRequested, this, [this]() {
        actions_->togglePause();
    });
    connect(ui_->batchDrawer, &FolderBatchProgressDrawer::cancelRequested, this, [this]() {
        actions_->requestCancel();
    });
    connect(ui_->batchDrawer, &FolderBatchProgressDrawer::retryOperationsRequested, this,
            [this](const folderoperation::Plan& retryPlan) {
                actions_->retryFromDrawer(retryPlan);
            });
    sessionContentLayout->addWidget(ui_->breadcrumbBar);
    sessionContentLayout->addWidget(ui_->syncPanel);
    sessionContentLayout->addWidget(ui_->mainSplitter, 1);
    sessionContentLayout->addWidget(ui_->batchDrawer);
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
        ui_->discardRecoveryButton, ui_->filterCombo,
        ui_->previewToggleButton, ui_->logToggleButton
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
    scb.expandDiffDirs = [this]() { expandDiffDirectoriesOnly(); };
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
    scb.toggleFindInFiles = [this]() { setFindInFilesVisible(!isFindInFilesVisible()); };
    scb.applyFilter = [this](int i) { tree_->applyFilter(i); };
    menuBuilder_->installShellMenus(shell, this, menus, sc, scb, &menuRefs_);
    if (ui_->snapshotButton) {
        auto* snapMenu = new QMenu(ui_->snapshotButton);
        snapMenu->setObjectName(QStringLiteral("folderSnapshotMenu"));
        QAction* saveL = snapMenu->addAction(i18n::tr("保存左侧目录快照 (.bfcsnap)..."));
        saveL->setObjectName(QStringLiteral("folderToolbarSaveLeftSnapshotAction"));
        connect(saveL, &QAction::triggered, this, [scb]() { if (scb.saveSnapshot) scb.saveSnapshot(false); });
        QAction* saveR = snapMenu->addAction(i18n::tr("保存右侧目录快照 (.bfcsnap)..."));
        saveR->setObjectName(QStringLiteral("folderToolbarSaveRightSnapshotAction"));
        connect(saveR, &QAction::triggered, this, [scb]() { if (scb.saveSnapshot) scb.saveSnapshot(true); });
        snapMenu->addSeparator();
        QAction* loadL = snapMenu->addAction(i18n::tr("加载快照到左侧对比 (.bfcsnap)..."));
        loadL->setObjectName(QStringLiteral("folderToolbarLoadLeftSnapshotAction"));
        connect(loadL, &QAction::triggered, this, [scb]() { if (scb.loadSnapshot) scb.loadSnapshot(false); });
        QAction* loadR = snapMenu->addAction(i18n::tr("加载快照到右侧对比 (.bfcsnap)..."));
        loadR->setObjectName(QStringLiteral("folderToolbarLoadRightSnapshotAction"));
        connect(loadR, &QAction::triggered, this, [scb]() { if (scb.loadSnapshot) scb.loadSnapshot(true); });
        ui_->snapshotButton->setMenu(snapMenu);
    }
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
    for (int i = 0; i < 8; ++i) tw.filterActions[i] = menuRefs_.filterActions[i];
    tw.activeFilterBadge = ui_->activeFilterBadge;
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
    ac.batchDrawer = ui_->batchDrawer;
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

    for (auto* edit : {ui_->leftEdit, ui_->rightEdit})
        connect(edit, &QLineEdit::textChanged, this, &FolderComparePage::inputsChanged);
    for (auto* edit : {ui_->includeEdit, ui_->excludeEdit, ui_->rulesIgnoreRegexEdit}) {
        connect(edit, &QLineEdit::textChanged, this, [this]() {
            if (ui_->rulesDialog && ui_->rulesDialog->isEditing()) return;
            emit inputsChanged();
        });
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (ui_->rulesDialog && ui_->rulesDialog->isEditing()) return;
            if (!busy() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) reapplyFiltersFromCache();
        });
    }
    for (auto* box : {ui_->exactCheck, ui_->hiddenCheck, ui_->emptyDirsCheck, ui_->modifiedTimeCheck,
                      ui_->ignoreDstCheck, ui_->rulesCompareCheck, ui_->rulesIgnoreWsCheck,
                      ui_->rulesIgnoreCaseCheck, ui_->rulesIgnoreEolCheck, ui_->rulesIgnoreCommentsCheck,
                      ui_->rulesStructuredCheck, ui_->expandArchivesCheck, ui_->compareAttributesCheck,
                      ui_->compareSymlinksCheck, ui_->compareFileVersionsCheck}) {
        connect(box, &QCheckBox::toggled, this, [this](bool) {
            if (ui_->rulesDialog && ui_->rulesDialog->isEditing()) return;
            emit inputsChanged();
            if (!busy() && !tree_->entries().isEmpty()
                && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
                reapplyFiltersFromCache();
            }
        });
    }
    connect(ui_->ignoreFolderStructureCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (ui_->rulesDialog && ui_->rulesDialog->isEditing()) return;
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
        ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("已接受同步预览：%1 个文件。").arg(count));
    });
    connect(ui_->syncPanel, &FolderSyncPanel::previewCanceled, this, [this]() {
        ui_->statusLabel->setText(i18n::tr("同步预览已取消，未修改任何文件。"));
        ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("同步预览已取消。"));
    });
    connect(ui_->syncPanel, &FolderSyncPanel::executeRequested, this,
            [this](const folderoperation::Plan& plan, bool persistSyncState) {
        if (busy() || plan.operations.isEmpty()) return;
        ui_->logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("开始执行同步预览：%1 个文件。").arg(plan.operations.size()));
        actions_->startOperationPlan(plan, QString(), false, true, persistSyncState);
    });
    connect(ui_->modifiedTimeToleranceSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        if (ui_->rulesDialog && ui_->rulesDialog->isEditing()) return;
        ui_->model->setTimestampToleranceMs(syncToleranceMs());
        if (ui_->statusSpine) ui_->statusSpine->update();
        if (ui_->syncPanel->isVisible()) updateSyncPreview();
        emit inputsChanged();
    });
    connect(ui_->filterBar, &FolderFilterBar::filterTextChanged, this, [this](const QString& pattern) {
        ui_->model->setQuickFilter(pattern);
        ui_->pairedResults->refreshNavigation();
        if (!tree_->entries().isEmpty()) {
            ui_->statusLabel->setText(i18n::tr("当前显示 %1 / %2 个结果。")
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
        ui_->includeEdit->setText(i18n::tr("*"));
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
    connect(ui_->filtersButton, &QPushButton::clicked, this, [this]() {
        if (ui_->rulesDialog) {
            ui_->rulesDialog->setCurrentTab(0);
        }
        if (ui_->advancedButton && !ui_->advancedButton->isChecked()) {
            ui_->advancedButton->setChecked(true);
        } else if (ui_->rulesDialog) {
            ui_->rulesDialog->openRules();
        }
        if (ui_->includeEdit) {
            ui_->includeEdit->setFocus();
            ui_->includeEdit->selectAll();
        }
    });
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
    workflowux::bindCustomShortcut(copyRightSc, QStringLiteral("copyRight"), QKeySequence(QStringLiteral("Ctrl+Alt+Right")));
    connect(copyRightSc, &QShortcut::activated, this, [this]() { actions_->startCopy(true); });
    auto* copyLeftSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Left")), this);
    copyLeftSc->setContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(copyLeftSc, QStringLiteral("copyLeft"), QKeySequence(QStringLiteral("Ctrl+Alt+Left")));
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
    workflowux::bindCustomShortcut(upBaseSc, QStringLiteral("parentFolder"), QKeySequence(QStringLiteral("Alt+Up")));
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
    connect(ui_->findInFilesButton, &QPushButton::clicked, this, [this](bool checked) {
        setFindInFilesVisible(checked);
    });
    connect(ui_->findInFilesPanel, &FolderFindInFilesPanel::closeRequested, this, [this]() {
        setFindInFilesVisible(false);
    });
    connect(ui_->findInFilesPanel, &FolderFindInFilesPanel::entrySelected, this, [this](const QString& relPath) {
        selectRel(relPath);
    });
    connect(ui_->findInFilesPanel, &FolderFindInFilesPanel::matchActivated, this,
            [this](const QString&, const QString& leftPath, const QString& rightPath,
                   bool rightSide, quint64 line1Based) {
                bool ls = false, rs = false;
                QString err;
                const QString rl = actions_->resolveVirtualPath(leftPath, &ls, &err);
                if (!err.isEmpty()) { ui_->statusLabel->setText(err); return; }
                const QString rr = actions_->resolveVirtualPath(rightPath, &rs, &err);
                if (!err.isEmpty()) { ui_->statusLabel->setText(err); return; }
                emit openAsTextAtLineRequested(rl, rr, rightSide, line1Based);
            });
    auto* findInFilesSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F")), this);
    findInFilesSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findInFilesSc, &QShortcut::activated, this, [this]() {
        setFindInFilesVisible(true);
    });
    connect(ui_->ignoreDstCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (ui_->rulesDialog && ui_->rulesDialog->isEditing()) return;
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
        ui_->rulesDialog->setApplyHandler([this]() {
            if (ui_->contentCompareButton && ui_->exactCheck
                && ui_->contentCompareButton->isChecked() != ui_->exactCheck->isChecked()) {
                QSignalBlocker b(ui_->contentCompareButton);
                ui_->contentCompareButton->setChecked(ui_->exactCheck->isChecked());
            }
            if (ui_->ignoreFolderStructureCheck) {
                const bool ignoreStruct = ui_->ignoreFolderStructureCheck->isChecked();
                if (menuRefs_.ignoreStructureAction
                    && menuRefs_.ignoreStructureAction->isChecked() != ignoreStruct) {
                    QSignalBlocker b(menuRefs_.ignoreStructureAction);
                    menuRefs_.ignoreStructureAction->setChecked(ignoreStruct);
                }
                if (ui_->structureButton && ui_->structureButton->isChecked() == ignoreStruct) {
                    ui_->structureButton->setChecked(!ignoreStruct);
                }
            }
            if (ui_->model) {
                ui_->model->setTimestampToleranceMs(syncToleranceMs());
                if (ui_->ignoreDstCheck) ui_->model->setIgnoreDstHour(ui_->ignoreDstCheck->isChecked());
            }
            if (ui_->statusSpine) ui_->statusSpine->update();
            if (ui_->syncPanel && ui_->syncPanel->isVisible()) updateSyncPreview();
            emit inputsChanged();
            if (!busy() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
                reapplyFiltersFromCache();
            }
        });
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
    workflowux::configureExport(ui_->exportButton, i18n::tr("当前筛选后可见的文件夹结果"));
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
