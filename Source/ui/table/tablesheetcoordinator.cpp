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

using tableui::text;

namespace {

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

QString kindName(int kind)
{
    if (kind == TableSheetCoordinator::TextKind) return QStringLiteral("text");
    if (kind == TableSheetCoordinator::NumberKind) return QStringLiteral("number");
    if (kind == TableSheetCoordinator::DateKind) return QStringLiteral("datetime");
    return QString();
}

bool isPlainDelimitedTablePath(const QString& path)
{
    if (path.trimmed().isEmpty()) return false;
    return !xlsxcompare::isSpreadsheetPath(path)
        && !htmltable::isHtmlPath(path)
        && !jsonlcompare::isJsonlPath(path)
        && !sqlitecompare::isSqlitePath(path);
}

QVector<QStringList> readSampleDelimitedRows(const QString& path, char delim, int maxRows)
{
    QVector<QStringList> rows;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return rows;
    const QByteArray raw = file.read(65536);
    if (raw.isEmpty()) return rows;
    QString decoded;
    if (!textcodec::decodeBytes(raw, &decoded)) {
        decoded = textcodec::decodePreview(raw, false);
    }
    QStringList current;
    QString field;
    bool inQuotes = false;
    const qsizetype n = decoded.size();
    for (qsizetype i = 0; i < n && rows.size() < maxRows; ++i) {
        const QChar ch = decoded.at(i);
        if (inQuotes) {
            if (ch == QLatin1Char('"')) {
                if (i + 1 < n && decoded.at(i + 1) == QLatin1Char('"')) {
                    field.append(QLatin1Char('"'));
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                field.append(ch);
            }
            continue;
        }
        if (ch == QLatin1Char('"') && field.isEmpty()) {
            inQuotes = true;
        } else if (ch == QLatin1Char(delim)) {
            current.append(field.trimmed());
            field.clear();
        } else if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r')) {
            if (ch == QLatin1Char('\r') && i + 1 < n && decoded.at(i + 1) == QLatin1Char('\n')) ++i;
            current.append(field.trimmed());
            field.clear();
            bool hasVal = false;
            for (const QString& c : current) {
                if (!c.isEmpty()) { hasVal = true; break; }
            }
            if (hasVal) rows.append(current);
            current.clear();
        } else {
            field.append(ch);
        }
    }
    if (rows.size() < maxRows && (!field.isEmpty() || !current.isEmpty())) {
        current.append(field.trimmed());
        rows.append(current);
    }
    return rows;
}

bool headersSuggestAlignByName(const QStringList& hA, const QStringList& hB)
{
    if (hA.size() < 2 || hB.size() < 2) return false;
    QStringList normA, normB;
    normA.reserve(hA.size());
    normB.reserve(hB.size());
    QSet<QString> setA, setB;
    for (const QString& s : hA) {
        const QString k = s.trimmed().toCaseFolded();
        normA.append(k);
        if (!k.isEmpty()) setA.insert(k);
    }
    for (const QString& s : hB) {
        const QString k = s.trimmed().toCaseFolded();
        normB.append(k);
        if (!k.isEmpty()) setB.insert(k);
    }
    if (setA.size() < 2 || setB.size() < 2) return false;
    // Duplicate headers on either side make header-name alignment ambiguous.
    if (setA.size() != normA.size() || setB.size() != normB.size()) return false;
    if (normA == normB) return false;
    int shared = 0;
    for (const QString& k : std::as_const(setA)) {
        if (setB.contains(k)) ++shared;
    }
    const int minCols = qMin(setA.size(), setB.size());
    return shared >= 2 && shared * 10 >= minCols * 6;
}

bool rowsSuggestFirstColumnKey(const QVector<QStringList>& rowsA,
                               const QVector<QStringList>& rowsB,
                               bool hasHeader)
{
    const int startRow = hasHeader ? 1 : 0;
    const int countA = rowsA.size() - startRow;
    const int countB = rowsB.size() - startRow;
    if (countA < 4 || countB < 4) return false;
    QSet<QString> keysA, keysB;
    QStringList seqA, seqB;
    seqA.reserve(countA);
    seqB.reserve(countB);
    for (int i = startRow; i < rowsA.size(); ++i) {
        if (rowsA.at(i).isEmpty()) return false;
        const QString k = rowsA.at(i).constFirst().trimmed();
        if (k.isEmpty()) return false;
        keysA.insert(k);
        seqA.append(k);
    }
    for (int i = startRow; i < rowsB.size(); ++i) {
        if (rowsB.at(i).isEmpty()) return false;
        const QString k = rowsB.at(i).constFirst().trimmed();
        if (k.isEmpty()) return false;
        keysB.insert(k);
        seqB.append(k);
    }
    if (keysA.size() * 100 < countA * 95 || keysB.size() * 100 < countB * 95) return false;
    int shared = 0;
    for (const QString& k : std::as_const(keysA)) {
        if (keysB.contains(k)) ++shared;
    }
    const int minKeys = qMin(keysA.size(), keysB.size());
    if (shared * 2 < minKeys) return false;
    // Trigger automatic first-column key alignment only when row counts or key positions actually shifted.
    if (countA != countB) return true;
    int positionalMismatches = 0;
    for (int i = 0; i < seqA.size(); ++i) {
        if (seqA.at(i) != seqB.at(i) && keysB.contains(seqA.at(i))) {
            ++positionalMismatches;
        }
    }
    return positionalMismatches >= 2;
}

} // namespace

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

