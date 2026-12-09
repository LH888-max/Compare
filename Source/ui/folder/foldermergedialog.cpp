#include "foldermergedialog.h"

#include "asynctaskhost.h"
#include "foldercopy.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QSizePolicy>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QLineEdit* pathEdit(QWidget* parent, const QString& value)
{
    QLineEdit* edit = new QLineEdit(parent);
    edit->setText(value);
    edit->setMinimumWidth(120);
    return edit;
}

bool pathInside(const QString& path, const QString& root)
{
    const QString cleanPath = QDir::fromNativeSeparators(QDir::cleanPath(path));
    const QString cleanRoot = QDir::fromNativeSeparators(QDir::cleanPath(root));
    if (cleanPath.isEmpty() || cleanRoot.isEmpty()) {
        return false;
    }
    if (cleanPath.compare(cleanRoot, Qt::CaseInsensitive) == 0) {
        return true;
    }
    const QString prefix = cleanRoot.endsWith(QLatin1Char('/'))
        ? cleanRoot
        : (cleanRoot + QLatin1Char('/'));
    return cleanPath.startsWith(prefix, Qt::CaseInsensitive);
}

} // namespace

FolderMergeDialog::FolderMergeDialog(const QString& basePath,
                                     const QString& leftPath,
                                     const QString& rightPath,
                                     QWidget* parent,
                                     const workflowux::AppMenus& menus)
    : QDialog(parent),
      leftEdit_(pathEdit(this, leftPath)),
      baseEdit_(pathEdit(this, basePath)),
      rightEdit_(pathEdit(this, rightPath)),
      outputEdit_(pathEdit(this, QString())),
      leftBrowse_(new QPushButton(text("浏览..."), this)),
      baseBrowse_(new QPushButton(text("浏览..."), this)),
      rightBrowse_(new QPushButton(text("浏览..."), this)),
      outputBrowse_(new QPushButton(text("浏览..."), this)),
      analyzeButton_(new QPushButton(text("分析三方差异"), this)),
      executeButton_(new QPushButton(text("确认并执行合并"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      analyzeAction_(new QAction(text("分析三方差异"), this)),
      executeAction_(new QAction(text("确认并执行合并"), this)),
      cancelAction_(new QAction(text("取消任务"), this)),
      leftChoiceButton_(new QPushButton(text("采用左侧"), this)),
      baseChoiceButton_(new QPushButton(text("采用基准"), this)),
      rightChoiceButton_(new QPushButton(text("采用右侧"), this)),
      skipChoiceButton_(new QPushButton(text("跳过"), this)),
      filterCombo_(new QComboBox(this)),
      filterEdit_(new QLineEdit(this)),
      summaryLabel_(nullptr),
      progressBar_(nullptr),
      table_(new QTableWidget(this)),
      taskHost_(new comparetask::AsyncTaskHost(this))
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择三个输入文件夹并分析。"), this, false);
    summaryLabel_ = sessionStatusBar->messageLabel();
    progressBar_ = sessionStatusBar->progressBar();
    progressBar_->hide();
    setWindowTitle(text("三方文件夹合并"));
    leftEdit_->setObjectName(QStringLiteral("folderMergeLeftPath"));
    baseEdit_->setObjectName(QStringLiteral("folderMergeBasePath"));
    rightEdit_->setObjectName(QStringLiteral("folderMergeRightPath"));
    outputEdit_->setObjectName(QStringLiteral("folderMergeOutputPath"));
    analyzeButton_->setObjectName(QStringLiteral("folderMergeAnalyze"));
    executeButton_->setObjectName(QStringLiteral("folderMergeExecute"));
    cancelButton_->setObjectName(QStringLiteral("folderMergeCancel"));
    leftChoiceButton_->setObjectName(QStringLiteral("folderMergeUseLeft"));
    baseChoiceButton_->setObjectName(QStringLiteral("folderMergeUseBase"));
    rightChoiceButton_->setObjectName(QStringLiteral("folderMergeUseRight"));
    skipChoiceButton_->setObjectName(QStringLiteral("folderMergeSkip"));
    summaryLabel_->setObjectName(QStringLiteral("folderMergeStatus"));
    analyzeButton_->setProperty("primaryAction", true);
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    summaryLabel_->setProperty("statusRole", true);
    summaryLabel_->setWordWrap(false);
    summaryLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    setMinimumSize(760, 520);

    QPushButton* leftBrowse = leftBrowse_;
    QPushButton* baseBrowse = baseBrowse_;
    QPushButton* rightBrowse = rightBrowse_;
    QPushButton* outputBrowse = outputBrowse_;
    leftBrowse->setObjectName(QStringLiteral("folderMergeLeftBrowse"));
    baseBrowse->setObjectName(QStringLiteral("folderMergeBaseBrowse"));
    rightBrowse->setObjectName(QStringLiteral("folderMergeRightBrowse"));
    outputBrowse->setObjectName(QStringLiteral("folderMergeOutputBrowse"));

    QLabel* leftLabel = new QLabel(text("左侧"), this);
    QLabel* baseLabel = new QLabel(text("基准"), this);
    QLabel* rightLabel = new QLabel(text("右侧"), this);
    QLabel* outputLabel = new QLabel(text("输出"), this);
    workflowux::configurePathField(leftLabel, leftEdit_, leftBrowse,
                                   text("左侧文件夹路径"));
    workflowux::configurePathField(baseLabel, baseEdit_, baseBrowse,
                                   text("基准文件夹路径"));
    workflowux::configurePathField(rightLabel, rightEdit_, rightBrowse,
                                   text("右侧文件夹路径"));
    workflowux::configurePathField(outputLabel, outputEdit_, outputBrowse,
                                   text("合并输出文件夹路径"));

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    paths->setVerticalSpacing(3);
    paths->addWidget(leftLabel, 0, 0);
    paths->addWidget(leftEdit_, 0, 1);
    paths->addWidget(leftBrowse, 0, 2);
    paths->addWidget(baseLabel, 0, 3);
    paths->addWidget(baseEdit_, 0, 4);
    paths->addWidget(baseBrowse, 0, 5);
    paths->addWidget(rightLabel, 1, 0);
    paths->addWidget(rightEdit_, 1, 1);
    paths->addWidget(rightBrowse, 1, 2);
    paths->addWidget(outputLabel, 1, 3);
    paths->addWidget(outputEdit_, 1, 4);
    paths->addWidget(outputBrowse, 1, 5);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    QWidget* pathsWidget = new QWidget(this);
    pathsWidget->setLayout(paths);

    ResponsiveCommandBar* commands = new ResponsiveCommandBar(
        QStringLiteral("folderMergeCommandBar"), this);
    commands->addButton(analyzeButton_, ResponsiveCommandBar::Essential, text("分析"));
    commands->addButton(executeButton_, ResponsiveCommandBar::Essential, text("执行"));
    commands->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));
    commands->addButton(leftChoiceButton_, ResponsiveCommandBar::Secondary);
    commands->addButton(baseChoiceButton_, ResponsiveCommandBar::Secondary);
    commands->addButton(rightChoiceButton_, ResponsiveCommandBar::Secondary);
    commands->addButton(skipChoiceButton_, ResponsiveCommandBar::WideOnly);

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->setVisible(false);

    table_->setColumnCount(3);
    table_->setHorizontalHeaderLabels({text("相对路径"), text("三方状态"), text("采用选择")});
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
    table_->setColumnWidth(1, 116);
    table_->setColumnWidth(2, 108);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setObjectName(QStringLiteral("folderMergeResults"));
    table_->setToolTip(text("支持多选批量裁决；双击冲突行可直达三方文本合并并自动回传状态"));
    QObject::connect(table_, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (row < 0 || row >= table_->rowCount()) return;
        QTableWidgetItem* pathItem = table_->item(row, 0);
        const int entryIdx = pathItem ? pathItem->data(Qt::UserRole).toInt() : -1;
        if (entryIdx < 0 || entryIdx >= entries_.size()) return;
        const foldermerge::MergeEntry& e = entries_.at(entryIdx);
        if (e.leftPath.isEmpty() && e.rightPath.isEmpty() && e.basePath.isEmpty()) return;
        const QString outRoot = outputEdit_->text().trimmed();
        const QString outFile = outRoot.isEmpty() ? QString() : QDir(outRoot).filePath(e.relativePath);
        emit openTextMergeRequested(e.basePath, e.leftPath, e.rightPath, outFile, e.relativePath);
    });

    filterCombo_->setObjectName(QStringLiteral("folderMergeFilterCombo"));
    filterCombo_->addItem(text("全部条目"), 0);
    filterCombo_->addItem(text("仅冲突与未解决"), 1);
    filterCombo_->addItem(text("仅已手动合并"), 2);
    filterCombo_->addItem(text("仅发生变更"), 3);
    filterEdit_->setObjectName(QStringLiteral("folderMergeFilterEdit"));
    filterEdit_->setPlaceholderText(text("按相对路径过滤合并条目..."));
    filterEdit_->setClearButtonEnabled(true);
    QWidget* filterBar = new QWidget(this);
    filterBar->setObjectName(QStringLiteral("folderMergeFilterBar"));
    auto* filterLayout = new QHBoxLayout(filterBar);
    filterLayout->setContentsMargins(6, 4, 6, 4);
    filterLayout->setSpacing(6);
    filterLayout->addWidget(new QLabel(text("筛选："), filterBar));
    filterLayout->addWidget(filterCombo_);
    filterLayout->addWidget(filterEdit_, 1);

    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(filterBar);
    sessionContentLayout->addWidget(table_, 1);

    auto* sessionHeader = new workflowux::CompareShellHeader(commands, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    QAction* leftBrowseAction = new QAction(text("选择左侧文件夹..."), this);
    QAction* baseBrowseAction = new QAction(text("选择基准文件夹..."), this);
    QAction* rightBrowseAction = new QAction(text("选择右侧文件夹..."), this);
    QAction* outputBrowseAction = new QAction(text("选择输出文件夹..."), this);
    QObject::connect(analyzeAction_, &QAction::triggered, analyzeButton_, &QPushButton::click);
    QObject::connect(executeAction_, &QAction::triggered, executeButton_, &QPushButton::click);
    QObject::connect(cancelAction_, &QAction::triggered, cancelButton_, &QPushButton::click);
    QObject::connect(leftBrowseAction, &QAction::triggered, leftBrowse, &QPushButton::click);
    QObject::connect(baseBrowseAction, &QAction::triggered, baseBrowse, &QPushButton::click);
    QObject::connect(rightBrowseAction, &QAction::triggered, rightBrowse, &QPushButton::click);
    QObject::connect(outputBrowseAction, &QAction::triggered, outputBrowse, &QPushButton::click);
    QAction* leftChoiceAction = new QAction(text("采用左侧"), this);
    QAction* baseChoiceAction = new QAction(text("采用基准"), this);
    QAction* rightChoiceAction = new QAction(text("采用右侧"), this);
    QAction* skipChoiceAction = new QAction(text("跳过"), this);
    QObject::connect(leftChoiceAction, &QAction::triggered, leftChoiceButton_, &QPushButton::click);
    QObject::connect(baseChoiceAction, &QAction::triggered, baseChoiceButton_, &QPushButton::click);
    QObject::connect(rightChoiceAction, &QAction::triggered, rightChoiceButton_, &QPushButton::click);
    QObject::connect(skipChoiceAction, &QAction::triggered, skipChoiceButton_, &QPushButton::click);
    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, analyzeAction_},
                             {QString(), nullptr, executeAction_},
                             {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction}, {QString(), nullptr, baseBrowseAction}, {QString(), nullptr, rightBrowseAction}, {QString(), nullptr, outputBrowseAction}};
    shellCommands.edit = {{QString(), nullptr, leftChoiceAction},
                          {QString(), nullptr, baseChoiceAction},
                          {QString(), nullptr, rightChoiceAction},
                          {QString(), nullptr, skipChoiceAction}};

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        text("三方文件夹合并"), shellCommands, menus);
    root->addWidget(shell, 1);

    executeButton_->setEnabled(false);
    executeAction_->setEnabled(false);
    for (QLineEdit* edit : {leftEdit_, baseEdit_, rightEdit_, outputEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, &FolderMergeDialog::notifyInputsChanged);
    }
    for (QLineEdit* edit : {leftEdit_, baseEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, [this]() {
            if (restoring_) return;
            if (!entries_.isEmpty()) {
                entries_.clear();
                table_->setRowCount(0);
                executeButton_->setEnabled(false);
                executeAction_->setEnabled(false);
                summaryLabel_->setText(text("输入文件夹路径已变更，请重新分析三方差异。"));
            }
        });
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!leftEdit_->text().trimmed().isEmpty()
                && !baseEdit_->text().trimmed().isEmpty()
                && !rightEdit_->text().trimmed().isEmpty()) {
                analyze();
            }
        });
    }
    connect(outputEdit_, &QLineEdit::textChanged, this, [this]() {
        if (!restoring_ && !entries_.isEmpty()) updateSummary();
    });
    connect(leftBrowse, &QPushButton::clicked, this, &FolderMergeDialog::browseLeft);
    connect(baseBrowse, &QPushButton::clicked, this, &FolderMergeDialog::browseBase);
    connect(rightBrowse, &QPushButton::clicked, this, &FolderMergeDialog::browseRight);
    connect(outputBrowse, &QPushButton::clicked, this, &FolderMergeDialog::browseOutput);
    connect(analyzeButton_, &QPushButton::clicked, this, &FolderMergeDialog::analyze);
    connect(executeButton_, &QPushButton::clicked, this, &FolderMergeDialog::execute);
    connect(cancelButton_, &QPushButton::clicked, this, &FolderMergeDialog::cancelTask);
    connect(leftChoiceButton_, &QPushButton::clicked, this, &FolderMergeDialog::chooseLeft);
    connect(baseChoiceButton_, &QPushButton::clicked, this, &FolderMergeDialog::chooseBase);
    connect(rightChoiceButton_, &QPushButton::clicked, this, &FolderMergeDialog::chooseRight);
    connect(skipChoiceButton_, &QPushButton::clicked, this, &FolderMergeDialog::chooseSkip);
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { rebuildTable(); });
    connect(filterEdit_, &QLineEdit::textChanged, this, [this](const QString&) { rebuildTable(); });
    workflowux::installStandardShortcuts(this, analyzeButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {table_});
    workflowux::setTabSequence({leftEdit_, leftBrowse, baseEdit_, baseBrowse,
                                rightEdit_, rightBrowse, outputEdit_, outputBrowse,
                                analyzeButton_});
}

