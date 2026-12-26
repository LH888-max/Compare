#include "sessionrulesdialog.h"
#include "tablecomparepage.h"
#include "apptheme.h"
#include "asynctaskhost.h"
#include "formatregistry.h"
#include "htmltableparser.h"
#include "pairedresultview.h"
#include "sqlite_table_adapter.h"
#include "tableadapter.h"
#include "tablefixedwidth.h"
#include "tablegridview.h"
#include "tableresultmodel.h"
#include "xlsx_table_adapter.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include <algorithm>
#include <memory>

using tableui::text;

TableComparePage::TableComparePage(const QString& leftPath,
                                       const QString& rightPath,
                                       QWidget* parent,
                                       const workflowux::AppMenus& menus)
    : QWidget(parent),
      model_(new TableResultModel(&lastResult_.differences, &lastResult_.equalRows, this)),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      sheets_(new TableSheetCoordinator(this)),
      editor_(new TableEditAndExportController(this))
{
    qRegisterMetaType<tablecompare::TableCompareResult>("tablecompare::TableCompareResult");
    qRegisterMetaType<tablecompare::TableProgress>("tablecompare::TableProgress");
    setWindowTitle(text("CSV / TSV / HTML / XLSX 表格比较"));
    resize(1280, 760);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    tableui::buildTableUi(this, leftPath, rightPath, model_, menus, &ui_);
    wireSignals();
    workflowux::configureExport(ui_.exportButton, text("当前表格差异及完整比较结果"));
    workflowux::installStandardShortcuts(this, ui_.startButton, ui_.cancelButton);
    workflowux::installLinkedFontZoom(
        this, {ui_.pairedResults->leftView(), ui_.pairedResults->rightView(),
               ui_.gridView->leftView(), ui_.gridView->rightView()});
    workflowux::setTabSequence({ui_.leftEdit, ui_.leftButton, ui_.rightEdit, ui_.rightButton,
                                ui_.xlsxSheetCombo, ui_.rightSheetCombo, ui_.startButton, ui_.cancelButton,
                                ui_.advancedButton, ui_.exportButton, ui_.gridView->leftView()});
    refreshXlsxSheets();
    setRunning(false);
}

TableComparePage::~TableComparePage()
{
    if (taskHost_) taskHost_->cancelAndWait();
}

