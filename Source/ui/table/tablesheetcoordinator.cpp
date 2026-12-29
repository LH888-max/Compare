#include "tablesheetcoordinator.h"
#include "asynctaskhost.h"
#include "htmltableparser.h"
#include "jsonl_table_adapter.h"
#include "sqlite_table_adapter.h"
#include "tableadapter.h"
#include "tablefixedwidth.h"
#include "tablehelpers.h"
#include "tableresultmodel.h"
#include "textcodec.h"
#include "xlsx_table_adapter.h"
#include "i18n.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLineEdit>
#include <QPointer>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabBar>
#include <QWidget>

#include <algorithm>




TableSheetCoordinator::TableSheetCoordinator(QObject* parent)
    : QObject(parent),
      sheetProbeHost_(new comparetask::AsyncTaskHost(this))
{
}

TableSheetCoordinator::~TableSheetCoordinator()
{
    if (sheetProbeHost_) sheetProbeHost_->cancelAndWait();
}

void TableSheetCoordinator::clearRuns()
{
    sheetRuns_.clear();
    activeSheetRun_ = -1;
}

bool TableSheetCoordinator::isSchemaTab(const SheetRun& run, int index, int totalCount,
                                        const QString& leftPath, const QString& rightPath)
{
    return index == totalCount - 1
        && run.leftSheet == sqlitecompare::schemaTabName()
        && (sqlitecompare::isSqlitePath(leftPath) || sqlitecompare::isSqlitePath(rightPath));
}

void TableSheetCoordinator::refreshSheetTabs(QTabBar* sheetTabs,
                                             QComboBox* leftSheetCombo,
                                             QComboBox* rightSheetCombo,
                                             bool dark) const
{
    if (!sheetTabs) return;
    const QSignalBlocker block(sheetTabs);
    while (sheetTabs->count() > 0) sheetTabs->removeTab(0);
    if (leftSheets_.isEmpty() || rightSheets_.isEmpty()) return;
    const auto pairs = xlsxcompare::sheetPairs(leftSheets_, rightSheets_);
    for (int i = 0; i < pairs.size(); ++i) {
        const auto& pair = pairs.at(i);
        const QString label = pair.left.isEmpty() ? pair.right
            : pair.right.isEmpty() ? pair.left
            : pair.left == pair.right ? pair.left
            : pair.left + i18n::tr(" ↔ ") + pair.right;
        QString tip = i18n::tr("左侧：") + (pair.left.isEmpty() ? i18n::tr("（缺失）") : pair.left)
            + QLatin1Char('\n') + i18n::tr("右侧：") + (pair.right.isEmpty() ? i18n::tr("（缺失）") : pair.right);
        bool hasRun = false, differs = false, failed = false;
        for (const SheetRun& run : std::as_const(sheetRuns_)) {
            if (run.leftSheet == pair.left && run.rightSheet == pair.right) {
                hasRun = true;
                failed = !run.result.ok;
                differs = failed || !run.result.equal || run.result.progress.differencesFound > 0;
                tip += QLatin1Char('\n') + (failed
                    ? (run.result.error.isEmpty() ? i18n::tr("无法比较") : run.result.error)
                    : i18n::tr("差异 %1 处").arg(run.result.progress.differencesFound));
                break;
            }
        }
        tableui::appendSheetTab(sheetTabs, label, tip, hasRun, failed, differs, dark);
    }
    if (sheetRuns_.size() == pairs.size() + 1) {
        const SheetRun& srun = sheetRuns_.last();
        const bool differs = !srun.result.ok || !srun.result.equal || srun.result.progress.differencesFound > 0;
        tableui::appendSheetTab(
            sheetTabs, sqlitecompare::schemaTabName(),
            srun.result.ok
                ? i18n::tr("整库 DDL 结构差异（表/视图/索引/触发器）：%1 处").arg(srun.result.progress.differencesFound)
                : srun.result.error,
            true, !srun.result.ok, differs, dark);
    }
    int active = (activeSheetRun_ >= 0 && activeSheetRun_ < sheetTabs->count()) ? activeSheetRun_ : -1;
    if (active < 0) {
        const QString left = leftSheetCombo->currentData().toString();
        const QString right = rightSheetCombo->currentData().toString();
        for (int i = 0; i < pairs.size(); ++i) {
            if (pairs.at(i).left == left && pairs.at(i).right == right) { active = i; break; }
        }
    }
    if (active < 0 && sheetTabs->count() > 0) active = 0;
    sheetTabs->setCurrentIndex(active);
}

