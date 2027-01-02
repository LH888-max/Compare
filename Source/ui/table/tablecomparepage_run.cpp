#include "tablecomparepage.h"

#include "apptheme_tokens.h"
#include "asynctaskhost.h"
#include "htmltableparser.h"
#include "pairedresultview.h"
#include "sqlite_table_adapter.h"
#include "tableadapter.h"
#include "tablecolumnrulespanel.h"
#include "tablegridview.h"
#include "tableresultmodel.h"
#include "toastwidget.h"
#include "workflowux.h"
#include "xlsx_table_adapter.h"
#include "i18n.h"

#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTabBar>
#include <QTableView>

#include <memory>


void TableComparePage::runCompare() { startCompare(); }

void TableComparePage::startCompare()
{
    if (busy()) return;
    if (!guardUnsavedChangesBeforeAction()) return;
    clearCellEditHistory();
    const QString leftPath = ui_.leftEdit->text().trimmed();
    const QString rightPath = ui_.rightEdit->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) { QMessageBox::warning(this, i18n::tr("缺少表格"), i18n::tr("请选择左右两个表格文件。")); return; }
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
    updateSortControls();
    const bool sameFiles = (leftPath == lastLeftPath_ && rightPath == lastRightPath_);
    const bool sameSheets = (options.leftSheetName == lastOptions_.leftSheetName
                             && options.rightSheetName == lastOptions_.rightSheetName
                             && options.xlsxSheetName == lastOptions_.xlsxSheetName);
    lastLeftPath_ = leftPath;
    lastRightPath_ = rightPath;
    lastOptions_ = options;
    if (!sameFiles || !sameSheets) {
        clearCellEditHistory();
    }
    if (!sameFiles) {
        lastResult_ = tablecompare::TableCompareResult();
        lastLeftSnapshot_ = atomicwriter::FileSnapshot();
        lastRightSnapshot_ = atomicwriter::FileSnapshot();
        lastLeftOriginRow_ = lastLeftOriginCol_ = 1;
        lastRightOriginRow_ = lastRightOriginCol_ = 1;
        model_->replaceResults({}, {}, {});
        ui_.gridView->clearResults();
        ui_.pairedResults->setEmptyText(i18n::tr("尚未开始比较"));
        ui_.pairedResults->setResultAvailable(false);
    }
    ui_.gridView->clearWriteError();
    updateFilterCount();
    updateCellDetail();
    ui_.progressBar->setRange(0, 1000);
    ui_.progressBar->setValue(0);
    workflowux::setRetryState(ui_.startButton, i18n::tr("重新比较"), false);

    if (leftXlsx && rightXlsx && !sheets_->leftSheets().isEmpty() && !sheets_->rightSheets().isEmpty()) {
        refreshSheetTabs();
        ui_.statusLabel->setText(i18n::tr("正在读取工作簿并比较全部工作表..."));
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
    ui_.statusLabel->setText((leftXlsx || rightXlsx) ? i18n::tr("正在读取 XLSX 工作表并比较...")
                             : (leftHtml || rightHtml) ? i18n::tr("正在转换 HTML 表格并比较...")
                             : options.sortByKeyColumns ? i18n::tr("正在读取表格并按关键列排序...")
                             : i18n::tr("正在读取并比较表格行..."));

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
                out.error = payload->result.error.isEmpty() ? i18n::tr("无法完成表格比较。") : payload->result.error;
                return out;
            }
            payload->result = adapter.compare([&canceled]() { return canceled.load(std::memory_order_acquire); }, options,
                [&report](const tablecompare::TableProgress& p) {
                    if (p.phase == tablecompare::ReadingRecords) {
                        const quint64 total = p.sizeA + p.sizeB, done = p.bytesReadA + p.bytesReadB;
                        report(total == 0 ? 1000 : static_cast<int>(qMin<quint64>(1000, done * 1000 / total)), 1000,
                               i18n::tr("正在读取：A %1/%2，B %3/%4；差异 %5。").arg(p.bytesReadA).arg(p.sizeA).arg(p.bytesReadB).arg(p.sizeB).arg(p.differencesFound));
                    } else {
                        report(0, 0, p.phase == tablecompare::SortingRuns ? i18n::tr("源文件读取完成，正在合并排序结果...")
                                                                         : i18n::tr("排序完成，正在比较表格行；差异 %1。").arg(p.differencesFound));
                    }
                });
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = payload->result.error.isEmpty() ? i18n::tr("无法完成表格比较。") : payload->result.error;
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
    ui_.statusLabel->setText(i18n::tr("正在取消表格比较..."));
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
        model_->replaceResults(lastResult_.differences, lastResult_.equalRows, lastResult_.headerA, lastResult_.arena);
        ui_.table->setSortingEnabled(true);
        ui_.pairedResults->rightView()->setSortingEnabled(true);
    }
    const auto ctx = writeContext();
    if (ui_.columnRulesPanel) ui_.columnRulesPanel->setHeaders(lastResult_.headerA, lastResult_.headerB);
    QSet<int> keyCols;
    if (lastOptions_.keyColumn >= 0) keyCols.insert(lastOptions_.keyColumn);
    for (int extra : std::as_const(lastOptions_.keyColumns)) {
        if (extra >= 0) keyCols.insert(extra);
    }
    ui_.gridView->setKeyColumns(keyCols);
    ui_.gridView->setResults(lastResult_.differences, lastResult_.equalRows, lastResult_.headerA, lastResult_.headerB,
                             lastResult_.rightColumnOrder, lastOptions_.ignoredColumns,
                             lastOptions_.unimportantColumns,
                             editor_->isSideEditable(ctx, false), editor_->isSideEditable(ctx, true),
                             lastResult_.arena);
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
    if (result.equal) ui_.statusLabel->setText(i18n::tr("表格比较完成：内容相同（共 %1 行相同）。").arg(result.equalRowsFound));
    else if (result.maxDifferencesReached && lastOptions_.stopAfterMaxDifferences) ui_.statusLabel->setText(i18n::tr("表格比较提前停止：已保留前 %1 处差异。").arg(result.differences.size()));
    else if (result.maxDifferencesReached) ui_.statusLabel->setText(i18n::tr("表格比较完成：共 %1 处差异，已保留前 %2 处。").arg(result.progress.differencesFound).arg(result.differences.size()));
    else if (result.minorDifferencesFound > 0) ui_.statusLabel->setText(i18n::tr("表格比较完成：共 %1 处差异（含 %2 处次要差异），%3 行相同。").arg(result.progress.differencesFound).arg(result.minorDifferencesFound).arg(result.equalRowsFound));
    else ui_.statusLabel->setText(i18n::tr("表格比较完成：共 %1 处差异，%2 行相同。").arg(result.progress.differencesFound).arg(result.equalRowsFound));
}