void TableComparePage::wireSignals()
{
    connect(ui_.startAction, &QAction::triggered, this, &TableComparePage::startCompare);
    connect(ui_.cancelAction, &QAction::triggered, this, &TableComparePage::cancelCompare);
    connect(ui_.leftBrowseAction, &QAction::triggered, this, &TableComparePage::browseLeft);
    connect(ui_.rightBrowseAction, &QAction::triggered, this, &TableComparePage::browseRight);
    connect(ui_.exportAction, &QAction::triggered, this, &TableComparePage::exportReport);
    connect(ui_.printPreviewAction, &QAction::triggered, this, &TableComparePage::printPreview);
    connect(ui_.exportPdfAction, &QAction::triggered, this, &TableComparePage::promptExportPdf);
    connect(ui_.advancedAction, &QAction::triggered, ui_.advancedButton, &QToolButton::click);

    auto* filterGroup = new QButtonGroup(this);
    filterGroup->setExclusive(true);
    filterGroup->addButton(ui_.allButton, 0);
    filterGroup->addButton(ui_.differencesButton, 1);
    filterGroup->addButton(ui_.sameButton, 2);
    connect(filterGroup, &QButtonGroup::idClicked, this, &TableComparePage::applyFilter);
    if (ui_.ignoreMinorButton) connect(ui_.ignoreMinorButton, &QToolButton::toggled, this, &TableComparePage::setIgnoreMinorDifferences);

    auto* viewGroup = new QButtonGroup(this);
    viewGroup->setExclusive(true);
    viewGroup->addButton(ui_.gridViewButton, 0);
    viewGroup->addButton(ui_.summaryViewButton, 1);
    connect(viewGroup, &QButtonGroup::idClicked, this, [this](int id) { setViewMode(id == 0); });

    connect(ui_.pairedResults->leftView()->horizontalHeader(), &QHeaderView::customContextMenuRequested,
            this, [this](const QPoint& pos) {
        showColumnsMenu(ui_.pairedResults->leftView()->horizontalHeader()->mapToGlobal(pos), false, -1);
    });
    connect(ui_.pairedResults->rightView()->horizontalHeader(), &QHeaderView::customContextMenuRequested,
            this, [this](const QPoint& pos) {
        showColumnsMenu(ui_.pairedResults->rightView()->horizontalHeader()->mapToGlobal(pos), true, -1);
    });
    connect(ui_.leftButton, &QPushButton::clicked, this, &TableComparePage::browseLeft);
    connect(ui_.rightButton, &QPushButton::clicked, this, &TableComparePage::browseRight);
    const auto triggerSheetRecompare = [this]() {
        notifyInputsChanged();
        if (!busy() && !restoring_ && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    };
    connect(ui_.xlsxSheetCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, triggerSheetRecompare);
    connect(ui_.rightSheetCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, triggerSheetRecompare);
    connect(ui_.sheetTabs, &QTabBar::currentChanged, this, [this](int index) {
        if (!busy() && !restoring_ && index >= 0) selectWorkbookSheet(index);
    });
    connect(ui_.mergeModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &TableComparePage::notifyInputsChanged);
    connect(ui_.formulaModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &TableComparePage::notifyInputsChanged);
    connect(ui_.sortTemporaryButton, &QPushButton::clicked, this, &TableComparePage::browseTempDir);
    connect(ui_.startButton, &QPushButton::clicked, this, &TableComparePage::startCompare);
    connect(ui_.cancelButton, &QPushButton::clicked, this, &TableComparePage::cancelCompare);
    connect(ui_.exportButton, &QPushButton::clicked, this, &TableComparePage::exportReport);
    const auto recompareIfLoaded = [this]() {
        notifyInputsChanged();
        if (!busy() && !restoring_ && (!lastResult_.differences.isEmpty() || !lastResult_.equalRows.isEmpty())
            && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    };
    connect(ui_.headerCheck, &QCheckBox::toggled, this, [this, recompareIfLoaded](bool checked) {
        if (!restoring_) sheets_->setUserTouchedHeader(true);
        ui_.alignColumnsCheck->setEnabled(checked && !busy());
        if (!checked) ui_.alignColumnsCheck->setChecked(false);
        recompareIfLoaded();
    });
    connect(ui_.keyColumnSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this]() { updateSortControls(); notifyInputsChanged(); });
    connect(ui_.additionalKeyColumnsEdit, &QLineEdit::textChanged, this, [this]() { updateSortControls(); notifyInputsChanged(); });
    connect(ui_.sortCheck, &QCheckBox::toggled, this, [this]() { updateSortControls(); notifyInputsChanged(); });
    for (QLineEdit* edit : {ui_.leftEdit, ui_.rightEdit, ui_.ignoredColumnsEdit, ui_.unimportantColumnsEdit, ui_.columnMappingEdit, ui_.columnRulesEdit, ui_.sortTemporaryEdit}) {
        if (edit) connect(edit, &QLineEdit::textChanged, this, &TableComparePage::notifyInputsChanged);
    }
    for (QLineEdit* edit : {ui_.leftEdit, ui_.rightEdit}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            refreshXlsxSheets();
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    for (QCheckBox* check : {ui_.alignColumnsCheck, ui_.whitespaceCheck, ui_.caseCheck, ui_.alignUnsortedCheck}) {
        if (check) connect(check, &QCheckBox::toggled, this, [recompareIfLoaded](bool) { recompareIfLoaded(); });
    }
    connect(ui_.stopAtMaxCheck, &QCheckBox::toggled, this, &TableComparePage::notifyInputsChanged);
    connect(ui_.delimiterCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, recompareIfLoaded](int) {
        const bool fixedMode = (ui_.delimiterCombo->currentData().toInt() == 0);
        if (ui_.fixedWidthsEdit) ui_.fixedWidthsEdit->setVisible(fixedMode);
        if (ui_.autoDetectWidthsBtn) ui_.autoDetectWidthsBtn->setVisible(fixedMode);
        recompareIfLoaded();
    });
    connect(ui_.autoDetectWidthsBtn, &QPushButton::clicked, this, &TableComparePage::autoDetectFixedWidths);
    connect(ui_.fixedWidthsEdit, &QLineEdit::editingFinished, this, [recompareIfLoaded]() { recompareIfLoaded(); });
    connect(ui_.pasteLeftAction, &QAction::triggered, this, [this]() { pasteTableFromClipboard(false, true); });
    connect(ui_.pasteRightAction, &QAction::triggered, this, [this]() { pasteTableFromClipboard(true, true); });
    for (QSpinBox* spin : {ui_.dateTimeToleranceSpin, ui_.sortMemorySpin, ui_.lookaheadSpin, ui_.recordSizeSpin, ui_.maxDifferencesSpin}) {
        connect(spin, qOverload<int>(&QSpinBox::valueChanged), this, &TableComparePage::notifyInputsChanged);
    }
    connect(ui_.numericToleranceSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &TableComparePage::notifyInputsChanged);
    connect(ui_.advancedButton, &QToolButton::toggled, this, [this](bool checked) {
        workflowux::setDisclosureButton(ui_.advancedButton, checked);
        if (!ui_.rulesDialog) return;
        if (checked) ui_.rulesDialog->openRules();
        else if (ui_.rulesDialog->isVisible()) ui_.rulesDialog->reject();
    });
    if (ui_.rulesDialog) {
        connect(ui_.rulesDialog, &QDialog::finished, this, [this](int) {
            if (ui_.advancedButton && ui_.advancedButton->isChecked()) ui_.advancedButton->setChecked(false);
        });
    }
    connect(ui_.formatButton, &QToolButton::clicked, this, [this]() {
        ui_.advancedButton->setChecked(true);
        ui_.delimiterCombo->setFocus();
    });
    connect(ui_.swapButton, &QToolButton::clicked, this, [this]() {
        if (busy()) return;
        const QString left = ui_.leftEdit->text();
        ui_.leftEdit->setText(ui_.rightEdit->text());
        ui_.rightEdit->setText(left);
        refreshXlsxSheets();
        if ((!lastResult_.differences.isEmpty() || !lastResult_.equalRows.isEmpty())
            && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    });
    auto* focusSearchSc = new QShortcut(QKeySequence::Find, this);
    focusSearchSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(focusSearchSc, &QShortcut::activated, this, [this]() {
        if (ui_.searchEdit) { ui_.searchEdit->setFocus(Qt::ShortcutFocusReason); ui_.searchEdit->selectAll(); }
    });
    auto* gridPrevSc = new QShortcut(QKeySequence(Qt::Key_F7), this);
    gridPrevSc->setContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(gridPrevSc, QStringLiteral("prevDiff"), QKeySequence(Qt::Key_F7));
    connect(gridPrevSc, &QShortcut::activated, this, [this]() {
        if (gridMode_) {
            if (ui_.gridView) ui_.gridView->selectPreviousDifference();
        } else if (ui_.pairedResults && ui_.pairedResults->previousButton()->isEnabled()) {
            ui_.pairedResults->previousButton()->click();
        }
    });
    auto* gridNextSc = new QShortcut(QKeySequence(Qt::Key_F8), this);
    gridNextSc->setContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(gridNextSc, QStringLiteral("nextDiff"), QKeySequence(Qt::Key_F8));
    connect(gridNextSc, &QShortcut::activated, this, [this]() {
        if (gridMode_) {
            if (ui_.gridView) ui_.gridView->selectNextDifference();
        } else if (ui_.pairedResults && ui_.pairedResults->nextButton()->isEnabled()) {
            ui_.pairedResults->nextButton()->click();
        }
    });
    if (ui_.pairedResults) ui_.pairedResults->setShortcutsEnabled(false);
    searchDebounceTimer_ = new QTimer(this);
    searchDebounceTimer_->setSingleShot(true);
    searchDebounceTimer_->setInterval(150);
    connect(searchDebounceTimer_, &QTimer::timeout, this, [this]() {
        if (ui_.searchEdit) applySearchFilter(ui_.searchEdit->text());
    });
    connect(ui_.searchEdit, &QLineEdit::textChanged, this, [this](const QString& keyword) {
        const int totalRows = ui_.gridView ? ui_.gridView->totalRowsForMode() : model_->totalRowsForMode();
        if (!ui_.searchEdit->hasFocus() || totalRows <= 2000) {
            searchDebounceTimer_->stop();
            applySearchFilter(keyword);
        } else {
            searchDebounceTimer_->start();
        }
    });
    connect(ui_.columnsButton, &QToolButton::clicked, this, [this]() {
        showColumnsMenu(ui_.columnsButton->mapToGlobal(QPoint(0, ui_.columnsButton->height())), false, -1);
    });
    connect(ui_.detailButton, &QToolButton::toggled, this, [this](bool) { updateCellDetail(); });
    connect(ui_.table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this](const QModelIndex& cur, const QModelIndex&) {
        if (!gridMode_ && !syncingViewRow_ && cur.isValid()) {
            if (const auto* diff = model_->differenceAtRow(cur.row())) {
                syncingViewRow_ = true;
                const int gRow = findGridRowForDifference(diff->rowA, diff->rowB);
                if (gRow >= 0) ui_.gridView->selectRow(gRow);
                syncingViewRow_ = false;
            }
        }
        updateCellDetail();
    });
    connect(ui_.gridView, &TableGridView::currentRowChanged, this, [this](int visualRow) {
        if (!gridMode_ && !syncingViewRow_ && visualRow >= 0) {
            if (const auto* diff = ui_.gridView->differenceAtRow(visualRow)) {
                syncingViewRow_ = true;
                const int sRow = findSummaryRowForDifference(diff->rowA, diff->rowB);
                if (sRow >= 0) ui_.pairedResults->selectRow(sRow);
                syncingViewRow_ = false;
            }
        }
        tableui::syncNavigationBar(ui_.gridView, ui_.pairedResults, gridMode_, lastResult_.progress.differencesFound, lastResult_.ok);
        updateCellDetail();
    });
    tableui::wireNavigationButtons(this, ui_.gridView, ui_.pairedResults, &gridMode_);
    connect(ui_.gridView, &TableGridView::cellEditRequested, this, &TableComparePage::editGridCell);
    connect(ui_.gridView, &TableGridView::fullCellEditRequested, this, &TableComparePage::handleGridFullEdit);
    connect(ui_.gridView, &TableGridView::copyCellRequested, this, &TableComparePage::copyGridCell);
    connect(ui_.gridView, &TableGridView::copyRowRequested, this, &TableComparePage::copyGridRow);
    connect(ui_.gridView, &TableGridView::ignoreColumnRequested, this, [this](int col) { ignoreDataColumn(col, true); });
    connect(ui_.gridView, &TableGridView::toggleUnimportantColumnRequested, this, [this](int col, bool u) { setDataColumnUnimportant(col, u, true); });
    connect(ui_.gridView, &TableGridView::headerMenuRequested, this, &TableComparePage::showColumnsMenu);
    connect(ui_.detailTree, &QTreeWidget::customContextMenuRequested, this, &TableComparePage::showDetailContextMenu);
    connect(ui_.detailTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int col) {
        if (!item || busy()) return;
        if (col == 1) editDetailCell(item, false);
        else if (col == 2) editDetailCell(item, true);
    });
}

TableEditAndExportController::WriteContext TableComparePage::writeContext() const
{
    return {lastLeftPath_, lastRightPath_, lastOptions_, lastResult_,
            lastLeftSnapshot_, lastRightSnapshot_,
            lastLeftOriginRow_, lastLeftOriginCol_, lastRightOriginRow_, lastRightOriginCol_};
}