void TableSheetCoordinator::refreshSheets(const QString& leftPathRaw,
                                          const QString& rightPathRaw,
                                          bool restoring,
                                          QWidget* sheetBar,
                                          QWidget* leftSheetLabel,
                                          QWidget* rightSheetLabel,
                                          QComboBox* leftSheetCombo,
                                          QComboBox* rightSheetCombo,
                                          QTabBar* sheetTabs,
                                          bool dark)
{
    const auto applyNamesToSide = [](QComboBox* combo, const QString& path,
                                     const QStringList& names, QStringList* xlsxOut) {
        const QString prev = combo->currentText();
        const QSignalBlocker block(combo);
        combo->clear();
        if (xlsxcompare::isSpreadsheetPath(path)) {
            if (xlsxOut) *xlsxOut = names;
            if (names.isEmpty()) {
                combo->addItem(i18n::tr("无法读取工作表"));
                combo->setEnabled(false);
            } else {
                for (const QString& sheet : names) combo->addItem(sheet, sheet);
                const int idx = combo->findText(prev);
                combo->setCurrentIndex(idx >= 0 ? idx : 0);
                combo->setEnabled(true);
            }
        } else if (htmltable::isHtmlPath(path)) {
            if (names.isEmpty()) {
                combo->addItem(i18n::tr("未找到 HTML 表格"));
                combo->setEnabled(false);
            } else {
                for (int i = 0; i < names.size(); ++i) combo->addItem(names.at(i), i);
                const int idx = combo->findText(prev);
                combo->setCurrentIndex(idx >= 0 ? idx : 0);
                combo->setEnabled(true);
            }
        } else {
            combo->addItem(i18n::tr("当前格式无需选表"));
            combo->setEnabled(false);
        }
    };

    const auto probeNamesForPath = [](const QString& path) -> QStringList {
        QString err;
        if (xlsxcompare::isSpreadsheetPath(path)) return xlsxcompare::sheetNames(path, &err);
        if (htmltable::isHtmlPath(path)) return htmltable::tableNames(path, &err);
        return {};
    };

    const QString prevLeft = leftSheetCombo->isEnabled() ? leftSheetCombo->currentText() : QString();
    const QString prevRight = rightSheetCombo->isEnabled() ? rightSheetCombo->currentText() : QString();
    leftSheets_.clear();
    rightSheets_.clear();
    const bool pathsChanged = (leftPathRaw != lastSheetLeftPath_ || rightPathRaw != lastSheetRightPath_);
    lastSheetLeftPath_ = leftPathRaw;
    lastSheetRightPath_ = rightPathRaw;
    if (pathsChanged) clearRuns();
    if (pathsChanged && !restoring) {
        userTouchedHeader_ = false;
        userTouchedDelimiter_ = false;
        userTouchedAlignColumns_ = false;
        userTouchedKeyColumn_ = false;
        lastAutoHeaderKey_.clear();
        lastAutoDelimKey_.clear();
        lastAutoSmartKey_.clear();
    }
    const bool showSheetRow = xlsxcompare::isSpreadsheetPath(leftPathRaw)
        || xlsxcompare::isSpreadsheetPath(rightPathRaw)
        || htmltable::isHtmlPath(leftPathRaw)
        || htmltable::isHtmlPath(rightPathRaw);
    if (sheetBar) sheetBar->setVisible(showSheetRow);
    const bool pairedWorkbooks = xlsxcompare::isSpreadsheetPath(leftPathRaw) && xlsxcompare::isSpreadsheetPath(rightPathRaw);
    const bool showSelectors = showSheetRow && !pairedWorkbooks && !(sheetRuns_.size() > 1);
    if (leftSheetLabel) leftSheetLabel->setVisible(showSelectors);
    if (rightSheetLabel) rightSheetLabel->setVisible(showSelectors);
    leftSheetCombo->setVisible(showSelectors);
    rightSheetCombo->setVisible(showSelectors);
    if (sheetTabs) sheetTabs->setVisible(false);

    const quint64 gen = ++sheetProbeGen_;
    if (sheetProbeHost_ && sheetProbeHost_->isRunning()) {
        sheetProbeHost_->cancelAndDetach();
    }

    constexpr qint64 kAsyncProbeThresholdBytes = 256ll * 1024ll;
    const bool largeLeft = showSheetRow && QFileInfo(leftPathRaw).size() > kAsyncProbeThresholdBytes;
    const bool largeRight = showSheetRow && QFileInfo(rightPathRaw).size() > kAsyncProbeThresholdBytes;

    auto finishApply = [this, applyNamesToSide, showSheetRow, prevLeft, prevRight, dark](
                           const QString& lPath, const QString& rPath,
                           const QStringList& lNames, const QStringList& rNames,
                           QComboBox* lCombo, QComboBox* rCombo, QTabBar* tabs) {
        if (!lCombo || !rCombo) return;
        applyNamesToSide(lCombo, lPath, lNames, &leftSheets_);
        applyNamesToSide(rCombo, rPath, rNames, &rightSheets_);
        if (!leftSheets_.isEmpty() && !rightSheets_.isEmpty()
            && !leftSheets_.contains(prevLeft) && !rightSheets_.contains(prevRight)) {
            for (const QString& sheet : std::as_const(leftSheets_)) {
                if (!rightSheets_.contains(sheet)) continue;
                const QSignalBlocker bl(lCombo), br(rCombo);
                lCombo->setCurrentText(sheet);
                rCombo->setCurrentText(sheet);
                break;
            }
        }
        refreshSheetTabs(tabs, lCombo, rCombo, dark);
        if (tabs) {
            tabs->setVisible(showSheetRow && !leftSheets_.isEmpty() && !rightSheets_.isEmpty() && tabs->count() > 0);
        }
    };

    if ((largeLeft || largeRight) && sheetProbeHost_) {
        for (QComboBox* cb : {leftSheetCombo, rightSheetCombo}) {
            const QSignalBlocker b(cb);
            cb->clear();
            cb->addItem(i18n::tr("正在读取工作表..."));
            cb->setEnabled(false);
        }
        struct ProbeResult { QStringList left; QStringList right; };
        auto box = std::make_shared<ProbeResult>();
        const QPointer<TableSheetCoordinator> self(this);
        const QPointer<QComboBox> lCb(leftSheetCombo);
        const QPointer<QComboBox> rCb(rightSheetCombo);
        const QPointer<QTabBar> tabsPtr(sheetTabs);
        sheetProbeHost_->start(
            [leftPathRaw, rightPathRaw, probeNamesForPath, box](
                const std::atomic_bool& canceled,
                const comparetask::AsyncTaskHost::ProgressReporter&) {
                comparetask::AsyncTaskOutcome out;
                if (canceled.load(std::memory_order_acquire)) { out.canceled = true; return out; }
                box->left = probeNamesForPath(leftPathRaw);
                if (canceled.load(std::memory_order_acquire)) { out.canceled = true; return out; }
                box->right = probeNamesForPath(rightPathRaw);
                out.ok = true;
                return out;
            },
            [self, gen, leftPathRaw, rightPathRaw, finishApply, box, lCb, rCb, tabsPtr](
                const comparetask::AsyncTaskOutcome& out) {
                if (!self || out.canceled || gen != self->sheetProbeGen_) return;
                finishApply(leftPathRaw, rightPathRaw, box->left, box->right, lCb, rCb, tabsPtr);
            });
        return;
    }

    finishApply(leftPathRaw, rightPathRaw,
                probeNamesForPath(leftPathRaw), probeNamesForPath(rightPathRaw),
                leftSheetCombo, rightSheetCombo, sheetTabs);
}

