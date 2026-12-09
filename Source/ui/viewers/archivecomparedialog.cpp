#include "archivecomparedialog.h"

#include "asynctaskhost.h"
#include "formatregistry.h"
#include "printbus.h"
#include "archivereport.h"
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
#include <QComboBox>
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
#include <QTableView>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString sizeText(bool available, quint64 size)
{
    return available ? QString::number(size) : text("-");
}

QString crcText(bool available, quint32 crc32)
{
    return available
        ? text("0x") + QString::number(crc32, 16).rightJustified(8, QLatin1Char('0')).toUpper()
        : text("-");
}

} // namespace

class ArchiveResultModel : public QAbstractTableModel {
public:
    ArchiveResultModel(const QVector<archivecompare::ArchiveDifference>* differences,
                       QObject* parent)
        : QAbstractTableModel(parent),
          differences_(differences),
          filter_(0),
          sortColumn_(0),
          sortOrder_(Qt::AscendingOrder)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : rows_.size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 8;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()
            || index.column() < 0 || index.column() >= 8) {
            return QVariant();
        }
        const archivecompare::ArchiveDifference& difference =
            differences_->at(rows_.at(index.row()));
        if (role == Qt::BackgroundRole) {
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            const bool missingLeft = !difference.hasLeft
                && (index.column() == 2 || index.column() == 4 || index.column() == 6);
            const bool missingRight = !difference.hasRight
                && (index.column() == 3 || index.column() == 5 || index.column() == 7);
            if (missingLeft || missingRight) {
                return QBrush(dark ? QColor(45, 52, 64) : QColor(226, 232, 240), Qt::BDiagPattern);
            }
            if (difference.status == archivecompare::Equal) {
                return dark ? QColor(24, 48, 36) : QColor(225, 245, 230);
            }
            return dark ? QColor(62, 30, 36) : QColor(255, 225, 228);
        }
        if (role == Qt::UserRole) {
            return rows_.at(index.row());
        }
        if (role == Qt::UserRole + 1) {
            return difference.status != archivecompare::Equal;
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
            "状态", "内部路径", "大小", "大小",
            "CRC32", "CRC32", "方法", "方法"
        };
        return section >= 0 && section < 8 ? text(headers[section]) : QVariant();
    }

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override
    {
        if (column < 0 || column >= 8) {
            return;
        }
        beginResetModel();
        sortColumn_ = column;
        sortOrder_ = order;
        sortRows();
        endResetModel();
    }

    void setFilter(int filter)
    {
        beginResetModel();
        filter_ = filter;
        rebuildRows();
        endResetModel();
    }

    void setSearchText(const QString& searchText)
    {
        const QString trimmed = searchText.trimmed();
        if (searchText_ == trimmed) {
            return;
        }
        beginResetModel();
        searchText_ = trimmed;
        rebuildRows();
        endResetModel();
    }

    void clearAndReset(QVector<archivecompare::ArchiveDifference>* target)
    {
        beginResetModel();
        if (target) target->clear();
        rebuildRows();
        endResetModel();
    }

    void refresh()
    {
        beginResetModel();
        rebuildRows();
        endResetModel();
    }