bool TableComparePage::openWorkflowPair(const QString& leftPath, const QString& rightPath, bool autoStart)
{
    if (busy()) return false;
    setInputPath(false, leftPath);
    setInputPath(true, rightPath);
    refreshXlsxSheets();
    if (autoStart) recompare();
    return true;
}

bool TableComparePage::handleDropPaths(const QStringList& paths, QWidget* target,
                                         const QPointF& position, std::optional<bool> forcedSide)
{
    if (rejectBusyDrop()) return true;
    std::optional<bool> side = forcedSide;
    if (!side && target && position.x() >= 0 && position.y() >= 0) side = dropSide(target->mapToGlobal(position.toPoint()));
    dropFiles(paths, side);
    return true;
}

void TableComparePage::bindHostSignals(QObject* receiver,
                                         const std::function<void()>& onInputsChanged,
                                         const std::function<void()>& onBusyChanged,
                                         const std::function<void()>&)
{
    if (!receiver) return;
    if (onInputsChanged) connect(this, &TableComparePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
    if (onBusyChanged) connect(this, &TableComparePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
}

void TableComparePage::setViewMode(bool gridMode)
{
    if (gridMode_ == gridMode && ui_.viewStack->currentIndex() == (gridMode ? 0 : 1)) return;
    gridMode_ = gridMode;
    if (ui_.gridViewButton) ui_.gridViewButton->setChecked(gridMode);
    if (ui_.summaryViewButton) ui_.summaryViewButton->setChecked(!gridMode);
    if (!gridMode) {
        ensureSummaryModelPopulated();
        if (const auto* diff = ui_.gridView ? ui_.gridView->differenceAtRow(ui_.gridView->currentRow()) : nullptr) {
            syncingViewRow_ = true;
            const int sRow = findSummaryRowForDifference(diff->rowA, diff->rowB);
            if (sRow >= 0) ui_.pairedResults->selectRow(sRow);
            syncingViewRow_ = false;
        }
    }
    if (ui_.viewStack) ui_.viewStack->setCurrentIndex(gridMode ? 0 : 1);
    tableui::syncNavigationBar(ui_.gridView, ui_.pairedResults, gridMode_, lastResult_.progress.differencesFound, lastResult_.ok);
    updateFilterCount();
    updateCellDetail();
    notifyInputsChanged();
}

void TableComparePage::ensureSummaryModelPopulated()
{
    if (!summaryModelDirty_) return;
    summaryModelDirty_ = false;
    ui_.table->setSortingEnabled(false);
    ui_.pairedResults->rightView()->setSortingEnabled(false);
    model_->setIgnoreMinorDifferences(ignoreMinorDifferences_);
    const int activeFilter = (ui_.differencesButton && ui_.differencesButton->isChecked()) ? 1
        : ((ui_.sameButton && ui_.sameButton->isChecked()) ? 2 : 0);
    model_->setFilter(activeFilter);
    model_->setSearchText(ui_.searchEdit ? ui_.searchEdit->text() : QString());
    model_->replaceResults(lastResult_.differences, lastResult_.equalRows, lastResult_.headerA);
    ui_.table->setSortingEnabled(true);
    ui_.pairedResults->rightView()->setSortingEnabled(true);
    ui_.pairedResults->refreshNavigation();
}

bool TableComparePage::busy() const { return taskHost_ && taskHost_->isRunning(); }
void TableComparePage::notifyInputsChanged() { if (!restoring_) emit inputsChanged(); }
bool TableComparePage::canRecompare() const { return !busy(); }
void TableComparePage::recompare() { if (canRecompare()) startCompare(); }
QString TableComparePage::inputPath(bool rightSide) const { return (rightSide ? ui_.rightEdit : ui_.leftEdit)->text().trimmed(); }
void TableComparePage::setInputPath(bool rightSide, const QString& path) { if (!busy()) (rightSide ? ui_.rightEdit : ui_.leftEdit)->setText(path); }
void TableComparePage::setDropStatus(const QString& message) { ui_.statusLabel->setText(message); }
bool TableComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("表格比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

std::optional<bool> TableComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {ui_.gridView->leftView(), ui_.table, ui_.leftEdit, ui_.leftButton},
        {ui_.gridView->rightView(), ui_.pairedResults->rightView(), ui_.rightEdit, ui_.rightButton});
}

void TableComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 || !std::all_of(paths.cbegin(), paths.cend(), [](const QString& p) { return QFileInfo(p).isFile(); })) {
        setDropStatus(text("请拖入一个或两个本地表格文件。"));
        return;
    }
    if (paths.size() == 2) { setInputPath(false, paths.first()); setInputPath(true, paths.last()); }
    else { setInputPath(side.value_or(!inputPath(false).isEmpty() && inputPath(true).isEmpty()), paths.first()); }
    refreshXlsxSheets();
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

void TableComparePage::browseLeft()
{
    const QString path = workflowux::browseOpenFile(
        this, text("选择左侧表格"), ui_.leftEdit->text(), ui_.rightEdit->text(),
        QStringLiteral("table"), formatregistry::fileDialogFilter(QStringLiteral("table")));
    if (!path.isEmpty()) { ui_.leftEdit->setText(path); refreshXlsxSheets(); if (!ui_.rightEdit->text().trimmed().isEmpty()) startCompare(); }
}

void TableComparePage::browseRight()
{
    const QString path = workflowux::browseOpenFile(
        this, text("选择右侧表格"), ui_.rightEdit->text(), ui_.leftEdit->text(),
        QStringLiteral("table"), formatregistry::fileDialogFilter(QStringLiteral("table")));
    if (!path.isEmpty()) { ui_.rightEdit->setText(path); refreshXlsxSheets(); if (!ui_.leftEdit->text().trimmed().isEmpty()) startCompare(); }
}

void TableComparePage::browseTempDir()
{
    const QString path = workflowux::browseExistingDirectory(
        this, text("选择表格排序临时目录"), ui_.sortTemporaryEdit->text(), ui_.leftEdit->text(), QStringLiteral("table_temp"));
    if (!path.isEmpty()) ui_.sortTemporaryEdit->setText(path);
}

QJsonObject TableComparePage::sessionState() const
{
    return TableEditAndExportController::buildSessionState(ui_.toOptionsControls(), gridMode_, ignoreMinorDifferences_);
}

bool TableComparePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) { if (error) *error = text("表格任务仍在运行，请等待结束后再恢复会话。"); return false; }
    restoring_ = true;
    bool nextGrid = true, nextIgnoreMinor = false;
    TableEditAndExportController::restoreSessionState(ui_.toOptionsControls(), state, ui_.fixedWidthsEdit, ui_.autoDetectWidthsBtn, &nextGrid, &nextIgnoreMinor);
    sheets_->setUserTouchedHeader(true);
    setViewMode(nextGrid);
    setIgnoreMinorDifferences(nextIgnoreMinor);
    updateSortControls();
    refreshXlsxSheets();
    const QString savedLeft = state.value(QStringLiteral("tableLeftSheet")).toString();
    if (!savedLeft.isEmpty()) { const int idx = ui_.xlsxSheetCombo->findText(savedLeft); if (idx >= 0) ui_.xlsxSheetCombo->setCurrentIndex(idx); }
    const QString savedRight = state.value(QStringLiteral("tableRightSheet")).toString();
    if (!savedRight.isEmpty()) { const int idx = ui_.rightSheetCombo->findText(savedRight); if (idx >= 0) ui_.rightSheetCombo->setCurrentIndex(idx); }
    refreshSheetTabs();
    restoring_ = false;
    return true;
}

