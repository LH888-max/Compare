#include "archivecomparedialog.h"

#include "apptheme.h"
#include "archiveextract.h"
#include "archivereport.h"
#include "asynctaskhost.h"
#include "formatregistry.h"
#include "pairedresultview.h"
#include "printbus.h"
#include "responsivecommandbar.h"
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
#include <QTimeZone>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

#include "archivecomparedialog_model.h"
#include "archivewriteactions.h"

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

} // namespace

ArchiveCompareDialog::ArchiveCompareDialog(const QString& leftPath,
                                           const QString& rightPath,
                                           QWidget* parent,
                                           const workflowux::AppMenus& menus)
    : QDialog(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      quickFilterEdit_(new QLineEdit(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      timestampsCheck_(new QCheckBox(text("同时比较压缩包时间戳"), this)),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      exportButton_(new QPushButton(text("导出 JSON"), this)),
      extractLeftButton_(new QPushButton(text("提取左侧..."), this)),
      extractRightButton_(new QPushButton(text("提取右侧..."), this)),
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
      treeView_(new QTreeWidget(this)),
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
    connect(startAction_, &QAction::triggered, this, &ArchiveCompareDialog::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &ArchiveCompareDialog::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &ArchiveCompareDialog::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &ArchiveCompareDialog::browseRight);
    connect(exportAction_, &QAction::triggered, this, &ArchiveCompareDialog::exportReport);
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
    filterCombo_->setObjectName(QStringLiteral("archiveFilter"));
    progressBar_->setObjectName(QStringLiteral("archiveProgress"));
    statusLabel_->setObjectName(QStringLiteral("archiveStatus"));
    advancedButton_->setObjectName(QStringLiteral("archiveAdvancedToggle"));
    advancedButton_->setText(text("规则"));
    advancedButton_->setProperty("sectionToggle", true);
    advancedButton_->setCheckable(true);
    advancedButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advancedButton_->setArrowType(Qt::RightArrow);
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
    treeView_->setHeaderLabels({text("路径 / 目录"), text("状态"), text("左侧大小"),
                                text("右侧大小"), text("压缩后"), text("左侧修改时间"),
                                text("右侧修改时间"), text("方法")});
    treeView_->setAlternatingRowColors(true);
    treeView_->setUniformRowHeights(true);
    treeView_->header()->setSectionResizeMode(QHeaderView::Interactive);
    treeView_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    treeView_->setColumnWidth(1, 76);
    treeView_->setColumnWidth(2, 92);
    treeView_->setColumnWidth(3, 92);
    treeView_->setColumnWidth(4, 118);
    treeView_->setColumnWidth(5, 158);
    treeView_->setColumnWidth(6, 158);
    treeView_->setColumnWidth(7, 92);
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
    QLabel* leftPathLabel = new QLabel(text("左侧 A"), this);
    QLabel* rightPathLabel = new QLabel(text("右侧 B"), this);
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

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("archiveCommandBar"), this);
    controls->addButton(allButton_, ResponsiveCommandBar::Essential, text("全部"));
    controls->addButton(differencesButton_, ResponsiveCommandBar::Essential, text("差异"));
    controls->addButton(sameButton_, ResponsiveCommandBar::WideOnly, text("相同"));
    controls->addButton(treeViewButton_, ResponsiveCommandBar::WideOnly, text("树形"));
    pairedResults_->attachNav(controls);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary, text("交换"));
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary, text("规则"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));
    controls->addButton(extractLeftButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(extractRightButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    controls->addAuxiliaryWidget(quickFilterEdit_, ResponsiveCommandBar::Secondary);

    timestampsCheck_->setVisible(false);
    filterCombo_->setVisible(false);
    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QHBoxLayout* sessionAdvancedLayout = new QHBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(6);
    sessionAdvancedLayout->addWidget(timestampsCheck_);
    sessionAdvancedLayout->addStretch(1);
    sessionAdvancedRow->setVisible(false);
    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, 64);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->setColumnWidth(2, 82);
        view->setColumnWidth(3, 82);
        view->setColumnWidth(4, 82);
        view->setColumnWidth(5, 82);
        view->setColumnWidth(6, 134);
        view->setColumnWidth(7, 134);
        view->setColumnWidth(8, 92);
        view->setColumnWidth(9, 92);
        view->setColumnWidth(10, 76);
        view->setColumnWidth(11, 76);
    }
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    QWidget* treeBar = new QWidget(sessionContent);
    treeBar->setObjectName(QStringLiteral("archiveTreeActionBar"));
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
    treeBar->setFixedHeight(26);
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
    connect(leftEdit_, &QLineEdit::textChanged, this, &ArchiveCompareDialog::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &ArchiveCompareDialog::notifyInputsChanged);
    connect(quickFilterEdit_, &QLineEdit::textChanged, this, &ArchiveCompareDialog::populateTable);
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
    connect(expandAllButton_, &QToolButton::clicked, treeView_, &QTreeWidget::expandAll);
    connect(collapseAllButton_, &QToolButton::clicked, treeView_, &QTreeWidget::collapseAll);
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
    connect(leftButton_, &QPushButton::clicked, this, &ArchiveCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &ArchiveCompareDialog::browseRight);
    connect(startButton_, &QPushButton::clicked, this, &ArchiveCompareDialog::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &ArchiveCompareDialog::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &ArchiveCompareDialog::exportReport);
    connect(extractLeftButton_, &QPushButton::clicked, this, [this]() { promptExtractSelected(false); });
    connect(extractRightButton_, &QPushButton::clicked, this, [this]() { promptExtractSelected(true); });
    setupExtractContextMenus();
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ArchiveCompareDialog::applyFilter);
    connect(allButton_, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(0); allButton_->setChecked(true); differencesButton_->setChecked(false); sameButton_->setChecked(false); });
    connect(differencesButton_, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(1); allButton_->setChecked(false); differencesButton_->setChecked(true); sameButton_->setChecked(false); });
    connect(sameButton_, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(2); allButton_->setChecked(false); differencesButton_->setChecked(false); sameButton_->setChecked(true); });
    connect(swapButton_, &QToolButton::clicked, this, &ArchiveCompareDialog::swapSides);
    connect(pairedResults_, &PairedResultView::rowActivated,
            this, &ArchiveCompareDialog::openSelectedEntry);
    if (table_->selectionModel()) {
        connect(table_->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
                [this](const QModelIndex& current, const QModelIndex&) {
            if (!treeView_->isVisible() || !current.isValid()) return;
            const int diffIdx = current.siblingAtColumn(0).data(Qt::UserRole).toInt();
            QTreeWidgetItemIterator it(treeView_);
            while (*it) {
                if (!(*it)->data(0, Qt::UserRole + 1).toBool()
                    && (*it)->data(0, Qt::UserRole + 2).toInt() == diffIdx) {
                    treeView_->setCurrentItem(*it);
                    treeView_->scrollToItem(*it, QAbstractItemView::PositionAtCenter);
                    break;
                }
                ++it;
            }
        });
    }
    connect(treeView_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item || item->data(0, Qt::UserRole + 1).toBool()) return;
        const int diffIdx = item->data(0, Qt::UserRole + 2).toInt();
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
    connect(advancedButton_, &QToolButton::toggled, this,
            [this, sessionAdvancedRow](bool checked) {
        sessionAdvancedRow->setVisible(checked);
        timestampsCheck_->setVisible(checked);
        advancedButton_->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    });
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView(), treeView_});
    workflowux::configureExport(exportButton_, text("本次成功比较的全部压缩包条目，不受显示筛选影响"));
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                allButton_, differencesButton_, sameButton_,
                                swapButton_, advancedButton_, startButton_, cancelButton_,
                                exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

