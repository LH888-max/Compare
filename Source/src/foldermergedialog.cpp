#include "foldermergedialog.h"

#include "foldercopy.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QDir>
#include <QAction>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QGridLayout>
#include <QLineEdit>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSizePolicy>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QThread>
#include <QVBoxLayout>
#include <QHBoxLayout>

#include <algorithm>
#include <atomic>

class MergeScanThread : public QThread {
public:
    MergeScanThread(QString left, QString base, QString right, QObject* parent)
        : QThread(parent), left_(std::move(left)), base_(std::move(base)), right_(std::move(right))
    {
    }

    void requestCancel() { canceled_.store(true, std::memory_order_relaxed); }
    const foldermerge::MergeResult& result() const { return result_; }

protected:
    void run() override
    {
        result_ = foldermerge::analyzeFolders(
            left_, base_, right_, 8ll * 1024ll * 1024ll,
            [this]() { return canceled_.load(std::memory_order_relaxed); });
    }

private:
    QString left_;
    QString base_;
    QString right_;
    std::atomic_bool canceled_{false};
    foldermerge::MergeResult result_;
};

class MergeCopyThread : public QThread {
public:
    MergeCopyThread(QVector<foldercopy::CopyOperation> ops, QObject* parent)
        : QThread(parent), ops_(std::move(ops))
    {
    }

    void requestCancel() { canceled_.store(true, std::memory_order_relaxed); }
    const foldercopy::CopyResult& result() const { return result_; }
    void setProgressHandler(std::function<void(quint64, quint64, const QString&)> handler)
    {
        onProgress_ = std::move(handler);
    }

protected:
    void run() override
    {
        result_ = foldercopy::copyFilesAtomically(
            ops_, 8ll * 1024ll * 1024ll,
            [this]() { return canceled_.load(std::memory_order_relaxed); },
            [this](const foldercopy::CopyProgress& p) {
                if (onProgress_) {
                    onProgress_(p.filesCopied, p.filesTotal, p.currentPath);
                }
            });
    }

private:
    QVector<foldercopy::CopyOperation> ops_;
    std::atomic_bool canceled_{false};
    std::function<void(quint64, quint64, const QString&)> onProgress_;
    foldercopy::CopyResult result_;
};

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
      summaryLabel_(nullptr),
      progressBar_(nullptr),
      table_(new QTableWidget(this))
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
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setObjectName(QStringLiteral("folderMergeResults"));
    table_->setToolTip(text("双击冲突行可直达三方文本合并查看与裁决"));
    QObject::connect(table_, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (row < 0 || row >= entries_.size()) return;
        const foldermerge::MergeEntry& e = entries_.at(row);
        if (e.leftPath.isEmpty() && e.rightPath.isEmpty() && e.basePath.isEmpty()) return;
        const QString outRoot = outputEdit_->text().trimmed();
        const QString outFile = outRoot.isEmpty() ? QString() : QDir(outRoot).filePath(e.relativePath);
        emit openTextMergeRequested(e.basePath, e.leftPath, e.rightPath, outFile);
    });

    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(table_);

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
    workflowux::installStandardShortcuts(this, analyzeButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {table_});
    workflowux::setTabSequence({leftEdit_, leftBrowse, baseEdit_, baseBrowse,
                                rightEdit_, rightBrowse, outputEdit_, outputBrowse,
                                analyzeButton_});
}

FolderMergeDialog::~FolderMergeDialog()
{
    if (scanThread_) {
        scanThread_->disconnect(this);
        scanThread_->requestCancel();
        scanThread_->wait();
    }
    if (copyThread_) {
        copyThread_->disconnect(this);
        copyThread_->requestCancel();
        copyThread_->wait();
    }
}

bool FolderMergeDialog::busy() const
{
    return scanThread_ != nullptr || copyThread_ != nullptr;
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
    if (scanThread_) {
        scanThread_->requestCancel();
        summaryLabel_->setText(text("正在取消三方分析..."));
    }
    if (copyThread_) {
        copyThread_->requestCancel();
        summaryLabel_->setText(text("正在取消三方合并..."));
    }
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
    scanThread_ = new MergeScanThread(left, base, right, this);
    MergeScanThread* running = scanThread_;
    connect(running, &QThread::finished, this, [this, running]() {
        const foldermerge::MergeResult result = running->result();
        running->deleteLater();
        if (scanThread_ != running) return;
        scanThread_ = nullptr;
        progressBar_->setRange(0, 1000);
        setRunning(false);
        if (result.canceled) {
            summaryLabel_->setText(text("三方文件夹分析已取消。"));
            return;
        }
        if (!result.ok) {
            summaryLabel_->setText(text("三方分析失败：") + result.error);
            QMessageBox::warning(this, text("三方分析失败"), result.error);
            return;
        }
        entries_ = result.entries;
        rebuildTable();
        updateSummary();
    });
    setRunning(true);
    scanThread_->start();
}