FolderMergeDialog::~FolderMergeDialog()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

bool FolderMergeDialog::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void FolderMergeDialog::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    baseEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    outputEdit_->setEnabled(!running);
    leftBrowse_->setEnabled(!running);
    baseBrowse_->setEnabled(!running);
    rightBrowse_->setEnabled(!running);
    outputBrowse_->setEnabled(!running);
    analyzeButton_->setEnabled(!running);
    analyzeAction_->setEnabled(!running);
    cancelButton_->setEnabled(running);
    cancelAction_->setEnabled(running);
    leftChoiceButton_->setEnabled(!running);
    baseChoiceButton_->setEnabled(!running);
    rightChoiceButton_->setEnabled(!running);
    skipChoiceButton_->setEnabled(!running);
    if (filterCombo_) filterCombo_->setEnabled(!running);
    if (filterEdit_) filterEdit_->setEnabled(!running);
    if (running) {
        executeButton_->setEnabled(false);
        executeAction_->setEnabled(false);
        progressBar_->show();
    } else {
        progressBar_->hide();
    }
    emit busyChanged();
}

void FolderMergeDialog::cancelTask()
{
    if (!taskHost_ || !taskHost_->isRunning()) {
        return;
    }
    taskHost_->requestCancel();
    summaryLabel_->setText(text("正在取消三方文件夹任务..."));
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
}

