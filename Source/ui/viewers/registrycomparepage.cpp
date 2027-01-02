#include "registrycomparepage.h"
#include "registrycomparepage_model.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "emptystateoverlay.h"
#include "formatregistry.h"
#include "printbus.h"
#include "registryreport.h"
#include "regsnapshot.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "toastwidget.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QBrush>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include "toggleswitch.h"
#include "i18n.h"
#include <QCheckBox>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>


RegistryComparePage::RegistryComparePage(const QString& leftPath,
                                             const QString& rightPath,
                                             QWidget* parent,
                                             const workflowux::AppMenus& menus)
    : QWidget(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      quickFilterEdit_(new QLineEdit(this)),
      ignoreCaseCheck_(new ToggleSwitch(i18n::tr("忽略注册表值大小写"), this)),
      ignoreWhitespaceCheck_(new ToggleSwitch(i18n::tr("忽略注册表值空白差异"), this)),
      leftButton_(new QPushButton(i18n::tr("浏览..."), this)),
      rightButton_(new QPushButton(i18n::tr("浏览..."), this)),
      leftLiveButton_(new QPushButton(i18n::tr("本机键"), this)),
      rightLiveButton_(new QPushButton(i18n::tr("本机键"), this)),
      startButton_(new QPushButton(i18n::tr("重新比较"), this)),
      cancelButton_(new QPushButton(i18n::tr("取消"), this)),
      exportButton_(new QPushButton(i18n::tr("导出 CSV"), this)),
      exportPatchButton_(new QPushButton(i18n::tr("导出 .reg 补丁"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      advancedButton_(new QToolButton(this)),
      allButton_(new QToolButton(this)),
      differencesButton_(new QToolButton(this)),
      sameButton_(new QToolButton(this)),
      treeViewButton_(new QToolButton(this)),
      expandAllButton_(new QToolButton(this)),
      collapseAllButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      startAction_(new QAction(i18n::tr("重新比较"), this)),
      cancelAction_(new QAction(i18n::tr("取消"), this)),
      leftBrowseAction_(new QAction(i18n::tr("选择左侧注册表导出..."), this)),
      rightBrowseAction_(new QAction(i18n::tr("选择右侧注册表导出..."), this)),
      exportAction_(new QAction(i18n::tr("导出 CSV..."), this)),
      exportPatchAction_(new QAction(i18n::tr("导出 .reg 补丁..."), this)),
      advancedAction_(new QAction(i18n::tr("高级规则"), this)),
      advancedWidget_(new QWidget(this)),
      pairedResults_(new PairedResultView(this)),
      treeView_(new QTreeView(this)),
      table_(0),
      model_(new RegistryResultModel(this)),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      restoring_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        i18n::tr("请选择左右两个 .reg 注册表导出文件。"), this);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    connect(startAction_, &QAction::triggered, this, &RegistryComparePage::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &RegistryComparePage::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &RegistryComparePage::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &RegistryComparePage::browseRight);
    connect(exportAction_, &QAction::triggered, this, &RegistryComparePage::exportReport);
    connect(exportPatchAction_, &QAction::triggered, this, &RegistryComparePage::exportPatch);
    connect(advancedAction_, &QAction::triggered, advancedButton_, &QToolButton::click);
    qRegisterMetaType<registrycompare::RegistryCompareResult>(
        "registrycompare::RegistryCompareResult");
    setWindowTitle(i18n::tr("注册表导出比较"));
    resize(1150, 700);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);
    leftEdit_->setObjectName(QStringLiteral("registryLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("registryRightPath"));
    quickFilterEdit_->setObjectName(QStringLiteral("registryQuickFilter"));
    quickFilterEdit_->setPlaceholderText(i18n::tr("筛选键路径或值..."));
    quickFilterEdit_->setClearButtonEnabled(true);
    quickFilterEdit_->setMinimumWidth(64);
    quickFilterEdit_->setMaximumWidth(132);
    quickFilterEdit_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    leftButton_->setObjectName(QStringLiteral("registryLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("registryRightBrowse"));
    leftLiveButton_->setObjectName(QStringLiteral("registryLeftLiveButton"));
    rightLiveButton_->setObjectName(QStringLiteral("registryRightLiveButton"));
    leftLiveButton_->setProperty("compactAction", true);
    rightLiveButton_->setProperty("compactAction", true);
    const QString liveTip = i18n::tr("以只读方式抓取 Windows 本机注册表子树快照（绝不写入系统注册表）。");
    leftLiveButton_->setToolTip(liveTip);
    rightLiveButton_->setToolTip(liveTip);
    ignoreCaseCheck_->setObjectName(QStringLiteral("registryIgnoreCase"));
    ignoreWhitespaceCheck_->setObjectName(QStringLiteral("registryIgnoreWhitespace"));
    startButton_->setObjectName(QStringLiteral("registryStartButton"));
    cancelButton_->setObjectName(QStringLiteral("registryCancelButton"));
    exportButton_->setObjectName(QStringLiteral("registryExportButton"));
    exportPatchButton_->setObjectName(QStringLiteral("registryExportPatchButton"));
    progressBar_->setObjectName(QStringLiteral("registryProgress"));
    statusLabel_->setObjectName(QStringLiteral("registryStatus"));
    advancedButton_->setObjectName(QStringLiteral("registryAdvancedToggle"));
    advancedButton_->setCheckable(true);
    workflowux::setDisclosureButton(advancedButton_, false, i18n::tr("规则"));
    const QList<QPair<QToolButton*, QPair<QString, QString>>> taskButtons = {
        {allButton_, {QStringLiteral("registryAll"), i18n::tr("全部")}},
        {differencesButton_, {QStringLiteral("registryDifferences"), i18n::tr("差异")}},
        {sameButton_, {QStringLiteral("registrySame"), i18n::tr("相同")}},
        {swapButton_, {QStringLiteral("registrySwap"), i18n::tr("交换")}}
    };
    for (const auto& taskButton : taskButtons) {
        taskButton.first->setObjectName(taskButton.second.first);
        taskButton.first->setText(taskButton.second.second);
        taskButton.first->setToolButtonStyle(Qt::ToolButtonTextOnly);
    }
    allButton_->setCheckable(true);
    differencesButton_->setCheckable(true);
    sameButton_->setCheckable(true);
    allButton_->setChecked(true);
    treeViewButton_->setObjectName(QStringLiteral("registryTreeViewButton"));
    treeViewButton_->setText(i18n::tr("树形"));
    treeViewButton_->setIcon(apptheme::icon(apptheme::IconId::Structure));
    treeViewButton_->setCheckable(true);
    treeViewButton_->setChecked(true);
    expandAllButton_->setObjectName(QStringLiteral("registryExpandAll"));
    expandAllButton_->setText(i18n::tr("展开"));
    expandAllButton_->setProperty("filterPill", true);
    collapseAllButton_->setObjectName(QStringLiteral("registryCollapseAll"));
    collapseAllButton_->setText(i18n::tr("折叠"));
    collapseAllButton_->setProperty("filterPill", true);
    for (QToolButton* pill : {allButton_, differencesButton_, sameButton_, treeViewButton_}) {
        pill->setProperty("filterPill", true);
    }
    advancedWidget_->setObjectName(QStringLiteral("registryAdvancedOptions"));
    pairedResults_->setObjectName(QStringLiteral("registryPairedResults"));
    pairedResults_->setSideTitles(i18n::tr("左侧注册表 A"), i18n::tr("右侧注册表 B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("registryResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("registryRightResults"));
    startButton_->setProperty("primaryAction", false);
    startButton_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    cancelButton_->setProperty("dangerAction", true);
    cancelButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    swapButton_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    swapButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advancedButton_->setIcon(apptheme::icon(apptheme::IconId::Rules));
    advancedButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    statusLabel_->setProperty("statusRole", true);
    model_->setObjectName(QStringLiteral("registryResultsModel"));
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 2, 3, 6}, {4, 5});
    pairedResults_->setSplitRatio(68, 32);
    progressBar_->setRange(0, 1000);

    QGridLayout* inputs = new QGridLayout;
    inputs->setContentsMargins(0, 0, 0, 0);
    inputs->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(i18n::tr("A"), this);
    QLabel* rightPathLabel = new QLabel(i18n::tr("B"), this);
    leftPathLabel->setObjectName(QStringLiteral("registryLeftPathLabel"));
    rightPathLabel->setObjectName(QStringLiteral("registryRightPathLabel"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   i18n::tr("左侧注册表导出路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   i18n::tr("右侧注册表导出路径"));
    inputs->addWidget(leftPathLabel, 0, 0);
    inputs->addWidget(leftEdit_, 0, 1);
    inputs->addWidget(leftButton_, 0, 2);
    inputs->addWidget(leftLiveButton_, 0, 3);
    inputs->addWidget(rightPathLabel, 0, 4);
    inputs->addWidget(rightEdit_, 0, 5);
    inputs->addWidget(rightButton_, 0, 6);
    inputs->addWidget(rightLiveButton_, 0, 7);
    inputs->setColumnStretch(1, 1);
    inputs->setColumnStretch(5, 1);
    QWidget* pathsWidget = new QWidget(this);
    pathsWidget->setLayout(inputs);

    auto* advLay = new QVBoxLayout(advancedWidget_);
    advLay->setContentsMargins(0, 0, 0, 0);
    advLay->addWidget(SessionRulesDialog::createGroupCard(
        i18n::tr("值内容比对选项"), {ignoreCaseCheck_, ignoreWhitespaceCheck_}, advancedWidget_));
    rulesDialog_ = new SessionRulesDialog(i18n::tr("注册表比较规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("registryRulesDialog"));
    rulesDialog_->addTab(i18n::tr("比对选项"), advancedWidget_);
    rulesDialog_->setApplyHandler([this]() {
        notifyInputsChanged();
        if (!busy() && !restoring_ && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    });
    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->setVisible(false);

    allButton_->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    differencesButton_->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    sameButton_->setIcon(apptheme::icon(apptheme::IconId::FilterSame));
    swapButton_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    startButton_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    cancelButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    exportButton_->setIcon(apptheme::icon(apptheme::IconId::Save));
    exportPatchButton_->setIcon(apptheme::icon(apptheme::IconId::Save));
    for (QToolButton* tb : {allButton_, differencesButton_, sameButton_, treeViewButton_, swapButton_}) {
        tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tb->setIconSize(QSize(14, 14));
    }
    for (QPushButton* pb : {startButton_, cancelButton_, exportButton_, exportPatchButton_}) pb->setIconSize(QSize(14, 14));

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("registryCommandBar"), this);
    auto* filterSeg = new SegmentedGroup(this);
    filterSeg->setObjectName(QStringLiteral("registryFilterSegment"));
    filterSeg->setButtons({allButton_, differencesButton_, sameButton_});
    controls->addWidget(filterSeg);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary, i18n::tr("规则"));
    controls->addButton(treeViewButton_, ResponsiveCommandBar::Secondary, i18n::tr("树形"));
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    pairedResults_->attachNav(controls);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary, i18n::tr("交换"));
    controls->addButton(exportPatchButton_, ResponsiveCommandBar::Secondary, i18n::tr("导出补丁"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, i18n::tr("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(startButton_, cancelButton_, false);
    controls->addButton(exportButton_, ResponsiveCommandBar::OverflowOnly);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addAuxiliaryWidget(quickFilterEdit_, ResponsiveCommandBar::Secondary);
    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        const QFontMetrics regFm(view->font());
        const int regStatusW = qMax(80, regFm.horizontalAdvance(i18n::tr("仅右侧")) + 24);
        const int regTypeW = qMax(136, regFm.horizontalAdvance(QStringLiteral("REG_EXPAND_SZ")) + 24);
        const int regDetailW = qMax(132, regFm.horizontalAdvance(i18n::tr("类型和数据已修改")) + 26);
        view->verticalHeader()->setDefaultSectionSize(26);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, regStatusW);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
        view->setColumnWidth(2, regTypeW);
        view->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
        view->setColumnWidth(3, 240);
        view->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Interactive);
        view->setColumnWidth(4, regTypeW);
        view->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Fixed);
        view->setColumnWidth(6, regDetailW);
    }
    pairedResults_->persistLayout(QStringLiteral("registry"));
    pairedResults_->setEmptyOverlayEnabled(false);
    pairedResults_->setMenuHook([this](QMenu& menu, int row, int) {
        const QString keyCol = model_->index(row, 1).data(Qt::DisplayRole).toString();
        const QString leftVal = model_->index(row, 3).data(Qt::DisplayRole).toString();
        const QString rightVal = model_->index(row, 5).data(Qt::DisplayRole).toString();
        QAction* copyKey = menu.addAction(i18n::tr("复制注册表键路径"));
        connect(copyKey, &QAction::triggered, this, [this, keyCol]() {
            if (QClipboard* cb = QApplication::clipboard()) {
                cb->setText(keyCol);
                ToastWidget::showToast(this, i18n::tr("已复制注册表键路径到剪贴板"));
            }
        });
        QAction* copyVals = menu.addAction(i18n::tr("复制左右值对照"));
        connect(copyVals, &QAction::triggered, this, [this, keyCol, leftVal, rightVal]() {
            if (QClipboard* cb = QApplication::clipboard()) {
                cb->setText(QStringLiteral("%1\t%2\t%3").arg(keyCol, leftVal, rightVal));
                ToastWidget::showToast(this, i18n::tr("已复制注册表值对照到剪贴板"));
            }
        });
        if (exportPatchButton_->isEnabled()) {
            menu.addAction(exportPatchAction_);
        }
        if (QFileInfo::exists(inputPath(false))) {
            QAction* revealLeft = menu.addAction(i18n::tr("在资源管理器中显示左侧 .reg 文件"));
            connect(revealLeft, &QAction::triggered, this, [this]() { workflowux::revealInExplorer(inputPath(false)); });
        }
        if (QFileInfo::exists(inputPath(true))) {
            QAction* revealRight = menu.addAction(i18n::tr("在资源管理器中显示右侧 .reg 文件"));
            connect(revealRight, &QAction::triggered, this, [this]() { workflowux::revealInExplorer(inputPath(true)); });
        }
    });
    initTreeView();
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    auto* treeBar = new QWidget(sessionContent);
    treeBar->setObjectName(QStringLiteral("registryTreeActionBar"));
    treeBar->setProperty("flatActionBar", true);
    auto* treeBarLay = new QHBoxLayout(treeBar);
    treeBarLay->setContentsMargins(6, 2, 6, 2);
    treeBarLay->setSpacing(6);
    auto* treeBarHint = new QLabel(i18n::tr("注册表键树视图"), treeBar);
    treeBarHint->setProperty("paneHeader", true);
    treeBarLay->addWidget(treeBarHint);
    treeBarLay->addWidget(expandAllButton_);
    treeBarLay->addWidget(collapseAllButton_);
    treeBarLay->addStretch(1);
    treeBar->setMinimumHeight(26);
    treeBar->setVisible(treeViewButton_->isChecked());
    pairedResults_->setVisible(!treeViewButton_->isChecked());
    treeView_->setVisible(treeViewButton_->isChecked());
    sessionContentLayout->addWidget(treeBar);
    sessionContentLayout->addWidget(treeView_, 1);
    sessionContentLayout->addWidget(pairedResults_, 1);

    emptyOverlay_ = new EmptyStateOverlay(sessionContent);
    emptyOverlay_->setIcon(apptheme::IconId::RegistryCompare);
    emptyOverlay_->setTitle(i18n::tr("开始注册表比较"));
    emptyOverlay_->setDescription(i18n::tr("拖入两个 .reg 导出文件或抓取本机注册表只读快照，对比键/值差异并导出 .reg 补丁"));
    emptyOverlay_->setAction(i18n::tr("选择左侧 .reg 文件"), [this]() { browseLeft(); });
    emptyOverlay_->attachTo(sessionContent);

    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(focusFilterSc, QStringLiteral("find"), QKeySequence::Find);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (quickFilterEdit_) {
            quickFilterEdit_->setFocus(Qt::ShortcutFocusReason);
            quickFilterEdit_->selectAll();
        }
    });

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    viewAllAction_ = new QAction(i18n::tr("显示全部项"), this);
    viewDiffsAction_ = new QAction(i18n::tr("仅显示差异项"), this);
    viewSameAction_ = new QAction(i18n::tr("仅显示相同项"), this);
    auto* regFilterGroup = new QActionGroup(this);
    regFilterGroup->setExclusive(true);
    for (QAction* a : {viewAllAction_, viewDiffsAction_, viewSameAction_}) {
        a->setCheckable(true);
        regFilterGroup->addAction(a);
    }
    viewAllAction_->setChecked(true);
    connect(viewAllAction_, &QAction::triggered, allButton_, &QToolButton::click);
    connect(viewDiffsAction_, &QAction::triggered, differencesButton_, &QToolButton::click);
    connect(viewSameAction_, &QAction::triggered, sameButton_, &QToolButton::click);

    treeViewAction_ = new QAction(i18n::tr("注册表键树视图"), this);
    treeViewAction_->setCheckable(true);
    treeViewAction_->setChecked(treeViewButton_->isChecked());
    connect(treeViewAction_, &QAction::toggled, treeViewButton_, &QToolButton::setChecked);
    connect(treeViewButton_, &QToolButton::toggled, this, [this, treeBar](bool treeMode) {
        pairedResults_->setVisible(!treeMode);
        treeBar->setVisible(treeMode);
        treeView_->setVisible(treeMode);
        if (treeViewAction_ && treeViewAction_->isChecked() != treeMode) {
            QSignalBlocker b(treeViewAction_);
            treeViewAction_->setChecked(treeMode);
        }
        if (treeMode) rebuildTreeView();
    });
    expandAllAction_ = new QAction(i18n::tr("展开全部注册表键"), this);
    collapseAllAction_ = new QAction(i18n::tr("折叠全部注册表键"), this);
    connect(expandAllAction_, &QAction::triggered, this, &RegistryComparePage::expandTreeSafely);
    connect(collapseAllAction_, &QAction::triggered, treeView_, &QTreeView::collapseAll);
    connect(expandAllButton_, &QToolButton::clicked, this, &RegistryComparePage::expandTreeSafely);
    connect(collapseAllButton_, &QToolButton::clicked, treeView_, &QTreeView::collapseAll);

    auto* copyKeyAct = new QAction(i18n::tr("复制注册表键路径"), this);
    connect(copyKeyAct, &QAction::triggered, this, [this]() { copyCurrentSelection(true); });
    auto* copyValsAct = new QAction(i18n::tr("复制左右值对照"), this);
    connect(copyValsAct, &QAction::triggered, this, [this]() { copyCurrentSelection(false); });
    auto* searchFilterAct = new QAction(i18n::tr("筛选键或值 (Ctrl+F)"), this);
    connect(searchFilterAct, &QAction::triggered, this, [this]() {
        if (quickFilterEdit_) {
            quickFilterEdit_->setFocus(Qt::ShortcutFocusReason);
            quickFilterEdit_->selectAll();
        }
    });
    auto* prevDiffAct = new QAction(i18n::tr("上一处差异 (F7)"), this);
    connect(prevDiffAct, &QAction::triggered, this, [this]() {
        if (auto* btn = pairedResults_->findChild<QPushButton*>(QStringLiteral("pairedPreviousDifference"))) {
            if (btn->isEnabled()) btn->click();
        }
    });
    auto* nextDiffAct = new QAction(i18n::tr("下一处差异 (F8)"), this);
    connect(nextDiffAct, &QAction::triggered, this, [this]() {
        if (auto* btn = pairedResults_->findChild<QPushButton*>(QStringLiteral("pairedNextDifference"))) {
            if (btn->isEnabled()) btn->click();
        }
    });

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, startAction_}, {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_}, {QString(), nullptr, rightBrowseAction_}, {QString(), nullptr, exportAction_}, {QString(), nullptr, exportPatchAction_}};
    shellCommands.edit = {{QString(), nullptr, copyKeyAct}, {QString(), nullptr, copyValsAct}};
    shellCommands.search = {{QString(), nullptr, searchFilterAct}, {QString(), nullptr, nullptr}, {QString(), nullptr, prevDiffAct}, {QString(), nullptr, nextDiffAct}};
    shellCommands.view = {{QString(), nullptr, viewAllAction_},
                          {QString(), nullptr, viewDiffsAction_},
                          {QString(), nullptr, viewSameAction_},
                          {QString(), nullptr, nullptr},
                          {QString(), nullptr, treeViewAction_},
                          {QString(), nullptr, expandAllAction_},
                          {QString(), nullptr, collapseAllAction_}};
    shellCommands.tools = {{QString(), nullptr, advancedAction_}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        i18n::tr("注册表导出比较"), shellCommands, menus);
    layout->addWidget(shell, 1);
    workflowux::setShellAction(differencesButton_, workflowux::ShellDifferences);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    connect(leftEdit_, &QLineEdit::textChanged, this, &RegistryComparePage::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &RegistryComparePage::notifyInputsChanged);
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this, &RegistryComparePage::notifyInputsChanged);
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this, &RegistryComparePage::notifyInputsChanged);
    connect(leftButton_, &QPushButton::clicked, this, &RegistryComparePage::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &RegistryComparePage::browseRight);
    connect(leftLiveButton_, &QPushButton::clicked, this, [this]() { promptLiveKey(false); });
    connect(rightLiveButton_, &QPushButton::clicked, this, [this]() { promptLiveKey(true); });
    connect(startButton_, &QPushButton::clicked, this, &RegistryComparePage::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &RegistryComparePage::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &RegistryComparePage::exportReport);
    connect(exportPatchButton_, &QPushButton::clicked, this, &RegistryComparePage::exportPatch);
    connect(swapButton_, &QToolButton::clicked, this, &RegistryComparePage::swapSides);
    auto* filterDebounce = new QTimer(this);
    filterDebounce->setSingleShot(true);
    filterDebounce->setInterval(150);
    connect(filterDebounce, &QTimer::timeout, this, &RegistryComparePage::populateTable);
    connect(quickFilterEdit_, &QLineEdit::textChanged, this, [this, filterDebounce](const QString&) {
        if (!quickFilterEdit_->hasFocus() || model_->rowCount() <= 1000) {
            filterDebounce->stop();
            populateTable();
        } else {
            filterDebounce->start();
        }
    });
    auto setRegistryFilter = [this](int mode) {
        filterMode_ = mode;
        allButton_->setChecked(mode == 0);
        differencesButton_->setChecked(mode == 1);
        sameButton_->setChecked(mode == 2);
        if (viewAllAction_) { QSignalBlocker b(viewAllAction_); viewAllAction_->setChecked(mode == 0); }
        if (viewDiffsAction_) { QSignalBlocker b(viewDiffsAction_); viewDiffsAction_->setChecked(mode == 1); }
        if (viewSameAction_) { QSignalBlocker b(viewSameAction_); viewSameAction_->setChecked(mode == 2); }
        populateTable();
    };
    connect(allButton_, &QToolButton::clicked, this, [setRegistryFilter]() { setRegistryFilter(0); });
    connect(differencesButton_, &QToolButton::clicked, this, [setRegistryFilter]() { setRegistryFilter(1); });
    connect(sameButton_, &QToolButton::clicked, this, [setRegistryFilter]() { setRegistryFilter(2); });
    connect(advancedButton_, &QToolButton::toggled, this, [this](bool checked) {
        workflowux::setDisclosureButton(advancedButton_, checked);
        if (!rulesDialog_) return;
        if (checked) rulesDialog_->openRules();
        else if (rulesDialog_->isVisible()) rulesDialog_->reject();
    });
    connect(rulesDialog_, &QDialog::finished, this, [this](int) {
        if (advancedButton_ && advancedButton_->isChecked()) advancedButton_->setChecked(false);
    });
    workflowux::configureExport(exportButton_, i18n::tr("当前保留的注册表差异"));
    workflowux::installStandardShortcuts(
        this, startButton_, cancelButton_, nullptr, nullptr,
        [this]() {
            if (quickFilterEdit_ && quickFilterEdit_->hasFocus()) {
                if (!quickFilterEdit_->text().isEmpty()) {
                    quickFilterEdit_->clear();
                }
                QWidget* target = (treeView_ && treeView_->isVisible())
                    ? static_cast<QWidget*>(treeView_)
                    : static_cast<QWidget*>(pairedResults_->leftView());
                if (target) target->setFocus(Qt::ShortcutFocusReason);
                return true;
            }
            return false;
        });
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView(), treeView_});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                differencesButton_, swapButton_,
                                advancedButton_, startButton_, cancelButton_,
                                exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

