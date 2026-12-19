#include "foldercomparedialog_internal.h"
#include "folderincremental.h"
#include "folderpatch.h"
#include "textrulepresets.h"

#include <QFileDialog>
#include <QMessageBox>

using namespace foldercomparedialog_detail;

foldercompare::FolderCompareOptions FolderCompareDialog::buildCurrentCompareOptions() const
{
    foldercompare::FolderCompareOptions options;
    options.compareContent = exactCheck_->isChecked();
    options.includeHidden = hiddenCheck_->isChecked();
    options.compareEmptyDirs = emptyDirsCheck_->isChecked();
    options.compareModifiedTimes = modifiedTimeCheck_->isChecked();
    options.ignoreDstHour = ignoreDstCheck_->isChecked();
    options.compareRules = rulesCompareCheck_->isChecked();
    options.rulesIgnoreWhitespace = rulesIgnoreWsCheck_->isChecked();
    options.rulesIgnoreCase = rulesIgnoreCaseCheck_->isChecked();
    options.rulesIgnoreEol = rulesIgnoreEolCheck_->isChecked();
    options.rulesIgnoreComments = rulesIgnoreCommentsCheck_->isChecked();
    options.rulesStructuredNormalize = rulesStructuredCheck_ && rulesStructuredCheck_->isChecked();
    if (rulesIgnoreRegexEdit_) {
        options.rulesIgnorePatterns = textcompare::splitIgnorePatternString(
            rulesIgnoreRegexEdit_->text());
    }
    options.expandArchives = expandArchivesCheck_->isChecked();
    options.modifiedTimeToleranceSeconds = modifiedTimeToleranceSpin_->value();
    options.includePatterns = splitPatterns(includeEdit_->text());
    options.excludePatterns = splitPatterns(excludeEdit_->text());
    if (options.includePatterns.isEmpty()) {
        options.includePatterns << text("*");
    }
    return options;
}

void FolderCompareDialog::refreshSelectedSubset()
{
    if (busy() || !table_ || !table_->selectionModel()) return;
    QStringList fileRels;
    QStringList dirRels;
    const QModelIndexList rows = table_->selectionModel()->selectedRows();
    for (const QModelIndex& idx : rows) {
        const int entryIndex = idx.data(Qt::UserRole).toInt();
        if (entryIndex >= 0 && entryIndex < entries_.size()) {
            const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
            if (entry.isDirectory) {
                dirRels.append(entry.relativePath);
            } else {
                fileRels.append(entry.relativePath);
            }
            continue;
        }
        const QString dirRel = idx.data(Qt::UserRole + 2).toString();
        if (!dirRel.isEmpty()) {
            dirRels.append(dirRel);
        }
    }
    if (fileRels.isEmpty() && dirRels.isEmpty()) {
        statusLabel_->setText(text("请先在结果列表中选择要局部刷新的文件或子目录。"));
        return;
    }
    refreshRelativePaths(fileRels, dirRels);
}

bool FolderCompareDialog::refreshRelativePaths(const QStringList& fileRels,
                                               const QStringList& dirRels)
{
    if (busy()) return false;
    if (leftRoot_.isEmpty() || rightRoot_.isEmpty()) {
        statusLabel_->setText(text("请先完成文件夹比较，再执行局部刷新。"));
        return false;
    }

    foldercompare::IncrementalRefreshRequest req;
    req.relativeFilePaths = fileRels;
    req.relativeDirPrefixes = dirRels;

    const QString left = leftRoot_;
    const QString right = rightRoot_;
    const QVector<foldercompare::FolderEntry> existing = entries_;
    const foldercompare::FolderCompareOptions options = buildCurrentCompareOptions();
    model_->setTimestampToleranceMs(syncToleranceMs());
    model_->setIgnoreDstHour(options.ignoreDstHour);

    progressBar_->setRange(0, 0);
    statusLabel_->setText(text("正在局部刷新选中项..."));
    auto resultBox = std::make_shared<foldercompare::IncrementalRefreshResult>();
    compareTaskHost_->start(
        [left, right, existing, req, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *resultBox = foldercompare::refreshFolderSubset(
                left, right, existing, req, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("局部刷新失败。") : resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            progressBar_->setRange(0, 1000);
            progressBar_->setValue(1000);
            if (out.canceled || resultBox->canceled) {
                statusLabel_->setText(text("局部刷新已取消。"));
            } else if (!out.ok || !resultBox->ok) {
                statusLabel_->setText(out.error);
            } else {
                model_->replaceEntries(resultBox->mergedEntries);
                refreshTable();
                if (syncPanel_->isVisible()) updateSyncPreview();
                statusLabel_->setText(
                    text("局部刷新完成：更新 %1 项，新增 %2 项，移除 %3 项（当前共 %4 项）。")
                        .arg(resultBox->refreshedItems)
                        .arg(resultBox->addedItems)
                        .arg(resultBox->removedItems)
                        .arg(entries_.size()));
                logView_->appendPlainText(
                    QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                    + statusLabel_->text());
            }
            setRunning(false);
            updateRecoveryButtons();
        });
    setRunning(true);
    return true;
}

bool FolderCompareDialog::exportCascadeHtmlReportTo(const QString& path,
                                                    QString* error) const
{
    if (entries_.isEmpty()) {
        if (error) *error = text("当前没有可导出的文件夹比较结果。");
        return false;
    }
    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) filtered.append(entries_.at(i));
    }
    return foldercompare::saveFolderCascadeReportHtml(
        path, leftRoot_, rightRoot_, filtered,
        foldercompare::CascadeHtmlOptions(), nullptr, error);
}

