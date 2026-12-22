#include "foldermergedialog.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "foldercopy.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAction>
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
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QStringList splitMergePatterns(const QString& raw)
{
    QStringList out;
    for (const QString& part : raw.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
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
    if (bytes < 0) return QStringLiteral("-");
    if (bytes < 1024) return QString::number(bytes) + QStringLiteral(" B");
    if (bytes < 1024ll * 1024ll) return QString::number(bytes / 1024.0, 'f', 1) + QStringLiteral(" KB");
    if (bytes < 1024ll * 1024ll * 1024ll) {
        return QString::number(bytes / (1024.0 * 1024.0), 'f', 2) + QStringLiteral(" MB");
    }
    return QString::number(bytes / (1024.0 * 1024.0 * 1024.0), 'f', 2) + QStringLiteral(" GB");
}

QString formatMergeTime(qint64 modifiedMs)
{
    if (modifiedMs < 0) return QStringLiteral("-");
    return QDateTime::fromMSecsSinceEpoch(modifiedMs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

} // namespace

void FolderMergeDialog::browseLeft()
{
    const QString chosen = QFileDialog::getExistingDirectory(this, text("选择左侧文件夹"), leftEdit_->text());
    if (!chosen.isEmpty()) {
        leftEdit_->setText(chosen);
        if (!baseEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) analyze();
    }
}

void FolderMergeDialog::browseBase()
{
    const QString chosen = QFileDialog::getExistingDirectory(this, text("选择基准文件夹"), baseEdit_->text());
    if (!chosen.isEmpty()) {
        baseEdit_->setText(chosen);
        if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) analyze();
    }
}

void FolderMergeDialog::browseRight()
{
    const QString chosen = QFileDialog::getExistingDirectory(this, text("选择右侧文件夹"), rightEdit_->text());
    if (!chosen.isEmpty()) {
        rightEdit_->setText(chosen);
        if (!leftEdit_->text().trimmed().isEmpty() && !baseEdit_->text().trimmed().isEmpty()) analyze();
    }
}

void FolderMergeDialog::browseOutput()
{
    const QString chosen = QFileDialog::getExistingDirectory(this, text("选择输出文件夹"), outputEdit_->text());
    if (!chosen.isEmpty()) outputEdit_->setText(chosen);
}

void FolderMergeDialog::analyze()
{
    if (busy()) return;
    const QString left = leftEdit_->text().trimmed();
    const QString base = baseEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    if (left.isEmpty() || base.isEmpty() || right.isEmpty()) {
        QMessageBox::warning(this, text("无法分析"), text("左侧、基准和右侧文件夹都必须填写。"));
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
    summaryLabel_->setText(text("正在后台分析三方文件夹差异..."));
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
            setRunning(false);
            if (outcome.canceled) {
                summaryLabel_->setText(text("三方文件夹分析已取消。"));
                return;
            }
            if (!outcome.ok) {
                summaryLabel_->setText(text("三方分析失败：") + outcome.error);
                QMessageBox::warning(this, text("三方分析失败"), outcome.error);
                return;
            }
            entries_ = sharedResult->entries;
            lastSkippedSymlinks_ = sharedResult->skippedSymlinks;
            rebuildTable();
            updateSummary();
        });
}

bool FolderMergeDialog::markRelativePathMerged(const QString& relativePath,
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
    summaryLabel_->setText(text("已记录手动合并结果：%1").arg(normTarget));
    return true;
}

void FolderMergeDialog::chooseLeft() { choose(foldermerge::UseLeft); }
void FolderMergeDialog::chooseBase() { choose(foldermerge::UseBase); }
void FolderMergeDialog::chooseRight() { choose(foldermerge::UseRight); }
void FolderMergeDialog::chooseSkip() { choose(foldermerge::Skip); }

void FolderMergeDialog::choose(foldermerge::MergeChoice choice)
{
    if (busy()) return;
    QSet<int> selectedRows;
    if (table_->selectionModel()) {
        for (const QModelIndex& idx : table_->selectionModel()->selectedRows()) {
            selectedRows.insert(idx.row());
        }
    }
    if (selectedRows.isEmpty() && table_->currentRow() >= 0) {
        selectedRows.insert(table_->currentRow());
    }
    if (selectedRows.isEmpty()) {
        summaryLabel_->setText(text("请先在结果表中选择一行或多行后再设置裁决。"));
        return;
    }
    QList<int> rows = selectedRows.values();
    std::sort(rows.begin(), rows.end());
    QString error;
    for (int row : rows) {
        if (row < 0 || row >= table_->rowCount()) continue;
        QTableWidgetItem* pathItem = table_->item(row, 0);
        const int entryIdx = pathItem ? pathItem->data(Qt::UserRole).toInt() : -1;
        if (entryIdx < 0 || entryIdx >= entries_.size()) continue;
        if (!foldermerge::setChoice(&entries_, entryIdx, choice, &error)) {
            QMessageBox::warning(this, text("选择失败"), error);
            return;
        }
        if (entries_.at(entryIdx).status == foldermerge::Merged && choice != foldermerge::UseMerged) {
            entries_[entryIdx].status = foldermerge::Conflict;
        }
    }
    rebuildTable();
    updateSummary();
}

