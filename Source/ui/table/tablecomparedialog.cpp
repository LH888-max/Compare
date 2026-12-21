#include "tablecomparedialog.h"
#include "apptheme.h"
#include "tablegridview.h"
#include "tablehelpers.h"
#include "tableresultmodel.h"

#include "asynctaskhost.h"
#include "formatregistry.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableView>
#include <QTemporaryDir>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

using tableui::text;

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
    sourceInfoLabel_ = sessionStatusBar->addMetric(text("来源"), QString());
    sourceInfoLabel_->setObjectName(QStringLiteral("tableSourceInfo"));
    sourceInfoLabel_->setMinimumWidth(0);
    sourceInfoLabel_->setMaximumWidth(820);
    sourceInfoLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    statusLabel_->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Preferred);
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
    qRegisterMetaType<tablecompare::TableCompareResult>("tablecompare::TableCompareResult");
    qRegisterMetaType<tablecompare::TableProgress>("tablecompare::TableProgress");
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
    mergeModeCombo_->setCurrentIndex(1);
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
    pairedResults_->setVisibleColumns({0, 1, 3, 5, 6, 7, 9}, {2, 4, 6, 8, 10});

    delimiterCombo_->addItem(text("逗号 (, )"), static_cast<int>(','));
    delimiterCombo_->addItem(text("制表符 (Tab)"), static_cast<int>('\t'));
    delimiterCombo_->addItem(text("分号 (; )"), static_cast<int>(';'));
    delimiterCombo_->addItem(text("竖线 (|)"), static_cast<int>('|'));
    delimiterCombo_->addItem(text("固定宽度"), 0);
    fixedWidthsEdit_ = new QLineEdit(this);
    fixedWidthsEdit_->setObjectName(QStringLiteral("tableFixedWidthsEdit"));
    fixedWidthsEdit_->setPlaceholderText(text("列宽如 10,16,12（留空自动探测）"));
    fixedWidthsEdit_->setToolTip(text("以逗号或空格分隔每列字符宽度；留空时自动按空白列探测。"));
    fixedWidthsEdit_->setMaximumWidth(200);
    fixedWidthsEdit_->setVisible(false);
    autoDetectWidthsBtn_ = new QPushButton(text("自动探测列宽"), this);
    autoDetectWidthsBtn_->setObjectName(QStringLiteral("tableAutoDetectWidthsBtn"));
    autoDetectWidthsBtn_->setVisible(false);
    pasteLeftAction_ = new QAction(text("从剪贴板粘贴为左侧表格"), this);
    pasteLeftAction_->setObjectName(QStringLiteral("tablePasteLeftAction"));
    pasteLeftAction_->setIcon(apptheme::icon(apptheme::IconId::Clipboard));
    pasteRightAction_ = new QAction(text("从剪贴板粘贴为右侧表格"), this);
    pasteRightAction_->setObjectName(QStringLiteral("tablePasteRightAction"));
    pasteRightAction_->setIcon(apptheme::icon(apptheme::IconId::Clipboard));
    headerCheck_->setChecked(true);
    keyColumnSpin_->setRange(0, 4096);
    keyColumnSpin_->setSpecialValueText(text("按行顺序"));
    keyColumnSpin_->setValue(0);
    keyColumnSpin_->setToolTip(text("从 1 开始的关键列编号；按行顺序表示不按关键列重同步。"));
    additionalKeyColumnsEdit_->setPlaceholderText(text("例如 2,3"));
    additionalKeyColumnsEdit_->setMaximumWidth(100);
    ignoredColumnsEdit_->setPlaceholderText(text("例如 3,5,8"));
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
    maxDifferencesSpin_->setValue(100000);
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
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_, text("左侧表格路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_, text("右侧表格路径"));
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

    sheetBar_ = new QWidget(this);
    sheetBar_->setObjectName(QStringLiteral("tableSheetBar"));
    sheetTabs_ = new QTabBar(sheetBar_);
    sheetTabs_->setObjectName(QStringLiteral("tableSheetTabs"));
    sheetTabs_->setExpanding(false);
    sheetTabs_->setDrawBase(false);
    sheetTabs_->setElideMode(Qt::ElideRight);
    sheetTabs_->setIconSize(QSize(10, 10));
    QHBoxLayout* sheetLayout = new QHBoxLayout(sheetBar_);
    sheetLayout->setContentsMargins(6, 2, 6, 2);
    sheetLayout->setSpacing(6);
    xlsxSheetLabel_ = new QLabel(text("左侧工作表"), sheetBar_);
    xlsxSheetLabel_->setObjectName(QStringLiteral("tableXlsxSheetLabel"));
    rightSheetLabel_ = new QLabel(text("右侧工作表"), sheetBar_);
    rightSheetLabel_->setObjectName(QStringLiteral("tableRightSheetLabel"));
    sheetLayout->addWidget(xlsxSheetLabel_);
    sheetLayout->addWidget(xlsxSheetCombo_, 1);
    sheetLayout->addSpacing(8);
    sheetLayout->addWidget(rightSheetLabel_);
    sheetLayout->addWidget(rightSheetCombo_, 1);
    sheetLayout->addWidget(sheetTabs_, 1);
    sheetBar_->setVisible(false);

    QHBoxLayout* structureOptions = new QHBoxLayout;
    structureOptions->addWidget(new QLabel(text("分隔符"), this));
    structureOptions->addWidget(delimiterCombo_);
    structureOptions->addWidget(fixedWidthsEdit_);
    structureOptions->addWidget(autoDetectWidthsBtn_);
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
    sortWarning->setEnabled(false);

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("tableCommandBar"), this);
    controls->setProperty("responsiveCompactWidth", 1120);
    controls->setProperty("responsiveWideWidth", 1380);
    const QList<QPair<QToolButton*, QPair<QString, QString>>> tableCommands = {
        {allButton_, {QStringLiteral("tableAllButton"), text("全部")}},
        {differencesButton_, {QStringLiteral("tableDifferencesButton"), text("仅差异")}},
        {sameButton_, {QStringLiteral("tableSameButton"), text("相同")}},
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
    allButton_->setCheckable(true);
    differencesButton_->setCheckable(true);
    sameButton_->setCheckable(true);
    allButton_->setChecked(true);
    for (QToolButton* pill : {allButton_, differencesButton_, sameButton_}) {
        pill->setProperty("filterPill", true);
    }
    allButton_->setToolTip(text("显示保留的全部行（差异行与相同行）"));
    differencesButton_->setToolTip(text("仅显示存在差异的行"));
    sameButton_->setToolTip(text("仅显示内容相同的行"));
    filterGroup->addButton(allButton_, 0);
    filterGroup->addButton(differencesButton_, 1);
    filterGroup->addButton(sameButton_, 2);
    connect(filterGroup, &QButtonGroup::idClicked, this, &TableCompareDialog::applyFilter);
    controls->addButton(allButton_, ResponsiveCommandBar::Essential);
    controls->addButton(differencesButton_, ResponsiveCommandBar::Secondary, text("差异"));
    controls->addButton(sameButton_, ResponsiveCommandBar::Secondary);
    pairedResults_->attachNav(controls);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Essential, text("规则"));
    controls->addButton(formatButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Essential, text("取消"));
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    workflowux::setShellAction(allButton_, workflowux::ShellAll);
    workflowux::setShellAction(differencesButton_, workflowux::ShellDifferences);
    workflowux::setShellAction(sameButton_, workflowux::ShellSame);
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
        showColumnsMenu(pairedResults_->leftView()->horizontalHeader()->mapToGlobal(pos), false, -1);
    });
    connect(pairedResults_->rightView()->horizontalHeader(), &QHeaderView::customContextMenuRequested,
            this, [this](const QPoint& pos) {
        showColumnsMenu(pairedResults_->rightView()->horizontalHeader()->mapToGlobal(pos), true, -1);
    });

    searchEdit_ = new QLineEdit(this);
    searchEdit_->setObjectName(QStringLiteral("tableSearchEdit"));
    searchEdit_->setPlaceholderText(text("过滤键或字段值..."));
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->setMinimumWidth(72);
    searchEdit_->setMaximumWidth(150);
    filterCountLabel_ = new QLabel(text("0 / 0"), this);
    filterCountLabel_->setObjectName(QStringLiteral("tableFilterCount"));

    gridViewButton_ = new QToolButton(this);
    gridViewButton_->setObjectName(QStringLiteral("tableGridViewButton"));
    gridViewButton_->setText(text("网格"));
    gridViewButton_->setCheckable(true);
    gridViewButton_->setChecked(true);
    gridViewButton_->setProperty("filterPill", true);
    gridViewButton_->setToolTip(text("左右同步电子表格网格，支持双击单元格直接编辑与复制合并"));

    summaryViewButton_ = new QToolButton(this);
    summaryViewButton_->setObjectName(QStringLiteral("tableSummaryViewButton"));
    summaryViewButton_->setText(text("摘要"));
    summaryViewButton_->setCheckable(true);
    summaryViewButton_->setProperty("filterPill", true);
    summaryViewButton_->setToolTip(text("切换到经典 11 列差异摘要视图"));

    auto* viewGroup = new QButtonGroup(this);
    viewGroup->setExclusive(true);
    viewGroup->addButton(gridViewButton_, 0);
    viewGroup->addButton(summaryViewButton_, 1);
    connect(viewGroup, &QButtonGroup::idClicked, this, [this](int id) {
        setViewMode(id == 0);
    });

    columnsButton_ = new QToolButton(this);
    columnsButton_->setObjectName(QStringLiteral("tableColumnsButton"));
    columnsButton_->setText(text("列显示"));
    columnsButton_->setProperty("compactAction", true);
    columnsButton_->setToolTip(text("切换显示/隐藏列或恢复默认列顺序（也可右键点击表头）"));
    detailButton_ = new QToolButton(this);
    detailButton_->setObjectName(QStringLiteral("tableDetailButton"));
    detailButton_->setText(text("详情"));
    detailButton_->setCheckable(true);
    detailButton_->setChecked(false);
    detailButton_->setProperty("compactAction", true);
    detailButton_->setToolTip(text("显示或隐藏底部逐列单元格差异对比面板"));

    controls->addButton(gridViewButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(summaryViewButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(columnsButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(detailButton_, ResponsiveCommandBar::WideOnly);
    controls->addAuxiliaryWidget(searchEdit_, ResponsiveCommandBar::WideOnly);
    controls->addAuxiliaryWidget(filterCountLabel_, ResponsiveCommandBar::WideOnly);

    gridView_ = new TableGridView(this);
    viewStack_ = new QStackedWidget(this);
    viewStack_->setObjectName(QStringLiteral("tableViewStack"));
    viewStack_->addWidget(gridView_);
    viewStack_->addWidget(pairedResults_);
    viewStack_->setCurrentIndex(0);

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
    contentSplitter_->addWidget(viewStack_);
    contentSplitter_->addWidget(detailPane_);
    contentSplitter_->setStretchFactor(0, 4);
    contentSplitter_->setStretchFactor(1, 1);

    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(contentSplitter_, 1);
    sessionContentLayout->addWidget(sheetBar_);

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, startAction_},
                             {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_},
                          {QString(), nullptr, rightBrowseAction_},
                          {QString(), nullptr, pasteLeftAction_},
                          {QString(), nullptr, pasteRightAction_},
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
    connect(sheetTabs_, &QTabBar::currentChanged, this, [this](int index) {
        if (!busy() && !restoring_ && index >= 0) selectWorkbookSheet(index);
    });
    connect(mergeModeCombo_, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &TableCompareDialog::notifyInputsChanged);
    connect(formulaModeCombo_, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &TableCompareDialog::notifyInputsChanged);
    connect(sortTemporaryButton_, &QPushButton::clicked, this, &TableCompareDialog::browseTempDir);
    connect(startButton_, &QPushButton::clicked, this, &TableCompareDialog::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &TableCompareDialog::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &TableCompareDialog::exportReport);
    const auto recompareIfLoaded = [this]() {
        notifyInputsChanged();
        if (!busy() && !restoring_
            && (!lastResult_.differences.isEmpty() || !lastResult_.equalRows.isEmpty())
            && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    };
    connect(headerCheck_, &QCheckBox::toggled, this, [this, recompareIfLoaded](bool checked) {
        if (!restoring_) userTouchedHeader_ = true;
        alignColumnsCheck_->setEnabled(checked && !busy());
        if (!checked) alignColumnsCheck_->setChecked(false);
        recompareIfLoaded();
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
            refreshXlsxSheets();
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    for (QCheckBox* check : {alignColumnsCheck_, whitespaceCheck_, caseCheck_}) {
        connect(check, &QCheckBox::toggled, this, [recompareIfLoaded](bool) { recompareIfLoaded(); });
    }
    connect(stopAtMaxCheck_, &QCheckBox::toggled, this, &TableCompareDialog::notifyInputsChanged);
    connect(delimiterCombo_, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, [this, recompareIfLoaded](int) {
                const bool fixedMode = (delimiterCombo_->currentData().toInt() == 0);
                if (fixedWidthsEdit_) fixedWidthsEdit_->setVisible(fixedMode);
                if (autoDetectWidthsBtn_) autoDetectWidthsBtn_->setVisible(fixedMode);
                recompareIfLoaded();
            });
    connect(autoDetectWidthsBtn_, &QPushButton::clicked, this, &TableCompareDialog::autoDetectFixedWidths);
    connect(fixedWidthsEdit_, &QLineEdit::editingFinished, this, [recompareIfLoaded]() { recompareIfLoaded(); });
    connect(pasteLeftAction_, &QAction::triggered, this, [this]() { pasteTableFromClipboard(false, true); });
    connect(pasteRightAction_, &QAction::triggered, this, [this]() { pasteTableFromClipboard(true, true); });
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
        if ((!lastResult_.differences.isEmpty() || !lastResult_.equalRows.isEmpty())
            && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    });
    auto* focusSearchSc = new QShortcut(QKeySequence::Find, this);
    focusSearchSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(focusSearchSc, &QShortcut::activated, this, [this]() {
        if (searchEdit_) {
            searchEdit_->setFocus(Qt::ShortcutFocusReason);
            searchEdit_->selectAll();
        }
    });
    auto* gridPrevSc = new QShortcut(QKeySequence(Qt::Key_F7), gridView_);
    gridPrevSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(gridPrevSc, &QShortcut::activated, gridView_, &TableGridView::selectPreviousDifference);
    auto* gridNextSc = new QShortcut(QKeySequence(Qt::Key_F8), gridView_);
    gridNextSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(gridNextSc, &QShortcut::activated, gridView_, &TableGridView::selectNextDifference);
    connect(searchEdit_, &QLineEdit::textChanged, this, &TableCompareDialog::applySearchFilter);
    connect(columnsButton_, &QToolButton::clicked, this, [this]() {
        showColumnsMenu(columnsButton_->mapToGlobal(QPoint(0, columnsButton_->height())), false, -1);
    });
    connect(detailButton_, &QToolButton::toggled, this, [this](bool) {
        updateCellDetail();
    });
    connect(table_->selectionModel(), &QItemSelectionModel::currentRowChanged,
            this, [this](const QModelIndex& current, const QModelIndex&) {
        if (!syncingViewRow_ && current.isValid()) {
            const auto* diff = model_->differenceAtRow(current.row());
            if (diff) {
                syncingViewRow_ = true;
                const int gRow = findGridRowForDifference(diff->rowA, diff->rowB);
                if (gRow >= 0) gridView_->selectRow(gRow);
                syncingViewRow_ = false;
            }
        }
        updateCellDetail();
    });
    connect(gridView_, &TableGridView::currentRowChanged, this, [this](int visualRow) {
        if (!syncingViewRow_ && visualRow >= 0) {
            const auto* diff = gridView_->differenceAtRow(visualRow);
            if (diff) {
                syncingViewRow_ = true;
                const int sRow = findSummaryRowForDifference(diff->rowA, diff->rowB);
                if (sRow >= 0) pairedResults_->selectRow(sRow);
                syncingViewRow_ = false;
            }
        }
        tableui::syncNavigationBar(gridView_, pairedResults_, gridMode_,
                                   lastResult_.progress.differencesFound, lastResult_.ok);
        updateCellDetail();
    });
    tableui::wireNavigationButtons(this, gridView_, pairedResults_, &gridMode_);
    connect(gridView_, &TableGridView::cellEditRequested, this, &TableCompareDialog::editGridCell);
    connect(gridView_, &TableGridView::fullCellEditRequested, this, &TableCompareDialog::handleGridFullEdit);
    connect(gridView_, &TableGridView::copyCellRequested, this, &TableCompareDialog::copyGridCell);
    connect(gridView_, &TableGridView::copyRowRequested, this, &TableCompareDialog::copyGridRow);
    connect(gridView_, &TableGridView::ignoreColumnRequested, this, [this](int col) {
        ignoreDataColumn(col, true);
    });
    connect(gridView_, &TableGridView::headerMenuRequested,
            this, &TableCompareDialog::showColumnsMenu);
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
    workflowux::installLinkedFontZoom(
        this, {pairedResults_->leftView(), pairedResults_->rightView(),
               gridView_->leftView(), gridView_->rightView()});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                xlsxSheetCombo_, rightSheetCombo_, startButton_, cancelButton_,
                                advancedButton_, exportButton_, gridView_->leftView()});
    refreshXlsxSheets();
    setRunning(false);
}

TableCompareDialog::~TableCompareDialog() { if (taskHost_) taskHost_->cancelAndWait(); }

void TableCompareDialog::setViewMode(bool gridMode)
{
    if (gridMode_ == gridMode && viewStack_->currentIndex() == (gridMode ? 0 : 1)) {
        return;
    }
    gridMode_ = gridMode;
    if (gridViewButton_) gridViewButton_->setChecked(gridMode);
    if (summaryViewButton_) summaryViewButton_->setChecked(!gridMode);
    if (viewStack_) viewStack_->setCurrentIndex(gridMode ? 0 : 1);
    updateFilterCount();
    updateCellDetail();
    notifyInputsChanged();
}

bool TableCompareDialog::busy() const { return taskHost_ && taskHost_->isRunning(); }
void TableCompareDialog::notifyInputsChanged() { if (!restoring_) emit inputsChanged(); }
bool TableCompareDialog::canRecompare() const { return !busy(); }
void TableCompareDialog::recompare() { if (canRecompare()) startCompare(); }
QString TableCompareDialog::inputPath(bool rightSide) const { return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed(); }
void TableCompareDialog::setInputPath(bool rightSide, const QString& path) { if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path); }
void TableCompareDialog::setDropStatus(const QString& message) { statusLabel_->setText(message); }