void FolderMergeDialog::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

QString FolderMergeDialog::inputPath(int slot) const
{
    if (slot == 0) return leftEdit_->text().trimmed();
    if (slot == 1) return baseEdit_->text().trimmed();
    if (slot == 2) return rightEdit_->text().trimmed();
    return outputEdit_->text().trimmed();
}

void FolderMergeDialog::setInputPath(int slot, const QString& path)
{
    if (slot == 0) leftEdit_->setText(path);
    else if (slot == 1) baseEdit_->setText(path);
    else if (slot == 2) rightEdit_->setText(path);
    else outputEdit_->setText(path);
}

bool FolderMergeDialog::rejectBusyDrop()
{
    if (!busy()) {
        return false;
    }
    setDropStatus(text("文件夹合并任务正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void FolderMergeDialog::setDropStatus(const QString& message)
{
    summaryLabel_->setText(message);
}

std::optional<int> FolderMergeDialog::dropSlot(const QPoint& globalPos) const
{
    const QWidget* hit = childAt(mapFromGlobal(globalPos));
    if (!hit) return std::nullopt;
    const QList<QPair<int, const QWidget*>> edits = {
        {0, leftEdit_}, {1, baseEdit_}, {2, rightEdit_}, {3, outputEdit_}
    };
    for (const auto& entry : edits) {
        if (entry.second == hit || entry.second->isAncestorOf(hit)) return entry.first;
    }
    return std::nullopt;
}

void FolderMergeDialog::dropFolders(const QStringList& paths, std::optional<int> slot)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 3 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isDir();
        })) {
        setDropStatus(text("请拖入一个至三个本地文件夹。"));
        return;
    }
    if (paths.size() == 3) {
        setInputPath(0, paths.at(0));
        setInputPath(1, paths.at(1));
        setInputPath(2, paths.at(2));
        return;
    }
    if (paths.size() == 2) {
        setInputPath(0, paths.at(0));
        setInputPath(2, paths.at(1));
        return;
    }
    int targetSlot = slot.value_or(-1);
    if (targetSlot < 0) {
        if (inputPath(0).isEmpty()) targetSlot = 0;
        else if (inputPath(1).isEmpty()) targetSlot = 1;
        else if (inputPath(2).isEmpty()) targetSlot = 2;
        else targetSlot = 3;
    }
    setInputPath(targetSlot, paths.first());
}