int TableSheetCoordinator::ruleKind(const QString& raw, int column)
{
    const QStringList tokens = raw.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& token : tokens) {
        const QString part = token.trimmed();
        if (columnFromToken(part) != column) continue;
        const QString kind = part.section(QLatin1Char(':'), 1, 1).trimmed().toLower();
        if (kind == QStringLiteral("text")) return TextKind;
        if (kind == QStringLiteral("number")) return NumberKind;
        if (kind == QStringLiteral("datetime")) return DateKind;
    }
    return AutoKind;
}

QString TableSheetCoordinator::shiftColumnListText(const QString& raw, int delta)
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
        if (!ok) { out.append(part); continue; }
        const int shifted = val + delta;
        if ((delta < 0 && val < 1) || (delta > 0 && val < 0)) out.append(part);
        else out.append(QString::number(shifted));
    }
    return out.join(QStringLiteral(", "));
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
            : pair.left + text(" ↔ ") + pair.right;
        QString tip = text("左侧：") + (pair.left.isEmpty() ? text("（缺失）") : pair.left)
            + QLatin1Char('\n') + text("右侧：") + (pair.right.isEmpty() ? text("（缺失）") : pair.right);
        bool hasRun = false, differs = false, failed = false;
        for (const SheetRun& run : std::as_const(sheetRuns_)) {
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
        tableui::appendSheetTab(sheetTabs, label, tip, hasRun, failed, differs, dark);
    }
    if (sheetRuns_.size() == pairs.size() + 1) {
        const SheetRun& srun = sheetRuns_.last();
        const bool differs = !srun.result.ok || !srun.result.equal || srun.result.progress.differencesFound > 0;
        tableui::appendSheetTab(
            sheetTabs, sqlitecompare::schemaTabName(),
            srun.result.ok
                ? text("整库 DDL 结构差异（表/视图/索引/触发器）：%1 处").arg(srun.result.progress.differencesFound)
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
                combo->addItem(text("无法读取工作表"));
                combo->setEnabled(false);
            } else {
                for (const QString& sheet : names) combo->addItem(sheet, sheet);
                const int idx = combo->findText(prev);
                combo->setCurrentIndex(idx >= 0 ? idx : 0);
                combo->setEnabled(true);
            }
        } else if (htmltable::isHtmlPath(path)) {
            if (names.isEmpty()) {
                combo->addItem(text("未找到 HTML 表格"));
                combo->setEnabled(false);
            } else {
                for (int i = 0; i < names.size(); ++i) combo->addItem(names.at(i), i);
                const int idx = combo->findText(prev);
                combo->setCurrentIndex(idx >= 0 ? idx : 0);
                combo->setEnabled(true);
            }
        } else {
            combo->addItem(text("当前格式无需选表"));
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
            cb->addItem(text("正在读取工作表..."));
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
                       text("正在比较工作表 %1/%2：%3").arg(done + 1).arg(pairs.size()).arg(pair.left.isEmpty() ? pair.right : pair.left));
                if (pair.left.isEmpty() || pair.right.isEmpty()) {
                    run.result.ok = false;
                    run.result.error = (pair.left.isEmpty() && pair.right.isEmpty())
                        ? text("左右两侧工作簿都缺少对应的工作表。")
                        : (pair.left.isEmpty() ? text("左侧工作簿缺少工作表：") + pair.right
                                               : text("右侧工作簿缺少工作表：") + pair.left);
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
                else if (payload->error.isEmpty()) payload->error = run.result.error.isEmpty() ? text("无法比较工作表。") : run.result.error;
                payload->runs.append(run);
                ++done;
                report(done * 1000 / pairs.size(), 1000,
                       text("正在比较工作表 %1/%2：%3").arg(done).arg(pairs.size()).arg(pair.left.isEmpty() ? pair.right : pair.left));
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

bool TableSheetCoordinator::parseKeyColumns(const QSpinBox* keyColumnSpin,
                                            const QLineEdit* additionalKeyColumnsEdit,
                                            QVector<int>* columns,
                                            QString* error) const
{
    columns->clear();
    QString input = additionalKeyColumnsEdit->text().trimmed();
    input.replace(QLatin1Char(';'), QLatin1Char(','));
    input.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList values = input.split(QLatin1Char(','), Qt::SkipEmptyParts);
    const int primaryZero = keyColumnSpin->value() > 0 ? (keyColumnSpin->value() - 1) : -1;
    for (const QString& v : values) {
        bool ok = false;
        const int colOne = v.toInt(&ok);
        const int colZero = colOne - 1;
        if (!ok || colOne < 1 || colOne > 4096 || columns->contains(colZero) || colZero == primaryZero) {
            *error = text("附加关键列必须是 1 到 4096 之间且不重复的列编号（从 1 开始），以逗号分隔。");
            return false;
        }
        columns->append(colZero);
    }
    return true;
}

bool TableSheetCoordinator::parseIgnoredColumns(const QLineEdit* ignoredColumnsEdit,
                                                const QVector<int>& keyColumns,
                                                QSet<int>* columns,
                                                QString* error) const
{
    columns->clear();
    if (!ignoredColumnsEdit) return true;
    QString input = ignoredColumnsEdit->text().trimmed();
    input.replace(QLatin1Char(';'), QLatin1Char(','));
    input.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList values = input.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& v : values) {
        bool ok = false;
        const int colOne = v.toInt(&ok);
        const int colZero = colOne - 1;
        if (!ok || colOne < 1 || colOne > 4096 || columns->contains(colZero)) {
            if (error) *error = text("忽略列必须是 1 到 4096 之间且不重复的列编号（从 1 开始），以逗号分隔。");
            return false;
        }
        if (keyColumns.contains(colZero)) {
            if (error) *error = text("关键列不能同时设为忽略列。");
            return false;
        }
        columns->insert(colZero);
    }
    return true;
}

