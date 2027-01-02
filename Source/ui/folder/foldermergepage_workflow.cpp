#include "foldermergepage.h"
#include "foldermergetablemodel.h"

#include "apptheme_tokens.h"
#include "asynctaskhost.h"
#include "emptystateoverlay.h"
#include "foldercopy.h"
#include "formatutils.h"
#include "pairedresultview.h"
#include "pairedresultview_overview.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "toastwidget.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QBrush>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QSizePolicy>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <map>
#include <memory>

namespace {


QStringList splitMergePatterns(const QString& raw)
{
    QStringList out;
    const QStringList parts = raw.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) out.append(trimmed);
    }
    return out;
}


bool pathInside(const QString& path, const QString& root)
{
    const QString cleanPath = QDir::fromNativeSeparators(QDir::cleanPath(path));
    const QString cleanRoot = QDir::fromNativeSeparators(QDir::cleanPath(root));
    if (cleanPath.isEmpty() || cleanRoot.isEmpty()) {
        return false;
    }
    if (cleanPath.compare(cleanRoot, Qt::CaseInsensitive) == 0) {
        return true;
    }
    const QString prefix = cleanRoot.endsWith(QLatin1Char('/'))
        ? cleanRoot
        : (cleanRoot + QLatin1Char('/'));
    return cleanPath.startsWith(prefix, Qt::CaseInsensitive);
}

} // namespace

void FolderMergePage::initTableModel()
{
    tableModel_ = new FolderMergeTableModel(&entries_, this);
    table_->setModel(tableModel_);
    connect(table_, &QTableView::clicked, this, [this](const QModelIndex& idx) {
        if (!idx.isValid() || idx.column() != 0 || !tableModel_ || !tableModel_->isDirectoryRow(idx.row())) return;
        const QPoint vpPos = table_->viewport()->mapFromGlobal(QCursor::pos());
        const QRect cellRect = table_->visualRect(idx);
        const int indentPx = table_->fontMetrics().horizontalAdvance(
            QString(tableModel_->depthAt(idx.row()) * 2, QLatin1Char(' ')));
        if (vpPos.x() >= cellRect.left() && vpPos.x() <= cellRect.left() + indentPx + 24) {
            toggleDirectoryRow(idx.row());
        }
    });
    auto* spaceToggle = new QShortcut(QKeySequence(Qt::Key_Space), table_);
    spaceToggle->setContext(Qt::WidgetWithChildrenShortcut);
    connect(spaceToggle, &QShortcut::activated, this, [this]() {
        const QModelIndex cur = table_->currentIndex();
        if (cur.isValid()) toggleDirectoryRow(cur.row());
    });
}

bool FolderMergePage::isDirectoryRow(int row) const
{
    return tableModel_ && tableModel_->isDirectoryRow(row);
}

bool FolderMergePage::toggleDirectoryRow(int row)
{
    if (!tableModel_ || !tableModel_->isDirectoryRow(row)) return false;
    const QString dirKey = tableModel_->dirPathAt(row);
    const int scrollVal = table_->verticalScrollBar() ? table_->verticalScrollBar()->value() : 0;
    if (!tableModel_->toggleDirectory(row)) return false;
    const int restoredRow = tableModel_->rowForDirPath(dirKey);
    if (restoredRow >= 0) {
        table_->selectRow(restoredRow);
        table_->setCurrentIndex(tableModel_->index(restoredRow, 0));
    }
    if (table_->verticalScrollBar()) table_->verticalScrollBar()->setValue(scrollVal);
    if (diffOverview_) diffOverview_->rebuildCache();
    updateChoiceButtons();
    return true;
}

void FolderMergePage::setDetailColumnsVisible(bool visible)
{
    if (!table_) return;
    for (int col = 3; col <= 8; ++col) {
        table_->setColumnHidden(col, !visible);
    }
}

void FolderMergePage::setStructuredTreeMode(bool enabled)
{
    if (!tableModel_) return;
    tableModel_->setStructured(enabled);
    if (diffOverview_) diffOverview_->rebuildCache();
    updateChoiceButtons();
}

void FolderMergePage::expandAllDirectories()
{
    if (!tableModel_) return;
    tableModel_->expandAll();
    if (diffOverview_) diffOverview_->rebuildCache();
    updateChoiceButtons();
}

void FolderMergePage::collapseAllDirectories()
{
    if (!tableModel_) return;
    tableModel_->collapseAll();
    if (diffOverview_) diffOverview_->rebuildCache();
    updateChoiceButtons();
}