QJsonObject FolderMergeDialog::sessionState() const
{
    return {{QStringLiteral("folderMergeLeftPath"), leftEdit_->text()},
            {QStringLiteral("folderMergeBasePath"), baseEdit_->text()},
            {QStringLiteral("folderMergeRightPath"), rightEdit_->text()},
            {QStringLiteral("folderMergeOutputPath"), outputEdit_->text()}};
}

bool FolderMergeDialog::restoreState(const QJsonObject& state, QString* error)
{
    Q_UNUSED(error);
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("folderMergeLeftPath")).toString());
    baseEdit_->setText(state.value(QStringLiteral("folderMergeBasePath")).toString());
    rightEdit_->setText(state.value(QStringLiteral("folderMergeRightPath")).toString());
    outputEdit_->setText(state.value(QStringLiteral("folderMergeOutputPath")).toString());
    restoring_ = false;
    return true;
}

void FolderMergeDialog::browseLeft()
{
    const QString chosen = QFileDialog::getExistingDirectory(this, text("选择左侧文件夹"), leftEdit_->text());
    if (!chosen.isEmpty()) leftEdit_->setText(chosen);
}

void FolderMergeDialog::browseBase()
{
    const QString chosen = QFileDialog::getExistingDirectory(this, text("选择基准文件夹"), baseEdit_->text());
    if (!chosen.isEmpty()) baseEdit_->setText(chosen);
}

