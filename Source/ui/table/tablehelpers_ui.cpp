#include "tablehelpers.h"
#include "apptheme.h"
#include "tablecolumnrulespanel.h"
#include "tablegridview.h"
#include "tableresultmodel.h"

#include "htmltableparser.h"
#include "jsonl_table_adapter.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "sqlite_table_adapter.h"
#include "textcodec.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "xls_table_adapter.h"
#include "xlsx_table_adapter.h"
#include "i18n.h"

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableView>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace tableui {

void buildTableUi(QWidget* page,
                  const QString& leftPath,
                  const QString& rightPath,
                  TableResultModel* model,
                  const workflowux::AppMenus& menus,
                  TableControls* c)
{
    c->leftEdit = new QLineEdit(leftPath, page);
    c->rightEdit = new QLineEdit(rightPath, page);
    c->leftButton = new QPushButton(i18n::tr("浏览..."), page);
    c->rightButton = new QPushButton(i18n::tr("浏览..."), page);
    c->xlsxSheetCombo = new QComboBox(page);
    c->rightSheetCombo = new QComboBox(page);
    c->mergeModeCombo = new QComboBox(page);
    c->formulaModeCombo = new QComboBox(page);
    c->delimiterCombo = new QComboBox(page);
    c->headerCheck = new ToggleSwitch(i18n::tr("首行为表头"), page);
    c->alignColumnsCheck = new ToggleSwitch(i18n::tr("按表头名称对齐列"), page);
    c->keyColumnSpin = new QSpinBox(page);
    c->additionalKeyColumnsEdit = new QLineEdit(page);
    c->whitespaceCheck = new ToggleSwitch(i18n::tr("忽略空白差异"), page);
    c->caseCheck = new ToggleSwitch(i18n::tr("忽略大小写"), page);
    c->ignoredColumnsEdit = new QLineEdit(page);
    c->unimportantColumnsEdit = new QLineEdit(page);
    c->columnMappingEdit = new QLineEdit(page);
    c->columnRulesEdit = new QLineEdit(page);
    c->numericToleranceSpin = new QDoubleSpinBox(page);
    c->numericRelativeToleranceSpin = new QDoubleSpinBox(page);
    c->dateTimeToleranceSpin = new QSpinBox(page);
    c->sortCheck = new ToggleSwitch(i18n::tr("按关键列自动排序对齐"), page);
    c->alignUnsortedCheck = new ToggleSwitch(i18n::tr("无主键智能行对齐"), page);
    c->startButton = new QPushButton(i18n::tr("重新比较"), page);
    c->cancelButton = new QPushButton(i18n::tr("取消"), page);
    c->exportButton = new QPushButton(i18n::tr("导出报告"), page);
    c->allButton = new QToolButton(page);
    c->differencesButton = new QToolButton(page);
    c->sameButton = new QToolButton(page);
    c->ignoreMinorButton = new QToolButton(page);
    c->advancedButton = new QToolButton(page);
    c->formatButton = new QToolButton(page);
    c->swapButton = new QToolButton(page);
    c->startAction = new QAction(i18n::tr("重新比较"), page);
    c->cancelAction = new QAction(i18n::tr("取消"), page);
    c->leftBrowseAction = new QAction(i18n::tr("选择左侧表格..."), page);
    c->rightBrowseAction = new QAction(i18n::tr("选择右侧表格..."), page);
    c->exportAction = new QAction(i18n::tr("导出报告 (CSV / HTML)..."), page);
    c->printPreviewAction = new QAction(i18n::tr("打印预览..."), page);
    c->exportPdfAction = new QAction(i18n::tr("导出 PDF..."), page);
    c->advancedAction = new QAction(i18n::tr("高级规则"), page);
    c->advancedWidget = new QWidget(page);
    c->pairedResults = new PairedResultView(page);

    auto* statusBar = new workflowux::ShellStatus(i18n::tr("请选择左右两个表格文件。"), page);
    c->progressBar = statusBar->progressBar();
    c->statusLabel = statusBar->messageLabel();
    c->sourceInfoLabel = statusBar->addMetric(i18n::tr("来源"), QString());
    c->sourceInfoLabel->setObjectName(QStringLiteral("tableSourceInfo"));
    c->sourceInfoLabel->setMinimumWidth(0);
    c->sourceInfoLabel->setMaximumWidth(680);
    c->sourceInfoLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    if (auto* statusLayout = qobject_cast<QHBoxLayout*>(statusBar->layout())) {
        statusLayout->setStretchFactor(c->sourceInfoLabel, 1);
    }
    c->statusLabel->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Preferred);
    c->printPreviewAction->setObjectName(QStringLiteral("tablePrintPreviewAction"));
    c->exportPdfAction->setObjectName(QStringLiteral("tableExportPdfAction"));

    c->leftEdit->setObjectName(QStringLiteral("tableLeftPath"));
    c->rightEdit->setObjectName(QStringLiteral("tableRightPath"));
    c->leftButton->setObjectName(QStringLiteral("tableLeftBrowse"));
    c->rightButton->setObjectName(QStringLiteral("tableRightBrowse"));
    c->xlsxSheetCombo->setObjectName(QStringLiteral("tableXlsxSheet"));
    c->xlsxSheetCombo->setToolTip(i18n::tr("左侧 XLSX 工作表或 HTML 表格选择；支持与右侧异名表比对。"));
    c->xlsxSheetCombo->setMinimumContentsLength(10);
    c->rightSheetCombo->setObjectName(QStringLiteral("tableRightSheet"));
    c->rightSheetCombo->setToolTip(i18n::tr("右侧 XLSX 工作表或 HTML 表格选择；支持与左侧异名表比对。"));
    c->rightSheetCombo->setMinimumContentsLength(10);
    c->mergeModeCombo->setObjectName(QStringLiteral("tableMergeMode"));
    c->mergeModeCombo->addItem(i18n::tr("合并单元格：展开填充"), 0);
    c->mergeModeCombo->addItem(i18n::tr("合并单元格：仅左上角"), 1);
    c->mergeModeCombo->setCurrentIndex(1);
    c->mergeModeCombo->setToolTip(i18n::tr("XLSX 与 HTML 合并单元格的读取方式。"));
    c->formulaModeCombo->setObjectName(QStringLiteral("tableFormulaMode"));
    c->formulaModeCombo->addItem(i18n::tr("公式：按缓存计算值"), 0);
    c->formulaModeCombo->addItem(i18n::tr("公式：按公式文本"), 1);
    c->formulaModeCombo->setToolTip(i18n::tr("XLSX 公式单元格的比较方式；无缓存值时自动回退公式文本。"));
    c->delimiterCombo->setObjectName(QStringLiteral("tableDelimiter"));
    c->headerCheck->setObjectName(QStringLiteral("tableHasHeader"));
    c->alignColumnsCheck->setObjectName(QStringLiteral("tableAlignColumns"));
    c->keyColumnSpin->setObjectName(QStringLiteral("tableKeyColumn"));
    c->additionalKeyColumnsEdit->setObjectName(QStringLiteral("tableAdditionalKeyColumns"));
    c->whitespaceCheck->setObjectName(QStringLiteral("tableIgnoreWhitespace"));
    c->caseCheck->setObjectName(QStringLiteral("tableIgnoreCase"));
    c->ignoredColumnsEdit->setObjectName(QStringLiteral("tableIgnoredColumns"));
    c->unimportantColumnsEdit->setObjectName(QStringLiteral("tableUnimportantColumns"));
    c->columnMappingEdit->setObjectName(QStringLiteral("tableColumnMapping"));
    c->columnMappingEdit->setMinimumWidth(140);
    c->columnRulesEdit->setObjectName(QStringLiteral("tableColumnRules"));
    c->columnRulesEdit->setMinimumWidth(140);
    c->numericToleranceSpin->setObjectName(QStringLiteral("tableNumericTolerance"));
    c->numericRelativeToleranceSpin->setObjectName(QStringLiteral("tableNumericRelativeTolerance"));
    c->dateTimeToleranceSpin->setObjectName(QStringLiteral("tableDateTimeTolerance"));
    c->sortCheck->setObjectName(QStringLiteral("tableExternalSort"));
    c->alignUnsortedCheck->setObjectName(QStringLiteral("tableAlignUnsortedRows"));
    c->alignUnsortedCheck->setToolTip(i18n::tr("未设置关键列时，按行内容相似度自动对齐插删和乱序行，避免后续整片错位。"));
    c->startButton->setObjectName(QStringLiteral("tableStartButton"));
    c->cancelButton->setObjectName(QStringLiteral("tableCancelButton"));
    c->exportButton->setObjectName(QStringLiteral("tableExportButton"));
    c->progressBar->setObjectName(QStringLiteral("tableProgress"));
    c->statusLabel->setObjectName(QStringLiteral("tableStatus"));
    c->advancedButton->setObjectName(QStringLiteral("tableAdvancedToggle"));
    c->advancedButton->setCheckable(true);
    workflowux::setDisclosureButton(c->advancedButton, false, i18n::tr("规则"));
    c->advancedWidget->setObjectName(QStringLiteral("tableAdvancedOptions"));
    c->pairedResults->setObjectName(QStringLiteral("tablePairedResults"));
    c->pairedResults->setSideTitles(i18n::tr("左侧表格 A"), i18n::tr("右侧表格 B"));
    c->table = c->pairedResults->leftView();
    c->table->setObjectName(QStringLiteral("tableResults"));
    c->pairedResults->rightView()->setObjectName(QStringLiteral("tableRightResults"));
    c->startButton->setProperty("primaryAction", false);
    c->cancelButton->setProperty("dangerAction", true);
    c->statusLabel->setProperty("statusRole", true);
    model->setObjectName(QStringLiteral("tableResultsModel"));
    c->pairedResults->setModel(model);
    c->pairedResults->setVisibleColumns({0, 1, 3, 5, 6, 7, 9}, {2, 4, 6, 8, 10});
    c->pairedResults->persistLayout(QStringLiteral("table"));

    c->delimiterCombo->addItem(i18n::tr("逗号 (, )"), static_cast<int>(','));
    c->delimiterCombo->addItem(i18n::tr("制表符 (Tab)"), static_cast<int>('\t'));
    c->delimiterCombo->addItem(i18n::tr("分号 (; )"), static_cast<int>(';'));
    c->delimiterCombo->addItem(i18n::tr("竖线 (|)"), static_cast<int>('|'));
    c->delimiterCombo->addItem(i18n::tr("固定宽度"), 0);
    c->fixedWidthsEdit = new QLineEdit(page);
    c->fixedWidthsEdit->setObjectName(QStringLiteral("tableFixedWidthsEdit"));
    c->fixedWidthsEdit->setPlaceholderText(i18n::tr("列宽如 10,16,12（留空自动探测）"));
    c->fixedWidthsEdit->setToolTip(i18n::tr("以逗号或空格分隔每列字符宽度；留空时自动按空白列探测。"));
    c->fixedWidthsEdit->setMaximumWidth(200);
    c->fixedWidthsEdit->setVisible(false);
    c->autoDetectWidthsBtn = new QPushButton(i18n::tr("自动探测列宽"), page);
    c->autoDetectWidthsBtn->setObjectName(QStringLiteral("tableAutoDetectWidthsBtn"));
    c->autoDetectWidthsBtn->setVisible(false);
    c->pasteLeftAction = new QAction(i18n::tr("从剪贴板粘贴为左侧表格"), page);
    c->pasteLeftAction->setObjectName(QStringLiteral("tablePasteLeftAction"));
    c->pasteLeftAction->setIcon(apptheme::icon(apptheme::IconId::Clipboard));
    c->pasteRightAction = new QAction(i18n::tr("从剪贴板粘贴为右侧表格"), page);
    c->pasteRightAction->setObjectName(QStringLiteral("tablePasteRightAction"));
    c->pasteRightAction->setIcon(apptheme::icon(apptheme::IconId::Clipboard));
    c->headerCheck->setChecked(true);
    c->keyColumnSpin->setRange(0, 4096);
    c->keyColumnSpin->setSpecialValueText(i18n::tr("按行顺序"));
    c->keyColumnSpin->setValue(0);
    c->keyColumnSpin->setToolTip(i18n::tr("从 1 开始的关键列编号；按行顺序表示不按关键列重同步。"));
    c->additionalKeyColumnsEdit->setPlaceholderText(i18n::tr("例如 2,3"));
    c->additionalKeyColumnsEdit->setMaximumWidth(100);
    c->ignoredColumnsEdit->setPlaceholderText(i18n::tr("例如 3,5,8"));
    c->ignoredColumnsEdit->setMaximumWidth(120);
    c->unimportantColumnsEdit->setPlaceholderText(i18n::tr("例如 4,6"));
    c->unimportantColumnsEdit->setToolTip(i18n::tr("不重要列（从 1 开始，逗号分隔）：保留在网格展示与对比，仅这些列有差异的行标记为次要差异"));
    c->unimportantColumnsEdit->setMaximumWidth(120);
    c->columnMappingEdit->setPlaceholderText(i18n::tr("跨名列映射，如 price=amount; uid=id"));
    c->columnMappingEdit->setToolTip(i18n::tr("按表头对齐时将左侧列名映射到右侧不同列名（分号分隔）"));
    c->columnMappingEdit->setMaximumWidth(200);
    c->columnRulesEdit->setPlaceholderText(i18n::tr("单列规则，如 2:number:0.01; 3:text"));
    c->columnRulesEdit->setToolTip(i18n::tr("为指定列（1起始）设置独立类型与容差：列号:text|number|datetime[:容差]"));
    c->columnRulesEdit->setMaximumWidth(200);
    c->numericToleranceSpin->setRange(0.0, 1.0e12);
    c->numericToleranceSpin->setDecimals(8);
    c->numericToleranceSpin->setSingleStep(0.0001);
    c->numericToleranceSpin->setValue(0.0);
    c->numericToleranceSpin->setToolTip(i18n::tr("数值绝对容差（|A - B| ≤ 容差），例如 0.000001 避免浮点尾差误报红。"));
    c->numericRelativeToleranceSpin->setRange(0.0, 1.0e6);
    c->numericRelativeToleranceSpin->setDecimals(8);
    c->numericRelativeToleranceSpin->setSingleStep(0.000001);
    c->numericRelativeToleranceSpin->setValue(0.0);
    c->numericRelativeToleranceSpin->setToolTip(i18n::tr("数值相对误差容差比例（|A - B| ≤ 相对容差 × max(|A|, |B|)），例如 0.000001 表示 1e-6 相对误差。"));
    c->dateTimeToleranceSpin->setRange(0, 315360000);
    c->dateTimeToleranceSpin->setValue(0);
    c->progressBar->setRange(0, 1000);
    c->progressBar->setValue(0);

    auto* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    auto* leftBadge = new QLabel(i18n::tr("A"), page);
    auto* rightBadge = new QLabel(i18n::tr("B"), page);
    leftBadge->setObjectName(QStringLiteral("tableLeftPathSideBadge"));
    rightBadge->setObjectName(QStringLiteral("tableRightPathSideBadge"));
    leftBadge->setAlignment(Qt::AlignCenter);
    rightBadge->setAlignment(Qt::AlignCenter);
    leftBadge->setToolTip(i18n::tr("左侧表格 A"));
    rightBadge->setToolTip(i18n::tr("右侧表格 B"));
    workflowux::configurePathField(leftBadge, c->leftEdit, c->leftButton, i18n::tr("左侧表格路径"));
    workflowux::configurePathField(rightBadge, c->rightEdit, c->rightButton, i18n::tr("右侧表格路径"));
    paths->addWidget(leftBadge, 0, 0);
    paths->addWidget(c->leftEdit, 0, 1);
    paths->addWidget(c->leftButton, 0, 2);
    paths->addWidget(rightBadge, 0, 3);
    paths->addWidget(c->rightEdit, 0, 4);
    paths->addWidget(c->rightButton, 0, 5);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    auto* pathsWidget = new QWidget(page);
    pathsWidget->setLayout(paths);

    c->sheetBar = new QWidget(page);
    c->sheetBar->setObjectName(QStringLiteral("tableSheetBar"));
    c->sheetTabs = new QTabBar(c->sheetBar);
    c->sheetTabs->setObjectName(QStringLiteral("tableSheetTabs"));
    c->sheetTabs->setExpanding(false);
    c->sheetTabs->setDrawBase(false);
    c->sheetTabs->setElideMode(Qt::ElideRight);
    c->sheetTabs->setIconSize(QSize(10, 10));
    auto* sheetLayout = new QHBoxLayout(c->sheetBar);
    sheetLayout->setContentsMargins(6, 2, 6, 2);
    sheetLayout->setSpacing(6);
    c->xlsxSheetLabel = new QLabel(i18n::tr("左侧工作表"), c->sheetBar);
    c->xlsxSheetLabel->setObjectName(QStringLiteral("tableXlsxSheetLabel"));
    c->rightSheetLabel = new QLabel(i18n::tr("右侧工作表"), c->sheetBar);
    c->rightSheetLabel->setObjectName(QStringLiteral("tableRightSheetLabel"));
    sheetLayout->addWidget(c->xlsxSheetLabel);
    sheetLayout->addWidget(c->xlsxSheetCombo, 1);
    sheetLayout->addSpacing(8);
    sheetLayout->addWidget(c->rightSheetLabel);
    sheetLayout->addWidget(c->rightSheetCombo, 1);
    sheetLayout->addWidget(c->sheetTabs, 1);
    c->sheetBar->setVisible(false);

    auto* controls = new ResponsiveCommandBar(QStringLiteral("tableCommandBar"), page);
    controls->setProperty("responsiveCompactWidth", 860);
    controls->setProperty("responsiveWideWidth", 1020);
    for (const auto& cmd : QList<QPair<QToolButton*, QPair<QString, QString>>>{
             {c->allButton, {QStringLiteral("tableAllButton"), i18n::tr("全部")}},
             {c->differencesButton, {QStringLiteral("tableDifferencesButton"), i18n::tr("仅差异")}},
             {c->sameButton, {QStringLiteral("tableSameButton"), i18n::tr("相同")}},
             {c->ignoreMinorButton, {QStringLiteral("tableIgnoreMinorButton"), i18n::tr("忽略次要")}},
             {c->formatButton, {QStringLiteral("tableFormatButton"), i18n::tr("格式")}},
             {c->swapButton, {QStringLiteral("tableSwapButton"), i18n::tr("交换")}}}) {
        cmd.first->setObjectName(cmd.second.first);
        cmd.first->setText(cmd.second.second);
        cmd.first->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    for (QToolButton* pill : {c->allButton, c->differencesButton, c->sameButton, c->ignoreMinorButton}) {
        pill->setCheckable(true);
        pill->setProperty("filterPill", true);
    }
    c->allButton->setChecked(true);
    c->allButton->setToolTip(i18n::tr("显示保留的全部行（差异行与相同行）"));
    c->differencesButton->setToolTip(i18n::tr("仅显示存在差异的行"));
    c->sameButton->setToolTip(i18n::tr("仅显示内容相同的行"));
    c->ignoreMinorButton->setToolTip(i18n::tr("忽略不重要差异：开启后仅不重要列有差异的行不计入差异过滤，且不隐藏列内容"));
    c->allButton->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    c->differencesButton->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    c->sameButton->setIcon(apptheme::icon(apptheme::IconId::FilterSame));
    c->ignoreMinorButton->setIcon(apptheme::icon(apptheme::IconId::FilterMinor));
    c->formatButton->setIcon(apptheme::icon(apptheme::IconId::Format));
    c->swapButton->setIcon(apptheme::icon(apptheme::IconId::Swap));
    c->startButton->setIcon(apptheme::icon(apptheme::IconId::Reload));
    c->cancelButton->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    c->exportButton->setIcon(apptheme::icon(apptheme::IconId::Save));
    for (QAbstractButton* btn : {static_cast<QAbstractButton*>(c->allButton),
                                 static_cast<QAbstractButton*>(c->differencesButton),
                                 static_cast<QAbstractButton*>(c->sameButton),
                                 static_cast<QAbstractButton*>(c->ignoreMinorButton),
                                 static_cast<QAbstractButton*>(c->formatButton),
                                 static_cast<QAbstractButton*>(c->swapButton),
                                 static_cast<QAbstractButton*>(c->startButton),
                                 static_cast<QAbstractButton*>(c->cancelButton),
                                 static_cast<QAbstractButton*>(c->exportButton)}) {
        btn->setIconSize(QSize(14, 14));
    }
    auto* filterSeg = new SegmentedGroup(page);
    filterSeg->setObjectName(QStringLiteral("tableFilterSegment"));
    filterSeg->setButtons({c->allButton, c->differencesButton, c->sameButton});
    controls->addWidget(filterSeg);
    controls->addButton(c->ignoreMinorButton, ResponsiveCommandBar::Secondary);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(c->advancedButton, ResponsiveCommandBar::Essential, i18n::tr("规则"));
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    c->pairedResults->attachNav(controls);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(c->startButton, ResponsiveCommandBar::Essential, i18n::tr("重新比较"));
    controls->addButton(c->cancelButton, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(c->startButton, c->cancelButton, false);
    // Low-frequency table commands live in the "更多" overflow menu and menus/header context menu.
    controls->addButton(c->formatButton, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(c->swapButton, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(c->exportButton, ResponsiveCommandBar::OverflowOnly);
    workflowux::setShellAction(c->allButton, workflowux::ShellAll);
    workflowux::setShellAction(c->differencesButton, workflowux::ShellDifferences);
    workflowux::setShellAction(c->sameButton, workflowux::ShellSame);
    workflowux::setShellAction(c->swapButton, workflowux::ShellSwap);
    workflowux::setShellAction(c->startButton, workflowux::ShellReload);

    const auto makeRow = [](const QList<QWidget*>& ws) {
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(8);
        for (QWidget* x : ws) l->addWidget(x);
        l->addStretch(1);
        return w;
    };
    c->rulesDialog = new SessionRulesDialog(i18n::tr("表格比较规则"), page);
    c->rulesDialog->setObjectName(QStringLiteral("tableRulesDialog"));

    auto* t1Lay = new QVBoxLayout(c->advancedWidget);
    t1Lay->setContentsMargins(0, 0, 0, 0);
    t1Lay->setSpacing(10);
    t1Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("分隔符与表头"), {
        makeRow({new QLabel(i18n::tr("分隔符")), c->delimiterCombo, c->fixedWidthsEdit, c->autoDetectWidthsBtn}),
        makeRow({c->headerCheck, c->alignColumnsCheck})
    }, c->advancedWidget));
    TableColumnRulesPanel::BackingControls colBacking;
    colBacking.keyColumnSpin = c->keyColumnSpin;
    colBacking.additionalKeyColumnsEdit = c->additionalKeyColumnsEdit;
    colBacking.ignoredColumnsEdit = c->ignoredColumnsEdit;
    colBacking.unimportantColumnsEdit = c->unimportantColumnsEdit;
    colBacking.columnMappingEdit = c->columnMappingEdit;
    colBacking.columnRulesEdit = c->columnRulesEdit;
    c->columnRulesPanel = new TableColumnRulesPanel(colBacking, c->rulesDialog);
    t1Lay->addWidget(c->columnRulesPanel, 1);
    c->rulesDialog->addTab(i18n::tr("结构与列"), c->advancedWidget);

    auto* t2 = new QWidget(c->rulesDialog);
    auto* t2Lay = new QVBoxLayout(t2);
    t2Lay->setContentsMargins(0, 0, 0, 0);
    t2Lay->setSpacing(10);
    t2Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("比对与容差"), {
        makeRow({c->whitespaceCheck, c->caseCheck}),
        makeRow({new QLabel(i18n::tr("绝对数值容差")), c->numericToleranceSpin, new QLabel(i18n::tr("相对浮点容差")), c->numericRelativeToleranceSpin}),
        makeRow({new QLabel(i18n::tr("日期时间容差（秒）")), c->dateTimeToleranceSpin})
    }, t2));
    c->rulesDialog->addTab(i18n::tr("比较与容差"), t2);

    auto* t3 = new QWidget(c->rulesDialog);
    auto* t3Lay = new QVBoxLayout(t3);
    t3Lay->setContentsMargins(0, 0, 0, 0);
    t3Lay->setSpacing(10);
    t3Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("工作簿与行排序"), {
        makeRow({c->mergeModeCombo, c->formulaModeCombo}),
        makeRow({c->alignUnsortedCheck, c->sortCheck})
    }, t3));
    c->rulesDialog->addTab(i18n::tr("排序与工作簿"), t3);

    c->sessionAdvancedRow = new QWidget(page);
    c->sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    c->sessionAdvancedRow->setVisible(false);

    for (QTableView* view : {c->pairedResults->leftView(), c->pairedResults->rightView()}) {
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        view->horizontalHeader()->setSectionsMovable(true);
        view->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, 64);
        for (int col = 1; col <= 6; ++col) view->setColumnWidth(col, 112);
        view->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Interactive);
        view->horizontalHeader()->setSectionResizeMode(8, QHeaderView::Interactive);
        view->setColumnWidth(7, 120);
        view->setColumnWidth(8, 120);
        view->horizontalHeader()->setSectionResizeMode(9, QHeaderView::Fixed);
        view->horizontalHeader()->setSectionResizeMode(10, QHeaderView::Fixed);
        view->setColumnWidth(9, 72);
        view->setColumnWidth(10, 72);
    }

    c->searchEdit = new QLineEdit(page);
    c->searchEdit->setObjectName(QStringLiteral("tableSearchEdit"));
    c->searchEdit->setPlaceholderText(i18n::tr("过滤键或字段值..."));
    c->searchEdit->setClearButtonEnabled(true);
    c->searchEdit->setMinimumWidth(72);
    c->searchEdit->setMaximumWidth(164);
    c->filterCountLabel = new QLabel(i18n::tr("0 / 0"), page);
    c->filterCountLabel->setObjectName(QStringLiteral("tableFilterCount"));

    c->gridViewButton = new QToolButton(page);
    c->gridViewButton->setObjectName(QStringLiteral("tableGridViewButton"));
    c->gridViewButton->setText(i18n::tr("网格"));
    c->gridViewButton->setCheckable(true);
    c->gridViewButton->setChecked(true);
    c->gridViewButton->setProperty("filterPill", true);
    c->gridViewButton->setToolTip(i18n::tr("左右同步电子表格网格，支持双击单元格直接编辑与复制合并"));
    c->summaryViewButton = new QToolButton(page);
    c->summaryViewButton->setObjectName(QStringLiteral("tableSummaryViewButton"));
    c->summaryViewButton->setText(i18n::tr("摘要"));
    c->summaryViewButton->setCheckable(true);
    c->summaryViewButton->setProperty("filterPill", true);
    c->summaryViewButton->setToolTip(i18n::tr("切换到经典 11 列差异摘要视图"));
    c->columnsButton = new QToolButton(page);
    c->columnsButton->setObjectName(QStringLiteral("tableColumnsButton"));
    c->columnsButton->setText(i18n::tr("列显示"));
    c->columnsButton->setProperty("compactAction", true);
    c->columnsButton->setToolTip(i18n::tr("切换显示/隐藏列或恢复默认列顺序（也可右键点击表头）"));
    c->detailButton = new QToolButton(page);
    c->detailButton->setObjectName(QStringLiteral("tableDetailButton"));
    c->detailButton->setText(i18n::tr("详情"));
    c->detailButton->setCheckable(true);
    c->detailButton->setChecked(false);
    c->detailButton->setProperty("compactAction", true);
    c->detailButton->setToolTip(i18n::tr("显示或隐藏底部逐列单元格差异对比面板"));
    auto* viewSeg = new SegmentedGroup(page);
    viewSeg->setObjectName(QStringLiteral("tableViewSegment"));
    viewSeg->setButtons({c->gridViewButton, c->summaryViewButton});
    controls->addAuxiliaryWidget(viewSeg, ResponsiveCommandBar::Secondary);
    controls->addButton(c->columnsButton, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(c->detailButton, ResponsiveCommandBar::OverflowOnly);
    controls->addAuxiliaryWidget(c->searchEdit, ResponsiveCommandBar::Essential);
    controls->addAuxiliaryWidget(c->filterCountLabel, ResponsiveCommandBar::WideOnly);

    c->gridView = new TableGridView(page);
    c->viewStack = new QStackedWidget(page);
    c->viewStack->setObjectName(QStringLiteral("tableViewStack"));
    c->viewStack->addWidget(c->gridView);
    c->viewStack->addWidget(c->pairedResults);
    c->viewStack->setCurrentIndex(0);

    c->detailPane = new QFrame(page);
    c->detailPane->setObjectName(QStringLiteral("tableCellDetailPane"));
    c->detailPane->setProperty("surfacePane", true);
    auto* detailLayout = new QVBoxLayout(c->detailPane);
    detailLayout->setContentsMargins(8, 4, 8, 6);
    detailLayout->setSpacing(4);
    auto* detailHeaderRow = new QHBoxLayout;
    detailHeaderRow->setContentsMargins(0, 0, 0, 0);
    detailHeaderRow->setSpacing(6);
    c->detailTitleLabel = new QLabel(i18n::tr("单元格详情：选择一行查看逐列差异"), c->detailPane);
    c->detailTitleLabel->setObjectName(QStringLiteral("tableCellDetailTitle"));
    c->detailTitleLabel->setProperty("paneHeader", true);
    auto* detailCloseBtn = new QToolButton(c->detailPane);
    detailCloseBtn->setObjectName(QStringLiteral("tableCellDetailCloseButton"));
    detailCloseBtn->setAutoRaise(true);
    detailCloseBtn->setProperty("compactAction", true);
    detailCloseBtn->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    detailCloseBtn->setIconSize(QSize(12, 12));
    detailCloseBtn->setToolTip(i18n::tr("隐藏单元格详情面板"));
    detailHeaderRow->addWidget(c->detailTitleLabel, 1);
    detailHeaderRow->addWidget(detailCloseBtn);
    c->detailTree = new QTreeWidget(c->detailPane);
    c->detailTree->setObjectName(QStringLiteral("tableCellDetailTree"));
    c->detailTree->setColumnCount(4);
    c->detailTree->setHeaderLabels({i18n::tr("列"), i18n::tr("左侧 A 值"), i18n::tr("右侧 B 值"), i18n::tr("差异说明")});
    c->detailTree->setRootIsDecorated(false);
    c->detailTree->setAlternatingRowColors(true);
    c->detailTree->setUniformRowHeights(true);
    c->detailTree->setSelectionMode(QAbstractItemView::SingleSelection);
    c->detailTree->setContextMenuPolicy(Qt::CustomContextMenu);
    c->detailTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    c->detailTree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    c->detailTree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    c->detailTree->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    detailLayout->addLayout(detailHeaderRow);
    detailLayout->addWidget(c->detailTree, 1);

    c->detailPanelAction = workflowux::registerOptionalPanel(
        page, c->detailPane, i18n::tr("单元格详情面板"),
        QStringLiteral("table/showDetailPanel"), false, c->detailButton, detailCloseBtn);

    c->saveEditsAction = new QAction(i18n::tr("保存修改"), page);
    c->undoEditAction = new QAction(i18n::tr("撤销单元格修改"), page);
    c->redoEditAction = new QAction(i18n::tr("重做单元格修改"), page);
    c->findAction = new QAction(i18n::tr("查找过滤 (Ctrl+F)"), page);
    c->prevDiffAction = new QAction(i18n::tr("上一处差异 (F7)"), page);
    c->nextDiffAction = new QAction(i18n::tr("下一处差异 (F8)"), page);
    c->columnsAction = new QAction(i18n::tr("列显示与规则..."), page);
    c->freezeKeyColsAction = new QAction(i18n::tr("冻结关键列"), page);
    c->freezeKeyColsAction->setCheckable(true);
    c->overviewBarAction = new QAction(i18n::tr("差异概览条"), page);
    c->overviewBarAction->setCheckable(true);
    c->overviewBarAction->setChecked(true);
    c->gridViewAction = new QAction(i18n::tr("网格视图"), page);
    c->gridViewAction->setCheckable(true);
    c->gridViewAction->setChecked(true);
    c->summaryViewAction = new QAction(i18n::tr("摘要视图"), page);
    c->summaryViewAction->setCheckable(true);

    c->contentSplitter = new QSplitter(Qt::Vertical, page);
    c->contentSplitter->setObjectName(QStringLiteral("tableContentSplitter"));
    c->contentSplitter->setChildrenCollapsible(false);
    c->contentSplitter->addWidget(c->viewStack);
    c->contentSplitter->addWidget(c->detailPane);
    c->contentSplitter->setStretchFactor(0, 4);
    c->contentSplitter->setStretchFactor(1, 1);

    auto* sessionContent = new QWidget(page);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* contentLayout = new QVBoxLayout(sessionContent);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    contentLayout->addWidget(c->contentSplitter, 1);
    contentLayout->addWidget(c->sheetBar);

    auto* header = new workflowux::CompareShellHeader(controls, pathsWidget, page);
    header->addExtension(c->sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(header, sessionContent, statusBar, page);

    workflowux::SessionShellCommands cmds;
    cmds.session = {{QString(), nullptr, c->startAction}, {QString(), nullptr, c->cancelAction}};
    cmds.file = {{QString(), nullptr, c->leftBrowseAction}, {QString(), nullptr, c->rightBrowseAction},
                 {QString(), nullptr, c->pasteLeftAction}, {QString(), nullptr, c->pasteRightAction},
                 {QString(), nullptr, c->exportAction}, {QString(), nullptr, c->printPreviewAction},
                 {QString(), nullptr, c->exportPdfAction}};
    cmds.edit = {{i18n::tr("复制单元格 →"), c->gridView->copyCellLtoRButton(), nullptr},
                 {i18n::tr("← 复制单元格"), c->gridView->copyCellRtoLButton(), nullptr},
                 {i18n::tr("复制整行 →"), c->gridView->copyRowLtoRButton(), nullptr},
                 {i18n::tr("← 复制整行"), c->gridView->copyRowRtoLButton(), nullptr},
                 {QString(), nullptr, c->saveEditsAction},
                 {QString(), nullptr, c->undoEditAction},
                 {QString(), nullptr, c->redoEditAction}};
    cmds.search = {{QString(), nullptr, c->findAction},
                   {QString(), nullptr, c->prevDiffAction},
                   {QString(), nullptr, c->nextDiffAction}};
    cmds.view = {{QString(), nullptr, c->gridViewAction},
                 {QString(), nullptr, c->summaryViewAction},
                 {QString(), nullptr, c->detailPanelAction},
                 {QString(), nullptr, c->columnsAction},
                 {QString(), nullptr, c->freezeKeyColsAction},
                 {QString(), nullptr, c->overviewBarAction}};
    cmds.tools = {{QString(), nullptr, c->advancedAction}};

    auto* root = new QVBoxLayout(page);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    workflowux::installSessionShell(static_cast<QVBoxLayout*>(shell->layout()), shell,
                                    i18n::tr("CSV / TSV / HTML / XLSX 表格比较"), cmds, menus);
    root->addWidget(shell, 1);
}

void applyTableRunningState(TableControls* c, bool running, bool canPrint)
{
    c->leftEdit->setEnabled(!running);
    c->rightEdit->setEnabled(!running);
    c->leftButton->setEnabled(!running);
    c->rightButton->setEnabled(!running);
    c->xlsxSheetCombo->setEnabled(!running && c->xlsxSheetCombo->currentData().isValid());
    c->rightSheetCombo->setEnabled(!running && c->rightSheetCombo->currentData().isValid());
    c->mergeModeCombo->setEnabled(!running);
    c->formulaModeCombo->setEnabled(!running);
    c->delimiterCombo->setEnabled(!running);
    c->headerCheck->setEnabled(!running);
    c->alignColumnsCheck->setEnabled(!running && c->headerCheck->isChecked());
    c->keyColumnSpin->setEnabled(!running);
    c->additionalKeyColumnsEdit->setEnabled(!running);
    c->whitespaceCheck->setEnabled(!running);
    c->caseCheck->setEnabled(!running);
    c->ignoredColumnsEdit->setEnabled(!running);
    if (c->unimportantColumnsEdit) c->unimportantColumnsEdit->setEnabled(!running);
    c->columnMappingEdit->setEnabled(!running);
    c->columnRulesEdit->setEnabled(!running);
    if (c->columnRulesPanel) c->columnRulesPanel->setControlsEnabled(!running);
    c->numericToleranceSpin->setEnabled(!running);
    if (c->numericRelativeToleranceSpin) c->numericRelativeToleranceSpin->setEnabled(!running);
    c->dateTimeToleranceSpin->setEnabled(!running);
    const bool hasKey = c->keyColumnSpin->value() > 0 || !c->additionalKeyColumnsEdit->text().trimmed().isEmpty();
    c->sortCheck->setEnabled(!running && hasKey);
    if (c->alignUnsortedCheck) c->alignUnsortedCheck->setEnabled(!running && !hasKey);
    if (c->ignoreMinorButton) c->ignoreMinorButton->setEnabled(!running);
    c->advancedButton->setEnabled(!running);
    c->formatButton->setEnabled(!running);
    c->swapButton->setEnabled(!running);
    c->startButton->setEnabled(!running);
    workflowux::bindReloadCancelSlot(c->startButton, c->cancelButton, running);
    c->startAction->setEnabled(!running);
    c->cancelAction->setEnabled(running);
    c->leftBrowseAction->setEnabled(!running);
    c->rightBrowseAction->setEnabled(!running);
    c->advancedAction->setEnabled(!running);
    if (c->gridView) c->gridView->setBusy(running);
    c->exportButton->setEnabled(canPrint);
    c->exportAction->setEnabled(canPrint);
    if (c->printPreviewAction) c->printPreviewAction->setEnabled(canPrint);
    if (c->exportPdfAction) c->exportPdfAction->setEnabled(canPrint);
}

} // namespace tableui
