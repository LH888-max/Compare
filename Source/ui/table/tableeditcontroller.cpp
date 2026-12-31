#include "tableeditcontroller.h"
#include "tablesessionstate.h"
#include "apptheme_tokens.h"
#include "asynctaskhost.h"
#include "htmltableparser.h"
#include "jsonl_table_adapter.h"
#include "pairedresultview.h"
#include "printbus.h"
#include "tablegridview.h"
#include "tablehelpers.h"
#include "tablereport.h"
#include "tableresultmodel.h"
#include "xls_table_adapter.h"
#include "xlsx_table_adapter.h"
#include "i18n.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QTreeWidget>

using tableui::columnLabel;
using tableui::rowText;

TableEditAndExportController::TableEditAndExportController(QObject* parent) : QObject(parent) {}

int TableEditAndExportController::physicalColumnForSide(const WriteContext& ctx, int logicalCol, bool rightSide) const
{
    if (logicalCol < 0) return -1;
    if (!rightSide || ctx.result.rightColumnOrder.isEmpty()) return logicalCol;
    return logicalCol < ctx.result.rightColumnOrder.size() ? ctx.result.rightColumnOrder.at(logicalCol) : -1;
}

bool TableEditAndExportController::isSideEditable(const WriteContext& ctx, bool rightSide) const
{
    if (ctx.options.delimiter == '\0' || !ctx.options.fixedColumnWidths.isEmpty()) return false;
    const QString path = rightSide ? ctx.rightPath : ctx.leftPath;
    return !path.isEmpty()
        && !htmltable::isHtmlPath(path)
        && !jsonlcompare::isJsonlPath(path)
        && (!xlsxcompare::isSpreadsheetPath(path) || xlsxcompare::isXlsxPath(path));
}

QString TableEditAndExportController::effectiveSheetForSide(const WriteContext& ctx, bool rightSide) const
{
    const QString side = rightSide ? ctx.options.rightSheetName : ctx.options.leftSheetName;
    return !side.isEmpty() ? side : ctx.options.xlsxSheetName;
}

bool TableEditAndExportController::readFullCellForSide(const WriteContext& ctx,
                                                       const tablecompare::TableDifference& diff,
                                                       int logicalCol,
                                                       bool rightSide,
                                                       QString* valueOut,
                                                       QString* error) const
{
    const quint64 targetRow = rightSide ? diff.rowB : diff.rowA;
    const QString targetPath = rightSide ? ctx.rightPath : ctx.leftPath;
    const int physCol = physicalColumnForSide(ctx, logicalCol, rightSide);
    if (targetRow == 0 || targetPath.isEmpty() || physCol < 0) {
        if (error) *error = i18n::tr("当前行或映射列在该侧不存在对应物理单元格。");
        return false;
    }
    if (xlsxcompare::isSpreadsheetPath(targetPath)) {
        const int originRow = rightSide ? ctx.rightOriginRow : ctx.leftOriginRow;
        const int originCol = rightSide ? ctx.rightOriginCol : ctx.leftOriginCol;
        xlsxcompare::ReadOptions opts;
        opts.mergeMode = ctx.options.mergeMode == 1 ? xlsxcompare::MergeMode::TopLeft : xlsxcompare::MergeMode::ExpandFill;
        opts.formulaMode = ctx.options.formulaMode == 1 ? xlsxcompare::FormulaMode::FormulaText : xlsxcompare::FormulaMode::CachedValue;
        return xlsxcompare::readCellFromXlsx(targetPath, effectiveSheetForSide(ctx, rightSide),
                                             originRow + static_cast<int>(targetRow) - 1, originCol + physCol,
                                             valueOut, error, opts);
    }
    const char delim = rightSide ? (ctx.options.delimiterB ? ctx.options.delimiterB : ctx.options.delimiter) : ctx.options.delimiter;
    return tablecompare::readCsvCell(targetPath, delim, targetRow, physCol, valueOut, error);
}