void FolderMergeDialog::browseRight()
{
    const QString chosen = QFileDialog::getExistingDirectory(this, text("选择右侧文件夹"), rightEdit_->text());
    if (!chosen.isEmpty()) rightEdit_->setText(chosen);
}

void FolderMergeDialog::browseOutput()
{
    const QString chosen = QFileDialog::getExistingDirectory(this, text("选择输出文件夹"), outputEdit_->text());
    if (!chosen.isEmpty()) outputEdit_->setText(chosen);
}

void FolderMergeDialog::analyze()
{
    if (busy()) return;
    const QString left = leftEdit_->text().trimmed();
    const QString base = baseEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    if (left.isEmpty() || base.isEmpty() || right.isEmpty()) {
        QMessageBox::warning(this, text("无法分析"), text("左侧、基准和右侧文件夹都必须填写。"));
        return;
    }
    summaryLabel_->setText(text("正在后台分析三方文件夹差异..."));
    progressBar_->setRange(0, 0);
    auto sharedResult = std::make_shared<foldermerge::MergeResult>();
    setRunning(true);
    taskHost_->start(
        [left, base, right, sharedResult](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) -> comparetask::AsyncTaskOutcome {
            *sharedResult = foldermerge::analyzeFolders(
                left, base, right, 8ll * 1024ll * 1024ll,
                [&canceled]() { return canceled.load(std::memory_order_relaxed); });
            return {sharedResult->ok, sharedResult->canceled, sharedResult->error};
        },
        [this, sharedResult](const comparetask::AsyncTaskOutcome& outcome) {
            progressBar_->setRange(0, 1000);
            setRunning(false);
            if (outcome.canceled) {
                summaryLabel_->setText(text("三方文件夹分析已取消。"));
                return;
            }
            if (!outcome.ok) {
                summaryLabel_->setText(text("三方分析失败：") + outcome.error);
                QMessageBox::warning(this, text("三方分析失败"), outcome.error);
                return;
            }
            entries_ = sharedResult->entries;
            rebuildTable();
            updateSummary();
        });
}

