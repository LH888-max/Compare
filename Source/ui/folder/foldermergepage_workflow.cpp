#include "foldermergepage.h"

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
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QSizePolicy>
#include <QTableView>
#include <QVBoxLayout>

#include <algorithm>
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

QString formatMergeSize(qint64 bytes)
{
    return formatutils::formatBytes(bytes, formatutils::ByteUnitStyle::Short, -1);
}

QString formatMergeTime(qint64 modifiedMs)
{
    return formatutils::formatTimestampCached(modifiedMs);
}

} // namespace

class FolderMergeTableModel final : public QAbstractTableModel {
public:
    FolderMergeTableModel(const QVector<foldermerge::MergeEntry>* entries, QObject* parent)
        : QAbstractTableModel(parent), entries_(entries)
    {
    }

    void setVisibleIndices(QVector<int> indices)
    {
        beginResetModel();
        visibleIndices_ = std::move(indices);
        endResetModel();
    }

    void notifyRowsChanged(const QList<int>& rows)
    {
        for (int row : rows) {
            if (row >= 0 && row < visibleIndices_.size()) {
                emit dataChanged(index(row, 0), index(row, 8));
            }
        }
    }

    int entryIndexAt(int row) const
    {
        return (row >= 0 && row < visibleIndices_.size()) ? visibleIndices_.at(row) : -1;
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : static_cast<int>(visibleIndices_.size());
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 9;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || !entries_) return {};
        const int entryIdx = entryIndexAt(index.row());
        if (entryIdx < 0 || entryIdx >= entries_->size()) return {};
        const foldermerge::MergeEntry& entry = entries_->at(entryIdx);
        if (role == Qt::UserRole) {
            return entryIdx;
        }
        if (role == Qt::UserRole + 1) {
            return entry.status != foldermerge::Equal || entry.choice == foldermerge::Unresolved;
        }
        if (role == PairedResultView::OverviewColorRole) {
            const bool dark = apptheme::isAppDarkPalette();
            const apptheme::Tokens tk = apptheme::tokens(dark);
            if (entry.choice == foldermerge::Unresolved
                || entry.status == foldermerge::Conflict
                || entry.status == foldermerge::AddedConflict
                || entry.status == foldermerge::DeleteConflict
                || entry.status == foldermerge::ReadError) {
                return tk.danger;
            }
            if (entry.status == foldermerge::Merged || entry.choice == foldermerge::UseMerged) {
                return tk.success;
            }
            if (entry.status != foldermerge::Equal) {
                return tk.accent;
            }
            return QVariant();
        }
        if (role == Qt::TextAlignmentRole) {
            if (index.column() >= 3 && index.column() <= 5) {
                return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
            }
            return {};
        }
        if (role == Qt::BackgroundRole) {
            const bool dark = apptheme::isAppDarkPalette();
            const apptheme::Tokens tk = apptheme::tokens(dark);
            const auto tintFor = [&](const QColor& c, int alpha) {
                return apptheme::blendOver(QColor(c.red(), c.green(), c.blue(), alpha), tk.surface);
            };
            if (entry.choice == foldermerge::Unresolved
                || entry.status == foldermerge::Conflict
                || entry.status == foldermerge::AddedConflict
                || entry.status == foldermerge::DeleteConflict
                || entry.status == foldermerge::ReadError) {
                return QBrush(tintFor(tk.danger, dark ? 64 : 36));
            }
            if (entry.status == foldermerge::Merged || entry.choice == foldermerge::UseMerged) {
                return QBrush(tintFor(tk.success, dark ? 56 : 34));
            }
            if (entry.status != foldermerge::Equal) {
                return QBrush(tintFor(tk.accent, dark ? 44 : 26));
            }
            return {};
        }
        if (role == Qt::ToolTipRole) {
            return i18n::tr("左侧：%1（%2）\n基准：%3（%4）\n右侧：%5（%6）")
                .arg(formatMergeSize(entry.leftSize), formatMergeTime(entry.leftModifiedMs),
                     formatMergeSize(entry.baseSize), formatMergeTime(entry.baseModifiedMs),
                     formatMergeSize(entry.rightSize), formatMergeTime(entry.rightModifiedMs));
        }
        if (role != Qt::DisplayRole) {
            return {};
        }
        switch (index.column()) {
        case 0: return entry.relativePath;
        case 1: return foldermerge::statusName(entry.status);
        case 2: return foldermerge::choiceName(entry.choice);
        case 3: return formatMergeSize(entry.leftSize);
        case 4: return formatMergeSize(entry.baseSize);
        case 5: return formatMergeSize(entry.rightSize);
        case 6: return formatMergeTime(entry.leftModifiedMs);
        case 7: return formatMergeTime(entry.baseModifiedMs);
        case 8: return formatMergeTime(entry.rightModifiedMs);
        default: return {};
        }
    }

    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
        static const char* kHeaders[9] = {
            i18n::trNoop("相对路径"), i18n::trNoop("三方状态"), i18n::trNoop("采用选择"),
            i18n::trNoop("左侧大小"), i18n::trNoop("基准大小"), i18n::trNoop("右侧大小"),
            i18n::trNoop("左侧修改时间"), i18n::trNoop("基准修改时间"), i18n::trNoop("右侧修改时间")
        };
        return (section >= 0 && section < 9) ? i18n::tr(kHeaders[section]) : QVariant();
    }

