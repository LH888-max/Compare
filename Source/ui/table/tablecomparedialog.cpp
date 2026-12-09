#include "tablecomparedialog.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "formatregistry.h"
#include "htmltableparser.h"
#include "printbus.h"
#include "tableadapter.h"
#include "tablereport.h"
#include "xlsx_table_adapter.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QToolButton>
#include <QTreeWidget>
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
    struct Entry {
        bool isEqual;
        int index;
    };

    TableResultModel(QVector<tablecompare::TableDifference>* differences,
                     QVector<tablecompare::TableDifference>* equalRows,
                     QObject* parent)
        : QAbstractTableModel(parent),
          differences_(differences),
          equalRows_(equalRows),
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
        return parent.isValid() ? 0 : 11;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() < 0
            || index.row() >= rows_.size() || index.column() < 0
            || index.column() >= 11) {
            return QVariant();
        }
        const Entry entry = rows_.at(index.row());
        const tablecompare::TableDifference& difference = rowAt(entry);
        if (role == Qt::BackgroundRole) {
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            if (entry.isEqual || difference.kind == tablecompare::Equal) {
                return apptheme::diffColor(apptheme::DiffColorRole::Equal, dark);
            }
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
                return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
            }
            if (difference.kind == tablecompare::Modified && index.column() == 8) {
                return apptheme::diffColor(apptheme::DiffColorRole::Equal, dark);
            }
            return difference.kind == tablecompare::HeaderDifferent
                ? (dark ? QColor(62, 50, 22) : QColor(255, 242, 204))
                : apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
        }
        if (role == Qt::UserRole + 1) {
            return !entry.isEqual && difference.kind != tablecompare::Equal;
        }
        if (role == PairedResultView::BadgeRole && index.column() == 0) {
            if (entry.isEqual || difference.kind == tablecompare::Equal) {
                return PairedResultView::EqualBadge;
            }
            if (difference.kind == tablecompare::LeftOnly) return PairedResultView::LeftBadge;
            if (difference.kind == tablecompare::RightOnly) return PairedResultView::RightBadge;
            if (difference.kind == tablecompare::HeaderDifferent) return PairedResultView::WarnBadge;
            return PairedResultView::DiffBadge;
        }
        if (role == Qt::FontRole && index.column() >= 1 && index.column() <= 4) {
            return apptheme::monoFont(9);
        }
        if (role == Qt::TextAlignmentRole && index.column() >= 1 && index.column() <= 4) {
            return static_cast<int>(Qt::AlignVCenter | Qt::AlignRight);
        }
        if (role == Qt::FontRole && !entry.isEqual && index.column() >= 6 && index.column() <= 8) {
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

    void setFilter(int filter)
    {
        if (filter_ == filter) {
            return;
        }
        beginResetModel();
        filter_ = filter;
        rebuildRows();
        endResetModel();
    }

    void setSearchText(const QString& query)
    {
        const QString trimmed = query.trimmed();
        if (searchText_ == trimmed) {
            return;
        }
        beginResetModel();
        searchText_ = trimmed;
        rebuildRows();
        endResetModel();
    }

    int totalRowsForMode() const
    {
        int total = 0;
        if (differences_ && (filter_ == 0 || filter_ == 1)) {
            total += differences_->size();
        }
        if (equalRows_ && (filter_ == 0 || filter_ == 2)) {
            total += equalRows_->size();
        }
        return total;
    }

    const tablecompare::TableDifference* differenceAtRow(int row) const
    {
        if (row < 0 || row >= rows_.size()) {
            return nullptr;
        }
        return &rowAt(rows_.at(row));
    }

    const QStringList& headers() const { return headers_; }

    void replaceResults(const QVector<tablecompare::TableDifference>& differences,
                        const QVector<tablecompare::TableDifference>& equalRows,
                        const QStringList& headers)
    {
        beginResetModel();
        if (differences_) {
            *differences_ = differences;
        }
        if (equalRows_) {
            *equalRows_ = equalRows;
        }
        headers_ = headers;
        rebuildRows();
        endResetModel();
    }

private:
    const tablecompare::TableDifference& rowAt(const Entry& entry) const
    {
        return entry.isEqual ? equalRows_->at(entry.index) : differences_->at(entry.index);
    }

    bool matchesSearch(const tablecompare::TableDifference& diff) const
    {
        if (searchText_.isEmpty()) {
            return true;
        }
        if (diff.key.contains(searchText_, Qt::CaseInsensitive)
            || diff.previewA.contains(searchText_, Qt::CaseInsensitive)
            || diff.previewB.contains(searchText_, Qt::CaseInsensitive)
            || tablecompare::differenceKindName(diff.kind).contains(searchText_, Qt::CaseInsensitive)
            || columnsText(diff.changedColumns, headers_).contains(searchText_, Qt::CaseInsensitive)) {
            return true;
        }
        for (const QString& field : diff.fieldPreviewsA) {
            if (field.contains(searchText_, Qt::CaseInsensitive)) return true;
        }
        for (const QString& field : diff.fieldPreviewsB) {
            if (field.contains(searchText_, Qt::CaseInsensitive)) return true;
        }
        return false;
    }

    void rebuildRows()
    {
        rows_.clear();
        if (differences_ && (filter_ == 0 || filter_ == 1)) {
            for (int i = 0; i < differences_->size(); ++i) {
                if (matchesSearch(differences_->at(i))) {
                    rows_.append({false, i});
                }
            }
        }
        if (equalRows_ && (filter_ == 0 || filter_ == 2)) {
            for (int i = 0; i < equalRows_->size(); ++i) {
                if (matchesSearch(equalRows_->at(i))) {
                    rows_.append({true, i});
                }
            }
        }
        sortRows();
    }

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
            return difference.kind == tablecompare::Equal
                ? text("-") : columnsText(difference.changedColumns, headers_);
        case 7:
            return difference.kind == tablecompare::Equal
                ? text("-") : changedFieldsText(difference, true, headers_);
        case 8:
            return difference.kind == tablecompare::Equal
                ? text("-") : changedFieldsText(difference, false, headers_);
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
        const int column = sortColumn_;
        const Qt::SortOrder order = sortOrder_;
        std::stable_sort(rows_.begin(), rows_.end(),
                         [this, column, order](const Entry& left, const Entry& right) {
            const tablecompare::TableDifference& leftDifference = rowAt(left);
            const tablecompare::TableDifference& rightDifference = rowAt(right);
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
    QVector<tablecompare::TableDifference>* equalRows_;
    QStringList headers_;
    QVector<Entry> rows_;
    int filter_;
    QString searchText_;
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
      rightSheetCombo_(new QComboBox(this)),
      mergeModeCombo_(new QComboBox(this)),
      formulaModeCombo_(new QComboBox(this)),
      delimiterCombo_(new QComboBox(this)),
      headerCheck_(new QCheckBox(text("首行为表头"), this)),
      alignColumnsCheck_(new QCheckBox(text("按表头名称对齐列"), this)),
      keyColumnSpin_(new QSpinBox(this)),
      additionalKeyColumnsEdit_(new QLineEdit(this)),
      whitespaceCheck_(new QCheckBox(text("忽略空白差异"), this)),
      caseCheck_(new QCheckBox(text("忽略大小写"), this)),
      ignoredColumnsEdit_(new QLineEdit(this)),
      columnMappingEdit_(new QLineEdit(this)),
      columnRulesEdit_(new QLineEdit(this)),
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
      exportButton_(new QPushButton(text("导出报告"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      allButton_(new QToolButton(this)),
      differencesButton_(new QToolButton(this)),
      sameButton_(new QToolButton(this)),
      advancedButton_(new QToolButton(this)),
      formatButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      startAction_(new QAction(text("重新比较"), this)),
      cancelAction_(new QAction(text("取消"), this)),
      leftBrowseAction_(new QAction(text("选择左侧表格..."), this)),
      rightBrowseAction_(new QAction(text("选择右侧表格..."), this)),
      exportAction_(new QAction(text("导出报告 (CSV / HTML)..."), this)),
      printPreviewAction_(new QAction(text("打印预览..."), this)),
      exportPdfAction_(new QAction(text("导出 PDF..."), this)),
      advancedAction_(new QAction(text("高级规则"), this)),
      advancedWidget_(new QWidget(this)),
      pairedResults_(new PairedResultView(this)),
      table_(0),
      model_(new TableResultModel(&lastResult_.differences, &lastResult_.equalRows, this)),
      taskHost_(new comparetask::AsyncTaskHost(this)),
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
    printPreviewAction_->setObjectName(QStringLiteral("tablePrintPreviewAction"));
    exportPdfAction_->setObjectName(QStringLiteral("tableExportPdfAction"));
    connect(printPreviewAction_, &QAction::triggered, this, &TableCompareDialog::printPreview);
    connect(exportPdfAction_, &QAction::triggered, this, &TableCompareDialog::promptExportPdf);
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
    xlsxSheetCombo_->setToolTip(text("左侧 XLSX 工作表或 HTML 表格选择；支持与右侧异名表比对。"));
    xlsxSheetCombo_->setMinimumContentsLength(10);
    rightSheetCombo_->setObjectName(QStringLiteral("tableRightSheet"));
    rightSheetCombo_->setToolTip(text("右侧 XLSX 工作表或 HTML 表格选择；支持与左侧异名表比对。"));
    rightSheetCombo_->setMinimumContentsLength(10);
    mergeModeCombo_->setObjectName(QStringLiteral("tableMergeMode"));
    mergeModeCombo_->addItem(text("合并单元格：展开填充"), 0);
    mergeModeCombo_->addItem(text("合并单元格：仅左上角"), 1);
    mergeModeCombo_->setToolTip(text("XLSX 与 HTML 合并单元格的读取方式。"));
    formulaModeCombo_->setObjectName(QStringLiteral("tableFormulaMode"));
    formulaModeCombo_->addItem(text("公式：按缓存计算值"), 0);
    formulaModeCombo_->addItem(text("公式：按公式文本"), 1);
    formulaModeCombo_->setToolTip(text("XLSX 公式单元格的比较方式；无缓存值时自动回退公式文本。"));
    delimiterCombo_->setObjectName(QStringLiteral("tableDelimiter"));
    headerCheck_->setObjectName(QStringLiteral("tableHasHeader"));
    alignColumnsCheck_->setObjectName(QStringLiteral("tableAlignColumns"));
    keyColumnSpin_->setObjectName(QStringLiteral("tableKeyColumn"));
    additionalKeyColumnsEdit_->setObjectName(QStringLiteral("tableAdditionalKeyColumns"));
    whitespaceCheck_->setObjectName(QStringLiteral("tableIgnoreWhitespace"));
    caseCheck_->setObjectName(QStringLiteral("tableIgnoreCase"));
    ignoredColumnsEdit_->setObjectName(QStringLiteral("tableIgnoredColumns"));
    columnMappingEdit_->setObjectName(QStringLiteral("tableColumnMapping"));
    columnRulesEdit_->setObjectName(QStringLiteral("tableColumnRules"));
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
    columnMappingEdit_->setPlaceholderText(text("跨名列映射，如 price=amount; uid=id"));
    columnMappingEdit_->setToolTip(text("按表头对齐时将左侧列名映射到右侧不同列名（分号分隔）"));
    columnMappingEdit_->setMaximumWidth(200);
    columnRulesEdit_->setPlaceholderText(text("单列规则，如 2:number:0.01; 3:text"));
    columnRulesEdit_->setToolTip(text("为指定列（1起始）设置独立类型与容差：列号:text|number|datetime[:容差]"));
    columnRulesEdit_->setMaximumWidth(200);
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
    QLabel* xlsxSheetLabel = new QLabel(text("左侧表/工作表"), this);
    xlsxSheetLabel->setObjectName(QStringLiteral("tableXlsxSheetLabel"));
    QLabel* rightSheetLabel = new QLabel(text("右侧表/工作表"), this);
    rightSheetLabel->setObjectName(QStringLiteral("tableRightSheetLabel"));
    paths->addWidget(xlsxSheetLabel, 1, 0);
    paths->addWidget(xlsxSheetCombo_, 1, 1, 1, 2);
    paths->addWidget(rightSheetLabel, 1, 3);
    paths->addWidget(rightSheetCombo_, 1, 4, 1, 2);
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
    structureOptions->addWidget(new QLabel(text("列映射"), this));
    structureOptions->addWidget(columnMappingEdit_);
    structureOptions->addWidget(new QLabel(text("列规则"), this));
    structureOptions->addWidget(columnRulesEdit_);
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
    sortOptions->addWidget(mergeModeCombo_);
    sortOptions->addWidget(formulaModeCombo_);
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
    QToolButton* allButton = allButton_;
    QToolButton* differencesButton = differencesButton_;
    QToolButton* sameButton = sameButton_;
    const QList<QPair<QToolButton*, QPair<QString, QString>>> tableCommands = {
        {allButton, {QStringLiteral("tableAllButton"), text("全部")}},
        {differencesButton, {QStringLiteral("tableDifferencesButton"), text("仅差异")}},
        {sameButton, {QStringLiteral("tableSameButton"), text("相同")}},
        {formatButton_, {QStringLiteral("tableFormatButton"), text("格式")}},
        {swapButton_, {QStringLiteral("tableSwapButton"), text("左右互换")}}
    };
    for (const auto& command : tableCommands) {
        command.first->setObjectName(command.second.first);
        command.first->setText(command.second.second);
        command.first->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    auto* filterGroup = new QButtonGroup(this);
    filterGroup->setExclusive(true);
    allButton->setCheckable(true);
    differencesButton->setCheckable(true);
    sameButton->setCheckable(true);
    allButton->setChecked(true);
    for (QToolButton* pill : {allButton, differencesButton, sameButton}) {
        pill->setProperty("filterPill", true);
    }
    allButton->setToolTip(text("显示保留的全部行（差异行与相同行）"));
    differencesButton->setToolTip(text("仅显示存在差异的行"));
    sameButton->setToolTip(text("仅显示内容相同的行"));
    filterGroup->addButton(allButton, 0);
    filterGroup->addButton(differencesButton, 1);
    filterGroup->addButton(sameButton, 2);
    connect(filterGroup, &QButtonGroup::idClicked, this, &TableCompareDialog::applyFilter);
    controls->addButton(allButton, ResponsiveCommandBar::Essential);
    controls->addButton(differencesButton, ResponsiveCommandBar::Secondary, text("差异"));
    controls->addButton(sameButton, ResponsiveCommandBar::Secondary);
    pairedResults_->attachNav(controls);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Essential, text("规则"));
    controls->addButton(formatButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Essential, text("取消"));
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    workflowux::setShellAction(allButton, workflowux::ShellAll);
    workflowux::setShellAction(differencesButton, workflowux::ShellDifferences);
    workflowux::setShellAction(sameButton, workflowux::ShellSame);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);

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
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        view->horizontalHeader()->setSectionsMovable(true);
        view->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, 64);
        for (int col = 1; col <= 6; ++col) {
            view->setColumnWidth(col, 112);
        }
        view->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Interactive);
        view->horizontalHeader()->setSectionResizeMode(8, QHeaderView::Interactive);
        view->setColumnWidth(7, 120);
        view->setColumnWidth(8, 120);
        view->horizontalHeader()->setSectionResizeMode(9, QHeaderView::Fixed);
        view->horizontalHeader()->setSectionResizeMode(10, QHeaderView::Fixed);
        view->setColumnWidth(9, 72);
        view->setColumnWidth(10, 72);
    }
    connect(pairedResults_->leftView()->horizontalHeader(), &QHeaderView::customContextMenuRequested,
            this, [this](const QPoint& pos) {
        showColumnsMenu(pairedResults_->leftView()->horizontalHeader()->mapToGlobal(pos), false);
    });
    connect(pairedResults_->rightView()->horizontalHeader(), &QHeaderView::customContextMenuRequested,
            this, [this](const QPoint& pos) {
        showColumnsMenu(pairedResults_->rightView()->horizontalHeader()->mapToGlobal(pos), true);
    });

    QWidget* filterBar = new QWidget(this);
    filterBar->setObjectName(QStringLiteral("tableFilterBar"));
    QHBoxLayout* filterLayout = new QHBoxLayout(filterBar);
    filterLayout->setContentsMargins(6, 2, 6, 2);
    filterLayout->setSpacing(6);
    searchEdit_ = new QLineEdit(filterBar);
    searchEdit_->setObjectName(QStringLiteral("tableSearchEdit"));
    searchEdit_->setPlaceholderText(text("快速过滤键、变化列或字段值..."));
    searchEdit_->setClearButtonEnabled(true);
    filterCountLabel_ = new QLabel(text("显示 0 / 0 行"), filterBar);
    filterCountLabel_->setObjectName(QStringLiteral("tableFilterCount"));
    columnsButton_ = new QToolButton(filterBar);
    columnsButton_->setObjectName(QStringLiteral("tableColumnsButton"));
    columnsButton_->setText(text("列显示"));
    columnsButton_->setProperty("compactAction", true);
    columnsButton_->setToolTip(text("切换显示/隐藏列或恢复默认列顺序（也可右键点击表头）"));
    detailButton_ = new QToolButton(filterBar);
    detailButton_->setObjectName(QStringLiteral("tableDetailButton"));
    detailButton_->setText(text("单元格详情"));
    detailButton_->setCheckable(true);
    detailButton_->setChecked(true);
    detailButton_->setProperty("compactAction", true);
    detailButton_->setToolTip(text("显示或隐藏底部逐列单元格差异对比面板"));
    filterLayout->addWidget(searchEdit_, 1);
    filterLayout->addWidget(filterCountLabel_);
    filterLayout->addWidget(columnsButton_);
    filterLayout->addWidget(detailButton_);

    detailPane_ = new QFrame(this);
    detailPane_->setObjectName(QStringLiteral("tableCellDetailPane"));
    detailPane_->setProperty("surfacePane", true);
    QVBoxLayout* detailLayout = new QVBoxLayout(detailPane_);
    detailLayout->setContentsMargins(8, 4, 8, 6);
    detailLayout->setSpacing(4);
    detailTitleLabel_ = new QLabel(text("单元格详情：选择一行查看逐列差异"), detailPane_);
    detailTitleLabel_->setObjectName(QStringLiteral("tableCellDetailTitle"));
    detailTitleLabel_->setProperty("paneHeader", true);
    detailTree_ = new QTreeWidget(detailPane_);
    detailTree_->setObjectName(QStringLiteral("tableCellDetailTree"));
    detailTree_->setColumnCount(4);
    detailTree_->setHeaderLabels({text("列"), text("左侧 A 值"), text("右侧 B 值"), text("差异说明")});
    detailTree_->setRootIsDecorated(false);
    detailTree_->setAlternatingRowColors(true);
    detailTree_->setUniformRowHeights(true);
    detailTree_->setSelectionMode(QAbstractItemView::SingleSelection);
    detailTree_->setContextMenuPolicy(Qt::CustomContextMenu);
    detailTree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    detailTree_->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    detailTree_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    detailTree_->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    detailLayout->addWidget(detailTitleLabel_);
    detailLayout->addWidget(detailTree_, 1);
    detailPane_->setVisible(false);

    contentSplitter_ = new QSplitter(Qt::Vertical, this);
    contentSplitter_->setObjectName(QStringLiteral("tableContentSplitter"));
    contentSplitter_->addWidget(pairedResults_);
    contentSplitter_->addWidget(detailPane_);
    contentSplitter_->setStretchFactor(0, 4);
    contentSplitter_->setStretchFactor(1, 1);

    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(2);
    sessionContentLayout->addWidget(filterBar);
    sessionContentLayout->addWidget(contentSplitter_, 1);

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, startAction_},
                             {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_},
                          {QString(), nullptr, rightBrowseAction_},
                          {QString(), nullptr, exportAction_},
                          {QString(), nullptr, printPreviewAction_},
                          {QString(), nullptr, exportPdfAction_}};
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
    const auto triggerSheetRecompare = [this]() {
        notifyInputsChanged();
        if (!busy() && !restoring_ && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    };
    connect(xlsxSheetCombo_, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, triggerSheetRecompare);
    connect(rightSheetCombo_, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, triggerSheetRecompare);
    connect(mergeModeCombo_, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &TableCompareDialog::notifyInputsChanged);
    connect(formulaModeCombo_, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &TableCompareDialog::notifyInputsChanged);
    connect(sortTemporaryButton_, &QPushButton::clicked,
            this, &TableCompareDialog::browseTempDir);
    connect(startButton_, &QPushButton::clicked, this, &TableCompareDialog::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &TableCompareDialog::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &TableCompareDialog::exportReport);
    connect(headerCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        alignColumnsCheck_->setEnabled(checked && !busy());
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
    for (QLineEdit* edit : {leftEdit_, rightEdit_, ignoredColumnsEdit_, columnMappingEdit_, columnRulesEdit_, sortTemporaryEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, &TableCompareDialog::notifyInputsChanged);
    }
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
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
    connect(swapButton_, &QToolButton::clicked, this, [this]() {
        if (busy()) return;
        const QString left = leftEdit_->text();
        leftEdit_->setText(rightEdit_->text());
        rightEdit_->setText(left);
        refreshXlsxSheets();
    });
    connect(searchEdit_, &QLineEdit::textChanged, this, &TableCompareDialog::applySearchFilter);
    connect(columnsButton_, &QToolButton::clicked, this, [this]() {
        showColumnsMenu(columnsButton_->mapToGlobal(QPoint(0, columnsButton_->height())), false);
    });
    connect(detailButton_, &QToolButton::toggled, this, [this](bool) {
        updateCellDetail();
    });
    connect(table_->selectionModel(), &QItemSelectionModel::currentRowChanged,
            this, [this](const QModelIndex&, const QModelIndex&) {
        updateCellDetail();
    });
    connect(detailTree_, &QTreeWidget::customContextMenuRequested,
            this, &TableCompareDialog::showDetailContextMenu);
    connect(detailTree_, &QTreeWidget::itemDoubleClicked,
            this, [this](QTreeWidgetItem* item, int column) {
        if (!item || busy()) return;
        if (column == 1) editDetailCell(item, false);
        else if (column == 2) editDetailCell(item, true);
    });
    workflowux::configureExport(exportButton_, text("当前表格差异及完整比较结果"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView()});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                xlsxSheetCombo_, rightSheetCombo_, startButton_, cancelButton_,
                                advancedButton_, exportButton_, pairedResults_->leftView()});
    refreshXlsxSheets();
    setRunning(false);
}