bool FolderMergeDialog::entryMatchesFilter(const foldermerge::MergeEntry& entry) const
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

void FolderMergeDialog::rebuildTable()
{
    const bool dark = apptheme::isDark();
    table_->setRowCount(0);
    for (int i = 0; i < entries_.size(); ++i) {
        const foldermerge::MergeEntry& entry = entries_.at(i);
        if (!entryMatchesFilter(entry)) continue;
        const int row = table_->rowCount();
        table_->insertRow(row);
        auto* pathItem = new QTableWidgetItem(entry.relativePath);
        pathItem->setData(Qt::UserRole, i);
        auto* statusItem = new QTableWidgetItem(foldermerge::statusName(entry.status));
        auto* choiceItem = new QTableWidgetItem(foldermerge::choiceName(entry.choice));
        auto* leftSizeItem = new QTableWidgetItem(formatMergeSize(entry.leftSize));
        auto* baseSizeItem = new QTableWidgetItem(formatMergeSize(entry.baseSize));
        auto* rightSizeItem = new QTableWidgetItem(formatMergeSize(entry.rightSize));
        auto* leftTimeItem = new QTableWidgetItem(formatMergeTime(entry.leftModifiedMs));
        auto* baseTimeItem = new QTableWidgetItem(formatMergeTime(entry.baseModifiedMs));
        auto* rightTimeItem = new QTableWidgetItem(formatMergeTime(entry.rightModifiedMs));
        leftSizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        baseSizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        rightSizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        const QString tip = text("左侧：%1（%2）\n基准：%3（%4）\n右侧：%5（%6）")
            .arg(formatMergeSize(entry.leftSize), formatMergeTime(entry.leftModifiedMs),
                 formatMergeSize(entry.baseSize), formatMergeTime(entry.baseModifiedMs),
                 formatMergeSize(entry.rightSize), formatMergeTime(entry.rightModifiedMs));
        const apptheme::Tokens tk = apptheme::tokens(dark);
        auto tintFor = [&](const QColor& c, int alpha) {
            return apptheme::blendOver(QColor(c.red(), c.green(), c.blue(), alpha), tk.surface);
        };
        QColor tint;
        if (entry.choice == foldermerge::Unresolved
            || entry.status == foldermerge::Conflict
            || entry.status == foldermerge::AddedConflict
            || entry.status == foldermerge::DeleteConflict
            || entry.status == foldermerge::ReadError) {
            tint = tintFor(tk.danger, dark ? 64 : 36);
        } else if (entry.status == foldermerge::Merged || entry.choice == foldermerge::UseMerged) {
            tint = tintFor(tk.success, dark ? 56 : 34);
        } else if (entry.status != foldermerge::Equal) {
            tint = tintFor(tk.accent, dark ? 44 : 26);
        }
        QTableWidgetItem* rowItems[9] = {
            pathItem, statusItem, choiceItem,
            leftSizeItem, baseSizeItem, rightSizeItem,
            leftTimeItem, baseTimeItem, rightTimeItem
        };
        for (int col = 0; col < 9; ++col) {
            rowItems[col]->setToolTip(tip);
            if (tint.isValid()) rowItems[col]->setBackground(tint);
            table_->setItem(row, col, rowItems[col]);
        }
    }
    updateChoiceButtons();
}

void FolderMergeDialog::updateSummary()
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
            QString summary = text("共 %1 项（相同 %2，变更 %3，未解决冲突 %4） · %5")
                                  .arg(entries_.size())
                                  .arg(equalCount)
                                  .arg(changedCount)
                                  .arg(unresolvedCount)
                                  .arg(error);
            if (lastSkippedSymlinks_ > 0) {
                summary += text("（已安全跳过 %1 个符号链接）").arg(lastSkippedSymlinks_);
            }
            summaryLabel_->setText(summary);
        } else {
            summaryLabel_->setText(error);
        }
        executeButton_->setEnabled(false);
        executeAction_->setEnabled(false);
        return;
    }
    QString summary = text("共 %1 项（相同 %2，变更 %3）；待复制 %4 项；已手动合并 %5 项；未解决 %6 项；跳过 %7 项")
                               .arg(entries_.size())
                               .arg(equalCount)
                               .arg(changedCount)
                               .arg(plan.copies.size())
                               .arg(mergedCount)
                               .arg(plan.unresolvedCount)
                               .arg(plan.skippedCount);
    if (!plan.deletes.isEmpty()) {
        summary += text("；待清理旧文件 %1 项").arg(plan.deletes.size());
    }
    if (lastSkippedSymlinks_ > 0) {
        summary += text("（已安全跳过 %1 个符号链接）").arg(lastSkippedSymlinks_);
    }
    summaryLabel_->setText(summary);
    const bool ready = !entries_.isEmpty() && plan.unresolvedCount == 0;
    executeButton_->setEnabled(ready);
    executeAction_->setEnabled(ready);
}