private:
    const QVector<foldermerge::MergeEntry>* entries_ = nullptr;
    QVector<int> visibleIndices_;
};

void FolderMergePage::initTableModel()
{
    tableModel_ = new FolderMergeTableModel(&entries_, this);
    table_->setModel(tableModel_);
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
    QString error;
    for (int row : rows) {
        const int entryIdx = entryIndexAtRow(row);
        if (entryIdx < 0 || entryIdx >= entries_.size()) continue;
        if (!foldermerge::setChoice(&entries_, entryIdx, choice, &error)) {
            QMessageBox::warning(this, i18n::tr("选择失败"), error);
            return;
        }
        if (entries_.at(entryIdx).status == foldermerge::Merged && choice != foldermerge::UseMerged) {
            entries_[entryIdx].status = foldermerge::Conflict;
        }
    }
    const int filterMode = filterCombo_ ? filterCombo_->currentData().toInt() : 0;
    if (filterMode == 1 || !tableModel_) {
        rebuildTable();
    } else {
        tableModel_->notifyRowsChanged(rows);
        if (diffOverview_) diffOverview_->rebuildCache();
    }
    updateSummary();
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
        if (entry.choice != foldermerge::UseMerged) {
            return false;
        }
    } else if (mode == 3) {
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
        tableModel_->setVisibleIndices(std::move(visible));
    }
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

bool FolderMergePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = i18n::tr("当前没有可导出的文件夹合并分析结果。");
        return false;
    }
    QVector<QStringList> rows;
    for (const auto& e : entries_) {
        rows.append(QStringList{e.relativePath, foldermerge::statusName(e.status), foldermerge::choiceName(e.choice)});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("三方文件夹合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("左侧文件夹"), leftEdit_->text()}, {i18n::tr("基准文件夹"), baseEdit_->text()},
         {i18n::tr("右侧文件夹"), rightEdit_->text()}, {i18n::tr("条目数"), QString::number(entries_.size())}},
        {i18n::tr("相对路径"), i18n::tr("状态"), i18n::tr("裁决")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_FolderMerge_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void FolderMergePage::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("打印预览"), i18n::tr("请先分析三方文件夹合并。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& e : entries_) {
        rows.append(QStringList{e.relativePath, foldermerge::statusName(e.status), foldermerge::choiceName(e.choice)});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("三方文件夹合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("左侧文件夹"), leftEdit_->text()}, {i18n::tr("基准文件夹"), baseEdit_->text()},
         {i18n::tr("右侧文件夹"), rightEdit_->text()}},
        {i18n::tr("相对路径"), i18n::tr("状态"), i18n::tr("裁决")},
        rows);
    printbus::preview(this, job);
}

void FolderMergePage::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("导出 PDF"), i18n::tr("请先分析三方文件夹合并。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& e : entries_) {
        rows.append(QStringList{e.relativePath, foldermerge::statusName(e.status), foldermerge::choiceName(e.choice)});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("三方文件夹合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("左侧文件夹"), leftEdit_->text()}, {i18n::tr("基准文件夹"), baseEdit_->text()},
         {i18n::tr("右侧文件夹"), rightEdit_->text()}},
        {i18n::tr("相对路径"), i18n::tr("状态"), i18n::tr("裁决")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_FolderMerge_Report.pdf");
    printbus::promptExportPdf(this, job);
}
