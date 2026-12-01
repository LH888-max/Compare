#include "registrycomparedialog.h"

#include "formatregistry.h"
#include "registrycomparethread.h"
#include "registryreport.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QBrush>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString registryFieldStatus(const registrycompare::RegistryDifference& difference)
{
    if (difference.kind != registrycompare::Modified) {
        return registrycompare::differenceKindName(difference.kind);
    }
    const bool typeChanged = difference.typeA != difference.typeB;
    const bool valueChanged = difference.valueA != difference.valueB;
    if (typeChanged && valueChanged) {
        return text("类型和数据已修改");
    }
    if (typeChanged) {
        return text("类型已修改");
    }
    if (valueChanged) {
        return text("数据已修改");
    }
    return registrycompare::differenceKindName(difference.kind);
}

} // namespace

class RegistryResultModel : public QAbstractTableModel {
public:
    explicit RegistryResultModel(QObject* parent)
        : QAbstractTableModel(parent), differences_(0), sortColumn_(1),
          sortOrder_(Qt::AscendingOrder)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : rows_.size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 7;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!differences_ || !index.isValid() || index.row() < 0
            || index.row() >= rows_.size() || index.column() < 0
            || index.column() >= 7) {
            return QVariant();
        }
        const registrycompare::RegistryDifference& difference =
            differences_->at(rows_.at(index.row()));
        if (role == Qt::BackgroundRole) {
            const bool missingLeft = difference.kind == registrycompare::RightOnly
                && (index.column() == 2 || index.column() == 3);
            const bool missingRight = difference.kind == registrycompare::LeftOnly
                && (index.column() == 4 || index.column() == 5);
            if (missingLeft || missingRight) {
                return QBrush(QColor(226, 232, 240), Qt::BDiagPattern);
            }
            const bool typeChanged = difference.kind == registrycompare::Modified
                && difference.typeA != difference.typeB;
            const bool valueChanged = difference.kind == registrycompare::Modified
                && difference.valueA != difference.valueB;
            if (typeChanged && index.column() == 2) return QColor(255, 205, 210);
            if (typeChanged && index.column() == 4) return QColor(210, 240, 220);
            if (valueChanged && index.column() == 3) return QColor(255, 205, 210);
            if (valueChanged && index.column() == 5) return QColor(210, 240, 220);
            return QColor(255, 225, 228);
        }
        if (role == Qt::UserRole + 1) {
            return true;
        }
        if (role == Qt::FontRole && difference.kind == registrycompare::Modified) {
            const bool changedType = difference.typeA != difference.typeB
                && (index.column() == 2 || index.column() == 4);
            const bool changedValue = difference.valueA != difference.valueB
                && (index.column() == 3 || index.column() == 5);
            if (changedType || changedValue) {
                QFont font;
                font.setBold(true);
                return font;
            }
        }
        if (role == Qt::ToolTipRole && index.column() >= 1 && index.column() <= 5) {
            return value(difference, index.column());
        }
        if (role != Qt::DisplayRole) {
            return QVariant();
        }
        return value(difference, index.column());
    }

    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return QVariant();
        }
        static const char* headers[] = {
            "条目", "键/值身份", "类型", "数据", "类型", "数据", "状态"
        };
        return section >= 0 && section < 7 ? text(headers[section]) : QVariant();
    }

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override
    {
        if (column < 0 || column >= 7) {
            return;
        }
        beginResetModel();
        sortColumn_ = column;
        sortOrder_ = order;
        sortRows();
        endResetModel();
    }

    void refresh(const QVector<registrycompare::RegistryDifference>* differences)
    {
        beginResetModel();
        differences_ = differences;
        rows_.clear();
        if (differences_) {
            rows_.reserve(differences_->size());
            for (int i = 0; i < differences_->size(); ++i) {
                rows_.append(i);
            }
            sortRows();
        }
        endResetModel();
    }

private:
    QVariant value(const registrycompare::RegistryDifference& difference,
                   int column) const
    {
        switch (column) {
        case 0: return difference.identity.startsWith(QStringLiteral("K:"))
            ? text("键") : text("值");
        case 1: if (difference.identity.startsWith(QStringLiteral("D:")))
                    return difference.identity.mid(2) + text("\\（默认值）");
                return difference.identity.size() > 2
            ? difference.identity.mid(2) : difference.identity;
        case 2: return difference.typeA;
        case 3: return difference.valueA;
        case 4: return difference.typeB;
        case 5: return difference.valueB;
        case 6: return registryFieldStatus(difference);
        default: return QVariant();
        }
    }

    void sortRows()
    {
        if (!differences_) {
            return;
        }
        const int column = sortColumn_;
        const Qt::SortOrder order = sortOrder_;
        const QVector<registrycompare::RegistryDifference>* differences = differences_;
        std::stable_sort(rows_.begin(), rows_.end(),
                         [this, differences, column, order](int left, int right) {
            const int comparison = QString::localeAwareCompare(
                value(differences->at(left), column).toString(),
                value(differences->at(right), column).toString());
            return order == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
        });
    }

    const QVector<registrycompare::RegistryDifference>* differences_;
    QVector<int> rows_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

