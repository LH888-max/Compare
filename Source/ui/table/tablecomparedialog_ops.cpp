#include "tablecomparedialog.h"
#include "tablefixedwidth.h"
#include "tablegridview.h"
#include "tablehelpers.h"
#include "tableresultmodel.h"

#include "asynctaskhost.h"
#include "htmltableparser.h"
#include "pairedresultview.h"
#include "printbus.h"
#include "sqlite_table_adapter.h"
#include "tableadapter.h"
#include "tablereport.h"
#include "xlsx_table_adapter.h"
#include "workflowux.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabBar>
#include <QTableView>
#include <QToolButton>

#include <memory>

using tableui::text;

namespace {

QString shiftColumnListText(const QString& raw, int delta)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) return QString();
    QString normalized = trimmed;
    normalized.replace(QLatin1Char(';'), QLatin1Char(','));
    normalized.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList parts = normalized.split(QLatin1Char(','), Qt::SkipEmptyParts);
    QStringList out;
    out.reserve(parts.size());
    for (const QString& part : parts) {
        bool ok = false;
        const int val = part.toInt(&ok);
        if (!ok) {
            out.append(part);
            continue;
        }
        const int shifted = val + delta;
        if (delta < 0 && val < 1) {
            out.append(part);
        } else if (delta > 0 && val < 0) {
            out.append(part);
        } else {
            out.append(QString::number(shifted));
        }
    }
    return out.join(QStringLiteral(", "));
}

} // namespace