void TableEditAndExportController::startCopyGridCellTask(
    comparetask::AsyncTaskHost* taskHost,
    const WriteContext& ctx,
    const tablecompare::TableDifference& diff,
    int dataCol,
    bool leftToRight,
    const std::function<void(bool ok, const QString& err, bool dstRight,
                             const atomicwriter::FileSnapshot& snap,
                             quint64 dstRow, int dstPhysCol)>& onDone,
    QString* immediateErrorOut,
    quint64 dstInsertRow1Based)
{
    const bool srcRight = !leftToRight, dstRight = leftToRight;
    const quint64 srcRow = srcRight ? diff.rowB : diff.rowA;
    const quint64 dstRow = dstRight ? diff.rowB : diff.rowA;
    const int srcPhysCol = physicalColumnForSide(ctx, dataCol, srcRight);
    const int dstPhysCol = physicalColumnForSide(ctx, dataCol, dstRight);
    const QString srcPath = srcRight ? ctx.rightPath : ctx.leftPath;
    const QString dstPath = dstRight ? ctx.rightPath : ctx.leftPath;
    const bool fixedReadOnly = (ctx.options.delimiter == '\0' || !ctx.options.fixedColumnWidths.isEmpty());
    const bool bothMissing = (srcRow == 0 && dstRow == 0);
    const bool needSrcRead = (srcRow > 0);
    if (bothMissing || (needSrcRead && srcPhysCol < 0) || dstPhysCol < 0
        || (needSrcRead && srcPath.isEmpty()) || dstPath.isEmpty() || fixedReadOnly
        || (needSrcRead && jsonlcompare::isJsonlPath(srcPath)) || !isSideEditable(ctx, dstRight)) {
        if (immediateErrorOut) {
            *immediateErrorOut = fixedReadOnly
                ? i18n::tr("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
                : (!isSideEditable(ctx, dstRight)
                       ? (xlscompare::isXlsPath(dstPath)
                              ? i18n::tr("旧版 Excel（.xls）工作簿当前为只读格式，暂不支持直接保存修改；请另存为 .xlsx 或 .csv 后再编辑。")
                              : i18n::tr("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。"))
                       : (needSrcRead && jsonlcompare::isJsonlPath(srcPath)
                              ? i18n::tr("暂不支持直接从 JSONL 源单元格跨侧写回。")
                              : i18n::tr("当前单元格无法跨侧复制（目标侧不存在对应列）。")));
        }
        return;
    }
    const QString srcSheet = effectiveSheetForSide(ctx, srcRight);
    const QString dstSheet = effectiveSheetForSide(ctx, dstRight);
    const int srcOriginRow = srcRight ? ctx.rightOriginRow : ctx.leftOriginRow;
    const int srcOriginCol = srcRight ? ctx.rightOriginCol : ctx.leftOriginCol;
    const int dstOriginRow = dstRight ? ctx.rightOriginRow : ctx.leftOriginRow;
    const int dstOriginCol = dstRight ? ctx.rightOriginCol : ctx.leftOriginCol;
    const char srcDelim = srcRight ? (ctx.options.delimiterB ? ctx.options.delimiterB : ctx.options.delimiter) : ctx.options.delimiter;
    const char dstDelim = dstRight ? (ctx.options.delimiterB ? ctx.options.delimiterB : ctx.options.delimiter) : ctx.options.delimiter;
    xlsxcompare::ReadOptions readOpts;
    readOpts.mergeMode = ctx.options.mergeMode == 1 ? xlsxcompare::MergeMode::TopLeft : xlsxcompare::MergeMode::ExpandFill;
    readOpts.formulaMode = ctx.options.formulaMode == 1 ? xlsxcompare::FormulaMode::FormulaText : xlsxcompare::FormulaMode::CachedValue;
    const atomicwriter::FileSnapshot expectedSnap = dstRight ? ctx.rightSnap : ctx.leftSnap;
    auto updatedSnap = std::make_shared<atomicwriter::FileSnapshot>();
    const quint64 effectiveDstRow = dstRow > 0 ? dstRow : (dstInsertRow1Based > 0 ? dstInsertRow1Based : (ctx.options.hasHeader ? 2 : 1));

    taskHost->start(
        [srcPath, dstPath, srcSheet, dstSheet, srcRow, dstRow, effectiveDstRow, srcPhysCol, dstPhysCol,
         srcOriginRow, srcOriginCol, dstOriginRow, dstOriginCol, srcDelim, dstDelim,
         readOpts, expectedSnap, updatedSnap](const std::atomic_bool&, const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            QString val, err;
            if (srcRow > 0) {
                const bool readOk = xlsxcompare::isSpreadsheetPath(srcPath)
                    ? xlsxcompare::readCellFromXlsx(srcPath, srcSheet, srcOriginRow + static_cast<int>(srcRow) - 1, srcOriginCol + srcPhysCol, &val, &err, readOpts)
                    : tablecompare::readCsvCell(srcPath, srcDelim, srcRow, srcPhysCol, &val, &err);
                if (!readOk) { out.ok = false; out.error = err; return out; }
            }
            const atomicwriter::FileSnapshot* snapPtr = expectedSnap.valid ? &expectedSnap : nullptr;
            const bool dstXlsx = xlsxcompare::isXlsxPath(dstPath);
            if (dstRow == 0) {
                out.ok = dstXlsx
                    ? xlsxcompare::insertRowToXlsx(dstPath, dstSheet, dstOriginRow + static_cast<int>(effectiveDstRow) - 1,
                                                   {{dstOriginCol + dstPhysCol, val}}, snapPtr, updatedSnap.get(), &err)
                    : tablecompare::insertCsvRowAtomically(dstPath, dstDelim, effectiveDstRow,
                                                           {{dstPhysCol, val}}, &err, snapPtr, updatedSnap.get());
            } else {
                out.ok = dstXlsx
                    ? xlsxcompare::writeCellToXlsx(dstPath, dstSheet, dstOriginRow + static_cast<int>(dstRow) - 1, dstOriginCol + dstPhysCol, val, snapPtr, updatedSnap.get(), &err)
                    : tablecompare::updateCsvCellAtomically(dstPath, dstDelim, dstRow, dstPhysCol, val, &err, snapPtr, updatedSnap.get());
            }
            out.error = err;
            return out;
        },
        [onDone, dstRight, effectiveDstRow, dstPhysCol, updatedSnap](const comparetask::AsyncTaskOutcome& out) {
            if (onDone) onDone(out.ok, out.error, dstRight, *updatedSnap, effectiveDstRow, dstPhysCol);
        });
}

void TableEditAndExportController::startCopyGridRowTask(
    comparetask::AsyncTaskHost* taskHost,
    const WriteContext& ctx,
    const tablecompare::TableDifference& diff,
    int dataColCount,
    bool leftToRight,
    const std::function<void(bool ok, const QString& err, bool dstRight,
                             const atomicwriter::FileSnapshot& snap,
                             quint64 dstRow)>& onDone,
    QString* immediateErrorOut,
    quint64 dstInsertRow1Based)
{
    const bool srcRight = !leftToRight, dstRight = leftToRight;
    const quint64 srcRow = srcRight ? diff.rowB : diff.rowA;
    const quint64 dstRow = dstRight ? diff.rowB : diff.rowA;
    const QString srcPath = srcRight ? ctx.rightPath : ctx.leftPath;
    const QString dstPath = dstRight ? ctx.rightPath : ctx.leftPath;
    const bool fixedReadOnly = (ctx.options.delimiter == '\0' || !ctx.options.fixedColumnWidths.isEmpty());
    if (srcRow == 0 && dstRow > 0) {
        startDeleteGridRowTask(taskHost, ctx, dstRight, dstRow, onDone, immediateErrorOut);
        return;
    }
    if (srcRow == 0 || srcPath.isEmpty() || dstPath.isEmpty() || fixedReadOnly
        || jsonlcompare::isJsonlPath(srcPath) || !isSideEditable(ctx, dstRight)) {
        if (immediateErrorOut) {
            *immediateErrorOut = fixedReadOnly
                ? i18n::tr("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
                : (!isSideEditable(ctx, dstRight)
                       ? (xlscompare::isXlsPath(dstPath)
                              ? i18n::tr("旧版 Excel（.xls）工作簿当前为只读格式，暂不支持直接保存修改；请另存为 .xlsx 或 .csv 后再编辑。")
                              : i18n::tr("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。"))
                       : (jsonlcompare::isJsonlPath(srcPath)
                              ? i18n::tr("暂不支持直接从 JSONL 源单元格跨侧写回。")
                              : i18n::tr("当前行无法跨侧整行复制。")));
        }
        return;
    }
    QVector<QPair<int, int>> colPairs;
    colPairs.reserve(dataColCount);
    for (int c = 0; c < dataColCount; ++c) {
        const int sp = physicalColumnForSide(ctx, c, srcRight);
        const int dp = physicalColumnForSide(ctx, c, dstRight);
        if (sp >= 0 && dp >= 0) colPairs.append({sp, dp});
    }
    if (colPairs.isEmpty()) return;
    const QString srcSheet = effectiveSheetForSide(ctx, srcRight);
    const QString dstSheet = effectiveSheetForSide(ctx, dstRight);
    const int srcOriginRow = srcRight ? ctx.rightOriginRow : ctx.leftOriginRow;
    const int dstOriginRow = dstRight ? ctx.rightOriginRow : ctx.leftOriginRow;
    const int dstOriginCol = dstRight ? ctx.rightOriginCol : ctx.leftOriginCol;
    const char srcDelim = srcRight ? (ctx.options.delimiterB ? ctx.options.delimiterB : ctx.options.delimiter) : ctx.options.delimiter;
    const char dstDelim = dstRight ? (ctx.options.delimiterB ? ctx.options.delimiterB : ctx.options.delimiter) : ctx.options.delimiter;
    xlsxcompare::ReadOptions readOpts;
    readOpts.mergeMode = ctx.options.mergeMode == 1 ? xlsxcompare::MergeMode::TopLeft : xlsxcompare::MergeMode::ExpandFill;
    readOpts.formulaMode = ctx.options.formulaMode == 1 ? xlsxcompare::FormulaMode::FormulaText : xlsxcompare::FormulaMode::CachedValue;
    const atomicwriter::FileSnapshot expectedSnap = dstRight ? ctx.rightSnap : ctx.leftSnap;
    auto updatedSnap = std::make_shared<atomicwriter::FileSnapshot>();
    const quint64 effectiveDstRow = dstRow > 0 ? dstRow : (dstInsertRow1Based > 0 ? dstInsertRow1Based : (ctx.options.hasHeader ? 2 : 1));

    taskHost->start(
        [srcPath, dstPath, srcSheet, dstSheet, srcRow, dstRow, effectiveDstRow, colPairs,
         srcOriginRow, dstOriginRow, dstOriginCol, srcDelim, dstDelim,
         readOpts, expectedSnap, updatedSnap](const std::atomic_bool&, const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            QStringList srcFields;
            QString err;
            const bool readOk = xlsxcompare::isSpreadsheetPath(srcPath)
                ? xlsxcompare::readRowFromXlsx(srcPath, srcSheet, srcOriginRow + static_cast<int>(srcRow) - 1, 0, &srcFields, &err, readOpts)
                : tablecompare::readCsvRow(srcPath, srcDelim, srcRow, &srcFields, &err);
            if (!readOk) { out.ok = false; out.error = err; return out; }
            QVector<QPair<int, QString>> updates;
            updates.reserve(colPairs.size());
            const bool dstXlsx = xlsxcompare::isXlsxPath(dstPath);
            for (const auto& pair : colPairs) {
                const QString val = pair.first < srcFields.size() ? srcFields.at(pair.first) : QString();
                updates.append({dstXlsx ? (dstOriginCol + pair.second) : pair.second, val});
            }
            const atomicwriter::FileSnapshot* snapPtr = expectedSnap.valid ? &expectedSnap : nullptr;
            if (dstRow == 0) {
                out.ok = dstXlsx
                    ? xlsxcompare::insertRowToXlsx(dstPath, dstSheet, dstOriginRow + static_cast<int>(effectiveDstRow) - 1, updates, snapPtr, updatedSnap.get(), &err)
                    : tablecompare::insertCsvRowAtomically(dstPath, dstDelim, effectiveDstRow, updates, &err, snapPtr, updatedSnap.get());
            } else {
                out.ok = dstXlsx
                    ? xlsxcompare::writeCellsToXlsx(dstPath, dstSheet, dstOriginRow + static_cast<int>(dstRow) - 1, updates, snapPtr, updatedSnap.get(), &err)
                    : tablecompare::updateCsvCellsAtomically(dstPath, dstDelim, dstRow, updates, &err, snapPtr, updatedSnap.get());
            }
            out.error = err;
            return out;
        },
        [onDone, dstRight, effectiveDstRow, updatedSnap](const comparetask::AsyncTaskOutcome& out) {
            if (onDone) onDone(out.ok, out.error, dstRight, *updatedSnap, effectiveDstRow);
        });
}

void TableEditAndExportController::startDeleteGridRowTask(
    comparetask::AsyncTaskHost* taskHost,
    const WriteContext& ctx,
    bool rightSide,
    quint64 targetRow1Based,
    const std::function<void(bool ok, const QString& err, bool dstRight,
                             const atomicwriter::FileSnapshot& snap,
                             quint64 deletedRow)>& onDone,
    QString* immediateErrorOut)
{
    const QString dstPath = rightSide ? ctx.rightPath : ctx.leftPath;
    const bool fixedReadOnly = (ctx.options.delimiter == '\0' || !ctx.options.fixedColumnWidths.isEmpty());
    if (targetRow1Based == 0 || dstPath.isEmpty() || fixedReadOnly || !isSideEditable(ctx, rightSide)) {
        if (immediateErrorOut) {
            *immediateErrorOut = fixedReadOnly
                ? i18n::tr("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
                : (!isSideEditable(ctx, rightSide)
                       ? (xlscompare::isXlsPath(dstPath)
                              ? i18n::tr("旧版 Excel（.xls）工作簿当前为只读格式，暂不支持直接保存修改；请另存为 .xlsx 或 .csv 后再编辑。")
                              : i18n::tr("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。"))
                       : i18n::tr("当前行无法删除。"));
        }
        return;
    }
    const bool dstXlsx = xlsxcompare::isXlsxPath(dstPath);
    const QString dstSheet = effectiveSheetForSide(ctx, rightSide);
    const int dstOriginRow = rightSide ? ctx.rightOriginRow : ctx.leftOriginRow;
    const char dstDelim = rightSide ? (ctx.options.delimiterB ? ctx.options.delimiterB : ctx.options.delimiter) : ctx.options.delimiter;
    const atomicwriter::FileSnapshot expectedSnap = rightSide ? ctx.rightSnap : ctx.leftSnap;
    auto updatedSnap = std::make_shared<atomicwriter::FileSnapshot>();

    taskHost->start(
        [dstPath, dstXlsx, dstSheet, dstOriginRow, targetRow1Based, dstDelim, expectedSnap, updatedSnap](
            const std::atomic_bool&, const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            QString err;
            const atomicwriter::FileSnapshot* snapPtr = expectedSnap.valid ? &expectedSnap : nullptr;
            out.ok = dstXlsx
                ? xlsxcompare::deleteRowFromXlsx(dstPath, dstSheet, dstOriginRow + static_cast<int>(targetRow1Based) - 1, snapPtr, updatedSnap.get(), &err)
                : tablecompare::deleteCsvRowAtomically(dstPath, dstDelim, targetRow1Based, &err, snapPtr, updatedSnap.get());
            out.error = err;
            return out;
        },
        [onDone, rightSide, targetRow1Based, updatedSnap](const comparetask::AsyncTaskOutcome& out) {
            if (onDone) onDone(out.ok, out.error, rightSide, *updatedSnap, targetRow1Based);
        });
}

void TableEditAndExportController::startWriteSideCellsTask(
    comparetask::AsyncTaskHost* taskHost,
    const WriteContext& ctx,
    bool rightSide,
    quint64 targetRow1Based,
    const QVector<QPair<int, QString>>& logicalColValues,
    const std::function<void(bool ok, const QString& err, bool dstRight,
                             const atomicwriter::FileSnapshot& snap)>& onDone,
    QString* immediateErrorOut)
{
    const QString targetPath = rightSide ? ctx.rightPath : ctx.leftPath;
    const bool fixedReadOnly = (ctx.options.delimiter == '\0' || !ctx.options.fixedColumnWidths.isEmpty());
    if (targetPath.isEmpty() || fixedReadOnly || !isSideEditable(ctx, rightSide)) {
        if (immediateErrorOut) {
            *immediateErrorOut = fixedReadOnly
                ? i18n::tr("固定宽度模式当前为只读视图，请另存为 CSV 或 XLSX 后再编辑。")
                : (xlscompare::isXlsPath(targetPath)
                       ? i18n::tr("旧版 Excel（.xls）工作簿当前为只读格式，暂不支持直接保存修改；请另存为 .xlsx 或 .csv 后再编辑。")
                       : i18n::tr("当前表格为只读格式，请另存为 XLSX 或 CSV 后再编辑。"));
        }
        return;
    }
    const bool isXlsx = xlsxcompare::isXlsxPath(targetPath);
    const int originRow = rightSide ? ctx.rightOriginRow : ctx.leftOriginRow;
    const int originCol = rightSide ? ctx.rightOriginCol : ctx.leftOriginCol;
    QVector<QPair<int, QString>> physUpdates;
    physUpdates.reserve(logicalColValues.size());
    for (const auto& entry : logicalColValues) {
        const int phys = physicalColumnForSide(ctx, entry.first, rightSide);
        if (phys >= 0) physUpdates.append({isXlsx ? (originCol + phys) : phys, entry.second});
    }
    if (physUpdates.isEmpty()) {
        if (immediateErrorOut) *immediateErrorOut = i18n::tr("当前行或映射列在该侧不存在对应物理记录。");
        return;
    }
    const QString sheetName = effectiveSheetForSide(ctx, rightSide);
    const char delim = rightSide ? (ctx.options.delimiterB ? ctx.options.delimiterB : ctx.options.delimiter) : ctx.options.delimiter;
    const atomicwriter::FileSnapshot expectedSnap = rightSide ? ctx.rightSnap : ctx.leftSnap;
    auto updatedSnap = std::make_shared<atomicwriter::FileSnapshot>();

    taskHost->start(
        [targetPath, isXlsx, sheetName, originRow, targetRow1Based, delim, physUpdates, expectedSnap, updatedSnap](
            const std::atomic_bool&, const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            QString err;
            const atomicwriter::FileSnapshot* snapPtr = expectedSnap.valid ? &expectedSnap : nullptr;
            out.ok = isXlsx
                ? xlsxcompare::writeCellsToXlsx(targetPath, sheetName, originRow + static_cast<int>(targetRow1Based) - 1, physUpdates, snapPtr, updatedSnap.get(), &err)
                : tablecompare::updateCsvCellsAtomically(targetPath, delim, targetRow1Based, physUpdates, &err, snapPtr, updatedSnap.get());
            out.error = err;
            return out;
        },
        [onDone, rightSide, updatedSnap](const comparetask::AsyncTaskOutcome& out) {
            if (onDone) onDone(out.ok, out.error, rightSide, *updatedSnap);
        });
}

bool TableEditAndExportController::pasteTableText(bool rightSide,
                                                  const QString& rawText,
                                                  QComboBox* delimiterCombo,
                                                  QWidget* fixedWidthsEdit,
                                                  QWidget* autoDetectWidthsBtn,
                                                  QString* filePathOut,
                                                  QString* statusOut)
{
    if (rawText.trimmed().isEmpty()) return false;
    if (!clipboardTempDir_) clipboardTempDir_ = std::make_unique<QTemporaryDir>();
    if (!clipboardTempDir_->isValid()) {
        if (statusOut) *statusOut = i18n::tr("无法创建临时目录存放剪贴板表格数据。");
        return false;
    }
    const bool hasTab = rawText.contains(QLatin1Char('\t'));
    const QString fileName = QStringLiteral("clipboard_%1.%2")
        .arg(rightSide ? QStringLiteral("right") : QStringLiteral("left"))
        .arg(hasTab ? QStringLiteral("tsv") : QStringLiteral("csv"));
    const QString filePath = clipboardTempDir_->filePath(fileName);
    QString writeErr;
    if (!atomicwriter::writeBytes(filePath, rawText.toUtf8(), &writeErr)) {
        if (statusOut) *statusOut = i18n::tr("写入剪贴板表格失败：") + writeErr;
        return false;
    }
    const int delimVal = hasTab ? static_cast<int>('\t') : static_cast<int>(tablecompare::detectDelimiter(filePath, ','));
    const int idx = delimiterCombo->findData(delimVal);
    if (idx >= 0) {
        const QSignalBlocker block(delimiterCombo);
        delimiterCombo->setCurrentIndex(idx);
        if (fixedWidthsEdit) fixedWidthsEdit->setVisible(false);
        if (autoDetectWidthsBtn) autoDetectWidthsBtn->setVisible(false);
    }
    if (filePathOut) *filePathOut = filePath;
    if (statusOut) *statusOut = rightSide ? i18n::tr("已从剪贴板载入右侧表格。") : i18n::tr("已从剪贴板载入左侧表格。");
    return true;
}

void TableEditAndExportController::updateCellDetail(QWidget* detailPane,
                                                    QLabel* detailTitleLabel,
                                                    QTreeWidget* detailTree,
                                                    QSplitter* contentSplitter,
                                                    bool detailChecked,
                                                    bool gridMode,
                                                    TableGridView* gridView,
                                                    TableResultModel* model,
                                                    const tablecompare::TableDifference* diff,
                                                    const tablecompare::TableTextArena* arena,
                                                    const QSet<int>& unimportantColumns)
{
    if (!detailPane || !detailTree || !detailTitleLabel) return;
    const int activeRows = gridMode && gridView ? gridView->rowCount() : model->rowCount();
    detailPane->setVisible(detailChecked && activeRows > 0);
    detailTree->clear();
    if (activeRows <= 0) return;
    if (!diff) {
        detailTitleLabel->setText(i18n::tr("单元格详情：未选中行"));
        return;
    }
    const QString kindTitle = diff->isMinor
        ? i18n::tr("修改（次要）")
        : tablecompare::differenceKindName(diff->kind);
    const QString keyStr = diff->keyText(arena);
    detailTitleLabel->setText(i18n::tr("单元格详情 · %1 · 左侧行 %2 / 右侧行 %3 · 键 %4")
                                  .arg(kindTitle)
                                  .arg(rowText(diff->rowA)).arg(rowText(diff->rowB))
                                  .arg(keyStr.isEmpty() ? i18n::tr("-") : keyStr));
    const QStringList& headers = model->headers();
    const bool dark = apptheme::isAppDarkPalette();
    const QColor diffTint = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor minorTint = apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark);
    const QVector<int> previewCols = diff->previewColumns();
    const QVector<int>& cols = !diff->changedColumns.isEmpty() ? diff->changedColumns : previewCols;
    if (cols.isEmpty()) {
        auto* item = new QTreeWidgetItem(detailTree);
        const QString prevA = diff->previewText(arena, false);
        const QString prevB = diff->previewText(arena, true);
        item->setText(0, i18n::tr("整行"));
        item->setText(1, prevA.isEmpty() ? i18n::tr("<无>") : prevA);
        item->setText(2, prevB.isEmpty() ? i18n::tr("<无>") : prevB);
        item->setText(3, kindTitle);
        item->setData(0, Qt::UserRole, -1);
    } else {
        for (int col : cols) {
            const bool hasA = diff->rowA > 0 && col < diff->fieldCountA;
            const bool hasB = diff->rowB > 0 && col < diff->fieldCountB;
            const QString valA = !hasA ? i18n::tr("<缺失>")
                : (col < diff->cellCount(false) && arena ? diff->fieldPreviewText(arena, col, false) : QString(QChar(0x2026)));
            const QString valB = !hasB ? i18n::tr("<缺失>")
                : (col < diff->cellCount(true) && arena ? diff->fieldPreviewText(arena, col, true) : QString(QChar(0x2026)));
            const bool colUnimportant = unimportantColumns.contains(col);
            QString note;
            if (!hasA && hasB) note = i18n::tr("仅右侧存在");
            else if (hasA && !hasB) note = i18n::tr("仅左侧存在");
            else if (valA == valB) note = i18n::tr("相同");
            else {
                bool okA = false, okB = false;
                const double numA = valA.trimmed().toDouble(&okA);
                const double numB = valB.trimmed().toDouble(&okB);
                note = (okA && okB)
                    ? i18n::tr("数值差 %1%2").arg(numB - numA >= 0.0 ? QStringLiteral("+") : QString()).arg(QString::number(numB - numA, 'g', 10))
                    : i18n::tr("内容不同");
            }
            if (colUnimportant) note += i18n::tr("（不重要列）");
            auto* item = new QTreeWidgetItem(detailTree);
            item->setText(0, columnLabel(col, headers));
            item->setText(1, valA);
            item->setText(2, valB);
            item->setText(3, note);
            item->setData(0, Qt::UserRole, col);
            if (diff->changedColumns.contains(col)) {
                const QColor tint = (colUnimportant || diff->isMinor) ? minorTint : diffTint;
                item->setBackground(1, tint);
                item->setBackground(2, tint);
            }
        }
    }
    if (contentSplitter && contentSplitter->sizes().value(1) == 0) {
        const int totalH = qMax(240, contentSplitter->height());
        const int detailH = qBound(88, totalH / 4, 140);
        contentSplitter->setSizes({totalH - detailH, detailH});
    }
}

void TableEditAndExportController::showColumnsMenu(QWidget* parent,
                                                   const QPoint& globalPos,
                                                   bool gridMode,
                                                   bool rightPane,
                                                   int dataColumn,
                                                   TableGridView* gridView,
                                                   PairedResultView* pairedResults,
                                                   TableResultModel* model,
                                                   const TableSheetCoordinator* sheets,
                                                   const TableSheetCoordinator::OptionsControls& opts,
                                                   const ColumnsMenuCallbacks& cb)
{
    QMenu menu(parent);
    if (gridMode && gridView && gridView->dataColumnCount() > 0) {
        const int column = (dataColumn >= 0 && dataColumn < gridView->dataColumnCount()) ? dataColumn : -1;
        if (column >= 0) {
            menu.addAction(gridView->headerFor(column, rightPane))->setEnabled(false);
            const int primary = opts.keyColumnSpin->value() - 1;
            QAction* primaryAct = menu.addAction(i18n::tr("设为主关键列"));
            primaryAct->setObjectName(QStringLiteral("tableHeaderPrimaryKeyAction"));
            primaryAct->setCheckable(true);
            primaryAct->setChecked(primary == column);
            QObject::connect(primaryAct, &QAction::triggered, parent, [column, primary, cb](bool checked) {
                if (checked && primary != column) {
                    if (cb.setPrimaryKey && cb.setPrimaryKey(column) && cb.scheduleCompare) cb.scheduleCompare();
                } else if (!checked && primary == column) {
                    if (cb.clearPrimaryKey && cb.clearPrimaryKey() && cb.scheduleCompare) cb.scheduleCompare();
                }
            });
            QVector<int> extra;
            QString err;
            const bool extraOk = sheets->parseKeyColumns(opts.keyColumnSpin, opts.additionalKeyColumnsEdit, &extra, &err);
            QAction* extraAct = menu.addAction(i18n::tr("加入附加关键列"));
            extraAct->setObjectName(QStringLiteral("tableHeaderAdditionalKeyAction"));
            extraAct->setCheckable(true);
            extraAct->setEnabled(extraOk);
            extraAct->setChecked(extraOk && extra.contains(column));
            QObject::connect(extraAct, &QAction::triggered, parent, [column, cb](bool checked) {
                if (cb.setAdditionalKey && cb.setAdditionalKey(column, checked) && cb.scheduleCompare) cb.scheduleCompare();
            });
            QSet<int> ignored;
            const bool ignoredOk = sheets->parseIgnoredColumns(opts.ignoredColumnsEdit, {}, &ignored, &err);
            QAction* ignoreAct = menu.addAction(i18n::tr("忽略本列"));
            ignoreAct->setObjectName(QStringLiteral("tableHeaderIgnoreColAction"));
            ignoreAct->setCheckable(true);
            ignoreAct->setEnabled(ignoredOk);
            ignoreAct->setChecked(ignoredOk && ignored.contains(column));
            QObject::connect(ignoreAct, &QAction::triggered, parent, [column, cb](bool checked) {
                if (cb.setIgnored && cb.setIgnored(column, checked) && cb.scheduleCompare) cb.scheduleCompare();
            });
            QSet<int> unimportant;
            const bool unimportantOk = sheets->parseUnimportantColumns(opts.unimportantColumnsEdit, {}, &unimportant, &err);
            QAction* unimportantAct = menu.addAction(i18n::tr("设为不重要列"));
            unimportantAct->setObjectName(QStringLiteral("tableHeaderUnimportantColAction"));
            unimportantAct->setCheckable(true);
            unimportantAct->setEnabled(unimportantOk);
            unimportantAct->setChecked(unimportantOk && unimportant.contains(column));
            QObject::connect(unimportantAct, &QAction::triggered, parent, [column, cb](bool checked) {
                if (cb.setUnimportant && cb.setUnimportant(column, checked) && cb.scheduleCompare) cb.scheduleCompare();
            });
            QMenu* typeMenu = menu.addMenu(i18n::tr("列数据类型"));
            auto* group = new QActionGroup(typeMenu);
            group->setExclusive(true);
            int tolKind = TableSheetCoordinator::AutoKind;
            const QString currentTol = TableSheetCoordinator::ruleToleranceText(opts.columnRulesEdit->text(), column, &tolKind);
            const int currentKind = TableSheetCoordinator::ruleKind(opts.columnRulesEdit->text(), column);
            const QStringList titles{i18n::tr("自动识别"), i18n::tr("文本"), i18n::tr("数值"), i18n::tr("日期时间")};
            for (int kind = TableSheetCoordinator::AutoKind; kind <= TableSheetCoordinator::DateKind; ++kind) {
                QAction* act = typeMenu->addAction(titles.at(kind));
                act->setCheckable(true);
                act->setChecked(currentKind == kind);
                group->addAction(act);
                QObject::connect(act, &QAction::triggered, parent, [column, kind, opts, cb]() {
                    if (TableSheetCoordinator::ruleKind(opts.columnRulesEdit->text(), column) != kind
                        && cb.setRuleType && cb.setRuleType(column, kind) && cb.scheduleCompare) cb.scheduleCompare();
                });
            }
            const QString numTolTitle = (tolKind == TableSheetCoordinator::NumberKind && !currentTol.isEmpty())
                ? i18n::tr("设置本列数值容差 (当前 ±%1)...").arg(currentTol)
                : i18n::tr("设置本列数值容差...");
            QAction* numTolAct = menu.addAction(numTolTitle);
            numTolAct->setObjectName(QStringLiteral("tableHeaderNumTolAction"));
            QObject::connect(numTolAct, &QAction::triggered, parent, [parent, column, opts, currentTol, tolKind, cb]() {
                bool okParse = false;
                const double initVal = (tolKind == TableSheetCoordinator::NumberKind && !currentTol.isEmpty())
                    ? currentTol.toDouble(&okParse)
                    : (opts.numericToleranceSpin ? opts.numericToleranceSpin->value() : 0.0);
                bool ok = false;
                const double val = QInputDialog::getDouble(
                    parent, i18n::tr("设置单列数值容差"),
                    i18n::tr("第 %1 列数值允许绝对误差范围（≥ 0）：").arg(column + 1),
                    okParse ? initVal : (opts.numericToleranceSpin ? opts.numericToleranceSpin->value() : 0.0),
                    0.0, 1e12, 8, &ok);
                if (ok && cb.setNumericTolerance && cb.setNumericTolerance(column, val) && cb.scheduleCompare) {
                    cb.scheduleCompare();
                }
            });
            const QString currentRelTol = TableSheetCoordinator::ruleRelativeToleranceText(opts.columnRulesEdit->text(), column);
            const QString relTolTitle = !currentRelTol.isEmpty()
                ? i18n::tr("设置本列相对浮点容差 (当前 %1)...").arg(currentRelTol)
                : i18n::tr("设置本列相对浮点容差...");
            QAction* relTolAct = menu.addAction(relTolTitle);
            relTolAct->setObjectName(QStringLiteral("tableHeaderRelTolAction"));
            QObject::connect(relTolAct, &QAction::triggered, parent, [parent, column, opts, currentRelTol, cb]() {
                bool okParse = false;
                const double initVal = !currentRelTol.isEmpty()
                    ? currentRelTol.toDouble(&okParse)
                    : (opts.numericRelativeToleranceSpin ? opts.numericRelativeToleranceSpin->value() : 0.0);
                bool ok = false;
                const double val = QInputDialog::getDouble(
                    parent, i18n::tr("设置单列相对浮点容差"),
                    i18n::tr("第 %1 列相对误差比例（如 0.000001 表示 1e-6，≥ 0）：").arg(column + 1),
                    okParse ? initVal : (opts.numericRelativeToleranceSpin ? opts.numericRelativeToleranceSpin->value() : 0.0),
                    0.0, 1e6, 8, &ok);
                if (ok && cb.setNumericRelativeTolerance && cb.setNumericRelativeTolerance(column, val) && cb.scheduleCompare) {
                    cb.scheduleCompare();
                }
            });
            const QString dateTolTitle = (tolKind == TableSheetCoordinator::DateKind && !currentTol.isEmpty())
                ? i18n::tr("设置本列时间容差 (当前 ±%1 秒)...").arg(currentTol)
                : i18n::tr("设置本列时间容差（秒）...");
            QAction* dateTolAct = menu.addAction(dateTolTitle);
            dateTolAct->setObjectName(QStringLiteral("tableHeaderDateTolAction"));
            QObject::connect(dateTolAct, &QAction::triggered, parent, [parent, column, opts, currentTol, tolKind, cb]() {
                bool okParse = false;
                const int initVal = (tolKind == TableSheetCoordinator::DateKind && !currentTol.isEmpty())
                    ? currentTol.toInt(&okParse)
                    : (opts.dateTimeToleranceSpin ? opts.dateTimeToleranceSpin->value() : 0);
                bool ok = false;
                const int val = QInputDialog::getInt(
                    parent, i18n::tr("设置单列时间容差"),
                    i18n::tr("第 %1 列日期时间允许偏差（秒，≥ 0）：").arg(column + 1),
                    okParse ? initVal : (opts.dateTimeToleranceSpin ? opts.dateTimeToleranceSpin->value() : 0),
                    0, 8640000, 1, &ok);
                if (ok && cb.setDateTimeTolerance && cb.setDateTimeTolerance(column, val) && cb.scheduleCompare) {
                    cb.scheduleCompare();
                }
            });
            QAction* resetColAct = menu.addAction(i18n::tr("恢复本列默认规则"));
            resetColAct->setObjectName(QStringLiteral("tableHeaderResetColRuleAction"));
            QObject::connect(resetColAct, &QAction::triggered, parent, [column, cb]() {
                if (cb.resetColumnRules && cb.resetColumnRules(column) && cb.scheduleCompare) {
                    cb.scheduleCompare();
                }
            });
            menu.addSeparator();
        }
        menu.addAction(i18n::tr("双栏网格显示列（可拖拽表头重排）"))->setEnabled(false);
        QAction* showAllColsAct = menu.addAction(i18n::tr("显示全部列"));
        showAllColsAct->setObjectName(QStringLiteral("tableHeaderShowAllColsAction"));
        QObject::connect(showAllColsAct, &QAction::triggered, parent, [gridView]() { gridView->showAllColumns(); });
        QAction* onlyDiffColsAct = menu.addAction(i18n::tr("仅显示存在差异的列"));
        onlyDiffColsAct->setObjectName(QStringLiteral("tableHeaderOnlyDiffColsAction"));
        QObject::connect(onlyDiffColsAct, &QAction::triggered, parent, [gridView]() { gridView->showOnlyDiffColumns(); });
        menu.addSeparator();
        for (int col = 0; col < gridView->dataColumnCount(); ++col) {
            QAction* act = menu.addAction(gridView->headerFor(col, rightPane));
            act->setCheckable(true);
            act->setChecked(!gridView->isColumnHidden(col));
            QObject::connect(act, &QAction::toggled, parent, [gridView, col](bool visible) {
                gridView->setColumnHidden(col, !visible);
            });
        }
        menu.addSeparator();
        QAction* sortAct = menu.addAction(i18n::tr("按关键列排序后对比"));
        sortAct->setCheckable(true);
        sortAct->setChecked(opts.sortCheck->isChecked());
        QObject::connect(sortAct, &QAction::triggered, parent, [opts, cb](bool checked) {
            if (opts.sortCheck->isChecked() != checked) {
                opts.sortCheck->setChecked(checked);
                if (cb.scheduleCompare) cb.scheduleCompare();
            }
        });
        QAction* resetAct = menu.addAction(i18n::tr("恢复默认列宽与显示"));
        QObject::connect(resetAct, &QAction::triggered, parent, [cb]() { if (cb.resetLayout) cb.resetLayout(); });
        menu.exec(globalPos);
        return;
    }
    QTableView* view = rightPane ? pairedResults->rightView() : pairedResults->leftView();
    const QList<int> columns = rightPane ? QList<int>{2, 4, 6, 8, 10} : QList<int>{0, 1, 3, 5, 6, 7, 9};
    menu.addAction(i18n::tr(rightPane ? i18n::trNoop("右侧面板显示列") : i18n::trNoop("左侧面板显示列")))->setEnabled(false);
    menu.addSeparator();
    for (int col : columns) {
        QAction* act = menu.addAction(model->headerData(col, Qt::Horizontal).toString());
        act->setCheckable(true);
        act->setChecked(!view->isColumnHidden(col));
        QObject::connect(act, &QAction::toggled, parent, [view, col](bool visible) { view->setColumnHidden(col, !visible); });
    }
    menu.addSeparator();
    QAction* resetAct = menu.addAction(i18n::tr("恢复默认列顺序与显示"));
    QObject::connect(resetAct, &QAction::triggered, parent, [cb]() { if (cb.resetLayout) cb.resetLayout(); });
    menu.exec(globalPos);
}

void TableEditAndExportController::showDetailContextMenu(QWidget* parent,
                                                         QTreeWidget* detailTree,
                                                         const QPoint& pos,
                                                         bool busy,
                                                         bool leftEditable,
                                                         bool rightEditable,
                                                         const QSet<int>& unimportantColumns,
                                                         const DetailMenuCallbacks& cb)
{
    QTreeWidgetItem* item = detailTree ? detailTree->itemAt(pos) : nullptr;
    if (!item) return;
    const int colIndex = item->data(0, Qt::UserRole).toInt();
    QMenu menu(parent);
    QAction* copyL = menu.addAction(i18n::tr("复制左侧值"));
    QAction* copyR = menu.addAction(i18n::tr("复制右侧值"));
    QAction* copyRow = menu.addAction(i18n::tr("复制该列对比"));
    QAction *editL = nullptr, *editR = nullptr, *syncLtoR = nullptr, *syncRtoL = nullptr;
    QAction *unimpCol = nullptr, *ignoreCol = nullptr;
    const bool isUnimp = colIndex >= 0 && unimportantColumns.contains(colIndex);
    if (colIndex >= 0) {
        menu.addSeparator();
        editL = menu.addAction(i18n::tr("编辑左侧单元格...")); editL->setEnabled(!busy && leftEditable);
        editR = menu.addAction(i18n::tr("编辑右侧单元格...")); editR->setEnabled(!busy && rightEditable);
        syncLtoR = menu.addAction(i18n::tr("用左侧值覆写右侧单元格")); syncLtoR->setEnabled(!busy && rightEditable);
        syncRtoL = menu.addAction(i18n::tr("用右侧值覆写左侧单元格")); syncRtoL->setEnabled(!busy && leftEditable);
        menu.addSeparator();
        unimpCol = menu.addAction(isUnimp
            ? i18n::tr("取消不重要列 (%1) 并重比").arg(item->text(0))
            : i18n::tr("设为不重要列 (%1) 并重比").arg(item->text(0)));
        unimpCol->setEnabled(!busy);
        ignoreCol = menu.addAction(i18n::tr("忽略此列 (%1) 并重比").arg(item->text(0)));
        ignoreCol->setEnabled(!busy);
    }
    QAction* picked = menu.exec(detailTree->viewport()->mapToGlobal(pos));
    if (!picked) return;
    if (picked == copyL) QApplication::clipboard()->setText(item->text(1));
    else if (picked == copyR) QApplication::clipboard()->setText(item->text(2));
    else if (picked == copyRow) QApplication::clipboard()->setText(i18n::tr("%1\t%2\t%3\t%4").arg(item->text(0), item->text(1), item->text(2), item->text(3)));
    else if (picked == editL && cb.editCell) cb.editCell(item, false);
    else if (picked == editR && cb.editCell) cb.editCell(item, true);
    else if (picked == syncLtoR && cb.copyCell) cb.copyCell(item, true);
    else if (picked == syncRtoL && cb.copyCell) cb.copyCell(item, false);
    else if (picked == unimpCol && cb.setUnimportant) cb.setUnimportant(colIndex, !isUnimp);
    else if (picked == ignoreCol && cb.ignoreColumn) cb.ignoreColumn(colIndex);
}

void TableEditAndExportController::exportReport(QWidget* parent, const WriteContext& ctx, QString* statusOut)
{
    if (!ctx.result.ok) return;
    QString selectedFilter;
    const QString path = QFileDialog::getSaveFileName(
        parent, i18n::tr("导出表格比较报告"), QString(),
        i18n::tr("CSV 文件 (*.csv);;HTML 差异报告 (*.html *.htm)"), &selectedFilter);
    if (path.isEmpty()) return;
    const bool html = path.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)
        || path.endsWith(QStringLiteral(".htm"), Qt::CaseInsensitive)
        || selectedFilter.contains(QStringLiteral("HTML"));
    QString error;
    const bool saved = html
        ? tablecompare::saveTableReportHtml(path, ctx.leftPath, ctx.rightPath, ctx.options, ctx.result, &error)
        : tablecompare::saveTableReportCsv(path, ctx.leftPath, ctx.rightPath, ctx.options, ctx.result, &error);
    if (!saved) { QMessageBox::warning(parent, i18n::tr("导出失败"), error); return; }
    if (statusOut) *statusOut = i18n::tr("表格比较报告已保存：") + path;
}

void TableEditAndExportController::printPreview(QWidget* parent, const WriteContext& ctx)
{
    printbus::PrintJob job;
    job.title = i18n::tr("表格比较报告");
    job.html = tablecompare::buildTableReportHtml(ctx.leftPath, ctx.rightPath, ctx.options, ctx.result);
    job.suggestedPdfName = QStringLiteral("Compare_Table_Report.pdf");
    printbus::preview(parent, job);
}

bool TableEditAndExportController::promptExportPdf(QWidget* parent, const WriteContext& ctx, QString* savedPathOut)
{
    printbus::PrintJob job;
    job.title = i18n::tr("表格比较报告");
    job.html = tablecompare::buildTableReportHtml(ctx.leftPath, ctx.rightPath, ctx.options, ctx.result);
    job.suggestedPdfName = QStringLiteral("Compare_Table_Report.pdf");
    return printbus::promptExportPdf(parent, job, savedPathOut);
}

bool TableEditAndExportController::exportPdfReport(const WriteContext& ctx, const QString& path, QString* error)
{
    printbus::PrintJob job;
    job.title = i18n::tr("表格比较报告");
    job.html = tablecompare::buildTableReportHtml(ctx.leftPath, ctx.rightPath, ctx.options, ctx.result);
    job.suggestedPdfName = QStringLiteral("Compare_Table_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

QJsonObject TableEditAndExportController::buildSessionState(const TableSheetCoordinator::OptionsControls& c,
                                                            bool gridMode,
                                                            bool ignoreMinor,
                                                            const QVector<int>& hiddenDataCols,
                                                            const QVector<int>& dataColOrder)
{
    TableSessionState s;
    s.leftPath = c.leftEdit->text();
    s.rightPath = c.rightEdit->text();
    s.delimiterIndex = c.delimiterCombo->currentIndex();
    s.fixedWidths = c.fixedWidthsEdit ? c.fixedWidthsEdit->text() : QString();
    s.hasHeader = c.headerCheck->isChecked();
    s.alignColumns = c.alignColumnsCheck->isChecked();
    s.keyColumnZeroBased = c.keyColumnSpin->value() > 0 ? (c.keyColumnSpin->value() - 1) : -1;
    s.additionalKeyColumnsZeroBased = TableSheetCoordinator::shiftColumnListText(c.additionalKeyColumnsEdit->text(), -1);
    s.ignoreWhitespace = c.whitespaceCheck->isChecked();
    s.ignoreCase = c.caseCheck->isChecked();
    s.ignoredColumnsZeroBased = TableSheetCoordinator::shiftColumnListText(c.ignoredColumnsEdit->text(), -1);
    s.unimportantColumnsZeroBased = c.unimportantColumnsEdit
        ? TableSheetCoordinator::shiftColumnListText(c.unimportantColumnsEdit->text(), -1)
        : QString();
    s.ignoreMinorDifferences = ignoreMinor;
    s.columnMapping = c.columnMappingEdit->text();
    s.columnRules = c.columnRulesEdit->text();
    s.numericTolerance = c.numericToleranceSpin->value();
    s.numericRelativeTolerance = c.numericRelativeToleranceSpin ? c.numericRelativeToleranceSpin->value() : 0.0;
    s.dateTimeTolerance = c.dateTimeToleranceSpin->value();
    if (!hiddenDataCols.isEmpty()) {
        QStringList parts;
        for (int col : hiddenDataCols) parts.append(QString::number(col));
        s.hiddenColumnsZeroBased = parts.join(QLatin1Char(','));
    }
    if (!dataColOrder.isEmpty()) {
        QStringList parts;
        for (int col : dataColOrder) parts.append(QString::number(col));
        s.columnOrderZeroBased = parts.join(QLatin1Char(','));
    }
    s.externalSort = c.sortCheck->isChecked();
    s.alignUnsortedRows = c.alignUnsortedCheck ? c.alignUnsortedCheck->isChecked() : false;
    s.gridMode = gridMode;
    if (c.leftSheetCombo->isEnabled()) {
        s.hasLeftSheet = true;
        s.leftSheet = c.leftSheetCombo->currentText();
    }
    if (c.rightSheetCombo->isEnabled()) {
        s.hasRightSheet = true;
        s.rightSheet = c.rightSheetCombo->currentText();
    }
    s.mergeMode = c.mergeModeCombo->currentIndex();
    s.formulaMode = c.formulaModeCombo->currentIndex();
    return s.toJson();
}

void TableEditAndExportController::restoreSessionState(const TableSheetCoordinator::OptionsControls& c,
                                                       const QJsonObject& state,
                                                       QWidget* fixedWidthsEdit,
                                                       QWidget* autoDetectWidthsBtn,
                                                       bool* gridModeOut,
                                                       bool* ignoreMinorOut,
                                                       QSet<int>* hiddenDataColsOut,
                                                       QVector<int>* dataColOrderOut)
{
    const TableSessionState s = TableSessionState::fromJson(state);
    c.leftEdit->setText(s.leftPath);
    c.rightEdit->setText(s.rightPath);
    c.delimiterCombo->setCurrentIndex(s.delimiterIndex);
    if (c.fixedWidthsEdit) {
        c.fixedWidthsEdit->setText(s.fixedWidths);
        const bool fixedMode = (c.delimiterCombo->currentData().toInt() == 0);
        if (fixedWidthsEdit) fixedWidthsEdit->setVisible(fixedMode);
        if (autoDetectWidthsBtn) autoDetectWidthsBtn->setVisible(fixedMode);
    }
    c.headerCheck->setChecked(s.hasHeader);
    c.alignColumnsCheck->setChecked(s.alignColumns);
    c.keyColumnSpin->setValue(s.keyColumnZeroBased >= 0 ? qBound(1, s.keyColumnZeroBased + 1, 4096) : 0);
    c.additionalKeyColumnsEdit->setText(TableSheetCoordinator::shiftColumnListText(s.additionalKeyColumnsZeroBased, +1));
    c.whitespaceCheck->setChecked(s.ignoreWhitespace);
    c.caseCheck->setChecked(s.ignoreCase);
    c.ignoredColumnsEdit->setText(TableSheetCoordinator::shiftColumnListText(s.ignoredColumnsZeroBased, +1));
    if (c.unimportantColumnsEdit) {
        c.unimportantColumnsEdit->setText(TableSheetCoordinator::shiftColumnListText(s.unimportantColumnsZeroBased, +1));
    }
    if (s.hasColumnMapping) c.columnMappingEdit->setText(s.columnMapping);
    if (s.hasColumnRules) c.columnRulesEdit->setText(s.columnRules);
    c.numericToleranceSpin->setValue(s.numericTolerance);
    if (c.numericRelativeToleranceSpin) c.numericRelativeToleranceSpin->setValue(s.numericRelativeTolerance);
    c.dateTimeToleranceSpin->setValue(s.dateTimeTolerance);
    if (hiddenDataColsOut) {
        hiddenDataColsOut->clear();
        const QStringList hiddenParts = s.hiddenColumnsZeroBased.split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString& part : hiddenParts) {
            bool ok = false;
            const int v = part.trimmed().toInt(&ok);
            if (ok && v >= 0 && v < tablecompare::kMaxGridColumns) hiddenDataColsOut->insert(v);
        }
    }
    if (dataColOrderOut) {
        dataColOrderOut->clear();
        const QStringList orderParts = s.columnOrderZeroBased.split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString& part : orderParts) {
            bool ok = false;
            const int v = part.trimmed().toInt(&ok);
            if (ok && v >= 0 && v < tablecompare::kMaxGridColumns) dataColOrderOut->append(v);
        }
    }
    c.sortCheck->setChecked(s.externalSort);
    if (c.alignUnsortedCheck) c.alignUnsortedCheck->setChecked(s.alignUnsortedRows);
    c.mergeModeCombo->setCurrentIndex(s.mergeMode);
    c.formulaModeCombo->setCurrentIndex(s.formulaMode);
    if (gridModeOut) *gridModeOut = s.gridMode;
    if (ignoreMinorOut) *ignoreMinorOut = s.ignoreMinorDifferences;
}
