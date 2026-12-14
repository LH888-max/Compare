#include "executablecomparedialog.h"

#include "asynctaskhost.h"
#include "formatregistry.h"
#include "printbus.h"
#include "executablereport.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

} // namespace

class ExecutableResultModel : public QAbstractTableModel {
public:
    explicit ExecutableResultModel(QObject* parent)
        : QAbstractTableModel(parent), result_(0), differencesOnly_(false),
          sortColumn_(0), sortOrder_(Qt::AscendingOrder)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : fields_.size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 4;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!result_ || !index.isValid() || index.row() < 0
            || index.row() >= fields_.size() || index.column() < 0
            || index.column() >= 4) {
            return QVariant();
        }
        const QString& field = fields_.at(index.row());
        const bool hasLeft = result_->left.fields.contains(field);
        const bool hasRight = result_->right.fields.contains(field);
        const QString leftValue = result_->left.fields.value(field);
        const QString rightValue = result_->right.fields.value(field);
        const bool equal = hasLeft && hasRight && leftValue == rightValue;
        if (role == Qt::BackgroundRole) {
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            if ((index.column() == 1 && !hasLeft) || (index.column() == 2 && !hasRight)) {
                return QBrush(dark ? QColor(45, 52, 64) : QColor(226, 232, 240), Qt::BDiagPattern);
            }
            if (!equal) {
                return dark ? QColor(62, 30, 36) : QColor(255, 225, 228);
            }
        }
        if (role == Qt::UserRole + 1) {
            return !equal;
        }
        if (role != Qt::DisplayRole) {
            return QVariant();
        }
        return displayValue(field, index.column());
    }

    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return QVariant();
        }
        static const char* headers[] = {"属性", "值", "值", "状态"};
        return section >= 0 && section < 4 ? text(headers[section]) : QVariant();
    }

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override
    {
        if (column < 0 || column >= 4) {
            return;
        }
        beginResetModel();
        sortColumn_ = column;
        sortOrder_ = order;
        sortFields();
        endResetModel();
    }

    void refresh(const executablecompare::ExecutableCompareResult* result,
                 bool differencesOnly,
                 const QString& filterText = QString())
    {
        beginResetModel();
        result_ = result && result->ok ? result : 0;
        differencesOnly_ = differencesOnly;
        fields_.clear();
        if (result_) {
            QSet<QString> fieldSet;
            for (auto it = result_->left.fields.constBegin();
                 it != result_->left.fields.constEnd(); ++it) {
                fieldSet.insert(it.key());
            }
            for (auto it = result_->right.fields.constBegin();
                 it != result_->right.fields.constEnd(); ++it) {
                fieldSet.insert(it.key());
            }
            fields_ = fieldSet.values();
            fields_.sort(Qt::CaseInsensitive);
            if (differencesOnly_) {
                for (int i = fields_.size() - 1; i >= 0; --i) {
                    const QString& field = fields_.at(i);
                    const bool hasLeft = result_->left.fields.contains(field);
                    const bool hasRight = result_->right.fields.contains(field);
                    if (hasLeft == hasRight
                        && (!hasLeft || result_->left.fields.value(field)
                                           == result_->right.fields.value(field))) {
                        fields_.removeAt(i);
                    }
                }
            }
            const QString needle = filterText.trimmed();
            if (!needle.isEmpty()) {
                for (int i = fields_.size() - 1; i >= 0; --i) {
                    const QString& field = fields_.at(i);
                    const QString lv = result_->left.fields.value(field);
                    const QString rv = result_->right.fields.value(field);
                    if (!field.contains(needle, Qt::CaseInsensitive)
                        && !lv.contains(needle, Qt::CaseInsensitive)
                        && !rv.contains(needle, Qt::CaseInsensitive)) {
                        fields_.removeAt(i);
                    }
                }
            }
            sortFields();
        }
        endResetModel();
    }