bool FolderMergeDialog::markRelativePathMerged(const QString& relativePath,
                                               const QString& savedPath)
{
    const QString normTarget = QDir::fromNativeSeparators(QDir::cleanPath(relativePath.trimmed()));
    if (normTarget.isEmpty()) return false;
    bool updated = false;
    for (int i = 0; i < entries_.size(); ++i) {
        const QString normEntry = QDir::fromNativeSeparators(QDir::cleanPath(entries_.at(i).relativePath));
        if (normEntry.compare(normTarget, Qt::CaseInsensitive) == 0) {
            entries_[i].status = foldermerge::Merged;
            entries_[i].choice = foldermerge::UseMerged;
            entries_[i].mergedPath = savedPath;
            updated = true;
            break;
        }
    }
    if (!updated) return false;
    rebuildTable();
    updateSummary();
    summaryLabel_->setText(text("已记录手动合并结果：%1").arg(normTarget));
    return true;
}

void FolderMergeDialog::chooseLeft() { choose(foldermerge::UseLeft); }
void FolderMergeDialog::chooseBase() { choose(foldermerge::UseBase); }
void FolderMergeDialog::chooseRight() { choose(foldermerge::UseRight); }
void FolderMergeDialog::chooseSkip() { choose(foldermerge::Skip); }

void FolderMergeDialog::choose(foldermerge::MergeChoice choice)
{
    if (busy()) return;
    QSet<int> selectedRows;
    if (table_->selectionModel()) {
        for (const QModelIndex& idx : table_->selectionModel()->selectedRows()) {
            selectedRows.insert(idx.row());
        }
    }
    if (selectedRows.isEmpty() && table_->currentRow() >= 0) {
        selectedRows.insert(table_->currentRow());
    }
    if (selectedRows.isEmpty()) {
        QMessageBox::information(this, text("尚未选择项目"), text("请先在结果表中选择一行或多行。"));
        return;
    }
    QList<int> rows = selectedRows.values();
    std::sort(rows.begin(), rows.end());
    QString error;
    for (int row : rows) {
        if (row < 0 || row >= table_->rowCount()) continue;
        QTableWidgetItem* pathItem = table_->item(row, 0);
        const int entryIdx = pathItem ? pathItem->data(Qt::UserRole).toInt() : -1;
        if (entryIdx < 0 || entryIdx >= entries_.size()) continue;
        if (!foldermerge::setChoice(&entries_, entryIdx, choice, &error)) {
            QMessageBox::warning(this, text("选择失败"), error);
            return;
        }
        if (QTableWidgetItem* choiceItem = table_->item(row, 2)) {
            choiceItem->setText(foldermerge::choiceName(entries_.at(entryIdx).choice));
        } else {
            table_->setItem(row, 2, new QTableWidgetItem(foldermerge::choiceName(entries_.at(entryIdx).choice)));
        }
    }
    updateSummary();
}

