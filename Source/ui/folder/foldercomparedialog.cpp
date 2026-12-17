#include "foldercomparedialog_internal.h"

using namespace foldercomparedialog_detail;

FolderCompareDialog::FolderCompareDialog(QWidget* parent, const workflowux::AppMenus& menus)
    : QDialog(parent),
      leftEdit_(new QLineEdit(this)),
      rightEdit_(new QLineEdit(this)),
      includeEdit_(new QLineEdit(text("*"), this)),
      excludeEdit_(new QLineEdit(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      exactCheck_(new QCheckBox(text("精确比较文件内容"), this)),
      hiddenCheck_(new QCheckBox(text("包含隐藏文件"), this)),
      emptyDirsCheck_(new QCheckBox(text("比较空目录"), this)),
      modifiedTimeCheck_(new QCheckBox(text("比较修改时间"), this)),
      ignoreDstCheck_(new QCheckBox(text("忽略夏令时 1 小时时差"), this)),
      rulesCompareCheck_(new QCheckBox(text("按文本规则比较内容"), this)),
      rulesIgnoreWsCheck_(new QCheckBox(text("忽略空白"), this)),
      rulesIgnoreCaseCheck_(new QCheckBox(text("忽略大小写"), this)),
      rulesIgnoreEolCheck_(new QCheckBox(text("忽略行尾"), this)),
      rulesIgnoreCommentsCheck_(new QCheckBox(text("忽略注释"), this)),
      rulesStructuredCheck_(new QCheckBox(text("规范化 JSON/XML/INI"), this)),
      rulesIgnoreRegexEdit_(new QLineEdit(this)),
      expandArchivesCheck_(new QCheckBox(text("原地展开归档（.zip / .tar / .7z / .rar）"), this)),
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
      syncPanel_(new QWidget(this)),
      syncOperationCombo_(new QComboBox(this)),
      syncSummaryLabel_(new QLabel(this)),
      syncAcceptButton_(new QPushButton(text("接受预览"), this)),
      syncCancelPreviewButton_(new QPushButton(text("取消预览"), this)),
      syncNowButton_(new QPushButton(text("立即同步"), this)),
      syncDecisionTree_(new QTreeWidget(this)),
      syncConflictBar_(new QWidget(this)),
      syncBackupCheck_(new QCheckBox(text("覆盖或删除前自动版本化备份（.compare_backup）"), this)),
      allButton_(new QPushButton(text("全部"), this)),
      differencesButton_(new QPushButton(text("差异"), this)),
      sameButton_(new QPushButton(text("相同"), this)),
      structureButton_(new QPushButton(text("结构"), this)),
      filtersButton_(new QPushButton(text("过滤"), this)),
      expandButton_(new QPushButton(text("展开"), this)),
      collapseButton_(new QPushButton(text("折叠"), this)),
      refreshButton_(new QPushButton(text("刷新"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      logView_(new QPlainTextEdit(this)),
      advancedButton_(new QToolButton(this)),
      advancedWidget_(new QWidget(this)),
      pairedResults_(new PairedResultView(this)),
      table_(0),
      model_(0),
      compareTaskHost_(new comparetask::AsyncTaskHost(this)),
      operationTaskHost_(new comparetask::AsyncTaskHost(this)),
      snapshotTaskHost_(new comparetask::AsyncTaskHost(this)),
      refreshAfterOperation_(false),
      syncPreviewAccepted_(false),
      operationPaused_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择左右两个文件夹。"), this, false);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    qRegisterMetaType<QVector<foldercompare::FolderEntry> >(
        "QVector<foldercompare::FolderEntry>");

    setWindowTitle(text("递归文件夹比较"));
    resize(1080, 700);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setPlaceholderText(text("左侧文件夹 A"));
    rightEdit_->setPlaceholderText(text("右侧文件夹 B"));
    leftEdit_->setObjectName(QStringLiteral("folderLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("folderRightPath"));
    leftButton_->setObjectName(QStringLiteral("folderLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("folderRightBrowse"));
    includeEdit_->setObjectName(QStringLiteral("folderIncludePatterns"));
    excludeEdit_->setObjectName(QStringLiteral("folderExcludePatterns"));
    exactCheck_->setObjectName(QStringLiteral("folderExactContent"));
    hiddenCheck_->setObjectName(QStringLiteral("folderIncludeHidden"));
    emptyDirsCheck_->setObjectName(QStringLiteral("folderCompareEmptyDirs"));
    startButton_->setObjectName(QStringLiteral("folderStartButton"));
    cancelButton_->setObjectName(QStringLiteral("folderCancelButton"));
    filterCombo_->setObjectName(QStringLiteral("folderFilter"));
    exportButton_->setObjectName(QStringLiteral("folderExportButton"));
    copyToLeftButton_->setObjectName(QStringLiteral("folderCopyToLeftButton"));
    copyToRightButton_->setObjectName(QStringLiteral("folderCopyToRightButton"));
    moveToLeftButton_->setObjectName(QStringLiteral("folderMoveToLeftButton"));
    moveToRightButton_->setObjectName(QStringLiteral("folderMoveToRightButton"));
    deleteLeftButton_->setObjectName(QStringLiteral("folderDeleteLeftButton"));
    deleteRightButton_->setObjectName(QStringLiteral("folderDeleteRightButton"));
    renameLeftButton_->setObjectName(QStringLiteral("folderRenameLeftButton"));
    renameRightButton_->setObjectName(QStringLiteral("folderRenameRightButton"));
    pauseOperationsButton_->setObjectName(QStringLiteral("folderPauseOperationsButton"));
    retryOperationsButton_->setObjectName(QStringLiteral("folderRetryOperationsButton"));
    resumeOperationsButton_->setObjectName(QStringLiteral("folderResumeOperationsButton"));
    discardRecoveryButton_->setObjectName(QStringLiteral("folderDiscardRecoveryButton"));
    syncButton_->setObjectName(QStringLiteral("folderSyncButton"));
    syncPanel_->setObjectName(QStringLiteral("folderSyncPreview"));
    syncOperationCombo_->setObjectName(QStringLiteral("folderSyncOperation"));
    syncSummaryLabel_->setObjectName(QStringLiteral("folderSyncSummary"));
    syncAcceptButton_->setObjectName(QStringLiteral("folderSyncAccept"));
    syncCancelPreviewButton_->setObjectName(QStringLiteral("folderSyncCancelPreview"));
    syncNowButton_->setObjectName(QStringLiteral("folderSyncNow"));
    allButton_->setObjectName(QStringLiteral("folderShowAllButton"));
    differencesButton_->setObjectName(QStringLiteral("folderShowDifferencesButton"));
    sameButton_->setObjectName(QStringLiteral("folderShowSameButton"));
    structureButton_->setObjectName(QStringLiteral("folderStructureButton"));
    filtersButton_->setObjectName(QStringLiteral("folderFiltersButton"));
    expandButton_->setObjectName(QStringLiteral("folderExpandButton"));
    collapseButton_->setObjectName(QStringLiteral("folderCollapseButton"));
    refreshButton_->setObjectName(QStringLiteral("folderRefreshButton"));
    logView_->setObjectName(QStringLiteral("folderLog"));
    logView_->setReadOnly(true);
    logView_->setMaximumBlockCount(1000);
    logView_->setMaximumHeight(82);
    logView_->setPlaceholderText(text("比较与文件操作日志"));
    logView_->hide();
    logToggleButton_ = new QToolButton(this);
    logToggleButton_->setObjectName(QStringLiteral("folderLogToggle"));
    logToggleButton_->setCheckable(true);
    logToggleButton_->setAutoRaise(true);
    logToggleButton_->setText(text("日志 (0) ▴"));
    logToggleButton_->setToolTip(text("展开或收起底部操作日志抽屉"));
    sessionStatusBar->addIndicator(logToggleButton_);
    const auto updateLogToggle = [this]() {
        const int count = logView_->document()->isEmpty()
            ? 0 : logView_->document()->blockCount();
        const bool open = logView_->isVisible();
        logToggleButton_->setChecked(open);
        logToggleButton_->setText(open
            ? text("日志 (%1) ▾").arg(count)
            : text("日志 (%1) ▴").arg(count));
    };
    connect(logToggleButton_, &QToolButton::toggled, this, [this, updateLogToggle](bool checked) {
        logView_->setVisible(checked);
        updateLogToggle();
    });
    connect(logView_, &QPlainTextEdit::textChanged, this, updateLogToggle);
    statusLabel_->setObjectName(QStringLiteral("folderStatus"));
    advancedButton_->setObjectName(QStringLiteral("folderAdvancedToggle"));
    advancedButton_->setText(text("高级选项"));
    advancedButton_->setProperty("sectionToggle", true);
    advancedButton_->setCheckable(true);
    advancedButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advancedButton_->setArrowType(Qt::RightArrow);
    advancedWidget_->setObjectName(QStringLiteral("folderAdvancedOptions"));
    pairedResults_->setObjectName(QStringLiteral("folderPairedResults"));

    pairedResults_->setSideTitles(text("左侧文件夹 A"), text("右侧文件夹 B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("folderResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("folderRightResults"));
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    pairedResults_->rightView()->setSelectionMode(QAbstractItemView::ExtendedSelection);
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    model_ = new FolderResultModel(&entries_, this);
    model_->setObjectName(QStringLiteral("folderResultsModel"));
    model_->setInlineRenameHandler([this](int entryIndex, bool onRight, const QString& newName) {
        QMetaObject::invokeMethod(
            this,
            [this, entryIndex, onRight, newName]() {
                commitInlineRename(entryIndex, onRight, newName);
            },
            Qt::QueuedConnection);
    });
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 2, 4}, {1, 3, 5, 6});
    statusSpine_ = new FolderStatusSpine(pairedResults_, this);
    statusSpine_->setContextMenuCallback([this](int row, const QPoint& globalPos) {
        QMenu menu(statusSpine_);
        populateContextMenu(menu, row, 1);
        if (!menu.actions().isEmpty()) {
            menu.exec(globalPos);
        }
    });
    pairedResults_->setCenterWidget(statusSpine_);
    statusSpine_->bindModel();
    breadcrumbBar_ = new FolderBreadcrumbBar(this);
    connect(breadcrumbBar_, &FolderBreadcrumbBar::upRequested,
            this, &FolderCompareDialog::navigateParentBase);
    connect(breadcrumbBar_, &FolderBreadcrumbBar::levelSelected,
            this, &FolderCompareDialog::navigateToBaseLevel);
    streamRefreshTimer_ = new QTimer(this);
    streamRefreshTimer_->setSingleShot(true);
    streamRefreshTimer_->setInterval(100);
    connect(streamRefreshTimer_, &QTimer::timeout,
            this, &FolderCompareDialog::flushStreamingRefresh);
    for (QTableView* view : {table_, pairedResults_->rightView()}) {
        if (auto* del = view->itemDelegate()) {
            connect(del, &QAbstractItemDelegate::closeEditor, this, [this]() {
                if (model_) model_->disarmInlineEdit();
            });
        }
    }
    modifiedTimeCheck_->setObjectName(QStringLiteral("folderCompareModifiedTime"));
    ignoreDstCheck_->setObjectName(QStringLiteral("folderIgnoreDstHour"));
    rulesCompareCheck_->setObjectName(QStringLiteral("folderCompareRules"));
    rulesIgnoreWsCheck_->setObjectName(QStringLiteral("folderRulesIgnoreWs"));
    rulesIgnoreCaseCheck_->setObjectName(QStringLiteral("folderRulesIgnoreCase"));
    rulesIgnoreEolCheck_->setObjectName(QStringLiteral("folderRulesIgnoreEol"));
    rulesIgnoreCommentsCheck_->setObjectName(QStringLiteral("folderRulesIgnoreComments"));
    rulesStructuredCheck_->setObjectName(QStringLiteral("folderRulesStructured"));
    rulesIgnoreRegexEdit_->setObjectName(QStringLiteral("folderRulesIgnoreRegex"));
    rulesIgnoreRegexEdit_->setPlaceholderText(text("不重要文本正则（分号分隔）"));
    rulesIgnoreWsCheck_->setChecked(true);
    rulesIgnoreCaseCheck_->setChecked(false);
    rulesIgnoreEolCheck_->setChecked(true);
    rulesIgnoreCommentsCheck_->setChecked(false);
    rulesStructuredCheck_->setChecked(false);
    expandArchivesCheck_->setObjectName(QStringLiteral("folderExpandArchives"));
    syncBackupCheck_->setObjectName(QStringLiteral("folderSyncBackup"));
    modifiedTimeToleranceSpin_->setObjectName(QStringLiteral("folderModifiedTimeTolerance"));
    touchButton_->setObjectName(QStringLiteral("folderTouchButton"));
    touchButton_->setVisible(false);
    modifiedTimeToleranceSpin_->setRange(0, 315360000);
    modifiedTimeToleranceSpin_->setSuffix(text(" 秒"));
    modifiedTimeToleranceSpin_->setValue(2);
    modifiedTimeCheck_->setChecked(true);
    exactCheck_->setChecked(false);
    hiddenCheck_->setChecked(true);
    emptyDirsCheck_->setChecked(false);
    contentCompareButton_ = new QPushButton(text("内容比对"), this);
    contentCompareButton_->setObjectName(QStringLiteral("folderContentCompareButton"));
    contentCompareButton_->setCheckable(true);
    contentCompareButton_->setChecked(false);
    contentCompareButton_->setToolTip(text("开启后逐字节精确比对文件内容（默认按大小+修改时间 2 秒容差快速比较）"));
    filterCombo_->addItem(text("全部"));
    filterCombo_->addItem(text("仅差异和单侧"));
    filterCombo_->addItem(text("仅相同"));
    filterCombo_->addItem(text("仅左侧"));
    filterCombo_->addItem(text("仅右侧"));
    filterCombo_->addItem(text("仅读取错误"));
    filterCombo_->addItem(text("左侧较新"));
    filterCombo_->addItem(text("右侧较新"));
    filterCombo_->setVisible(false);
    for (QPushButton* button : {allButton_, differencesButton_, sameButton_}) {
        button->setCheckable(true);
        button->setAutoExclusive(true);
    }
    allButton_->setChecked(true);
    structureButton_->setCheckable(true);
    structureButton_->setChecked(true);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    syncOperationCombo_->addItem(text("按建议双向更新"));
    syncOperationCombo_->addItem(text("仅执行建议的 A → B"));
    syncOperationCombo_->addItem(text("仅执行建议的 B → A"));
    syncOperationCombo_->addItem(text("镜像 A → B（删除 B 侧孤立文件）"));
    syncOperationCombo_->addItem(text("镜像 B → A（删除 A 侧孤立文件）"));
    syncSummaryLabel_->setWordWrap(true);
    syncNowButton_->setEnabled(false);
    for (QPushButton* button : {pauseOperationsButton_, retryOperationsButton_,
                                resumeOperationsButton_, discardRecoveryButton_}) {
        button->setEnabled(false);
    }
    for (QPushButton* menuCommand : {
             moveToLeftButton_, moveToRightButton_,
             deleteLeftButton_, deleteRightButton_,
             renameLeftButton_, renameRightButton_,
             pauseOperationsButton_, retryOperationsButton_,
             resumeOperationsButton_, discardRecoveryButton_}) {
        menuCommand->setVisible(false);
    }

    initSyncPanel(menus.session.isEmpty());

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(text("A"), this);
    QLabel* rightPathLabel = new QLabel(text("B"), this);
    leftPathLabel->setObjectName(QStringLiteral("folderLeftPathSideBadge"));
    rightPathLabel->setObjectName(QStringLiteral("folderRightPathSideBadge"));
    for (QLabel* label : {leftPathLabel, rightPathLabel}) {
        label->setAlignment(Qt::AlignCenter);
        label->setFixedWidth(24);
    }
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_, text("左侧文件夹路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_, text("右侧文件夹路径"));
    paths->addWidget(leftPathLabel, 0, 0);
    paths->addWidget(leftEdit_, 0, 1);
    paths->addWidget(leftButton_, 0, 2);
    paths->addWidget(rightPathLabel, 0, 3);
    paths->addWidget(rightEdit_, 0, 4);
    paths->addWidget(rightButton_, 0, 5);
    paths->addWidget(filterBar_, 0, 6);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    QWidget* pathContent = new QWidget(this);
    pathContent->setLayout(paths);

    QGridLayout* advanced = new QGridLayout(advancedWidget_);
    advanced->setContentsMargins(0, 0, 0, 0);
    advanced->addWidget(new QLabel(text("包含规则"), this), 0, 0);
    advanced->addWidget(includeEdit_, 0, 1);
    advanced->addWidget(new QLabel(text("用分号分隔，例如 *.bin;*.dat"), this), 0, 2);
    advanced->addWidget(new QLabel(text("排除规则"), this), 1, 0);
    advanced->addWidget(excludeEdit_, 1, 1);
    advanced->addWidget(new QLabel(text("支持目录名剪枝，如 .git;node_modules;*.tmp"), this), 1, 2);
    advanced->addWidget(exactCheck_, 2, 1);
    advanced->addWidget(hiddenCheck_, 2, 2);
    advanced->addWidget(emptyDirsCheck_, 2, 3);
    advanced->addWidget(modifiedTimeCheck_, 3, 1);
    advanced->addWidget(new QLabel(text("修改时间容差"), this), 3, 2);
    advanced->addWidget(modifiedTimeToleranceSpin_, 3, 3);
    advanced->addWidget(ignoreDstCheck_, 4, 1);
    advanced->addWidget(rulesCompareCheck_, 4, 2, 1, 2);
    QWidget* rulesSubRow = new QWidget(advancedWidget_);
    auto* rulesSubLayout = new QHBoxLayout(rulesSubRow);
    rulesSubLayout->setContentsMargins(0, 0, 0, 0);
    rulesSubLayout->setSpacing(10);
    rulesSubLayout->addWidget(rulesIgnoreWsCheck_);
    rulesSubLayout->addWidget(rulesIgnoreCaseCheck_);
    rulesSubLayout->addWidget(rulesIgnoreEolCheck_);
    rulesSubLayout->addWidget(rulesIgnoreCommentsCheck_);
    rulesSubLayout->addWidget(rulesStructuredCheck_);
    rulesSubLayout->addWidget(rulesIgnoreRegexEdit_, 1);
    advanced->addWidget(rulesSubRow, 5, 1, 1, 3);
    advanced->addWidget(expandArchivesCheck_, 6, 1, 1, 3);
    advancedWidget_->setVisible(false);
    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QVBoxLayout* sessionAdvancedLayout = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(0);
    sessionAdvancedLayout->addWidget(advancedWidget_);
    sessionAdvancedRow->setVisible(false);

    const auto setCommandIcon = [](QAbstractButton* button, apptheme::IconId iconId) {
        if (!button) return;
        button->setIcon(apptheme::icon(iconId));
        button->setIconSize(QSize(16, 16));
    };
    setCommandIcon(leftButton_, apptheme::IconId::Open);
    setCommandIcon(rightButton_, apptheme::IconId::Open);
    setCommandIcon(startButton_, apptheme::IconId::Reload);
    setCommandIcon(cancelButton_, apptheme::IconId::Cancel);
    setCommandIcon(allButton_, apptheme::IconId::FilterAll);
    setCommandIcon(differencesButton_, apptheme::IconId::FilterDiff);
    setCommandIcon(sameButton_, apptheme::IconId::FilterSame);
    setCommandIcon(structureButton_, apptheme::IconId::Structure);
    setCommandIcon(filtersButton_, apptheme::IconId::Rules);
    setCommandIcon(expandButton_, apptheme::IconId::ExpandAll);
    setCommandIcon(collapseButton_, apptheme::IconId::CollapseAll);
    setCommandIcon(refreshButton_, apptheme::IconId::Reload);
    setCommandIcon(exportButton_, apptheme::IconId::Save);
    setCommandIcon(copyToLeftButton_, apptheme::IconId::CopyLeft);
    setCommandIcon(copyToRightButton_, apptheme::IconId::CopyRight);
    setCommandIcon(syncButton_, apptheme::IconId::Sync);
    for (QPushButton* button : {allButton_, differencesButton_, sameButton_}) {
        button->setProperty("filterPill", true);
    }

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("folderCommandBar"), this);
    controls->setProperty("sessionSection", QStringLiteral("commandBar"));
    controls->setProperty("responsiveCompactWidth", 1040);
    controls->setProperty("responsiveWideWidth", 1360);
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Essential, text("取消"));
    controls->addButton(allButton_, ResponsiveCommandBar::Essential);
    controls->addButton(differencesButton_, ResponsiveCommandBar::Essential);
    controls->addButton(sameButton_, ResponsiveCommandBar::Essential);
    pairedResults_->attachNav(controls);
    controls->addButton(structureButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(contentCompareButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary, text("规则"));
    controls->addButton(filtersButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(expandButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(collapseButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(refreshButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(copyToLeftButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(copyToRightButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(syncButton_, ResponsiveCommandBar::WideOnly);

    pairedResults_->setProperty("sessionSection", QStringLiteral("content"));
    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->verticalHeader()->setDefaultSectionSize(22);
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, 82);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->setColumnWidth(2, 92);
        view->setColumnWidth(3, 92);
        view->setColumnWidth(4, 140);
        view->setColumnWidth(5, 140);
        view->setColumnWidth(6, 104);
        view->setColumnWidth(7, 150);
    }

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathContent, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(breadcrumbBar_);
    sessionContentLayout->addWidget(syncPanel_);
    sessionContentLayout->addWidget(pairedResults_);
    sessionContentLayout->addWidget(logView_);

    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    initShellMenus(shell, menus);
    layout->addWidget(shell, 1);

    for (auto* edit : {leftEdit_, rightEdit_, includeEdit_, excludeEdit_, rulesIgnoreRegexEdit_})
        connect(edit, &QLineEdit::textChanged, this, &FolderCompareDialog::inputsChanged);
    for (auto* edit : {includeEdit_, excludeEdit_, rulesIgnoreRegexEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!busy() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
                startCompare();
            }
        });
    }
    for (auto* box : {exactCheck_, hiddenCheck_, emptyDirsCheck_, modifiedTimeCheck_,
                      ignoreDstCheck_, rulesCompareCheck_, rulesIgnoreWsCheck_,
                      rulesIgnoreCaseCheck_, rulesIgnoreEolCheck_, rulesIgnoreCommentsCheck_,
                      rulesStructuredCheck_, expandArchivesCheck_, syncBackupCheck_}) {
        connect(box, &QCheckBox::toggled, this, [this, box](bool) {
            emit inputsChanged();
            if (box != syncBackupCheck_ && !busy() && !entries_.isEmpty()
                && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
                startCompare();
            }
        });
    }
    connect(rulesCompareCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        const bool enableSub = checked && !busy();
        for (QCheckBox* sub : {rulesIgnoreWsCheck_, rulesIgnoreCaseCheck_,
                               rulesIgnoreEolCheck_, rulesIgnoreCommentsCheck_,
                               rulesStructuredCheck_}) {
            if (sub) sub->setEnabled(enableSub);
        }
        if (rulesIgnoreRegexEdit_) rulesIgnoreRegexEdit_->setEnabled(enableSub);
    });
    connect(syncBackupCheck_, &QCheckBox::toggled, this, [this]() {
        if (syncPanel_->isVisible()) updateSyncPreview();
    });
    connect(modifiedTimeToleranceSpin_, &QSpinBox::valueChanged, this, [this]() {
        model_->setTimestampToleranceMs(syncToleranceMs());
        if (syncPanel_->isVisible()) updateSyncPreview();
        emit inputsChanged();
    });
    connect(filterBar_, &FolderFilterBar::filterTextChanged, this, [this](const QString& pattern) {
        model_->setQuickFilter(pattern);
        pairedResults_->refreshNavigation();
        if (!entries_.isEmpty()) {
            statusLabel_->setText(text("当前显示 %1 / %2 个结果。")
                                      .arg(model_->visibleFileCount()).arg(entries_.size()));
        }
    });
    connect(filterBar_, &FolderFilterBar::excludePresetRequested, this, [this](const QString& preset) {
        if (busy()) return;
        excludeEdit_->setText(preset);
        if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) startCompare();
    });
    connect(filterBar_, &FolderFilterBar::includePresetRequested, this, [this](const QString& preset) {
        if (busy()) return;
        includeEdit_->setText(preset);
        if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) startCompare();
    });
    connect(filterBar_, &FolderFilterBar::clearRulesRequested, this, [this]() {
        if (busy()) return;
        includeEdit_->setText(text("*"));
        excludeEdit_->clear();
        if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) startCompare();
    });
    connect(touchButton_, &QPushButton::clicked, this, &FolderCompareDialog::touchSelected);
    connect(leftButton_, &QPushButton::clicked, this, &FolderCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &FolderCompareDialog::browseRight);
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(startButton_, &QPushButton::clicked, recompareAction_, &QAction::trigger);
    connect(cancelButton_, &QPushButton::clicked, cancelAction_, &QAction::trigger);
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &FolderCompareDialog::applyFilter);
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
    connect(refreshButton_, &QPushButton::clicked, this, &FolderCompareDialog::startCompare);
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
        if (cur.isValid() && model_->toggleDirectory(cur.row())) {
            pairedResults_->refreshNavigation();
        }
    });
    auto* deleteSc = new QShortcut(QKeySequence(Qt::Key_Delete), pairedResults_);
    deleteSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(deleteSc, &QShortcut::activated, this, [this]() {
        if (busy()) return;
        QWidget* focus = QApplication::focusWidget();
        const bool rightFocus = focus
            && (focus == pairedResults_->rightView()
                || pairedResults_->rightView()->isAncestorOf(focus));
        if (rightFocus) deleteSelectedRight();
        else deleteSelectedLeft();
    });
    auto* copyRightSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Right")), this);
    copyRightSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copyRightSc, &QShortcut::activated, this, &FolderCompareDialog::copyRightSide);
    auto* copyLeftSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Left")), this);
    copyLeftSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copyLeftSc, &QShortcut::activated, this, &FolderCompareDialog::copyLeftSide);
    auto* renameF2Sc = new QShortcut(QKeySequence(Qt::Key_F2), pairedResults_);
    renameF2Sc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(renameF2Sc, &QShortcut::activated, this, [this]() {
        if (busy() || !table_->selectionModel()) return;
        QWidget* focus = QApplication::focusWidget();
        const bool rightFocus = focus
            && (focus == pairedResults_->rightView()
                || pairedResults_->rightView()->isAncestorOf(focus));
        if (selectedIndices().size() > 1) {
            renameSelected(rightFocus);
            return;
        }
        const QModelIndex cur = rightFocus
            ? pairedResults_->rightView()->currentIndex()
            : table_->currentIndex();
        if (cur.isValid()) {
            beginInlineRename(cur.row(), rightFocus);
        }
    });
    auto* upBaseSc = new QShortcut(QKeySequence(QStringLiteral("Alt+Up")), this);
    upBaseSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(upBaseSc, &QShortcut::activated, this, &FolderCompareDialog::navigateParentBase);
    installCrossSideDragDrop();
    connect(exportButton_, &QPushButton::clicked, this, &FolderCompareDialog::exportReport);
    connect(copyToLeftButton_, &QPushButton::clicked, this, &FolderCompareDialog::copyLeftSide);
    connect(copyToRightButton_, &QPushButton::clicked, this, &FolderCompareDialog::copyRightSide);
    connect(moveToLeftButton_, &QPushButton::clicked, this, &FolderCompareDialog::moveLeftSide);
    connect(moveToRightButton_, &QPushButton::clicked, this, &FolderCompareDialog::moveRightSide);
    connect(deleteLeftButton_, &QPushButton::clicked, this, &FolderCompareDialog::deleteSelectedLeft);
    connect(deleteRightButton_, &QPushButton::clicked, this, &FolderCompareDialog::deleteSelectedRight);
    connect(renameLeftButton_, &QPushButton::clicked, this, &FolderCompareDialog::renameSelectedLeft);
    connect(renameRightButton_, &QPushButton::clicked, this, &FolderCompareDialog::renameSelectedRight);
    connect(pauseOperationsButton_, &QPushButton::clicked, this, &FolderCompareDialog::togglePause);
    connect(retryOperationsButton_, &QPushButton::clicked, this, &FolderCompareDialog::retryOperations);
    connect(resumeOperationsButton_, &QPushButton::clicked, this, &FolderCompareDialog::resumeOperations);
    connect(discardRecoveryButton_, &QPushButton::clicked, this, &FolderCompareDialog::discardOperationRecovery);
    connect(syncButton_, &QPushButton::clicked, this, &FolderCompareDialog::syncSuggested);
    connect(syncOperationCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &FolderCompareDialog::updateSyncPreview);
    connect(syncAcceptButton_, &QPushButton::clicked, this, &FolderCompareDialog::acceptSyncPreview);
    connect(syncCancelPreviewButton_, &QPushButton::clicked, this, &FolderCompareDialog::cancelSyncPreview);
    connect(syncNowButton_, &QPushButton::clicked, this, &FolderCompareDialog::executeSyncPreview);
    connect(contentCompareButton_, &QPushButton::clicked, this, [this](bool checked) {
        if (exactCheck_->isChecked() != checked) {
            exactCheck_->setChecked(checked);
        }
        if (!leftRoot_.isEmpty() && !rightRoot_.isEmpty() && !busy()) {
            startCompare();
        }
    });
    connect(exactCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        if (contentCompareButton_ && contentCompareButton_->isChecked() != checked) {
            contentCompareButton_->setChecked(checked);
        }
    });
    connect(modifiedTimeToleranceSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        model_->setTimestampToleranceMs(syncToleranceMs());
        if (statusSpine_) statusSpine_->update();
        if (syncPanel_->isVisible()) updateSyncPreview();
    });
    connect(ignoreDstCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        model_->setIgnoreDstHour(checked);
        if (statusSpine_) statusSpine_->update();
        if (syncPanel_->isVisible()) updateSyncPreview();
    });
    connect(advancedButton_, &QToolButton::toggled, this, [this](bool checked) {
        advancedWidget_->setVisible(checked);
        if (QWidget* advancedRow = advancedWidget_->parentWidget()) {
            advancedRow->setVisible(checked);
        }
        advancedButton_->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    });
    connect(table_->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &FolderCompareDialog::updateCopyButtons);
    connect(pairedResults_, &PairedResultView::rowActivated,
            this, &FolderCompareDialog::openSelectedFile);
    pairedResults_->setMenuHook([this](QMenu& menu, int row, int viewSide) {
        populateContextMenu(menu, row, viewSide);
    });
    workflowux::configureExport(exportButton_, text("当前筛选后可见的文件夹结果"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView(), statusSpine_});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                startButton_, cancelButton_, advancedButton_, filterCombo_,
                                exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