bool TableSheetCoordinator::parseUnimportantColumns(const QLineEdit* unimportantColumnsEdit,
                                                    const QVector<int>& keyColumns,
                                                    QSet<int>* columns,
                                                    QString* error) const
{
    columns->clear();
    if (!unimportantColumnsEdit) return true;
    QString input = unimportantColumnsEdit->text().trimmed();
    input.replace(QLatin1Char(';'), QLatin1Char(','));
    input.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList values = input.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& v : values) {
        bool ok = false;
        const int colOne = v.toInt(&ok);
        const int colZero = colOne - 1;
        if (!ok || colOne < 1 || colOne > 4096 || columns->contains(colZero)) {
            if (error) *error = text("不重要列必须是 1 到 4096 之间且不重复的列编号（从 1 开始），以逗号分隔。");
            return false;
        }
        if (keyColumns.contains(colZero)) {
            if (error) *error = text("关键列不能同时设为不重要列。");
            return false;
        }
        columns->insert(colZero);
    }
    return true;
}

bool TableSheetCoordinator::buildCompareOptions(const OptionsControls& c,
                                                bool busy,
                                                bool restoring,
                                                tablecompare::TableCompareOptions* optionsOut,
                                                QString* titleOut,
                                                QString* errorOut)
{
    const QString leftPath = c.leftEdit->text().trimmed();
    const QString rightPath = c.rightEdit->text().trimmed();
    const bool leftHtml = htmltable::isHtmlPath(leftPath);
    const bool rightHtml = htmltable::isHtmlPath(rightPath);
    const bool leftXlsx = xlsxcompare::isSpreadsheetPath(leftPath);
    const bool rightXlsx = xlsxcompare::isSpreadsheetPath(rightPath);

    tablecompare::TableCompareOptions options;
    if (!restoring) {
        const QString pairKey = leftPath + QLatin1Char('|') + rightPath;
        if (pairKey != lastAutoPairKey_) {
            lastAutoPairKey_ = pairKey;
            if (autoAppliedAlignColumns_ && !userTouchedAlignColumns_) {
                const QSignalBlocker block(c.alignColumnsCheck);
                c.alignColumnsCheck->setChecked(false);
                autoAppliedAlignColumns_ = false;
            }
            if (autoAppliedKeyColumn_ && !userTouchedKeyColumn_) {
                const QSignalBlocker block(c.keyColumnSpin);
                c.keyColumnSpin->setValue(0);
                autoAppliedKeyColumn_ = false;
            }
        }
    }
    options.keyColumn = c.keyColumnSpin->value() > 0 ? (c.keyColumnSpin->value() - 1) : -1;
    if (!parseKeyColumns(c.keyColumnSpin, c.additionalKeyColumnsEdit, &options.keyColumns, errorOut)) {
        if (titleOut) *titleOut = text("表格规则无效");
        return false;
    }
    QVector<int> allKeys = options.keyColumns;
    if (options.keyColumn >= 0) allKeys.prepend(options.keyColumn);
    if (!parseIgnoredColumns(c.ignoredColumnsEdit, allKeys, &options.ignoredColumns, errorOut)) {
        if (titleOut) *titleOut = text("表格规则无效");
        return false;
    }
    if (!parseUnimportantColumns(c.unimportantColumnsEdit, allKeys, &options.unimportantColumns, errorOut)) {
        if (titleOut) *titleOut = text("表格规则无效");
        return false;
    }
    options.unimportantColumns.subtract(options.ignoredColumns);
    options.delimiter = static_cast<char>(c.delimiterCombo->currentData().toInt());
    if (!userTouchedDelimiter_ && !restoring && options.delimiter != 0
        && (isPlainDelimitedTablePath(leftPath) || isPlainDelimitedTablePath(rightPath))) {
        const QString delimKey = leftPath + QLatin1Char('|') + rightPath;
        if (delimKey != lastAutoDelimKey_) {
            lastAutoDelimKey_ = delimKey;
            const char dLeft = isPlainDelimitedTablePath(leftPath)
                ? tablecompare::detectDelimiter(leftPath, ',')
                : ',';
            const char dRight = isPlainDelimitedTablePath(rightPath)
                ? tablecompare::detectDelimiter(rightPath, dLeft)
                : dLeft;
            const char primaryDelim = isPlainDelimitedTablePath(leftPath) ? dLeft : dRight;
            const int idx = c.delimiterCombo->findData(static_cast<int>(primaryDelim));
            if (idx >= 0 && c.delimiterCombo->currentIndex() != idx) {
                const QSignalBlocker block(c.delimiterCombo);
                c.delimiterCombo->setCurrentIndex(idx);
            }
            options.delimiter = primaryDelim;
            options.delimiterB = (dRight != primaryDelim) ? dRight : 0;
        } else {
            const char dRight = isPlainDelimitedTablePath(rightPath)
                ? tablecompare::detectDelimiter(rightPath, options.delimiter)
                : options.delimiter;
            options.delimiterB = (dRight != options.delimiter) ? dRight : 0;
        }
    }
    if (options.delimiter == 0 && c.fixedWidthsEdit && !c.fixedWidthsEdit->text().trimmed().isEmpty()) {
        QString fwErr;
        options.fixedColumnWidths = tablecompare::parseFixedWidthsSpec(c.fixedWidthsEdit->text(), &fwErr);
        if (!fwErr.isEmpty()) {
            if (titleOut) *titleOut = text("固定列宽无效");
            if (errorOut) *errorOut = fwErr;
            return false;
        }
    }
    options.hasHeader = c.headerCheck->isChecked();
    options.alignColumnsByHeader = c.alignColumnsCheck->isChecked();
    options.ignoreWhitespace = c.whitespaceCheck->isChecked();
    options.ignoreCase = c.caseCheck->isChecked();
    options.numericTolerance = c.numericToleranceSpin->value();
    options.dateTimeToleranceSeconds = c.dateTimeToleranceSpin->value();
    options.mergeMode = c.mergeModeCombo->currentData().toInt();
    options.formulaMode = c.formulaModeCombo->currentData().toInt();

    if (!userTouchedHeader_ && !restoring && !c.alignColumnsCheck->isChecked()) {
        const QString probeSheet = leftXlsx && c.leftSheetCombo->isEnabled() ? c.leftSheetCombo->currentData().toString() : QString();
        const int probeHtml = leftHtml && c.leftSheetCombo->isEnabled() ? c.leftSheetCombo->currentData().toInt() : 0;
        const QString headerKey = leftPath + QLatin1Char('|') + probeSheet + QLatin1Char('|') + QString::number(probeHtml);
        if (headerKey != lastAutoHeaderKey_) {
            lastAutoHeaderKey_ = headerKey;
            const bool detected = tableui::detectSmartHasHeader(leftPath, options.delimiter, probeSheet, probeHtml);
            if (c.headerCheck->isChecked() != detected) {
                const QSignalBlocker block(c.headerCheck);
                c.headerCheck->setChecked(detected);
                c.alignColumnsCheck->setEnabled(detected && !busy);
            }
        }
        options.hasHeader = c.headerCheck->isChecked();
    }
    if (!restoring && options.delimiter != 0
        && isPlainDelimitedTablePath(leftPath) && isPlainDelimitedTablePath(rightPath)) {
        const char rightDelim = options.delimiterB != 0 ? options.delimiterB : options.delimiter;
        const QString smartKey = leftPath + QLatin1Char('|') + rightPath
            + QLatin1Char('|') + QLatin1Char(options.delimiter)
            + QLatin1Char('|') + QLatin1Char(rightDelim)
            + QLatin1Char('|') + (options.hasHeader ? QLatin1Char('1') : QLatin1Char('0'));
        if (smartKey != lastAutoSmartKey_) {
            lastAutoSmartKey_ = smartKey;
            const QVector<QStringList> rowsA = readSampleDelimitedRows(leftPath, options.delimiter, 128);
            const QVector<QStringList> rowsB = readSampleDelimitedRows(rightPath, rightDelim, 128);
            if (options.hasHeader && !userTouchedAlignColumns_ && !rowsA.isEmpty() && !rowsB.isEmpty()) {
                if (headersSuggestAlignByName(rowsA.first(), rowsB.first())) {
                    const QSignalBlocker block(c.alignColumnsCheck);
                    c.alignColumnsCheck->setEnabled(!busy);
                    c.alignColumnsCheck->setChecked(true);
                    options.alignColumnsByHeader = true;
                    autoAppliedAlignColumns_ = true;
                }
            }
            if (!userTouchedKeyColumn_ && options.keyColumn < 0 && options.keyColumns.isEmpty()
                && !options.ignoredColumns.contains(0) && !options.unimportantColumns.contains(0)
                && rowsSuggestFirstColumnKey(rowsA, rowsB, options.hasHeader)) {
                const QSignalBlocker block(c.keyColumnSpin);
                c.keyColumnSpin->setValue(1);
                options.keyColumn = 0;
                allKeys.prepend(0);
                autoAppliedKeyColumn_ = true;
            }
        }
    }
    if (leftXlsx) {
        if (!c.leftSheetCombo->isEnabled() || !c.leftSheetCombo->currentData().isValid()) {
            if (titleOut) *titleOut = text("XLSX 工作表无效");
            if (errorOut) *errorOut = text("无法读取左侧 XLSX 工作表，请检查文件是否有效。");
            return false;
        }
        options.leftSheetName = c.leftSheetCombo->currentData().toString();
    } else if (leftHtml && c.leftSheetCombo->isEnabled()) {
        options.leftHtmlTable = c.leftSheetCombo->currentData().toInt();
    }
    if (rightXlsx) {
        if (!c.rightSheetCombo->isEnabled() || !c.rightSheetCombo->currentData().isValid()) {
            if (titleOut) *titleOut = text("XLSX 工作表无效");
            if (errorOut) *errorOut = text("无法读取右侧 XLSX 工作表，请检查文件是否有效。");
            return false;
        }
        options.rightSheetName = c.rightSheetCombo->currentData().toString();
    } else if (rightHtml && c.rightSheetCombo->isEnabled()) {
        options.rightHtmlTable = c.rightSheetCombo->currentData().toInt();
    }
    if (leftXlsx && rightXlsx && options.leftSheetName == options.rightSheetName) options.xlsxSheetName = options.leftSheetName;

    const QString mapRaw = c.columnMappingEdit->text().trimmed();
    if (!mapRaw.isEmpty()) {
        const QStringList parts = mapRaw.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (const QString& part : parts) {
            const int eq = part.indexOf(QLatin1Char('='));
            if (eq > 0) {
                const QString k = part.left(eq).trimmed();
                const QString v = part.mid(eq + 1).trimmed();
                if (!k.isEmpty() && !v.isEmpty()) options.columnNameMapping.insert(k, v);
            }
        }
    }
    const QString rulesRaw = c.columnRulesEdit->text().trimmed();
    if (!rulesRaw.isEmpty()) {
        const QStringList parts = rulesRaw.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (const QString& part : parts) {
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
    options.sortByKeyColumns = c.sortCheck->isChecked();
    options.alignUnsortedRows = allKeys.isEmpty() && c.alignUnsortedCheck && c.alignUnsortedCheck->isChecked();
    options.sortMemoryBytes = static_cast<qint64>(c.sortMemorySpin->value()) * 1024ll * 1024ll;
    options.sortTemporaryDirectory = c.sortTemporaryEdit->text().trimmed();
    options.lookaheadRecords = c.lookaheadSpin->value();
    options.maxRecordBytes = static_cast<qint64>(c.recordSizeSpin->value()) * 1024ll * 1024ll;
    options.maxDifferences = static_cast<quint64>(c.maxDifferencesSpin->value());
    options.maxEqualRows = options.maxDifferences;
    options.stopAfterMaxDifferences = c.stopAtMaxCheck->isChecked();
    *optionsOut = options;
    return true;
}

bool TableSheetCoordinator::setDataColumnIgnored(const OptionsControls& c, int columnIndex, bool ignored, QString* errorOut)
{
    if (columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> keys;
    if (!parseKeyColumns(c.keyColumnSpin, c.additionalKeyColumnsEdit, &keys, errorOut)) return false;
    if (c.keyColumnSpin->value() > 0) keys.prepend(c.keyColumnSpin->value() - 1);
    if (ignored && keys.contains(columnIndex)) {
        if (errorOut) *errorOut = text("关键列不能同时设为忽略列。");
        return false;
    }
    QSet<int> cols;
    if (!parseIgnoredColumns(c.ignoredColumnsEdit, keys, &cols, errorOut)) return false;
    if (ignored) {
        cols.insert(columnIndex);
        if (c.unimportantColumnsEdit) {
            QSet<int> unimp;
            if (parseUnimportantColumns(c.unimportantColumnsEdit, keys, &unimp, nullptr) && unimp.remove(columnIndex)) {
                c.unimportantColumnsEdit->setText(joinColumns(QList<int>(unimp.begin(), unimp.end())));
            }
        }
    } else {
        cols.remove(columnIndex);
    }
    c.ignoredColumnsEdit->setText(joinColumns(QList<int>(cols.begin(), cols.end())));
    return true;
}

bool TableSheetCoordinator::setDataColumnUnimportant(const OptionsControls& c, int columnIndex, bool unimportant, QString* errorOut)
{
    if (columnIndex < 0 || columnIndex > 4095 || !c.unimportantColumnsEdit) return false;
    QVector<int> keys;
    if (!parseKeyColumns(c.keyColumnSpin, c.additionalKeyColumnsEdit, &keys, errorOut)) return false;
    if (c.keyColumnSpin->value() > 0) keys.prepend(c.keyColumnSpin->value() - 1);
    if (unimportant && keys.contains(columnIndex)) {
        if (errorOut) *errorOut = text("关键列不能同时设为不重要列。");
        return false;
    }
    QSet<int> cols;
    if (!parseUnimportantColumns(c.unimportantColumnsEdit, keys, &cols, errorOut)) return false;
    if (unimportant) {
        cols.insert(columnIndex);
        QSet<int> ign;
        if (parseIgnoredColumns(c.ignoredColumnsEdit, keys, &ign, nullptr) && ign.remove(columnIndex)) {
            c.ignoredColumnsEdit->setText(joinColumns(QList<int>(ign.begin(), ign.end())));
        }
    } else {
        cols.remove(columnIndex);
    }
    c.unimportantColumnsEdit->setText(joinColumns(QList<int>(cols.begin(), cols.end())));
    return true;
}

bool TableSheetCoordinator::setPrimaryKeyColumn(const OptionsControls& c, int columnIndex, QString* errorOut)
{
    if (columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> extra;
    if (!parseKeyColumns(c.keyColumnSpin, c.additionalKeyColumnsEdit, &extra, errorOut)) return false;
    extra.removeAll(columnIndex);
    c.additionalKeyColumnsEdit->setText(joinColumns(QList<int>(extra.begin(), extra.end())));
    if (!setDataColumnIgnored(c, columnIndex, false, errorOut)) return false;
    if (c.unimportantColumnsEdit && !setDataColumnUnimportant(c, columnIndex, false, errorOut)) return false;
    c.keyColumnSpin->setValue(columnIndex + 1);
    return true;
}

bool TableSheetCoordinator::setAdditionalKeyColumn(const OptionsControls& c, int columnIndex, bool enabled, QString* errorOut)
{
    if (columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> extra;
    if (!parseKeyColumns(c.keyColumnSpin, c.additionalKeyColumnsEdit, &extra, errorOut)) return false;
    if (enabled && c.keyColumnSpin->value() == columnIndex + 1) {
        if (errorOut) *errorOut = text("该列已是主关键列。");
        return false;
    }
    if (enabled) {
        if (!setDataColumnIgnored(c, columnIndex, false, errorOut)) return false;
        if (c.unimportantColumnsEdit && !setDataColumnUnimportant(c, columnIndex, false, errorOut)) return false;
        if (!extra.contains(columnIndex)) extra.append(columnIndex);
    } else {
        extra.removeAll(columnIndex);
    }
    c.additionalKeyColumnsEdit->setText(joinColumns(QList<int>(extra.begin(), extra.end())));
    return true;
}

bool TableSheetCoordinator::setColumnRuleType(const OptionsControls& c, int columnIndex, int kind)
{
    if (columnIndex < 0 || columnIndex > 4095 || kind < AutoKind || kind > DateKind) return false;
    const QStringList raw = c.columnRulesEdit->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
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
            const QString tol = fields.at(2).trimmed();
            if (kind == NumberKind && fields.at(1).trimmed().toLower() == QStringLiteral("number")) {
                if (tol.toDouble(&ok) >= 0.0 && ok) rule += QLatin1Char(':') + tol;
            } else if (kind == DateKind && fields.at(1).trimmed().toLower() == QStringLiteral("datetime")) {
                if (tol.toLongLong(&ok) >= 0 && ok) rule += QLatin1Char(':') + tol;
            }
        }
        kept.append(rule);
    }
    const QString joined = kept.join(QLatin1Char(';'));
    if (joined != c.columnRulesEdit->text().trimmed()) c.columnRulesEdit->setText(joined);
    return true;
}
