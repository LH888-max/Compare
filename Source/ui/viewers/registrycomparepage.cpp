#include "registrycomparepage.h"
#include "registrycomparepage_model.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "formatregistry.h"
#include "printbus.h"
#include "registryreport.h"
#include "regsnapshot.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QBrush>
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
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

} // namespace

RegistryComparePage::RegistryComparePage(const QString& leftPath,
                                             const QString& rightPath,
                                             QWidget* parent,
                                             const workflowux::AppMenus& menus)
    : QWidget(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      quickFilterEdit_(new QLineEdit(this)),
      temporaryEdit_(new QLineEdit(this)),
      memorySpin_(new QSpinBox(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      leftLiveButton_(new QPushButton(text("本机键"), this)),
      rightLiveButton_(new QPushButton(text("本机键"), this)),
      temporaryButton_(new QPushButton(text("选择目录..."), this)),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      exportButton_(new QPushButton(text("导出 CSV"), this)),
      exportPatchButton_(new QPushButton(text("导出 .reg 补丁"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      advancedButton_(new QToolButton(this)),
      allButton_(new QToolButton(this)),
      differencesButton_(new QToolButton(this)),
      sameButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      startAction_(new QAction(text("重新比较"), this)),
      cancelAction_(new QAction(text("取消"), this)),
      leftBrowseAction_(new QAction(text("选择左侧注册表导出..."), this)),
      rightBrowseAction_(new QAction(text("选择右侧注册表导出..."), this)),
      exportAction_(new QAction(text("导出 CSV..."), this)),
      exportPatchAction_(new QAction(text("导出 .reg 补丁..."), this)),
      advancedAction_(new QAction(text("高级规则"), this)),
      advancedWidget_(new QWidget(this)),
      pairedResults_(new PairedResultView(this)),
      table_(0),
      model_(new RegistryResultModel(this)),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      restoring_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择左右两个 .reg 注册表导出文件。"), this, false);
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
    setWindowTitle(text("注册表导出比较"));
    resize(1150, 700);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);
    leftEdit_->setObjectName(QStringLiteral("registryLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("registryRightPath"));
    quickFilterEdit_->setObjectName(QStringLiteral("registryQuickFilter"));
    quickFilterEdit_->setPlaceholderText(text("筛选键路径或值..."));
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
    const QString liveTip = text("以只读方式抓取 Windows 本机注册表子树快照（绝不写入系统注册表）。");
    leftLiveButton_->setToolTip(liveTip);
    rightLiveButton_->setToolTip(liveTip);
    temporaryEdit_->setObjectName(QStringLiteral("registryTemporaryPath"));
    memorySpin_->setObjectName(QStringLiteral("registrySortMemory"));
    startButton_->setObjectName(QStringLiteral("registryStartButton"));
    cancelButton_->setObjectName(QStringLiteral("registryCancelButton"));
    exportButton_->setObjectName(QStringLiteral("registryExportButton"));
    exportPatchButton_->setObjectName(QStringLiteral("registryExportPatchButton"));
    progressBar_->setObjectName(QStringLiteral("registryProgress"));
    statusLabel_->setObjectName(QStringLiteral("registryStatus"));
    advancedButton_->setObjectName(QStringLiteral("registryAdvancedToggle"));
    advancedButton_->setCheckable(true);
    workflowux::setDisclosureButton(advancedButton_, false, text("规则"));
    const QList<QPair<QToolButton*, QPair<QString, QString>>> taskButtons = {
        {allButton_, {QStringLiteral("registryAll"), text("全部")}},
        {differencesButton_, {QStringLiteral("registryDifferences"), text("差异")}},
        {sameButton_, {QStringLiteral("registrySame"), text("相同")}},
        {swapButton_, {QStringLiteral("registrySwap"), text("交换")}}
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
    for (QToolButton* pill : {allButton_, differencesButton_, sameButton_}) {
        pill->setProperty("filterPill", true);
    }
    advancedWidget_->setObjectName(QStringLiteral("registryAdvancedOptions"));
    pairedResults_->setObjectName(QStringLiteral("registryPairedResults"));
    pairedResults_->setSideTitles(text("左侧注册表 A"), text("右侧注册表 B"));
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
    memorySpin_->setRange(1, 512);
    memorySpin_->setValue(64);
    memorySpin_->setSuffix(text(" MiB"));
    progressBar_->setRange(0, 1000);

    QGridLayout* inputs = new QGridLayout;
    inputs->setContentsMargins(0, 0, 0, 0);
    inputs->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(text("A"), this);
    QLabel* rightPathLabel = new QLabel(text("B"), this);
    leftPathLabel->setObjectName(QStringLiteral("registryLeftPathLabel"));
    rightPathLabel->setObjectName(QStringLiteral("registryRightPathLabel"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   text("左侧注册表导出路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   text("右侧注册表导出路径"));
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
    auto* tmpRow = new QWidget;
    auto* tmpLay = new QHBoxLayout(tmpRow);
    tmpLay->setContentsMargins(0, 0, 0, 0);
    tmpLay->addWidget(new QLabel(text("排序临时目录")));
    tmpLay->addWidget(temporaryEdit_, 1);
    tmpLay->addWidget(temporaryButton_);
    auto* memRow = new QWidget;
    auto* memLay = new QHBoxLayout(memRow);
    memLay->setContentsMargins(0, 0, 0, 0);
    memLay->addWidget(new QLabel(text("排序内存")));
    memLay->addWidget(memorySpin_);
    memLay->addStretch(1);
    advLay->addWidget(SessionRulesDialog::createGroupCard(text("外部排序与临时缓存"), {tmpRow, memRow}, advancedWidget_));
    rulesDialog_ = new SessionRulesDialog(text("注册表比较规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("registryRulesDialog"));
    rulesDialog_->addTab(text("排序与缓存"), advancedWidget_);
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
    for (QToolButton* tb : {allButton_, differencesButton_, sameButton_, swapButton_}) {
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
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary, text("规则"));
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    pairedResults_->attachNav(controls);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary, text("交换"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(exportPatchButton_, ResponsiveCommandBar::WideOnly);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addAuxiliaryWidget(quickFilterEdit_, ResponsiveCommandBar::Secondary);
    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        const QFontMetrics regFm(view->font());
        const int regStatusW = qMax(80, regFm.horizontalAdvance(text("仅右侧")) + 24);
        const int regTypeW = qMax(136, regFm.horizontalAdvance(QStringLiteral("REG_EXPAND_SZ")) + 24);
        const int regDetailW = qMax(132, regFm.horizontalAdvance(text("类型和数据已修改")) + 26);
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
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (quickFilterEdit_) {
            quickFilterEdit_->setFocus(Qt::ShortcutFocusReason);
            quickFilterEdit_->selectAll();
        }
    });
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(pairedResults_);

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, startAction_}, {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_}, {QString(), nullptr, rightBrowseAction_}, {QString(), nullptr, exportAction_}, {QString(), nullptr, exportPatchAction_}};
    shellCommands.tools = {{QString(), nullptr, advancedAction_}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        text("注册表导出比较"), shellCommands, menus);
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
    connect(temporaryEdit_, &QLineEdit::textChanged, this, &RegistryComparePage::notifyInputsChanged);
    connect(memorySpin_, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, &RegistryComparePage::notifyInputsChanged);
    connect(leftButton_, &QPushButton::clicked, this, &RegistryComparePage::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &RegistryComparePage::browseRight);
    connect(leftLiveButton_, &QPushButton::clicked, this, [this]() { promptLiveKey(false); });
    connect(rightLiveButton_, &QPushButton::clicked, this, [this]() { promptLiveKey(true); });
    connect(temporaryButton_, &QPushButton::clicked,
             this, &RegistryComparePage::browseTemporaryDirectory);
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
    workflowux::configureExport(exportButton_, text("当前保留的注册表差异"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView()});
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
    setDropStatus(text("注册表比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void RegistryComparePage::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> RegistryComparePage::dropSide(const QPoint& globalPos) const
{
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
        setDropStatus(text("请拖入一个或两个本地注册表导出文件。"));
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
        {QStringLiteral("registryLeftPath"), leftEdit_->text()},         {QStringLiteral("registryRightPath"), rightEdit_->text()},         {QStringLiteral("registryTemporaryPath"), temporaryEdit_->text()},         {QStringLiteral("registrySortMemory"), memorySpin_->value()}
    };
}

bool RegistryComparePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = text("注册表任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("registryLeftPath")).toString());     rightEdit_->setText(state.value(QStringLiteral("registryRightPath")).toString());     temporaryEdit_->setText(state.value(QStringLiteral("registryTemporaryPath")).toString());     memorySpin_->setValue(state.value(QStringLiteral("registrySortMemory")).toInt(64));
    restoring_ = false;
    return true;
}

void RegistryComparePage::browseLeft()
{
    const QString path = workflowux::browseOpenFile(
        this, text("选择左侧注册表导出"), leftEdit_->text(), rightEdit_->text(),
        QStringLiteral("registry"), formatregistry::fileDialogFilter(QStringLiteral("registry")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void RegistryComparePage::browseRight()
{
    const QString path = workflowux::browseOpenFile(
        this, text("选择右侧注册表导出"), rightEdit_->text(), leftEdit_->text(),
        QStringLiteral("registry"), formatregistry::fileDialogFilter(QStringLiteral("registry")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void RegistryComparePage::browseTemporaryDirectory()
{
    const QString path = workflowux::browseExistingDirectory(
        this, text("选择外部排序临时目录"), temporaryEdit_->text(), leftEdit_->text(), QStringLiteral("registry_temp"));
    if (!path.isEmpty()) temporaryEdit_->setText(path);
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
        statusLabel_->setText(text("正在取消注册表比较..."));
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
        statusLabel_->setText(text("已交换左右 .reg 文件。"));
    }
}

void RegistryComparePage::exportReport()
{
    const QString path = QFileDialog::getSaveFileName(
        this, text("导出注册表比较报告"), QString(), text("CSV 文件 (*.csv)"));
    if (path.isEmpty()) return;
    QString error;
    if (!registrycompare::saveRegistryReportCsv(path, result_, &error)) {
        QMessageBox::warning(this, text("导出失败"), error);
    } else {
        statusLabel_->setText(text("注册表报告已保存：") + path);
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
    const QString phaseName = phase == registrycompare::ReadingLeft ? text("读取左侧")
        : phase == registrycompare::ReadingRight ? text("读取右侧")
        : phase == registrycompare::Sorting ? text("外部排序") : text("比较");
    statusLabel_->setText(text("%1：条目 %2，差异 %3").arg(phaseName).arg(entries).arg(differences));
}

void RegistryComparePage::comparisonCompleted(
    const registrycompare::RegistryCompareResult& result)
{
    result_ = result;
    populateTable();
    progressBar_->setValue(1000);
    statusLabel_->setText(result.equal ? text("注册表比较完成：相同。")
                                       : text("注册表比较完成：发现 %1 项差异。")
                                             .arg(result.progress.differencesFound));
    exportButton_->setEnabled(true);
    exportPatchButton_->setEnabled(!result.differences.isEmpty());
    exportPatchAction_->setEnabled(!result.differences.isEmpty());
}

void RegistryComparePage::comparisonCanceled()
{
    statusLabel_->setText(text("注册表比较已取消。"));
}

void RegistryComparePage::comparisonFailed(const QString& error)
{
    statusLabel_->setText(text("注册表比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void RegistryComparePage::exportPatch()
{
    if (!result_.ok || result_.differences.isEmpty()) {
        statusLabel_->setText(text("当前没有可导出为 .reg 补丁的差异项。"));
        return;
    }
    const QStringList directions = {
        text("应用右侧到左侧（将左侧更新为右侧状态）"),
        text("应用左侧到右侧（将右侧更新为左侧状态）")
    };
    bool ok = false;
    const QString choice = QInputDialog::getItem(
        this, text("导出 .reg 补丁"), text("请选择补丁应用方向："), directions, 0, false, &ok);
    if (!ok || choice.isEmpty()) {
        return;
    }
    const bool applyRightToLeft = (choice == directions.first());
    const QString path = QFileDialog::getSaveFileName(
        this, text("保存 .reg 补丁"), QStringLiteral("registry_patch.reg"),
        text("注册表文件 (*.reg)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!registrycompare::exportRegistryPatch(result_.differences, applyRightToLeft, path, &error)) {
        QMessageBox::warning(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("已导出 .reg 补丁到 ") + path);
}

void RegistryComparePage::populateTable()
{
    model_->refresh(&result_, filterMode_, quickFilterEdit_->text());
    pairedResults_->setEmptyText(
        !result_.differences.isEmpty() && model_->rowCount() == 0
            ? text("当前筛选没有匹配的注册表差异")
            : text("没有可显示的比较结果"));
    pairedResults_->refreshNavigation();
    if (model_->rowCount() > 0) {
        pairedResults_->selectFirstDifference();
    }
}

void RegistryComparePage::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    leftLiveButton_->setEnabled(!running);
    rightLiveButton_->setEnabled(!running);
    temporaryEdit_->setEnabled(!running);
    memorySpin_->setEnabled(!running);
    temporaryButton_->setEnabled(!running);
    advancedButton_->setEnabled(!running);
    swapButton_->setEnabled(!running);
    startButton_->setEnabled(!running);
    cancelButton_->setEnabled(running);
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
        const QString kind = d.kind == registrycompare::LeftOnly ? text("仅左侧")
            : (d.kind == registrycompare::RightOnly ? text("仅右侧") : text("已修改"));
        const QString keyCol = !d.keyPath.isEmpty() ? d.keyPath : d.identity;
        const QString valNameCol = d.identity.startsWith(QStringLiteral("K:"))
            ? text("（键）")
            : (d.identity.startsWith(QStringLiteral("D:")) ? text("（默认值）") : d.valueName);
        const QString typeCol = (!d.typeA.isEmpty() && !d.typeB.isEmpty() && d.typeA != d.typeB)
            ? (d.typeA + QStringLiteral(" → ") + d.typeB)
            : (!d.typeA.isEmpty() ? d.typeA : d.typeB);
        rows.append(QStringList{kind, keyCol, valNameCol, typeCol, d.valueA, d.valueB});
    }
    QVector<QPair<QString, QString>> meta = {
        {text("左侧来源"), leftPath},
        {text("右侧来源"), rightPath}
    };
    if (includeCount) {
        meta.append({text("差异数"), QString::number(differences.size())});
    }
    printbus::PrintJob job;
    job.title = text("注册表导出比较报告");
    job.html = printbus::buildTableHtml(
        job.title, meta,
        {text("状态"), text("键路径"), text("值名"), text("类型"), text("左侧值"), text("右侧值")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Registry_Report.pdf");
    return job;
}

} // namespace

void RegistryComparePage::promptLiveKey(bool rightSide)
{
    if (busy()) return;
    QDialog picker(this);
    picker.setObjectName(QStringLiteral("registryLiveKeyPickerDialog"));
    picker.setWindowTitle(rightSide ? text("选择右侧本机注册表键（只读快照）")
                                    : text("选择左侧本机注册表键（只读快照）"));
    picker.resize(520, 170);

    auto* layout = new QVBoxLayout(&picker);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    auto* hint = new QLabel(
        text("输入或选择要读取的本机 Windows 注册表键路径（例如 HKCU\\Software\\...）。\n"
             "提示：本功能严格只读抓取快照用于差异对比与 .reg 补丁导出，绝不修改系统注册表。"),
        &picker);
    hint->setProperty("role", QStringLiteral("mutedHint"));
    hint->setWordWrap(true);
    auto* keyCombo = new QComboBox(&picker);
    keyCombo->setObjectName(QStringLiteral("registryLiveKeyInput"));
    keyCombo->setEditable(true);
    keyCombo->addItems({
        QStringLiteral("HKCU\\Software"),
        QStringLiteral("HKCU\\Environment"),
        QStringLiteral("HKLM\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"),
        QStringLiteral("HKCU\\Control Panel\\Desktop")
    });
    const QString existing = (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
    if (regsnapshot::isLiveRegistryPath(existing)) {
        keyCombo->setCurrentText(existing);
    }

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &picker);
    buttons->button(QDialogButtonBox::Ok)->setText(text("确定（只读）"));
    buttons->button(QDialogButtonBox::Ok)->setProperty("primaryAction", true);
    buttons->button(QDialogButtonBox::Cancel)->setText(text("取消"));
    connect(buttons, &QDialogButtonBox::accepted, &picker, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &picker, &QDialog::reject);

    layout->addWidget(hint);
    layout->addWidget(keyCombo);
    layout->addWidget(buttons);

    if (picker.exec() != QDialog::Accepted) return;
    const QString chosen = keyCombo->currentText().trimmed();
    QString canonicalRoot;
    QString subKey;
    QString err;
    if (!regsnapshot::parseLiveRegistryPath(chosen, &canonicalRoot, &subKey, &err)) {
        QMessageBox::warning(this, text("注册表路径无效"), err);
        return;
    }
    const QString normalized = subKey.isEmpty()
        ? (QStringLiteral("reg://") + canonicalRoot)
        : (QStringLiteral("reg://") + canonicalRoot + QLatin1Char('\\') + subKey);
    (rightSide ? rightEdit_ : leftEdit_)->setText(normalized);
    if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
        startCompare();
    } else {
        statusLabel_->setText(text("已指定本机只读注册表路径：%1").arg(normalized));
    }
}

void RegistryComparePage::startCompare()
{
    if (busy()) return;
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        statusLabel_->setText(text("请先选择左右两个 .reg 文件或本机只读注册表键路径。"));
        return;
    }
    registrycompare::RegistryCompareOptions options;
    options.sortMemoryBytes = static_cast<qint64>(memorySpin_->value()) * 1024ll * 1024ll;
    options.sortTemporaryDirectory = temporaryEdit_->text().trimmed();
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
            ? text("正在只读抓取本机注册表快照并比较...")
            : text("正在读取并排序注册表条目..."));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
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
                    *errOut = text("无法创建注册表只读快照临时目录。");
                    return false;
                }
                const QString snapFile = liveSnapDir.filePath(fileName);
                regsnapshot::LiveSnapshotOptions snapOpts;
                const regsnapshot::LiveSnapshotResult snap = regsnapshot::exportLiveKeyToRegFile(
                    raw, snapFile, snapOpts, cancelFn,
                    [&report, &sideLabel](const regsnapshot::LiveSnapshotProgress& p) {
                        report(100, 1000,
                               text("正在只读读取%1注册表：已读 %2 键 / %3 值")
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
            if (!resolveLive(leftPath, QStringLiteral("left_live.reg"), text("左侧"), &resolvedLeft, &snapErr)
                || !resolveLive(rightPath, QStringLiteral("right_live.reg"), text("右侧"), &resolvedRight, &snapErr)) {
                comparetask::AsyncTaskOutcome out;
                out.ok = false;
                out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
                out.error = snapErr.isEmpty() ? text("无法读取本机注册表只读快照。") : snapErr;
                return out;
            }

            *resultBox = registrycompare::compareRegistryExports(
                resolvedLeft, resolvedRight, options, cancelFn,
                [&report](const registrycompare::RegistryProgress& progress) {
                    const quint64 total = progress.sizeA + progress.sizeB;
                    const quint64 read = progress.bytesReadA + progress.bytesReadB;
                    const int pct = total == 0 ? 0
                        : static_cast<int>(qMin<quint64>(1000, (read * 1000) / total));
                    const QString phaseName = progress.phase == registrycompare::ReadingLeft ? text("读取左侧")
                        : progress.phase == registrycompare::ReadingRight ? text("读取右侧")
                        : progress.phase == registrycompare::Sorting ? text("外部排序") : text("比较");
                    report(pct, 1000,
                           text("%1：条目 %2，差异 %3")
                               .arg(phaseName)
                               .arg(progress.entriesA + progress.entriesB)
                               .arg(progress.differencesFound));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("无法完成注册表比较。") : resultBox->error;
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
        if (error) *error = text("当前没有可导出的注册表比较结果。");
        return false;
    }
    return printbus::exportPdf(
        buildRegistryPrintJob(leftEdit_->text(), rightEdit_->text(), result_.differences, true),
        path, error);
}

void RegistryComparePage::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("请先完成注册表比较。"));
        return;
    }
    printbus::preview(
        this, buildRegistryPrintJob(leftEdit_->text(), rightEdit_->text(), result_.differences, false));
}

void RegistryComparePage::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("请先完成注册表比较。"));
        return;
    }
    printbus::promptExportPdf(
        this, buildRegistryPrintJob(leftEdit_->text(), rightEdit_->text(), result_.differences, false));
}

