#include "archivecomparepage.h"
#include "archivesessionstate.h"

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
#include <QActionGroup>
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
#include <QFrame>
#include <QGridLayout>
#include <QHash>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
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

#include "archiveresultmodel.h"
#include "archivepassworddialog.h"

namespace {

class ArchiveTreeView final : public QTreeView {
public:
    using QTreeView::QTreeView;

protected:
    void drawBranches(QPainter* painter, const QRect& rect, const QModelIndex& index) const override
    {
        if (painter && index.isValid() && (!selectionModel() || !selectionModel()->isSelected(index))) {
            const QVariant bgVar = index.data(Qt::BackgroundRole);
            if (bgVar.canConvert<QBrush>()) {
                const QBrush brush = bgVar.value<QBrush>();
                if (brush.style() != Qt::NoBrush) {
                    painter->fillRect(rect, brush);
                }
            }
        }
        QTreeView::drawBranches(painter, rect, index);
    }
};

} // namespace
#include "archivewriteactions.h"
#include "i18n.h"

namespace {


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
      leftButton_(new QPushButton(i18n::tr("浏览..."), this)),
      rightButton_(new QPushButton(i18n::tr("浏览..."), this)),
      timestampsCheck_(new ToggleSwitch(i18n::tr("同时比较压缩包时间戳"), this)),
      startButton_(new QPushButton(i18n::tr("重新比较"), this)),
      cancelButton_(new QPushButton(i18n::tr("取消"), this)),
      exportButton_(new QPushButton(i18n::tr("导出 JSON"), this)),
      extractLeftButton_(new QPushButton(i18n::tr("提取左侧"), this)),
      extractRightButton_(new QPushButton(i18n::tr("提取右侧"), this)),
      unlockButton_(new QPushButton(i18n::tr("输入密码"), this)),
      filterCombo_(new QComboBox(this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      advancedButton_(new QToolButton(this)),
      allButton_(new QToolButton(this)), differencesButton_(new QToolButton(this)),
      sameButton_(new QToolButton(this)),
      treeViewButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      startAction_(new QAction(i18n::tr("重新比较"), this)),
      cancelAction_(new QAction(i18n::tr("取消"), this)),
      leftBrowseAction_(new QAction(i18n::tr("选择左侧压缩包..."), this)),
      rightBrowseAction_(new QAction(i18n::tr("选择右侧压缩包..."), this)),
      exportAction_(new QAction(i18n::tr("导出 JSON..."), this)),
      advancedAction_(new QAction(i18n::tr("高级规则"), this)),
      pairedResults_(new PairedResultView(this)),
      treeView_(new ArchiveTreeView(this)),
      table_(0),
      model_(0),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      comparisonComplete_(false),
      restoring_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        i18n::tr("请选择左右两个压缩包文件（支持 ZIP / TAR / GZ / 7z / RAR）。"), this);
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
    setWindowTitle(i18n::tr("压缩包比较（ZIP / ZIP64 / TAR / GZ / 7z / RAR）"));
    resize(1180, 720);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setObjectName(QStringLiteral("archiveLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("archiveRightPath"));
    quickFilterEdit_->setObjectName(QStringLiteral("archiveQuickFilter"));
    quickFilterEdit_->setPlaceholderText(i18n::tr("筛选条目路径..."));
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
    extractLeftButton_->setToolTip(i18n::tr("将左侧归档中选中的单个条目或目录子树安全提取到本地目录。"));
    extractRightButton_->setToolTip(i18n::tr("将右侧归档中选中的单个条目或目录子树安全提取到本地目录。"));
    unlockButton_->setObjectName(QStringLiteral("archiveUnlockButton"));
    unlockButton_->setToolTip(i18n::tr("为加密 ZIP 压缩包输入解密密码（仅存当前标签页内存，不落盘）。"));
    filterCombo_->setObjectName(QStringLiteral("archiveFilter"));
    progressBar_->setObjectName(QStringLiteral("archiveProgress"));
    statusLabel_->setObjectName(QStringLiteral("archiveStatus"));
    advancedButton_->setObjectName(QStringLiteral("archiveAdvancedToggle"));
    advancedButton_->setCheckable(true);
    workflowux::setDisclosureButton(advancedButton_, false, i18n::tr("规则"));
    const QList<QPair<QToolButton*, QPair<QString, QString>>> taskButtons = {
        {allButton_, {QStringLiteral("archiveAll"), i18n::tr("全部")}},
        {differencesButton_, {QStringLiteral("archiveDiffs"), i18n::tr("差异")}},
        {sameButton_, {QStringLiteral("archiveSame"), i18n::tr("相同")}},
        {treeViewButton_, {QStringLiteral("archiveTreeViewButton"), i18n::tr("树形")}},
        {swapButton_, {QStringLiteral("archiveSwap"), i18n::tr("交换")}}
    };
    for (const auto& taskButton : taskButtons) { taskButton.first->setObjectName(taskButton.second.first); taskButton.first->setText(taskButton.second.second); }
    allButton_->setCheckable(true); differencesButton_->setCheckable(true); sameButton_->setCheckable(true); allButton_->setChecked(true);
    treeViewButton_->setCheckable(true);
    treeViewButton_->setChecked(true);
    expandAllButton_ = new QToolButton(this);
    expandAllButton_->setObjectName(QStringLiteral("archiveExpandAll"));
    expandAllButton_->setText(i18n::tr("展开"));
    expandAllButton_->setToolTip(i18n::tr("展开压缩包内全部目录节点"));
    collapseAllButton_ = new QToolButton(this);
    collapseAllButton_->setObjectName(QStringLiteral("archiveCollapseAll"));
    collapseAllButton_->setText(i18n::tr("折叠"));
    collapseAllButton_->setToolTip(i18n::tr("折叠压缩包内全部目录节点"));
    for (QToolButton* pill : {allButton_, differencesButton_, sameButton_, treeViewButton_}) {
        pill->setProperty("filterPill", true);
    }
    treeView_->setObjectName(QStringLiteral("archiveTreeView"));
    initTreeModel();
    treeView_->setAlternatingRowColors(false);
    treeView_->setUniformRowHeights(true);
    treeView_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    treeView_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    smoothscroll::install(treeView_);
    const QFontMetrics archFm(treeView_->font());
    const QFontMetrics archMonoFm(apptheme::monoFont(9));
    const int archPathW = qBound(260, archFm.horizontalAdvance(i18n::tr("compare_source_v650/Source/README.md")) + 24, 380);
    const int archStatusW = qMax(76, archFm.horizontalAdvance(i18n::tr("含差异")) + 20);
    const int archSizeW = qMax(98, archMonoFm.horizontalAdvance(QStringLiteral("999.99 MB")) + 22);
    const int archCompW = qMax(136, archMonoFm.horizontalAdvance(QStringLiteral("99.9 MB / 99.9 MB")) + 28);
    const int archTimeW = qMax(168, archMonoFm.horizontalAdvance(QStringLiteral("2026-12-31 23:59:59")) + 16);
    const int archMethodW = qMax(92, archFm.horizontalAdvance(i18n::tr("Deflate / Store")) + 14);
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
    workflowux::persistHeaderWidths(treeView_->header(), QStringLiteral("archive_tree_hdr"));
    treeView_->setVisible(true);
    pairedResults_->setObjectName(QStringLiteral("archivePairedResults"));
    pairedResults_->setVisible(false);
    pairedResults_->setSideTitles(i18n::tr("左侧归档 A"), i18n::tr("右侧归档 B"));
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

    filterCombo_->addItem(i18n::tr("全部"));
    filterCombo_->addItem(i18n::tr("仅差异和单侧"));
    filterCombo_->addItem(i18n::tr("仅相同"));
    filterCombo_->addItem(i18n::tr("仅左侧"));
    filterCombo_->addItem(i18n::tr("仅右侧"));
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(i18n::tr("A"), this);
    QLabel* rightPathLabel = new QLabel(i18n::tr("B"), this);
    leftPathLabel->setToolTip(i18n::tr("左侧归档 A"));
    rightPathLabel->setToolTip(i18n::tr("右侧归档 B"));
    leftPathLabel->setObjectName(QStringLiteral("archiveLeftPathLabel"));
    rightPathLabel->setObjectName(QStringLiteral("archiveRightPathLabel"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_, i18n::tr("左侧归档路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_, i18n::tr("右侧归档路径"));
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
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary, i18n::tr("规则"));
    controls->addButton(treeViewButton_, ResponsiveCommandBar::WideOnly, i18n::tr("树形"));
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    pairedResults_->attachNav(controls);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary, i18n::tr("交换"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, i18n::tr("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(startButton_, cancelButton_, false);
    controls->addButton(extractLeftButton_, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(extractRightButton_, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(unlockButton_, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(exportButton_, ResponsiveCommandBar::OverflowOnly);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addAuxiliaryWidget(quickFilterEdit_, ResponsiveCommandBar::Secondary);

    filterCombo_->setVisible(false);
    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->setVisible(false);

    rulesDialog_ = new SessionRulesDialog(i18n::tr("压缩包比较规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("archiveRulesDialog"));
    auto* archRulesTab = new QWidget(rulesDialog_);
    auto* archRulesLay = new QVBoxLayout(archRulesTab);
    archRulesLay->setContentsMargins(0, 0, 0, 0);
    archRulesLay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("条目比对选项"), {timestampsCheck_}, archRulesTab));
    rulesDialog_->addTab(i18n::tr("压缩包规则"), archRulesTab);
    rulesDialog_->setApplyHandler([this]() {
        notifyInputsChanged();
        if (!busy() && !restoring_ && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    });
    const int archCrcW = qMax(96, archMonoFm.horizontalAdvance(QStringLiteral("0xFFFFFFFF")) + 18);
    const int archSingleMethodW = qMax(78, archFm.horizontalAdvance(i18n::tr("Deflate")) + 18);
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
    pairedResults_->persistLayout(QStringLiteral("archive"));
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    auto* encBanner = new QFrame(sessionContent);
    encBanner->setObjectName(QStringLiteral("archiveEncryptedBanner"));
    encBanner->setProperty("inlineBanner", true);
    auto* encLay = new QHBoxLayout(encBanner);
    encLay->setContentsMargins(10, 4, 10, 4);
    encLay->setSpacing(8);
    encryptedBannerLabel_ = new QLabel(encBanner);
    encryptedBannerLabel_->setObjectName(QStringLiteral("archiveEncryptedBannerLabel"));
    encryptedBannerUnlockBtn_ = new QPushButton(i18n::tr("输入密码解锁"), encBanner);
    encryptedBannerUnlockBtn_->setObjectName(QStringLiteral("archiveEncryptedBannerUnlockBtn"));
    encryptedBannerUnlockBtn_->setProperty("primaryAction", true);
    encryptedBannerUnlockBtn_->setProperty("compactAction", true);
    encLay->addWidget(encryptedBannerLabel_, 1);
    encLay->addWidget(encryptedBannerUnlockBtn_, 0);
    encBanner->setVisible(false);
    encryptedBanner_ = encBanner;
    connect(encryptedBannerUnlockBtn_, &QPushButton::clicked,
            this, &ArchiveComparePage::promptUnlockEncryptedArchive);

    QWidget* treeBar = new QWidget(sessionContent);
    treeBar->setObjectName(QStringLiteral("archiveTreeActionBar"));
    treeBar->setProperty("flatActionBar", true);
    QHBoxLayout* treeBarLayout = new QHBoxLayout(treeBar);
    treeBarLayout->setContentsMargins(6, 2, 6, 2);
    treeBarLayout->setSpacing(6);
    QLabel* treeBarHint = new QLabel(i18n::tr("目录树视图"), treeBar);
    treeBarHint->setProperty("paneHeader", true);
    treeBarLayout->addWidget(treeBarHint);
    expandAllButton_->setProperty("filterPill", true);
    collapseAllButton_->setProperty("filterPill", true);
    treeBarLayout->addWidget(expandAllButton_);
    treeBarLayout->addWidget(collapseAllButton_);
    treeBarLayout->addStretch(1);
    treeBar->setMinimumHeight(26);
    treeBar->setVisible(treeViewButton_->isChecked());
    sessionContentLayout->addWidget(encryptedBanner_);
    sessionContentLayout->addWidget(pairedResults_);
    sessionContentLayout->addWidget(treeBar);
    sessionContentLayout->addWidget(treeView_);

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    viewAllAction_ = new QAction(i18n::tr("显示全部条目"), this);
    viewDiffsAction_ = new QAction(i18n::tr("仅显示差异和单侧"), this);
    viewSameAction_ = new QAction(i18n::tr("仅显示相同条目"), this);
    auto* viewFilterGroup = new QActionGroup(this);
    viewFilterGroup->setExclusive(true);
    for (QAction* a : {viewAllAction_, viewDiffsAction_, viewSameAction_}) {
        a->setCheckable(true);
        viewFilterGroup->addAction(a);
    }
    viewAllAction_->setChecked(true);
    connect(viewAllAction_, &QAction::triggered, allButton_, &QToolButton::click);
    connect(viewDiffsAction_, &QAction::triggered, differencesButton_, &QToolButton::click);
    connect(viewSameAction_, &QAction::triggered, sameButton_, &QToolButton::click);

    treeViewAction_ = new QAction(i18n::tr("树形目录视图"), this);
    treeViewAction_->setCheckable(true);
    treeViewAction_->setChecked(treeViewButton_->isChecked());
    connect(treeViewAction_, &QAction::toggled, treeViewButton_, &QToolButton::setChecked);
    connect(treeViewButton_, &QToolButton::toggled, treeViewAction_, [this](bool on) {
        if (treeViewAction_ && treeViewAction_->isChecked() != on) {
            QSignalBlocker b(treeViewAction_);
            treeViewAction_->setChecked(on);
        }
    });
    expandAllAction_ = new QAction(i18n::tr("展开全部目录"), this);
    collapseAllAction_ = new QAction(i18n::tr("折叠全部目录"), this);
    connect(expandAllAction_, &QAction::triggered, this, &ArchiveComparePage::expandTreeSafely);
    connect(collapseAllAction_, &QAction::triggered, treeView_, &QTreeView::collapseAll);

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, startAction_},
                             {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_},
                          {QString(), nullptr, rightBrowseAction_},
                          {QString(), nullptr, exportAction_}};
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
        i18n::tr("压缩包比较 (ZIP/TAR/GZ/7z/RAR)"), shellCommands, menus);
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
    connect(expandAllButton_, &QToolButton::clicked, this, &ArchiveComparePage::expandTreeSafely);
    connect(collapseAllButton_, &QToolButton::clicked, treeView_, &QTreeView::collapseAll);
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(timestampsCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (rulesDialog_ && rulesDialog_->isEditing()) return;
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
    connect(allButton_, &QToolButton::clicked, this, [this]() {
        filterCombo_->setCurrentIndex(0);
        allButton_->setChecked(true); differencesButton_->setChecked(false); sameButton_->setChecked(false);
        if (viewAllAction_) { QSignalBlocker b(viewAllAction_); viewAllAction_->setChecked(true); }
    });
    connect(differencesButton_, &QToolButton::clicked, this, [this]() {
        filterCombo_->setCurrentIndex(1);
        allButton_->setChecked(false); differencesButton_->setChecked(true); sameButton_->setChecked(false);
        if (viewDiffsAction_) { QSignalBlocker b(viewDiffsAction_); viewDiffsAction_->setChecked(true); }
    });
    connect(sameButton_, &QToolButton::clicked, this, [this]() {
        filterCombo_->setCurrentIndex(2);
        allButton_->setChecked(false); differencesButton_->setChecked(false); sameButton_->setChecked(true);
        if (viewSameAction_) { QSignalBlocker b(viewSameAction_); viewSameAction_->setChecked(true); }
    });
    connect(swapButton_, &QToolButton::clicked, this, &ArchiveComparePage::swapSides);
    connect(pairedResults_, &PairedResultView::rowActivated,
            this, &ArchiveComparePage::openSelectedEntry);
    if (table_->selectionModel()) {
        connect(table_->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
                [this](const QModelIndex& current, const QModelIndex&) {
            if (syncingSelection_ || !treeView_->isVisible() || !current.isValid()) return;
            const int diffIdx = current.siblingAtColumn(0).data(Qt::UserRole).toInt();
            syncingSelection_ = true;
            selectTreeDiffIndex(diffIdx);
            syncingSelection_ = false;
        });
    }
    if (treeView_->selectionModel()) {
        connect(treeView_->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
                [this](const QModelIndex& current, const QModelIndex&) {
            if (syncingSelection_ || !current.isValid()) return;
            syncPairedRowFromTreeIndex(current);
        });
    }
    connect(treeView_, &QTreeView::doubleClicked, this, &ArchiveComparePage::openTreeIndex);
    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Enter}) {
        auto* openTreeSc = new QShortcut(QKeySequence(key), treeView_);
        openTreeSc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(openTreeSc, &QShortcut::activated, this, [this]() {
            if (treeView_ && treeView_->isVisible()) {
                openTreeIndex(treeView_->currentIndex());
            }
        });
    }
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(focusFilterSc, QStringLiteral("find"), QKeySequence::Find);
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
    treeEmptyOverlay_->setTitle(i18n::tr("开始压缩包比较"));
    treeEmptyOverlay_->setDescription(i18n::tr("拖入两个 ZIP / TAR / GZ / 7z / RAR 压缩包，按树形目录或平铺清单对比条目与 CRC"));
    treeEmptyOverlay_->setAction(i18n::tr("选择左侧压缩包"), [this]() { browseLeft(); });
    treeEmptyOverlay_->attachTo(treeView_->viewport());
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
    workflowux::configureExport(exportButton_, i18n::tr("本次成功比较的全部压缩包条目，不受显示筛选影响"));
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
    return (taskHost_ && taskHost_->isRunning()) || writeBusy_;
}

void ArchiveComparePage::openSelectedEntry(int row, int)
{
    if (busy() || !model_) return;
    const QModelIndex idx = model_->index(row, 0);
    const int diffIndex = idx.isValid() ? idx.data(Qt::UserRole).toInt() : -1;
    openDiffEntryAsync(diffIndex, 0);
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
    setDropStatus(i18n::tr("归档比较正在运行，请等待任务结束后再替换输入。"));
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
        setDropStatus(i18n::tr("请拖入一个或两个本地压缩包文件（ZIP / TAR / 7z / RAR）。"));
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
    ArchiveSessionState s;
    s.leftPath = leftEdit_->text();
    s.rightPath = rightEdit_->text();
    s.compareTimestamps = timestampsCheck_->isChecked();
    return s.toJson();
}

bool ArchiveComparePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = i18n::tr("归档任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    const ArchiveSessionState s = ArchiveSessionState::fromJson(state);
    restoring_ = true;
    leftEdit_->setText(s.leftPath);
    rightEdit_->setText(s.rightPath);
    timestampsCheck_->setChecked(s.compareTimestamps);
    restoring_ = false;
    return true;
}

void ArchiveComparePage::browseLeft()
{
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择左侧压缩包"), leftEdit_->text(), rightEdit_->text(),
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
        this, i18n::tr("选择右侧压缩包"), rightEdit_->text(), leftEdit_->text(),
        QStringLiteral("archive"), formatregistry::fileDialogFilter(QStringLiteral("archive")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