void TableComparePage::comparisonCanceled()
{
    ui_.progressBar->setRange(0, 1000);
    ui_.progressBar->setValue(0);
    ui_.statusLabel->setText(i18n::tr("表格比较已取消。"));
}

void TableComparePage::comparisonFailed(const QString& error)
{
    ui_.progressBar->setRange(0, 1000);
    ui_.progressBar->setValue(0);
    ui_.statusLabel->setText(i18n::tr("表格比较失败：") + error);
    workflowux::setRetryState(ui_.startButton, i18n::tr("重新比较"), true);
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
void TableComparePage::exportReport() { QString s; TableEditAndExportController::exportReport(this, writeContext(), &s); if (!s.isEmpty()) { ui_.statusLabel->setText(s); ToastWidget::showToast(this, s); } }
void TableComparePage::printPreview() { if (!canPrint()) { ui_.statusLabel->setText(i18n::tr("请先完成表格比较再进行打印预览。")); return; } TableEditAndExportController::printPreview(this, writeContext()); }
void TableComparePage::promptExportPdf() { if (!canPrint()) { ui_.statusLabel->setText(i18n::tr("请先完成表格比较再导出 PDF。")); return; } QString p; if (TableEditAndExportController::promptExportPdf(this, writeContext(), &p)) { const QString msg = i18n::tr("表格比较 PDF 已保存：") + QDir::toNativeSeparators(p); ui_.statusLabel->setText(msg); ToastWidget::showToast(this, msg); } }
bool TableComparePage::exportPdfReport(const QString& path, QString* error) const { if (!canPrint()) { if (error) *error = i18n::tr("当前没有可导出的表格比较结果。"); return false; } return TableEditAndExportController::exportPdfReport(writeContext(), path, error); }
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
    const bool sheetChanged = (run.options.leftSheetName != lastOptions_.leftSheetName
                               || run.options.rightSheetName != lastOptions_.rightSheetName
                               || run.options.xlsxSheetName != lastOptions_.xlsxSheetName);
    if (sheetChanged) clearCellEditHistory();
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
        ui_.pairedResults->setEmptyText(i18n::tr("尚未开始比较"));
        comparisonCompleted(run.result);
        ui_.pairedResults->setResultAvailable(true);
        ui_.pairedResults->selectFirstDifference();
        if (gridMode_) ui_.gridView->selectFirstDifference();
    } else {
        const QString err = run.result.error.isEmpty() ? i18n::tr("无法比较工作表。") : run.result.error;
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
    if (!guardUnsavedChangesBeforeAction()) {
        if (ui_.sheetTabs && sheets_->activeRunIndex() >= 0 && sheets_->activeRunIndex() < ui_.sheetTabs->count()) {
            const QSignalBlocker bt(ui_.sheetTabs);
            ui_.sheetTabs->setCurrentIndex(sheets_->activeRunIndex());
        }
        return false;
    }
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