void TableComparePage::updateSortControls()
{
    const bool hasKey = ui_.keyColumnSpin->value() > 0 || !ui_.additionalKeyColumnsEdit->text().trimmed().isEmpty();
    if (!hasKey && ui_.sortCheck->isChecked()) ui_.sortCheck->setChecked(false);
    const bool en = !busy() && hasKey && ui_.sortCheck->isChecked();
    ui_.sortCheck->setEnabled(!busy() && hasKey);
    if (ui_.alignUnsortedCheck) ui_.alignUnsortedCheck->setEnabled(!busy() && !hasKey);
    ui_.sortMemorySpin->setEnabled(en);
    ui_.sortTemporaryEdit->setEnabled(en);
    ui_.sortTemporaryButton->setEnabled(en);
}

void TableComparePage::runCompare() { startCompare(); }

void TableComparePage::startCompare()
{
    if (busy()) return;
    const QString leftPath = ui_.leftEdit->text().trimmed();
    const QString rightPath = ui_.rightEdit->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) { QMessageBox::warning(this, text("缺少表格"), text("请选择左右两个表格文件。")); return; }
    const bool leftXlsx = xlsxcompare::isSpreadsheetPath(leftPath);
    const bool rightXlsx = xlsxcompare::isSpreadsheetPath(rightPath);
    const bool leftHtml = htmltable::isHtmlPath(leftPath);
    const bool rightHtml = htmltable::isHtmlPath(rightPath);
    if (!ui_.xlsxSheetCombo->isEnabled() && (leftXlsx || leftHtml)) refreshXlsxSheets();
    if (!ui_.rightSheetCombo->isEnabled() && (rightXlsx || rightHtml)) refreshXlsxSheets();

    tablecompare::TableCompareOptions options;
    QString title, error;
    if (!sheets_->buildCompareOptions(ui_.toOptionsControls(), busy(), restoring_, &options, &title, &error)) {
        QMessageBox::warning(this, title, error);
        return;
    }
    const bool sameFiles = (leftPath == lastLeftPath_ && rightPath == lastRightPath_);
    lastLeftPath_ = leftPath;
    lastRightPath_ = rightPath;
    lastOptions_ = options;
    if (!sameFiles) {
        lastResult_ = tablecompare::TableCompareResult();
        lastLeftSnapshot_ = atomicwriter::FileSnapshot();
        lastRightSnapshot_ = atomicwriter::FileSnapshot();
        lastLeftOriginRow_ = lastLeftOriginCol_ = 1;
        lastRightOriginRow_ = lastRightOriginCol_ = 1;
        model_->replaceResults({}, {}, {});
        ui_.gridView->clearResults();
        ui_.pairedResults->setEmptyText(text("尚未开始比较"));
        ui_.pairedResults->setResultAvailable(false);
    }
    ui_.gridView->clearWriteError();
    updateFilterCount();
    updateCellDetail();
    ui_.progressBar->setRange(0, 1000);
    ui_.progressBar->setValue(0);
    workflowux::setRetryState(ui_.startButton, text("重新比较"), false);

    if (leftXlsx && rightXlsx && !sheets_->leftSheets().isEmpty() && !sheets_->rightSheets().isEmpty()) {
        refreshSheetTabs();
        ui_.statusLabel->setText(text("正在读取工作簿并比较全部工作表..."));
        const QPointer<TableComparePage> self(this);
        const bool started = sheets_->startWorkbookCompare(
            taskHost_, leftPath, rightPath, options,
            [self](int cur, int total, const QString& msg) {
                if (!self) return;
                self->ui_.progressBar->setRange(0, total);
                self->ui_.progressBar->setValue(cur);
                self->ui_.statusLabel->setText(msg);
            },
            [self](bool canceled, const QString& err, int showIdx) {
                if (!self) return;
                if (canceled) self->comparisonCanceled();
                else if (showIdx < 0) self->comparisonFailed(err);
                else { self->refreshSheetTabs(); self->showSheetRun(showIdx); }
                self->setRunning(false);
            },
            ui_.xlsxSheetCombo, ui_.rightSheetCombo);
        if (started) { setRunning(true); return; }
    }
    sheets_->clearRuns();
    refreshSheetTabs();
    ui_.statusLabel->setText((leftXlsx || rightXlsx) ? text("正在读取 XLSX 工作表并比较...")
                             : (leftHtml || rightHtml) ? text("正在转换 HTML 表格并比较...")
                             : options.sortByKeyColumns ? text("正在流式读取表格并建立外部排序段...")
                             : text("正在流式读取并比较表格记录..."));

    struct Payload {
        tablecompare::TableCompareResult result;
        atomicwriter::FileSnapshot leftSnap, rightSnap;
        int leftOriginRow = 1, leftOriginCol = 1, rightOriginRow = 1, rightOriginCol = 1;
    };
    auto payload = std::make_shared<Payload>();
    const QPointer<TableComparePage> self(this);
    taskHost_->start(
        [leftPath, rightPath, options, leftXlsx, rightXlsx, payload](
            const std::atomic_bool& canceled, const comparetask::AsyncTaskHost::ProgressReporter& report) {
            constexpr quint64 kMaxEditable = 64ull * 1024ull * 1024ull;
            if (QFileInfo(leftPath).size() <= static_cast<qint64>(kMaxEditable)) atomicwriter::captureSnapshot(leftPath, &payload->leftSnap, nullptr, kMaxEditable);
            if (QFileInfo(rightPath).size() <= static_cast<qint64>(kMaxEditable)) atomicwriter::captureSnapshot(rightPath, &payload->rightSnap, nullptr, kMaxEditable);
            if (leftXlsx) xlsxcompare::sheetDimensionOrigin(leftPath, !options.leftSheetName.isEmpty() ? options.leftSheetName : options.xlsxSheetName, &payload->leftOriginRow, &payload->leftOriginCol);
            if (rightXlsx) xlsxcompare::sheetDimensionOrigin(rightPath, !options.rightSheetName.isEmpty() ? options.rightSheetName : options.xlsxSheetName, &payload->rightOriginRow, &payload->rightOriginCol);
            tableadapter::TableFileComparer adapter;
            comparetask::AsyncTaskOutcome out;
            if (!adapter.open(leftPath, rightPath, &payload->result.error)) {
                out.ok = false;
                out.canceled = canceled.load(std::memory_order_acquire);
                out.error = payload->result.error.isEmpty() ? text("无法完成表格比较。") : payload->result.error;
                return out;
            }
            payload->result = adapter.compare([&canceled]() { return canceled.load(std::memory_order_acquire); }, options,
                [&report](const tablecompare::TableProgress& p) {
                    if (p.phase == tablecompare::ReadingRecords) {
                        const quint64 total = p.sizeA + p.sizeB, done = p.bytesReadA + p.bytesReadB;
                        report(total == 0 ? 1000 : static_cast<int>(qMin<quint64>(1000, done * 1000 / total)), 1000,
                               text("正在读取：A %1/%2，B %3/%4；差异 %5。").arg(p.bytesReadA).arg(p.sizeA).arg(p.bytesReadB).arg(p.sizeB).arg(p.differencesFound));
                    } else {
                        report(0, 0, p.phase == tablecompare::SortingRuns ? text("源文件读取完成，正在归并外部排序段...")
                                                                         : text("外部排序完成，正在比较记录；差异 %1。").arg(p.differencesFound));
                    }
                });
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = payload->result.error.isEmpty() ? text("无法完成表格比较。") : payload->result.error;
            return out;
        },
        [self, payload](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (out.canceled || payload->result.canceled) self->comparisonCanceled();
            else if (!out.ok || !payload->result.ok) self->comparisonFailed(out.error);
            else {
                self->lastLeftSnapshot_ = payload->leftSnap;
                self->lastRightSnapshot_ = payload->rightSnap;
                self->lastLeftOriginRow_ = payload->leftOriginRow;
                self->lastLeftOriginCol_ = payload->leftOriginCol;
                self->lastRightOriginRow_ = payload->rightOriginRow;
                self->lastRightOriginCol_ = payload->rightOriginCol;
                self->comparisonCompleted(payload->result);
            }
            self->setRunning(false);
        },
        [self](int cur, int total, const QString& msg) {
            if (!self) return;
            self->ui_.progressBar->setRange(0, total);
            if (total > 0) self->ui_.progressBar->setValue(cur);
            self->ui_.statusLabel->setText(msg);
        });
    setRunning(true);
}