void FolderMergePage::jumpConflict(int dir)
{
    if (!table_ || !tableModel_) return;
    const int rows = tableModel_->rowCount();
    if (rows <= 0) return;
    const int rawCur = table_->currentIndex().row();
    const int start = (rawCur < 0) ? (dir > 0 ? -1 : rows) : rawCur;
    for (int step = 1; step <= rows; ++step) {
        const int r = (start + dir * step + rows * 2) % rows;
        const int ei = entryIndexAtRow(r);
        if (ei >= 0 && ei < entries_.size()
            && (entries_.at(ei).choice == foldermerge::Unresolved
                || entries_.at(ei).status == foldermerge::Conflict
                || entries_.at(ei).status == foldermerge::AddedConflict
                || entries_.at(ei).status == foldermerge::DeleteConflict
                || entries_.at(ei).status == foldermerge::ReadError)) {
            table_->selectRow(r);
            table_->scrollTo(tableModel_->index(r, 0), QAbstractItemView::PositionAtCenter);
            return;
        }
    }
}

int FolderMergePage::entryIndexAtRow(int row) const
{
    return tableModel_ ? tableModel_->entryIndexAt(row) : -1;
}

void FolderMergePage::browseLeft()
{
    const QString chosen = workflowux::browseExistingDirectory(
        this, i18n::tr("选择左侧文件夹"), leftEdit_->text(), rightEdit_->text(), QStringLiteral("foldermerge"));
    if (!chosen.isEmpty()) {
        leftEdit_->setText(chosen);
        if (!baseEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) analyze();
    }
}

void FolderMergePage::browseBase()
{
    const QString chosen = workflowux::browseExistingDirectory(
        this, i18n::tr("选择基准文件夹"), baseEdit_->text(), leftEdit_->text(), QStringLiteral("foldermerge"));
    if (!chosen.isEmpty()) {
        baseEdit_->setText(chosen);
        if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) analyze();
    }
}

void FolderMergePage::browseRight()
{
    const QString chosen = workflowux::browseExistingDirectory(
        this, i18n::tr("选择右侧文件夹"), rightEdit_->text(), leftEdit_->text(), QStringLiteral("foldermerge"));
    if (!chosen.isEmpty()) {
        rightEdit_->setText(chosen);
        if (!leftEdit_->text().trimmed().isEmpty() && !baseEdit_->text().trimmed().isEmpty()) analyze();
    }
}

void FolderMergePage::browseOutput()
{
    const QString chosen = workflowux::browseExistingDirectory(
        this, i18n::tr("选择输出文件夹"), outputEdit_->text(), leftEdit_->text(), QStringLiteral("foldermerge_out"));
    if (!chosen.isEmpty()) outputEdit_->setText(chosen);
}

void FolderMergePage::analyze()
{
    if (busy()) return;
    const QString left = leftEdit_->text().trimmed();
    const QString base = baseEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    if (left.isEmpty() || base.isEmpty() || right.isEmpty()) {
        QMessageBox::warning(this, i18n::tr("无法分析"), i18n::tr("左侧、基准和右侧文件夹都必须填写。"));
        return;
    }
    foldermerge::MergeOptions options;
    options.blockSize = 8ll * 1024ll * 1024ll;
    options.includePatterns = includeEdit_ ? splitMergePatterns(includeEdit_->text()) : QStringList{};
    if (options.includePatterns.isEmpty()) options.includePatterns << QStringLiteral("*");
    options.excludePatterns = excludeEdit_ ? splitMergePatterns(excludeEdit_->text()) : QStringList{};
    options.includeHidden = !hiddenCheck_ || hiddenCheck_->isChecked();
    options.skipSymlinks = true;

    lastSkippedSymlinks_ = 0;
    summaryLabel_->setText(i18n::tr("正在后台分析三方文件夹差异..."));
    progressBar_->setRange(0, 0);
    auto sharedResult = std::make_shared<foldermerge::MergeResult>();
    setRunning(true);
    taskHost_->start(
        [left, base, right, options, sharedResult](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) -> comparetask::AsyncTaskOutcome {
            *sharedResult = foldermerge::analyzeFolders(
                left, base, right, options,
                [&canceled]() { return canceled.load(std::memory_order_relaxed); });
            return {sharedResult->ok, sharedResult->canceled, sharedResult->error};
        },
        [this, sharedResult](const comparetask::AsyncTaskOutcome& outcome) {
            progressBar_->setRange(0, 1000);
            progressBar_->setValue(outcome.ok ? 1000 : 0);
            setRunning(false);
            if (outcome.canceled) {
                summaryLabel_->setText(i18n::tr("三方文件夹分析已取消。"));
                return;
            }
            if (!outcome.ok) {
                summaryLabel_->setText(i18n::tr("三方分析失败：") + outcome.error);
                QMessageBox::warning(this, i18n::tr("三方分析失败"), outcome.error);
                return;
            }
            entries_ = sharedResult->entries;
            lastSkippedSymlinks_ = sharedResult->skippedSymlinks;
            rebuildTable();
            updateSummary();
        });
}