TableCompareDialog::~TableCompareDialog()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

bool TableCompareDialog::busy() const
{
    return taskHost_ && taskHost_->isRunning();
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
    return workflowux::resolveDropSide(
        this, globalPos,
        {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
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
    if (paths.size() == 2) {
        setInputPath(false, paths.first());
        setInputPath(true, paths.last());
    } else {
        const bool right = side.value_or(!inputPath(false).isEmpty() && inputPath(true).isEmpty());
        if (busy()) return;
        setInputPath(right, paths.first());
    }
    refreshXlsxSheets();
    const QString left = inputPath(false);
    const QString right = inputPath(true);
    if (!left.isEmpty() && !right.isEmpty()) {
        recompare();
    }
}

QJsonObject TableCompareDialog::sessionState() const
{
    QJsonObject state{
        {QStringLiteral("tableLeftPath"), leftEdit_->text()},
        {QStringLiteral("tableRightPath"), rightEdit_->text()},
        {QStringLiteral("tableDelimiter"), delimiterCombo_->currentIndex()},
        {QStringLiteral("tableHasHeader"), headerCheck_->isChecked()},
        {QStringLiteral("tableAlignColumns"), alignColumnsCheck_->isChecked()},
        {QStringLiteral("tableKeyColumn"), keyColumnSpin_->value()},
        {QStringLiteral("tableAdditionalKeyColumns"), additionalKeyColumnsEdit_->text()},
        {QStringLiteral("tableIgnoreWhitespace"), whitespaceCheck_->isChecked()},
        {QStringLiteral("tableIgnoreCase"), caseCheck_->isChecked()},
        {QStringLiteral("tableIgnoredColumns"), ignoredColumnsEdit_->text()},
        {QStringLiteral("tableColumnMapping"), columnMappingEdit_->text()},
        {QStringLiteral("tableColumnRules"), columnRulesEdit_->text()},
        {QStringLiteral("tableNumericTolerance"), numericToleranceSpin_->value()},
        {QStringLiteral("tableDateTimeTolerance"), dateTimeToleranceSpin_->value()},
        {QStringLiteral("tableExternalSort"), sortCheck_->isChecked()},
        {QStringLiteral("tableSortMemoryMb"), sortMemorySpin_->value()},
        {QStringLiteral("tableSortTemporaryDirectory"), sortTemporaryEdit_->text()},
        {QStringLiteral("tableLookahead"), lookaheadSpin_->value()},
        {QStringLiteral("tableRecordSizeMb"), recordSizeSpin_->value()},
        {QStringLiteral("tableMaxDifferences"), maxDifferencesSpin_->value()},
        {QStringLiteral("tableStopAtMaxDifferences"), stopAtMaxCheck_->isChecked()}
    };
    if (xlsxSheetCombo_->isEnabled()) {
        state.insert(QStringLiteral("tableLeftSheet"), xlsxSheetCombo_->currentText());
    }
    if (rightSheetCombo_->isEnabled()) {
        state.insert(QStringLiteral("tableRightSheet"), rightSheetCombo_->currentText());
    }
    if (mergeModeCombo_->currentIndex() != 0) {
        state.insert(QStringLiteral("tableMergeMode"), mergeModeCombo_->currentIndex());
    }
    if (formulaModeCombo_->currentIndex() != 0) {
        state.insert(QStringLiteral("tableFormulaMode"), formulaModeCombo_->currentIndex());
    }
    return state;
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
    if (state.contains(QStringLiteral("tableColumnMapping"))) {
        columnMappingEdit_->setText(state.value(QStringLiteral("tableColumnMapping")).toString());
    }
    if (state.contains(QStringLiteral("tableColumnRules"))) {
        columnRulesEdit_->setText(state.value(QStringLiteral("tableColumnRules")).toString());
    }
    numericToleranceSpin_->setValue(state.value(QStringLiteral("tableNumericTolerance")).toDouble());
    dateTimeToleranceSpin_->setValue(state.value(QStringLiteral("tableDateTimeTolerance")).toInt());
    sortCheck_->setChecked(state.value(QStringLiteral("tableExternalSort")).toBool());
    sortMemorySpin_->setValue(state.value(QStringLiteral("tableSortMemoryMb")).toInt(64));
    sortTemporaryEdit_->setText(state.value(QStringLiteral("tableSortTemporaryDirectory")).toString());
    lookaheadSpin_->setValue(state.value(QStringLiteral("tableLookahead")).toInt(16));
    recordSizeSpin_->setValue(state.value(QStringLiteral("tableRecordSizeMb")).toInt(1));
    maxDifferencesSpin_->setValue(state.value(QStringLiteral("tableMaxDifferences")).toInt(10000));
    stopAtMaxCheck_->setChecked(state.value(QStringLiteral("tableStopAtMaxDifferences")).toBool());
    mergeModeCombo_->setCurrentIndex(qBound(0, state.value(QStringLiteral("tableMergeMode")).toInt(0), 1));
    formulaModeCombo_->setCurrentIndex(qBound(0, state.value(QStringLiteral("tableFormulaMode")).toInt(0), 1));
    updateSortControls();
    refreshXlsxSheets();
    const QString savedLeftSheet = state.value(QStringLiteral("tableLeftSheet")).toString();
    if (!savedLeftSheet.isEmpty()) {
        const int idx = xlsxSheetCombo_->findText(savedLeftSheet);
        if (idx >= 0) xlsxSheetCombo_->setCurrentIndex(idx);
    }
    const QString savedRightSheet = state.value(QStringLiteral("tableRightSheet")).toString();
    if (!savedRightSheet.isEmpty()) {
        const int idx = rightSheetCombo_->findText(savedRightSheet);
        if (idx >= 0) rightSheetCombo_->setCurrentIndex(idx);
    }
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
    const bool editable = !busy();
    sortCheck_->setEnabled(editable && hasKey);
    const bool sortEditable = editable && hasKey && sortCheck_->isChecked();
    sortMemorySpin_->setEnabled(sortEditable);
    sortTemporaryEdit_->setEnabled(sortEditable);
    sortTemporaryButton_->setEnabled(sortEditable);
}

void TableCompareDialog::refreshXlsxSheets()
{
    if (busy()) {
        return;
    }
    const auto populateSide = [](QComboBox* combo, const QString& path, QStringList* xlsxOut) {
        const QString prev = combo->currentText();
        combo->blockSignals(true);
        combo->clear();
        if (xlsxcompare::isXlsxPath(path)) {
            QString err;
            const QStringList sheets = xlsxcompare::sheetNames(path, &err);
            if (xlsxOut) *xlsxOut = sheets;
            if (sheets.isEmpty()) {
                combo->addItem(text("无法读取工作表"));
                combo->setEnabled(false);
            } else {
                for (const QString& sheet : sheets) {
                    combo->addItem(sheet, sheet);
                }
                const int idx = combo->findText(prev);
                combo->setCurrentIndex(idx >= 0 ? idx : 0);
                combo->setEnabled(true);
            }
        } else if (htmltable::isHtmlPath(path)) {
            QString err;
            const QStringList tables = htmltable::tableNames(path, &err);
            if (tables.isEmpty()) {
                combo->addItem(text("未找到 HTML 表格"));
                combo->setEnabled(false);
            } else {
                for (int i = 0; i < tables.size(); ++i) {
                    combo->addItem(tables.at(i), i);
                }
                const int idx = combo->findText(prev);
                combo->setCurrentIndex(idx >= 0 ? idx : 0);
                combo->setEnabled(true);
            }
        } else {
            combo->addItem(text("当前格式无需选表"));
            combo->setEnabled(false);
        }
        combo->blockSignals(false);
    };

    const QString prevLeft = xlsxSheetCombo_->isEnabled() ? xlsxSheetCombo_->currentText() : QString();
    const QString prevRight = rightSheetCombo_->isEnabled() ? rightSheetCombo_->currentText() : QString();
    QStringList leftSheets;
    QStringList rightSheets;
    populateSide(xlsxSheetCombo_, leftEdit_->text().trimmed(), &leftSheets);
    populateSide(rightSheetCombo_, rightEdit_->text().trimmed(), &rightSheets);

    // If both are XLSX and neither side kept a previous valid selection, auto-select first common sheet.
    if (!leftSheets.isEmpty() && !rightSheets.isEmpty()
        && !leftSheets.contains(prevLeft) && !rightSheets.contains(prevRight)) {
        for (const QString& sheet : leftSheets) {
            if (rightSheets.contains(sheet)) {
                xlsxSheetCombo_->blockSignals(true);
                rightSheetCombo_->blockSignals(true);
                xlsxSheetCombo_->setCurrentText(sheet);
                rightSheetCombo_->setCurrentText(sheet);
                xlsxSheetCombo_->blockSignals(false);
                rightSheetCombo_->blockSignals(false);
                break;
            }
        }
    }
}

void TableCompareDialog::runCompare()
{
    startCompare();
}

void TableCompareDialog::startCompare()
{
    if (busy()) {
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
    options.delimiter = static_cast<char>(delimiterCombo_->currentData().toInt());
    options.hasHeader = headerCheck_->isChecked();
    options.alignColumnsByHeader = alignColumnsCheck_->isChecked();
    options.ignoreWhitespace = whitespaceCheck_->isChecked();
    options.ignoreCase = caseCheck_->isChecked();
    options.numericTolerance = numericToleranceSpin_->value();
    options.dateTimeToleranceSeconds = dateTimeToleranceSpin_->value();
    options.mergeMode = mergeModeCombo_->currentData().toInt();
    options.formulaMode = formulaModeCombo_->currentData().toInt();
    if ((leftXlsx && (!xlsxSheetCombo_->isEnabled() || !xlsxSheetCombo_->currentData().isValid()))
        || (rightXlsx && (!rightSheetCombo_->isEnabled() || !rightSheetCombo_->currentData().isValid()))) {
        refreshXlsxSheets();
    }
    if (leftXlsx) {
        if (!xlsxSheetCombo_->isEnabled() || !xlsxSheetCombo_->currentData().isValid()) {
            QMessageBox::warning(this, text("XLSX 工作表无效"),
                                 text("无法读取左侧 XLSX 工作表，请检查文件是否有效。"));
            return;
        }
        options.leftSheetName = xlsxSheetCombo_->currentData().toString();
    } else if (leftHtml && xlsxSheetCombo_->isEnabled()) {
        options.leftHtmlTable = xlsxSheetCombo_->currentData().toInt();
    }
    if (rightXlsx) {
        if (!rightSheetCombo_->isEnabled() || !rightSheetCombo_->currentData().isValid()) {
            QMessageBox::warning(this, text("XLSX 工作表无效"),
                                 text("无法读取右侧 XLSX 工作表，请检查文件是否有效。"));
            return;
        }
        options.rightSheetName = rightSheetCombo_->currentData().toString();
    } else if (rightHtml && rightSheetCombo_->isEnabled()) {
        options.rightHtmlTable = rightSheetCombo_->currentData().toInt();
    }
    if (leftXlsx && rightXlsx && options.leftSheetName == options.rightSheetName) {
        options.xlsxSheetName = options.leftSheetName;
    }
    const QString mapRaw = columnMappingEdit_->text().trimmed();
    if (!mapRaw.isEmpty()) {
        for (const QString& part : mapRaw.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            const int eq = part.indexOf(QLatin1Char('='));
            if (eq > 0) {
                const QString k = part.left(eq).trimmed();
                const QString v = part.mid(eq + 1).trimmed();
                if (!k.isEmpty() && !v.isEmpty()) {
                    options.columnNameMapping.insert(k, v);
                }
            }
        }
    }
    const QString rulesRaw = columnRulesEdit_->text().trimmed();
    if (!rulesRaw.isEmpty()) {
        for (const QString& part : rulesRaw.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            const QStringList segs = part.trimmed().split(QLatin1Char(':'), Qt::SkipEmptyParts);
            if (segs.size() < 2) continue;
            bool okCol = false;
            const int colOne = segs.at(0).trimmed().toInt(&okCol);
            if (!okCol || colOne <= 0) continue;
            tablecompare::ColumnRule rule;
            const QString kind = segs.at(1).trimmed().toLower();
            if (kind == QLatin1String("text")) rule.type = tablecompare::ColumnDataType::Text;
            else if (kind == QLatin1String("number")) rule.type = tablecompare::ColumnDataType::Number;
            else if (kind == QLatin1String("datetime")) rule.type = tablecompare::ColumnDataType::DateTime;
            if (segs.size() >= 3) {
                bool okTol = false;
                if (rule.type == tablecompare::ColumnDataType::DateTime) {
                    const qint64 t = segs.at(2).trimmed().toLongLong(&okTol);
                    if (okTol && t >= 0) rule.dateTimeToleranceSeconds = t;
                } else {
                    const double t = segs.at(2).trimmed().toDouble(&okTol);
                    if (okTol && t >= 0.0) rule.numericTolerance = t;
                }
            }
            options.columnRules.insert(colOne - 1, rule);
        }
    }
    options.sortByKeyColumns = sortCheck_->isChecked();
    options.sortMemoryBytes = static_cast<qint64>(sortMemorySpin_->value()) * 1024ll * 1024ll;
    options.sortTemporaryDirectory = sortTemporaryEdit_->text().trimmed();
    options.lookaheadRecords = lookaheadSpin_->value();
    options.maxRecordBytes = static_cast<qint64>(recordSizeSpin_->value()) * 1024ll * 1024ll;
    options.maxDifferences = static_cast<quint64>(maxDifferencesSpin_->value());
    options.maxEqualRows = options.maxDifferences;
    options.stopAfterMaxDifferences = stopAtMaxCheck_->isChecked();

    lastLeftPath_ = leftPath;
    lastRightPath_ = rightPath;
    lastOptions_ = options;
    lastResult_ = tablecompare::TableCompareResult();
    model_->replaceResults({}, {}, {});
    updateFilterCount();
    updateCellDetail();
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText((leftXlsx || rightXlsx)
                              ? text("正在读取 XLSX 工作表并比较...")
                              : (leftHtml || rightHtml)
                                  ? text("正在转换 HTML 表格并比较...")
                                  : options.sortByKeyColumns
                                      ? text("正在流式读取表格并建立外部排序段...")
                                      : text("正在流式读取并比较表格记录..."));
    workflowux::setRetryState(startButton_, text("重新比较"), false);

    auto resultBox = std::make_shared<tablecompare::TableCompareResult>();
    taskHost_->start(
        [leftPath, rightPath, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            comparetask::TableCompareAdapter adapter;
            comparetask::AsyncTaskOutcome out;
            if (!adapter.open(leftPath, rightPath, &resultBox->error)) {
                out.ok = false;
                out.canceled = canceled.load(std::memory_order_acquire);
                out.error = resultBox->error.isEmpty() ? text("无法完成表格比较。") : resultBox->error;
                return out;
            }
            *resultBox = adapter.compare(
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                options,
                [&report](const tablecompare::TableProgress& progress) {
                    if (progress.phase == tablecompare::ReadingRecords) {
                        const quint64 total = progress.sizeA + progress.sizeB;
                        const quint64 done = progress.bytesReadA + progress.bytesReadB;
                        const int pct = total == 0 ? 1000
                            : static_cast<int>(qMin<quint64>(1000, done * 1000 / total));
                        report(pct, 1000,
                               text("正在读取：A %1/%2，B %3/%4；差异 %5。")
                                   .arg(progress.bytesReadA).arg(progress.sizeA)
                                   .arg(progress.bytesReadB).arg(progress.sizeB)
                                   .arg(progress.differencesFound));
                    } else {
                        report(0, 0,
                               progress.phase == tablecompare::SortingRuns
                                   ? text("源文件读取完成，正在归并外部排序段...")
                                   : text("外部排序完成，正在比较记录；差异 %1。")
                                         .arg(progress.differencesFound));
                    }
                });
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("无法完成表格比较。") : resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) {
                comparisonCanceled();
            } else if (!out.ok || !resultBox->ok) {
                comparisonFailed(out.error);
            } else {
                comparisonCompleted(*resultBox);
            }
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            if (total > 0) progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

void TableCompareDialog::cancelCompare()
{
    if (!busy()) {
        return;
    }
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消表格比较..."));
}

void TableCompareDialog::exportReport()
{
    if (!lastResult_.ok) {
        return;
    }
    QString selectedFilter;
    QString path = QFileDialog::getSaveFileName(
        this, text("导出表格比较报告"), QString(),
        text("CSV 文件 (*.csv);;HTML 差异报告 (*.html *.htm)"),
        &selectedFilter);
    if (path.isEmpty()) {
        return;
    }
    const bool htmlReport = path.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)
        || path.endsWith(QStringLiteral(".htm"), Qt::CaseInsensitive)
        || selectedFilter.contains(QStringLiteral("HTML"));
    QString error;
    const bool saved = htmlReport
        ? tablecompare::saveTableReportHtml(path, lastLeftPath_, lastRightPath_,
                                            lastOptions_, lastResult_, &error)
        : tablecompare::saveTableReportCsv(path, lastLeftPath_, lastRightPath_,
                                           lastOptions_, lastResult_, &error);
    if (!saved) {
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
    const auto equalRows = next.equalRows;
    next.differences.clear();
    next.equalRows.clear();
    lastResult_ = next;
    table_->setSortingEnabled(false);
    pairedResults_->rightView()->setSortingEnabled(false);
    model_->replaceResults(differences, equalRows, lastResult_.headerA);
    table_->setSortingEnabled(true);
    pairedResults_->rightView()->setSortingEnabled(true);
    pairedResults_->refreshNavigation();
    pairedResults_->selectFirstDifference();
    updateFilterCount();
    updateCellDetail();
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(1000);
    if (result.equal) {
        statusLabel_->setText(text("表格比较完成：内容相同（共 %1 行相同）。")
                                  .arg(result.equalRowsFound));
    } else if (result.maxDifferencesReached && lastOptions_.stopAfterMaxDifferences) {
        statusLabel_->setText(text("表格比较提前停止：已保留前 %1 处差异。")
                                  .arg(result.differences.size()));
    } else if (result.maxDifferencesReached) {
        statusLabel_->setText(text("表格比较完成：共 %1 处差异，已保留前 %2 处。")
                                  .arg(result.progress.differencesFound)
                                  .arg(result.differences.size()));
    } else {
        statusLabel_->setText(text("表格比较完成：共 %1 处差异，%2 行相同。")
                                  .arg(result.progress.differencesFound)
                                  .arg(result.equalRowsFound));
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
    xlsxSheetCombo_->setEnabled(!running && xlsxSheetCombo_->currentData().isValid());
    rightSheetCombo_->setEnabled(!running && rightSheetCombo_->currentData().isValid());
    mergeModeCombo_->setEnabled(!running);
    formulaModeCombo_->setEnabled(!running);
    delimiterCombo_->setEnabled(!running);
    headerCheck_->setEnabled(!running);
    alignColumnsCheck_->setEnabled(!running && headerCheck_->isChecked());
    keyColumnSpin_->setEnabled(!running);
    additionalKeyColumnsEdit_->setEnabled(!running);
    whitespaceCheck_->setEnabled(!running);
    caseCheck_->setEnabled(!running);
    ignoredColumnsEdit_->setEnabled(!running);
    columnMappingEdit_->setEnabled(!running);
    columnRulesEdit_->setEnabled(!running);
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
    startButton_->setEnabled(!running);
    cancelButton_->setEnabled(running);
    exportButton_->setEnabled(!running && lastResult_.ok);
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && lastResult_.ok);
    if (printPreviewAction_) printPreviewAction_->setEnabled(canPrint());
    if (exportPdfAction_) exportPdfAction_->setEnabled(canPrint());
    advancedAction_->setEnabled(!running);
    emit busyChanged();
}

bool TableCompareDialog::canPrint() const
{
    return !busy() && lastResult_.ok;
}

bool TableCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的表格比较结果。");
        return false;
    }
    printbus::PrintJob job;
    job.title = text("表格比较报告");
    job.html = tablecompare::buildTableReportHtml(
        lastLeftPath_, lastRightPath_, lastOptions_, lastResult_);
    job.suggestedPdfName = QStringLiteral("Compare_Table_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void TableCompareDialog::printPreview()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成表格比较再进行打印预览。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("表格比较报告");
    job.html = tablecompare::buildTableReportHtml(
        lastLeftPath_, lastRightPath_, lastOptions_, lastResult_);
    job.suggestedPdfName = QStringLiteral("Compare_Table_Report.pdf");
    printbus::preview(this, job);
}

void TableCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成表格比较再导出 PDF。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("表格比较报告");
    job.html = tablecompare::buildTableReportHtml(
        lastLeftPath_, lastRightPath_, lastOptions_, lastResult_);
    job.suggestedPdfName = QStringLiteral("Compare_Table_Report.pdf");
    QString savedPath;
    if (printbus::promptExportPdf(this, job, &savedPath)) {
        statusLabel_->setText(text("表格比较 PDF 已保存：") + QDir::toNativeSeparators(savedPath));
    }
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

void TableCompareDialog::applyFilter(int filter)
{
    table_->setSortingEnabled(false);
    pairedResults_->rightView()->setSortingEnabled(false);
    model_->setFilter(filter);
    table_->setSortingEnabled(true);
    pairedResults_->rightView()->setSortingEnabled(true);
    pairedResults_->refreshNavigation();
    pairedResults_->selectFirstDifference();
    updateFilterCount();
    updateCellDetail();
}

void TableCompareDialog::setSearchFilter(const QString& keyword)
{
    if (searchEdit_) {
        searchEdit_->setText(keyword);
    } else {
        applySearchFilter(keyword);
    }
}

void TableCompareDialog::applySearchFilter(const QString& keyword)
{
    table_->setSortingEnabled(false);
    pairedResults_->rightView()->setSortingEnabled(false);
    model_->setSearchText(keyword);
    table_->setSortingEnabled(true);
    pairedResults_->rightView()->setSortingEnabled(true);
    pairedResults_->refreshNavigation();
    pairedResults_->selectFirstDifference();
    updateFilterCount();
    updateCellDetail();
}

void TableCompareDialog::updateFilterCount()
{
    if (!filterCountLabel_) return;
    filterCountLabel_->setText(
        text("显示 %1 / %2 行").arg(model_->rowCount()).arg(model_->totalRowsForMode()));
}

void TableCompareDialog::resetColumnLayout()
{
    const auto resetHeaderOrder = [](QHeaderView* header) {
        for (int logical = 0; logical < header->count(); ++logical) {
            const int visual = header->visualIndex(logical);
            if (visual != logical) {
                header->moveSection(visual, logical);
            }
        }
    };
    resetHeaderOrder(pairedResults_->leftView()->horizontalHeader());
    resetHeaderOrder(pairedResults_->rightView()->horizontalHeader());
    pairedResults_->setVisibleColumns({0, 1, 3, 5, 6, 7, 9},
                                      {2, 4, 6, 8, 10});
    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->setColumnWidth(0, 64);
        for (int col = 1; col <= 6; ++col) view->setColumnWidth(col, 112);
        view->setColumnWidth(7, 120);
        view->setColumnWidth(8, 120);
        view->setColumnWidth(9, 72);
        view->setColumnWidth(10, 72);
    }
}

void TableCompareDialog::showColumnsMenu(const QPoint& globalPos, bool rightPane)
{
    QTableView* view = rightPane ? pairedResults_->rightView() : pairedResults_->leftView();
    const QList<int> columns = rightPane ? QList<int>{2, 4, 6, 8, 10}
                                         : QList<int>{0, 1, 3, 5, 6, 7, 9};
    QMenu menu(this);
    menu.addAction(text(rightPane ? "右侧面板显示列" : "左侧面板显示列"))->setEnabled(false);
    menu.addSeparator();
    for (int col : columns) {
        const QString title = model_->headerData(col, Qt::Horizontal).toString();
        QAction* act = menu.addAction(title);
        act->setCheckable(true);
        act->setChecked(!view->isColumnHidden(col));
        connect(act, &QAction::toggled, this, [view, col](bool visible) {
            view->setColumnHidden(col, !visible);
        });
    }
    menu.addSeparator();
    QAction* resetAct = menu.addAction(text("恢复默认列顺序与显示"));
    connect(resetAct, &QAction::triggered, this, &TableCompareDialog::resetColumnLayout);
    menu.exec(globalPos);
}

bool TableCompareDialog::ignoreDataColumn(int columnIndex, bool triggerRecompare)
{
    if (busy() || columnIndex < 0 || columnIndex > 4095) {
        return false;
    }
    QVector<int> keys;
    QString err;
    if (!parseKeyColumns(&keys, &err)) {
        statusLabel_->setText(err);
        return false;
    }
    if (keyColumnSpin_->value() >= 0) {
        keys.prepend(keyColumnSpin_->value());
    }
    if (keys.contains(columnIndex)) {
        statusLabel_->setText(text("关键列不能同时设为忽略列。"));
        return false;
    }
    QSet<int> ignored;
    if (!parseIgnoredColumns(keys, &ignored, &err)) {
        statusLabel_->setText(err);
        return false;
    }
    if (!ignored.contains(columnIndex)) {
        ignored.insert(columnIndex);
        QList<int> sorted(ignored.begin(), ignored.end());
        std::sort(sorted.begin(), sorted.end());
        QStringList parts;
        for (int c : sorted) parts.append(QString::number(c));
        ignoredColumnsEdit_->setText(parts.join(QLatin1Char(',')));
    }
    if (triggerRecompare && canRecompare()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

void TableCompareDialog::updateCellDetail()
{
    if (!detailPane_ || !detailTree_ || !detailTitleLabel_) {
        return;
    }
    const bool showPanel = detailButton_ && detailButton_->isChecked() && model_->rowCount() > 0;
    detailPane_->setVisible(showPanel);
    if (!showPanel) {
        detailTree_->clear();
        return;
    }
    const QModelIndex cur = table_->currentIndex();
    const int row = cur.isValid() ? cur.row() : 0;
    const tablecompare::TableDifference* diff = model_->differenceAtRow(row);
    detailTree_->clear();
    if (!diff) {
        detailTitleLabel_->setText(text("单元格详情：未选中行"));
        return;
    }
    const QString keyInfo = diff->key.isEmpty() ? text("-") : diff->key;
    detailTitleLabel_->setText(
        text("单元格详情 · %1 · 左侧行 %2 / 右侧行 %3 · 键 %4")
            .arg(tablecompare::differenceKindName(diff->kind))
            .arg(rowText(diff->rowA))
            .arg(rowText(diff->rowB))
            .arg(keyInfo));

    const QStringList& headers = model_->headers();
    const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor leftTint = dark ? QColor(68, 30, 36) : QColor(255, 224, 228);
    const QColor rightTint = dark ? QColor(24, 54, 38) : QColor(220, 245, 228);

    const QVector<int>& cols = !diff->changedColumns.isEmpty()
        ? diff->changedColumns
        : diff->fieldPreviewColumns;
    if (cols.isEmpty()) {
        auto* item = new QTreeWidgetItem(detailTree_);
        item->setText(0, text("整行"));
        item->setText(1, diff->previewA.isEmpty() ? text("<无>") : diff->previewA);
        item->setText(2, diff->previewB.isEmpty() ? text("<无>") : diff->previewB);
        item->setText(3, tablecompare::differenceKindName(diff->kind));
        item->setData(0, Qt::UserRole, -1);
    } else {
        for (int col : cols) {
            const int pos = diff->fieldPreviewColumns.indexOf(col);
            const bool hasA = diff->rowA > 0 && col < diff->fieldCountA;
            const bool hasB = diff->rowB > 0 && col < diff->fieldCountB;
            const QString valA = !hasA ? text("<缺失>")
                : (pos >= 0 && pos < diff->fieldPreviewsA.size()
                    ? diff->fieldPreviewsA.at(pos) : QString(QChar(0x2026)));
            const QString valB = !hasB ? text("<缺失>")
                : (pos >= 0 && pos < diff->fieldPreviewsB.size()
                    ? diff->fieldPreviewsB.at(pos) : QString(QChar(0x2026)));
            QString note;
            if (!hasA && hasB) {
                note = text("仅右侧存在");
            } else if (hasA && !hasB) {
                note = text("仅左侧存在");
            } else if (valA == valB) {
                note = text("相同");
            } else {
                bool okA = false;
                bool okB = false;
                const double numA = valA.trimmed().toDouble(&okA);
                const double numB = valB.trimmed().toDouble(&okB);
                if (okA && okB) {
                    const double delta = numB - numA;
                    note = text("数值差 %1%2")
                        .arg(delta >= 0.0 ? QStringLiteral("+") : QString())
                        .arg(QString::number(delta, 'g', 10));
                } else {
                    note = text("内容不同");
                }
            }
            auto* item = new QTreeWidgetItem(detailTree_);
            item->setText(0, columnLabel(col, headers));
            item->setText(1, valA);
            item->setText(2, valB);
            item->setText(3, note);
            item->setData(0, Qt::UserRole, col);
            if (diff->changedColumns.contains(col)) {
                item->setBackground(1, leftTint);
                item->setBackground(2, rightTint);
            }
        }
    }
    if (contentSplitter_ && contentSplitter_->sizes().value(1) == 0) {
        const int totalH = qMax(240, contentSplitter_->height());
        const int detailH = qBound(88, totalH / 4, 140);
        contentSplitter_->setSizes({totalH - detailH, detailH});
    }
}

void TableCompareDialog::showDetailContextMenu(const QPoint& pos)
{
    QTreeWidgetItem* item = detailTree_ ? detailTree_->itemAt(pos) : nullptr;
    if (!item) return;
    const int colIndex = item->data(0, Qt::UserRole).toInt();
    QMenu menu(this);
    QAction* copyLeft = menu.addAction(text("复制左侧值"));
    QAction* copyRight = menu.addAction(text("复制右侧值"));
    QAction* copyRow = menu.addAction(text("复制该列对比"));
    QAction* editLeft = nullptr;
    QAction* editRight = nullptr;
    QAction* syncLtoR = nullptr;
    QAction* syncRtoL = nullptr;
    QAction* ignoreCol = nullptr;
    if (colIndex >= 0) {
        menu.addSeparator();
        editLeft = menu.addAction(text("编辑左侧单元格..."));
        editRight = menu.addAction(text("编辑右侧单元格..."));
        syncLtoR = menu.addAction(text("用左侧值覆写右侧单元格"));
        syncRtoL = menu.addAction(text("用右侧值覆写左侧单元格"));
        editLeft->setEnabled(!busy());
        editRight->setEnabled(!busy());
        syncLtoR->setEnabled(!busy());
        syncRtoL->setEnabled(!busy());
        menu.addSeparator();
        ignoreCol = menu.addAction(text("忽略此列 (%1) 并重比").arg(item->text(0)));
        ignoreCol->setEnabled(!busy());
    }
    QAction* picked = menu.exec(detailTree_->viewport()->mapToGlobal(pos));
    if (!picked) return;
    if (picked == copyLeft) {
        QApplication::clipboard()->setText(item->text(1));
    } else if (picked == copyRight) {
        QApplication::clipboard()->setText(item->text(2));
    } else if (picked == copyRow) {
        QApplication::clipboard()->setText(
            text("%1\t%2\t%3\t%4").arg(item->text(0), item->text(1), item->text(2), item->text(3)));
    } else if (picked == editLeft) {
        editDetailCell(item, false);
    } else if (picked == editRight) {
        editDetailCell(item, true);
    } else if (picked == syncLtoR) {
        copyDetailCell(item, true);
    } else if (picked == syncRtoL) {
        copyDetailCell(item, false);
    } else if (picked == ignoreCol) {
        ignoreDataColumn(colIndex, true);
    }
}

int TableCompareDialog::physicalColumnForSide(int logicalCol, bool rightSide) const
{
    if (logicalCol < 0) return -1;
    if (!rightSide || lastResult_.rightColumnOrder.isEmpty()) {
        return logicalCol;
    }
    return logicalCol < lastResult_.rightColumnOrder.size()
        ? lastResult_.rightColumnOrder.at(logicalCol)
        : -1;
}

bool TableCompareDialog::readFullCellForSide(const tablecompare::TableDifference& diff,
                                             int logicalCol,
                                             bool rightSide,
                                             QString* valueOut,
                                             QString* error) const
{
    const quint64 targetRow = rightSide ? diff.rowB : diff.rowA;
    const QString targetPath = rightSide ? lastRightPath_ : lastLeftPath_;
    const int physCol = physicalColumnForSide(logicalCol, rightSide);
    const char delim = rightSide
        ? (lastOptions_.delimiterB ? lastOptions_.delimiterB : lastOptions_.delimiter)
        : lastOptions_.delimiter;
    if (targetRow == 0 || targetPath.isEmpty() || physCol < 0) {
        if (error) *error = text("当前行或映射列在该侧不存在对应物理单元格。");
        return false;
    }
    return tablecompare::readCsvCell(targetPath, delim, targetRow, physCol, valueOut, error);
}

void TableCompareDialog::editDetailCell(QTreeWidgetItem* item, bool rightSide)
{
    if (!item || busy() || !table_ || !model_) return;
    const int colIndex = item->data(0, Qt::UserRole).toInt();
    if (colIndex < 0) return;
    const QModelIndex cur = table_->currentIndex();
    if (!cur.isValid()) return;
    const tablecompare::TableDifference* diff = model_->differenceAtRow(cur.row());
    if (!diff) return;

    QString oldVal;
    QString err;
    if (!readFullCellForSide(*diff, colIndex, rightSide, &oldVal, &err)) {
        QMessageBox::warning(this, text("无法编辑单元格"), err);
        return;
    }
    bool ok = false;
    const QString newVal = QInputDialog::getText(
        this,
        rightSide ? text("编辑右侧单元格") : text("编辑左侧单元格"),
        text("列：%1").arg(item->text(0)),
        QLineEdit::Normal,
        oldVal,
        &ok);
    if (!ok || newVal == oldVal) return;
    writeDetailCell(item, rightSide, newVal);
}

void TableCompareDialog::copyDetailCell(QTreeWidgetItem* item, bool leftToRight)
{
    if (!item || busy() || !table_ || !model_) return;
    const int colIndex = item->data(0, Qt::UserRole).toInt();
    if (colIndex < 0) return;
    const QModelIndex cur = table_->currentIndex();
    if (!cur.isValid()) return;
    const tablecompare::TableDifference* diff = model_->differenceAtRow(cur.row());
    if (!diff) return;

    QString fullSourceValue;
    QString err;
    if (!readFullCellForSide(*diff, colIndex, !leftToRight, &fullSourceValue, &err)) {
        QMessageBox::warning(this, text("无法复制单元格"), err);
        return;
    }
    writeDetailCell(item, leftToRight, fullSourceValue);
}

void TableCompareDialog::writeDetailCell(QTreeWidgetItem* item, bool rightSide, const QString& newValue)
{
    if (!item || busy() || !table_ || !model_) return;
    const int colIndex = item->data(0, Qt::UserRole).toInt();
    if (colIndex < 0) return;
    const QModelIndex cur = table_->currentIndex();
    if (!cur.isValid()) return;
    const tablecompare::TableDifference* diff = model_->differenceAtRow(cur.row());
    if (!diff) return;
    const quint64 targetRow = rightSide ? diff->rowB : diff->rowA;
    const QString targetPath = rightSide ? lastRightPath_ : lastLeftPath_;
    const int physCol = physicalColumnForSide(colIndex, rightSide);
    const char delim = rightSide ? (lastOptions_.delimiterB ? lastOptions_.delimiterB : lastOptions_.delimiter)
                                 : lastOptions_.delimiter;
    if (targetRow == 0 || targetPath.isEmpty() || physCol < 0) {
        QMessageBox::warning(this, text("无法编辑单元格"), text("当前行或映射列在该侧不存在对应物理记录。"));
        return;
    }
    statusLabel_->setText(text("正在后台写回第 %1 行第 %2 列...").arg(targetRow).arg(physCol + 1));
    progressBar_->setRange(0, 0);
    taskHost_->start(
        [targetPath, delim, targetRow, physCol, newValue](
            const std::atomic_bool&,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            QString err;
            out.ok = tablecompare::updateCsvCellAtomically(
                targetPath, delim, targetRow, physCol, newValue, &err);
            out.error = err;
            return out;
        },
        [this, targetRow, physCol](const comparetask::AsyncTaskOutcome& out) {
            setRunning(false);
            progressBar_->setRange(0, 1000);
            if (!out.ok) {
                QMessageBox::warning(this, text("写回表格失败"), out.error);
                statusLabel_->setText(text("写回单元格失败。"));
                return;
            }
            statusLabel_->setText(text("已写回第 %1 行第 %2 列，正在重新比较...")
                                      .arg(targetRow).arg(physCol + 1));
            startCompare();
        });
    setRunning(true);
}

void TableCompareDialog::populateTable()
{
    table_->setSortingEnabled(false);
    pairedResults_->rightView()->setSortingEnabled(false);
    const auto differences = lastResult_.differences;
    const auto equalRows = lastResult_.equalRows;
    model_->replaceResults(differences, equalRows, lastResult_.headerA);
    table_->setSortingEnabled(true);
    pairedResults_->rightView()->setSortingEnabled(true);
    pairedResults_->refreshNavigation();
    updateFilterCount();
    updateCellDetail();
}