private:
    QVariant value(const archivecompare::ArchiveDifference& difference,
                   int column) const
    {
        const archivecompare::ArchiveEntry& display = difference.hasLeft
            ? difference.left
            : difference.right;
        switch (column) {
        case 0:
            return archivecompare::statusName(difference.status);
        case 1: {
            const bool encrypted = (difference.hasLeft && archivecompare::isEntryEncrypted(difference.left))
                || (difference.hasRight && archivecompare::isEntryEncrypted(difference.right));
            return encrypted ? (display.path + text(" [已加密]")) : display.path;
        }
        case 2:
            return sizeText(difference.hasLeft, difference.left.uncompressedSize);
        case 3:
            return sizeText(difference.hasRight, difference.right.uncompressedSize);
        case 4:
            return crcText(difference.hasLeft, difference.left.crc32);
        case 5:
            return crcText(difference.hasRight, difference.right.crc32);
        case 6:
            return difference.hasLeft
                ? QString::number(difference.left.compressionMethod) : text("-");
        case 7:
            return difference.hasRight
                ? QString::number(difference.right.compressionMethod) : text("-");
        default:
            return QVariant();
        }
    }

    bool matchesFilter(const archivecompare::ArchiveDifference& difference) const
    {
        bool statusMatch = true;
        switch (filter_) {
        case 1:
            statusMatch = difference.status != archivecompare::Equal;
            break;
        case 2:
            statusMatch = difference.status == archivecompare::Equal;
            break;
        case 3:
            statusMatch = difference.status == archivecompare::LeftOnly;
            break;
        case 4:
            statusMatch = difference.status == archivecompare::RightOnly;
            break;
        default:
            statusMatch = true;
            break;
        }
        if (!statusMatch) {
            return false;
        }
        if (!searchText_.isEmpty()) {
            const archivecompare::ArchiveEntry& display = difference.hasLeft
                ? difference.left : difference.right;
            if (!display.path.contains(searchText_, Qt::CaseInsensitive)) {
                return false;
            }
        }
        return true;
    }

    void rebuildRows()
    {
        rows_.clear();
        rows_.reserve(differences_->size());
        for (int i = 0; i < differences_->size(); ++i) {
            if (matchesFilter(differences_->at(i))) {
                rows_.append(i);
            }
        }
        sortRows();
    }

    void sortRows()
    {
        const int column = sortColumn_;
        const Qt::SortOrder order = sortOrder_;
        const QVector<archivecompare::ArchiveDifference>* differences = differences_;
        std::stable_sort(rows_.begin(), rows_.end(),
                         [this, differences, column, order](int left, int right) {
            const archivecompare::ArchiveDifference& leftDifference =
                differences->at(left);
            const archivecompare::ArchiveDifference& rightDifference =
                differences->at(right);
            int comparison = 0;
            const auto compareUnsigned = [](quint64 leftValue, quint64 rightValue) {
                return leftValue < rightValue ? -1 : leftValue > rightValue ? 1 : 0;
            };
            const auto compareAvailable = [&compareUnsigned](bool leftAvailable,
                                                              quint64 leftValue,
                                                              bool rightAvailable,
                                                              quint64 rightValue) {
                if (leftAvailable != rightAvailable) {
                    return leftAvailable ? 1 : -1;
                }
                return leftAvailable ? compareUnsigned(leftValue, rightValue) : 0;
            };
            switch (column) {
            case 2:
                comparison = compareAvailable(leftDifference.hasLeft,
                    leftDifference.left.uncompressedSize,
                    rightDifference.hasLeft, rightDifference.left.uncompressedSize);
                break;
            case 3:
                comparison = compareAvailable(leftDifference.hasRight,
                    leftDifference.right.uncompressedSize,
                    rightDifference.hasRight, rightDifference.right.uncompressedSize);
                break;
            case 4:
                comparison = compareAvailable(leftDifference.hasLeft,
                    leftDifference.left.crc32,
                    rightDifference.hasLeft, rightDifference.left.crc32);
                break;
            case 5:
                comparison = compareAvailable(leftDifference.hasRight,
                    leftDifference.right.crc32,
                    rightDifference.hasRight, rightDifference.right.crc32);
                break;
            case 6:
                comparison = compareAvailable(leftDifference.hasLeft,
                    leftDifference.left.compressionMethod,
                    rightDifference.hasLeft, rightDifference.left.compressionMethod);
                break;
            case 7:
                comparison = compareAvailable(leftDifference.hasRight,
                    leftDifference.right.compressionMethod,
                    rightDifference.hasRight, rightDifference.right.compressionMethod);
                break;
            default:
                comparison = QString::localeAwareCompare(
                    value(leftDifference, column).toString(),
                    value(rightDifference, column).toString());
                break;
            }
            return order == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
        });
    }

    const QVector<archivecompare::ArchiveDifference>* differences_;
    QVector<int> rows_;
    int filter_;
    QString searchText_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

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
    for (QToolButton* pill : {allButton_, differencesButton_, sameButton_, treeViewButton_}) {
        pill->setProperty("filterPill", true);
    }
    treeView_->setObjectName(QStringLiteral("archiveTreeView"));
    treeView_->setHeaderLabels({text("路径 / 目录"), text("状态"), text("左侧大小"),
                                text("右侧大小"), text("左侧 CRC"), text("右侧 CRC")});
    treeView_->setAlternatingRowColors(true);
    treeView_->setUniformRowHeights(true);
    treeView_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    treeView_->setVisible(false);
    pairedResults_->setObjectName(QStringLiteral("archivePairedResults"));
    pairedResults_->setSideTitles(text("左侧 ZIP A"), text("右侧 ZIP B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("archiveResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("archiveRightResults"));
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    model_ = new ArchiveResultModel(&differences_, this);
    model_->setObjectName(QStringLiteral("archiveResultsModel"));
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 2, 4, 6},
                                      {1, 3, 5, 7});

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
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_, text("左侧 ZIP 路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_, text("右侧 ZIP 路径"));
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
        view->setColumnWidth(2, 92);
        view->setColumnWidth(3, 92);
        view->setColumnWidth(4, 100);
        view->setColumnWidth(5, 100);
        view->setColumnWidth(6, 136);
        view->setColumnWidth(7, 136);
    }
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(pairedResults_);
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
        text("ZIP / ZIP64 压缩包比较"), shellCommands, menus);
    layout->addWidget(shell, 1);

    workflowux::setShellAction(allButton_, workflowux::ShellAll);
    workflowux::setShellAction(differencesButton_, workflowux::ShellDifferences);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    connect(leftEdit_, &QLineEdit::textChanged, this, &ArchiveCompareDialog::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &ArchiveCompareDialog::notifyInputsChanged);
    connect(quickFilterEdit_, &QLineEdit::textChanged, this, &ArchiveCompareDialog::populateTable);
    connect(treeViewButton_, &QToolButton::toggled, this, [this](bool treeMode) {
        pairedResults_->setVisible(!treeMode);
        treeView_->setVisible(treeMode);
        if (treeMode) {
            rebuildTreeView();
        }
    });
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(timestampsCheck_, &QCheckBox::toggled, this, &ArchiveCompareDialog::notifyInputsChanged);
    connect(leftButton_, &QPushButton::clicked, this, &ArchiveCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &ArchiveCompareDialog::browseRight);
    connect(startButton_, &QPushButton::clicked, this, &ArchiveCompareDialog::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &ArchiveCompareDialog::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &ArchiveCompareDialog::exportReport);
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ArchiveCompareDialog::applyFilter);
    connect(allButton_, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(0); allButton_->setChecked(true); differencesButton_->setChecked(false); sameButton_->setChecked(false); });
    connect(differencesButton_, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(1); allButton_->setChecked(false); differencesButton_->setChecked(true); sameButton_->setChecked(false); });
    connect(sameButton_, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(2); allButton_->setChecked(false); differencesButton_->setChecked(false); sameButton_->setChecked(true); });
    connect(swapButton_, &QToolButton::clicked, this, &ArchiveCompareDialog::swapSides);
    connect(pairedResults_, &PairedResultView::rowActivated,
            this, &ArchiveCompareDialog::openSelectedEntry);
    connect(advancedButton_, &QToolButton::toggled, this,
            [this, sessionAdvancedRow](bool checked) {
        sessionAdvancedRow->setVisible(checked);
        timestampsCheck_->setVisible(checked);
        advancedButton_->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    });
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView()});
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
        setDropStatus(text("请拖入一个或两个本地 ZIP 文件。"));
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
        this, text("选择左侧 ZIP"), QString(), formatregistry::fileDialogFilter(QStringLiteral("archive")));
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
        this, text("选择右侧 ZIP"), QString(), formatregistry::fileDialogFilter(QStringLiteral("archive")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ArchiveCompareDialog::exportReport()
{
    const QString path = QFileDialog::getSaveFileName(
        this, text("导出 ZIP 比较报告"), QString(), text("JSON 报告 (*.json)"));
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
    statusLabel_->setText(text("ZIP JSON 报告已保存：") + path);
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
        QMessageBox::warning(this, text("缺少压缩包"), text("请选择左右两个 ZIP 文件。"));
        return;
    }
    archivecompare::ArchiveCompareOptions options;
    options.compareTimestamps = timestampsCheck_->isChecked();
    comparisonComplete_ = false;
    model_->clearAndReset(&differences_);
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

void ArchiveCompareDialog::rebuildTreeView()
{
    treeView_->clear();
    const QString needle = quickFilterEdit_->text().trimmed();
    const int filter = filterCombo_->currentIndex();
    QHash<QString, QTreeWidgetItem*> folderNodes;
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
                dirNode->setExpanded(true);
                folderNodes.insert(accPath, dirNode);
            }
            parentItem = dirNode;
        }
        const QString leafName = parts.isEmpty() ? normPath : parts.last();
        const bool encrypted = (diff.hasLeft && archivecompare::isEntryEncrypted(diff.left))
            || (diff.hasRight && archivecompare::isEntryEncrypted(diff.right));
        QTreeWidgetItem* leaf = parentItem ? new QTreeWidgetItem(parentItem)
                                           : new QTreeWidgetItem(treeView_);
        leaf->setText(0, encrypted ? (leafName + text(" [已加密]")) : leafName);
        leaf->setText(1, archivecompare::statusName(diff.status));
        leaf->setText(2, sizeText(diff.hasLeft, diff.left.uncompressedSize));
        leaf->setText(3, sizeText(diff.hasRight, diff.right.uncompressedSize));
        leaf->setText(4, crcText(diff.hasLeft, diff.left.crc32));
        leaf->setText(5, crcText(diff.hasRight, diff.right.crc32));
    }
}