bool FolderMergePage::markRelativePathMerged(const QString& relativePath,
                                               const QString& savedPath)
{
    const QString normTarget = QDir::fromNativeSeparators(QDir::cleanPath(relativePath.trimmed()));
    if (normTarget.isEmpty()) return false;
    bool updated = false;
    for (int i = 0; i < entries_.size(); ++i) {
        const QString normEntry = QDir::fromNativeSeparators(QDir::cleanPath(entries_.at(i).relativePath));
        if (normEntry.compare(normTarget, Qt::CaseInsensitive) == 0) {
            entries_[i].status = foldermerge::Merged;
            entries_[i].choice = foldermerge::UseMerged;
            entries_[i].mergedPath = savedPath;
            updated = true;
            break;
        }
    }
    if (!updated) return false;
    rebuildTable();
    updateSummary();
    summaryLabel_->setText(i18n::tr("已记录手动合并结果：%1").arg(normTarget));
    return true;
}

void FolderMergePage::chooseLeft() { choose(foldermerge::UseLeft); }
void FolderMergePage::chooseBase() { choose(foldermerge::UseBase); }
void FolderMergePage::chooseRight() { choose(foldermerge::UseRight); }
void FolderMergePage::chooseSkip() { choose(foldermerge::Skip); }

void FolderMergePage::choose(foldermerge::MergeChoice choice)
{
    if (busy()) return;
    QSet<int> selectedRows;
    if (table_->selectionModel()) {
        for (const QModelIndex& idx : table_->selectionModel()->selectedRows()) {
            selectedRows.insert(idx.row());
        }
    }
    if (selectedRows.isEmpty() && table_->currentIndex().isValid()) {
        selectedRows.insert(table_->currentIndex().row());
    }
    if (selectedRows.isEmpty()) {
        summaryLabel_->setText(i18n::tr("请先在结果表中选择一行或多行后再设置裁决。"));
        return;
    }
    QList<int> rows = selectedRows.values();
    std::sort(rows.begin(), rows.end());
    QSet<int> targetEntries;
    for (int row : rows) {
        if (tableModel_) {
            for (int ei : tableModel_->entryIndicesForRow(row)) {
                targetEntries.insert(ei);
            }
        }
    }
    QList<int> entryList = targetEntries.values();
    std::sort(entryList.begin(), entryList.end());
    const int anchorRow = table_->currentIndex().isValid() ? table_->currentIndex().row() : rows.first();
    const int anchorEntryIdx = entryIndexAtRow(anchorRow);
    const QString anchorDirPath = tableModel_ ? tableModel_->dirPathAt(anchorRow) : QString();
    const int scrollVal = table_->verticalScrollBar() ? table_->verticalScrollBar()->value() : 0;

    QString error;
    bool anyChanged = false;
    bool failed = false;
    for (int entryIdx : entryList) {
        if (entryIdx < 0 || entryIdx >= entries_.size()) continue;
        if (!foldermerge::setChoice(&entries_, entryIdx, choice, &error)) {
            failed = true;
            break;
        }
        anyChanged = true;
        if (entries_.at(entryIdx).status == foldermerge::Merged && choice != foldermerge::UseMerged) {
            entries_[entryIdx].status = foldermerge::Conflict;
        }
    }
    if (anyChanged) {
        const int filterMode = filterCombo_ ? filterCombo_->currentData().toInt() : 0;
        if (filterMode == 1 || !tableModel_) {
            rebuildTable();
            if (tableModel_ && tableModel_->rowCount() > 0) {
                int target = anchorEntryIdx >= 0 ? tableModel_->rowForEntryIndex(anchorEntryIdx)
                    : (!anchorDirPath.isEmpty() ? tableModel_->rowForDirPath(anchorDirPath) : -1);
                if (target < 0) target = qBound(0, anchorRow, tableModel_->rowCount() - 1);
                table_->selectRow(target);
                table_->setCurrentIndex(tableModel_->index(target, 0));
            }
            if (table_->verticalScrollBar()) table_->verticalScrollBar()->setValue(scrollVal);
        } else {
            tableModel_->refreshDirectoryCounts();
            if (diffOverview_) diffOverview_->rebuildCache();
        }
        updateSummary();
    }
    if (failed) {
        QMessageBox::warning(this, i18n::tr("选择失败"), error);
    }
}

