#include "executablecomparepage.h"
#include "apptheme.h"
#include "executablecomparepage_model.h"

#include "asynctaskhost.h"
#include "emptystateoverlay.h"
#include "formatregistry.h"
#include "printbus.h"
#include "executablereport.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "toastwidget.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QCheckBox>
#include <QClipboard>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {


QVector<QStringList> buildExecutablePdfRows(const executablecompare::ExecutableCompareResult& result)
{
    QVector<QStringList> rows;
    rows.reserve(result.differences.size() + result.exportDifferences.size() + result.importDifferences.size());
    for (const auto& f : result.differences) {
        rows.append(QStringList{i18n::tr("不同"), f.field, f.leftValue, f.rightValue});
    }
    for (const auto& s : result.exportDifferences) {
        rows.append(QStringList{i18n::tr("导出差异"), s.symbol, s.leftValue, s.rightValue});
    }
    for (const auto& s : result.importDifferences) {
        rows.append(QStringList{i18n::tr("导入差异"), s.group + QStringLiteral(" :: ") + s.symbol, s.leftValue, s.rightValue});
    }
    return rows;
}

} // namespace

ExecutableComparePage::ExecutableComparePage(const QString& leftPath,
                                                 const QString& rightPath,
                                                 QWidget* parent,
                                                 const workflowux::AppMenus& menus)
    : QWidget(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      quickFilterEdit_(new QLineEdit(this)),
      leftButton_(new QPushButton(i18n::tr("浏览..."), this)),
      rightButton_(new QPushButton(i18n::tr("浏览..."), this)),
      startButton_(new QPushButton(i18n::tr("重新比较"), this)),
      cancelButton_(new QPushButton(i18n::tr("取消"), this)),
      exportButton_(new QPushButton(i18n::tr("导出 CSV"), this)),
      differencesOnlyCheck_(new ToggleSwitch(i18n::tr("仅显示不同属性"), this)),
      ignoreTimestampCheck_(new ToggleSwitch(i18n::tr("忽略 PE 链接时间戳（TimeDateStamp）"), this)),
      ignoreChecksumCheck_(new ToggleSwitch(i18n::tr("忽略 PE 校验和（CheckSum）"), this)),
      advancedButton_(new QToolButton(this)),
      allButton_(new QToolButton(this)), differencesButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      startAction_(new QAction(i18n::tr("重新比较"), this)),
      cancelAction_(new QAction(i18n::tr("取消"), this)),
      leftBrowseAction_(new QAction(i18n::tr("选择左侧文件..."), this)),
      rightBrowseAction_(new QAction(i18n::tr("选择右侧文件..."), this)),
      exportAction_(new QAction(i18n::tr("导出 CSV..."), this)),
      differencesAction_(new QAction(i18n::tr("仅显示差异"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      pairedResults_(new PairedResultView(this)),
      table_(0),
      model_(new ExecutableResultModel(this)),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      restoring_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        i18n::tr("请选择左右两个 Windows EXE、DLL 或其他 PE 文件。"), this);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    connect(startAction_, &QAction::triggered, this, &ExecutableComparePage::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &ExecutableComparePage::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &ExecutableComparePage::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &ExecutableComparePage::browseRight);
    connect(exportAction_, &QAction::triggered, this, &ExecutableComparePage::exportReport);
    differencesAction_->setCheckable(true);
    connect(differencesAction_, &QAction::toggled, differencesOnlyCheck_, &QCheckBox::setChecked);
    qRegisterMetaType<executablecompare::ExecutableCompareResult>(
        "executablecompare::ExecutableCompareResult");
    setWindowTitle(i18n::tr("Windows 可执行文件版本信息比较"));
    resize(1100, 680);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setObjectName(QStringLiteral("executableLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("executableRightPath"));
    quickFilterEdit_->setObjectName(QStringLiteral("executableQuickFilter"));
    quickFilterEdit_->setPlaceholderText(i18n::tr("筛选属性或值..."));
    quickFilterEdit_->setClearButtonEnabled(true);
    quickFilterEdit_->setMaximumWidth(200);
    leftButton_->setObjectName(QStringLiteral("executableLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("executableRightBrowse"));
    startButton_->setObjectName(QStringLiteral("executableStartButton"));
    cancelButton_->setObjectName(QStringLiteral("executableCancelButton"));
    exportButton_->setObjectName(QStringLiteral("executableExportButton"));
    differencesOnlyCheck_->setObjectName(QStringLiteral("executableDifferencesOnly"));
    ignoreTimestampCheck_->setObjectName(QStringLiteral("executableIgnoreTimestamp"));
    ignoreTimestampCheck_->setToolTip(i18n::tr("忽略每次重新编译都会变化的 PE 链接时间字段"));
    ignoreChecksumCheck_->setObjectName(QStringLiteral("executableIgnoreChecksum"));
    ignoreChecksumCheck_->setToolTip(i18n::tr("忽略签名或重链接引起的 PE 校验和差异"));
    advancedButton_->setObjectName(QStringLiteral("executableRulesToggle"));
    advancedButton_->setCheckable(true);
    workflowux::setDisclosureButton(advancedButton_, false, i18n::tr("规则"));
    const QList<QPair<QToolButton*, QPair<QString, QString>>> taskButtons = {
        {allButton_, {QStringLiteral("executableAll"), i18n::tr("全部")}},
        {differencesButton_, {QStringLiteral("executableDiffs"), i18n::tr("差异")}},
        {swapButton_, {QStringLiteral("executableSwap"), i18n::tr("交换")}}
    };
    for (const auto& taskButton : taskButtons) {
        taskButton.first->setObjectName(taskButton.second.first);
        taskButton.first->setText(taskButton.second.second);
    }
    allButton_->setCheckable(true); allButton_->setChecked(true);
    differencesButton_->setCheckable(true);
    for (QToolButton* pill : {allButton_, differencesButton_}) {
        pill->setProperty("filterPill", true);
    }
    progressBar_->setObjectName(QStringLiteral("executableProgress"));
    statusLabel_->setObjectName(QStringLiteral("executableStatus"));
    pairedResults_->setObjectName(QStringLiteral("executablePairedResults"));
    pairedResults_->setSideTitles(i18n::tr("左侧 PE 文件 A"), i18n::tr("右侧 PE 文件 B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("executableResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("executableRightResults"));
    model_->setObjectName(QStringLiteral("executableResultsModel"));
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 3}, {2});
    pairedResults_->setSplitRatio(62, 38);
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);

    progressBar_->setRange(0, 2);
    progressBar_->setValue(0);

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(i18n::tr("A"), this);
    QLabel* rightPathLabel = new QLabel(i18n::tr("B"), this);
    leftPathLabel->setToolTip(i18n::tr("左侧可执行文件 A"));
    rightPathLabel->setToolTip(i18n::tr("右侧可执行文件 B"));
    leftPathLabel->setObjectName(QStringLiteral("executableLeftPathLabel"));
    rightPathLabel->setObjectName(QStringLiteral("executableRightPathLabel"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   i18n::tr("左侧可执行文件路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   i18n::tr("右侧可执行文件路径"));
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
    swapButton_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    startButton_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    cancelButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    exportButton_->setIcon(apptheme::icon(apptheme::IconId::Save));
    for (QToolButton* tb : {allButton_, differencesButton_, swapButton_}) {
        tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tb->setIconSize(QSize(14, 14));
    }
    for (QPushButton* pb : {startButton_, cancelButton_, exportButton_}) pb->setIconSize(QSize(14, 14));

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("executableCommandBar"), this);
    auto* filterSeg = new SegmentedGroup(this);
    filterSeg->setObjectName(QStringLiteral("executableFilterSegment"));
    filterSeg->setButtons({allButton_, differencesButton_});
    controls->addWidget(filterSeg);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary, i18n::tr("规则"));
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    pairedResults_->attachNav(controls);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary, i18n::tr("交换"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, i18n::tr("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(startButton_, cancelButton_, false);
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addAuxiliaryWidget(quickFilterEdit_, ResponsiveCommandBar::Secondary);

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->setVisible(false);

    rulesDialog_ = new SessionRulesDialog(i18n::tr("可执行文件比较规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("executableRulesDialog"));
    auto* rulesTab = new QWidget(rulesDialog_);
    auto* rulesLay = new QVBoxLayout(rulesTab);
    rulesLay->setContentsMargins(0, 0, 0, 0);
    rulesLay->setSpacing(10);
    rulesLay->addWidget(SessionRulesDialog::createGroupCard(
        i18n::tr("构建噪音忽略规则"),
        {ignoreTimestampCheck_, ignoreChecksumCheck_}, rulesTab));
    rulesLay->addWidget(SessionRulesDialog::createGroupCard(
        i18n::tr("显示过滤"), {differencesOnlyCheck_}, rulesTab));
    rulesDialog_->addTab(i18n::tr("比较规则"), rulesTab);
    rulesDialog_->setApplyHandler([this]() {
        const bool diffOnly = differencesOnlyCheck_->isChecked();
        allButton_->setChecked(!diffOnly);
        differencesButton_->setChecked(diffOnly);
        if (differencesAction_->isChecked() != diffOnly) {
            QSignalBlocker b(differencesAction_);
            differencesAction_->setChecked(diffOnly);
        }
        notifyInputsChanged();
        populateTable();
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


    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->verticalHeader()->setDefaultSectionSize(24);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
        view->setColumnWidth(0, 290);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Fixed);
        view->setColumnWidth(3, qMax(72, view->fontMetrics().horizontalAdvance(i18n::tr("含差异")) + 24));
        connect(view, &QTableView::clicked, this, [this](const QModelIndex& idx) {
            if (idx.isValid() && model_->isGroupHeaderRow(idx.row())) {
                model_->toggleGroupAtRow(idx.row());
                pairedResults_->refreshNavigation();
            }
        });
    }
    pairedResults_->persistLayout(QStringLiteral("executable"));
    pairedResults_->setEmptyOverlayEnabled(false);
    pairedResults_->setMenuHook([this](QMenu& menu, int row, int) {
        if (model_->isGroupHeaderRow(row)) {
            QAction* toggleGrp = menu.addAction(i18n::tr("展开 / 折叠分组"));
            connect(toggleGrp, &QAction::triggered, this, [this, row]() {
                model_->toggleGroupAtRow(row);
                pairedResults_->refreshNavigation();
            });
        } else {
            const QString field = model_->index(row, 0).data(Qt::DisplayRole).toString();
            const QString leftVal = model_->index(row, 1).data(Qt::DisplayRole).toString();
            const QString rightVal = model_->index(row, 2).data(Qt::DisplayRole).toString();
            QAction* copyPair = menu.addAction(i18n::tr("复制属性对照"));
            connect(copyPair, &QAction::triggered, this, [this, field, leftVal, rightVal]() {
                if (QClipboard* cb = QApplication::clipboard()) {
                    cb->setText(QStringLiteral("%1\t%2\t%3").arg(field, leftVal, rightVal));
                    ToastWidget::showToast(this, i18n::tr("已复制属性对照到剪贴板"));
                }
            });
        }
        if (QFileInfo::exists(inputPath(false))) {
            QAction* revealLeft = menu.addAction(i18n::tr("在资源管理器中显示左侧 PE 文件"));
            connect(revealLeft, &QAction::triggered, this, [this]() { workflowux::revealInExplorer(inputPath(false)); });
        }
        if (QFileInfo::exists(inputPath(true))) {
            QAction* revealRight = menu.addAction(i18n::tr("在资源管理器中显示右侧 PE 文件"));
            connect(revealRight, &QAction::triggered, this, [this]() { workflowux::revealInExplorer(inputPath(true)); });
        }
    });
    emptyOverlay_ = new EmptyStateOverlay(pairedResults_);
    emptyOverlay_->setIcon(apptheme::IconId::ExecutableCompare);
    emptyOverlay_->setTitle(i18n::tr("开始可执行文件比较"));
    emptyOverlay_->setDescription(i18n::tr("拖入两个 Windows EXE / DLL / SYS / OCX 文件，对比版本资源、导入导出表与 PE 结构"));
    emptyOverlay_->setAction(i18n::tr("选择左侧 PE 文件"), [this]() { browseLeft(); });
    emptyOverlay_->attachTo(pairedResults_);
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(pairedResults_);

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    expandAllAction_ = new QAction(i18n::tr("展开全部分组"), this);
    expandAllAction_->setObjectName(QStringLiteral("executableExpandAllAction"));
    collapseAllAction_ = new QAction(i18n::tr("折叠全部分组"), this);
    collapseAllAction_->setObjectName(QStringLiteral("executableCollapseAllAction"));
    connect(expandAllAction_, &QAction::triggered, this, [this]() {
        model_->expandAllGroups();
        pairedResults_->refreshNavigation();
    });
    connect(collapseAllAction_, &QAction::triggered, this, [this]() {
        model_->collapseAllGroups();
        pairedResults_->refreshNavigation();
    });

    auto ensureCollapsedDiffsExpanded = [this]() {
        if (model_->expandGroupsWithDifferences()) {
            pairedResults_->refreshNavigation();
        }
    };
    if (auto* prevBtn = pairedResults_->findChild<QPushButton*>(QStringLiteral("pairedPreviousDifference"))) {
        connect(prevBtn, &QPushButton::pressed, this, ensureCollapsedDiffsExpanded);
    }
    if (auto* nextBtn = pairedResults_->findChild<QPushButton*>(QStringLiteral("pairedNextDifference"))) {
        connect(nextBtn, &QPushButton::pressed, this, ensureCollapsedDiffsExpanded);
    }

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, startAction_},
                             {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_},
                          {QString(), nullptr, rightBrowseAction_},
                          {QString(), nullptr, exportAction_}};
    shellCommands.view = {{QString(), nullptr, differencesAction_},
                          {QString(), nullptr, nullptr},
                          {QString(), nullptr, expandAllAction_},
                          {QString(), nullptr, collapseAllAction_}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        i18n::tr("Windows 可执行文件版本信息比较"), shellCommands, menus);
    layout->addWidget(shell, 1);

    workflowux::setShellAction(allButton_, workflowux::ShellAll);
    workflowux::setShellAction(differencesButton_, workflowux::ShellDifferences);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    connect(leftEdit_, &QLineEdit::textChanged, this, &ExecutableComparePage::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &ExecutableComparePage::notifyInputsChanged);
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    auto* filterDebounce = new QTimer(this);
    filterDebounce->setSingleShot(true);
    filterDebounce->setInterval(150);
    connect(filterDebounce, &QTimer::timeout, this, &ExecutableComparePage::populateTable);
    connect(quickFilterEdit_, &QLineEdit::textChanged, this, [this, filterDebounce](const QString&) {
        if (!quickFilterEdit_->hasFocus() || model_->rowCount() <= 1000) {
            filterDebounce->stop();
            populateTable();
        } else {
            filterDebounce->start();
        }
    });
    connect(leftButton_, &QPushButton::clicked, this, &ExecutableComparePage::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &ExecutableComparePage::browseRight);
    connect(startButton_, &QPushButton::clicked, this, &ExecutableComparePage::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &ExecutableComparePage::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &ExecutableComparePage::exportReport);
    connect(differencesOnlyCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        if (rulesDialog_ && rulesDialog_->isEditing()) return;
        notifyInputsChanged();
        allButton_->setChecked(!checked);
        differencesButton_->setChecked(checked);
        if (differencesAction_->isChecked() != checked) {
            QSignalBlocker b(differencesAction_);
            differencesAction_->setChecked(checked);
        }
        populateTable();
    });
    for (QCheckBox* ck : {ignoreTimestampCheck_, ignoreChecksumCheck_}) {
        connect(ck, &QCheckBox::toggled, this, [this](bool) {
            if (rulesDialog_ && rulesDialog_->isEditing()) return;
            notifyInputsChanged();
            populateTable();
        });
    }
    connect(allButton_, &QToolButton::clicked, this, [this]() {
        differencesOnlyCheck_->setChecked(false);
    });
    connect(differencesButton_, &QToolButton::clicked, this, [this]() {
        differencesOnlyCheck_->setChecked(true);
    });
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(focusFilterSc, QStringLiteral("find"), QKeySequence::Find);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (quickFilterEdit_) {
            quickFilterEdit_->setFocus(Qt::ShortcutFocusReason);
            quickFilterEdit_->selectAll();
        }
    });
    connect(swapButton_, &QToolButton::clicked, this, &ExecutableComparePage::swapSides);
    workflowux::configureExport(exportButton_, i18n::tr("全部已读取的版本和 PE 字段"));
    workflowux::installStandardShortcuts(
        this, startButton_, cancelButton_, nullptr, nullptr,
        [this]() {
            if (quickFilterEdit_ && quickFilterEdit_->hasFocus()) {
                if (!quickFilterEdit_->text().isEmpty()) {
                    quickFilterEdit_->clear();
                }
                if (pairedResults_ && pairedResults_->leftView()) {
                    pairedResults_->leftView()->setFocus(Qt::ShortcutFocusReason);
                }
                return true;
            }
            return false;
        });
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView()});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                allButton_, differencesButton_,
                                swapButton_, startButton_, cancelButton_,
                                exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

ExecutableComparePage::~ExecutableComparePage()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

bool ExecutableComparePage::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void ExecutableComparePage::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

bool ExecutableComparePage::canRecompare() const
{
    return !busy();
}

void ExecutableComparePage::recompare()
{
    if (canRecompare()) startCompare();
}

QString ExecutableComparePage::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void ExecutableComparePage::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

bool ExecutableComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(i18n::tr("可执行文件比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void ExecutableComparePage::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> ExecutableComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
}

void ExecutableComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isFile();
        })) {
        setDropStatus(i18n::tr("请拖入一个或两个本地 PE 文件。"));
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

QJsonObject ExecutableComparePage::sessionState() const
{
    return {
        {QStringLiteral("executableLeftPath"), leftEdit_->text()},
        {QStringLiteral("executableRightPath"), rightEdit_->text()},
        {QStringLiteral("executableDifferencesOnly"), differencesOnlyCheck_->isChecked()},
        {QStringLiteral("executableIgnoreTimestamp"), ignoreTimestampCheck_->isChecked()},
        {QStringLiteral("executableIgnoreChecksum"), ignoreChecksumCheck_->isChecked()}
    };
}

bool ExecutableComparePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = i18n::tr("可执行文件任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("executableLeftPath")).toString());
    rightEdit_->setText(state.value(QStringLiteral("executableRightPath")).toString());
    differencesOnlyCheck_->setChecked(state.value(QStringLiteral("executableDifferencesOnly")).toBool());
    ignoreTimestampCheck_->setChecked(state.value(QStringLiteral("executableIgnoreTimestamp")).toBool());
    ignoreChecksumCheck_->setChecked(state.value(QStringLiteral("executableIgnoreChecksum")).toBool());
    restoring_ = false;
    return true;
}

void ExecutableComparePage::browseLeft()
{
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择左侧 PE 文件"), leftEdit_->text(), rightEdit_->text(),
        QStringLiteral("executable"), formatregistry::fileDialogFilter(QStringLiteral("executable")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ExecutableComparePage::swapSides()
{
    if (busy()) return;
    const QString left = leftEdit_->text(); leftEdit_->setText(rightEdit_->text());
    rightEdit_->setText(left); if (result_.ok) startCompare();
}

void ExecutableComparePage::browseRight()
{
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择右侧 PE 文件"), rightEdit_->text(), leftEdit_->text(),
        QStringLiteral("executable"), formatregistry::fileDialogFilter(QStringLiteral("executable")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ExecutableComparePage::runCompare()
{
    startCompare();
}

void ExecutableComparePage::startCompare()
{
    if (busy()) {
        return;
    }
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, i18n::tr("缺少文件"), i18n::tr("请选择左右两个 PE 文件。"));
        return;
    }
    const bool sameFiles = (leftPath == property("bfcLastLeftPath").toString()
                            && rightPath == property("bfcLastRightPath").toString()
                            && result_.ok);
    setProperty("bfcLastLeftPath", leftPath);
    setProperty("bfcLastRightPath", rightPath);
    if (!sameFiles) {
        result_ = executablecompare::ExecutableCompareResult();
        model_->refresh(0, differencesOnlyCheck_->isChecked());
    }
    progressBar_->setValue(0);
    statusLabel_->setText(i18n::tr("正在读取 PE 头和版本资源..."));
    workflowux::setRetryState(startButton_, i18n::tr("重新比较"), false);
    auto resultBox = std::make_shared<executablecompare::ExecutableCompareResult>();
    taskHost_->start(
        [leftPath, rightPath, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = executablecompare::compareExecutables(
                leftPath, rightPath,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const executablecompare::ExecutableProgress& progress) {
                    report(progress.filesProcessed, progress.filesTotal, QString());
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? i18n::tr("无法完成可执行文件比较。") : resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) comparisonCanceled();
            else if (!out.ok || !resultBox->ok) comparisonFailed(out.error);
            else comparisonCompleted(*resultBox);
            setRunning(false);
        },
        [this](int done, int total, const QString&) {
            updateProgress(done, total);
        });
    setRunning(true);
}

void ExecutableComparePage::cancelCompare()
{
    if (!busy()) {
        return;
    }
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(i18n::tr("正在取消版本信息比较..."));
}

void ExecutableComparePage::exportReport()
{
    if (!result_.ok) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this, i18n::tr("导出可执行文件版本报告"), QString(), i18n::tr("CSV 文件 (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!executablecompare::saveExecutableReportCsv(path, result_, &error)) {
        QMessageBox::warning(this, i18n::tr("导出失败"), error);
        return;
    }
    const QString msg = i18n::tr("可执行文件版本报告已保存：") + path;
    statusLabel_->setText(msg);
    ToastWidget::showToast(this, msg);
}

void ExecutableComparePage::updateProgress(int filesProcessed, int filesTotal)
{
    progressBar_->setRange(0, filesTotal);
    progressBar_->setValue(filesProcessed);
    statusLabel_->setText(i18n::tr("正在读取 PE 版本信息：%1 / %2 个文件")
                              .arg(filesProcessed).arg(filesTotal));
}

void ExecutableComparePage::comparisonCompleted(
    const executablecompare::ExecutableCompareResult& result)
{
    result_ = result;
    populateTable();
    if (model_->totalDifferenceCount() > 0 && model_->visibleDifferenceCount() == 0) {
        model_->expandGroupsWithDifferences();
        pairedResults_->refreshNavigation();
    }
    pairedResults_->selectFirstDifference();
    progressBar_->setValue(progressBar_->maximum());
    const int totalDiffs = model_->totalDifferenceCount();
    const int visibleDiffs = model_->visibleDifferenceCount();
    const QString collapsedNote = visibleDiffs < totalDiffs
        ? i18n::tr("，当前展开 %1 项").arg(visibleDiffs)
        : QString();
    statusLabel_->setText(result.equal
                              ? i18n::tr("版本信息比较完成：所有已读取属性相同。")
                              : i18n::tr("版本信息比较完成：发现 %1 项差异（属性 %2、导出 %3、导入 %4%5）。")
                                    .arg(totalDiffs)
                                    .arg(result.differences.size())
                                    .arg(result.exportDifferences.size())
                                    .arg(result.importDifferences.size())
                                    .arg(collapsedNote));
}

void ExecutableComparePage::comparisonCanceled()
{
    statusLabel_->setText(i18n::tr("版本信息比较已取消。"));
}

void ExecutableComparePage::comparisonFailed(const QString& error)
{
    statusLabel_->setText(i18n::tr("版本信息比较失败：") + error);
    workflowux::setRetryState(startButton_, i18n::tr("重新比较"), true);
}

void ExecutableComparePage::populateTable()
{
    model_->refresh(&result_, differencesOnlyCheck_->isChecked(), quickFilterEdit_->text(),
                    ignoreTimestampCheck_->isChecked(), ignoreChecksumCheck_->isChecked());
    pairedResults_->setTotalDifferenceCount(model_->totalDifferenceCount());
    const bool filtered = differencesOnlyCheck_->isChecked() || !quickFilterEdit_->text().trimmed().isEmpty();
    pairedResults_->setEmptyOverlayEnabled(result_.ok);
    if (result_.ok) {
        pairedResults_->setEmptyText(
            filtered && model_->rowCount() == 0
                ? i18n::tr("当前筛选没有匹配结果")
                : i18n::tr("没有可显示的比较结果"));
    }
    if (emptyOverlay_) emptyOverlay_->setVisible(!busy() && !result_.ok);
    pairedResults_->refreshNavigation();
}

void ExecutableComparePage::setRunning(bool running)
{
    if (emptyOverlay_) emptyOverlay_->setVisible(!running && !result_.ok);
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    swapButton_->setEnabled(!running);
    startButton_->setEnabled(!running);
    workflowux::bindReloadCancelSlot(startButton_, cancelButton_, running);
    differencesOnlyCheck_->setEnabled(!running);
    ignoreTimestampCheck_->setEnabled(!running);
    ignoreChecksumCheck_->setEnabled(!running);
    exportButton_->setEnabled(!running && result_.ok);
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && result_.ok);
    differencesAction_->setEnabled(!running);
    emit busyChanged();
}

bool ExecutableComparePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = i18n::tr("当前没有可导出的 PE 版本比较结果。");
        return false;
    }
    printbus::PrintJob job;
    job.title = i18n::tr("PE / 版本比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("左侧文件"), leftEdit_->text()}, {i18n::tr("右侧文件"), rightEdit_->text()}},
        {i18n::tr("状态"), i18n::tr("字段"), i18n::tr("左侧值"), i18n::tr("右侧值")},
        buildExecutablePdfRows(result_));
    job.suggestedPdfName = QStringLiteral("Compare_PE_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void ExecutableComparePage::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("打印预览"), i18n::tr("请先完成 PE 版本比较。"));
        return;
    }
    printbus::PrintJob job;
    job.title = i18n::tr("PE / 版本比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("左侧文件"), leftEdit_->text()}, {i18n::tr("右侧文件"), rightEdit_->text()}},
        {i18n::tr("状态"), i18n::tr("字段"), i18n::tr("左侧值"), i18n::tr("右侧值")},
        buildExecutablePdfRows(result_));
    printbus::preview(this, job);
}

void ExecutableComparePage::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("导出 PDF"), i18n::tr("请先完成 PE 版本比较。"));
        return;
    }
    printbus::PrintJob job;
    job.title = i18n::tr("PE / 版本比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("左侧文件"), leftEdit_->text()}, {i18n::tr("右侧文件"), rightEdit_->text()}},
        {i18n::tr("状态"), i18n::tr("字段"), i18n::tr("左侧值"), i18n::tr("右侧值")},
        buildExecutablePdfRows(result_));
    job.suggestedPdfName = QStringLiteral("Compare_PE_Report.pdf");
    printbus::promptExportPdf(this, job);
}

void ExecutableComparePage::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
}