ArchiveCompareDialog::~ArchiveCompareDialog()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
    delete extractDir_;
}

bool ArchiveCompareDialog::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void ArchiveCompareDialog::openSelectedEntry(int row, int)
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
        extractDir_ = new QTemporaryDir();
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
        if (!archivecompare::extractEntry(leftEdit_->text().trimmed(), diff.left.path,
                                          leftOut, kMaxExtractBytes, &error)) {
            statusLabel_->setText(text("提取左侧压缩包条目失败：") + error);
            return;
        }
    }
    if (diff.hasRight) {
        const QString name = QFileInfo(diff.right.path).fileName();
        rightOut = extractDir_->filePath(
            QStringLiteral("right_%1/%2").arg(seq).arg(name.isEmpty() ? QStringLiteral("entry.bin") : name));
        if (!archivecompare::extractEntry(rightEdit_->text().trimmed(), diff.right.path,
                                          rightOut, kMaxExtractBytes, &error)) {
            statusLabel_->setText(text("提取右侧压缩包条目失败：") + error);
            return;
        }
    }
    statusLabel_->setText(text("已提取压缩包条目内容并在新标签页打开。"));
    emit openFilesRequested(leftOut, rightOut);
}

void ArchiveCompareDialog::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

bool ArchiveCompareDialog::canRecompare() const
{
    return !busy();
}