bool TableCompareDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("表格比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

std::optional<bool> TableCompareDialog::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {gridView_->leftView(), table_, leftEdit_, leftButton_},
        {gridView_->rightView(), pairedResults_->rightView(), rightEdit_, rightButton_});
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

namespace {

enum ColumnKind { AutoKind = 0, TextKind = 1, NumberKind = 2, DateKind = 3 };

QString joinColumns(const QList<int>& columns)
{
    QList<int> sorted = columns;
    std::sort(sorted.begin(), sorted.end());
    QStringList parts;
    for (int col : sorted) parts.append(QString::number(col + 1));
    return parts.join(QLatin1Char(','));
}

int columnFromToken(const QString& token)
{
    bool ok = false;
    const int value = token.section(QLatin1Char(':'), 0, 0).trimmed().toInt(&ok);
    return ok && value > 0 && value <= 4096 ? value - 1 : -1;
}

int ruleKind(const QString& raw, int column)
{
    for (const QString& token : raw.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString part = token.trimmed();
        if (columnFromToken(part) != column) continue;
        const QString kind = part.section(QLatin1Char(':'), 1, 1).trimmed().toLower();
        if (kind == QStringLiteral("text")) return TextKind;
        if (kind == QStringLiteral("number")) return NumberKind;
        if (kind == QStringLiteral("datetime")) return DateKind;
    }
    return AutoKind;
}

QString kindName(int kind)
{
    if (kind == TextKind) return QStringLiteral("text");
    if (kind == NumberKind) return QStringLiteral("number");
    if (kind == DateKind) return QStringLiteral("datetime");
    return QString();
}

} // namespace