void TableComparePage::cancelCompare()
{
    if (!busy()) return;
    taskHost_->requestCancel();
    ui_.cancelButton->setEnabled(false);
    ui_.cancelAction->setEnabled(false);
    ui_.statusLabel->setText(text("正在取消表格比较..."));
}

void TableComparePage::comparisonCompleted(const tablecompare::TableCompareResult& result)
{
    const int prevRow = gridMode_ ? ui_.gridView->currentRow() : -1;
    const int prevScroll = (gridMode_ && ui_.gridView->leftView()->verticalScrollBar())
        ? ui_.gridView->leftView()->verticalScrollBar()->value() : 0;
    lastResult_ = result;
    if (gridMode_) {
        // Lazy-build hidden Summary TableResultModel only when switching to Summary view.
        summaryModelDirty_ = true;
        if (model_->rowCount() > 0) {
            ui_.table->setSortingEnabled(false);
            ui_.pairedResults->rightView()->setSortingEnabled(false);
            model_->replaceResults({}, {}, {});
            ui_.table->setSortingEnabled(true);
            ui_.pairedResults->rightView()->setSortingEnabled(true);
        }
    } else {
        summaryModelDirty_ = false;
        ui_.table->setSortingEnabled(false);
        ui_.pairedResults->rightView()->setSortingEnabled(false);
        model_->replaceResults(lastResult_.differences, lastResult_.equalRows, lastResult_.headerA);
        ui_.table->setSortingEnabled(true);
        ui_.pairedResults->rightView()->setSortingEnabled(true);
    }
    const auto ctx = writeContext();
    ui_.gridView->setResults(lastResult_.differences, lastResult_.equalRows, lastResult_.headerA, lastResult_.headerB,
                             lastResult_.rightColumnOrder, lastOptions_.ignoredColumns,
                             lastOptions_.unimportantColumns,
                             editor_->isSideEditable(ctx, false), editor_->isSideEditable(ctx, true));
    ui_.gridView->setHighlightNullToken(sqlitecompare::isSqlitePath(lastLeftPath_) || sqlitecompare::isSqlitePath(lastRightPath_));
    ui_.gridView->setEditHint(tableui::editHintText(lastLeftPath_, lastRightPath_,
                                                    editor_->isSideEditable(ctx, false), editor_->isSideEditable(ctx, true),
                                                    !lastOptions_.fixedColumnWidths.isEmpty()));
    if (!gridMode_) ui_.pairedResults->refreshNavigation();
    if (prevRow >= 0 && prevRow < ui_.gridView->rowCount()) {
        ui_.gridView->selectRow(prevRow);
        if (ui_.gridView->leftView()->verticalScrollBar()) ui_.gridView->leftView()->verticalScrollBar()->setValue(prevScroll);
    } else {
        if (!gridMode_) ui_.pairedResults->selectFirstDifference();
        if (gridMode_) ui_.gridView->selectFirstDifference();
    }
    tableui::syncNavigationBar(ui_.gridView, ui_.pairedResults, gridMode_, lastResult_.progress.differencesFound, lastResult_.ok);
    updateFilterCount();
    updateCellDetail();
    ui_.progressBar->setRange(0, 1000);
    ui_.progressBar->setValue(1000);
    updateSourceInfo();
    if (result.equal) ui_.statusLabel->setText(text("表格比较完成：内容相同（共 %1 行相同）。").arg(result.equalRowsFound));
    else if (result.maxDifferencesReached && lastOptions_.stopAfterMaxDifferences) ui_.statusLabel->setText(text("表格比较提前停止：已保留前 %1 处差异。").arg(result.differences.size()));
    else if (result.maxDifferencesReached) ui_.statusLabel->setText(text("表格比较完成：共 %1 处差异，已保留前 %2 处。").arg(result.progress.differencesFound).arg(result.differences.size()));
    else if (result.minorDifferencesFound > 0) ui_.statusLabel->setText(text("表格比较完成：共 %1 处差异（含 %2 处次要差异），%3 行相同。").arg(result.progress.differencesFound).arg(result.minorDifferencesFound).arg(result.equalRowsFound));
    else ui_.statusLabel->setText(text("表格比较完成：共 %1 处差异，%2 行相同。").arg(result.progress.differencesFound).arg(result.equalRowsFound));
}

void TableComparePage::comparisonCanceled()
{
    ui_.progressBar->setRange(0, 1000);
    ui_.progressBar->setValue(0);
    ui_.statusLabel->setText(text("表格比较已取消。"));
}

void TableComparePage::comparisonFailed(const QString& error)
{
    ui_.progressBar->setRange(0, 1000);
    ui_.progressBar->setValue(0);
    ui_.statusLabel->setText(text("表格比较失败：") + error);
    workflowux::setRetryState(ui_.startButton, text("重新比较"), true);
}

void TableComparePage::setRunning(bool running)
{
    tableui::applyTableRunningState(&ui_, running, !running && lastResult_.ok);
    emit busyChanged();
}

void TableComparePage::updateResultActions()
{
    const bool ready = canPrint();
    ui_.exportButton->setEnabled(ready);
    ui_.exportAction->setEnabled(ready);
    if (ui_.printPreviewAction) ui_.printPreviewAction->setEnabled(ready);
    if (ui_.exportPdfAction) ui_.exportPdfAction->setEnabled(ready);
}

bool TableComparePage::canPrint() const { return !busy() && lastResult_.ok; }
void TableComparePage::exportReport() { QString s; TableEditAndExportController::exportReport(this, writeContext(), &s); if (!s.isEmpty()) ui_.statusLabel->setText(s); }
void TableComparePage::printPreview() { if (!canPrint()) { ui_.statusLabel->setText(text("请先完成表格比较再进行打印预览。")); return; } TableEditAndExportController::printPreview(this, writeContext()); }
void TableComparePage::promptExportPdf() { if (!canPrint()) { ui_.statusLabel->setText(text("请先完成表格比较再导出 PDF。")); return; } QString p; if (TableEditAndExportController::promptExportPdf(this, writeContext(), &p)) ui_.statusLabel->setText(text("表格比较 PDF 已保存：") + QDir::toNativeSeparators(p)); }
bool TableComparePage::exportPdfReport(const QString& path, QString* error) const { if (!canPrint()) { if (error) *error = text("当前没有可导出的表格比较结果。"); return false; } return TableEditAndExportController::exportPdfReport(writeContext(), path, error); }
void TableComparePage::updateSourceInfo() { if (ui_.sourceInfoLabel) { const QString i = tableui::sourceInfo(lastLeftPath_, lastRightPath_, lastOptions_, lastResult_); ui_.sourceInfoLabel->setText(i); ui_.sourceInfoLabel->setToolTip(i); } }

void TableComparePage::refreshSheetTabs()
{
    sheets_->refreshSheetTabs(ui_.sheetTabs, ui_.xlsxSheetCombo, ui_.rightSheetCombo, apptheme::isDarkPalette(this));
}

void TableComparePage::refreshXlsxSheets()
{
    if (busy()) return;
    sheets_->refreshSheets(ui_.leftEdit->text().trimmed(), ui_.rightEdit->text().trimmed(), restoring_,
                           ui_.sheetBar, ui_.xlsxSheetLabel, ui_.rightSheetLabel,
                           ui_.xlsxSheetCombo, ui_.rightSheetCombo, ui_.sheetTabs,
                           apptheme::isDarkPalette(this));
}