void FolderMergeDialog::chooseLeft() { choose(foldermerge::UseLeft); }
void FolderMergeDialog::chooseBase() { choose(foldermerge::UseBase); }
void FolderMergeDialog::chooseRight() { choose(foldermerge::UseRight); }
void FolderMergeDialog::chooseSkip() { choose(foldermerge::Skip); }

void FolderMergeDialog::choose(foldermerge::MergeChoice choice)
{
    if (busy()) return;
    const int row = table_->currentRow();
    if (row < 0 || row >= entries_.size()) {
        QMessageBox::information(this, text("尚未选择项目"), text("请先在结果表中选择一行。"));
        return;
    }
    QString error;
    if (!foldermerge::setChoice(&entries_, row, choice, &error)) {
        QMessageBox::warning(this, text("选择失败"), error);
        return;
    }
    if (QTableWidgetItem* choiceItem = table_->item(row, 2)) {
        choiceItem->setText(foldermerge::choiceName(entries_.at(row).choice));
    } else {
        table_->setItem(row, 2, new QTableWidgetItem(foldermerge::choiceName(entries_.at(row).choice)));
    }
    table_->selectRow(row);
    updateSummary();
}

void FolderMergeDialog::rebuildTable()
{
    table_->setRowCount(entries_.size());
    for (int i = 0; i < entries_.size(); ++i) {
        const foldermerge::MergeEntry& entry = entries_.at(i);
        table_->setItem(i, 0, new QTableWidgetItem(entry.relativePath));
        table_->setItem(i, 1, new QTableWidgetItem(foldermerge::statusName(entry.status)));
        table_->setItem(i, 2, new QTableWidgetItem(foldermerge::choiceName(entry.choice)));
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
    summaryLabel_->setText(text("待复制 %1 项；未解决 %2 项；跳过 %3 项")
                          .arg(plan.copies.size()).arg(plan.unresolvedCount).arg(plan.skippedCount));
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
    if (outputInfo.exists() && !QDir(output).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot).isEmpty()) {
        QMessageBox::warning(this, text("输出文件夹非空"), text("为避免覆盖未纳入本次计划的文件，输出文件夹必须为空。"));
        return;
    }
    if (QMessageBox::question(this, text("确认执行合并"), text("将按当前预览写入输出文件夹，是否继续？")) != QMessageBox::Yes) return;
    if (busy()) return;
    if (!QDir().mkpath(output)) {
        QMessageBox::warning(this, text("创建输出失败"), text("无法创建输出文件夹。"));
        return;
    }
    if (plan.copies.isEmpty()) {
        summaryLabel_->setText(text("三方文件夹合并已完成（所有项均已跳过）。"));
        QMessageBox::information(this, text("合并完成"), text("三方文件夹合并已完成（所有项均已跳过，未复制文件）。"));
        return;
    }
    summaryLabel_->setText(text("正在后台执行三方合并..."));
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    copyThread_ = new MergeCopyThread(plan.copies, this);
    MergeCopyThread* running = copyThread_;
    running->setProgressHandler([this, running](quint64 copied, quint64 total, const QString& current) {
        QMetaObject::invokeMethod(this, [this, running, copied, total, current]() {
            if (copyThread_ != running) return;
            const int pct = total > 0 ? static_cast<int>(copied * 1000 / total) : 0;
            progressBar_->setValue(qBound(0, pct, 1000));
            summaryLabel_->setText(text("正在复制 %1 / %2：%3").arg(copied).arg(total).arg(current));
        }, Qt::QueuedConnection);
    });
    connect(running, &QThread::finished, this, [this, running]() {
        const foldercopy::CopyResult copyResult = running->result();
        running->deleteLater();
        if (copyThread_ != running) return;
        copyThread_ = nullptr;
        setRunning(false);
        updateSummary();
        if (!copyResult.ok) {
            const QString msg = copyResult.canceled ? text("合并已取消。") : copyResult.error;
            summaryLabel_->setText(msg);
            QMessageBox::warning(this, text("合并执行失败"), msg);
            return;
        }
        summaryLabel_->setText(text("三方文件夹合并已完成。"));
        QMessageBox::information(this, text("合并完成"), text("三方文件夹合并已完成。"));
    });
    setRunning(true);
    copyThread_->start();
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
