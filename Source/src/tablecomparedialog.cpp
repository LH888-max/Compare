#include "tablecomparedialog.h"

#include "apptheme.h"
#include "formatregistry.h"
#include "htmltableparser.h"
#include "tablecomparethread.h"
#include "tablereport.h"
#include "xlsx_table_adapter.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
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

QString rowText(quint64 row)
{
    return row == 0 ? text("-") : QString::number(row);
}

QString columnLabel(int column, const QStringList& headers)
{
    return column >= 0 && column < headers.size() && !headers.at(column).isEmpty()
        ? text("%1 [%2]").arg(headers.at(column)).arg(column)
        : text("列 %1").arg(column);
}

QString columnsText(const QVector<int>& columns, const QStringList& headers)
{
    QStringList values;
    for (int column : columns) {
        values.append(columnLabel(column, headers));
    }
    return values.join(text(", "));
}

QString changedFieldsText(const tablecompare::TableDifference& difference,
                          bool left,
                          const QStringList& headers)
{
    QStringList values;
    const int fieldCount = left ? difference.fieldCountA : difference.fieldCountB;
    const QStringList& previews = left ? difference.fieldPreviewsA
                                       : difference.fieldPreviewsB;
    for (int column : difference.changedColumns) {
        const int position = difference.fieldPreviewColumns.indexOf(column);
        const QString field = column >= fieldCount ? text("<缺失>")
            : position >= 0 && position < previews.size() ? previews.at(position)
                                                          : QChar(0x2026);
        values.append(text("%1 = %2").arg(columnLabel(column, headers), field));
    }
    return values.join(text(" · "));
}

} // namespace