FolderCompareDialog::~FolderCompareDialog()
{
    if (snapshotTaskHost_) snapshotTaskHost_->cancelAndWait();
    if (compareTaskHost_) compareTaskHost_->cancelAndWait();
    if (operationPause_) operationPause_->cancel();
    if (operationTaskHost_) operationTaskHost_->cancelAndWait();
}

void FolderCompareDialog::browseLeft()
{
    const QString path = QFileDialog::getExistingDirectory(this, text("选择左侧文件夹 A"));
    if (!path.isEmpty() && !busy()) {
        setInputPath(false, path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void FolderCompareDialog::browseRight()
{
    const QString path = QFileDialog::getExistingDirectory(this, text("选择右侧文件夹 B"));
    if (!path.isEmpty() && !busy()) {
        setInputPath(true, path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void FolderCompareDialog::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    includeEdit_->setEnabled(!running);
    excludeEdit_->setEnabled(!running);
    exactCheck_->setEnabled(!running);
    hiddenCheck_->setEnabled(!running);
    emptyDirsCheck_->setEnabled(!running);
    modifiedTimeCheck_->setEnabled(!running);
    ignoreDstCheck_->setEnabled(!running);
    rulesCompareCheck_->setEnabled(!running);
    const bool enableRulesSub = !running && rulesCompareCheck_->isChecked();
    for (QCheckBox* sub : {rulesIgnoreWsCheck_, rulesIgnoreCaseCheck_,
                           rulesIgnoreEolCheck_, rulesIgnoreCommentsCheck_,
                           rulesStructuredCheck_}) {
        if (sub) sub->setEnabled(enableRulesSub);
    }
    if (rulesIgnoreRegexEdit_) rulesIgnoreRegexEdit_->setEnabled(enableRulesSub);
    if (refreshSelectedAction_) refreshSelectedAction_->setEnabled(!running && !entries_.isEmpty());
    if (exportCascadeHtmlAction_) exportCascadeHtmlAction_->setEnabled(!running && !entries_.isEmpty());
    if (exportFolderPatchAction_) exportFolderPatchAction_->setEnabled(!running && !entries_.isEmpty());
    expandArchivesCheck_->setEnabled(!running);
    if (syncBackupCheck_) syncBackupCheck_->setEnabled(!running);
    if (filterBar_) filterBar_->setControlsEnabled(!running);
    if (touchButton_) touchButton_->setEnabled(!running && !entries_.isEmpty());
    modifiedTimeToleranceSpin_->setEnabled(!running);
    recompareAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    filterCombo_->setEnabled(!running && !entries_.isEmpty());
    for (QAction* action : filterActions_) action->setEnabled(!running && !entries_.isEmpty());
    for (QPushButton* button : {structureButton_, filtersButton_, expandButton_,
                                collapseButton_, refreshButton_}) {
        button->setEnabled(!running && (button == filtersButton_
                                        || button == structureButton_
                                        || !entries_.isEmpty()));
    }
    exportButton_->setEnabled(!running && !entries_.isEmpty());
    if (printPreviewAction_) printPreviewAction_->setEnabled(canPrint());
    if (exportPdfAction_) exportPdfAction_->setEnabled(canPrint());
    syncOperationCombo_->setEnabled(!running);
    syncAcceptButton_->setEnabled(!running && !syncPreviewPlan_.operations.isEmpty());
    syncCancelPreviewButton_->setEnabled(!running);
    syncNowButton_->setEnabled(!running && syncPreviewAccepted_
                               && !syncPreviewPlan_.operations.isEmpty());
    pauseOperationsButton_->setEnabled(running && operationTaskHost_ && operationTaskHost_->isRunning());
    retryOperationsButton_->setEnabled(false);
    resumeOperationsButton_->setEnabled(false);
    discardRecoveryButton_->setEnabled(false);
    if (running) {
        for (QPushButton* button : {copyToLeftButton_, copyToRightButton_,
                                    moveToLeftButton_, moveToRightButton_,
                                    deleteLeftButton_, deleteRightButton_,
                                    renameLeftButton_, renameRightButton_}) {
            button->setEnabled(false);
        }
        syncButton_->setEnabled(false);
    } else {
        updateCopyButtons();
    }
    emit busyChanged();
}