void ArchiveCompareDialog::recompare()
{
    if (canRecompare()) startCompare();
}

QString ArchiveCompareDialog::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void ArchiveCompareDialog::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

bool ArchiveCompareDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("归档比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void ArchiveCompareDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> ArchiveCompareDialog::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
}

void ArchiveCompareDialog::dropFiles(const QStringList& paths, std::optional<bool> side)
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

QJsonObject ArchiveCompareDialog::sessionState() const
{
    return {
        {QStringLiteral("archiveLeftPath"), leftEdit_->text()},         {QStringLiteral("archiveRightPath"), rightEdit_->text()},         {QStringLiteral("archiveCompareTimestamps"), timestampsCheck_->isChecked()}
    };
}

bool ArchiveCompareDialog::restoreState(const QJsonObject& state, QString* error)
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

void ArchiveCompareDialog::browseLeft()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择左侧压缩包"), QString(), formatregistry::fileDialogFilter(QStringLiteral("archive")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ArchiveCompareDialog::swapSides()
{
    if (busy()) return;
    const QString left = leftEdit_->text(); leftEdit_->setText(rightEdit_->text());
    rightEdit_->setText(left); if (comparisonComplete_) startCompare();
}

void ArchiveCompareDialog::browseRight()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择右侧压缩包"), QString(), formatregistry::fileDialogFilter(QStringLiteral("archive")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ArchiveCompareDialog::exportReport()
{
    const QString path = QFileDialog::getSaveFileName(
        this, text("导出压缩包比较报告"), QString(), text("JSON 报告 (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    archivecompare::ArchiveCompareResult result;
    result.ok = comparisonComplete_;
    result.differences = differences_;
    QString error;
    if (!archivecompare::saveArchiveReportJson(path, leftEdit_->text().trimmed(),
                                               rightEdit_->text().trimmed(), result, &error)) {
        QMessageBox::critical(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("压缩包比较报告已保存：") + path);
}

void ArchiveCompareDialog::runCompare()
{
    startCompare();
}

void ArchiveCompareDialog::startCompare()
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
    comparisonComplete_ = false;
    model_->clearAndReset(&differences_);
    treeView_->clear();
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
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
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

void ArchiveCompareDialog::cancelCompare()
{
    if (!busy()) {
        return;
    }
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消压缩包比较..."));
}

void ArchiveCompareDialog::updateProgress(const QString& phase,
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

void ArchiveCompareDialog::comparisonCompleted(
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
    QString summary = text("压缩包比较完成：相同 %1，差异或单侧 %2。内容依据未压缩大小与 ZIP CRC32 判断。")
        .arg(equalCount)
        .arg(differences_.size() - equalCount);
    if (encryptedCount > 0) {
        summary += text("（含 %1 个已加密条目，仅显示目录与元数据）").arg(encryptedCount);
    }
    statusLabel_->setText(summary);
}

void ArchiveCompareDialog::comparisonCanceled()
{
    comparisonComplete_ = false;
    statusLabel_->setText(text("压缩包比较已取消。"));
}

void ArchiveCompareDialog::comparisonFailed(const QString& error)
{
    comparisonComplete_ = false;
    statusLabel_->setText(text("压缩包比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void ArchiveCompareDialog::applyFilter(int)
{
    populateTable();
    if (!differences_.isEmpty()) {
        statusLabel_->setText(text("当前显示 %1 / %2 个压缩包条目。")
                                  .arg(model_->rowCount())
                                  .arg(differences_.size()));
    }
}

void ArchiveCompareDialog::setRunning(bool running)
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
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && comparisonComplete_);
    advancedAction_->setEnabled(!running);
    emit busyChanged();
}

void ArchiveCompareDialog::populateTable()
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

namespace {

QString formatBytes(quint64 bytes)
{
    if (bytes < 1024ull) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024ull * 1024ull) {
        return QStringLiteral("%1 KB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    }
    if (bytes < 1024ull * 1024ull * 1024ull) {
        return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 2);
    }
    return QStringLiteral("%1 GB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

QString sizeText(bool available, quint64 size)
{
    return available ? formatBytes(size) : text("-");
}

QString timeText(bool available, const archivecompare::ArchiveEntry& entry)
{
    if (!available) return text("-");
    const qint64 ms = entry.modifiedMs >= 0
        ? entry.modifiedMs
        : archivecompare::dosTimestampToMs(entry.dosTimestamp);
    if (ms < 0) return text("-");
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::systemTimeZone())
        .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

QString crcText(bool available, quint32 crc32)
{
    return available
        ? text("0x") + QString::number(crc32, 16).rightJustified(8, QLatin1Char('0')).toUpper()
        : text("-");
}

printbus::PrintJob buildArchivePrintJob(
    const QString& leftPath,
    const QString& rightPath,
    const QVector<archivecompare::ArchiveDifference>& differences,
    bool includeCount)
{
    QVector<QStringList> rows;
    rows.reserve(differences.size());
    for (const auto& d : differences) {
        const QString p = d.hasLeft ? d.left.path : d.right.path;
        rows.append(QStringList{
            archivecompare::statusName(d.status), p,
            d.hasLeft ? QString::number(d.left.uncompressedSize) : QStringLiteral("-"),
            d.hasRight ? QString::number(d.right.uncompressedSize) : QStringLiteral("-"),
            d.hasLeft && d.hasRight
                ? QStringLiteral("CRC32: %1 / %2")
                      .arg(d.left.crc32, 8, 16, QLatin1Char('0'))
                      .arg(d.right.crc32, 8, 16, QLatin1Char('0'))
                : QString()});
    }
    QVector<QPair<QString, QString>> meta = {
        {text("左侧归档"), leftPath},
        {text("右侧归档"), rightPath}
    };
    if (includeCount) {
        meta.append({text("条目数"), QString::number(differences.size())});
    }
    printbus::PrintJob job;
    job.title = text("归档比较报告");
    job.html = printbus::buildTableHtml(
        job.title, meta,
        {text("状态"), text("条目路径"), text("左侧大小"), text("右侧大小"), text("说明")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Archive_Report.pdf");
    return job;
}

} // namespace

void ArchiveCompareDialog::setupExtractContextMenus()
{
    pairedResults_->setMenuHook([this](QMenu& menu, int row, int) {
        if (busy() || !comparisonComplete_) return;
        pairedResults_->selectRow(row);
        QString targetPath;
        bool isDir = false;
        bool hasLeft = false;
        bool hasRight = false;
        if (!selectedArchiveTarget(&targetPath, &isDir, &hasLeft, &hasRight)) return;
        if (!isDir) {
            QAction* openAct = menu.addAction(text("打开比较 / 查看内容 (Enter)"));
            connect(openAct, &QAction::triggered, this, [this, row]() { openSelectedEntry(row, 0); });
            menu.addSeparator();
        }
        QAction* leftAct = menu.addAction(
            isDir ? text("提取左侧目录子树到...") : text("提取左侧条目到..."));
        leftAct->setEnabled(hasLeft);
        connect(leftAct, &QAction::triggered, this, [this]() { promptExtractSelected(false); });
        QAction* rightAct = menu.addAction(
            isDir ? text("提取右侧目录子树到...") : text("提取右侧条目到..."));
        rightAct->setEnabled(hasRight);
        connect(rightAct, &QAction::triggered, this, [this]() { promptExtractSelected(true); });
        archivewriteactions::populateContextMenu(
            menu,
            this,
            {leftEdit_->text().trimmed(), rightEdit_->text().trimmed(), targetPath, isDir, hasLeft, hasRight},
            [this]() { recompare(); });
    });

    treeView_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(treeView_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (busy() || !comparisonComplete_) return;
        QString targetPath;
        bool isDir = false;
        bool hasLeft = false;
        bool hasRight = false;
        if (!selectedArchiveTarget(&targetPath, &isDir, &hasLeft, &hasRight)) return;
        QMenu menu(this);
        QAction* leftAct = menu.addAction(
            isDir ? text("提取左侧目录子树到...") : text("提取左侧条目到..."));
        leftAct->setEnabled(hasLeft);
        connect(leftAct, &QAction::triggered, this, [this]() { promptExtractSelected(false); });
        QAction* rightAct = menu.addAction(
            isDir ? text("提取右侧目录子树到...") : text("提取右侧条目到..."));
        rightAct->setEnabled(hasRight);
        connect(rightAct, &QAction::triggered, this, [this]() { promptExtractSelected(true); });
        archivewriteactions::populateContextMenu(
            menu,
            this,
            {leftEdit_->text().trimmed(), rightEdit_->text().trimmed(), targetPath, isDir, hasLeft, hasRight},
            [this]() { recompare(); });
        menu.exec(treeView_->viewport()->mapToGlobal(pos));
    });
}

bool ArchiveCompareDialog::selectedArchiveTarget(QString* outPath,
                                                 bool* outIsDir,
                                                 bool* outHasLeft,
                                                 bool* outHasRight) const
{
    if (treeView_->isVisible()) {
        QTreeWidgetItem* item = treeView_->currentItem();
        if (!item) return false;
        const QString p = item->data(0, Qt::UserRole).toString();
        const bool isDir = item->data(0, Qt::UserRole + 1).toBool();
        const int diffIdx = item->data(0, Qt::UserRole + 2).toInt();
        if (p.isEmpty()) return false;
        if (outPath) *outPath = p;
        if (outIsDir) *outIsDir = isDir;
        if (!isDir && diffIdx >= 0 && diffIdx < differences_.size()) {
            if (outHasLeft) *outHasLeft = differences_.at(diffIdx).hasLeft;
            if (outHasRight) *outHasRight = differences_.at(diffIdx).hasRight;
        } else {
            bool anyLeft = false;
            bool anyRight = false;
            const QString prefixSlash = p + QLatin1Char('/');
            for (const auto& d : differences_) {
                if (d.hasLeft && (QDir::fromNativeSeparators(d.left.path).startsWith(prefixSlash, Qt::CaseInsensitive)
                                  || QString::compare(QDir::fromNativeSeparators(d.left.path), p, Qt::CaseInsensitive) == 0)) {
                    anyLeft = true;
                }
                if (d.hasRight && (QDir::fromNativeSeparators(d.right.path).startsWith(prefixSlash, Qt::CaseInsensitive)
                                   || QString::compare(QDir::fromNativeSeparators(d.right.path), p, Qt::CaseInsensitive) == 0)) {
                    anyRight = true;
                }
            }
            if (outHasLeft) *outHasLeft = anyLeft;
            if (outHasRight) *outHasRight = anyRight;
        }
        return true;
    }

    const QModelIndex idx = table_ ? table_->currentIndex() : QModelIndex();
    const int diffIdx = idx.isValid() ? idx.siblingAtColumn(0).data(Qt::UserRole).toInt() : -1;
    if (diffIdx < 0 || diffIdx >= differences_.size()) return false;
    const auto& d = differences_.at(diffIdx);
    const auto& entry = d.hasLeft ? d.left : d.right;
    if (outPath) *outPath = entry.path;
    if (outIsDir) *outIsDir = entry.directory;
    if (outHasLeft) *outHasLeft = d.hasLeft;
    if (outHasRight) *outHasRight = d.hasRight;
    return true;
}

void ArchiveCompareDialog::promptExtractSelected(bool rightSide)
{
    if (busy() || !comparisonComplete_) return;
    QString targetPath;
    bool isDir = false;
    bool hasLeft = false;
    bool hasRight = false;
    if (!selectedArchiveTarget(&targetPath, &isDir, &hasLeft, &hasRight)) {
        statusLabel_->setText(text("请先在列表或树形视图中选中要提取的条目或目录。"));
        return;
    }
    if ((rightSide && !hasRight) || (!rightSide && !hasLeft)) {
        statusLabel_->setText(rightSide ? text("选中条目仅存在于左侧归档。")
                                        : text("选中条目仅存在于右侧归档。"));
        return;
    }
    const QString outDir = QFileDialog::getExistingDirectory(
        this, rightSide ? text("选择右侧提取目标目录") : text("选择左侧提取目标目录"));
    if (outDir.isEmpty()) return;
    extractPathTo(rightSide, targetPath, isDir, outDir);
}

bool ArchiveCompareDialog::extractPathTo(bool rightSide,
                                         const QString& entryPath,
                                         bool isDirectory,
                                         const QString& targetDir)
{
    if (busy()) return false;
    const QString archivePath = (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
    if (archivePath.isEmpty() || targetDir.trimmed().isEmpty()) return false;

    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在提取归档条目..."));
    auto resultBox = std::make_shared<archivecompare::ArchiveExtractResult>();
    taskHost_->start(
        [archivePath, entryPath, isDirectory, targetDir, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            archivecompare::ArchiveExtractOptions opts;
            *resultBox = archivecompare::extractSubtree(
                archivePath, entryPath, isDirectory, targetDir, opts,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const archivecompare::ArchiveProgress& p) {
                    const int pct = p.entriesTotal == 0
                        ? 1000
                        : static_cast<int>(qMin<quint64>(1000, p.entriesProcessed * 1000 / p.entriesTotal));
                    report(pct, 1000,
                           text("正在提取：%1 / %2 个条目").arg(p.entriesProcessed).arg(p.entriesTotal));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("归档提取失败。") : resultBox->error;
            return out;
        },
        [this, resultBox, targetDir](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) {
                statusLabel_->setText(text("归档提取已取消。"));
            } else if (!out.ok || !resultBox->ok) {
                statusLabel_->setText(text("归档提取失败：") + out.error);
            } else {
                progressBar_->setValue(1000);
                QString msg = text("提取完成：已提取 %1 个文件到 %2")
                    .arg(resultBox->filesExtracted).arg(targetDir);
                if (resultBox->encryptedSkipped > 0) {
                    msg += text("（跳过 %1 个已加密条目）").arg(resultBox->encryptedSkipped);
                }
                statusLabel_->setText(msg);
            }
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
    return true;
}

void ArchiveCompareDialog::rebuildTreeView()
{
    treeView_->clear();
    const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor diffBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor leftBg = apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
    const QColor rightBg = apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
    const QString needle = quickFilterEdit_->text().trimmed();
    const int filter = filterCombo_->currentIndex();
    QHash<QString, QTreeWidgetItem*> folderNodes;
    QHash<QString, quint64> folderLeftBytes;
    QHash<QString, quint64> folderRightBytes;
    QHash<QString, int> folderItemCount;
    for (int i = 0; i < differences_.size(); ++i) {
        const archivecompare::ArchiveDifference& diff = differences_.at(i);
        bool statusOk = true;
        if (filter == 1) statusOk = diff.status != archivecompare::Equal;
        else if (filter == 2) statusOk = diff.status == archivecompare::Equal;
        else if (filter == 3) statusOk = diff.status == archivecompare::LeftOnly;
        else if (filter == 4) statusOk = diff.status == archivecompare::RightOnly;
        if (!statusOk) continue;

        const archivecompare::ArchiveEntry& entry = diff.hasLeft ? diff.left : diff.right;
        if (!needle.isEmpty() && !entry.path.contains(needle, Qt::CaseInsensitive)) {
            continue;
        }
        const QString normPath = QDir::fromNativeSeparators(entry.path);
        const QStringList parts = normPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QTreeWidgetItem* parentItem = nullptr;
        QString accPath;
        for (int p = 0; p + 1 < parts.size(); ++p) {
            accPath = accPath.isEmpty() ? parts.at(p) : (accPath + QLatin1Char('/') + parts.at(p));
            QTreeWidgetItem* dirNode = folderNodes.value(accPath, nullptr);
            if (!dirNode) {
                dirNode = parentItem ? new QTreeWidgetItem(parentItem)
                                     : new QTreeWidgetItem(treeView_);
                dirNode->setText(0, parts.at(p) + QLatin1Char('/'));
                dirNode->setData(0, Qt::UserRole, accPath);
                dirNode->setData(0, Qt::UserRole + 1, true);
                dirNode->setData(0, Qt::UserRole + 2, -1);
                dirNode->setExpanded(true);
                folderNodes.insert(accPath, dirNode);
            }
            if (diff.status != archivecompare::Equal && dirNode->text(1).isEmpty()) {
                dirNode->setText(1, text("含差异"));
            }
            if (!entry.directory) {
                if (diff.hasLeft) folderLeftBytes[accPath] += diff.left.uncompressedSize;
                if (diff.hasRight) folderRightBytes[accPath] += diff.right.uncompressedSize;
                folderItemCount[accPath] += 1;
            }
            parentItem = dirNode;
        }
        const QString leafName = parts.isEmpty() ? normPath : parts.last();
        const bool encrypted = (diff.hasLeft && archivecompare::isEntryEncrypted(diff.left))
            || (diff.hasRight && archivecompare::isEntryEncrypted(diff.right));
        QTreeWidgetItem* leaf = parentItem ? new QTreeWidgetItem(parentItem)
                                           : new QTreeWidgetItem(treeView_);
        leaf->setText(0, encrypted ? (leafName + text(" [已加密]")) : leafName);
        leaf->setData(0, Qt::UserRole, entry.path);
        leaf->setData(0, Qt::UserRole + 1, entry.directory);
        leaf->setData(0, Qt::UserRole + 2, i);
        leaf->setText(1, archivecompare::statusName(diff.status));
        leaf->setText(2, sizeText(diff.hasLeft, diff.left.uncompressedSize));
        leaf->setText(3, sizeText(diff.hasRight, diff.right.uncompressedSize));
        leaf->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        leaf->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
        if (diff.hasLeft) leaf->setToolTip(2, text("%1 字节").arg(diff.left.uncompressedSize));
        if (diff.hasRight) leaf->setToolTip(3, text("%1 字节").arg(diff.right.uncompressedSize));
        const QString compText = (diff.hasLeft && diff.hasRight
                                  && diff.left.compressedSize == diff.right.compressedSize)
            ? formatBytes(diff.left.compressedSize)
            : (sizeText(diff.hasLeft, diff.left.compressedSize) + QStringLiteral(" / ")
               + sizeText(diff.hasRight, diff.right.compressedSize));
        leaf->setText(4, compText);
        leaf->setTextAlignment(4, Qt::AlignRight | Qt::AlignVCenter);
        leaf->setText(5, timeText(diff.hasLeft, diff.left));
        leaf->setText(6, timeText(diff.hasRight, diff.right));
        const QString leftM = diff.hasLeft ? archivecompare::compressionMethodName(diff.left.compressionMethod) : text("-");
        const QString rightM = diff.hasRight ? archivecompare::compressionMethodName(diff.right.compressionMethod) : text("-");
        leaf->setText(7, leftM == rightM ? leftM : (leftM + QStringLiteral(" / ") + rightM));
        leaf->setToolTip(0, text("%1\n左侧 CRC: %2 | 右侧 CRC: %3")
                             .arg(entry.path,
                                  crcText(diff.hasLeft, diff.left.crc32),
                                  crcText(diff.hasRight, diff.right.crc32)));
        if (diff.status != archivecompare::Equal) {
            const QColor rowBg = diff.status == archivecompare::LeftOnly ? leftBg
                : diff.status == archivecompare::RightOnly ? rightBg : diffBg;
            for (int c = 0; c < 8; ++c) {
                leaf->setBackground(c, QBrush(rowBg));
            }
        }
    }
    for (auto it = folderNodes.constBegin(); it != folderNodes.constEnd(); ++it) {
        const QString& key = it.key();
        QTreeWidgetItem* node = it.value();
        const quint64 lb = folderLeftBytes.value(key, 0);
        const quint64 rb = folderRightBytes.value(key, 0);
        if (lb > 0) {
            node->setText(2, formatBytes(lb));
            node->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        }
        if (rb > 0) {
            node->setText(3, formatBytes(rb));
            node->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
        }
        if (node->text(1).isEmpty()) {
            node->setText(1, text("相同"));
        }
        const int cnt = folderItemCount.value(key, 0);
        if (cnt > 0) {
            node->setToolTip(0, text("%1（共 %2 项，左侧 %3 / 右侧 %4）")
                                    .arg(key).arg(cnt).arg(formatBytes(lb), formatBytes(rb)));
        }
    }
}

bool ArchiveCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的归档比较结果。");
        return false;
    }
    return printbus::exportPdf(
        buildArchivePrintJob(leftEdit_->text(), rightEdit_->text(), differences_, true), path, error);
}

void ArchiveCompareDialog::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("请先完成归档比较。"));
        return;
    }
    printbus::preview(
        this, buildArchivePrintJob(leftEdit_->text(), rightEdit_->text(), differences_, false));
}

void ArchiveCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("请先完成归档比较。"));
        return;
    }
    printbus::promptExportPdf(
        this, buildArchivePrintJob(leftEdit_->text(), rightEdit_->text(), differences_, false));
}