void FolderMergeDialog::execute()
{
    const QString output = outputEdit_->text().trimmed();
    QString error;
    const foldermerge::MergePlan plan = foldermerge::buildPlan(entries_, output, &error);
    if (!error.isEmpty() || plan.unresolvedCount > 0) {
        QMessageBox::warning(this, text("无法执行合并"), error.isEmpty() ? text("仍有未解决冲突，不能执行合并。") : error);
        return;
    }
    const QFileInfo outputInfo(output);
    const QString left = QFileInfo(leftEdit_->text().trimmed()).canonicalFilePath();
    const QString base = QFileInfo(baseEdit_->text().trimmed()).canonicalFilePath();
    const QString right = QFileInfo(rightEdit_->text().trimmed()).canonicalFilePath();
    const QString outputCanonical = outputInfo.exists() ? outputInfo.canonicalFilePath() : QDir::cleanPath(outputInfo.absoluteFilePath());
    if (outputCanonical.isEmpty() || pathInside(outputCanonical, left) || pathInside(outputCanonical, base) || pathInside(outputCanonical, right)) {
        QMessageBox::warning(this, text("输出路径不安全"), text("输出文件夹不能位于三个输入文件夹内。"));
        return;
    }
    if (outputInfo.exists() && !outputInfo.isDir()) {
        QMessageBox::warning(this, text("输出路径无效"), text("输出路径不是文件夹。"));
        return;
    }
    if (outputInfo.exists()) {
        const QStringList existing = QDir(output).entryList(
            QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        if (!existing.isEmpty()
            && QMessageBox::question(
                   this,
                   text("输出文件夹非空"),
                   text("输出文件夹中已有 %1 个文件或目录，继续执行可能覆盖同名文件。确认写入该文件夹吗？")
                       .arg(existing.size()),
                   QMessageBox::Yes | QMessageBox::No,
                   QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
    }
    if (QMessageBox::question(this, text("确认执行合并"), text("将按当前预览写入输出文件夹，是否继续？")) != QMessageBox::Yes) return;
    if (busy()) return;
    if (!QDir().mkpath(output)) {
        QMessageBox::warning(this, text("创建输出失败"), text("无法创建输出文件夹。"));
        return;
    }
    if (plan.copies.isEmpty() && plan.deletes.isEmpty()) {
        summaryLabel_->setText(text("三方文件夹合并已完成（所有项均已就绪或跳过）。"));
        QMessageBox::information(this, text("合并完成"), text("三方文件夹合并已完成（所有项均已就绪或跳过）。"));
        return;
    }
    summaryLabel_->setText(text("正在后台执行三方合并..."));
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
                    return {false, false, text("无法清理输出目录中的已删除文件：") + delPath};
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
                const QString msg = outcome.canceled ? text("合并已取消。") : outcome.error;
                summaryLabel_->setText(msg);
                QMessageBox::warning(this, text("合并执行失败"), msg);
                return;
            }
            summaryLabel_->setText(text("三方文件夹合并已完成。"));
        },
        [this](int copied, int total, const QString& current) {
            const int pct = total > 0 ? static_cast<int>(qint64(copied) * 1000 / total) : 0;
            progressBar_->setValue(qBound(0, pct, 1000));
            summaryLabel_->setText(text("正在复制 %1 / %2：%3").arg(copied).arg(total).arg(current));
        });
}

bool FolderMergeDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的文件夹合并分析结果。");
        return false;
    }
    QVector<QStringList> rows;
    for (const auto& e : entries_) {
        rows.append(QStringList{e.relativePath, foldermerge::statusName(e.status), foldermerge::choiceName(e.choice)});
    }
    printbus::PrintJob job;
    job.title = text("三方文件夹合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件夹"), leftEdit_->text()}, {text("基准文件夹"), baseEdit_->text()},
         {text("右侧文件夹"), rightEdit_->text()}, {text("条目数"), QString::number(entries_.size())}},
        {text("相对路径"), text("状态"), text("裁决")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_FolderMerge_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void FolderMergeDialog::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("请先分析三方文件夹合并。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& e : entries_) {
        rows.append(QStringList{e.relativePath, foldermerge::statusName(e.status), foldermerge::choiceName(e.choice)});
    }
    printbus::PrintJob job;
    job.title = text("三方文件夹合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件夹"), leftEdit_->text()}, {text("基准文件夹"), baseEdit_->text()},
         {text("右侧文件夹"), rightEdit_->text()}},
        {text("相对路径"), text("状态"), text("裁决")},
        rows);
    printbus::preview(this, job);
}

void FolderMergeDialog::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("请先分析三方文件夹合并。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& e : entries_) {
        rows.append(QStringList{e.relativePath, foldermerge::statusName(e.status), foldermerge::choiceName(e.choice)});
    }
    printbus::PrintJob job;
    job.title = text("三方文件夹合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件夹"), leftEdit_->text()}, {text("基准文件夹"), baseEdit_->text()},
         {text("右侧文件夹"), rightEdit_->text()}},
        {text("相对路径"), text("状态"), text("裁决")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_FolderMerge_Report.pdf");
    printbus::promptExportPdf(this, job);
}