RegistryComparePage::~RegistryComparePage()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

bool RegistryComparePage::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void RegistryComparePage::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

bool RegistryComparePage::canRecompare() const
{
    return !busy();
}

void RegistryComparePage::recompare()
{
    if (canRecompare()) startCompare();
}

QString RegistryComparePage::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void RegistryComparePage::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

bool RegistryComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(i18n::tr("注册表比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void RegistryComparePage::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> RegistryComparePage::dropSide(const QPoint& globalPos) const
{
    if (treeView_ && treeView_->isVisible()
        && treeView_->rect().contains(treeView_->mapFromGlobal(globalPos))) {
        return std::nullopt;
    }
    return workflowux::resolveDropSide(
        this, globalPos,
        {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
}

void RegistryComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isFile();
        })) {
        setDropStatus(i18n::tr("请拖入一个或两个本地注册表导出文件。"));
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

QJsonObject RegistryComparePage::sessionState() const
{
    return {
        {QStringLiteral("registryLeftPath"), leftEdit_->text()},
        {QStringLiteral("registryRightPath"), rightEdit_->text()},
        {QStringLiteral("registryTemporaryPath"), QString()},
        {QStringLiteral("registrySortMemory"), 64},
        {QStringLiteral("registryIgnoreCase"), ignoreCaseCheck_->isChecked()},
        {QStringLiteral("registryIgnoreWhitespace"), ignoreWhitespaceCheck_->isChecked()}
    };
}

bool RegistryComparePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = i18n::tr("注册表任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("registryLeftPath")).toString());
    rightEdit_->setText(state.value(QStringLiteral("registryRightPath")).toString());
    ignoreCaseCheck_->setChecked(state.value(QStringLiteral("registryIgnoreCase")).toBool(false));
    ignoreWhitespaceCheck_->setChecked(state.value(QStringLiteral("registryIgnoreWhitespace")).toBool(false));
    restoring_ = false;
    return true;
}

void RegistryComparePage::browseLeft()
{
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择左侧注册表导出"), leftEdit_->text(), rightEdit_->text(),
        QStringLiteral("registry"), formatregistry::fileDialogFilter(QStringLiteral("registry")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void RegistryComparePage::browseRight()
{
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择右侧注册表导出"), rightEdit_->text(), leftEdit_->text(),
        QStringLiteral("registry"), formatregistry::fileDialogFilter(QStringLiteral("registry")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void RegistryComparePage::runCompare()
{
    startCompare();
}

void RegistryComparePage::clearResultBeforeCompare()
{
    model_->refresh(nullptr, filterMode_);
    result_ = registrycompare::RegistryCompareResult();
}

void RegistryComparePage::cancelCompare()
{
    if (busy()) {
        taskHost_->requestCancel();
        cancelButton_->setEnabled(false);
        cancelAction_->setEnabled(false);
        statusLabel_->setText(i18n::tr("正在取消注册表比较..."));
    }
}

void RegistryComparePage::swapSides()
{
    if (busy()) return;
    const QString left = leftEdit_->text();
    leftEdit_->setText(rightEdit_->text());
    rightEdit_->setText(left);
    if (result_.ok) {
        startCompare();
    } else {
        statusLabel_->setText(i18n::tr("已交换左右 .reg 文件。"));
    }
}

void RegistryComparePage::exportReport()
{
    const QString path = QFileDialog::getSaveFileName(
        this, i18n::tr("导出注册表比较报告"), QString(), i18n::tr("CSV 文件 (*.csv)"));
    if (path.isEmpty()) return;
    QString error;
    if (!registrycompare::saveRegistryReportCsv(path, result_, &error)) {
        QMessageBox::warning(this, i18n::tr("导出失败"), error);
    } else {
        const QString msg = i18n::tr("注册表报告已保存：") + path;
        statusLabel_->setText(msg);
        ToastWidget::showToast(this, msg);
    }
}

void RegistryComparePage::updateProgress(int phase, quint64 bytesReadA,
                                           quint64 bytesReadB, quint64 sizeA,
                                           quint64 sizeB, quint64 entries,
                                           quint64 differences)
{
    const quint64 total = sizeA + sizeB;
    const quint64 read = bytesReadA + bytesReadB;
    progressBar_->setValue(total == 0 ? 0 : static_cast<int>((read * 1000) / total));
    const QString phaseName = phase == registrycompare::ReadingLeft ? i18n::tr("读取左侧")
        : phase == registrycompare::ReadingRight ? i18n::tr("读取右侧")
        : phase == registrycompare::Sorting ? i18n::tr("正在排序") : i18n::tr("比较");
    statusLabel_->setText(i18n::tr("%1：条目 %2，差异 %3").arg(phaseName).arg(entries).arg(differences));
}

void RegistryComparePage::comparisonCompleted(
    const registrycompare::RegistryCompareResult& result)
{
    result_ = result;
    populateTable();
    progressBar_->setValue(1000);
    statusLabel_->setText(result.equal ? i18n::tr("注册表比较完成：相同。")
                                       : i18n::tr("注册表比较完成：发现 %1 项差异。")
                                             .arg(result.progress.differencesFound));
    exportButton_->setEnabled(true);
    exportPatchButton_->setEnabled(!result.differences.isEmpty());
    exportPatchAction_->setEnabled(!result.differences.isEmpty());
}

void RegistryComparePage::comparisonCanceled()
{
    statusLabel_->setText(i18n::tr("注册表比较已取消。"));
}

void RegistryComparePage::comparisonFailed(const QString& error)
{
    statusLabel_->setText(i18n::tr("注册表比较失败：") + error);
    workflowux::setRetryState(startButton_, i18n::tr("重新比较"), true);
}

void RegistryComparePage::populateTable()
{
    model_->refresh(&result_, filterMode_, quickFilterEdit_->text());
    pairedResults_->setEmptyOverlayEnabled(result_.ok);
    if (result_.ok) {
        pairedResults_->setEmptyText(
            !result_.differences.isEmpty() && model_->rowCount() == 0
                ? i18n::tr("当前筛选没有匹配的注册表差异")
                : i18n::tr("没有可显示的比较结果"));
    }
    if (emptyOverlay_) emptyOverlay_->setVisible(!busy() && !result_.ok);
    pairedResults_->refreshNavigation();
    if (treeView_ && treeView_->isVisible()) {
        rebuildTreeView();
    }
    if (model_->rowCount() > 0) {
        pairedResults_->selectFirstDifference();
    }
}

void RegistryComparePage::setRunning(bool running)
{
    if (emptyOverlay_) emptyOverlay_->setVisible(!running && !result_.ok);
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    leftLiveButton_->setEnabled(!running);
    rightLiveButton_->setEnabled(!running);
    ignoreCaseCheck_->setEnabled(!running);
    ignoreWhitespaceCheck_->setEnabled(!running);
    advancedButton_->setEnabled(!running);
    swapButton_->setEnabled(!running);
    startButton_->setEnabled(!running);
    workflowux::bindReloadCancelSlot(startButton_, cancelButton_, running);
    exportButton_->setEnabled(!running && result_.ok);
    exportPatchButton_->setEnabled(!running && result_.ok && !result_.differences.isEmpty());
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && result_.ok);
    exportPatchAction_->setEnabled(!running && result_.ok && !result_.differences.isEmpty());
    advancedAction_->setEnabled(!running);
    emit busyChanged();
}

namespace {

printbus::PrintJob buildRegistryPrintJob(
    const QString& leftPath,
    const QString& rightPath,
    const QVector<registrycompare::RegistryDifference>& differences,
    bool includeCount)
{
    QVector<QStringList> rows;
    rows.reserve(differences.size());
    for (const auto& d : differences) {
        const QString kind = d.kind == registrycompare::LeftOnly ? i18n::tr("仅左侧")
            : (d.kind == registrycompare::RightOnly ? i18n::tr("仅右侧") : i18n::tr("已修改"));
        const QString keyCol = !d.keyPath.isEmpty() ? d.keyPath : d.identity;
        const QString valNameCol = d.identity.startsWith(QStringLiteral("K:"))
            ? i18n::tr("（键）")
            : (d.identity.startsWith(QStringLiteral("D:")) ? i18n::tr("（默认值）") : d.valueName);
        const QString typeCol = (!d.typeA.isEmpty() && !d.typeB.isEmpty() && d.typeA != d.typeB)
            ? (d.typeA + QStringLiteral(" → ") + d.typeB)
            : (!d.typeA.isEmpty() ? d.typeA : d.typeB);
        rows.append(QStringList{kind, keyCol, valNameCol, typeCol, d.valueA, d.valueB});
    }
    QVector<QPair<QString, QString>> meta = {
        {i18n::tr("左侧来源"), leftPath},
        {i18n::tr("右侧来源"), rightPath}
    };
    if (includeCount) {
        meta.append({i18n::tr("差异数"), QString::number(differences.size())});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("注册表导出比较报告");
    job.html = printbus::buildTableHtml(
        job.title, meta,
        {i18n::tr("状态"), i18n::tr("键路径"), i18n::tr("值名"), i18n::tr("类型"), i18n::tr("左侧值"), i18n::tr("右侧值")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Registry_Report.pdf");
    return job;
}

} // namespace

void RegistryComparePage::startCompare()
{
    if (busy()) return;
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        statusLabel_->setText(i18n::tr("请先选择左右两个 .reg 文件或本机只读注册表键路径。"));
        return;
    }
    registrycompare::RegistryCompareOptions options;
    options.ignoreValueCase = ignoreCaseCheck_->isChecked();
    options.ignoreValueWhitespace = ignoreWhitespaceCheck_->isChecked();
    const bool sameFiles = (leftPath == property("bfcLastLeftPath").toString()
                            && rightPath == property("bfcLastRightPath").toString()
                            && result_.ok);
    setProperty("bfcLastLeftPath", leftPath);
    setProperty("bfcLastRightPath", rightPath);
    if (!sameFiles) {
        clearResultBeforeCompare();
    }
    progressBar_->setValue(0);
    statusLabel_->setText(
        (regsnapshot::isLiveRegistryPath(leftPath) || regsnapshot::isLiveRegistryPath(rightPath))
            ? i18n::tr("正在只读抓取本机注册表快照并比较...")
            : i18n::tr("正在读取并排序注册表条目..."));
    workflowux::setRetryState(startButton_, i18n::tr("重新比较"), false);
    auto resultBox = std::make_shared<registrycompare::RegistryCompareResult>();
    taskHost_->start(
        [leftPath, rightPath, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            QTemporaryDir liveSnapDir;
            QString resolvedLeft = leftPath;
            QString resolvedRight = rightPath;
            auto cancelFn = [&canceled]() { return canceled.load(std::memory_order_acquire); };
            auto resolveLive = [&](const QString& raw, const QString& fileName,
                                   const QString& sideLabel, QString* outPath, QString* errOut) -> bool {
                if (!regsnapshot::isLiveRegistryPath(raw)) {
                    *outPath = raw;
                    return true;
                }
                if (!liveSnapDir.isValid()) {
                    *errOut = i18n::tr("无法创建注册表只读快照临时目录。");
                    return false;
                }
                const QString snapFile = liveSnapDir.filePath(fileName);
                regsnapshot::LiveSnapshotOptions snapOpts;
                const regsnapshot::LiveSnapshotResult snap = regsnapshot::exportLiveKeyToRegFile(
                    raw, snapFile, snapOpts, cancelFn,
                    [&report, &sideLabel](const regsnapshot::LiveSnapshotProgress& p) {
                        report(100, 1000,
                               i18n::tr("正在只读读取%1注册表：已读 %2 键 / %3 值")
                                   .arg(sideLabel).arg(p.keysRead).arg(p.valuesRead));
                    });
                if (snap.canceled) {
                    resultBox->canceled = true;
                    return false;
                }
                if (!snap.ok) {
                    *errOut = snap.error;
                    return false;
                }
                *outPath = snapFile;
                return true;
            };

            QString snapErr;
            if (!resolveLive(leftPath, QStringLiteral("left_live.reg"), i18n::tr("左侧"), &resolvedLeft, &snapErr)
                || !resolveLive(rightPath, QStringLiteral("right_live.reg"), i18n::tr("右侧"), &resolvedRight, &snapErr)) {
                comparetask::AsyncTaskOutcome out;
                out.ok = false;
                out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
                out.error = snapErr.isEmpty() ? i18n::tr("无法读取本机注册表只读快照。") : snapErr;
                return out;
            }

            *resultBox = registrycompare::compareRegistryExports(
                resolvedLeft, resolvedRight, options, cancelFn,
                [&report](const registrycompare::RegistryProgress& progress) {
                    const quint64 total = progress.sizeA + progress.sizeB;
                    const quint64 read = progress.bytesReadA + progress.bytesReadB;
                    const int pct = total == 0 ? 0
                        : static_cast<int>(qMin<quint64>(1000, (read * 1000) / total));
                    const QString phaseName = progress.phase == registrycompare::ReadingLeft ? i18n::tr("读取左侧")
                        : progress.phase == registrycompare::ReadingRight ? i18n::tr("读取右侧")
                        : progress.phase == registrycompare::Sorting ? i18n::tr("正在排序") : i18n::tr("比较");
                    report(pct, 1000,
                           i18n::tr("%1：条目 %2，差异 %3")
                               .arg(phaseName)
                               .arg(progress.entriesA + progress.entriesB)
                               .arg(progress.differencesFound));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? i18n::tr("无法完成注册表比较。") : resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) comparisonCanceled();
            else if (!out.ok || !resultBox->ok) comparisonFailed(out.error);
            else comparisonCompleted(*resultBox);
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

bool RegistryComparePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = i18n::tr("当前没有可导出的注册表比较结果。");
        return false;
    }
    return printbus::exportPdf(
        buildRegistryPrintJob(leftEdit_->text(), rightEdit_->text(), result_.differences, true),
        path, error);
}

void RegistryComparePage::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("打印预览"), i18n::tr("请先完成注册表比较。"));
        return;
    }
    printbus::preview(
        this, buildRegistryPrintJob(leftEdit_->text(), rightEdit_->text(), result_.differences, false));
}

void RegistryComparePage::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("导出 PDF"), i18n::tr("请先完成注册表比较。"));
        return;
    }
    printbus::promptExportPdf(
        this, buildRegistryPrintJob(leftEdit_->text(), rightEdit_->text(), result_.differences, false));
}

void RegistryComparePage::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
}