class TableResultModel : public QAbstractTableModel {
public:
    TableResultModel(QVector<tablecompare::TableDifference>* differences, QObject* parent)
        : QAbstractTableModel(parent), differences_(differences), sortColumn_(0),
          sortOrder_(Qt::AscendingOrder)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : rows_.size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 11;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!differences_ || !index.isValid() || index.row() < 0
            || index.row() >= rows_.size() || index.column() < 0
            || index.column() >= 11) {
            return QVariant();
        }
        const tablecompare::TableDifference& difference =
            differences_->at(rows_.at(index.row()));
        if (role == Qt::BackgroundRole) {
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            const bool missingLeft = difference.rowA == 0
                && (index.column() == 1 || index.column() == 3
                    || index.column() == 7 || index.column() == 9);
            const bool missingRight = difference.rowB == 0
                && (index.column() == 2 || index.column() == 4
                    || index.column() == 8 || index.column() == 10);
            if (missingLeft || missingRight) {
                return QBrush(dark ? QColor(45, 52, 64) : QColor(226, 232, 240), Qt::BDiagPattern);
            }
            if (difference.kind == tablecompare::Modified && index.column() == 7) {
                return dark ? QColor(68, 30, 36) : QColor(255, 205, 210);
            }
            if (difference.kind == tablecompare::Modified && index.column() == 8) {
                return dark ? QColor(24, 54, 38) : QColor(210, 240, 220);
            }
            return difference.kind == tablecompare::HeaderDifferent
                ? (dark ? QColor(62, 50, 22) : QColor(255, 242, 204))
                : (dark ? QColor(62, 30, 36) : QColor(255, 225, 228));
        }
        if (role == Qt::UserRole + 1) {
            return true;
        }
        if (role == Qt::FontRole && index.column() >= 6 && index.column() <= 8) {
            QFont font;
            font.setBold(true);
            return font;
        }
        if (role == Qt::ToolTipRole && index.column() >= 6) {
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
            "类型", "行", "行", "字节偏移", "字节偏移",
            "键", "变化列", "变化字段", "变化字段", "完整预览", "完整预览"
        };
        return section >= 0 && section < 11 ? text(headers[section]) : QVariant();
    }

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override
    {
        if (column < 0 || column >= 11) {
            return;
        }
        beginResetModel();
        sortColumn_ = column;
        sortOrder_ = order;
        sortRows();
        endResetModel();
    }

    void replaceDifferences(const QVector<tablecompare::TableDifference>& differences,
                            const QStringList& headers)
    {
        beginResetModel();
        if (differences_) {
            *differences_ = differences;
        }
        headers_ = headers;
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
    QVariant value(const tablecompare::TableDifference& difference, int column) const
    {
        switch (column) {
        case 0:
            return tablecompare::differenceKindName(difference.kind);
        case 1:
            return rowText(difference.rowA);
        case 2:
            return rowText(difference.rowB);
        case 3:
            return difference.rowA == 0 ? text("-") : QString::number(difference.offsetA);
        case 4:
            return difference.rowB == 0 ? text("-") : QString::number(difference.offsetB);
        case 5:
            return difference.key;
        case 6:
            return columnsText(difference.changedColumns, headers_);
        case 7:
            return changedFieldsText(difference, true, headers_);
        case 8:
            return changedFieldsText(difference, false, headers_);
        case 9:
            return difference.previewA;
        case 10:
            return difference.previewB;
        default:
            return QVariant();
        }
    }

    void sortRows()
    {
        if (!differences_) {
            return;
        }
        const int column = sortColumn_;
        const Qt::SortOrder order = sortOrder_;
        const QVector<tablecompare::TableDifference>* differences = differences_;
        std::stable_sort(rows_.begin(), rows_.end(),
                         [this, differences, column, order](int left, int right) {
            const tablecompare::TableDifference& leftDifference = differences->at(left);
            const tablecompare::TableDifference& rightDifference = differences->at(right);
            int comparison = 0;
            const auto compareUnsigned = [](quint64 leftValue, quint64 rightValue) {
                return leftValue < rightValue ? -1 : leftValue > rightValue ? 1 : 0;
            };
            switch (column) {
            case 1:
                comparison = compareUnsigned(leftDifference.rowA, rightDifference.rowA);
                break;
            case 2:
                comparison = compareUnsigned(leftDifference.rowB, rightDifference.rowB);
                break;
            case 3:
                comparison = compareUnsigned(leftDifference.offsetA,
                                             rightDifference.offsetA);
                break;
            case 4:
                comparison = compareUnsigned(leftDifference.offsetB,
                                             rightDifference.offsetB);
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

    QVector<tablecompare::TableDifference>* differences_;
    QStringList headers_;
    QVector<int> rows_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

TableCompareDialog::TableCompareDialog(const QString& leftPath,
                                       const QString& rightPath,
                                       QWidget* parent,
                                       const workflowux::AppMenus& menus)
    : QDialog(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      xlsxSheetCombo_(new QComboBox(this)),
      delimiterCombo_(new QComboBox(this)),
      headerCheck_(new QCheckBox(text("首行为表头"), this)),
      alignColumnsCheck_(new QCheckBox(text("按表头名称对齐列"), this)),
      keyColumnSpin_(new QSpinBox(this)),
      additionalKeyColumnsEdit_(new QLineEdit(this)),
      whitespaceCheck_(new QCheckBox(text("忽略空白差异"), this)),
      caseCheck_(new QCheckBox(text("忽略大小写"), this)),
      ignoredColumnsEdit_(new QLineEdit(this)),
      numericToleranceSpin_(new QDoubleSpinBox(this)),
      dateTimeToleranceSpin_(new QSpinBox(this)),
      sortCheck_(new QCheckBox(text("按关键列外部排序"), this)),
      sortMemorySpin_(new QSpinBox(this)),
      sortTemporaryEdit_(new QLineEdit(this)),
      sortTemporaryButton_(new QPushButton(text("浏览..."), this)),
      lookaheadSpin_(new QSpinBox(this)),
      recordSizeSpin_(new QSpinBox(this)),
      maxDifferencesSpin_(new QSpinBox(this)),
      stopAtMaxCheck_(new QCheckBox(text("达到保留上限后提前停止"), this)),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      exportButton_(new QPushButton(text("导出 CSV"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      advancedButton_(new QToolButton(this)),
      formatButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      reloadButton_(new QToolButton(this)),
      startAction_(new QAction(text("重新比较"), this)),
      cancelAction_(new QAction(text("取消"), this)),
      leftBrowseAction_(new QAction(text("选择左侧表格..."), this)),
      rightBrowseAction_(new QAction(text("选择右侧表格..."), this)),
      exportAction_(new QAction(text("导出 CSV..."), this)),
      advancedAction_(new QAction(text("高级规则"), this)),
      advancedWidget_(new QWidget(this)),
      pairedResults_(new PairedResultView(this)),
      table_(0),
      model_(new TableResultModel(&lastResult_.differences, this)),
      thread_(0),
      restoring_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择左右两个表格文件。"), this, false);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    connect(startAction_, &QAction::triggered, this, &TableCompareDialog::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &TableCompareDialog::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &TableCompareDialog::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &TableCompareDialog::browseRight);
    connect(exportAction_, &QAction::triggered, this, &TableCompareDialog::exportReport);
    connect(advancedAction_, &QAction::triggered, advancedButton_, &QToolButton::click);
    qRegisterMetaType<tablecompare::TableCompareResult>(
        "tablecompare::TableCompareResult");
    qRegisterMetaType<tablecompare::TableProgress>(
        "tablecompare::TableProgress");
    setWindowTitle(text("CSV / TSV / HTML / XLSX 表格比较"));
    resize(1280, 760);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setObjectName(QStringLiteral("tableLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("tableRightPath"));
    leftButton_->setObjectName(QStringLiteral("tableLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("tableRightBrowse"));
    xlsxSheetCombo_->setObjectName(QStringLiteral("tableXlsxSheet"));
    xlsxSheetCombo_->setToolTip(text("XLSX 工作表；留空时选择两侧第一个同名工作表。"));
    xlsxSheetCombo_->setMinimumContentsLength(12);
    delimiterCombo_->setObjectName(QStringLiteral("tableDelimiter"));
    headerCheck_->setObjectName(QStringLiteral("tableHasHeader"));
    alignColumnsCheck_->setObjectName(QStringLiteral("tableAlignColumns"));
    keyColumnSpin_->setObjectName(QStringLiteral("tableKeyColumn"));
    additionalKeyColumnsEdit_->setObjectName(QStringLiteral("tableAdditionalKeyColumns"));
    whitespaceCheck_->setObjectName(QStringLiteral("tableIgnoreWhitespace"));
    caseCheck_->setObjectName(QStringLiteral("tableIgnoreCase"));
    ignoredColumnsEdit_->setObjectName(QStringLiteral("tableIgnoredColumns"));
    numericToleranceSpin_->setObjectName(QStringLiteral("tableNumericTolerance"));
    dateTimeToleranceSpin_->setObjectName(QStringLiteral("tableDateTimeTolerance"));
    sortCheck_->setObjectName(QStringLiteral("tableExternalSort"));
    sortMemorySpin_->setObjectName(QStringLiteral("tableSortMemoryMb"));
    sortTemporaryEdit_->setObjectName(QStringLiteral("tableSortTemporaryDirectory"));
    sortTemporaryButton_->setObjectName(QStringLiteral("tableSortTemporaryBrowse"));
    lookaheadSpin_->setObjectName(QStringLiteral("tableLookahead"));
    recordSizeSpin_->setObjectName(QStringLiteral("tableRecordSizeMb"));
    maxDifferencesSpin_->setObjectName(QStringLiteral("tableMaxDifferences"));
    stopAtMaxCheck_->setObjectName(QStringLiteral("tableStopAtMaxDifferences"));
    startButton_->setObjectName(QStringLiteral("tableStartButton"));
    cancelButton_->setObjectName(QStringLiteral("tableCancelButton"));
    exportButton_->setObjectName(QStringLiteral("tableExportButton"));
    progressBar_->setObjectName(QStringLiteral("tableProgress"));
    statusLabel_->setObjectName(QStringLiteral("tableStatus"));
    advancedButton_->setObjectName(QStringLiteral("tableAdvancedToggle"));
    advancedButton_->setText(text("比较规则"));
    advancedButton_->setProperty("sectionToggle", true);
    advancedButton_->setCheckable(true);
    advancedButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advancedButton_->setArrowType(Qt::RightArrow);
    advancedWidget_->setObjectName(QStringLiteral("tableAdvancedOptions"));
    pairedResults_->setObjectName(QStringLiteral("tablePairedResults"));
    pairedResults_->setSideTitles(text("左侧表格 A"), text("右侧表格 B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("tableResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("tableRightResults"));
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    model_->setObjectName(QStringLiteral("tableResultsModel"));
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 3, 5, 6, 7, 9},
                                      {2, 4, 6, 8, 10});

    delimiterCombo_->addItem(text("逗号 (, )"), static_cast<int>(','));
    delimiterCombo_->addItem(text("制表符 (Tab)"), static_cast<int>('\t'));
    delimiterCombo_->addItem(text("分号 (; )"), static_cast<int>(';'));
    delimiterCombo_->addItem(text("竖线 (|)"), static_cast<int>('|'));
    headerCheck_->setChecked(true);
    keyColumnSpin_->setRange(-1, 4095);
    keyColumnSpin_->setSpecialValueText(text("按行顺序"));
    keyColumnSpin_->setValue(-1);
    keyColumnSpin_->setToolTip(text("从 0 开始的关键列编号；按行顺序表示不按关键列重同步。"));
    additionalKeyColumnsEdit_->setPlaceholderText(text("例如 1,2"));
    additionalKeyColumnsEdit_->setMaximumWidth(100);
    ignoredColumnsEdit_->setPlaceholderText(text("例如 2,4,7"));
    ignoredColumnsEdit_->setMaximumWidth(120);
    numericToleranceSpin_->setRange(0.0, 1.0e12);
    numericToleranceSpin_->setDecimals(6);
    numericToleranceSpin_->setValue(0.0);
    dateTimeToleranceSpin_->setRange(0, 315360000);
    dateTimeToleranceSpin_->setValue(0);
    sortMemorySpin_->setRange(1, 512);
    sortMemorySpin_->setValue(64);
    sortTemporaryEdit_->setPlaceholderText(text("留空时使用系统临时目录"));
    sortTemporaryEdit_->setToolTip(text("请选择有足够可用空间的本地临时目录。"));
    lookaheadSpin_->setRange(1, 1024);
    lookaheadSpin_->setValue(16);
    recordSizeSpin_->setRange(1, 64);
    recordSizeSpin_->setValue(1);
    maxDifferencesSpin_->setRange(1, 1000000);
    maxDifferencesSpin_->setValue(10000);
    stopAtMaxCheck_->setChecked(false);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(text("左侧表格 A"), this);
    QLabel* rightPathLabel = new QLabel(text("右侧表格 B"), this);
    leftPathLabel->setObjectName(QStringLiteral("tableLeftPathSideBadge"));
    rightPathLabel->setObjectName(QStringLiteral("tableRightPathSideBadge"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   text("左侧表格路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   text("右侧表格路径"));
    paths->addWidget(leftPathLabel, 0, 0);
    paths->addWidget(leftEdit_, 0, 1);
    paths->addWidget(leftButton_, 0, 2);
    paths->addWidget(rightPathLabel, 0, 3);
    paths->addWidget(rightEdit_, 0, 4);
    paths->addWidget(rightButton_, 0, 5);
    QLabel* xlsxSheetLabel = new QLabel(text("XLSX 工作表"), this);
    xlsxSheetLabel->setObjectName(QStringLiteral("tableXlsxSheetLabel"));
    paths->addWidget(xlsxSheetLabel, 1, 0);
    paths->addWidget(xlsxSheetCombo_, 1, 1, 1, 5);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    QWidget* pathsWidget = new QWidget(this);
    pathsWidget->setLayout(paths);

    QHBoxLayout* structureOptions = new QHBoxLayout;
    structureOptions->addWidget(new QLabel(text("分隔符"), this));
    structureOptions->addWidget(delimiterCombo_);
    structureOptions->addWidget(headerCheck_);
    structureOptions->addWidget(alignColumnsCheck_);
    structureOptions->addWidget(new QLabel(text("关键列"), this));
    structureOptions->addWidget(keyColumnSpin_);
    structureOptions->addWidget(new QLabel(text("附加关键列"), this));
    structureOptions->addWidget(additionalKeyColumnsEdit_);
    structureOptions->addWidget(new QLabel(text("忽略列"), this));
    structureOptions->addWidget(ignoredColumnsEdit_);
    structureOptions->addWidget(new QLabel(text("重同步窗口"), this));
    structureOptions->addWidget(lookaheadSpin_);

    QHBoxLayout* comparisonOptions = new QHBoxLayout;
    comparisonOptions->addWidget(whitespaceCheck_);
    comparisonOptions->addWidget(caseCheck_);
    comparisonOptions->addWidget(new QLabel(text("数字容差"), this));
    comparisonOptions->addWidget(numericToleranceSpin_);
    comparisonOptions->addWidget(new QLabel(text("日期时间容差（秒）"), this));
    comparisonOptions->addWidget(dateTimeToleranceSpin_);
    comparisonOptions->addWidget(new QLabel(text("记录上限 MiB"), this));
    comparisonOptions->addWidget(recordSizeSpin_);
    comparisonOptions->addWidget(new QLabel(text("最多保留差异"), this));
    comparisonOptions->addWidget(maxDifferencesSpin_);
    comparisonOptions->addWidget(stopAtMaxCheck_);

    QHBoxLayout* sortOptions = new QHBoxLayout;
    sortOptions->addWidget(sortCheck_);
    sortOptions->addWidget(new QLabel(text("排序内存 MiB"), this));
    sortOptions->addWidget(sortMemorySpin_);
    sortOptions->addWidget(new QLabel(text("临时目录"), this));
    sortOptions->addWidget(sortTemporaryEdit_, 1);
    sortOptions->addWidget(sortTemporaryButton_);
    QLabel* sortWarning = new QLabel(
        text("外部排序用于记录顺序不同的表格；临时磁盘占用可能达到或超过两侧文件总大小。"), this);
    sortWarning->setWordWrap(true);
    sortWarning->setStyleSheet(QStringLiteral("color: #9a6700;"));

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("tableCommandBar"), this);
    QToolButton* allButton = new QToolButton(this);
    QToolButton* differencesButton = new QToolButton(this);
    QToolButton* sameButton = new QToolButton(this);
    QToolButton* minorButton = new QToolButton(this);
    QToolButton* copyButton = new QToolButton(this);
    QToolButton* previousButton = new QToolButton(this);
    QToolButton* nextButton = new QToolButton(this);
    const QList<QPair<QToolButton*, QPair<QString, QString>>> tableCommands = {
        {allButton, {QStringLiteral("tableAllButton"), text("全部")}},
        {differencesButton, {QStringLiteral("tableDifferencesButton"), text("仅差异")}},
        {sameButton, {QStringLiteral("tableSameButton"), text("相同")}},
        {minorButton, {QStringLiteral("tableMinorButton"), text("次要")}},
        {formatButton_, {QStringLiteral("tableFormatButton"), text("格式")}},
        {copyButton, {QStringLiteral("tableCopyButton"), text("复制")}},
        {previousButton, {QStringLiteral("tablePreviousButton"), text("上一处")}},
        {nextButton, {QStringLiteral("tableNextButton"), text("下一处")}},
        {swapButton_, {QStringLiteral("tableSwapButton"), text("左右互换")}},
        {reloadButton_, {QStringLiteral("tableReloadButton"), text("重载")}}
    };
    for (const auto& command : tableCommands) {
        command.first->setObjectName(command.second.first);
        command.first->setText(command.second.second);
        command.first->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    allButton->setCheckable(true);
    allButton->setChecked(true);
    for (QToolButton* unavailable : {differencesButton, sameButton, minorButton, copyButton}) {
        unavailable->setEnabled(false);
        unavailable->setToolTip(text("当前版本未伪造此表格工作流"));
    }
    controls->addButton(allButton, ResponsiveCommandBar::Essential);
    controls->addButton(differencesButton, ResponsiveCommandBar::Secondary, text("差异"));
    controls->addButton(sameButton, ResponsiveCommandBar::Secondary);
    controls->addButton(minorButton, ResponsiveCommandBar::Secondary);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Essential, text("规则"));
    controls->addButton(formatButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(copyButton, ResponsiveCommandBar::Secondary);
    controls->addButton(nextButton, ResponsiveCommandBar::Essential);
    controls->addButton(previousButton, ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(reloadButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Essential, text("取消"));
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    workflowux::setShellAction(allButton, workflowux::ShellAll);
    workflowux::setShellAction(differencesButton, workflowux::ShellDifferences);
    workflowux::setShellAction(sameButton, workflowux::ShellSame);
    workflowux::setShellAction(previousButton, workflowux::ShellPreviousDifference);
    workflowux::setShellAction(nextButton, workflowux::ShellNextDifference);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(reloadButton_, workflowux::ShellReload);

    QVBoxLayout* advancedLayout = new QVBoxLayout(advancedWidget_);
    advancedLayout->setContentsMargins(0, 0, 0, 0);
    advancedLayout->addLayout(structureOptions);
    advancedLayout->addLayout(comparisonOptions);
    advancedLayout->addLayout(sortOptions);
    advancedLayout->addWidget(sortWarning);
    advancedWidget_->setVisible(false);
    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QVBoxLayout* sessionAdvancedLayout = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(0);
    sessionAdvancedLayout->addWidget(advancedWidget_);
    sessionAdvancedRow->setVisible(false);

    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, 64);
        view->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Interactive);
        view->horizontalHeader()->setSectionResizeMode(8, QHeaderView::Interactive);
        view->setColumnWidth(7, 120);
        view->setColumnWidth(8, 120);
        view->horizontalHeader()->setSectionResizeMode(9, QHeaderView::Fixed);
        view->horizontalHeader()->setSectionResizeMode(10, QHeaderView::Fixed);
        view->setColumnWidth(9, 72);
        view->setColumnWidth(10, 72);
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
    shellCommands.tools = {{QString(), nullptr, advancedAction_}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        text("CSV / TSV / HTML / XLSX 表格比较"), shellCommands, menus);
    layout->addWidget(shell, 1);

    connect(leftButton_, &QPushButton::clicked, this, &TableCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &TableCompareDialog::browseRight);
    connect(xlsxSheetCombo_, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, [this]() {
        if (!busy() && !restoring_ && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    });
    connect(sortTemporaryButton_, &QPushButton::clicked,
            this, &TableCompareDialog::browseTempDir);
    connect(startButton_, &QPushButton::clicked, this, &TableCompareDialog::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &TableCompareDialog::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &TableCompareDialog::exportReport);
    connect(headerCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        alignColumnsCheck_->setEnabled(checked && !thread_);
        if (!checked) {
            alignColumnsCheck_->setChecked(false);
        }
        notifyInputsChanged();
    });
    connect(keyColumnSpin_, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, [this]() { updateSortControls(); notifyInputsChanged(); });
    connect(additionalKeyColumnsEdit_, &QLineEdit::textChanged,
            this, [this]() { updateSortControls(); notifyInputsChanged(); });
    connect(sortCheck_, &QCheckBox::toggled,
            this, [this]() { updateSortControls(); notifyInputsChanged(); });
    for (QLineEdit* edit : {leftEdit_, rightEdit_, ignoredColumnsEdit_, sortTemporaryEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, &TableCompareDialog::notifyInputsChanged);
    }
    for (QCheckBox* check : {alignColumnsCheck_, whitespaceCheck_, caseCheck_, stopAtMaxCheck_}) {
        connect(check, &QCheckBox::toggled, this, &TableCompareDialog::notifyInputsChanged);
    }
    connect(delimiterCombo_, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &TableCompareDialog::notifyInputsChanged);
    for (QSpinBox* spin : {dateTimeToleranceSpin_, sortMemorySpin_, lookaheadSpin_,
                           recordSizeSpin_, maxDifferencesSpin_}) {
        connect(spin, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
                this, &TableCompareDialog::notifyInputsChanged);
    }
    connect(numericToleranceSpin_, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
            this, &TableCompareDialog::notifyInputsChanged);
    connect(advancedButton_, &QToolButton::toggled, this,
            [this, sessionAdvancedRow](bool checked) {
        sessionAdvancedRow->setVisible(checked);
        advancedWidget_->setVisible(checked);
        advancedButton_->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    });
    connect(formatButton_, &QToolButton::clicked, this, [this]() {
        advancedButton_->setChecked(true);
        delimiterCombo_->setFocus();
    });
    connect(previousButton, &QToolButton::clicked,
            pairedResults_->findChild<QPushButton*>(QStringLiteral("pairedPreviousDifference")),
            &QPushButton::click);
    connect(nextButton, &QToolButton::clicked,
            pairedResults_->findChild<QPushButton*>(QStringLiteral("pairedNextDifference")),
            &QPushButton::click);
    connect(swapButton_, &QToolButton::clicked, this, [this]() {
        if (busy()) return;
        const QString left = leftEdit_->text();
        leftEdit_->setText(rightEdit_->text());
        rightEdit_->setText(left);
        refreshXlsxSheets();
    });
    connect(reloadButton_, &QToolButton::clicked, startButton_, &QPushButton::click);
    workflowux::configureExport(exportButton_, text("当前有界保留的表格差异及完整性状态"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                xlsxSheetCombo_, startButton_, cancelButton_, advancedButton_,
                                exportButton_, pairedResults_->leftView()});
    refreshXlsxSheets();
    setRunning(false);
}

TableCompareDialog::~TableCompareDialog()
{
    if (thread_) {
        thread_->disconnect(this);
        thread_->requestCancel();
        thread_->wait();
    }
}

void TableCompareDialog::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

bool TableCompareDialog::canRecompare() const
{
    return !busy();
}

void TableCompareDialog::recompare()
{
    if (canRecompare()) startCompare();
}

QString TableCompareDialog::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void TableCompareDialog::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

bool TableCompareDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("表格比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void TableCompareDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> TableCompareDialog::dropSide(const QPoint& globalPos) const
{
    const QWidget* hit = childAt(mapFromGlobal(globalPos));
    if (hit) {
        for (bool right : {false, true}) {
            const QWidget* view = right ? pairedResults_->rightView() : table_;
            const QWidget* edit = right ? rightEdit_ : leftEdit_;
            const QWidget* browse = right ? rightButton_ : leftButton_;
            for (const QWidget* widget : {view, edit, browse}) {
                if (widget == hit || widget->isAncestorOf(hit)) return right;
            }
        }
    }
    return std::nullopt;
}

void TableCompareDialog::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isFile();
        })) {
        setDropStatus(text("请拖入一个或两个本地表格文件。"));
        return;
    }
    const auto formatsMatch = [](const QString& left, const QString& right) {
        const bool lh = htmltable::isHtmlPath(left);
        const bool rh = htmltable::isHtmlPath(right);
        const bool lx = xlsxcompare::isXlsxPath(left);
        const bool rx = xlsxcompare::isXlsxPath(right);
        return lh == rh && lx == rx && !(lh && lx);
    };
    if (paths.size() == 2) {
        if (!formatsMatch(paths.first(), paths.last())) {
            setDropStatus(text("表格比较要求左右两侧使用相同的输入格式，不能混用 XLSX、HTML 和 CSV/TSV。"));
            return;
        }
        setInputPath(false, paths.first());
        setInputPath(true, paths.last());
    } else {
        const bool right = side.value_or(!inputPath(false).isEmpty() && inputPath(true).isEmpty());
        const QString previous = inputPath(right);
        if (!previous.isEmpty() && QDir::cleanPath(previous) != QDir::cleanPath(paths.first())
            && QMessageBox::question(
                   this, text("确认替换输入"),
                   text("当前%1表格已载入，是否替换为拖入的文件？").arg(right ? text("右侧") : text("左侧")),
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        if (busy()) return;
        setInputPath(right, paths.first());
    }
    refreshXlsxSheets();
    const QString left = inputPath(false);
    const QString right = inputPath(true);
    if (!left.isEmpty() && !right.isEmpty()) {
        if (!formatsMatch(left, right)) {
            setDropStatus(text("表格比较要求左右两侧使用相同的输入格式，不能混用 XLSX、HTML 和 CSV/TSV。"));
            return;
        }
        recompare();
    }
}

QJsonObject TableCompareDialog::sessionState() const
{
    return {{QStringLiteral("tableLeftPath"), leftEdit_->text()},
            {QStringLiteral("tableRightPath"), rightEdit_->text()},
            {QStringLiteral("tableDelimiter"), delimiterCombo_->currentIndex()},
            {QStringLiteral("tableHasHeader"), headerCheck_->isChecked()},
            {QStringLiteral("tableAlignColumns"), alignColumnsCheck_->isChecked()},
            {QStringLiteral("tableKeyColumn"), keyColumnSpin_->value()},
            {QStringLiteral("tableAdditionalKeyColumns"), additionalKeyColumnsEdit_->text()},
            {QStringLiteral("tableIgnoreWhitespace"), whitespaceCheck_->isChecked()},
            {QStringLiteral("tableIgnoreCase"), caseCheck_->isChecked()},
            {QStringLiteral("tableIgnoredColumns"), ignoredColumnsEdit_->text()},
            {QStringLiteral("tableNumericTolerance"), numericToleranceSpin_->value()},
            {QStringLiteral("tableDateTimeTolerance"), dateTimeToleranceSpin_->value()},
            {QStringLiteral("tableExternalSort"), sortCheck_->isChecked()},
            {QStringLiteral("tableSortMemoryMb"), sortMemorySpin_->value()},
            {QStringLiteral("tableSortTemporaryDirectory"), sortTemporaryEdit_->text()},
            {QStringLiteral("tableLookahead"), lookaheadSpin_->value()},
            {QStringLiteral("tableRecordSizeMb"), recordSizeSpin_->value()},
            {QStringLiteral("tableMaxDifferences"), maxDifferencesSpin_->value()},
            {QStringLiteral("tableStopAtMaxDifferences"), stopAtMaxCheck_->isChecked()}};
}

bool TableCompareDialog::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = text("表格任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("tableLeftPath")).toString());
    rightEdit_->setText(state.value(QStringLiteral("tableRightPath")).toString());
    delimiterCombo_->setCurrentIndex(state.value(QStringLiteral("tableDelimiter")).toInt());
    headerCheck_->setChecked(state.value(QStringLiteral("tableHasHeader")).toBool());
    alignColumnsCheck_->setChecked(state.value(QStringLiteral("tableAlignColumns")).toBool());
    keyColumnSpin_->setValue(state.value(QStringLiteral("tableKeyColumn")).toInt(-1));
    additionalKeyColumnsEdit_->setText(state.value(QStringLiteral("tableAdditionalKeyColumns")).toString());
    whitespaceCheck_->setChecked(state.value(QStringLiteral("tableIgnoreWhitespace")).toBool());
    caseCheck_->setChecked(state.value(QStringLiteral("tableIgnoreCase")).toBool());
    ignoredColumnsEdit_->setText(state.value(QStringLiteral("tableIgnoredColumns")).toString());
    numericToleranceSpin_->setValue(state.value(QStringLiteral("tableNumericTolerance")).toDouble());
    dateTimeToleranceSpin_->setValue(state.value(QStringLiteral("tableDateTimeTolerance")).toInt());
    sortCheck_->setChecked(state.value(QStringLiteral("tableExternalSort")).toBool());
    sortMemorySpin_->setValue(state.value(QStringLiteral("tableSortMemoryMb")).toInt(64));
    sortTemporaryEdit_->setText(state.value(QStringLiteral("tableSortTemporaryDirectory")).toString());
    lookaheadSpin_->setValue(state.value(QStringLiteral("tableLookahead")).toInt(16));
    recordSizeSpin_->setValue(state.value(QStringLiteral("tableRecordSizeMb")).toInt(1));
    maxDifferencesSpin_->setValue(state.value(QStringLiteral("tableMaxDifferences")).toInt(10000));
    stopAtMaxCheck_->setChecked(state.value(QStringLiteral("tableStopAtMaxDifferences")).toBool());
    updateSortControls();
    refreshXlsxSheets();
    restoring_ = false;
    return true;
}

void TableCompareDialog::browseLeft()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择左侧表格"), QString(), formatregistry::fileDialogFilter(QStringLiteral("table")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        refreshXlsxSheets();
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void TableCompareDialog::browseRight()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择右侧表格"), QString(), formatregistry::fileDialogFilter(QStringLiteral("table")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        refreshXlsxSheets();
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void TableCompareDialog::browseTempDir()
{
    const QString path = QFileDialog::getExistingDirectory(
        this, text("选择表格排序临时目录"), sortTemporaryEdit_->text().trimmed());
    if (!path.isEmpty()) {
        sortTemporaryEdit_->setText(path);
    }
}

void TableCompareDialog::updateSortControls()
{
    const bool hasKey = keyColumnSpin_->value() >= 0
        || !additionalKeyColumnsEdit_->text().trimmed().isEmpty();
    if (!hasKey && sortCheck_->isChecked()) {
        sortCheck_->setChecked(false);
    }
    const bool editable = thread_ == 0;
    sortCheck_->setEnabled(editable && hasKey);
    const bool sortEditable = editable && hasKey && sortCheck_->isChecked();
    sortMemorySpin_->setEnabled(sortEditable);
    sortTemporaryEdit_->setEnabled(sortEditable);
    sortTemporaryButton_->setEnabled(sortEditable);
}

void TableCompareDialog::refreshXlsxSheets()
{
    if (thread_) {
        return;
    }
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    const bool leftXlsx = xlsxcompare::isXlsxPath(leftPath);
    const bool rightXlsx = xlsxcompare::isXlsxPath(rightPath);
    const QString selected = xlsxSheetCombo_->currentText();
    xlsxSheetCombo_->blockSignals(true);
    xlsxSheetCombo_->clear();
    if (!leftXlsx || !rightXlsx) {
        xlsxSheetCombo_->addItem(text("仅适用于两侧 XLSX"));
        xlsxSheetCombo_->setEnabled(false);
    } else {
        QString leftError;
        QString rightError;
        const QStringList leftSheets = xlsxcompare::sheetNames(leftPath, &leftError);
        const QStringList rightSheets = xlsxcompare::sheetNames(rightPath, &rightError);
        for (const QString& sheet : leftSheets) {
            if (rightSheets.contains(sheet)) {
                xlsxSheetCombo_->addItem(sheet);
            }
        }
        if (xlsxSheetCombo_->count() == 0) {
            xlsxSheetCombo_->addItem(leftError.isEmpty() && rightError.isEmpty()
                                         ? text("没有同名工作表")
                                         : text("无法读取工作表"));
            xlsxSheetCombo_->setEnabled(false);
        } else {
            const int selectedIndex = xlsxSheetCombo_->findText(selected);
            xlsxSheetCombo_->setCurrentIndex(selectedIndex >= 0 ? selectedIndex : 0);
            xlsxSheetCombo_->setEnabled(true);
        }
    }
    xlsxSheetCombo_->blockSignals(false);
}

void TableCompareDialog::runCompare()
{
    startCompare();
}

void TableCompareDialog::startCompare()
{
    if (thread_) {
        return;
    }
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少表格"), text("请选择左右两个表格文件。"));
        return;
    }

    const bool leftHtml = htmltable::isHtmlPath(leftPath);
    const bool rightHtml = htmltable::isHtmlPath(rightPath);
    const bool leftXlsx = xlsxcompare::isXlsxPath(leftPath);
    const bool rightXlsx = xlsxcompare::isXlsxPath(rightPath);
    if (leftHtml != rightHtml || leftXlsx != rightXlsx || (leftHtml && leftXlsx)) {
        QMessageBox::warning(
            this, text("表格格式不一致"),
            text("表格比较要求左右两侧使用相同的输入格式，不能混用 XLSX、HTML 和 CSV/TSV。"));
        return;
    }

    tablecompare::TableCompareOptions options;
    options.keyColumn = keyColumnSpin_->value();
    QString optionsError;
    if (!parseKeyColumns(&options.keyColumns, &optionsError)) {
        QMessageBox::warning(this, text("表格规则无效"), optionsError);
        return;
    }
    QVector<int> allKeyColumns = options.keyColumns;
    if (options.keyColumn >= 0) {
        allKeyColumns.prepend(options.keyColumn);
    }
    if (!parseIgnoredColumns(allKeyColumns, &options.ignoredColumns, &optionsError)) {
        QMessageBox::warning(this, text("表格规则无效"), optionsError);
        return;
    }
    options.delimiter = leftHtml
        ? '\t' : static_cast<char>(delimiterCombo_->currentData().toInt());
    options.hasHeader = headerCheck_->isChecked();
    options.alignColumnsByHeader = alignColumnsCheck_->isChecked();
    options.ignoreWhitespace = whitespaceCheck_->isChecked();
    options.ignoreCase = caseCheck_->isChecked();
    options.numericTolerance = numericToleranceSpin_->value();
    options.dateTimeToleranceSeconds = dateTimeToleranceSpin_->value();
    if (leftXlsx) {
        if (!xlsxSheetCombo_->isEnabled() || xlsxSheetCombo_->currentText().isEmpty()
            || xlsxSheetCombo_->currentText() == text("没有同名工作表")
            || xlsxSheetCombo_->currentText() == text("无法读取工作表")) {
            QMessageBox::warning(this, text("XLSX 工作表无效"),
                                 text("请选择左右两侧都存在的 XLSX 工作表。"));
            return;
        }
        options.xlsxSheetName = xlsxSheetCombo_->currentText();
    }
    options.sortByKeyColumns = sortCheck_->isChecked();
    options.sortMemoryBytes = static_cast<qint64>(sortMemorySpin_->value()) * 1024ll * 1024ll;
    options.sortTemporaryDirectory = sortTemporaryEdit_->text().trimmed();
    options.lookaheadRecords = lookaheadSpin_->value();
    options.maxRecordBytes = static_cast<qint64>(recordSizeSpin_->value()) * 1024ll * 1024ll;
    options.maxDifferences = static_cast<quint64>(maxDifferencesSpin_->value());
    options.stopAfterMaxDifferences = stopAtMaxCheck_->isChecked();

    lastLeftPath_ = leftPath;
    lastRightPath_ = rightPath;
    lastOptions_ = options;
    lastResult_ = tablecompare::TableCompareResult();
    model_->replaceDifferences({}, {});
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(leftHtml
                              ? text("正在转换 HTML 单表并比较...")
                              : leftXlsx
                                  ? text("正在读取 XLSX 工作表并比较...")
                                  : options.sortByKeyColumns
                                      ? text("正在流式读取表格并建立外部排序段...")
                                      : text("正在流式读取并比较表格记录..."));
    workflowux::setRetryState(startButton_, text("重新比较"), false);

    thread_ = new TableCompareThread(leftPath, rightPath, options, this);
    TableCompareThread* runningThread = thread_;
    connect(runningThread, &TableCompareThread::progressUpdated, this,
            [this, runningThread](const tablecompare::TableProgress& progress) {
        if (thread_ == runningThread && !runningThread->cancelRequested()) {
            updateProgress(progress);
        }
    });
    connect(runningThread, &QThread::finished, this, [this, runningThread]() {
        runningThread->deleteLater();
        if (thread_ != runningThread) return;
        const auto& result = runningThread->result();
        if (result.canceled) {
            comparisonCanceled();
        } else if (!result.ok) {
            comparisonFailed(result.error);
        } else {
            comparisonCompleted(result);
        }
        thread_ = nullptr;
        setRunning(false);
    });
    setRunning(true);
    thread_->start();
}

void TableCompareDialog::cancelCompare()
{
    if (!thread_) {
        return;
    }
    thread_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消表格比较..."));
}

void TableCompareDialog::exportReport()
{
    if (!lastResult_.ok) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this, text("导出表格比较报告"), QString(), text("CSV 文件 (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!tablecompare::saveTableReportCsv(path,
                                          lastLeftPath_,
                                          lastRightPath_,
                                          lastOptions_,
                                          lastResult_,
                                          &error)) {
        QMessageBox::warning(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("表格比较报告已保存：") + path);
}

void TableCompareDialog::updateProgress(const tablecompare::TableProgress& progress)
{
    const quint64 total = progress.sizeA + progress.sizeB;
    const quint64 done = progress.bytesReadA + progress.bytesReadB;
    if (progress.phase == tablecompare::ReadingRecords) {
        progressBar_->setRange(0, 1000);
        progressBar_->setValue(total == 0 ? 1000 : static_cast<int>(done * 1000 / total));
        statusLabel_->setText(text("正在读取：A %1/%2，B %3/%4；差异 %5。")
                                  .arg(progress.bytesReadA).arg(progress.sizeA)
                                  .arg(progress.bytesReadB).arg(progress.sizeB)
                                  .arg(progress.differencesFound));
    } else {
        progressBar_->setRange(0, 0);
        statusLabel_->setText(progress.phase == tablecompare::SortingRuns
                                  ? text("源文件读取完成，正在归并外部排序段...")
                                  : text("外部排序完成，正在比较记录；差异 %1。")
                                        .arg(progress.differencesFound));
    }
}

void TableCompareDialog::comparisonCompleted(
    const tablecompare::TableCompareResult& result)
{
    tablecompare::TableCompareResult next = result;
    const auto differences = next.differences;
    next.differences.clear();
    lastResult_ = next;
    table_->setSortingEnabled(false);
    pairedResults_->rightView()->setSortingEnabled(false);
    model_->replaceDifferences(differences, lastResult_.headerA);
    table_->setSortingEnabled(true);
    pairedResults_->rightView()->setSortingEnabled(true);
    pairedResults_->refreshNavigation();
    pairedResults_->selectFirstDifference();
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(1000);
    if (result.equal) {
        statusLabel_->setText(text("表格比较完成：内容相同。"));
    } else if (result.maxDifferencesReached && lastOptions_.stopAfterMaxDifferences) {
        statusLabel_->setText(text("表格比较提前停止：已保留前 %1 处差异。")
                                  .arg(result.differences.size()));
    } else if (result.maxDifferencesReached) {
        statusLabel_->setText(text("表格比较完成：共 %1 处差异，已保留前 %2 处。")
                                  .arg(result.progress.differencesFound)
                                  .arg(result.differences.size()));
    } else {
        statusLabel_->setText(text("表格比较完成：共 %1 处差异。")
                                  .arg(result.progress.differencesFound));
    }
}

void TableCompareDialog::comparisonCanceled()
{
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("表格比较已取消。"));
}

void TableCompareDialog::comparisonFailed(const QString& error)
{
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("表格比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void TableCompareDialog::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    const QString sheetPlaceholder = xlsxSheetCombo_->currentText();
    xlsxSheetCombo_->setEnabled(!running
                                && sheetPlaceholder != text("仅适用于两侧 XLSX")
                                && sheetPlaceholder != text("没有同名工作表")
                                && sheetPlaceholder != text("无法读取工作表"));
    delimiterCombo_->setEnabled(!running);
    headerCheck_->setEnabled(!running);
    alignColumnsCheck_->setEnabled(!running && headerCheck_->isChecked());
    keyColumnSpin_->setEnabled(!running);
    additionalKeyColumnsEdit_->setEnabled(!running);
    whitespaceCheck_->setEnabled(!running);
    caseCheck_->setEnabled(!running);
    ignoredColumnsEdit_->setEnabled(!running);
    numericToleranceSpin_->setEnabled(!running);
    dateTimeToleranceSpin_->setEnabled(!running);
    const bool hasKey = keyColumnSpin_->value() >= 0
        || !additionalKeyColumnsEdit_->text().trimmed().isEmpty();
    sortCheck_->setEnabled(!running && hasKey);
    sortMemorySpin_->setEnabled(!running && hasKey && sortCheck_->isChecked());
    sortTemporaryEdit_->setEnabled(!running && hasKey && sortCheck_->isChecked());
    sortTemporaryButton_->setEnabled(!running && hasKey && sortCheck_->isChecked());
    lookaheadSpin_->setEnabled(!running);
    recordSizeSpin_->setEnabled(!running);
    maxDifferencesSpin_->setEnabled(!running);
    stopAtMaxCheck_->setEnabled(!running);
    advancedButton_->setEnabled(!running);
    formatButton_->setEnabled(!running);
    swapButton_->setEnabled(!running);
    reloadButton_->setEnabled(!running);
    startButton_->setEnabled(!running);
    cancelButton_->setEnabled(running);
    exportButton_->setEnabled(!running && lastResult_.ok);
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && lastResult_.ok);
    advancedAction_->setEnabled(!running);
    emit busyChanged();
}

bool TableCompareDialog::parseKeyColumns(QVector<int>* columns,
                                                   QString* error) const
{
    columns->clear();
    QString input = additionalKeyColumnsEdit_->text().trimmed();
    input.replace(QLatin1Char(';'), QLatin1Char(','));
    input.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList values = input.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (int i = 0; i < values.size(); ++i) {
        bool ok = false;
        const int column = values.at(i).toInt(&ok);
        if (!ok || column < 0 || column > 4095 || columns->contains(column)
            || column == keyColumnSpin_->value()) {
            *error = text("附加关键列必须是 0 到 4095 之间且不重复的列编号，以逗号分隔。");
            return false;
        }
        columns->append(column);
    }
    return true;
}

bool TableCompareDialog::parseIgnoredColumns(const QVector<int>& keyColumns,
                                             QSet<int>* columns,
                                             QString* error) const
{
    columns->clear();
    QString input = ignoredColumnsEdit_->text().trimmed();
    input.replace(QLatin1Char(';'), QLatin1Char(','));
    input.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList values = input.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (int i = 0; i < values.size(); ++i) {
        bool ok = false;
        const int column = values.at(i).toInt(&ok);
        if (!ok || column < 0 || column > 4095 || columns->contains(column)) {
            *error = text("忽略列必须是 0 到 4095 之间且不重复的列编号，以逗号分隔。");
            return false;
        }
        if (keyColumns.contains(column)) {
            *error = text("关键列不能同时设为忽略列。");
            return false;
        }
        columns->insert(column);
    }
    return true;
}

void TableCompareDialog::populateTable()
{
    table_->setSortingEnabled(false);
    pairedResults_->rightView()->setSortingEnabled(false);
    const auto differences = lastResult_.differences;
    model_->replaceDifferences(differences, lastResult_.headerA);
    table_->setSortingEnabled(true);
    pairedResults_->rightView()->setSortingEnabled(true);
    pairedResults_->refreshNavigation();
}