bool FolderCompareDialog::exportFolderPatchTo(const QString& path,
                                              QString* error) const
{
    if (entries_.isEmpty()) {
        if (error) *error = text("当前没有可导出补丁的文件夹比较结果。");
        return false;
    }
    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) filtered.append(entries_.at(i));
    }
    return foldercompare::saveFolderUnifiedPatch(
        path, filtered, foldercompare::FolderPatchOptions(), nullptr, error);
}

void FolderCompareDialog::promptExportCascadeHtml()
{
    if (busy() || entries_.isEmpty()) return;
    const QString path = QFileDialog::getSaveFileName(
        this,
        text("导出文件夹级联 HTML 报告"),
        text("folder-cascade-report.html"),
        text("HTML 报告 (*.html)"));
    if (path.isEmpty()) return;

    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) filtered.append(entries_.at(i));
    }
    const QString left = leftRoot_;
    const QString right = rightRoot_;
    auto summaryBox = std::make_shared<foldercompare::CascadeHtmlSummary>();
    auto errBox = std::make_shared<QString>();
    progressBar_->setRange(0, 0);
    statusLabel_->setText(text("正在生成级联 HTML 报告（含子文件文本差异）..."));

    snapshotTaskHost_->start(
        [path, left, right, filtered, summaryBox, errBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const bool ok = foldercompare::saveFolderCascadeReportHtml(
                path, left, right, filtered,
                foldercompare::CascadeHtmlOptions(),
                summaryBox.get(), errBox.get(),
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome out;
            out.ok = ok;
            out.canceled = summaryBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = errBox->isEmpty() ? text("无法生成级联 HTML 报告。") : *errBox;
            return out;
        },
        [this, path, summaryBox](const comparetask::AsyncTaskOutcome& out) {
            progressBar_->setRange(0, 1000);
            progressBar_->setValue(1000);
            setRunning(false);
            if (out.canceled) {
                statusLabel_->setText(text("生成级联 HTML 报告已取消。"));
            } else if (!out.ok) {
                QMessageBox::warning(this, text("导出失败"), out.error);
                statusLabel_->setText(out.error);
            } else {
                statusLabel_->setText(
                    text("已导出级联 HTML 报告（内嵌 %1 个文本文件差异）：%2")
                        .arg(summaryBox->embeddedFileDiffs)
                        .arg(QDir::toNativeSeparators(path)));
            }
        });
    setRunning(true);
}

void FolderCompareDialog::promptExportFolderPatch()
{
    if (busy() || entries_.isEmpty()) return;
    const QString path = QFileDialog::getSaveFileName(
        this,
        text("导出多文件差异补丁 (.patch)"),
        text("folder-changes.patch"),
        text("补丁文件 (*.patch *.diff)"));
    if (path.isEmpty()) return;

    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) filtered.append(entries_.at(i));
    }
    auto summaryBox = std::make_shared<foldercompare::FolderPatchSummary>();
    auto errBox = std::make_shared<QString>();
    progressBar_->setRange(0, 0);
    statusLabel_->setText(text("正在生成文件夹多文件差异补丁..."));

    snapshotTaskHost_->start(
        [path, filtered, summaryBox, errBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const bool ok = foldercompare::saveFolderUnifiedPatch(
                path, filtered, foldercompare::FolderPatchOptions(),
                summaryBox.get(), errBox.get(),
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome out;
            out.ok = ok;
            out.canceled = summaryBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = errBox->isEmpty() ? text("无法生成多文件差异补丁。") : *errBox;
            return out;
        },
        [this, path, summaryBox](const comparetask::AsyncTaskOutcome& out) {
            progressBar_->setRange(0, 1000);
            progressBar_->setValue(1000);
            setRunning(false);
            if (out.canceled) {
                statusLabel_->setText(text("导出多文件补丁已取消。"));
            } else if (!out.ok) {
                QMessageBox::warning(this, text("导出补丁失败"), out.error);
                statusLabel_->setText(out.error);
            } else {
                statusLabel_->setText(
                    text("已导出多文件补丁（包含 %1 个文本文件，跳过 %2 个二进制/大文件）：%3")
                        .arg(summaryBox->patchedFiles)
                        .arg(summaryBox->skippedBinaryFiles + summaryBox->skippedLargeFiles)
                        .arg(QDir::toNativeSeparators(path)));
            }
        });
    setRunning(true);
}