RegistryCompareDialog::RegistryCompareDialog(const QString& leftPath,
                                             const QString& rightPath,
                                             QWidget* parent,
                                             const workflowux::AppMenus& menus)
    : QDialog(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      temporaryEdit_(new QLineEdit(this)),
      memorySpin_(new QSpinBox(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      temporaryButton_(new QPushButton(text("选择目录..."), this)),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      exportButton_(new QPushButton(text("导出 CSV"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      advancedButton_(new QToolButton(this)),
      allButton_(new QToolButton(this)),
      differencesButton_(new QToolButton(this)),
      sameButton_(new QToolButton(this)),
      copyButton_(new QToolButton(this)),
      nextButton_(new QToolButton(this)),
      previousButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      reloadButton_(new QToolButton(this)),
      expandButton_(new QToolButton(this)),
      collapseButton_(new QToolButton(this)),
      startAction_(new QAction(text("重新比较"), this)),
      cancelAction_(new QAction(text("取消"), this)),
      leftBrowseAction_(new QAction(text("选择左侧注册表导出..."), this)),
      rightBrowseAction_(new QAction(text("选择右侧注册表导出..."), this)),
      exportAction_(new QAction(text("导出 CSV..."), this)),
      advancedAction_(new QAction(text("高级规则"), this)),
      advancedWidget_(new QWidget(this)),
      pairedResults_(new PairedResultView(this)),
      table_(0),
      model_(new RegistryResultModel(this)),
      thread_(0),
      restoring_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择左右两个 .reg 注册表导出文件。"), this, false);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    connect(startAction_, &QAction::triggered, this, &RegistryCompareDialog::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &RegistryCompareDialog::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &RegistryCompareDialog::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &RegistryCompareDialog::browseRight);
    connect(exportAction_, &QAction::triggered, this, &RegistryCompareDialog::exportReport);
    connect(advancedAction_, &QAction::triggered, advancedButton_, &QToolButton::click);
    qRegisterMetaType<registrycompare::RegistryCompareResult>(
        "registrycompare::RegistryCompareResult");
    setWindowTitle(text("注册表导出比较"));
    resize(1150, 700);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);
    leftEdit_->setObjectName(QStringLiteral("registryLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("registryRightPath"));
    leftButton_->setObjectName(QStringLiteral("registryLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("registryRightBrowse"));
    temporaryEdit_->setObjectName(QStringLiteral("registryTemporaryPath"));
    memorySpin_->setObjectName(QStringLiteral("registrySortMemory"));
    startButton_->setObjectName(QStringLiteral("registryStartButton"));
    cancelButton_->setObjectName(QStringLiteral("registryCancelButton"));
    exportButton_->setObjectName(QStringLiteral("registryExportButton"));
    progressBar_->setObjectName(QStringLiteral("registryProgress"));
    statusLabel_->setObjectName(QStringLiteral("registryStatus"));
    advancedButton_->setObjectName(QStringLiteral("registryAdvancedToggle"));
    advancedButton_->setText(text("规则"));
    advancedButton_->setProperty("sectionToggle", true);
    advancedButton_->setCheckable(true);
    advancedButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advancedButton_->setArrowType(Qt::RightArrow);
    const QList<QPair<QToolButton*, QPair<QString, QString>>> taskButtons = {
        {allButton_, {QStringLiteral("registryAll"), text("全部")}},
        {differencesButton_, {QStringLiteral("registryDifferences"), text("差异")}},
        {sameButton_, {QStringLiteral("registrySame"), text("相同")}},
        {copyButton_, {QStringLiteral("registryCopy"), text("复制")}},
        {nextButton_, {QStringLiteral("registryNextDifference"), text("下一处")}},
        {previousButton_, {QStringLiteral("registryPreviousDifference"), text("上一处")}},
        {swapButton_, {QStringLiteral("registrySwap"), text("交换")}},
        {reloadButton_, {QStringLiteral("registryReload"), text("重新比较")}},
        {expandButton_, {QStringLiteral("registryExpand"), text("展开")}},
        {collapseButton_, {QStringLiteral("registryCollapse"), text("折叠")}}
    };
    for (const auto& taskButton : taskButtons) {
        taskButton.first->setObjectName(taskButton.second.first);
        taskButton.first->setText(taskButton.second.second);
        taskButton.first->setToolButtonStyle(Qt::ToolButtonTextOnly);
    }
    differencesButton_->setCheckable(true);
    differencesButton_->setChecked(true);
    allButton_->setEnabled(false);
    sameButton_->setEnabled(false);
    copyButton_->setEnabled(false);
    expandButton_->setEnabled(false);
    collapseButton_->setEnabled(false);
    allButton_->setToolTip(text("当前 .reg 比较器仅保留差异结果，全部视图尚不可用。"));
    sameButton_->setToolTip(text("当前结果不保留相同条目。"));
    copyButton_->setToolTip(text(".reg 导出比较为只读，不能写入注册表。"));
    expandButton_->setToolTip(text("当前结果是扁平差异列表，不伪造递归注册表树。"));
    collapseButton_->setToolTip(expandButton_->toolTip());
    advancedWidget_->setObjectName(QStringLiteral("registryAdvancedOptions"));
    pairedResults_->setObjectName(QStringLiteral("registryPairedResults"));
    pairedResults_->setSideTitles(text("左侧注册表 A"), text("右侧注册表 B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("registryResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("registryRightResults"));
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    model_->setObjectName(QStringLiteral("registryResultsModel"));
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 2, 3, 6}, {0, 1, 4, 5});
    memorySpin_->setRange(1, 512);
    memorySpin_->setValue(64);
    memorySpin_->setSuffix(text(" MiB"));
    progressBar_->setRange(0, 1000);

    QGridLayout* inputs = new QGridLayout;
    inputs->setContentsMargins(0, 0, 0, 0);
    inputs->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(text("左侧 A"), this);
    QLabel* rightPathLabel = new QLabel(text("右侧 B"), this);
    leftPathLabel->setObjectName(QStringLiteral("registryLeftPathLabel"));
    rightPathLabel->setObjectName(QStringLiteral("registryRightPathLabel"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   text("左侧注册表导出路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   text("右侧注册表导出路径"));
    inputs->addWidget(leftPathLabel, 0, 0);
    inputs->addWidget(leftEdit_, 0, 1);
    inputs->addWidget(leftButton_, 0, 2);
    inputs->addWidget(rightPathLabel, 0, 3);
    inputs->addWidget(rightEdit_, 0, 4);
    inputs->addWidget(rightButton_, 0, 5);
    inputs->setColumnStretch(1, 1);
    inputs->setColumnStretch(4, 1);
    QWidget* pathsWidget = new QWidget(this);
    pathsWidget->setLayout(inputs);

    QGridLayout* advanced = new QGridLayout(advancedWidget_);
    advanced->setContentsMargins(0, 0, 0, 0);
    advanced->addWidget(new QLabel(text("排序临时目录"), this), 0, 0);
    advanced->addWidget(temporaryEdit_, 0, 1);
    advanced->addWidget(temporaryButton_, 0, 2);
    advanced->addWidget(new QLabel(text("排序内存"), this), 1, 0);
    advanced->addWidget(memorySpin_, 1, 1);
    advancedWidget_->setVisible(false);
    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QVBoxLayout* sessionAdvancedLayout = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(0);
    sessionAdvancedLayout->addWidget(advancedWidget_);
    sessionAdvancedRow->setVisible(false);

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("registryCommandBar"), this);
    controls->addButton(allButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(differencesButton_, ResponsiveCommandBar::Essential, text("差异"));
    controls->addButton(sameButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(copyButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(nextButton_, ResponsiveCommandBar::Essential, text("下一处"));
    controls->addButton(previousButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Essential, text("交换"));
    controls->addButton(reloadButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(expandButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(collapseButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary, text("规则"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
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
    shellCommands.session = {{QString(), nullptr, startAction_}, {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_}, {QString(), nullptr, rightBrowseAction_}, {QString(), nullptr, exportAction_}};
    shellCommands.tools = {{QString(), nullptr, advancedAction_}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        text("注册表导出比较"), shellCommands, menus);
    layout->addWidget(shell, 1);
    workflowux::setShellAction(allButton_, workflowux::ShellAll);
    workflowux::setShellAction(differencesButton_, workflowux::ShellDifferences);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(reloadButton_, workflowux::ShellReload);
    workflowux::setShellAction(nextButton_, workflowux::ShellNextDifference);
    workflowux::setShellAction(previousButton_, workflowux::ShellPreviousDifference);
    connect(leftEdit_, &QLineEdit::textChanged, this, &RegistryCompareDialog::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &RegistryCompareDialog::notifyInputsChanged);
    connect(temporaryEdit_, &QLineEdit::textChanged, this, &RegistryCompareDialog::notifyInputsChanged);
    connect(memorySpin_, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, &RegistryCompareDialog::notifyInputsChanged);
    connect(leftButton_, &QPushButton::clicked, this, &RegistryCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &RegistryCompareDialog::browseRight);
    connect(temporaryButton_, &QPushButton::clicked,
             this, &RegistryCompareDialog::browseTemporaryDirectory);
    connect(startButton_, &QPushButton::clicked, this, &RegistryCompareDialog::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &RegistryCompareDialog::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &RegistryCompareDialog::exportReport);
    connect(swapButton_, &QToolButton::clicked, this, &RegistryCompareDialog::swapSides);
    connect(reloadButton_, &QToolButton::clicked, this, &RegistryCompareDialog::startCompare);
    connect(nextButton_, &QToolButton::clicked,
            pairedResults_->findChild<QPushButton*>(QStringLiteral("pairedNextDifference")),
            &QPushButton::click);
    connect(previousButton_, &QToolButton::clicked,
            pairedResults_->findChild<QPushButton*>(QStringLiteral("pairedPreviousDifference")),
            &QPushButton::click);
    connect(differencesButton_, &QToolButton::clicked, this, [this]() {
        differencesButton_->setChecked(true);
    });
    connect(advancedButton_, &QToolButton::toggled, this,
            [this, sessionAdvancedRow](bool checked) {
        sessionAdvancedRow->setVisible(checked);
        advancedWidget_->setVisible(checked);
        advancedButton_->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    });
    workflowux::configureExport(exportButton_, text("当前有界保留的注册表差异"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                differencesButton_, nextButton_, previousButton_, swapButton_,
                                reloadButton_, advancedButton_, startButton_, cancelButton_,
                                exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

RegistryCompareDialog::~RegistryCompareDialog()
{
    if (thread_) {
        thread_->disconnect(this);
        thread_->requestCancel();
        thread_->wait();
    }
}

void RegistryCompareDialog::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

bool RegistryCompareDialog::canRecompare() const
{
    return !busy();
}

void RegistryCompareDialog::recompare()
{
    if (canRecompare()) startCompare();
}

QString RegistryCompareDialog::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void RegistryCompareDialog::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

bool RegistryCompareDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("注册表比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void RegistryCompareDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> RegistryCompareDialog::dropSide(const QPoint& globalPos) const
{
    const QWidget* hit = childAt(mapFromGlobal(globalPos));
    if (!hit) return std::nullopt;
    for (bool right : {false, true}) {
        const QWidget* view = right ? pairedResults_->rightView() : table_;
        const QWidget* edit = right ? rightEdit_ : leftEdit_;
        const QWidget* browse = right ? rightButton_ : leftButton_;
        for (const QWidget* widget : {view, edit, browse}) {
            if (widget == hit || widget->isAncestorOf(hit)) return right;
        }
    }
    return std::nullopt;
}

void RegistryCompareDialog::dropFiles(const QStringList& paths, std::optional<bool> side)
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
        const QString previous = inputPath(right);
        if (!previous.isEmpty() && QDir::cleanPath(previous) != QDir::cleanPath(paths.first())
            && QMessageBox::question(
                   this, text("确认替换输入"),
                   text("当前%1注册表已载入，是否替换为拖入的文件？").arg(right ? text("右侧") : text("左侧")),
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        if (busy()) return;
        setInputPath(right, paths.first());
    }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

QJsonObject RegistryCompareDialog::sessionState() const
{
    return {
        {QStringLiteral("registryLeftPath"), leftEdit_->text()},         {QStringLiteral("registryRightPath"), rightEdit_->text()},         {QStringLiteral("registryTemporaryPath"), temporaryEdit_->text()},         {QStringLiteral("registrySortMemory"), memorySpin_->value()}
    };
}

bool RegistryCompareDialog::restoreState(const QJsonObject& state, QString* error)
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

void RegistryCompareDialog::browseLeft()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择左侧注册表导出"), QString(), formatregistry::fileDialogFilter(QStringLiteral("registry")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void RegistryCompareDialog::browseRight()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择右侧注册表导出"), QString(), formatregistry::fileDialogFilter(QStringLiteral("registry")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void RegistryCompareDialog::browseTemporaryDirectory()
{
    const QString path = QFileDialog::getExistingDirectory(
        this, text("选择外部排序临时目录"), temporaryEdit_->text());
    if (!path.isEmpty()) temporaryEdit_->setText(path);
}

void RegistryCompareDialog::runCompare()
{
    startCompare();
}

void RegistryCompareDialog::startCompare()
{
    if (thread_) return;
    if (leftEdit_->text().trimmed().isEmpty() || rightEdit_->text().trimmed().isEmpty()) {
        statusLabel_->setText(text("请先选择左右两个 .reg 文件。"));
        return;
    }
    registrycompare::RegistryCompareOptions options;
    options.sortMemoryBytes = static_cast<qint64>(memorySpin_->value()) * 1024ll * 1024ll;
    options.sortTemporaryDirectory = temporaryEdit_->text().trimmed();
    result_ = registrycompare::RegistryCompareResult();
    model_->refresh(&result_.differences);
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在流式读取并外部排序注册表条目..."));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    thread_ = new RegistryCompareThread(leftEdit_->text().trimmed(),
                                        rightEdit_->text().trimmed(), options, this);
    RegistryCompareThread* runningThread = thread_;
    connect(runningThread, &RegistryCompareThread::progressUpdated, this,
            [this, runningThread](int phase, quint64 a, quint64 b, quint64 sizeA,
                                  quint64 sizeB, quint64 entries, quint64 differences) {
        if (thread_ == runningThread && !runningThread->cancelRequested()) {
            updateProgress(phase, a, b, sizeA, sizeB, entries, differences);
        }
    });
    connect(runningThread, &QThread::finished, this, [this, runningThread]() {
        runningThread->deleteLater();
        if (thread_ != runningThread) return;
        const auto& result = runningThread->result();
        if (result.canceled) comparisonCanceled();
        else if (!result.ok) comparisonFailed(result.error);
        else comparisonCompleted(result);
        thread_ = nullptr;
        setRunning(false);
    });
    setRunning(true);
    thread_->start();
}

void RegistryCompareDialog::cancelCompare()
{
    if (thread_) {
        thread_->requestCancel();
        cancelButton_->setEnabled(false);
        cancelAction_->setEnabled(false);
        statusLabel_->setText(text("正在取消注册表比较..."));
    }
}

void RegistryCompareDialog::swapSides()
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

void RegistryCompareDialog::exportReport()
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

void RegistryCompareDialog::updateProgress(int phase, quint64 bytesReadA,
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

void RegistryCompareDialog::comparisonCompleted(
    const registrycompare::RegistryCompareResult& result)
{
    result_ = result;
    populateTable();
    pairedResults_->selectFirstDifference();
    progressBar_->setValue(1000);
    statusLabel_->setText(result.equal ? text("注册表比较完成：相同。")
                                       : text("注册表比较完成：发现 %1 项差异。")
                                             .arg(result.progress.differencesFound));
    exportButton_->setEnabled(true);
    nextButton_->setEnabled(!result_.differences.isEmpty());
    previousButton_->setEnabled(!result_.differences.isEmpty());
}

void RegistryCompareDialog::comparisonCanceled()
{
    statusLabel_->setText(text("注册表比较已取消。"));
}

void RegistryCompareDialog::comparisonFailed(const QString& error)
{
    statusLabel_->setText(text("注册表比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void RegistryCompareDialog::populateTable()
{
    model_->refresh(&result_.differences);
    pairedResults_->refreshNavigation();
}

void RegistryCompareDialog::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    temporaryEdit_->setEnabled(!running);
    memorySpin_->setEnabled(!running);
    temporaryButton_->setEnabled(!running);
    advancedButton_->setEnabled(!running);
    swapButton_->setEnabled(!running);
    reloadButton_->setEnabled(!running && !leftEdit_->text().trimmed().isEmpty()
                              && !rightEdit_->text().trimmed().isEmpty());
    nextButton_->setEnabled(!running && !result_.differences.isEmpty());
    previousButton_->setEnabled(!running && !result_.differences.isEmpty());
    startButton_->setEnabled(!running);
    cancelButton_->setEnabled(running);
    exportButton_->setEnabled(!running && result_.ok);
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && result_.ok);
    advancedAction_->setEnabled(!running);
    emit busyChanged();
}