QJsonObject TableCompareDialog::sessionState() const
{
    const int canonicalKeyColumn = keyColumnSpin_->value() > 0 ? (keyColumnSpin_->value() - 1) : -1;
    QJsonObject state{
        {QStringLiteral("tableLeftPath"), leftEdit_->text()},
        {QStringLiteral("tableRightPath"), rightEdit_->text()},
        {QStringLiteral("tableDelimiter"), delimiterCombo_->currentIndex()},
        {QStringLiteral("tableFixedWidths"), fixedWidthsEdit_ ? fixedWidthsEdit_->text() : QString()},
        {QStringLiteral("tableHasHeader"), headerCheck_->isChecked()},
        {QStringLiteral("tableAlignColumns"), alignColumnsCheck_->isChecked()},
        {QStringLiteral("tableKeyColumn"), canonicalKeyColumn},
        {QStringLiteral("tableAdditionalKeyColumns"), shiftColumnListText(additionalKeyColumnsEdit_->text(), -1)},
        {QStringLiteral("tableIgnoreWhitespace"), whitespaceCheck_->isChecked()},
        {QStringLiteral("tableIgnoreCase"), caseCheck_->isChecked()},
        {QStringLiteral("tableIgnoredColumns"), shiftColumnListText(ignoredColumnsEdit_->text(), -1)},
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
        {QStringLiteral("tableStopAtMaxDifferences"), stopAtMaxCheck_->isChecked()},
        {QStringLiteral("tableViewMode"), gridMode_ ? QStringLiteral("grid") : QStringLiteral("summary")}
    };
    if (xlsxSheetCombo_->isEnabled()) {
        state.insert(QStringLiteral("tableLeftSheet"), xlsxSheetCombo_->currentText());
    }
    if (rightSheetCombo_->isEnabled()) {
        state.insert(QStringLiteral("tableRightSheet"), rightSheetCombo_->currentText());
    }
    if (mergeModeCombo_->currentIndex() != 1) {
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
    if (fixedWidthsEdit_) {
        fixedWidthsEdit_->setText(state.value(QStringLiteral("tableFixedWidths")).toString());
        const bool fixedMode = (delimiterCombo_->currentData().toInt() == 0);
        fixedWidthsEdit_->setVisible(fixedMode);
        if (autoDetectWidthsBtn_) autoDetectWidthsBtn_->setVisible(fixedMode);
    }
    headerCheck_->setChecked(state.value(QStringLiteral("tableHasHeader")).toBool());
    alignColumnsCheck_->setChecked(state.value(QStringLiteral("tableAlignColumns")).toBool());
    const int canonicalKeyColumn = state.value(QStringLiteral("tableKeyColumn")).toInt(-1);
    keyColumnSpin_->setValue(canonicalKeyColumn >= 0 ? qBound(1, canonicalKeyColumn + 1, 4096) : 0);
    additionalKeyColumnsEdit_->setText(
        shiftColumnListText(state.value(QStringLiteral("tableAdditionalKeyColumns")).toString(), +1));
    whitespaceCheck_->setChecked(state.value(QStringLiteral("tableIgnoreWhitespace")).toBool());
    caseCheck_->setChecked(state.value(QStringLiteral("tableIgnoreCase")).toBool());
    ignoredColumnsEdit_->setText(
        shiftColumnListText(state.value(QStringLiteral("tableIgnoredColumns")).toString(), +1));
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
    maxDifferencesSpin_->setValue(state.value(QStringLiteral("tableMaxDifferences")).toInt(100000));
    stopAtMaxCheck_->setChecked(state.value(QStringLiteral("tableStopAtMaxDifferences")).toBool());
    mergeModeCombo_->setCurrentIndex(qBound(0, state.value(QStringLiteral("tableMergeMode")).toInt(1), 1));
    formulaModeCombo_->setCurrentIndex(qBound(0, state.value(QStringLiteral("tableFormulaMode")).toInt(0), 1));
    userTouchedHeader_ = true;
    const QString viewMode = state.value(QStringLiteral("tableViewMode")).toString();
    setViewMode(viewMode != QLatin1String("summary"));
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
    refreshSheetTabs();
    restoring_ = false;
    return true;
}

void TableCompareDialog::updateSortControls()
{
    const bool hasKey = keyColumnSpin_->value() > 0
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

void TableCompareDialog::runCompare()
{
    startCompare();
}

void TableCompareDialog::startCompare()
{
    if (busy()) return;
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少表格"), text("请选择左右两个表格文件。"));
        return;
    }

    const bool leftHtml = htmltable::isHtmlPath(leftPath);
    const bool rightHtml = htmltable::isHtmlPath(rightPath);
    const bool leftXlsx = xlsxcompare::isSpreadsheetPath(leftPath);
    const bool rightXlsx = xlsxcompare::isSpreadsheetPath(rightPath);

    tablecompare::TableCompareOptions options;
    options.keyColumn = keyColumnSpin_->value() > 0 ? (keyColumnSpin_->value() - 1) : -1;
    QString optionsError;
    if (!parseKeyColumns(&options.keyColumns, &optionsError)) {
        QMessageBox::warning(this, text("表格规则无效"), optionsError);
        return;
    }
    QVector<int> allKeyColumns = options.keyColumns;
    if (options.keyColumn >= 0) allKeyColumns.prepend(options.keyColumn);
    if (!parseIgnoredColumns(allKeyColumns, &options.ignoredColumns, &optionsError)) {
        QMessageBox::warning(this, text("表格规则无效"), optionsError);
        return;
    }
    options.delimiter = static_cast<char>(delimiterCombo_->currentData().toInt());
    if (options.delimiter == 0 && fixedWidthsEdit_ && !fixedWidthsEdit_->text().trimmed().isEmpty()) {
        QString fwErr;
        options.fixedColumnWidths = tablecompare::parseFixedWidthsSpec(fixedWidthsEdit_->text(), &fwErr);
        if (!fwErr.isEmpty()) {
            QMessageBox::warning(this, text("固定列宽无效"), fwErr);
            return;
        }
    }
    options.hasHeader = headerCheck_->isChecked();
    options.alignColumnsByHeader = alignColumnsCheck_->isChecked();
    options.ignoreWhitespace = whitespaceCheck_->isChecked();
    options.ignoreCase = caseCheck_->isChecked();
    options.numericTolerance = numericToleranceSpin_->value();
    options.dateTimeToleranceSeconds = dateTimeToleranceSpin_->value();
    options.mergeMode = mergeModeCombo_->currentData().toInt();
    options.formulaMode = formulaModeCombo_->currentData().toInt();
    if (leftPath != lastSheetLeftPath_ || rightPath != lastSheetRightPath_
        || ((leftXlsx || leftHtml) && (!xlsxSheetCombo_->isEnabled() || !xlsxSheetCombo_->currentData().isValid()))
        || ((rightXlsx || rightHtml) && (!rightSheetCombo_->isEnabled() || !rightSheetCombo_->currentData().isValid()))) {
        refreshXlsxSheets();
    }
    if (!userTouchedHeader_ && !restoring_ && !alignColumnsCheck_->isChecked()) {
        const QString probeSheet = leftXlsx && xlsxSheetCombo_->isEnabled()
            ? xlsxSheetCombo_->currentData().toString() : QString();
        const int probeHtml = leftHtml && xlsxSheetCombo_->isEnabled()
            ? xlsxSheetCombo_->currentData().toInt() : 0;
        const QString headerKey = leftPath + QLatin1Char('|') + probeSheet
            + QLatin1Char('|') + QString::number(probeHtml);
        if (headerKey != lastAutoHeaderKey_) {
            lastAutoHeaderKey_ = headerKey;
            const bool detectedHeader = tableui::detectSmartHasHeader(
                leftPath, static_cast<char>(delimiterCombo_->currentData().toInt()), probeSheet, probeHtml);
            if (headerCheck_->isChecked() != detectedHeader) {
                headerCheck_->blockSignals(true);
                headerCheck_->setChecked(detectedHeader);
                headerCheck_->blockSignals(false);
                alignColumnsCheck_->setEnabled(detectedHeader && !busy());
            }
        }
        options.hasHeader = headerCheck_->isChecked();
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
                if (!k.isEmpty() && !v.isEmpty()) options.columnNameMapping.insert(k, v);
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
    if (leftXlsx && rightXlsx && !leftSheets_.isEmpty() && !rightSheets_.isEmpty() && startWorkbookCompare(options)) return;
    sheetRuns_.clear(); activeSheetRun_ = -1;
    refreshSheetTabs();

    const bool sameFiles = (leftPath == lastLeftPath_ && rightPath == lastRightPath_);
    lastLeftPath_ = leftPath;
    lastRightPath_ = rightPath;
    lastOptions_ = options;
    if (!sameFiles) {
        gridView_->clearResults();
    }
    lastResult_ = tablecompare::TableCompareResult();
    lastLeftSnapshot_ = atomicwriter::FileSnapshot();
    lastRightSnapshot_ = atomicwriter::FileSnapshot();
    lastLeftOriginRow_ = 1;
    lastLeftOriginCol_ = 1;
    lastRightOriginRow_ = 1;
    lastRightOriginCol_ = 1;
    model_->replaceResults({}, {}, {});
    gridView_->clearResults();
    gridView_->clearWriteError();
    pairedResults_->setEmptyText(text("尚未开始比较"));
    pairedResults_->setResultAvailable(false);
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

    struct ComparePayload {
        tablecompare::TableCompareResult result;
        atomicwriter::FileSnapshot leftSnap;
        atomicwriter::FileSnapshot rightSnap;
        int leftOriginRow = 1;
        int leftOriginCol = 1;
        int rightOriginRow = 1;
        int rightOriginCol = 1;
    };
    auto payload = std::make_shared<ComparePayload>();
    taskHost_->start(
        [leftPath, rightPath, options, leftXlsx, rightXlsx, payload](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            constexpr quint64 kMaxEditableBytes = 64ull * 1024ull * 1024ull;
            if (QFileInfo(leftPath).size() <= static_cast<qint64>(kMaxEditableBytes)) {
                atomicwriter::captureSnapshot(leftPath, &payload->leftSnap, nullptr, kMaxEditableBytes);
            }
            if (QFileInfo(rightPath).size() <= static_cast<qint64>(kMaxEditableBytes)) {
                atomicwriter::captureSnapshot(rightPath, &payload->rightSnap, nullptr, kMaxEditableBytes);
            }
            if (leftXlsx) {
                const QString s = !options.leftSheetName.isEmpty() ? options.leftSheetName : options.xlsxSheetName;
                xlsxcompare::sheetDimensionOrigin(leftPath, s, &payload->leftOriginRow, &payload->leftOriginCol);
            }
            if (rightXlsx) {
                const QString s = !options.rightSheetName.isEmpty() ? options.rightSheetName : options.xlsxSheetName;
                xlsxcompare::sheetDimensionOrigin(rightPath, s, &payload->rightOriginRow, &payload->rightOriginCol);
            }
            tableadapter::TableFileComparer adapter;
            comparetask::AsyncTaskOutcome out;
            if (!adapter.open(leftPath, rightPath, &payload->result.error)) {
                out.ok = false;
                out.canceled = canceled.load(std::memory_order_acquire);
                out.error = payload->result.error.isEmpty() ? text("无法完成表格比较。") : payload->result.error;
                return out;
            }
            payload->result = adapter.compare(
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
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = payload->result.error.isEmpty() ? text("无法完成表格比较。") : payload->result.error;
            return out;
        },
        [this, payload](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || payload->result.canceled) {
                comparisonCanceled();
            } else if (!out.ok || !payload->result.ok) {
                comparisonFailed(out.error);
            } else {
                lastLeftSnapshot_ = payload->leftSnap;
                lastRightSnapshot_ = payload->rightSnap;
                lastLeftOriginRow_ = payload->leftOriginRow;
                lastLeftOriginCol_ = payload->leftOriginCol;
                lastRightOriginRow_ = payload->rightOriginRow;
                lastRightOriginCol_ = payload->rightOriginCol;
                comparisonCompleted(payload->result);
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
    if (!busy()) return;
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消表格比较..."));
}

void TableCompareDialog::exportReport()
{
    if (!lastResult_.ok) return;
    QString selectedFilter;
    QString path = QFileDialog::getSaveFileName(
        this, text("导出表格比较报告"), QString(),
        text("CSV 文件 (*.csv);;HTML 差异报告 (*.html *.htm)"),
        &selectedFilter);
    if (path.isEmpty()) return;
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

void TableCompareDialog::comparisonCompleted(const tablecompare::TableCompareResult& result)
{
    const int prevGridRow = gridMode_ ? gridView_->currentRow() : -1;
    const int prevGridScroll = (gridMode_ && gridView_->leftView()->verticalScrollBar())
        ? gridView_->leftView()->verticalScrollBar()->value() : 0;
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
    gridView_->setResults(differences, equalRows,
                          lastResult_.headerA, lastResult_.headerB,
                          lastResult_.rightColumnOrder, lastOptions_.ignoredColumns,
                          isSideEditable(false), isSideEditable(true));
    gridView_->setHighlightNullToken(
        sqlitecompare::isSqlitePath(lastLeftPath_) || sqlitecompare::isSqlitePath(lastRightPath_));
    gridView_->setEditHint(tableui::editHintText(
        lastLeftPath_, lastRightPath_, isSideEditable(false), isSideEditable(true),
        !lastOptions_.fixedColumnWidths.isEmpty()));
    pairedResults_->refreshNavigation();
    if (prevGridRow >= 0 && prevGridRow < gridView_->rowCount()) {
        gridView_->selectRow(prevGridRow);
        if (gridView_->leftView()->verticalScrollBar()) {
            gridView_->leftView()->verticalScrollBar()->setValue(prevGridScroll);
        }
    } else {
        pairedResults_->selectFirstDifference();
        if (gridMode_) {
            gridView_->selectFirstDifference();
        }
    }
    tableui::syncNavigationBar(gridView_, pairedResults_, gridMode_,
                               lastResult_.progress.differencesFound, lastResult_.ok);
    updateFilterCount();
    updateCellDetail();
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(1000);
    updateSourceInfo();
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
    const bool hasKey = keyColumnSpin_->value() > 0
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
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    advancedAction_->setEnabled(!running);
    if (gridView_) gridView_->setBusy(running);
    updateResultActions();
    emit busyChanged();
}

void TableCompareDialog::updateResultActions()
{
    // 导出/打印只跟随当前展示的结果；切到失败页时立即禁用，切回成功页再恢复。
    const bool ready = canPrint();
    exportButton_->setEnabled(ready);
    exportAction_->setEnabled(ready);
    if (printPreviewAction_) printPreviewAction_->setEnabled(ready);
    if (exportPdfAction_) exportPdfAction_->setEnabled(ready);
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

bool TableCompareDialog::parseKeyColumns(QVector<int>* columns, QString* error) const
{
    columns->clear();
    QString input = additionalKeyColumnsEdit_->text().trimmed();
    input.replace(QLatin1Char(';'), QLatin1Char(','));
    input.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList values = input.split(QLatin1Char(','), Qt::SkipEmptyParts);
    const int primaryZeroBased = keyColumnSpin_->value() > 0 ? (keyColumnSpin_->value() - 1) : -1;
    for (int i = 0; i < values.size(); ++i) {
        bool ok = false;
        const int columnOne = values.at(i).toInt(&ok);
        const int columnZero = columnOne - 1;
        if (!ok || columnOne < 1 || columnOne > 4096 || columns->contains(columnZero)
            || columnZero == primaryZeroBased) {
            *error = text("附加关键列必须是 1 到 4096 之间且不重复的列编号（从 1 开始），以逗号分隔。");
            return false;
        }
        columns->append(columnZero);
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
        const int columnOne = values.at(i).toInt(&ok);
        const int columnZero = columnOne - 1;
        if (!ok || columnOne < 1 || columnOne > 4096 || columns->contains(columnZero)) {
            *error = text("忽略列必须是 1 到 4096 之间且不重复的列编号（从 1 开始），以逗号分隔。");
            return false;
        }
        if (keyColumns.contains(columnZero)) {
            *error = text("关键列不能同时设为忽略列。");
            return false;
        }
        columns->insert(columnZero);
    }
    return true;
}

void TableCompareDialog::updateSourceInfo()
{
    if (sourceInfoLabel_) {
        const QString info = tableui::sourceInfo(
            lastLeftPath_, lastRightPath_, lastOptions_, lastResult_);
        sourceInfoLabel_->setText(info);
        sourceInfoLabel_->setToolTip(info);
    }
}

void TableCompareDialog::refreshSheetTabs()
{
    if (!sheetTabs_) return;
    const QSignalBlocker block(sheetTabs_);
    while (sheetTabs_->count() > 0) sheetTabs_->removeTab(0);
    if (leftSheets_.isEmpty() || rightSheets_.isEmpty()) return;
    const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
    const auto pairs = xlsxcompare::sheetPairs(leftSheets_, rightSheets_);
    for (int i = 0; i < pairs.size(); ++i) {
        const auto& pair = pairs.at(i);
        const QString label = pair.left.isEmpty() ? pair.right
            : pair.right.isEmpty() ? pair.left
            : pair.left == pair.right ? pair.left
            : pair.left + text(" ↔ ") + pair.right;
        QString tip = text("左侧：") + (pair.left.isEmpty() ? text("（缺失）") : pair.left)
            + QLatin1Char('\n') + text("右侧：") + (pair.right.isEmpty() ? text("（缺失）") : pair.right);
        bool hasRun = false;
        bool differs = false;
        bool failed = false;
        for (const SheetRun& run : sheetRuns_) {
            if (run.leftSheet == pair.left && run.rightSheet == pair.right) {
                hasRun = true;
                failed = !run.result.ok;
                differs = failed || !run.result.equal || run.result.progress.differencesFound > 0;
                tip += QLatin1Char('\n') + (failed
                    ? (run.result.error.isEmpty() ? text("无法比较") : run.result.error)
                    : text("差异 %1 处").arg(run.result.progress.differencesFound));
                break;
            }
        }
        tableui::appendSheetTab(sheetTabs_, label, tip, hasRun, failed, differs, dark);
    }
    if (sheetRuns_.size() == pairs.size() + 1) {
        const SheetRun& srun = sheetRuns_.last();
        const bool differs = !srun.result.ok || !srun.result.equal || srun.result.progress.differencesFound > 0;
        tableui::appendSheetTab(
            sheetTabs_, sqlitecompare::schemaTabName(),
            srun.result.ok
                ? text("整库 DDL 结构差异（表/视图/索引/触发器）：%1 处").arg(srun.result.progress.differencesFound)
                : srun.result.error,
            true, !srun.result.ok, differs, dark);
    }
    int active = -1;
    if (activeSheetRun_ >= 0 && activeSheetRun_ < sheetTabs_->count()) {
        active = activeSheetRun_;
    }
    if (active < 0) {
        const QString left = xlsxSheetCombo_->currentData().toString();
        const QString right = rightSheetCombo_->currentData().toString();
        for (int i = 0; i < pairs.size(); ++i) {
            if (pairs.at(i).left == left && pairs.at(i).right == right) {
                active = i;
                break;
            }
        }
    }
    if (active < 0 && sheetTabs_->count() > 0) active = 0;
    sheetTabs_->setCurrentIndex(active);
}

void TableCompareDialog::refreshXlsxSheets()
{
    if (busy()) return;
    const auto populateSide = [](QComboBox* combo, const QString& path, QStringList* xlsxOut) {
        const QString prev = combo->currentText();
        combo->blockSignals(true);
        combo->clear();
        if (xlsxcompare::isSpreadsheetPath(path)) {
            QString err;
            const QStringList sheets = xlsxcompare::sheetNames(path, &err);
            if (xlsxOut) *xlsxOut = sheets;
            if (sheets.isEmpty()) {
                combo->addItem(text("无法读取工作表"));
                combo->setEnabled(false);
            } else {
                for (const QString& sheet : sheets) combo->addItem(sheet, sheet);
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
                for (int i = 0; i < tables.size(); ++i) combo->addItem(tables.at(i), i);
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
    leftSheets_.clear();
    rightSheets_.clear();
    const QString leftPathRaw = leftEdit_->text().trimmed();
    const QString rightPathRaw = rightEdit_->text().trimmed();
    const bool pathsChanged = (leftPathRaw != lastSheetLeftPath_ || rightPathRaw != lastSheetRightPath_);
    lastSheetLeftPath_ = leftPathRaw;
    lastSheetRightPath_ = rightPathRaw;
    if (pathsChanged) {
        // 路径已变化，旧工作簿的整簿结果不再对应当前页签，避免沿用旧的差异标记。
        sheetRuns_.clear();
        activeSheetRun_ = -1;
    }
    if (pathsChanged && !restoring_) userTouchedHeader_ = false;
    const bool showSheetRow = xlsxcompare::isSpreadsheetPath(leftPathRaw)
        || xlsxcompare::isSpreadsheetPath(rightPathRaw)
        || htmltable::isHtmlPath(leftPathRaw)
        || htmltable::isHtmlPath(rightPathRaw);
    if (sheetBar_) sheetBar_->setVisible(showSheetRow);
    const bool pairedWorkbooks = xlsxcompare::isSpreadsheetPath(leftPathRaw)
        && xlsxcompare::isSpreadsheetPath(rightPathRaw);
    const bool showSelectors = showSheetRow && !pairedWorkbooks && !(sheetRuns_.size() > 1);
    if (xlsxSheetLabel_) xlsxSheetLabel_->setVisible(showSelectors);
    if (rightSheetLabel_) rightSheetLabel_->setVisible(showSelectors);
    xlsxSheetCombo_->setVisible(showSelectors);
    rightSheetCombo_->setVisible(showSelectors);
    if (sheetTabs_) sheetTabs_->setVisible(false);

    populateSide(xlsxSheetCombo_, leftPathRaw, &leftSheets_);
    populateSide(rightSheetCombo_, rightPathRaw, &rightSheets_);

    if (!leftSheets_.isEmpty() && !rightSheets_.isEmpty()
        && !leftSheets_.contains(prevLeft) && !rightSheets_.contains(prevRight)) {
        for (const QString& sheet : leftSheets_) {
            if (!rightSheets_.contains(sheet)) continue;
            xlsxSheetCombo_->blockSignals(true);
            rightSheetCombo_->blockSignals(true);
            xlsxSheetCombo_->setCurrentText(sheet);
            rightSheetCombo_->setCurrentText(sheet);
            xlsxSheetCombo_->blockSignals(false);
            rightSheetCombo_->blockSignals(false);
            break;
        }
    }
    refreshSheetTabs();
    if (sheetTabs_) {
        sheetTabs_->setVisible(showSheetRow && !leftSheets_.isEmpty() && !rightSheets_.isEmpty()
                               && sheetTabs_->count() > 0);
    }
}

bool TableCompareDialog::showSheetRun(int index)
{
    if (index < 0 || index >= sheetRuns_.size()) return false;
    const SheetRun& run = sheetRuns_.at(index);
    activeSheetRun_ = index;
    lastResult_ = run.result;
    lastOptions_ = run.options;
    lastLeftSnapshot_ = run.leftSnap;
    lastRightSnapshot_ = run.rightSnap;
    lastLeftOriginRow_ = run.leftRow;
    lastLeftOriginCol_ = run.leftCol;
    lastRightOriginRow_ = run.rightRow;
    lastRightOriginCol_ = run.rightCol;
    {
        const QSignalBlocker leftBlock(xlsxSheetCombo_);
        const QSignalBlocker rightBlock(rightSheetCombo_);
        const QSignalBlocker tabBlock(sheetTabs_);
        const bool isSchema = (index == sheetRuns_.size() - 1
            && run.leftSheet == sqlitecompare::schemaTabName()
            && (sqlitecompare::isSqlitePath(lastLeftPath_) || sqlitecompare::isSqlitePath(lastRightPath_)));
        if (!isSchema && !run.leftSheet.isEmpty()) {
            const int at = xlsxSheetCombo_->findData(run.leftSheet);
            if (at >= 0) xlsxSheetCombo_->setCurrentIndex(at);
        } else {
            xlsxSheetCombo_->setCurrentIndex(-1);
        }
        if (!isSchema && !run.rightSheet.isEmpty()) {
            const int at = rightSheetCombo_->findData(run.rightSheet);
            if (at >= 0) rightSheetCombo_->setCurrentIndex(at);
        } else {
            rightSheetCombo_->setCurrentIndex(-1);
        }
        if (sheetTabs_ && index < sheetTabs_->count()) sheetTabs_->setCurrentIndex(index);
    }
    // 缺失侧下拉被清空后会失效；切回有效页时按当前选择恢复可用态（与 setRunning 保持一致）。
    if (!busy()) {
        xlsxSheetCombo_->setEnabled(xlsxSheetCombo_->currentData().isValid());
        rightSheetCombo_->setEnabled(rightSheetCombo_->currentData().isValid());
    }
    if (gridView_) {
        gridView_->setHighlightNullToken(
            sqlitecompare::isSqlitePath(lastLeftPath_) || sqlitecompare::isSqlitePath(lastRightPath_));
    }
    if (run.result.ok) {
        if (gridView_) gridView_->clearWriteError();
        pairedResults_->setEmptyText(text("尚未开始比较"));
        // 先按新结果重建摘要模型，再刷新空结果提示；否则旧行号会访问已替换的新结果。
        comparisonCompleted(run.result);
        pairedResults_->setResultAvailable(true);
        pairedResults_->selectFirstDifference();
        if (gridMode_) gridView_->selectFirstDifference();
    } else {
        const QString error = run.result.error.isEmpty() ? text("无法比较工作表。") : run.result.error;
        lastResult_ = tablecompare::TableCompareResult();
        model_->replaceResults({}, {}, {});
        if (gridView_) {
            gridView_->clearResults();
            gridView_->clearWriteError();
            // 即使当前处于摘要视图也保留错误条，切回网格时可直接看到同一错误。
            gridView_->showWriteError(error);
        }
        // 摘要视图下没有网格错误条，用空表提示区呈现同一具体错误，避免只剩“没有差异”的错觉。
        pairedResults_->setEmptyText(error);
        pairedResults_->setResultAvailable(false);
        pairedResults_->refreshNavigation();
        tableui::syncNavigationBar(gridView_, pairedResults_, gridMode_, 0, false);
        updateFilterCount();
        updateCellDetail();
        comparisonFailed(error);
    }
    updateResultActions();
    updateSourceInfo();
    return true;
}

bool TableCompareDialog::selectWorkbookSheet(int index)
{
    if (busy()) return false;
    if (leftSheets_.isEmpty() || rightSheets_.isEmpty()) return false;
    const auto pairs = xlsxcompare::sheetPairs(leftSheets_, rightSheets_);
    if (index == pairs.size() && sheetRuns_.size() == pairs.size() + 1) {
        return showSheetRun(index);
    }
    if (index < 0 || index >= pairs.size()) return false;
    const auto& pair = pairs.at(index);
    if (sheetRuns_.size() == pairs.size()
        || (sheetRuns_.size() == pairs.size() + 1 && sheetRuns_.last().leftSheet == sqlitecompare::schemaTabName())) {
        bool cacheMatches = true;
        for (int i = 0; i < pairs.size(); ++i) {
            if (sheetRuns_.at(i).leftSheet != pairs.at(i).left
                || sheetRuns_.at(i).rightSheet != pairs.at(i).right) {
                cacheMatches = false;
                break;
            }
        }
        if (cacheMatches) return showSheetRun(index);
    }
    activeSheetRun_ = index;
    {
        const QSignalBlocker leftBlock(xlsxSheetCombo_);
        const QSignalBlocker rightBlock(rightSheetCombo_);
        const int leftAt = xlsxSheetCombo_->findData(pair.left);
        const int rightAt = rightSheetCombo_->findData(pair.right);
        if (leftAt >= 0) xlsxSheetCombo_->setCurrentIndex(leftAt);
        if (rightAt >= 0) rightSheetCombo_->setCurrentIndex(rightAt);
    }
    notifyInputsChanged();
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    return true;
}

bool TableCompareDialog::startWorkbookCompare(const tablecompare::TableCompareOptions& base)
{
    if (leftSheets_.isEmpty() || rightSheets_.isEmpty()) return false;
    const auto pairs = xlsxcompare::sheetPairs(leftSheets_, rightSheets_);
    if (pairs.isEmpty()) return false;
    const QString leftPath = inputPath(false);
    const QString rightPath = inputPath(true);
    lastLeftPath_ = leftPath;
    lastRightPath_ = rightPath;
    lastOptions_ = base;
    lastResult_ = tablecompare::TableCompareResult();
    lastLeftSnapshot_ = atomicwriter::FileSnapshot();
    lastRightSnapshot_ = atomicwriter::FileSnapshot();
    lastLeftOriginRow_ = lastLeftOriginCol_ = 1;
    lastRightOriginRow_ = lastRightOriginCol_ = 1;
    const int wanted = activeSheetRun_;
    sheetRuns_.clear();
    activeSheetRun_ = -1;
    refreshSheetTabs();
    model_->replaceResults({}, {}, {});
    gridView_->clearResults();
    gridView_->clearWriteError();
    pairedResults_->setEmptyText(text("尚未开始比较"));
    pairedResults_->setResultAvailable(false);
    updateFilterCount();
    updateCellDetail();
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在读取工作簿并比较全部工作表..."));

    struct Payload {
        QVector<SheetRun> runs;
        atomicwriter::FileSnapshot leftSnap;
        atomicwriter::FileSnapshot rightSnap;
        QString error;
    };
    auto payload = std::make_shared<Payload>();
    taskHost_->start(
        [leftPath, rightPath, base, pairs, payload](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            sqlitecompare::ConnectionScope sqliteScope;
            constexpr quint64 kMaxEditableBytes = 64ull * 1024ull * 1024ull;
            if (QFileInfo(leftPath).size() <= static_cast<qint64>(kMaxEditableBytes)) {
                atomicwriter::captureSnapshot(leftPath, &payload->leftSnap, nullptr, kMaxEditableBytes);
            }
            if (QFileInfo(rightPath).size() <= static_cast<qint64>(kMaxEditableBytes)) {
                atomicwriter::captureSnapshot(rightPath, &payload->rightSnap, nullptr, kMaxEditableBytes);
            }
            bool any = false;
            int done = 0;
            for (const auto& pair : pairs) {
                if (canceled.load(std::memory_order_acquire)) break;
                SheetRun run;
                run.leftSheet = pair.left;
                run.rightSheet = pair.right;
                run.leftSnap = payload->leftSnap;
                run.rightSnap = payload->rightSnap;
                run.options = base;
                run.options.xlsxSheetName.clear();
                run.options.leftSheetName = pair.left;
                run.options.rightSheetName = pair.right;
                run.options.leftSheetMissing = pair.left.isEmpty();
                run.options.rightSheetMissing = pair.right.isEmpty();
                if (!pair.left.isEmpty() && pair.left == pair.right) {
                    run.options.xlsxSheetName = pair.left;
                }
                if (!pair.left.isEmpty()) {
                    xlsxcompare::sheetDimensionOrigin(
                        leftPath, pair.left, &run.leftRow, &run.leftCol);
                }
                if (!pair.right.isEmpty()) {
                    xlsxcompare::sheetDimensionOrigin(
                        rightPath, pair.right, &run.rightRow, &run.rightCol);
                }
                report(done, 1000, text("正在比较工作表 %1/%2：%3")
                    .arg(done + 1).arg(pairs.size()).arg(pair.left.isEmpty() ? pair.right : pair.left));
                if (pair.left.isEmpty() || pair.right.isEmpty()) {
                    // 配对后只有一侧存在该工作表：直接保留为失败页，不调用比较，也不回退到其他工作表。
                    run.result.ok = false;
                    if (pair.left.isEmpty() && pair.right.isEmpty()) {
                        run.result.error = text("左右两侧工作簿都缺少对应的工作表。");
                    } else if (pair.left.isEmpty()) {
                        run.result.error = text("左侧工作簿缺少工作表：") + pair.right;
                    } else {
                        run.result.error = text("右侧工作簿缺少工作表：") + pair.left;
                    }
                    if (payload->error.isEmpty()) payload->error = run.result.error;
                    payload->runs.append(run);
                    ++done;
                    report(done * 1000 / pairs.size(), 1000,
                           text("正在比较工作表 %1/%2：%3").arg(done).arg(pairs.size())
                               .arg(pair.left.isEmpty() ? pair.right : pair.left));
                    continue;
                }
                tableadapter::TableFileComparer adapter;
                if (!adapter.open(leftPath, rightPath, &run.result.error)) {
                    run.result.ok = false;
                } else {
                    run.result = adapter.compare(
                        [&canceled]() { return canceled.load(std::memory_order_acquire); },
                        run.options);
                }
                if (canceled.load(std::memory_order_acquire)) break;
                if (run.result.ok) any = true;
                else if (payload->error.isEmpty()) {
                    payload->error = run.result.error.isEmpty() ? text("无法比较工作表。") : run.result.error;
                }
                payload->runs.append(run);
                ++done;
                report(done * 1000 / pairs.size(), 1000,
                       text("正在比较工作表 %1/%2：%3").arg(done).arg(pairs.size())
                           .arg(pair.left.isEmpty() ? pair.right : pair.left));
            }
            if (!canceled.load(std::memory_order_acquire)
                && sqlitecompare::isSqlitePath(leftPath) && sqlitecompare::isSqlitePath(rightPath)) {
                SheetRun srun;
                srun.leftSheet = sqlitecompare::schemaTabName();
                srun.rightSheet = sqlitecompare::schemaTabName();
                srun.options = base;
                srun.options.leftSheetName = srun.leftSheet;
                srun.options.rightSheetName = srun.rightSheet;
                srun.options.xlsxSheetName = srun.leftSheet;
                srun.options.hasHeader = true;
                QString schemaErr;
                srun.result = sqlitecompare::buildSchemaDiffResult(leftPath, rightPath, &schemaErr);
                if (srun.result.ok) any = true;
                payload->runs.append(srun);
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = any && !payload->runs.isEmpty();
            out.canceled = canceled.load(std::memory_order_acquire);
            out.error = payload->error.isEmpty() ? text("无法比较工作簿。") : payload->error;
            return out;
        },
        [this, payload, wanted](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled) {
                comparisonCanceled();
            } else if (payload->runs.isEmpty()) {
                comparisonFailed(out.error);
            } else {
                sheetRuns_ = payload->runs;
                const auto pairs = xlsxcompare::sheetPairs(leftSheets_, rightSheets_);
                // 明确点选/重跑前停留的页签：即使失败也保留展示，不静默跳到首个成功页。
                int show = wanted >= 0 && wanted < sheetRuns_.size() ? wanted : -1;
                if (show < 0) {
                    const QString left = xlsxSheetCombo_->currentData().toString();
                    const QString right = rightSheetCombo_->currentData().toString();
                    for (int i = 0; i < pairs.size() && i < sheetRuns_.size(); ++i) {
                        if (pairs.at(i).left == left && pairs.at(i).right == right) {
                            show = i;
                            break;
                        }
                    }
                }
                if (show < 0) {
                    for (int i = 0; i < sheetRuns_.size(); ++i) {
                        if (sheetRuns_.at(i).result.ok) { show = i; break; }
                    }
                }
                if (show < 0 && !sheetRuns_.isEmpty()) show = 0;
                activeSheetRun_ = show;
                refreshSheetTabs();
                if (show >= 0) showSheetRun(show);
            }
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
    return true;
}