bool ArchiveCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的归档比较结果。");
        return false;
    }
    QVector<QStringList> rows;
    rows.reserve(differences_.size());
    for (const auto& d : differences_) {
        const QString p = d.hasLeft ? d.left.path : d.right.path;
        rows.append(QStringList{archivecompare::statusName(d.status), p,
                     d.hasLeft ? QString::number(d.left.uncompressedSize) : QStringLiteral("-"),
                     d.hasRight ? QString::number(d.right.uncompressedSize) : QStringLiteral("-"),
                     d.hasLeft && d.hasRight
                         ? QStringLiteral("CRC32: %1 / %2").arg(d.left.crc32, 8, 16, QLatin1Char('0'))
                                                           .arg(d.right.crc32, 8, 16, QLatin1Char('0'))
                         : QString()});
    }
    printbus::PrintJob job;
    job.title = text("归档比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧归档"), leftEdit_->text()}, {text("右侧归档"), rightEdit_->text()},
         {text("条目数"), QString::number(differences_.size())}},
        {text("状态"), text("条目路径"), text("左侧大小"), text("右侧大小"), text("说明")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Archive_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void ArchiveCompareDialog::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("请先完成归档比较。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& d : differences_) {
        const QString p = d.hasLeft ? d.left.path : d.right.path;
        rows.append(QStringList{archivecompare::statusName(d.status), p,
                     d.hasLeft ? QString::number(d.left.uncompressedSize) : QStringLiteral("-"),
                     d.hasRight ? QString::number(d.right.uncompressedSize) : QStringLiteral("-"),
                     d.hasLeft && d.hasRight
                         ? QStringLiteral("CRC32: %1 / %2").arg(d.left.crc32, 8, 16, QLatin1Char('0'))
                                                           .arg(d.right.crc32, 8, 16, QLatin1Char('0'))
                         : QString()});
    }
    printbus::PrintJob job;
    job.title = text("归档比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧归档"), leftEdit_->text()}, {text("右侧归档"), rightEdit_->text()}},
        {text("状态"), text("条目路径"), text("左侧大小"), text("右侧大小"), text("说明")},
        rows);
    printbus::preview(this, job);
}

void ArchiveCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("请先完成归档比较。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& d : differences_) {
        const QString p = d.hasLeft ? d.left.path : d.right.path;
        rows.append(QStringList{archivecompare::statusName(d.status), p,
                     d.hasLeft ? QString::number(d.left.uncompressedSize) : QStringLiteral("-"),
                     d.hasRight ? QString::number(d.right.uncompressedSize) : QStringLiteral("-"),
                     d.hasLeft && d.hasRight
                         ? QStringLiteral("CRC32: %1 / %2").arg(d.left.crc32, 8, 16, QLatin1Char('0'))
                                                           .arg(d.right.crc32, 8, 16, QLatin1Char('0'))
                         : QString()});
    }
    printbus::PrintJob job;
    job.title = text("归档比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧归档"), leftEdit_->text()}, {text("右侧归档"), rightEdit_->text()}},
        {text("状态"), text("条目路径"), text("左侧大小"), text("右侧大小"), text("说明")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Archive_Report.pdf");
    printbus::promptExportPdf(this, job);
}