bool FolderMergeDialog::entryMatchesFilter(const foldermerge::MergeEntry& entry) const
{
    const int mode = filterCombo_ ? filterCombo_->currentData().toInt() : 0;
    if (mode == 1) {
        const bool isConflict = entry.choice == foldermerge::Unresolved
            || entry.status == foldermerge::Conflict
            || entry.status == foldermerge::AddedConflict
            || entry.status == foldermerge::DeleteConflict
            || entry.status == foldermerge::ReadError;
        if (!isConflict) return false;
    } else if (mode == 2) {
        if (entry.status != foldermerge::Merged && entry.choice != foldermerge::UseMerged) {
            return false;
        }
    } else if (mode == 3) {
        if (entry.status == foldermerge::Equal) return false;
    }
    const QString keyword = filterEdit_ ? filterEdit_->text().trimmed() : QString();
    if (!keyword.isEmpty()
        && !entry.relativePath.contains(keyword, Qt::CaseInsensitive)) {
        return false;
    }
    return true;
}

void FolderMergeDialog::rebuildTable()
{
    table_->setRowCount(0);
    for (int i = 0; i < entries_.size(); ++i) {
        const foldermerge::MergeEntry& entry = entries_.at(i);
        if (!entryMatchesFilter(entry)) continue;
        const int row = table_->rowCount();
        table_->insertRow(row);
        auto* pathItem = new QTableWidgetItem(entry.relativePath);
        pathItem->setData(Qt::UserRole, i);
        table_->setItem(row, 0, pathItem);
        table_->setItem(row, 1, new QTableWidgetItem(foldermerge::statusName(entry.status)));
        table_->setItem(row, 2, new QTableWidgetItem(foldermerge::choiceName(entry.choice)));
    }
}

void FolderMergeDialog::updateSummary()
{
    QString error;
    const foldermerge::MergePlan plan = foldermerge::buildPlan(entries_, outputEdit_->text().trimmed(), &error);
    if (!error.isEmpty()) {
        summaryLabel_->setText(error);
        executeButton_->setEnabled(false);
        executeAction_->setEnabled(false);
        return;
    }
    int mergedCount = 0;
    for (const auto& e : entries_) {
        if (e.choice == foldermerge::UseMerged) ++mergedCount;
    }
    summaryLabel_->setText(text("待复制 %1 项；已手动合并 %2 项；未解决 %3 项；跳过 %4 项")
                               .arg(plan.copies.size())
                               .arg(mergedCount)
                               .arg(plan.unresolvedCount)
                               .arg(plan.skippedCount));
    const bool ready = !entries_.isEmpty() && plan.unresolvedCount == 0;
    executeButton_->setEnabled(ready);
    executeAction_->setEnabled(ready);
}