private:
    QVariant displayValue(const QString& field, int column) const
    {
        const bool hasLeft = result_->left.fields.contains(field);
        const bool hasRight = result_->right.fields.contains(field);
        const QString leftValue = result_->left.fields.value(field);
        const QString rightValue = result_->right.fields.value(field);
        const bool equal = hasLeft && hasRight && leftValue == rightValue;
        switch (column) {
        case 0: return field;
        case 1: return !hasLeft ? QString() : leftValue.isEmpty() ? text("(空)") : leftValue;
        case 2: return !hasRight ? QString() : rightValue.isEmpty() ? text("(空)") : rightValue;
        case 3: return equal ? text("相同") : text("不同");
        default: return QVariant();
        }
    }

    void sortFields()
    {
        const int column = sortColumn_;
        const Qt::SortOrder order = sortOrder_;
        std::stable_sort(fields_.begin(), fields_.end(),
                         [this, column, order](const QString& left,
                                               const QString& right) {
            const int comparison = QString::localeAwareCompare(
                displayValue(left, column).toString(),
                displayValue(right, column).toString());
            return order == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
        });
    }

    const executablecompare::ExecutableCompareResult* result_;
    bool differencesOnly_;
    QStringList fields_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

ExecutableCompareDialog::ExecutableCompareDialog(const QString& leftPath,
                                                 const QString& rightPath,
                                                 QWidget* parent,
                                                 const workflowux::AppMenus& menus)
    : QDialog(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      quickFilterEdit_(new QLineEdit(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      exportButton_(new QPushButton(text("导出 CSV"), this)),
      differencesOnlyCheck_(new QCheckBox(text("仅显示不同属性"), this)),
      allButton_(new QToolButton(this)), differencesButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      startAction_(new QAction(text("重新比较"), this)),
      cancelAction_(new QAction(text("取消"), this)),
      leftBrowseAction_(new QAction(text("选择左侧文件..."), this)),
      rightBrowseAction_(new QAction(text("选择右侧文件..."), this)),
      exportAction_(new QAction(text("导出 CSV..."), this)),
      differencesAction_(new QAction(text("仅显示差异"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      pairedResults_(new PairedResultView(this)),
      table_(0),
      model_(new ExecutableResultModel(this)),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      restoring_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择左右两个 Windows EXE、DLL 或其他 PE 文件。"), this, false);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    connect(startAction_, &QAction::triggered, this, &ExecutableCompareDialog::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &ExecutableCompareDialog::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &ExecutableCompareDialog::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &ExecutableCompareDialog::browseRight);
    connect(exportAction_, &QAction::triggered, this, &ExecutableCompareDialog::exportReport);
    differencesAction_->setCheckable(true);
    connect(differencesAction_, &QAction::toggled, differencesOnlyCheck_, &QCheckBox::setChecked);
    qRegisterMetaType<executablecompare::ExecutableCompareResult>(
        "executablecompare::ExecutableCompareResult");
    setWindowTitle(text("Windows 可执行文件版本信息比较"));
    resize(1100, 680);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setObjectName(QStringLiteral("executableLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("executableRightPath"));
    quickFilterEdit_->setObjectName(QStringLiteral("executableQuickFilter"));
    quickFilterEdit_->setPlaceholderText(text("筛选属性或值..."));
    quickFilterEdit_->setClearButtonEnabled(true);
    quickFilterEdit_->setMaximumWidth(200);
    leftButton_->setObjectName(QStringLiteral("executableLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("executableRightBrowse"));
    startButton_->setObjectName(QStringLiteral("executableStartButton"));
    cancelButton_->setObjectName(QStringLiteral("executableCancelButton"));
    exportButton_->setObjectName(QStringLiteral("executableExportButton"));
    differencesOnlyCheck_->setObjectName(QStringLiteral("executableDifferencesOnly"));
    const QList<QPair<QToolButton*, QPair<QString, QString>>> taskButtons = {
        {allButton_, {QStringLiteral("executableAll"), text("全部")}},
        {differencesButton_, {QStringLiteral("executableDiffs"), text("差异")}},
        {swapButton_, {QStringLiteral("executableSwap"), text("交换")}}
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
    pairedResults_->setSideTitles(text("左侧 PE 文件 A"), text("右侧 PE 文件 B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("executableResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("executableRightResults"));
    model_->setObjectName(QStringLiteral("executableResultsModel"));
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 3}, {0, 2});
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);

    progressBar_->setRange(0, 2);
    progressBar_->setValue(0);

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(text("左侧 A"), this);
    QLabel* rightPathLabel = new QLabel(text("右侧 B"), this);
    leftPathLabel->setObjectName(QStringLiteral("executableLeftPathLabel"));
    rightPathLabel->setObjectName(QStringLiteral("executableRightPathLabel"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   text("左侧可执行文件路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   text("右侧可执行文件路径"));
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
        QStringLiteral("executableCommandBar"), this);
    controls->addButton(allButton_, ResponsiveCommandBar::Essential, text("全部"));
    controls->addButton(differencesButton_, ResponsiveCommandBar::Essential, text("差异"));
    pairedResults_->attachNav(controls);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary, text("交换"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    controls->addAuxiliaryWidget(quickFilterEdit_, ResponsiveCommandBar::Secondary);

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->setVisible(false);
    differencesOnlyCheck_->setVisible(false);


    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, 128);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
        view->setColumnWidth(3, 96);
    }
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
    shellCommands.session = {{QString(), nullptr, startAction_},
                             {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_},
                          {QString(), nullptr, rightBrowseAction_},
                          {QString(), nullptr, exportAction_}};
    shellCommands.view = {{QString(), nullptr, differencesAction_}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        text("Windows 可执行文件版本信息比较"), shellCommands, menus);
    layout->addWidget(shell, 1);

    workflowux::setShellAction(allButton_, workflowux::ShellAll);
    workflowux::setShellAction(differencesButton_, workflowux::ShellDifferences);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    connect(leftEdit_, &QLineEdit::textChanged, this, &ExecutableCompareDialog::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &ExecutableCompareDialog::notifyInputsChanged);
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(differencesOnlyCheck_, &QCheckBox::toggled, this, &ExecutableCompareDialog::notifyInputsChanged);
    connect(quickFilterEdit_, &QLineEdit::textChanged, this, &ExecutableCompareDialog::populateTable);
    connect(leftButton_, &QPushButton::clicked, this, &ExecutableCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &ExecutableCompareDialog::browseRight);
    connect(startButton_, &QPushButton::clicked, this, &ExecutableCompareDialog::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &ExecutableCompareDialog::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &ExecutableCompareDialog::exportReport);
    connect(differencesOnlyCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        allButton_->setChecked(!checked);
        differencesButton_->setChecked(checked);
        populateTable();
    });
    connect(allButton_, &QToolButton::clicked, this, [this]() {
        differencesOnlyCheck_->setChecked(false);
    });
    connect(differencesButton_, &QToolButton::clicked, this, [this]() {
        differencesOnlyCheck_->setChecked(true);
    });
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (quickFilterEdit_) {
            quickFilterEdit_->setFocus(Qt::ShortcutFocusReason);
            quickFilterEdit_->selectAll();
        }
    });
    connect(swapButton_, &QToolButton::clicked, this, &ExecutableCompareDialog::swapSides);
    workflowux::configureExport(exportButton_, text("全部已读取的版本和 PE 字段"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView()});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                allButton_, differencesButton_,
                                swapButton_, startButton_, cancelButton_,
                                exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

ExecutableCompareDialog::~ExecutableCompareDialog()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

bool ExecutableCompareDialog::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void ExecutableCompareDialog::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

bool ExecutableCompareDialog::canRecompare() const
{
    return !busy();
}

void ExecutableCompareDialog::recompare()
{
    if (canRecompare()) startCompare();
}

QString ExecutableCompareDialog::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void ExecutableCompareDialog::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

bool ExecutableCompareDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("可执行文件比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void ExecutableCompareDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> ExecutableCompareDialog::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
}

void ExecutableCompareDialog::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isFile();
        })) {
        setDropStatus(text("请拖入一个或两个本地 PE 文件。"));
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

QJsonObject ExecutableCompareDialog::sessionState() const
{
    return {
        {QStringLiteral("executableLeftPath"), leftEdit_->text()},         {QStringLiteral("executableRightPath"), rightEdit_->text()},         {QStringLiteral("executableDifferencesOnly"), differencesOnlyCheck_->isChecked()}
    };
}

bool ExecutableCompareDialog::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = text("可执行文件任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("executableLeftPath")).toString());     rightEdit_->setText(state.value(QStringLiteral("executableRightPath")).toString());     differencesOnlyCheck_->setChecked(state.value(QStringLiteral("executableDifferencesOnly")).toBool());
    restoring_ = false;
    return true;
}

void ExecutableCompareDialog::browseLeft()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择左侧 PE 文件"), QString(),
        formatregistry::fileDialogFilter(QStringLiteral("executable")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ExecutableCompareDialog::swapSides()
{
    if (busy()) return;
    const QString left = leftEdit_->text(); leftEdit_->setText(rightEdit_->text());
    rightEdit_->setText(left); if (result_.ok) startCompare();
}

void ExecutableCompareDialog::browseRight()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择右侧 PE 文件"), QString(),
        formatregistry::fileDialogFilter(QStringLiteral("executable")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ExecutableCompareDialog::runCompare()
{
    startCompare();
}

void ExecutableCompareDialog::startCompare()
{
    if (busy()) {
        return;
    }
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件"), text("请选择左右两个 PE 文件。"));
        return;
    }
    result_ = executablecompare::ExecutableCompareResult();
    model_->refresh(0, differencesOnlyCheck_->isChecked());
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在读取 PE 头和版本资源..."));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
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
            out.error = resultBox->error.isEmpty() ? text("无法完成可执行文件比较。") : resultBox->error;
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

void ExecutableCompareDialog::cancelCompare()
{
    if (!busy()) {
        return;
    }
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消版本信息比较..."));
}

void ExecutableCompareDialog::exportReport()
{
    if (!result_.ok) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this, text("导出可执行文件版本报告"), QString(), text("CSV 文件 (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!executablecompare::saveExecutableReportCsv(path, result_, &error)) {
        QMessageBox::warning(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("可执行文件版本报告已保存：") + path);
}

void ExecutableCompareDialog::updateProgress(int filesProcessed, int filesTotal)
{
    progressBar_->setRange(0, filesTotal);
    progressBar_->setValue(filesProcessed);
    statusLabel_->setText(text("正在读取 PE 版本信息：%1 / %2 个文件")
                              .arg(filesProcessed).arg(filesTotal));
}

void ExecutableCompareDialog::comparisonCompleted(
    const executablecompare::ExecutableCompareResult& result)
{
    result_ = result;
    populateTable();
    pairedResults_->selectFirstDifference();
    progressBar_->setValue(progressBar_->maximum());
    statusLabel_->setText(result.equal
                              ? text("版本信息比较完成：所有已读取属性相同。")
                              : text("版本信息比较完成：发现 %1 个不同属性。")
                                    .arg(result.differences.size()));
}

void ExecutableCompareDialog::comparisonCanceled()
{
    statusLabel_->setText(text("版本信息比较已取消。"));
}

void ExecutableCompareDialog::comparisonFailed(const QString& error)
{
    statusLabel_->setText(text("版本信息比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void ExecutableCompareDialog::populateTable()
{
    model_->refresh(&result_, differencesOnlyCheck_->isChecked(), quickFilterEdit_->text());
    const bool filtered = differencesOnlyCheck_->isChecked() || !quickFilterEdit_->text().trimmed().isEmpty();
    pairedResults_->setEmptyText(
        filtered && model_->rowCount() == 0
            ? text("当前筛选没有匹配结果")
            : text("没有可显示的比较结果"));
    pairedResults_->refreshNavigation();
}

void ExecutableCompareDialog::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    swapButton_->setEnabled(!running);
    startButton_->setEnabled(!running);
    cancelButton_->setEnabled(running);
    differencesOnlyCheck_->setEnabled(!running);
    exportButton_->setEnabled(!running && result_.ok);
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && result_.ok);
    differencesAction_->setEnabled(!running);
    emit busyChanged();
}

bool ExecutableCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的 PE 版本比较结果。");
        return false;
    }
    QVector<QStringList> rows;
    for (const auto& f : result_.differences) {
        rows.append(QStringList{text("不同"), f.field, f.leftValue, f.rightValue});
    }
    printbus::PrintJob job;
    job.title = text("PE / 版本比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件"), leftEdit_->text()}, {text("右侧文件"), rightEdit_->text()}},
        {text("状态"), text("字段"), text("左侧值"), text("右侧值")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_PE_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void ExecutableCompareDialog::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("请先完成 PE 版本比较。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& f : result_.differences) {
        rows.append(QStringList{text("不同"), f.field, f.leftValue, f.rightValue});
    }
    printbus::PrintJob job;
    job.title = text("PE / 版本比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件"), leftEdit_->text()}, {text("右侧文件"), rightEdit_->text()}},
        {text("状态"), text("字段"), text("左侧值"), text("右侧值")},
        rows);
    printbus::preview(this, job);
}

void ExecutableCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("请先完成 PE 版本比较。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& f : result_.differences) {
        rows.append(QStringList{text("不同"), f.field, f.leftValue, f.rightValue});
    }
    printbus::PrintJob job;
    job.title = text("PE / 版本比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件"), leftEdit_->text()}, {text("右侧文件"), rightEdit_->text()}},
        {text("状态"), text("字段"), text("左侧值"), text("右侧值")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_PE_Report.pdf");
    printbus::promptExportPdf(this, job);
}