bool FolderMergePage::entryMatchesFilter(const foldermerge::MergeEntry& entry) const
{
    const int mode = filterCombo_ ? filterCombo_->currentData().toInt() : 0;
    if (mode == 1) {
        const bool isConflict = entry.choice == foldermerge::Unresolved
            || entry.status == foldermerge::Conflict
            || entry.status == foldermerge::AddedConflict
            || entry.status == foldermerge::DeleteConflict
            || entry.status == foldermerge::ReadError;
        if (!isConflict) return false;
    } else if (mode == 2) {
        if (entry.status == foldermerge::Equal) return false;
    }
    const QString keyword = filterEdit_ ? filterEdit_->text().trimmed() : QString();
    if (!keyword.isEmpty()
        && !entry.relativePath.contains(keyword, Qt::CaseInsensitive)) {
        return false;
    }
    return true;
}

void FolderMergePage::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
    if (table_ && table_->viewport()) {
        table_->viewport()->update();
    }
}

void FolderMergePage::rebuildTable()
{
    if (emptyOverlay_) {
        emptyOverlay_->setVisible(entries_.isEmpty());
    }
    QVector<int> visible;
    visible.reserve(entries_.size());
    for (int i = 0; i < entries_.size(); ++i) {
        if (entryMatchesFilter(entries_.at(i))) {
            visible.append(i);
        }
    }
    if (tableModel_) {
        if (structuredTreeAction_) {
            tableModel_->setStructured(structuredTreeAction_->isChecked());
        }
        tableModel_->setVisibleIndices(std::move(visible));
    }
    if (printPreviewAction_) printPreviewAction_->setEnabled(!entries_.isEmpty());
    if (exportPdfAction_) exportPdfAction_->setEnabled(!entries_.isEmpty());
    if (prevConflictBtn_) prevConflictBtn_->setEnabled(!entries_.isEmpty());
    if (nextConflictBtn_) nextConflictBtn_->setEnabled(!entries_.isEmpty());
    if (diffOverview_) {
        diffOverview_->rebuildCache();
    }
    updateChoiceButtons();
}

void FolderMergePage::updateSummary()
{
    int mergedCount = 0;
    int equalCount = 0;
    int changedCount = 0;
    int unresolvedCount = 0;
    for (const auto& e : entries_) {
        if (e.choice == foldermerge::UseMerged) ++mergedCount;
        if (e.choice == foldermerge::Unresolved) ++unresolvedCount;
        if (e.status == foldermerge::Equal) {
            ++equalCount;
        } else {
            ++changedCount;
        }
    }
    QString error;
    const foldermerge::MergePlan plan = foldermerge::buildPlan(entries_, outputEdit_->text().trimmed(), &error);
    if (!error.isEmpty()) {
        if (!entries_.isEmpty()) {
            QString summary = i18n::tr("共 %1 项（相同 %2，变更 %3，未解决冲突 %4） · %5")
                                  .arg(entries_.size())
                                  .arg(equalCount)
                                  .arg(changedCount)
                                  .arg(unresolvedCount)
                                  .arg(error);
            if (lastSkippedSymlinks_ > 0) {
                summary += i18n::tr("（已安全跳过 %1 个符号链接）").arg(lastSkippedSymlinks_);
            }
            summaryLabel_->setText(summary);
        } else {
            summaryLabel_->setText(error);
        }
        executeButton_->setEnabled(false);
        executeAction_->setEnabled(false);
        return;
    }
    QString summary = i18n::tr("共 %1 项（相同 %2，变更 %3）；待复制 %4 项；已手动合并 %5 项；未解决 %6 项；跳过 %7 项")
                               .arg(entries_.size())
                               .arg(equalCount)
                               .arg(changedCount)
                               .arg(plan.copies.size())
                               .arg(mergedCount)
                               .arg(plan.unresolvedCount)
                               .arg(plan.skippedCount);
    if (!plan.deletes.isEmpty()) {
        summary += i18n::tr("；待清理旧文件 %1 项").arg(plan.deletes.size());
    }
    if (lastSkippedSymlinks_ > 0) {
        summary += i18n::tr("（已安全跳过 %1 个符号链接）").arg(lastSkippedSymlinks_);
    }
    summaryLabel_->setText(summary);
    const bool ready = !entries_.isEmpty() && plan.unresolvedCount == 0;
    executeButton_->setEnabled(ready);
    executeAction_->setEnabled(ready);
}