bool TableCompareDialog::setDataColumnIgnored(int columnIndex, bool ignored, bool triggerRecompare)
{
    if (busy() || columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> keys;
    QString error;
    if (!parseKeyColumns(&keys, &error)) {
        statusLabel_->setText(error);
        return false;
    }
    if (keyColumnSpin_->value() > 0) keys.prepend(keyColumnSpin_->value() - 1);
    if (ignored && keys.contains(columnIndex)) {
        statusLabel_->setText(text("关键列不能同时设为忽略列。"));
        return false;
    }
    QSet<int> cols;
    if (!parseIgnoredColumns(keys, &cols, &error)) {
        statusLabel_->setText(error);
        return false;
    }
    if (ignored) cols.insert(columnIndex);
    else cols.remove(columnIndex);
    ignoredColumnsEdit_->setText(joinColumns(QList<int>(cols.begin(), cols.end())));
    if (triggerRecompare && canRecompare()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

bool TableCompareDialog::setPrimaryKeyColumn(int columnIndex, bool triggerRecompare)
{
    if (busy() || columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> extra;
    QString error;
    if (!parseKeyColumns(&extra, &error)) {
        statusLabel_->setText(error);
        return false;
    }
    extra.removeAll(columnIndex);
    additionalKeyColumnsEdit_->setText(joinColumns(QList<int>(extra.begin(), extra.end())));
    if (!setDataColumnIgnored(columnIndex, false, false)) return false;
    keyColumnSpin_->setValue(columnIndex + 1);
    if (triggerRecompare && canRecompare()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

bool TableCompareDialog::setAdditionalKeyColumn(int columnIndex, bool enabled, bool triggerRecompare)
{
    if (busy() || columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> extra;
    QString error;
    if (!parseKeyColumns(&extra, &error)) {
        statusLabel_->setText(error);
        return false;
    }
    if (enabled && keyColumnSpin_->value() == columnIndex + 1) {
        statusLabel_->setText(text("该列已是主关键列。"));
        return false;
    }
    if (enabled) {
        if (!setDataColumnIgnored(columnIndex, false, false)) return false;
        if (!extra.contains(columnIndex)) extra.append(columnIndex);
    } else {
        extra.removeAll(columnIndex);
    }
    additionalKeyColumnsEdit_->setText(joinColumns(QList<int>(extra.begin(), extra.end())));
    if (triggerRecompare && canRecompare()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

bool TableCompareDialog::setColumnRuleType(int columnIndex, int kind, bool triggerRecompare)
{
    if (busy() || columnIndex < 0 || columnIndex > 4095
        || kind < AutoKind || kind > DateKind) {
        return false;
    }
    const QStringList raw = columnRulesEdit_->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    QStringList kept;
    QString old;
    for (const QString& token : raw) {
        const QString part = token.trimmed();
        if (part.isEmpty()) continue;
        if (columnFromToken(part) == columnIndex) old = part;
        else kept.append(part);
    }
    if (kind != AutoKind) {
        QString rule = QString::number(columnIndex + 1) + QLatin1Char(':') + kindName(kind);
        const QStringList fields = old.split(QLatin1Char(':'));
        if (fields.size() >= 3) {
            bool ok = false;
            const QString tolerance = fields.at(2).trimmed();
            if (kind == NumberKind && fields.at(1).trimmed().toLower() == QStringLiteral("number")) {
                const double value = tolerance.toDouble(&ok);
                if (ok && value >= 0.0) rule += QLatin1Char(':') + tolerance;
            } else if (kind == DateKind && fields.at(1).trimmed().toLower() == QStringLiteral("datetime")) {
                const qlonglong value = tolerance.toLongLong(&ok);
                if (ok && value >= 0) rule += QLatin1Char(':') + tolerance;
            }
        }
        kept.append(rule);
    }
    if (kept.join(QLatin1Char(';')) != columnRulesEdit_->text().trimmed()) {
        columnRulesEdit_->setText(kept.join(QLatin1Char(';')));
    }
    if (triggerRecompare && canRecompare()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

void TableCompareDialog::showColumnsMenu(const QPoint& globalPos, bool rightPane, int dataColumn)
{
    QMenu menu(this);
    if (gridMode_ && gridView_ && gridView_->dataColumnCount() > 0) {
        const int column = dataColumn >= 0 && dataColumn < gridView_->dataColumnCount() ? dataColumn : -1;
        auto scheduleCompare = [this]() {
            QTimer::singleShot(0, this, [this]() {
                if (canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
                    startCompare();
                }
            });
        };
        if (column >= 0) {
            menu.addAction(gridView_->headerFor(column, rightPane))->setEnabled(false);
            const int primary = keyColumnSpin_->value() - 1;
            QAction* primaryAct = menu.addAction(text("设为主关键列"));
            primaryAct->setCheckable(true);
            primaryAct->setChecked(primary == column);
            connect(primaryAct, &QAction::triggered, this, [this, column, primary, scheduleCompare](bool checked) {
                if (checked == (primary == column)) return;
                if (setPrimaryKeyColumn(column, false)) scheduleCompare();
            });
            QVector<int> extra;
            QString error;
            const bool extraOk = parseKeyColumns(&extra, &error);
            QAction* extraAct = menu.addAction(text("加入附加关键列"));
            extraAct->setCheckable(true);
            extraAct->setEnabled(extraOk);
            extraAct->setChecked(extraOk && extra.contains(column));
            connect(extraAct, &QAction::triggered, this, [this, column, scheduleCompare](bool checked) {
                if (setAdditionalKeyColumn(column, checked, false)) scheduleCompare();
            });
            QSet<int> ignored;
            const bool ignoredOk = parseIgnoredColumns(QVector<int>{}, &ignored, &error);
            QAction* ignoreAct = menu.addAction(text("忽略本列"));
            ignoreAct->setCheckable(true);
            ignoreAct->setEnabled(ignoredOk);
            ignoreAct->setChecked(ignoredOk && ignored.contains(column));
            connect(ignoreAct, &QAction::triggered, this, [this, column, scheduleCompare](bool checked) {
                if (setDataColumnIgnored(column, checked, false)) scheduleCompare();
            });
            QMenu* typeMenu = menu.addMenu(text("列数据类型"));
            auto* group = new QActionGroup(typeMenu);
            group->setExclusive(true);
            const int currentKind = ruleKind(columnRulesEdit_->text(), column);
            const QStringList titles{text("自动识别"), text("文本"), text("数值"), text("日期时间")};
            for (int kind = AutoKind; kind <= DateKind; ++kind) {
                QAction* act = typeMenu->addAction(titles.at(kind));
                act->setCheckable(true);
                act->setChecked(currentKind == kind);
                group->addAction(act);
                connect(act, &QAction::triggered, this, [this, column, kind, scheduleCompare]() {
                    if (ruleKind(columnRulesEdit_->text(), column) == kind) return;
                    if (setColumnRuleType(column, kind, false)) scheduleCompare();
                });
            }
            menu.addSeparator();
        }
        menu.addAction(text("双栏网格显示列"))->setEnabled(false);
        for (int col = 0; col < gridView_->dataColumnCount(); ++col) {
            QAction* act = menu.addAction(gridView_->headerFor(col, rightPane));
            act->setCheckable(true);
            act->setChecked(!gridView_->isColumnHidden(col));
            connect(act, &QAction::toggled, this, [this, col](bool visible) {
                gridView_->setColumnHidden(col, !visible);
            });
        }
        menu.addSeparator();
        QAction* sortAct = menu.addAction(text("按关键列排序后对比"));
        sortAct->setCheckable(true);
        sortAct->setChecked(sortCheck_->isChecked());
        connect(sortAct, &QAction::triggered, this, [this, scheduleCompare](bool checked) {
            if (sortCheck_->isChecked() == checked) return;
            sortCheck_->setChecked(checked);
            scheduleCompare();
        });
        QAction* resetAct = menu.addAction(text("恢复默认列宽与显示"));
        connect(resetAct, &QAction::triggered, this, &TableCompareDialog::resetColumnLayout);
        menu.exec(globalPos);
        return;
    }

    QTableView* view = rightPane ? pairedResults_->rightView() : pairedResults_->leftView();
    const QList<int> columns = rightPane ? QList<int>{2, 4, 6, 8, 10}
                                         : QList<int>{0, 1, 3, 5, 6, 7, 9};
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