void FolderMergeDialog::execute()
{
    const QString output = outputEdit_->text().trimmed();
    QString error;
    const foldermerge::MergePlan plan = foldermerge::buildPlan(entries_, output, &error);
    if (!error.isEmpty() || plan.unresolvedCount > 0) {
        QMessageBox::warning(this, text("无法执行合并"), error.isEmpty() ? text("仍有未解决冲突，不能执行合并。") : error);
        return;
    }
    const QFileInfo outputInfo(output);
    const QString left = QFileInfo(leftEdit_->text().trimmed()).canonicalFilePath();
    const QString base = QFileInfo(baseEdit_->text().trimmed()).canonicalFilePath();
    const QString right = QFileInfo(rightEdit_->text().trimmed()).canonicalFilePath();
    const QString outputCanonical = outputInfo.exists() ? outputInfo.canonicalFilePath() : QDir::cleanPath(outputInfo.absoluteFilePath());
    if (outputCanonical.isEmpty() || pathInside(outputCanonical, left) || pathInside(outputCanonical, base) || pathInside(outputCanonical, right)) {
        QMessageBox::warning(this, text("输出路径不安全"), text("输出文件夹不能位于三个输入文件夹内。"));
        return;
    }
    if (outputInfo.exists() && !outputInfo.isDir()) {
        QMessageBox::warning(this, text("输出路径无效"), text("输出路径不是文件夹。"));
        return;
    }
    if (outputInfo.exists()) {
        const QStringList existing = QDir(output).entryList(
            QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        if (!existing.isEmpty()
            && QMessageBox::question(
                   this,
                   text("输出文件夹非空"),
                   text("输出文件夹中已有 %1 个文件或目录，继续执行可能覆盖同名文件。确认写入该文件夹吗？")
                       .arg(existing.size()),
                   QMessageBox::Yes | QMessageBox::No,
                   QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
    }
    if (QMessageBox::question(this, text("确认执行合并"), text("将按当前预览写入输出文件夹，是否继续？")) != QMessageBox::Yes) return;
    if (busy()) return;
    if (!QDir().mkpath(output)) {
        QMessageBox::warning(this, text("创建输出失败"), text("无法创建输出文件夹。"));
        return;
    }
    if (plan.copies.isEmpty()) {
        summaryLabel_->setText(text("三方文件夹合并已完成（所有项均已就绪或跳过）。"));
        QMessageBox::information(this, text("合并完成"), text("三方文件夹合并已完成（所有项均已就绪或跳过）。"));
        return;
    }
    summaryLabel_->setText(text("正在后台执行三方合并..."));
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    const QVector<foldercopy::CopyOperation> ops = plan.copies;
    setRunning(true);
    taskHost_->start(
        [ops](const std::atomic_bool& canceled,
              const comparetask::AsyncTaskHost::ProgressReporter& reportProgress) -> comparetask::AsyncTaskOutcome {
            const foldercopy::CopyResult res = foldercopy::copyFilesAtomically(
                ops, 8ll * 1024ll * 1024ll,
                [&canceled]() { return canceled.load(std::memory_order_relaxed); },
                [&reportProgress](const foldercopy::CopyProgress& p) {
                    reportProgress(static_cast<int>(p.filesCopied),
                                   static_cast<int>(p.filesTotal),
                                   p.currentPath);
                });
            return {res.ok, res.canceled, res.error};
        },
        [this](const comparetask::AsyncTaskOutcome& outcome) {
            setRunning(false);
            updateSummary();
            if (!outcome.ok) {
                const QString msg = outcome.canceled ? text("合并已取消。") : outcome.error;
                summaryLabel_->setText(msg);
                QMessageBox::warning(this, text("合并执行失败"), msg);
                return;
            }
            summaryLabel_->setText(text("三方文件夹合并已完成。"));
            QMessageBox::information(this, text("合并完成"), text("三方文件夹合并已完成。"));
        },
        [this](int copied, int total, const QString& current) {
            const int pct = total > 0 ? static_cast<int>(qint64(copied) * 1000 / total) : 0;
            progressBar_->setValue(qBound(0, pct, 1000));
            summaryLabel_->setText(text("正在复制 %1 / %2：%3").arg(copied).arg(total).arg(current));
        });
}

bool FolderMergeDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的文件夹合并分析结果。");
        return false;
    }
    QVector<QStringList> rows;
    for (const auto& e : entries_) {
        rows.append(QStringList{e.relativePath, foldermerge::statusName(e.status), foldermerge::choiceName(e.choice)});
    }
    printbus::PrintJob job;
    job.title = text("三方文件夹合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件夹"), leftEdit_->text()}, {text("基准文件夹"), baseEdit_->text()},
         {text("右侧文件夹"), rightEdit_->text()}, {text("条目数"), QString::number(entries_.size())}},
        {text("相对路径"), text("状态"), text("裁决")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_FolderMerge_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void FolderMergeDialog::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("请先分析三方文件夹合并。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& e : entries_) {
        rows.append(QStringList{e.relativePath, foldermerge::statusName(e.status), foldermerge::choiceName(e.choice)});
    }
    printbus::PrintJob job;
    job.title = text("三方文件夹合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件夹"), leftEdit_->text()}, {text("基准文件夹"), baseEdit_->text()},
         {text("右侧文件夹"), rightEdit_->text()}},
        {text("相对路径"), text("状态"), text("裁决")},
        rows);
    printbus::preview(this, job);
}

void FolderMergeDialog::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("请先分析三方文件夹合并。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& e : entries_) {
        rows.append(QStringList{e.relativePath, foldermerge::statusName(e.status), foldermerge::choiceName(e.choice)});
    }
    printbus::PrintJob job;
    job.title = text("三方文件夹合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件夹"), leftEdit_->text()}, {text("基准文件夹"), baseEdit_->text()},
         {text("右侧文件夹"), rightEdit_->text()}},
        {text("相对路径"), text("状态"), text("裁决")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_FolderMerge_Report.pdf");
    printbus::promptExportPdf(this, job);
}