bool TableSheetCoordinator::startWorkbookCompare(
    comparetask::AsyncTaskHost* taskHost,
    const QString& leftPath,
    const QString& rightPath,
    const tablecompare::TableCompareOptions& base,
    const std::function<void(int current, int total, const QString& msg)>& onProgress,
    const std::function<void(bool canceled, const QString& error, int showIndex)>& onFinished,
    QComboBox* leftSheetCombo,
    QComboBox* rightSheetCombo)
{
    if (leftSheets_.isEmpty() || rightSheets_.isEmpty()) return false;
    const auto pairs = xlsxcompare::sheetPairs(leftSheets_, rightSheets_);
    if (pairs.isEmpty()) return false;
    const int wanted = activeSheetRun_;
    clearRuns();

    struct Payload {
        QVector<SheetRun> runs;
        atomicwriter::FileSnapshot leftSnap;
        atomicwriter::FileSnapshot rightSnap;
        QString error;
    };
    auto payload = std::make_shared<Payload>();
    const QPointer<TableSheetCoordinator> self(this);
    const QPointer<QComboBox> leftCb(leftSheetCombo);
    const QPointer<QComboBox> rightCb(rightSheetCombo);

    taskHost->start(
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
                if (!pair.left.isEmpty() && pair.left == pair.right) run.options.xlsxSheetName = pair.left;
                if (!pair.left.isEmpty()) xlsxcompare::sheetDimensionOrigin(leftPath, pair.left, &run.leftRow, &run.leftCol);
                if (!pair.right.isEmpty()) xlsxcompare::sheetDimensionOrigin(rightPath, pair.right, &run.rightRow, &run.rightCol);
                report(done * 1000 / pairs.size(), 1000,
                       i18n::tr("正在比较工作表 %1/%2：%3").arg(done + 1).arg(pairs.size()).arg(pair.left.isEmpty() ? pair.right : pair.left));
                if (pair.left.isEmpty() || pair.right.isEmpty()) {
                    run.result.ok = false;
                    run.result.error = (pair.left.isEmpty() && pair.right.isEmpty())
                        ? i18n::tr("左右两侧工作簿都缺少对应的工作表。")
                        : (pair.left.isEmpty() ? i18n::tr("左侧工作簿缺少工作表：") + pair.right
                                               : i18n::tr("右侧工作簿缺少工作表：") + pair.left);
                    if (payload->error.isEmpty()) payload->error = run.result.error;
                    payload->runs.append(run);
                    ++done;
                    continue;
                }
                tableadapter::TableFileComparer adapter;
                if (!adapter.open(leftPath, rightPath, &run.result.error)) {
                    run.result.ok = false;
                } else {
                    run.result = adapter.compare([&canceled]() { return canceled.load(std::memory_order_acquire); }, run.options);
                }
                if (canceled.load(std::memory_order_acquire)) break;
                if (run.result.ok) any = true;
                else if (payload->error.isEmpty()) payload->error = run.result.error.isEmpty() ? i18n::tr("无法比较工作表。") : run.result.error;
                payload->runs.append(run);
                ++done;
                report(done * 1000 / pairs.size(), 1000,
                       i18n::tr("正在比较工作表 %1/%2：%3").arg(done).arg(pairs.size()).arg(pair.left.isEmpty() ? pair.right : pair.left));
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
            out.error = payload->error.isEmpty() ? i18n::tr("无法比较工作簿。") : payload->error;
            return out;
        },
        [self, leftCb, rightCb, payload, wanted, onFinished](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (out.canceled || payload->runs.isEmpty()) {
                if (onFinished) onFinished(out.canceled, out.error, -1);
                return;
            }
            self->sheetRuns_ = payload->runs;
            const auto pairs = xlsxcompare::sheetPairs(self->leftSheets_, self->rightSheets_);
            int show = (wanted >= 0 && wanted < self->sheetRuns_.size()) ? wanted : -1;
            if (show < 0 && leftCb && rightCb) {
                const QString left = leftCb->currentData().toString();
                const QString right = rightCb->currentData().toString();
                for (int i = 0; i < pairs.size() && i < self->sheetRuns_.size(); ++i) {
                    if (pairs.at(i).left == left && pairs.at(i).right == right) { show = i; break; }
                }
            }
            if (show < 0) {
                for (int i = 0; i < self->sheetRuns_.size(); ++i) {
                    if (self->sheetRuns_.at(i).result.ok) { show = i; break; }
                }
            }
            if (show < 0 && !self->sheetRuns_.isEmpty()) show = 0;
            self->activeSheetRun_ = show;
            if (onFinished) onFinished(false, QString(), show);
        },
        onProgress);
    return true;
}
