#include "tablecomparedialog.h"
#include "tablegridview.h"
#include "tablehelpers.h"
#include "tableresultmodel.h"

#include "asynctaskhost.h"
#include "htmltableparser.h"
#include "pairedresultview.h"
#include "tableadapter.h"
#include "xlsx_table_adapter.h"

#include <QComboBox>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QSignalBlocker>
#include <QTabBar>

#include <memory>

using tableui::text;

void TableCompareDialog::updateSourceInfo()
{
    if (sourceInfoLabel_) {
        sourceInfoLabel_->setText(tableui::sourceInfo(
            lastLeftPath_, lastRightPath_, lastOptions_, lastResult_));
    }
}

void TableCompareDialog::refreshSheetTabs()
{
    if (!sheetTabs_) return;
    const QSignalBlocker block(sheetTabs_);
    while (sheetTabs_->count() > 0) sheetTabs_->removeTab(0);
    if (leftSheets_.isEmpty() || rightSheets_.isEmpty()) return;
    const auto pairs = xlsxcompare::sheetPairs(leftSheets_, rightSheets_);
    for (int i = 0; i < pairs.size(); ++i) {
        const auto& pair = pairs.at(i);
        QString label = pair.left.isEmpty() ? pair.right
            : pair.right.isEmpty() ? pair.left
            : pair.left == pair.right ? pair.left
            : pair.left + text(" ↔ ") + pair.right;
        QString tip = text("左侧：") + (pair.left.isEmpty() ? text("（缺失）") : pair.left)
            + QLatin1Char('\n') + text("右侧：") + (pair.right.isEmpty() ? text("（缺失）") : pair.right);
        bool differs = false;
        bool failed = false;
        for (const SheetRun& run : sheetRuns_) {
            if (run.leftSheet == pair.left && run.rightSheet == pair.right) {
                const auto& result = run.result;
                failed = !result.ok;
                differs = failed || !result.equal || result.progress.differencesFound > 0;
                if (failed) {
                    tip += QLatin1Char('\n') + (result.error.isEmpty() ? text("无法比较") : result.error);
                } else {
                    tip += QLatin1Char('\n') + text("差异 %1 处").arg(result.progress.differencesFound);
                }
                break;
            }
        }
        if (failed) label.prepend(text("! "));
        else if (differs) label.prepend(text("● "));
        sheetTabs_->addTab(label);
        sheetTabs_->setTabToolTip(i, tip);
        sheetTabs_->setTabTextColor(i, differs ? QColor(209, 67, 67) : palette().color(QPalette::WindowText));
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
        if (!run.leftSheet.isEmpty()) {
            const int at = xlsxSheetCombo_->findData(run.leftSheet);
            if (at >= 0) xlsxSheetCombo_->setCurrentIndex(at);
        } else {
            // 该页左侧工作簿缺少此工作表：清空选择，避免下拉仍显示上一张表造成错配。
            xlsxSheetCombo_->setCurrentIndex(-1);
        }
        if (!run.rightSheet.isEmpty()) {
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
    if (index < 0 || index >= pairs.size()) return false;
    const auto& pair = pairs.at(index);
    if (sheetRuns_.size() == pairs.size()) {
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