bool TableComparePage::showSheetRun(int index)
{
    const auto& runs = sheets_->runs();
    if (index < 0 || index >= runs.size()) return false;
    const auto& run = runs.at(index);
    sheets_->setActiveRunIndex(index);
    lastResult_ = run.result;
    lastOptions_ = run.options;
    lastLeftSnapshot_ = run.leftSnap;
    lastRightSnapshot_ = run.rightSnap;
    lastLeftOriginRow_ = run.leftRow;
    lastLeftOriginCol_ = run.leftCol;
    lastRightOriginRow_ = run.rightRow;
    lastRightOriginCol_ = run.rightCol;
    {
        const QSignalBlocker bl(ui_.xlsxSheetCombo), br(ui_.rightSheetCombo), bt(ui_.sheetTabs);
        const bool isSchema = TableSheetCoordinator::isSchemaTab(run, index, runs.size(), lastLeftPath_, lastRightPath_);
        ui_.xlsxSheetCombo->setCurrentIndex((!isSchema && !run.leftSheet.isEmpty()) ? ui_.xlsxSheetCombo->findData(run.leftSheet) : -1);
        ui_.rightSheetCombo->setCurrentIndex((!isSchema && !run.rightSheet.isEmpty()) ? ui_.rightSheetCombo->findData(run.rightSheet) : -1);
        if (ui_.sheetTabs && index < ui_.sheetTabs->count()) ui_.sheetTabs->setCurrentIndex(index);
    }
    if (!busy()) {
        ui_.xlsxSheetCombo->setEnabled(ui_.xlsxSheetCombo->currentData().isValid());
        ui_.rightSheetCombo->setEnabled(ui_.rightSheetCombo->currentData().isValid());
    }
    if (ui_.gridView) ui_.gridView->setHighlightNullToken(sqlitecompare::isSqlitePath(lastLeftPath_) || sqlitecompare::isSqlitePath(lastRightPath_));
    if (run.result.ok) {
        if (ui_.gridView) ui_.gridView->clearWriteError();
        ui_.pairedResults->setEmptyText(text("尚未开始比较"));
        comparisonCompleted(run.result);
        ui_.pairedResults->setResultAvailable(true);
        ui_.pairedResults->selectFirstDifference();
        if (gridMode_) ui_.gridView->selectFirstDifference();
    } else {
        const QString err = run.result.error.isEmpty() ? text("无法比较工作表。") : run.result.error;
        lastResult_ = tablecompare::TableCompareResult();
        model_->replaceResults({}, {}, {});
        if (ui_.gridView) { ui_.gridView->clearResults(); ui_.gridView->clearWriteError(); ui_.gridView->showWriteError(err); }
        ui_.pairedResults->setEmptyText(err);
        ui_.pairedResults->setResultAvailable(false);
        ui_.pairedResults->refreshNavigation();
        tableui::syncNavigationBar(ui_.gridView, ui_.pairedResults, gridMode_, 0, false);
        updateFilterCount();
        updateCellDetail();
        comparisonFailed(err);
    }
    updateResultActions();
    updateSourceInfo();
    return true;
}

bool TableComparePage::selectWorkbookSheet(int index)
{
    if (busy() || sheets_->leftSheets().isEmpty() || sheets_->rightSheets().isEmpty()) return false;
    const auto pairs = xlsxcompare::sheetPairs(sheets_->leftSheets(), sheets_->rightSheets());
    const auto& runs = sheets_->runs();
    if (index == pairs.size() && runs.size() == pairs.size() + 1) return showSheetRun(index);
    if (index < 0 || index >= pairs.size()) return false;
    const auto& pair = pairs.at(index);
    if (runs.size() == pairs.size() || (runs.size() == pairs.size() + 1 && runs.last().leftSheet == sqlitecompare::schemaTabName())) {
        bool matches = true;
        for (int i = 0; i < pairs.size(); ++i) {
            if (runs.at(i).leftSheet != pairs.at(i).left || runs.at(i).rightSheet != pairs.at(i).right) { matches = false; break; }
        }
        if (matches) return showSheetRun(index);
    }
    sheets_->setActiveRunIndex(index);
    {
        const QSignalBlocker bl(ui_.xlsxSheetCombo), br(ui_.rightSheetCombo);
        const int la = ui_.xlsxSheetCombo->findData(pair.left), ra = ui_.rightSheetCombo->findData(pair.right);
        if (la >= 0) ui_.xlsxSheetCombo->setCurrentIndex(la);
        if (ra >= 0) ui_.rightSheetCombo->setCurrentIndex(ra);
    }
    notifyInputsChanged();
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    return true;
}

void TableComparePage::applyFilter(int filter)
{
    if (!gridMode_) {
        ensureSummaryModelPopulated();
        ui_.table->setSortingEnabled(false);
        ui_.pairedResults->rightView()->setSortingEnabled(false);
        model_->setFilter(filter);
        ui_.table->setSortingEnabled(true);
        ui_.pairedResults->rightView()->setSortingEnabled(true);
        ui_.pairedResults->refreshNavigation();
        ui_.pairedResults->selectFirstDifference();
    } else {
        summaryModelDirty_ = true;
    }
    ui_.gridView->setFilter(filter);
    if (gridMode_) ui_.gridView->selectFirstDifference();
    tableui::syncNavigationBar(ui_.gridView, ui_.pairedResults, gridMode_, lastResult_.progress.differencesFound, lastResult_.ok);
    updateFilterCount();
    updateCellDetail();
}

void TableComparePage::setSearchFilter(const QString& keyword) { if (ui_.searchEdit) ui_.searchEdit->setText(keyword); else applySearchFilter(keyword); }

void TableComparePage::applySearchFilter(const QString& keyword)
{
    if (!gridMode_) {
        ensureSummaryModelPopulated();
        ui_.table->setSortingEnabled(false);
        ui_.pairedResults->rightView()->setSortingEnabled(false);
        model_->setSearchText(keyword);
        ui_.table->setSortingEnabled(true);
        ui_.pairedResults->rightView()->setSortingEnabled(true);
        ui_.pairedResults->refreshNavigation();
        ui_.pairedResults->selectFirstDifference();
    } else {
        summaryModelDirty_ = true;
    }
    ui_.gridView->setSearchText(keyword);
    if (gridMode_) ui_.gridView->selectFirstDifference();
    tableui::syncNavigationBar(ui_.gridView, ui_.pairedResults, gridMode_, lastResult_.progress.differencesFound, lastResult_.ok);
    updateFilterCount();
    updateCellDetail();
}

void TableComparePage::updateFilterCount()
{
    if (!ui_.filterCountLabel) return;
    const int shown = gridMode_ ? ui_.gridView->rowCount() : model_->rowCount();
    const int total = gridMode_ ? ui_.gridView->totalRowsForMode() : model_->totalRowsForMode();
    ui_.filterCountLabel->setText(text("显示 %1 / %2 行").arg(shown).arg(total));
}

void TableComparePage::resetColumnLayout()
{
    if (ui_.gridView) ui_.gridView->resetColumnLayout();
    auto resetHdr = [](QHeaderView* h) {
        for (int l = 0; l < h->count(); ++l) { const int v = h->visualIndex(l); if (v != l) h->moveSection(v, l); }
    };
    resetHdr(ui_.pairedResults->leftView()->horizontalHeader());
    resetHdr(ui_.pairedResults->rightView()->horizontalHeader());
    ui_.pairedResults->setVisibleColumns({0, 1, 3, 5, 6, 7, 9}, {2, 4, 6, 8, 10});
    for (QTableView* v : {ui_.pairedResults->leftView(), ui_.pairedResults->rightView()}) {
        v->setColumnWidth(0, 64); for (int c = 1; c <= 6; ++c) v->setColumnWidth(c, 112);
        v->setColumnWidth(7, 120); v->setColumnWidth(8, 120); v->setColumnWidth(9, 72); v->setColumnWidth(10, 72);
    }
}

