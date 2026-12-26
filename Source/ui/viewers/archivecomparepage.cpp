#include "archivecomparepage.h"

#include "apptheme.h"
#include "archiveextract.h"
#include "archivereport.h"
#include "asynctaskhost.h"
#include "emptystateoverlay.h"
#include "formatregistry.h"
#include "formatutils.h"
#include "pairedresultview.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "smoothscroll.h"
#include "toggleswitch.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHash>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPalette>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>
#include <QTimeZone>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>

#include "archivecomparepage_model.h"
#include "archivepassworddialog.h"
#include "archivewriteactions.h"

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString passwordCacheKey(const QString& archivePath)
{
    const QString trimmed = archivePath.trimmed();
    if (trimmed.isEmpty()) return QString();
    return QDir::cleanPath(QFileInfo(trimmed).absoluteFilePath()).toLower();
}

} // namespace

ArchiveComparePage::ArchiveComparePage(const QString& leftPath,
                                           const QString& rightPath,
                                           QWidget* parent,
                                           const workflowux::AppMenus& menus)
    : QWidget(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      quickFilterEdit_(new QLineEdit(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      timestampsCheck_(new ToggleSwitch(text("同时比较压缩包时间戳"), this)),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      exportButton_(new QPushButton(text("导出 JSON"), this)),
      extractLeftButton_(new QPushButton(text("提取左侧"), this)),
      extractRightButton_(new QPushButton(text("提取右侧"), this)),
      unlockButton_(new QPushButton(text("输入密码"), this)),
      filterCombo_(new QComboBox(this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      advancedButton_(new QToolButton(this)),
      allButton_(new QToolButton(this)), differencesButton_(new QToolButton(this)),
      sameButton_(new QToolButton(this)),
      treeViewButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      startAction_(new QAction(text("重新比较"), this)),
      cancelAction_(new QAction(text("取消"), this)),
      leftBrowseAction_(new QAction(text("选择左侧压缩包..."), this)),
      rightBrowseAction_(new QAction(text("选择右侧压缩包..."), this)),
      exportAction_(new QAction(text("导出 JSON..."), this)),
      advancedAction_(new QAction(text("高级规则"), this)),
      pairedResults_(new PairedResultView(this)),
      treeView_(new QTreeView(this)),
      table_(0),
      model_(0),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      comparisonComplete_(false),
      restoring_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择左右两个压缩包文件（支持 ZIP / TAR / GZ / 7z / RAR）。"), this, false);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    connect(startAction_, &QAction::triggered, this, &ArchiveComparePage::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &ArchiveComparePage::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &ArchiveComparePage::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &ArchiveComparePage::browseRight);
    connect(exportAction_, &QAction::triggered, this, &ArchiveComparePage::exportReport);
    connect(advancedAction_, &QAction::triggered, advancedButton_, &QToolButton::click);
    qRegisterMetaType<QVector<archivecompare::ArchiveDifference> >(
        "QVector<archivecompare::ArchiveDifference>");
    setWindowTitle(text("压缩包比较（ZIP / ZIP64 / TAR / GZ / 7z / RAR）"));
    resize(1180, 720);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setObjectName(QStringLiteral("archiveLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("archiveRightPath"));
    quickFilterEdit_->setObjectName(QStringLiteral("archiveQuickFilter"));
    quickFilterEdit_->setPlaceholderText(text("筛选条目路径..."));
    quickFilterEdit_->setClearButtonEnabled(true);
    quickFilterEdit_->setMinimumWidth(64);
    quickFilterEdit_->setMaximumWidth(132);
    quickFilterEdit_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    leftButton_->setObjectName(QStringLiteral("archiveLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("archiveRightBrowse"));
    timestampsCheck_->setObjectName(QStringLiteral("archiveCompareTimestamps"));
    startButton_->setObjectName(QStringLiteral("archiveStartButton"));
    cancelButton_->setObjectName(QStringLiteral("archiveCancelButton"));
    exportButton_->setObjectName(QStringLiteral("archiveExportButton"));
    extractLeftButton_->setObjectName(QStringLiteral("archiveExtractLeftButton"));
    extractRightButton_->setObjectName(QStringLiteral("archiveExtractRightButton"));
    extractLeftButton_->setToolTip(text("将左侧归档中选中的单个条目或目录子树安全提取到本地目录。"));
    extractRightButton_->setToolTip(text("将右侧归档中选中的单个条目或目录子树安全提取到本地目录。"));
    unlockButton_->setObjectName(QStringLiteral("archiveUnlockButton"));
    unlockButton_->setToolTip(text("为加密 ZIP 压缩包输入解密密码（仅存当前标签页内存，不落盘）。"));
    filterCombo_->setObjectName(QStringLiteral("archiveFilter"));
    progressBar_->setObjectName(QStringLiteral("archiveProgress"));
    statusLabel_->setObjectName(QStringLiteral("archiveStatus"));
    advancedButton_->setObjectName(QStringLiteral("archiveAdvancedToggle"));
    advancedButton_->setCheckable(true);
    workflowux::setDisclosureButton(advancedButton_, false, text("规则"));
    const QList<QPair<QToolButton*, QPair<QString, QString>>> taskButtons = {
        {allButton_, {QStringLiteral("archiveAll"), text("全部")}},
        {differencesButton_, {QStringLiteral("archiveDiffs"), text("差异")}},
        {sameButton_, {QStringLiteral("archiveSame"), text("相同")}},
        {treeViewButton_, {QStringLiteral("archiveTreeViewButton"), text("树形")}},
        {swapButton_, {QStringLiteral("archiveSwap"), text("交换")}}
    };
    for (const auto& taskButton : taskButtons) { taskButton.first->setObjectName(taskButton.second.first); taskButton.first->setText(taskButton.second.second); }
    allButton_->setCheckable(true); differencesButton_->setCheckable(true); sameButton_->setCheckable(true); allButton_->setChecked(true);
    treeViewButton_->setCheckable(true);
    treeViewButton_->setChecked(true);
    expandAllButton_ = new QToolButton(this);
    expandAllButton_->setObjectName(QStringLiteral("archiveExpandAll"));
    expandAllButton_->setText(text("展开"));
    expandAllButton_->setToolTip(text("展开压缩包内全部目录节点"));
    collapseAllButton_ = new QToolButton(this);
    collapseAllButton_->setObjectName(QStringLiteral("archiveCollapseAll"));
    collapseAllButton_->setText(text("折叠"));
    collapseAllButton_->setToolTip(text("折叠压缩包内全部目录节点"));
    for (QToolButton* pill : {allButton_, differencesButton_, sameButton_, treeViewButton_}) {
        pill->setProperty("filterPill", true);
    }
    treeView_->setObjectName(QStringLiteral("archiveTreeView"));
    initTreeModel();
    treeView_->setAlternatingRowColors(true);
    treeView_->setUniformRowHeights(true);
    smoothscroll::install(treeView_);
    const QFontMetrics archFm(treeView_->font());
    const QFontMetrics archMonoFm(apptheme::monoFont(9));
    const int archPathW = qBound(260, archFm.horizontalAdvance(text("compare_source_v650/Source/README.md")) + 24, 380);
    const int archStatusW = qMax(76, archFm.horizontalAdvance(text("含差异")) + 20);
    const int archSizeW = qMax(98, archMonoFm.horizontalAdvance(QStringLiteral("999.99 MB")) + 22);
    const int archCompW = qMax(136, archMonoFm.horizontalAdvance(QStringLiteral("99.9 MB / 99.9 MB")) + 28);
    const int archTimeW = qMax(168, archMonoFm.horizontalAdvance(QStringLiteral("2026-12-31 23:59:59")) + 16);
    const int archMethodW = qMax(92, archFm.horizontalAdvance(text("Deflate / Store")) + 14);
    treeView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    treeView_->header()->setMinimumSectionSize(72);
    treeView_->header()->setStretchLastSection(false);
    treeView_->header()->setSectionResizeMode(QHeaderView::Interactive);
    treeView_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    treeView_->setColumnWidth(0, archPathW);
    treeView_->setColumnWidth(1, archStatusW);
    treeView_->setColumnWidth(2, archSizeW);
    treeView_->setColumnWidth(3, archSizeW);
    treeView_->setColumnWidth(4, archCompW);
    treeView_->setColumnWidth(5, archTimeW);
    treeView_->setColumnWidth(6, archTimeW);
    treeView_->setColumnWidth(7, archMethodW);
    treeView_->setVisible(true);
    pairedResults_->setObjectName(QStringLiteral("archivePairedResults"));
    pairedResults_->setVisible(false);
    pairedResults_->setSideTitles(text("左侧归档 A"), text("右侧归档 B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("archiveResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("archiveRightResults"));
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    model_ = new ArchiveResultModel(&differences_, this);
    model_->setObjectName(QStringLiteral("archiveResultsModel"));
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 2, 4, 6, 8, 10},
                                      {1, 3, 5, 7, 9, 11});

    filterCombo_->addItem(text("全部"));
    filterCombo_->addItem(text("仅差异和单侧"));
    filterCombo_->addItem(text("仅相同"));
    filterCombo_->addItem(text("仅左侧"));
    filterCombo_->addItem(text("仅右侧"));
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(text("A"), this);
    QLabel* rightPathLabel = new QLabel(text("B"), this);
    leftPathLabel->setToolTip(text("左侧归档 A"));
    rightPathLabel->setToolTip(text("右侧归档 B"));
    leftPathLabel->setObjectName(QStringLiteral("archiveLeftPathLabel"));
    rightPathLabel->setObjectName(QStringLiteral("archiveRightPathLabel"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_, text("左侧归档路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_, text("右侧归档路径"));
    paths->addWidget(leftPathLabel, 0, 0);
    paths->addWidget(leftEdit_, 0, 1);
    paths->addWidget(leftButton_, 0, 2);
    paths->addWidget(rightPathLabel, 0, 3);
    paths->addWidget(rightEdit_, 0, 4);
    paths->addWidget(rightButton_, 0, 5);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    QWidget* pathsWidget = new QWidget(this);
    pathsWidget->setLayout(paths);

    allButton_->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    differencesButton_->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    sameButton_->setIcon(apptheme::icon(apptheme::IconId::FilterSame));
    treeViewButton_->setIcon(apptheme::icon(apptheme::IconId::Structure));
    swapButton_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    startButton_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    cancelButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    exportButton_->setIcon(apptheme::icon(apptheme::IconId::Save));
    for (QToolButton* tb : {allButton_, differencesButton_, sameButton_, treeViewButton_, swapButton_}) {
        tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tb->setIconSize(QSize(14, 14));
    }
    for (QPushButton* pb : {startButton_, cancelButton_, exportButton_}) {
        pb->setIconSize(QSize(14, 14));
    }
    quickFilterEdit_->setMaximumHeight(24);
    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("archiveCommandBar"), this);
    auto* filterSeg = new SegmentedGroup(this);
    filterSeg->setObjectName(QStringLiteral("archiveFilterSegment"));
    filterSeg->setButtons({allButton_, differencesButton_, sameButton_});
    controls->addWidget(filterSeg);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary, text("规则"));
    controls->addButton(treeViewButton_, ResponsiveCommandBar::WideOnly, text("树形"));
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    pairedResults_->attachNav(controls);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary, text("交换"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));
    controls->addButton(extractLeftButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(extractRightButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(unlockButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addAuxiliaryWidget(quickFilterEdit_, ResponsiveCommandBar::Secondary);

    filterCombo_->setVisible(false);
    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->setVisible(false);

    rulesDialog_ = new SessionRulesDialog(text("压缩包比较规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("archiveRulesDialog"));
    auto* archRulesTab = new QWidget(rulesDialog_);
    auto* archRulesLay = new QVBoxLayout(archRulesTab);
    archRulesLay->setContentsMargins(0, 0, 0, 0);
    archRulesLay->addWidget(SessionRulesDialog::createGroupCard(text("条目比对选项"), {timestampsCheck_}, archRulesTab));
    rulesDialog_->addTab(text("归档规则"), archRulesTab);
    const int archCrcW = qMax(96, archMonoFm.horizontalAdvance(QStringLiteral("0xFFFFFFFF")) + 18);
    const int archSingleMethodW = qMax(78, archFm.horizontalAdvance(text("Deflate")) + 18);
    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, archStatusW);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->setColumnWidth(2, archSizeW);
        view->setColumnWidth(3, archSizeW);
        view->setColumnWidth(4, archSizeW);
        view->setColumnWidth(5, archSizeW);
        view->setColumnWidth(6, archTimeW);
        view->setColumnWidth(7, archTimeW);
        view->setColumnWidth(8, archCrcW);
        view->setColumnWidth(9, archCrcW);
        view->setColumnWidth(10, archSingleMethodW);
        view->setColumnWidth(11, archSingleMethodW);
    }
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    QWidget* treeBar = new QWidget(sessionContent);
    treeBar->setObjectName(QStringLiteral("archiveTreeActionBar"));
    treeBar->setProperty("flatActionBar", true);
    QHBoxLayout* treeBarLayout = new QHBoxLayout(treeBar);
    treeBarLayout->setContentsMargins(6, 2, 6, 2);
    treeBarLayout->setSpacing(6);
    QLabel* treeBarHint = new QLabel(text("目录树视图"), treeBar);
    treeBarHint->setProperty("paneHeader", true);
    treeBarLayout->addWidget(treeBarHint);
    expandAllButton_->setProperty("filterPill", true);
    collapseAllButton_->setProperty("filterPill", true);
    treeBarLayout->addWidget(expandAllButton_);
    treeBarLayout->addWidget(collapseAllButton_);
    treeBarLayout->addStretch(1);
    treeBar->setMinimumHeight(26);
    treeBar->setVisible(false);
    sessionContentLayout->addWidget(pairedResults_);
    sessionContentLayout->addWidget(treeBar);
    sessionContentLayout->addWidget(treeView_);

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, startAction_},
                             {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_},
                          {QString(), nullptr, rightBrowseAction_},
                          {QString(), nullptr, exportAction_}};
    shellCommands.tools = {{QString(), nullptr, advancedAction_}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        text("压缩包比较 (ZIP/TAR/GZ/7z/RAR)"), shellCommands, menus);
    layout->addWidget(shell, 1);

    workflowux::setShellAction(allButton_, workflowux::ShellAll);
    workflowux::setShellAction(differencesButton_, workflowux::ShellDifferences);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    connect(leftEdit_, &QLineEdit::textChanged, this, &ArchiveComparePage::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &ArchiveComparePage::notifyInputsChanged);
    auto* filterDebounce = new QTimer(this);
    filterDebounce->setSingleShot(true);
    filterDebounce->setInterval(150);
    connect(filterDebounce, &QTimer::timeout, this, &ArchiveComparePage::populateTable);
    connect(quickFilterEdit_, &QLineEdit::textChanged, this, [this, filterDebounce](const QString&) {
        if (!quickFilterEdit_->hasFocus() || differences_.size() <= 1000) {
            filterDebounce->stop();
            populateTable();
        } else {
            filterDebounce->start();
        }
    });
    connect(treeViewButton_, &QToolButton::toggled, this, [this, treeBar](bool treeMode) {
        pairedResults_->setVisible(!treeMode);
        treeBar->setVisible(treeMode);
        treeView_->setVisible(treeMode);
        if (expandAllButton_) expandAllButton_->setEnabled(treeMode);
        if (collapseAllButton_) collapseAllButton_->setEnabled(treeMode);
        if (treeMode) {
            rebuildTreeView();
        }
    });
    connect(expandAllButton_, &QToolButton::clicked, treeView_, &QTreeView::expandAll);
    connect(collapseAllButton_, &QToolButton::clicked, treeView_, &QTreeView::collapseAll);
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(timestampsCheck_, &QCheckBox::toggled, this, [this](bool) {
        notifyInputsChanged();
        if (!busy() && !restoring_ && comparisonComplete_
            && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    });
    connect(leftButton_, &QPushButton::clicked, this, &ArchiveComparePage::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &ArchiveComparePage::browseRight);
    connect(startButton_, &QPushButton::clicked, this, &ArchiveComparePage::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &ArchiveComparePage::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &ArchiveComparePage::exportReport);
    connect(extractLeftButton_, &QPushButton::clicked, this, [this]() { promptExtractSelected(false); });
    connect(extractRightButton_, &QPushButton::clicked, this, [this]() { promptExtractSelected(true); });
    connect(unlockButton_, &QPushButton::clicked, this, &ArchiveComparePage::promptUnlockEncryptedArchive);
    setupExtractContextMenus();
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ArchiveComparePage::applyFilter);
    connect(allButton_, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(0); allButton_->setChecked(true); differencesButton_->setChecked(false); sameButton_->setChecked(false); });
    connect(differencesButton_, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(1); allButton_->setChecked(false); differencesButton_->setChecked(true); sameButton_->setChecked(false); });
    connect(sameButton_, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(2); allButton_->setChecked(false); differencesButton_->setChecked(false); sameButton_->setChecked(true); });
    connect(swapButton_, &QToolButton::clicked, this, &ArchiveComparePage::swapSides);
    connect(pairedResults_, &PairedResultView::rowActivated,
            this, &ArchiveComparePage::openSelectedEntry);
    if (table_->selectionModel()) {
        connect(table_->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
                [this](const QModelIndex& current, const QModelIndex&) {
            if (!treeView_->isVisible() || !current.isValid()) return;
            const int diffIdx = current.siblingAtColumn(0).data(Qt::UserRole).toInt();
            selectTreeDiffIndex(diffIdx);
        });
    }
    connect(treeView_, &QTreeView::doubleClicked, this, [this](const QModelIndex& idx) {
        if (!idx.isValid()) return;
        const QModelIndex col0 = idx.siblingAtColumn(0);
        if (col0.data(Qt::UserRole + 1).toBool()) return;
        const int diffIdx = col0.data(Qt::UserRole + 2).toInt();
        if (diffIdx < 0 || diffIdx >= differences_.size()) return;
        for (int r = 0; r < model_->rowCount(); ++r) {
            if (model_->index(r, 0).data(Qt::UserRole).toInt() == diffIdx) {
                openSelectedEntry(r, 0);
                return;
            }
        }
    });
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (quickFilterEdit_) {
            quickFilterEdit_->setFocus(Qt::ShortcutFocusReason);
            quickFilterEdit_->selectAll();
        }
    });
    connect(advancedButton_, &QToolButton::toggled, this, [this](bool checked) {
        workflowux::setDisclosureButton(advancedButton_, checked);
        if (!rulesDialog_) return;
        if (checked) rulesDialog_->openRules();
        else if (rulesDialog_->isVisible()) rulesDialog_->reject();
    });
    connect(rulesDialog_, &QDialog::finished, this, [this](int) {
        if (advancedButton_ && advancedButton_->isChecked()) advancedButton_->setChecked(false);
    });
    treeEmptyOverlay_ = new EmptyStateOverlay(treeView_->viewport());
    treeEmptyOverlay_->setIcon(apptheme::IconId::ArchiveCompare);
    treeEmptyOverlay_->setTitle(text("开始压缩包比较"));
    treeEmptyOverlay_->setDescription(text("拖入两个 ZIP / TAR / GZ / 7z / RAR 压缩包，按树形目录或平铺清单对比条目与 CRC"));
    treeEmptyOverlay_->setAction(text("选择左侧压缩包"), [this]() { browseLeft(); });
    treeEmptyOverlay_->attachTo(treeView_->viewport());
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView(), treeView_});
    workflowux::configureExport(exportButton_, text("本次成功比较的全部压缩包条目，不受显示筛选影响"));
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                allButton_, differencesButton_, sameButton_,
                                swapButton_, advancedButton_, startButton_, cancelButton_,
                                exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

ArchiveComparePage::~ArchiveComparePage()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
    clearSessionPasswords();
}

void ArchiveComparePage::setSessionPassword(bool rightSide, const QString& password)
{
    const QString path = inputPath(rightSide);
    if (path.isEmpty()) return;
    if (password.isEmpty()) {
        evictSessionPassword(path);
    } else {
        storeSessionPassword(path, password);
    }
}

void ArchiveComparePage::clearSessionPasswords()
{
    for (auto it = sessionPasswords_.begin(); it != sessionPasswords_.end(); ++it) {
        it.value().fill(QChar(0));
    }
    sessionPasswords_.clear();
}

QString ArchiveComparePage::sessionPasswordFor(const QString& archivePath) const
{
    const QString key = passwordCacheKey(archivePath);
    return key.isEmpty() ? QString() : sessionPasswords_.value(key);
}

void ArchiveComparePage::storeSessionPassword(const QString& archivePath, const QString& password)
{
    const QString key = passwordCacheKey(archivePath);
    if (!key.isEmpty() && !password.isEmpty()) {
        sessionPasswords_.insert(key, password);
    }
}

void ArchiveComparePage::evictSessionPassword(const QString& archivePath)
{
    const QString key = passwordCacheKey(archivePath);
    auto it = sessionPasswords_.find(key);
    if (it != sessionPasswords_.end()) {
        it.value().fill(QChar(0));
        sessionPasswords_.erase(it);
    }
}

bool ArchiveComparePage::extractSideEntryInteractive(const QString& archivePath,
                                                     const QString& entryPath,
                                                     const QString& outputPath,
                                                     quint64 maxBytes,
                                                     QString* error)
{
    QString pwd = sessionPasswordFor(archivePath);
    for (int attempt = 0; attempt < 4; ++attempt) {
        archivecompare::ArchiveAuthStatus auth = archivecompare::ArchiveAuthStatus::None;
        QString localErr;
        if (archivecompare::extractEntry(archivePath, entryPath, outputPath, maxBytes,
                                         &localErr, pwd, {}, &auth)) {
            setProperty("archiveLastAuthStatus", static_cast<int>(auth));
            return true;
        }
        setProperty("archiveLastAuthStatus", static_cast<int>(auth));
        if (auth == archivecompare::ArchiveAuthStatus::WrongPassword) {
            evictSessionPassword(archivePath);
            pwd.fill(QChar(0));
            pwd.clear();
        }
        if ((auth == archivecompare::ArchiveAuthStatus::PasswordRequired
             || auth == archivecompare::ArchiveAuthStatus::WrongPassword)
            && attempt < 3) {
            const QString errHint = (auth == archivecompare::ArchiveAuthStatus::WrongPassword)
                ? text("密码错误，请重新输入压缩包密码。")
                : QString();
            QString entered;
            if (!ArchivePasswordDialog::promptPassword(this, archivePath, errHint, &entered)) {
                if (error) *error = text("已取消密码输入。");
                return false;
            }
            storeSessionPassword(archivePath, entered);
            pwd = entered;
            continue;
        }
        if (error) *error = localErr;
        return false;
    }
    if (error) *error = text("压缩包密码尝试次数过多。");
    return false;
}

void ArchiveComparePage::promptUnlockEncryptedArchive()
{
    if (busy()) return;
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    bool updated = false;
    if (leftNeedsPassword_ && !leftPath.isEmpty()) {
        QString pwd;
        if (ArchivePasswordDialog::promptPassword(this, leftPath, QString(), &pwd)) {
            storeSessionPassword(leftPath, pwd);
            updated = true;
        }
    }
    if (rightNeedsPassword_ && !rightPath.isEmpty()
        && passwordCacheKey(rightPath) != passwordCacheKey(leftPath)) {
        QString pwd;
        if (ArchivePasswordDialog::promptPassword(this, rightPath, QString(), &pwd)) {
            storeSessionPassword(rightPath, pwd);
            updated = true;
        }
    }
    if (!updated && !leftNeedsPassword_ && !rightNeedsPassword_ && !leftPath.isEmpty()) {
        QString pwd;
        if (ArchivePasswordDialog::promptPassword(this, leftPath, QString(), &pwd)) {
            storeSessionPassword(leftPath, pwd);
            updated = true;
        }
    }
    if (updated) {
        startCompare();
    }
}

bool ArchiveComparePage::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void ArchiveComparePage::openSelectedEntry(int row, int)
{
    if (busy() || !model_) return;
    const QModelIndex idx = model_->index(row, 0);
    const int diffIndex = idx.isValid() ? idx.data(Qt::UserRole).toInt() : -1;
    if (diffIndex < 0 || diffIndex >= differences_.size()) return;
    const archivecompare::ArchiveDifference& diff = differences_.at(diffIndex);
    if ((diff.hasLeft && diff.left.directory) || (diff.hasRight && diff.right.directory)) {
        return;
    }
    if (!diff.hasLeft && !diff.hasRight) return;
    if (!extractDir_) {
        extractDir_ = std::make_unique<QTemporaryDir>();
    }
    if (!extractDir_->isValid()) {
        statusLabel_->setText(text("无法创建压缩包条目临时预览目录。"));
        return;
    }
    const quint64 kMaxExtractBytes = 64ull * 1024ull * 1024ull;
    const int seq = ++extractSeq_;
    QString leftOut;
    QString rightOut;
    QString error;
    if (diff.hasLeft) {
        const QString name = QFileInfo(diff.left.path).fileName();
        leftOut = extractDir_->filePath(
            QStringLiteral("left_%1/%2").arg(seq).arg(name.isEmpty() ? QStringLiteral("entry.bin") : name));
        if (!extractSideEntryInteractive(leftEdit_->text().trimmed(), diff.left.path,
                                         leftOut, kMaxExtractBytes, &error)) {
            statusLabel_->setText(text("提取左侧压缩包条目失败：") + error);
            return;
        }
    }
    if (diff.hasRight) {
        const QString name = QFileInfo(diff.right.path).fileName();
        rightOut = extractDir_->filePath(
            QStringLiteral("right_%1/%2").arg(seq).arg(name.isEmpty() ? QStringLiteral("entry.bin") : name));
        if (!extractSideEntryInteractive(rightEdit_->text().trimmed(), diff.right.path,
                                         rightOut, kMaxExtractBytes, &error)) {
            statusLabel_->setText(text("提取右侧压缩包条目失败：") + error);
            return;
        }
    }
    statusLabel_->setText(text("已提取压缩包条目内容并在新标签页打开。"));
    emit openFilesRequested(leftOut, rightOut);
}

void ArchiveComparePage::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

bool ArchiveComparePage::canRecompare() const
{
    return !busy();
}

void ArchiveComparePage::recompare()
{
    if (canRecompare()) startCompare();
}

QString ArchiveComparePage::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void ArchiveComparePage::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

bool ArchiveComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("归档比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void ArchiveComparePage::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> ArchiveComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
}

void ArchiveComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isFile();
        })) {
        setDropStatus(text("请拖入一个或两个本地压缩包文件（ZIP / TAR / 7z / RAR）。"));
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

QJsonObject ArchiveComparePage::sessionState() const
{
    return {
        {QStringLiteral("archiveLeftPath"), leftEdit_->text()},         {QStringLiteral("archiveRightPath"), rightEdit_->text()},         {QStringLiteral("archiveCompareTimestamps"), timestampsCheck_->isChecked()}
    };
}

bool ArchiveComparePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = text("归档任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("archiveLeftPath")).toString());     rightEdit_->setText(state.value(QStringLiteral("archiveRightPath")).toString());     timestampsCheck_->setChecked(state.value(QStringLiteral("archiveCompareTimestamps")).toBool());
    restoring_ = false;
    return true;
}

void ArchiveComparePage::browseLeft()
{
    const QString path = workflowux::browseOpenFile(
        this, text("选择左侧压缩包"), leftEdit_->text(), rightEdit_->text(),
        QStringLiteral("archive"), formatregistry::fileDialogFilter(QStringLiteral("archive")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ArchiveComparePage::swapSides()
{
    if (busy()) return;
    const QString left = leftEdit_->text(); leftEdit_->setText(rightEdit_->text());
    rightEdit_->setText(left); if (comparisonComplete_) startCompare();
}

void ArchiveComparePage::browseRight()
{
    const QString path = workflowux::browseOpenFile(
        this, text("选择右侧压缩包"), rightEdit_->text(), leftEdit_->text(),
        QStringLiteral("archive"), formatregistry::fileDialogFilter(QStringLiteral("archive")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ArchiveComparePage::exportReport()
{
    const QString path = QFileDialog::getSaveFileName(
        this, text("导出压缩包比较报告"), QString(), text("JSON 报告 (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    archivecompare::ArchiveCompareResult result;
    result.ok = comparisonComplete_;
    result.differences = differences_;
    result.authStatus = lastAuthStatus_;
    result.leftNeedsPassword = leftNeedsPassword_;
    result.rightNeedsPassword = rightNeedsPassword_;
    QString error;
    if (!archivecompare::saveArchiveReportJson(path, leftEdit_->text().trimmed(),
                                               rightEdit_->text().trimmed(), result, &error)) {
        QMessageBox::critical(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("压缩包比较报告已保存：") + path);
}

void ArchiveComparePage::runCompare()
{
    startCompare();
}

void ArchiveComparePage::startCompare()
{
    if (busy()) {
        return;
    }
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        statusLabel_->setText(text("请选择左右两个压缩包文件后再开始比较。"));
        return;
    }
    archivecompare::ArchiveCompareOptions options;
    options.compareTimestamps = timestampsCheck_->isChecked();
    options.leftPassphrase = sessionPasswordFor(leftPath);
    options.rightPassphrase = sessionPasswordFor(rightPath);
    const bool sameFiles = (leftPath == property("bfcLastLeftPath").toString()
                            && rightPath == property("bfcLastRightPath").toString()
                            && !differences_.isEmpty());
    setProperty("bfcLastLeftPath", leftPath);
    setProperty("bfcLastRightPath", rightPath);
    comparisonComplete_ = false;
    leftNeedsPassword_ = false;
    rightNeedsPassword_ = false;
    lastAuthStatus_ = archivecompare::ArchiveAuthStatus::None;
    if (!sameFiles) {
        model_->clearAndReset(&differences_);
        rebuildTreeView();
    }
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在读取压缩包目录..."));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    auto resultBox = std::make_shared<archivecompare::ArchiveCompareResult>();
    taskHost_->start(
        [leftPath, rightPath, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = archivecompare::compareArchives(
                leftPath, rightPath, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const archivecompare::ArchiveProgress& progress) {
                    const int pct = progress.entriesTotal == 0
                        ? 1000
                        : static_cast<int>(qMin<quint64>(1000, progress.entriesProcessed * 1000 / progress.entriesTotal));
                    report(pct, 1000,
                           text("%1：%2 / %3 个条目")
                               .arg(progress.phase)
                               .arg(progress.entriesProcessed)
                               .arg(progress.entriesTotal));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("无法完成归档比较。") : resultBox->error;
            return out;
        },
        [this, leftPath, rightPath, resultBox](const comparetask::AsyncTaskOutcome& out) {
            leftNeedsPassword_ = resultBox->leftNeedsPassword;
            rightNeedsPassword_ = resultBox->rightNeedsPassword;
            lastAuthStatus_ = resultBox->authStatus;
            setProperty("archiveLastAuthStatus", static_cast<int>(lastAuthStatus_));
            if (lastAuthStatus_ == archivecompare::ArchiveAuthStatus::WrongPassword) {
                if (leftNeedsPassword_) evictSessionPassword(leftPath);
                if (rightNeedsPassword_) evictSessionPassword(rightPath);
            }
            if (out.canceled || resultBox->canceled) comparisonCanceled();
            else if (!out.ok || !resultBox->ok) comparisonFailed(out.error);
            else comparisonCompleted(resultBox->differences);
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

void ArchiveComparePage::cancelCompare()
{
    if (!busy()) {
        return;
    }
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消压缩包比较..."));
}

void ArchiveComparePage::updateProgress(const QString& phase,
                                          quint64 entriesTotal,
                                          quint64 entriesProcessed)
{
    progressBar_->setValue(entriesTotal == 0
                               ? 1000
                               : static_cast<int>(entriesProcessed * 1000 / entriesTotal));
    statusLabel_->setText(text("%1：%2 / %3 个条目")
                              .arg(phase)
                              .arg(entriesProcessed)
                              .arg(entriesTotal));
}

void ArchiveComparePage::comparisonCompleted(
    const QVector<archivecompare::ArchiveDifference>& differences)
{
    differences_ = differences;
    comparisonComplete_ = true;
    int equalCount = 0;
    int encryptedCount = 0;
    for (int i = 0; i < differences_.size(); ++i) {
        const auto& d = differences_.at(i);
        equalCount += d.status == archivecompare::Equal ? 1 : 0;
        if ((d.hasLeft && archivecompare::isEntryEncrypted(d.left))
            || (d.hasRight && archivecompare::isEntryEncrypted(d.right))) {
            ++encryptedCount;
        }
    }
    populateTable();
    pairedResults_->selectFirstDifference();
    progressBar_->setValue(1000);
    const QString leftFmt = archivecompare::archiveFormatName(leftEdit_->text().trimmed());
    const QString rightFmt = archivecompare::archiveFormatName(rightEdit_->text().trimmed());
    const QString crcBasis = (leftFmt == rightFmt && !leftFmt.isEmpty())
        ? text("%1 CRC32").arg(leftFmt)
        : (!leftFmt.isEmpty() && !rightFmt.isEmpty())
            ? text("%1 / %2 CRC32").arg(leftFmt, rightFmt)
            : text("CRC32");
    QString summary = text("压缩包比较完成：相同 %1，差异或单侧 %2。内容依据未压缩大小与 %3 判断。")
        .arg(equalCount)
        .arg(differences_.size() - equalCount)
        .arg(crcBasis);
    if (encryptedCount > 0) {
        if (leftNeedsPassword_ || rightNeedsPassword_) {
            summary += text("（含 %1 个已加密条目，点击“输入密码”或双击/提取条目输入密码解密）").arg(encryptedCount);
        } else if (lastAuthStatus_ == archivecompare::ArchiveAuthStatus::Unlocked) {
            summary += text("（已解密验证 %1 个加密条目）").arg(encryptedCount);
        } else {
            summary += text("（含 %1 个已加密条目，仅显示目录与元数据）").arg(encryptedCount);
        }
    }
    statusLabel_->setText(summary);
}

void ArchiveComparePage::comparisonCanceled()
{
    comparisonComplete_ = false;
    statusLabel_->setText(text("压缩包比较已取消。"));
}

void ArchiveComparePage::comparisonFailed(const QString& error)
{
    comparisonComplete_ = false;
    statusLabel_->setText(text("压缩包比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void ArchiveComparePage::applyFilter(int)
{
    populateTable();
    if (!differences_.isEmpty()) {
        statusLabel_->setText(text("当前显示 %1 / %2 个压缩包条目。")
                                  .arg(model_->rowCount())
                                  .arg(differences_.size()));
    }
}

void ArchiveComparePage::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    timestampsCheck_->setEnabled(!running);
    swapButton_->setEnabled(!running);
    advancedButton_->setEnabled(!running);
    startButton_->setEnabled(!running);
    cancelButton_->setEnabled(running);
    filterCombo_->setEnabled(!running && !differences_.isEmpty());
    exportButton_->setEnabled(!running && comparisonComplete_);
    extractLeftButton_->setEnabled(!running && comparisonComplete_);
    extractRightButton_->setEnabled(!running && comparisonComplete_);
    unlockButton_->setEnabled(!running && (leftNeedsPassword_ || rightNeedsPassword_
                                           || lastAuthStatus_ == archivecompare::ArchiveAuthStatus::WrongPassword));
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && comparisonComplete_);
    advancedAction_->setEnabled(!running);
    emit busyChanged();
}

void ArchiveComparePage::populateTable()
{
    model_->setSearchText(quickFilterEdit_->text());
    model_->setFilter(filterCombo_->currentIndex());
    const bool filtered = filterCombo_->currentIndex() != 0 || !quickFilterEdit_->text().trimmed().isEmpty();
    pairedResults_->setEmptyText(
        !differences_.isEmpty() && filtered && model_->rowCount() == 0
            ? text("当前筛选没有匹配结果")
            : text("没有可显示的比较结果"));
    pairedResults_->refreshNavigation();
    if (treeView_->isVisible()) {
        rebuildTreeView();
    }
}