void FolderMergePage::execute()
{
    const QString output = outputEdit_->text().trimmed();
    QString error;
    const foldermerge::MergePlan plan = foldermerge::buildPlan(entries_, output, &error);
    if (!error.isEmpty() || plan.unresolvedCount > 0) {
        QMessageBox::warning(this, i18n::tr("无法执行合并"), error.isEmpty() ? i18n::tr("仍有未解决冲突，不能执行合并。") : error);
        return;
    }
    const QFileInfo outputInfo(output);
    const QString left = QFileInfo(leftEdit_->text().trimmed()).canonicalFilePath();
    const QString base = QFileInfo(baseEdit_->text().trimmed()).canonicalFilePath();
    const QString right = QFileInfo(rightEdit_->text().trimmed()).canonicalFilePath();
    const QString outputCanonical = outputInfo.exists() ? outputInfo.canonicalFilePath() : QDir::cleanPath(outputInfo.absoluteFilePath());
    if (outputCanonical.isEmpty() || pathInside(outputCanonical, left) || pathInside(outputCanonical, base) || pathInside(outputCanonical, right)) {
        QMessageBox::warning(this, i18n::tr("输出路径不安全"), i18n::tr("输出文件夹不能位于三个输入文件夹内。"));
        return;
    }
    if (outputInfo.exists() && !outputInfo.isDir()) {
        QMessageBox::warning(this, i18n::tr("输出路径无效"), i18n::tr("输出路径不是文件夹。"));
        return;
    }
    if (outputInfo.exists()) {
        const QStringList existing = QDir(output).entryList(
            QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        if (!existing.isEmpty()
            && QMessageBox::question(
                   this,
                   i18n::tr("输出文件夹非空"),
                   i18n::tr("输出文件夹中已有 %1 个文件或目录，继续执行可能覆盖同名文件。确认写入该文件夹吗？")
                       .arg(existing.size()),
                   QMessageBox::Yes | QMessageBox::No,
                   QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
    }
    if (QMessageBox::question(
            this,
            i18n::tr("确认执行合并"),
            i18n::tr("将按当前预览向输出文件夹复制 %1 项、删除 %2 项（其余项跳过）。确认继续执行合并吗？")
                .arg(plan.copies.size())
                .arg(plan.deletes.size()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) return;
    if (busy()) return;
    if (!QDir().mkpath(output)) {
        QMessageBox::warning(this, i18n::tr("创建输出失败"), i18n::tr("无法创建输出文件夹。"));
        return;
    }
    if (plan.copies.isEmpty() && plan.deletes.isEmpty()) {
        summaryLabel_->setText(i18n::tr("三方文件夹合并已完成（所有项均已就绪或跳过）。"));
        QMessageBox::information(this, i18n::tr("合并完成"), i18n::tr("三方文件夹合并已完成（所有项均已就绪或跳过）。"));
        return;
    }
    summaryLabel_->setText(i18n::tr("正在后台执行三方合并..."));
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    const QVector<foldercopy::CopyOperation> ops = plan.copies;
    const QVector<QString> deletes = plan.deletes;
    const QString outRootClean = QDir::cleanPath(QFileInfo(output).canonicalFilePath().isEmpty()
                                                 ? QFileInfo(output).absoluteFilePath()
                                                 : QFileInfo(output).canonicalFilePath());
    setRunning(true);
    taskHost_->start(
        [ops, deletes, outRootClean](const std::atomic_bool& canceled,
              const comparetask::AsyncTaskHost::ProgressReporter& reportProgress) -> comparetask::AsyncTaskOutcome {
            if (!ops.isEmpty()) {
                const foldercopy::CopyResult res = foldercopy::copyFilesAtomically(
                    ops, 8ll * 1024ll * 1024ll,
                    [&canceled]() { return canceled.load(std::memory_order_relaxed); },
                    [&reportProgress](const foldercopy::CopyProgress& p) {
                        reportProgress(static_cast<int>(p.filesCopied),
                                       static_cast<int>(p.filesTotal),
                                       p.currentPath);
                    });
                if (!res.ok) {
                    return {false, res.canceled, res.error};
                }
            }
            const int delTotal = deletes.size();
            for (int i = 0; i < delTotal; ++i) {
                if (canceled.load(std::memory_order_relaxed)) {
                    return {false, true, QString()};
                }
                const QString delPath = deletes.at(i);
                const QFileInfo fi(delPath);
                const QString canonDel = fi.exists()
                    ? QDir::cleanPath(fi.canonicalFilePath())
                    : QDir::cleanPath(fi.absoluteFilePath());
                if (!pathInside(canonDel, outRootClean)
                    || fi.isSymLink() || fi.isSymbolicLink() || fi.isDir()) {
                    continue;
                }
                if (fi.exists() && !QFile::moveToTrash(delPath) && !QFile::remove(delPath)) {
                    return {false, false, i18n::tr("无法清理输出目录中的已删除文件：") + delPath};
                }
                QDir parentDir = QFileInfo(canonDel).absoluteDir();
                while (pathInside(parentDir.absolutePath(), outRootClean)
                       && QDir::cleanPath(parentDir.absolutePath()).compare(outRootClean, Qt::CaseInsensitive) != 0) {
                    if (!parentDir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot).isEmpty()) {
                        break;
                    }
                    const QString dirName = parentDir.dirName();
                    if (!parentDir.cdUp() || !parentDir.rmdir(dirName)) break;
                }
                reportProgress(i + 1, delTotal, delPath);
            }
            return {true, false, QString()};
        },
        [this](const comparetask::AsyncTaskOutcome& outcome) {
            setRunning(false);
            updateSummary();
            if (!outcome.ok) {
                const QString msg = outcome.canceled ? i18n::tr("合并已取消。") : outcome.error;
                summaryLabel_->setText(msg);
                QMessageBox::warning(this, i18n::tr("合并执行失败"), msg);
                return;
            }
            const QString msg = i18n::tr("三方文件夹合并已完成。");
            summaryLabel_->setText(msg);
            ToastWidget::showToast(this, msg);
        },
        [this](int copied, int total, const QString& current) {
            const int pct = total > 0 ? static_cast<int>(qint64(copied) * 1000 / total) : 0;
            progressBar_->setValue(qBound(0, pct, 1000));
            summaryLabel_->setText(i18n::tr("正在复制 %1 / %2：%3").arg(copied).arg(total).arg(current));
        });
}

namespace {

printbus::PrintJob buildFolderMergePrintJob(
    const QString& left, const QString& base, const QString& right,
    const QVector<foldermerge::MergeEntry>& entries, bool includeCount)
{
    QVector<QStringList> rows;
    rows.reserve(entries.size());
    for (const auto& e : entries) {
        rows.append(QStringList{e.relativePath, foldermerge::statusName(e.status), foldermerge::choiceName(e.choice)});
    }
    QVector<QPair<QString, QString>> meta = {
        {i18n::tr("左侧文件夹"), left},
        {i18n::tr("基准文件夹"), base},
        {i18n::tr("右侧文件夹"), right}
    };
    if (includeCount) {
        meta.append({i18n::tr("条目数"), QString::number(entries.size())});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("三方文件夹合并报告");
    job.html = printbus::buildTableHtml(
        job.title, meta,
        {i18n::tr("相对路径"), i18n::tr("状态"), i18n::tr("裁决")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_FolderMerge_Report.pdf");
    return job;
}

} // namespace

bool FolderMergePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = i18n::tr("当前没有可导出的文件夹合并分析结果。");
        return false;
    }
    return printbus::exportPdf(
        buildFolderMergePrintJob(leftEdit_->text(), baseEdit_->text(), rightEdit_->text(), entries_, true),
        path, error);
}

void FolderMergePage::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("打印预览"), i18n::tr("请先分析三方文件夹合并。"));
        return;
    }
    printbus::preview(
        this, buildFolderMergePrintJob(leftEdit_->text(), baseEdit_->text(), rightEdit_->text(), entries_, false));
}

void FolderMergePage::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("导出 PDF"), i18n::tr("请先分析三方文件夹合并。"));
        return;
    }
    printbus::promptExportPdf(
        this, buildFolderMergePrintJob(leftEdit_->text(), baseEdit_->text(), rightEdit_->text(), entries_, false));
}