bool TableComparePage::ignoreDataColumn(int col, bool recompareNow) { return setDataColumnIgnored(col, true, recompareNow); }
bool TableComparePage::setDataColumnIgnored(int col, bool ignored, bool recompareNow)
{
    QString err;
    if (busy() || !sheets_->setDataColumnIgnored(ui_.toOptionsControls(), col, ignored, &err)) { if (!err.isEmpty()) ui_.statusLabel->setText(err); return false; }
    if (recompareNow && canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    return true;
}
bool TableComparePage::setDataColumnUnimportant(int col, bool unimportant, bool recompareNow)
{
    QString err;
    if (busy() || !sheets_->setDataColumnUnimportant(ui_.toOptionsControls(), col, unimportant, &err)) { if (!err.isEmpty()) ui_.statusLabel->setText(err); return false; }
    if (recompareNow && canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    return true;
}
void TableComparePage::setIgnoreMinorDifferences(bool ignore)
{
    if (ignoreMinorDifferences_ == ignore) return;
    ignoreMinorDifferences_ = ignore;
    if (ui_.ignoreMinorButton && ui_.ignoreMinorButton->isChecked() != ignore) { const QSignalBlocker b(ui_.ignoreMinorButton); ui_.ignoreMinorButton->setChecked(ignore); }
    if (!gridMode_) {
        ensureSummaryModelPopulated();
        ui_.table->setSortingEnabled(false); ui_.pairedResults->rightView()->setSortingEnabled(false);
        model_->setIgnoreMinorDifferences(ignore);
        ui_.table->setSortingEnabled(true); ui_.pairedResults->rightView()->setSortingEnabled(true);
        ui_.pairedResults->refreshNavigation();
    } else {
        summaryModelDirty_ = true;
    }
    ui_.gridView->setIgnoreMinorDifferences(ignore);
    tableui::syncNavigationBar(ui_.gridView, ui_.pairedResults, gridMode_, lastResult_.progress.differencesFound, lastResult_.ok);
    updateFilterCount(); updateCellDetail(); notifyInputsChanged();
}
bool TableComparePage::setPrimaryKeyColumn(int col, bool recompareNow)
{
    QString err;
    if (busy() || !sheets_->setPrimaryKeyColumn(ui_.toOptionsControls(), col, &err)) { if (!err.isEmpty()) ui_.statusLabel->setText(err); return false; }
    if (recompareNow && canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    return true;
}
bool TableComparePage::setAdditionalKeyColumn(int col, bool enabled, bool recompareNow)
{
    QString err;
    if (busy() || !sheets_->setAdditionalKeyColumn(ui_.toOptionsControls(), col, enabled, &err)) { if (!err.isEmpty()) ui_.statusLabel->setText(err); return false; }
    if (recompareNow && canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    return true;
}
bool TableComparePage::setColumnRuleType(int col, int kind, bool recompareNow)
{
    if (busy() || !sheets_->setColumnRuleType(ui_.toOptionsControls(), col, kind)) return false;
    if (recompareNow && canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    return true;
}

const tablecompare::TableDifference* TableComparePage::activeDifferenceAtCurrentRow() const
{
    if (gridMode_ && ui_.gridView) { const int r = ui_.gridView->currentRow(); return ui_.gridView->differenceAtRow(r >= 0 ? r : 0); }
    const QModelIndex cur = ui_.table->currentIndex();
    return model_->differenceAtRow(cur.isValid() ? cur.row() : 0);
}
int TableComparePage::findSummaryRowForDifference(quint64 rowA, quint64 rowB) const
{
    for (int r = 0; r < model_->rowCount(); ++r) { const auto* d = model_->differenceAtRow(r); if (d && d->rowA == rowA && d->rowB == rowB) return r; }
    return -1;
}
int TableComparePage::findGridRowForDifference(quint64 rowA, quint64 rowB) const
{
    if (!ui_.gridView) return -1;
    for (int r = 0; r < ui_.gridView->rowCount(); ++r) { const auto* d = ui_.gridView->differenceAtRow(r); if (d && d->rowA == rowA && d->rowB == rowB) return r; }
    return -1;
}

void TableComparePage::updateCellDetail()
{
    TableEditAndExportController::updateCellDetail(
        ui_.detailPane, ui_.detailTitleLabel, ui_.detailTree, ui_.contentSplitter,
        ui_.detailButton && ui_.detailButton->isChecked(), gridMode_, ui_.gridView, model_,
        activeDifferenceAtCurrentRow(), lastOptions_.unimportantColumns);
}

void TableComparePage::showColumnsMenu(const QPoint& globalPos, bool rightPane, int dataColumn)
{
    TableEditAndExportController::ColumnsMenuCallbacks cb;
    cb.setPrimaryKey = [this](int c) { return setPrimaryKeyColumn(c, false); };
    cb.setAdditionalKey = [this](int c, bool en) { return setAdditionalKeyColumn(c, en, false); };
    cb.setIgnored = [this](int c, bool ig) { return setDataColumnIgnored(c, ig, false); };
    cb.setUnimportant = [this](int c, bool u) { return setDataColumnUnimportant(c, u, false); };
    cb.setRuleType = [this](int c, int k) { return setColumnRuleType(c, k, false); };
    cb.resetLayout = [this]() { resetColumnLayout(); };
    cb.scheduleCompare = [this]() {
        QTimer::singleShot(0, this, [this]() {
            if (canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
        });
    };
    TableEditAndExportController::showColumnsMenu(
        this, globalPos, gridMode_, rightPane, dataColumn, ui_.gridView, ui_.pairedResults,
        model_, sheets_, ui_.toOptionsControls(), cb);
}

void TableComparePage::showDetailContextMenu(const QPoint& pos)
{
    const auto ctx = writeContext();
    TableEditAndExportController::DetailMenuCallbacks cb;
    cb.editCell = [this](QTreeWidgetItem* it, bool r) { editDetailCell(it, r); };
    cb.copyCell = [this](QTreeWidgetItem* it, bool lr) { copyDetailCell(it, lr); };
    cb.ignoreColumn = [this](int col) { ignoreDataColumn(col, true); };
    cb.setUnimportant = [this](int col, bool u) { setDataColumnUnimportant(col, u, true); };
    TableEditAndExportController::showDetailContextMenu(
        this, ui_.detailTree, pos, busy(),
        editor_->isSideEditable(ctx, false), editor_->isSideEditable(ctx, true),
        lastOptions_.unimportantColumns, cb);
}

void TableComparePage::editDetailCell(QTreeWidgetItem* item, bool rightSide)
{
    if (!item || busy()) return;
    const int col = item->data(0, Qt::UserRole).toInt();
    const auto* diff = activeDifferenceAtCurrentRow();
    if (col < 0 || !diff) return;
    QString oldVal, err;
    if (!editor_->readFullCellForSide(writeContext(), *diff, col, rightSide, &oldVal, &err)) {
        QMessageBox::warning(this, text("无法编辑单元格"), err);
        return;
    }
    bool ok = false;
    const QString newVal = QInputDialog::getText(this, rightSide ? text("编辑右侧单元格") : text("编辑左侧单元格"),
                                                 text("列：%1").arg(item->text(0)), QLineEdit::Normal, oldVal, &ok);
    if (!ok || newVal == oldVal) return;
    const quint64 targetRow = rightSide ? diff->rowB : diff->rowA;
    writeSideCells(rightSide, targetRow, {{col, newVal}}, text("已写回第 %1 行第 %2 列").arg(targetRow).arg(col + 1));
}

void TableComparePage::copyDetailCell(QTreeWidgetItem* item, bool leftToRight)
{
    if (!item || busy()) return;
    const int col = item->data(0, Qt::UserRole).toInt();
    const auto* diff = activeDifferenceAtCurrentRow();
    if (col < 0 || !diff) return;
    const int gRow = findGridRowForDifference(diff->rowA, diff->rowB);
    if (gRow >= 0) copyGridCell(gRow, col, leftToRight);
}

void TableComparePage::editGridCell(bool rightSide, int visualRow, int dataCol, const QString& newValue)
{
    if (busy() || !ui_.gridView || dataCol < 0) return;
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!diff) return;
    const quint64 targetRow = rightSide ? diff->rowB : diff->rowA;
    writeSideCells(rightSide, targetRow, {{dataCol, newValue}}, text("已写回第 %1 行第 %2 列").arg(targetRow).arg(dataCol + 1));
}

void TableComparePage::handleGridFullEdit(bool rightSide, int visualRow, int dataCol)
{
    if (busy() || !ui_.gridView || dataCol < 0) return;
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!diff) return;
    QString oldVal, err;
    if (!editor_->readFullCellForSide(writeContext(), *diff, dataCol, rightSide, &oldVal, &err)) {
        ui_.gridView->showWriteError(err);
        ui_.statusLabel->setText(err);
        return;
    }
    bool ok = false;
    const QString newVal = QInputDialog::getText(this, rightSide ? text("编辑右侧完整单元格") : text("编辑左侧完整单元格"),
                                                 text("列：%1").arg(ui_.gridView->headerFor(dataCol, rightSide)), QLineEdit::Normal, oldVal, &ok);
    if (!ok || newVal == oldVal) return;
    editGridCell(rightSide, visualRow, dataCol, newVal);
}

void TableComparePage::copyGridCell(int visualRow, int dataCol, bool leftToRight)
{
    if (busy() || !ui_.gridView || dataCol < 0) return;
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!diff) return;
    QString immErr;
    const QPointer<TableComparePage> self(this);
    ui_.gridView->clearWriteError();
    ui_.progressBar->setRange(0, 0);
    editor_->startCopyGridCellTask(
        taskHost_, writeContext(), *diff, dataCol, leftToRight,
        [self](bool ok, const QString& err, bool dstRight, const atomicwriter::FileSnapshot& snap, quint64 dstRow, int dstPhys) {
            if (!self) return;
            self->setRunning(false);
            self->ui_.progressBar->setRange(0, 1000);
            if (!ok) { self->ui_.gridView->showWriteError(err); self->ui_.statusLabel->setText(text("写回表格失败：") + err); return; }
            if (snap.valid) { if (dstRight) self->lastRightSnapshot_ = snap; else self->lastLeftSnapshot_ = snap; }
            self->ui_.statusLabel->setText(text("已复制单元格到第 %1 行第 %2 列，正在重新比较...").arg(dstRow).arg(dstPhys + 1));
            self->startCompare();
        }, &immErr);
    if (!immErr.isEmpty()) { ui_.progressBar->setRange(0, 1000); ui_.gridView->showWriteError(immErr); ui_.statusLabel->setText(immErr); return; }
    if (taskHost_->isRunning()) { ui_.statusLabel->setText(text("正在后台复制单元格...")); setRunning(true); }
}

void TableComparePage::copyGridRow(int visualRow, bool leftToRight)
{
    if (busy() || !ui_.gridView) return;
    const auto* diff = ui_.gridView->differenceAtRow(visualRow);
    if (!diff) return;
    QString immErr;
    const QPointer<TableComparePage> self(this);
    ui_.gridView->clearWriteError();
    ui_.progressBar->setRange(0, 0);
    editor_->startCopyGridRowTask(
        taskHost_, writeContext(), *diff, ui_.gridView->dataColumnCount(), leftToRight,
        [self](bool ok, const QString& err, bool dstRight, const atomicwriter::FileSnapshot& snap, quint64 dstRow) {
            if (!self) return;
            self->setRunning(false);
            self->ui_.progressBar->setRange(0, 1000);
            if (!ok) { self->ui_.gridView->showWriteError(err); self->ui_.statusLabel->setText(text("写回整行失败：") + err); return; }
            if (snap.valid) { if (dstRight) self->lastRightSnapshot_ = snap; else self->lastLeftSnapshot_ = snap; }
            self->ui_.statusLabel->setText(text("已整行写回第 %1 行，正在重新比较...").arg(dstRow));
            self->startCompare();
        }, &immErr);
    if (!immErr.isEmpty()) { ui_.progressBar->setRange(0, 1000); ui_.gridView->showWriteError(immErr); ui_.statusLabel->setText(immErr); return; }
    if (taskHost_->isRunning()) { ui_.statusLabel->setText(text("正在后台整行写回...")); setRunning(true); }
}

void TableComparePage::writeSideCells(bool rightSide, quint64 targetRow1Based,
                                        const QVector<QPair<int, QString>>& logicalColValues, const QString& actionDesc)
{
    if (busy() || targetRow1Based == 0 || logicalColValues.isEmpty()) return;
    QString immErr;
    const QPointer<TableComparePage> self(this);
    if (ui_.gridView) ui_.gridView->clearWriteError();
    ui_.progressBar->setRange(0, 0);
    editor_->startWriteSideCellsTask(
        taskHost_, writeContext(), rightSide, targetRow1Based, logicalColValues,
        [self, actionDesc](bool ok, const QString& err, bool dstRight, const atomicwriter::FileSnapshot& snap) {
            if (!self) return;
            self->setRunning(false);
            self->ui_.progressBar->setRange(0, 1000);
            if (!ok) { if (self->ui_.gridView) self->ui_.gridView->showWriteError(err); self->ui_.statusLabel->setText(text("写回表格失败：") + err); return; }
            if (snap.valid) { if (dstRight) self->lastRightSnapshot_ = snap; else self->lastLeftSnapshot_ = snap; }
            self->ui_.statusLabel->setText(actionDesc + text("，正在重新比较..."));
            self->startCompare();
        }, &immErr);
    if (!immErr.isEmpty()) { ui_.progressBar->setRange(0, 1000); if (ui_.gridView) ui_.gridView->showWriteError(immErr); ui_.statusLabel->setText(immErr); return; }
    if (taskHost_->isRunning()) { ui_.statusLabel->setText(text("正在后台写回第 %1 行...").arg(targetRow1Based)); setRunning(true); }
}

void TableComparePage::autoDetectFixedWidths()
{
    const QString path = !ui_.leftEdit->text().trimmed().isEmpty() ? ui_.leftEdit->text().trimmed() : ui_.rightEdit->text().trimmed();
    if (path.isEmpty()) { ui_.statusLabel->setText(text("请先选择左侧或右侧文本报表文件，再自动探测固定列宽。")); return; }
    const QVector<int> widths = tablecompare::detectFixedWidthColumns(path);
    if (widths.isEmpty()) { ui_.statusLabel->setText(text("未能自动识别固定列宽，请手工填写逗号分隔列宽。")); return; }
    if (ui_.fixedWidthsEdit) ui_.fixedWidthsEdit->setText(tablecompare::formatFixedWidthsSpec(widths));
    ui_.statusLabel->setText(text("已自动探测 %1 列固定宽度。").arg(widths.size()));
    notifyInputsChanged();
}

bool TableComparePage::pasteTableText(bool rightSide, const QString& rawText, bool autoStart)
{
    if (busy()) return false;
    QString path, status;
    if (!editor_->pasteTableText(rightSide, rawText, ui_.delimiterCombo, ui_.fixedWidthsEdit, ui_.autoDetectWidthsBtn, &path, &status)) {
        if (!status.isEmpty()) ui_.statusLabel->setText(status);
        return false;
    }
    setInputPath(rightSide, path);
    if (!status.isEmpty()) ui_.statusLabel->setText(status);
    if (autoStart && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    return true;
}

bool TableComparePage::pasteTableFromClipboard(bool rightSide, bool autoStart)
{
    QClipboard* cb = QApplication::clipboard();
    if (!cb) return false;
    const QString content = cb->text();
    if (content.trimmed().isEmpty()) { ui_.statusLabel->setText(text("剪贴板中没有可比较的表格文本。")); return false; }
    return pasteTableText(rightSide, content, autoStart);
}
